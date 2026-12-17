#pragma once
// The catalog of PDA apps shown on the launcher.

#include <3ds/types.h>
#include <memory>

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

class Scene;

namespace apps {
int count();
const AppInfo& get(int index);
int find(const char* name);                   // case-insensitive; -1 if none
std::unique_ptr<Scene> create(int index);     // the app's main scene
}
