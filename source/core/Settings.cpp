#include "core/Settings.hpp"

#include "core/Json.hpp"
#include "core/Storage.hpp"

namespace {
Settings g_settings;
const char* const kFile = "settings.json";
}

Settings& settings() { return g_settings; }

void Settings::load()
{
    json::Ref root = json::load(storage::path(kFile));
    if (!root) return;
    json_t* r = root.get();
    use24h = json::boolean(r, "use24h", use24h);
    sounds = json::boolean(r, "sounds", sounds);
    theme = (int)json::integer(r, "theme", theme);
    homeGlance = json::boolean(r, "homeGlance", homeGlance);
    inputMethod = (int)json::integer(r, "inputMethod", inputMethod);
    wordSuggestions = json::boolean(r, "wordSuggestions", wordSuggestions);
    timerSound = (int)json::integer(r, "timerSound", timerSound);
    homeZoneSet = json::boolean(r, "homeZoneSet", homeZoneSet);
    homeUtcOffset = (int)json::integer(r, "homeUtcOffset", homeUtcOffset);
    homeDst = json::boolean(r, "homeDst", homeDst);
    lockType = (int)json::integer(r, "lockType", lockType);
    lockSalt = json::str(r, "lockSalt");
    lockHash = json::str(r, "lockHash");
    lockAfterMinutes = (int)json::integer(r, "lockAfterMinutes", lockAfterMinutes);
    lockIterations = (int)json::integer(r, "lockIterations", lockIterations);
    encryptData = json::boolean(r, "encryptData", encryptData);
    encSalt = json::str(r, "encSalt");
    passwordsWarned = json::boolean(r, "passwordsWarned", passwordsWarned);
    codesWarned = json::boolean(r, "codesWarned", codesWarned);
    otpCorrection = (int)json::integer(r, "otpCorrection", otpCorrection);
    passwordsFails = (int)json::integer(r, "passwordsFails", passwordsFails);
    passwordsBlockedUntil = json::integer(r, "passwordsBlockedUntil", passwordsBlockedUntil);
    codesFails = (int)json::integer(r, "codesFails", codesFails);
    codesBlockedUntil = json::integer(r, "codesBlockedUntil", codesBlockedUntil);
}

bool Settings::save() const
{
    json::Ref root(json_object());
    json_t* r = root.get();
    json::set(r, "use24h", use24h);
    json::set(r, "sounds", sounds);
    json::set(r, "theme", theme);
    json::set(r, "homeGlance", homeGlance);
    json::set(r, "inputMethod", inputMethod);
    json::set(r, "wordSuggestions", wordSuggestions);
    json::set(r, "timerSound", timerSound);
    json::set(r, "homeZoneSet", homeZoneSet);
    json::set(r, "homeUtcOffset", homeUtcOffset);
    json::set(r, "homeDst", homeDst);
    json::set(r, "lockType", lockType);
    json::set(r, "lockSalt", lockSalt);
    json::set(r, "lockHash", lockHash);
    json::set(r, "lockAfterMinutes", lockAfterMinutes);
    json::set(r, "lockIterations", lockIterations);
    json::set(r, "encryptData", encryptData);
    json::set(r, "encSalt", encSalt);
    json::set(r, "passwordsWarned", passwordsWarned);
    json::set(r, "codesWarned", codesWarned);
    json::set(r, "otpCorrection", otpCorrection);
    json::set(r, "passwordsFails", passwordsFails);
    json::set(r, "passwordsBlockedUntil", passwordsBlockedUntil);
    json::set(r, "codesFails", codesFails);
    json::set(r, "codesBlockedUntil", codesBlockedUntil);
    return json::save(storage::path(kFile), r);
}
