#pragma once
// Battery, Wi-Fi and lid state (and the volume slider, core/Volume), polled
// about once a second.

#include <3ds/types.h>

class SystemStatus {
public:
    void init();
    void fini();
    void poll(u64 nowMs);   // cheap to call every frame; refreshes at most 1 Hz

    int batteryLevel() const { return battery_; }   // 0-5
    bool charging() const { return charging_; }
    bool pluggedIn() const { return plugged_; }     // the charger is in (charging or full)
    bool wifiConnected() const { return wifi_; }
    int wifiBars() const { return wifiBars_; }      // 0-3
    // The console's lid (PTMU_GetShellState). Closing it normally puts the
    // console to sleep; while sleep isn't allowed (nightstand) Folio keeps
    // running with it closed.
    bool lidOpen() const { return lidOpen_; }

private:
    bool ptmuOk_ = false;
    bool acOk_ = false;
    u64 lastPoll_ = 0;
    int battery_ = 5;
    bool charging_ = false;
    bool plugged_ = false;
    bool wifi_ = false;
    int wifiBars_ = 0;
    bool lidOpen_ = true;
};
