#include "core/SystemStatus.hpp"

#include <3ds.h>

#include "core/Volume.hpp"

void SystemStatus::init()
{
    ptmuOk_ = R_SUCCEEDED(ptmuInit());
    acOk_ = R_SUCCEEDED(acInit());
    poll(0);
}

void SystemStatus::fini()
{
    if (acOk_) acExit();
    if (ptmuOk_) ptmuExit();
}

void SystemStatus::poll(u64 nowMs)
{
    if (lastPoll_ != 0 && nowMs - lastPoll_ < 1000) return;
    lastPoll_ = nowMs ? nowMs : 1;

    if (ptmuOk_) {
        u8 level = 0, charge = 0;
        if (R_SUCCEEDED(PTMU_GetBatteryLevel(&level))) battery_ = level > 5 ? 5 : level;
        if (R_SUCCEEDED(PTMU_GetBatteryChargeState(&charge))) charging_ = charge != 0;
        bool adapter = false;
        if (R_SUCCEEDED(PTMU_GetAdapterState(&adapter))) plugged_ = adapter;
        u8 shell = 1;
        if (R_SUCCEEDED(PTMU_GetShellState(&shell))) lidOpen_ = shell != 0;
    }
    volume::poll();
    if (acOk_) {
        u32 status = 0;
        wifi_ = R_SUCCEEDED(ACU_GetWifiStatus(&status)) && status != 0;
        wifiBars_ = wifi_ ? osGetWifiStrength() : 0;
        if (wifiBars_ > 3) wifiBars_ = 3;
    }
}
