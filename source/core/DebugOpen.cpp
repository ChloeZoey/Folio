#include "core/DebugOpen.hpp"

#ifdef POCKETOS_AUTOOPEN
#include <cstring>
#include <memory>
#include <string>

#include "apps/AppRegistry.hpp"
#include "core/App.hpp"
#include "scenes/DialogScene.hpp"
#include "scenes/TextEditScene.hpp"

void debugAutoOpen(App& app)
{
    const char* name = POCKETOS_AUTOOPEN;
    // "app/extra" opens the app; scenes may read the extra via debugExtra().
    char base[32];
    strncpy(base, name, sizeof base - 1);
    base[sizeof base - 1] = 0;
    if (char* slash = strchr(base, '/')) *slash = 0;

    if (strcmp(base, "editor") == 0) {
        app.push(std::make_unique<TextEditScene>(
            "New note", "Shopping list for Saturday. Remember to pick up the dry cleaning before noon,\nand call about the dentist appointment.",
            TextEditScene::MultiLine, 2000, nullptr));
        return;
    }
    if (strcmp(base, "dialog") == 0) {
        app.push(std::make_unique<DialogScene>("Delete this note?", "It will be removed from your SD card. This can't be undone.",
                                               "Delete", "Cancel", nullptr, true));
        return;
    }
    int i = apps::find(base);
    if (i >= 0) app.push(apps::create(i));
}

bool debugDemo()
{
    const std::string name = POCKETOS_AUTOOPEN;
    return name.find("/demo") != std::string::npos;
}
#else
void debugAutoOpen(App&) {}
bool debugDemo() { return false; }
#endif
