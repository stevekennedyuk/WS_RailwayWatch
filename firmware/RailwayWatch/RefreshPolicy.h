#pragma once
#include <stdint.h>
namespace railway {
class RefreshPolicy {
    uint32_t automaticMs, stateChangeMs, lastStarted=0;
    bool started=false, buttonPending=false;
public:
    RefreshPolicy(uint32_t automatic, uint32_t stateChange)
        :automaticMs(automatic),stateChangeMs(stateChange){}
    void requestButton(){buttonPending=true;}
    bool ready(uint32_t now,bool busy,bool changed) const {
        if(busy)return false;
        const uint32_t elapsed=now-lastStarted;
        return !started || buttonPending ||
            (automaticMs && elapsed>=automaticMs) ||
            (changed && elapsed>=stateChangeMs);
    }
    void submitted(uint32_t now){started=true;lastStarted=now;buttonPending=false;}
};
}
