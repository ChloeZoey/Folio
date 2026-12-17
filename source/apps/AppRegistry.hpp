#pragma once
// The catalog of PDA apps shown on the launcher.

#include <3ds/types.h>

#include "ui/Icons.hpp"

struct AppInfo {
    const char* name;
    const char* blurb;
    IconId icon;
    u32 colorTop;
    u32 colorBottom;
    int phase;                     // roadmap phase that delivers the real app
    const char* features[4];       // planned highlights; unused slots are nullptr
};

namespace apps {
int count();
const AppInfo& get(int index);
}
