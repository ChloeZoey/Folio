#pragma once
// First-run defaults from the console's own settings: 12- or 24-hour clock,
// month or day first in dates, and the currency symbol for Expenses. Only
// used when settings.json doesn't exist yet: a choice made in Folio is never
// overridden. Pure (no 3DS calls), so the mapping has a host test
// (tests/consoledefaults_test.cpp); core/App reads the console (cfg:u).

#include <string>

namespace consoledefaults {

// What the console says. -1 / 0 = unknown (the read failed).
struct Console {
    int language = -1;   // CFG_Language: 0 Japanese, 1 English, 2 French, 3 German, 4 Italian, 5 Spanish,
                         // 6 Chinese (simplified), 7 Korean, 8 Dutch, 9 Portuguese, 10 Russian, 11 Chinese (traditional)
    int region = -1;     // CFG_Region: 0 JPN, 1 USA, 2 EUR, 3 AUS, 4 CHN, 5 KOR, 6 TWN
    int country = 0;     // Nintendo country code (config block 0x000B0000, byte 3): 1 Japan, 49 United States...
};

struct Defaults {
    bool use24h = false;
    bool dayFirst = false;      // "16 Dec" rather than "Dec 16"
    std::string currency = "$";
};

// The country decides when it's known; otherwise the region, with the
// language to tell e.g. the UK from the rest of Europe.
Defaults pick(const Console& c);

// "United States", "" if not in Folio's table (for the hardware check notes).
const char* countryName(int country);

// On the console only (ConsoleRead.cpp): reads language, region and country
// through cfg:u (opened and closed around the reads).
Console read();

// Folio's first start: puts pick(read()) into settings and saves them, and
// notes what it read in trace.txt. Does nothing if Folio has data already
// (an older Folio that never saved settings.json): its look stays as it was.
void applyOnFirstRun();

} // namespace consoledefaults
