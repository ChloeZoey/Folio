#pragma once
// Battery and Wi-Fi state for the status bar, polled about once a second.

#include <3ds/types.h>

class SystemStatus {
public:
    void init();
    void fini();
    void poll(u64 nowMs);   // cheap to call every frame; refreshes at most 1 Hz

    int batteryLevel() const { return battery_; }   // 0-5
    bool charging() const { return charging_; }
    bool wifiConnected() const { return wifi_; }
    int wifiBars() const { return wifiBars_; }      // 0-3

private:
    bool ptmuOk_ = false;
    bool acOk_ = false;
    u64 lastPoll_ = 0;
    int battery_ = 5;
    bool charging_ = false;
    bool wifi_ = false;
    int wifiBars_ = 0;
};
