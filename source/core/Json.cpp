#include "core/Json.hpp"

#include <cstdlib>

#include "core/Storage.hpp"

namespace json {

Ref load(const std::string& fullPath)
{
    std::string text;
    if (!storage::readText(fullPath, text)) return Ref();
    json_error_t err;
    return Ref(json_loadb(text.data(), text.size(), 0, &err));
}

bool save(const std::string& fullPath, json_t* root)
{
    char* text = json_dumps(root, JSON_INDENT(1) | JSON_PRESERVE_ORDER);
    if (!text) return false;
    bool ok = storage::writeTextAtomic(fullPath, text);
    freeText(text);
    return ok;
}

std::string str(json_t* obj, const char* key, const char* def)
{
    json_t* v = json_object_get(obj, key);
    return json_is_string(v) ? json_string_value(v) : def;
}

long long integer(json_t* obj, const char* key, long long def)
{
    json_t* v = json_object_get(obj, key);
    if (json_is_integer(v)) return json_integer_value(v);
    if (json_is_real(v)) return (long long)json_real_value(v);
    return def;
}

bool boolean(json_t* obj, const char* key, bool def)
{
    json_t* v = json_object_get(obj, key);
    return json_is_boolean(v) ? json_is_true(v) : def;
}

double real(json_t* obj, const char* key, double def)
{
    json_t* v = json_object_get(obj, key);
    return json_is_number(v) ? json_number_value(v) : def;
}

} // namespace json
