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
    firstRun = !storage::exists(storage::path(kFile));
    json::Ref root = json::load(storage::path(kFile));
    if (!root) return;
    json_t* r = root.get();
    use24h = json::boolean(r, "use24h", use24h);
    dayFirst = json::boolean(r, "dayFirst", dayFirst);
    currency = json::str(r, "currency", currency.c_str());
    if (currency.empty()) currency = "$";
    sounds = json::boolean(r, "sounds", sounds);
    theme = (int)json::integer(r, "theme", theme);
    homeGlance = json::boolean(r, "homeGlance", homeGlance);
    inputMethod = (int)json::integer(r, "inputMethod", inputMethod);
    wordSuggestions = json::boolean(r, "wordSuggestions", wordSuggestions);
    shakeToUndo = json::boolean(r, "shakeToUndo", shakeToUndo);
    timerSound = (int)json::integer(r, "timerSound", timerSound);
    batteryReminder = json::boolean(r, "batteryReminder", batteryReminder);
    homeZoneSet = json::boolean(r, "homeZoneSet", homeZoneSet);
    homeUtcOffset = (int)json::integer(r, "homeUtcOffset", homeUtcOffset);
    homeDst = json::boolean(r, "homeDst", homeDst);
    lockType = (int)json::integer(r, "lockType", lockType);
    lockSalt = json::str(r, "lockSalt");
    lockHash = json::str(r, "lockHash");
    lockAfterMinutes = (int)json::integer(r, "lockAfterMinutes", lockAfterMinutes);
    lockIterations = (int)json::integer(r, "lockIterations", lockIterations);
    lockOnLid = json::boolean(r, "lockOnLid", lockOnLid);
    encryptData = json::boolean(r, "encryptData", encryptData);
    encSalt = json::str(r, "encSalt");
    passwordsWarned = json::boolean(r, "passwordsWarned", passwordsWarned);
    codesWarned = json::boolean(r, "codesWarned", codesWarned);
    otpCorrection = (int)json::integer(r, "otpCorrection", otpCorrection);
    for (int i = 0; i < kVaults; i++) {
        vaultFails[i] = (int)json_integer_value(json_array_get(json_object_get(r, "vaultFails"), i));
        vaultBlockedUntil[i] = json_integer_value(json_array_get(json_object_get(r, "vaultBlockedUntil"), i));
    }
    genMode = (int)json::integer(r, "genMode", genMode);
    genLength = (int)json::integer(r, "genLength", genLength);
    genLetters = json::boolean(r, "genLetters", genLetters);
    genDigits = json::boolean(r, "genDigits", genDigits);
    genSymbols = json::boolean(r, "genSymbols", genSymbols);
    genAvoid = json::boolean(r, "genAvoid", genAvoid);
    phraseWords = (int)json::integer(r, "phraseWords", phraseWords);
    phraseSep = (int)json::integer(r, "phraseSep", phraseSep);
    phraseCaps = json::boolean(r, "phraseCaps", phraseCaps);
    phraseExtra = json::boolean(r, "phraseExtra", phraseExtra);
    myCard = (int)json::integer(r, "myCard", myCard);
}

bool Settings::save() const
{
    json::Ref root(json_object());
    json_t* r = root.get();
    json::set(r, "use24h", use24h);
    json::set(r, "dayFirst", dayFirst);
    json::set(r, "currency", currency);
    json::set(r, "sounds", sounds);
    json::set(r, "theme", theme);
    json::set(r, "homeGlance", homeGlance);
    json::set(r, "inputMethod", inputMethod);
    json::set(r, "wordSuggestions", wordSuggestions);
    json::set(r, "shakeToUndo", shakeToUndo);
    json::set(r, "timerSound", timerSound);
    json::set(r, "batteryReminder", batteryReminder);
    json::set(r, "homeZoneSet", homeZoneSet);
    json::set(r, "homeUtcOffset", homeUtcOffset);
    json::set(r, "homeDst", homeDst);
    json::set(r, "lockType", lockType);
    json::set(r, "lockSalt", lockSalt);
    json::set(r, "lockHash", lockHash);
    json::set(r, "lockAfterMinutes", lockAfterMinutes);
    json::set(r, "lockIterations", lockIterations);
    json::set(r, "lockOnLid", lockOnLid);
    json::set(r, "encryptData", encryptData);
    json::set(r, "encSalt", encSalt);
    json::set(r, "passwordsWarned", passwordsWarned);
    json::set(r, "codesWarned", codesWarned);
    json::set(r, "otpCorrection", otpCorrection);
    json_t* fails = json_array();
    json_t* until = json_array();
    for (int i = 0; i < kVaults; i++) {
        json_array_append_new(fails, json_integer(vaultFails[i]));
        json_array_append_new(until, json_integer(vaultBlockedUntil[i]));
    }
    json_object_set_new(r, "vaultFails", fails);
    json_object_set_new(r, "vaultBlockedUntil", until);
    json::set(r, "genMode", genMode);
    json::set(r, "genLength", genLength);
    json::set(r, "genLetters", genLetters);
    json::set(r, "genDigits", genDigits);
    json::set(r, "genSymbols", genSymbols);
    json::set(r, "genAvoid", genAvoid);
    json::set(r, "phraseWords", phraseWords);
    json::set(r, "phraseSep", phraseSep);
    json::set(r, "phraseCaps", phraseCaps);
    json::set(r, "phraseExtra", phraseExtra);
    json::set(r, "myCard", myCard);
    return json::save(storage::path(kFile), r);
}
