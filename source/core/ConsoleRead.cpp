// The console half of core/ConsoleDefaults: reading cfg:u.
#include <3ds.h>
#include <cstdio>

#include "core/ConsoleDefaults.hpp"
#include "core/Settings.hpp"
#include "core/Storage.hpp"

namespace consoledefaults {

Console read()
{
    Console c;
    if (R_FAILED(cfguInit())) return c;
    u8 language = 0, region = 0;
    if (R_SUCCEEDED(CFGU_GetSystemLanguage(&language))) c.language = language;
    if (R_SUCCEEDED(CFGU_SecureInfoGetRegion(&region))) c.region = region;
    // Country info: byte 2 the state/province, byte 3 the country.
    u8 info[4] = {0, 0, 0, 0};
    if (R_SUCCEEDED(CFGU_GetConfigInfoBlk2(sizeof info, 0x000B0000, info))) c.country = info[3];
    cfguExit();
    return c;
}

void applyOnFirstRun()
{
    Settings& s = settings();
    if (!s.firstRun) return;
    s.firstRun = false;
    // An older Folio may never have saved settings.json while it kept data.
    static const char* const kData[] = {"todos.json", "notes.json", "alarms.json", "contacts.json", "events.json",
                                        "launcher.json", "expenses.json"};
    for (const char* f : kData)
        if (storage::exists(storage::path(f))) return;
    const Console c = read();
    const Defaults d = pick(c);
    s.use24h = d.use24h;
    s.dayFirst = d.dayFirst;
    s.currency = d.currency;
    s.save();
    char line[160];
    snprintf(line, sizeof line, "first run: language %d, region %d, country %d (%s): %s, %s, %s", c.language, c.region,
             c.country, countryName(c.country), d.use24h ? "24-hour" : "12-hour", d.dayFirst ? "16 Dec" : "Dec 16",
             d.currency.c_str());
    storage::trace(line);
}

} // namespace consoledefaults
