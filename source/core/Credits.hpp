#pragma once
// The open-source software and data built into Folio, for Settings > About >
// Open-source credits. Each entry's full license text is in romfs.

#include <vector>

namespace credits {

struct Credit {
    const char* name;
    const char* version;     // "" when not versioned
    const char* usedFor;     // what Folio uses it for
    const char* license;     // short name, e.g. "MIT"
    const char* copyright;
    const char* url;
    const char* licenseFile; // romfs path of the full text
};

const std::vector<Credit>& all();

} // namespace credits
