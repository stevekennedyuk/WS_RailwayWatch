#include "watch_ble.h"
#include "watch_board.h"
#include <stdatomic.h>
#include <string.h>
#include "esp_log.h"
#include "esp_random.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/ble_sm.h"
#include "host/ble_store.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

static const char *TAG="watch_ble";
#define UUID_BYTES(last) 0x00,0x69,0x01,0xd5,0xa9,0x2b,0x31,0x9a,0x7e,0x4f,0x7d,0x8c,last,0x10,0xba,0xf9
static const ble_uuid128_t service_uuid=BLE_UUID128_INIT(UUID_BYTES(0x00));
static const ble_uuid128_t command_uuid=BLE_UUID128_INIT(UUID_BYTES(0x01));
static const ble_uuid128_t status_uuid=BLE_UUID128_INIT(UUID_BYTES(0x02));
static QueueHandle_t command_queue;
static uint8_t own_address_type;
static uint16_t status_handle;
static atomic_bool connected,authenticated,overflow,pairing_active;
static atomic_uint_least32_t pairing_started;
static uint32_t pairing_code;
static bool peer_was_bonded;
static uint8_t status_bytes[20]={1};
static portMUX_TYPE status_lock=portMUX_INITIALIZER_UNLOCKED;
void ble_store_config_init(void);

bool watch_ble_pairing_open(void) {
    if(!atomic_load(&pairing_active))return false;
    if((uint32_t)(watch_millis()-atomic_load(&pairing_started))<120000)return true;
    atomic_store(&pairing_active,false);return false;
}
void watch_ble_open_pairing(void) {
    atomic_store(&pairing_started,watch_millis());atomic_store(&pairing_active,true);
    ESP_LOGI(TAG,"Pairing open for 120 seconds; passkey %06lu",(unsigned long)pairing_code);
}
uint32_t watch_ble_pairing_code(void){return pairing_code;}
bool watch_ble_connected(void){return atomic_load(&connected);}
bool watch_ble_take_overflow(void){return atomic_exchange(&overflow,false);}
static bool secure_connection(uint16_t handle) {
    struct ble_gap_conn_desc desc;
    return ble_gap_conn_find(handle,&desc)==0&&desc.sec_state.encrypted&&desc.sec_state.authenticated&&desc.sec_state.bonded;
}
static bool known_peer(const ble_addr_t *address) {
    ble_addr_t peers[CONFIG_BT_NIMBLE_MAX_BONDS];int count=0;
    if(ble_store_util_bonded_peers(peers,&count,CONFIG_BT_NIMBLE_MAX_BONDS))return false;
    for(int i=0;i<count;++i)if(ble_addr_cmp(&peers[i],address)==0)return true;
    return false;
}
static int access_value(uint16_t connection,uint16_t attribute,struct ble_gatt_access_ctxt *ctx,void *arg) {
    (void)attribute;
    if(connection!=BLE_HS_CONN_HANDLE_NONE&&!secure_connection(connection))return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    if(arg && ctx->op==BLE_GATT_ACCESS_OP_WRITE_CHR) {
        watch_packet_t packet={0};size_t length=OS_MBUF_PKTLEN(ctx->om);
        if(length<=sizeof(packet.data)) {
            uint16_t copied=0;
            if(ble_hs_mbuf_to_flat(ctx->om,packet.data,sizeof(packet.data),&copied))return BLE_ATT_ERR_UNLIKELY;
            packet.size=(uint8_t)copied;
        }
        // Oversized/empty values still generate the protocol's malformed-packet ACK.
        if(xQueueSend(command_queue,&packet,0)!=pdTRUE){atomic_store(&overflow,true);return BLE_ATT_ERR_INSUFFICIENT_RES;}
        return 0;
    }
    if(!arg&&ctx->op==BLE_GATT_ACCESS_OP_READ_CHR) {
        uint8_t snapshot[20];portENTER_CRITICAL(&status_lock);memcpy(snapshot,status_bytes,20);portEXIT_CRITICAL(&status_lock);
        return os_mbuf_append(ctx->om,snapshot,sizeof(snapshot))==0?0:BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    return BLE_ATT_ERR_UNLIKELY;
}
static const struct ble_gatt_svc_def services[]={
    {.type=BLE_GATT_SVC_TYPE_PRIMARY,.uuid=&service_uuid.u,
     .characteristics=(struct ble_gatt_chr_def[]){
        {.uuid=&command_uuid.u,.access_cb=access_value,.arg=(void*)1,
         .flags=BLE_GATT_CHR_F_WRITE|BLE_GATT_CHR_F_WRITE_ENC|BLE_GATT_CHR_F_WRITE_AUTHEN,.min_key_size=16},
        {.uuid=&status_uuid.u,.access_cb=access_value,.val_handle=&status_handle,
         .flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_READ_ENC|BLE_GATT_CHR_F_READ_AUTHEN|BLE_GATT_CHR_F_NOTIFY,.min_key_size=16},
        {0}}},
    {0}
};
static int gap_event(struct ble_gap_event *event,void *arg);
static void advertise(void) {
    struct ble_hs_adv_fields fields={0};
    fields.flags=BLE_HS_ADV_F_DISC_GEN|BLE_HS_ADV_F_BREDR_UNSUP;
    fields.uuids128=(ble_uuid128_t*)&service_uuid;fields.num_uuids128=1;fields.uuids128_is_complete=1;
    int rc=ble_gap_adv_set_fields(&fields);
    if(rc){ESP_LOGE(TAG,"Advertising data: %d",rc);return;}
    struct ble_hs_adv_fields response={0};const char *name=ble_svc_gap_device_name();
    response.name=(const uint8_t*)name;response.name_len=strlen(name);response.name_is_complete=1;
    rc=ble_gap_adv_rsp_set_fields(&response);
    if(rc){ESP_LOGE(TAG,"Scan response: %d",rc);return;}
    struct ble_gap_adv_params params={.conn_mode=BLE_GAP_CONN_MODE_UND,.disc_mode=BLE_GAP_DISC_MODE_GEN};
    rc=ble_gap_adv_start(own_address_type,NULL,BLE_HS_FOREVER,&params,gap_event,NULL);
    if(rc)ESP_LOGE(TAG,"Advertising start: %d",rc);
}
static int gap_event(struct ble_gap_event *event,void *arg) {
    (void)arg;struct ble_gap_conn_desc desc;
    switch(event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if(event->connect.status){advertise();return 0;}
        atomic_store(&connected,true);atomic_store(&authenticated,false);
        if(ble_gap_conn_find(event->connect.conn_handle,&desc))return 0;
        peer_was_bonded=known_peer(&desc.peer_id_addr);
        if(!peer_was_bonded&&!watch_ble_pairing_open()) {
            ble_gap_terminate(event->connect.conn_handle,BLE_ERR_REM_USER_CONN_TERM);return 0;
        }
        if(ble_gap_security_initiate(event->connect.conn_handle))
            ble_gap_terminate(event->connect.conn_handle,BLE_ERR_REM_USER_CONN_TERM);
        return 0;
    case BLE_GAP_EVENT_DISCONNECT:
        atomic_store(&connected,false);atomic_store(&authenticated,false);peer_was_bonded=false;advertise();return 0;
    case BLE_GAP_EVENT_ENC_CHANGE:
        if(!event->enc_change.status&&secure_connection(event->enc_change.conn_handle)&&
           (peer_was_bonded||watch_ble_pairing_open())) {
            peer_was_bonded=true;atomic_store(&authenticated,true);
        } else ble_gap_terminate(event->enc_change.conn_handle,BLE_ERR_REM_USER_CONN_TERM);
        return 0;
    case BLE_GAP_EVENT_PASSKEY_ACTION: {
        struct ble_sm_io io={.action=event->passkey.params.action};
        if(!watch_ble_pairing_open()||io.action!=BLE_SM_IOACT_DISP) {
            ble_gap_terminate(event->passkey.conn_handle,BLE_ERR_REM_USER_CONN_TERM);return 0;
        }
        io.passkey=pairing_code;
        if(ble_sm_inject_io(event->passkey.conn_handle,&io))
            ble_gap_terminate(event->passkey.conn_handle,BLE_ERR_REM_USER_CONN_TERM);
        return 0;
    }
    case BLE_GAP_EVENT_REPEAT_PAIRING:
        // A lost phone bond requires a physical pairing window; never silently replace it.
        if(!watch_ble_pairing_open())return BLE_GAP_REPEAT_PAIRING_IGNORE;
        if(ble_gap_conn_find(event->repeat_pairing.conn_handle,&desc))return BLE_GAP_REPEAT_PAIRING_IGNORE;
        if(ble_store_util_delete_peer(&desc.peer_id_addr))return BLE_GAP_REPEAT_PAIRING_IGNORE;
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    case BLE_GAP_EVENT_ADV_COMPLETE:advertise();return 0;
    default:return 0;
    }
}
static void host_sync(void) {
    int rc=ble_hs_util_ensure_addr(0);
    if(!rc)rc=ble_hs_id_infer_auto(0,&own_address_type);
    if(rc){ESP_LOGE(TAG,"BLE address initialization: %d",rc);return;}
    advertise();
}
static void host_reset(int reason){ESP_LOGE(TAG,"BLE host reset: %d",reason);atomic_store(&connected,false);atomic_store(&authenticated,false);}
static void host_task(void *arg){(void)arg;nimble_port_run();nimble_port_freertos_deinit();}
esp_err_t watch_ble_start(QueueHandle_t commands) {
    command_queue=commands;
    esp_err_t error=nimble_port_init();if(error!=ESP_OK)return error;
    pairing_code=100000+esp_random()%900000;
    ble_hs_cfg.sync_cb=host_sync;ble_hs_cfg.reset_cb=host_reset;
    ble_hs_cfg.store_status_cb=ble_store_util_status_rr;
    ble_hs_cfg.sm_io_cap=BLE_HS_IO_DISPLAY_ONLY;
    ble_hs_cfg.sm_bonding=1;ble_hs_cfg.sm_mitm=1;ble_hs_cfg.sm_sc=1;ble_hs_cfg.sm_sc_only=1;
    ble_hs_cfg.sm_our_key_dist=BLE_SM_PAIR_KEY_DIST_ENC|BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist=BLE_SM_PAIR_KEY_DIST_ENC|BLE_SM_PAIR_KEY_DIST_ID;
    ble_svc_gap_init();ble_svc_gatt_init();ble_store_config_init();
    int rc=ble_svc_gap_device_name_set("Railway Watch");
    if(!rc)rc=ble_gatts_count_cfg(services);
    if(!rc)rc=ble_gatts_add_svcs(services);
    if(rc)return ESP_FAIL;
    nimble_port_freertos_init(host_task);return ESP_OK;
}
void watch_ble_update_status(const uint8_t bytes[20]) {
    portENTER_CRITICAL(&status_lock);memcpy(status_bytes,bytes,20);portEXIT_CRITICAL(&status_lock);
    if(status_handle&&atomic_load(&authenticated))ble_gatts_chr_updated(status_handle);
}
