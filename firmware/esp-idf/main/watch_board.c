#include "watch_board.h"
#include "watch_core.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static i2c_master_bus_handle_t bus;
static i2c_master_dev_handle_t pmic,rtc;
static SemaphoreHandle_t bus_lock;
static bool read_reg(i2c_master_dev_handle_t device,uint8_t reg,uint8_t *data,size_t count) {
    return i2c_master_transmit_receive(device,&reg,1,data,count,200)==ESP_OK;
}
static bool write_reg(i2c_master_dev_handle_t device,uint8_t reg,uint8_t value) {
    uint8_t bytes[]={reg,value};return i2c_master_transmit(device,bytes,sizeof(bytes),200)==ESP_OK;
}
static bool update_reg(uint8_t reg,uint8_t mask,uint8_t value) {
    uint8_t current;if(!read_reg(pmic,reg,&current,1))return false;
    return write_reg(pmic,reg,(current&~mask)|(value&mask));
}
esp_err_t watch_board_init(void) {
    bus_lock=xSemaphoreCreateMutex();if(!bus_lock)return ESP_ERR_NO_MEM;
    i2c_master_bus_config_t config={.i2c_port=I2C_NUM_0,.sda_io_num=18,.scl_io_num=17,
        .clk_source=I2C_CLK_SRC_DEFAULT,.glitch_ignore_cnt=7,.flags.enable_internal_pullup=true};
    esp_err_t error=i2c_new_master_bus(&config,&bus);if(error!=ESP_OK)return error;
    i2c_device_config_t device={.dev_addr_length=I2C_ADDR_BIT_LEN_7,.device_address=0x34,.scl_speed_hz=100000};
    error=i2c_master_bus_add_device(bus,&device,&pmic);if(error!=ESP_OK)return error;
    device.device_address=0x51;
    error=i2c_master_bus_add_device(bus,&device,&rtc);if(error!=ESP_OK)return error;
    gpio_config_t outputs={.pin_bit_mask=(1ULL<<7)|(1ULL<<8)|(1ULL<<9)|(1ULL<<10)|(1ULL<<11)|(1ULL<<12)|(1ULL<<13),.mode=GPIO_MODE_OUTPUT};
    error=gpio_config(&outputs);if(error!=ESP_OK)return error;
    gpio_set_level(9,1);gpio_set_level(10,1);gpio_set_level(11,0);
    gpio_config_t inputs={.pin_bit_mask=(1ULL<<1)|(1ULL<<6),.mode=GPIO_MODE_INPUT,.pull_up_en=GPIO_PULLUP_ENABLE};
    return gpio_config(&inputs);
}
bool watch_board_epaper_power(bool enabled) {
    xSemaphoreTake(bus_lock,portMAX_DELAY);
    bool ok=!enabled||update_reg(0x93,0x1f,28); // ALDO2: 500mV + 28*100mV
    if(ok)ok=update_reg(0x90,2,enabled?2:0);
    xSemaphoreGive(bus_lock);return ok;
}
bool watch_board_rtc_read(uint32_t *epoch) {
    uint8_t control=0,data[7];xSemaphoreTake(bus_lock,portMAX_DELAY);
    bool ok=read_reg(rtc,0,&control,1)&&!(control&0x22)&&read_reg(rtc,4,data,sizeof(data));
    xSemaphoreGive(bus_lock);return ok&&watch_rtc_decode(data,epoch);
}
bool watch_board_rtc_write(uint32_t epoch) {
    uint8_t bytes[8]={4},control;
    if(!watch_rtc_encode(epoch,bytes+1))return false;
    xSemaphoreTake(bus_lock,portMAX_DELAY);
    bool ok=read_reg(rtc,0,&control,1);
    if(ok) {
        control&=~0x02; // 24-hour format
        ok=write_reg(rtc,0,control|0x20);
        if(ok) {
            bool written=i2c_master_transmit(rtc,bytes,sizeof(bytes),200)==ESP_OK;
            bool restarted=write_reg(rtc,0,control&~0x20);
            ok=written&&restarted;
        }
    }
    xSemaphoreGive(bus_lock);return ok;
}
bool watch_board_key_down(void){return gpio_get_level(1)==0;}
uint32_t watch_millis(void){return (uint32_t)(esp_timer_get_time()/1000);}
void watch_delay_ms(uint32_t ms){if(ms)vTaskDelay(pdMS_TO_TICKS(ms)?pdMS_TO_TICKS(ms):1);}
// Retain the vendor half-duplex, two-CS transfer sequence, including OTP reads.
void watch_spi_write(uint8_t byte) {
    for(int bit=0;bit<8;++bit) {
        gpio_set_level(12,(byte&0x80)!=0);gpio_set_level(11,1);esp_rom_delay_us(1);
        gpio_set_level(11,0);esp_rom_delay_us(1);byte<<=1;
    }
}
uint8_t watch_spi_read(void) {
    uint8_t byte=0;gpio_set_direction(12,GPIO_MODE_INPUT);
    for(int bit=0;bit<8;++bit) {
        byte=(uint8_t)((byte<<1)|gpio_get_level(12));
        gpio_set_level(11,1);esp_rom_delay_us(1);gpio_set_level(11,0);esp_rom_delay_us(1);
    }
    gpio_set_direction(12,GPIO_MODE_OUTPUT);return byte;
}
