#include "apps/VaultJson.hpp"

#include <jansson.h>

namespace vaultjson {

namespace {
// Owns a json_t reference.
struct Root {
    json_t* j;
    ~Root() { if (j) json_decref(j); }
};

SecureString str(json_t* obj, const char* key)
{
    json_t* v = json_object_get(obj, key);
    return json_is_string(v) ? SecureString(json_string_value(v), json_string_length(v)) : SecureString();
}

long long integer(json_t* obj, const char* key, long long def = 0)
{
    json_t* v = json_object_get(obj, key);
    if (json_is_integer(v)) return json_integer_value(v);
    if (json_is_real(v)) return (long long)json_real_value(v);
    return def;
}

void set(json_t* obj, const char* key, const std::string& v)
{
    json_object_set_new(obj, key, json_stringn(v.data(), v.size()));
}

// Text from jansson: copied out, and jansson's buffer zeroed before it is freed.
SecureString dump(json_t* root)
{
    char* dumped = json_dumps(root, JSON_COMPACT | JSON_PRESERVE_ORDER);
    if (!dumped) return SecureString();
    SecureString text(dumped);
    secmem::freeZeroed(dumped);
    return text;
}

// An object (its list may be missing: an empty vault).
json_t* parse(const std::string& text)
{
    json_error_t err;
    json_t* root = json_loadb(text.data(), text.size(), 0, &err);
    secmem::zero(&err, sizeof err);   // an error message can quote the text
    if (root && !json_is_object(root)) {
        json_decref(root);
        root = nullptr;
    }
    return root;
}
} // namespace

bool parseLogins(const std::string& text, std::vector<Login>& out)
{
    Root root{parse(text)};
    if (!root.j) return false;
    json_t* arr = json_object_get(root.j, "logins");
    out.reserve(out.size() + json_array_size(arr));   // never moved while filling
    size_t i;
    json_t* it;
    json_array_foreach(arr, i, it) {
        out.emplace_back();
        Login& l = out.back();
        l.id = (int)integer(it, "id");
        l.title = str(it, "title");
        l.username = str(it, "username");
        l.password = str(it, "password");
        l.website = str(it, "website");
        l.notes = str(it, "notes");
        l.modified = integer(it, "modified");
    }
    return true;
}

SecureString dumpLogins(const std::vector<Login>& all)
{
    Root root{json_object()};
    json_t* arr = json_array();
    for (const Login& l : all) {
        json_t* o = json_object();
        json_object_set_new(o, "id", json_integer(l.id));
        set(o, "title", l.title);
        set(o, "username", l.username);
        set(o, "password", l.password);
        set(o, "website", l.website);
        set(o, "notes", l.notes);
        json_object_set_new(o, "modified", json_integer(l.modified));
        json_array_append_new(arr, o);
    }
    json_object_set_new(root.j, "logins", arr);
    return dump(root.j);
}

bool parseCodes(const std::string& text, std::vector<OtpEntry>& out)
{
    Root root{parse(text)};
    if (!root.j) return false;
    json_t* arr = json_object_get(root.j, "codes");
    out.reserve(out.size() + json_array_size(arr));
    size_t i;
    json_t* it;
    json_array_foreach(arr, i, it) {
        out.emplace_back();
        OtpEntry& e = out.back();
        e.id = (int)integer(it, "id");
        otp::Account& a = e.account;
        a.issuer = str(it, "issuer");
        a.name = str(it, "name");
        a.secret = str(it, "secret");
        const int algo = (int)integer(it, "algo", 0);
        a.algo = algo == 1 ? otp::Algo::SHA256 : algo == 2 ? otp::Algo::SHA512 : otp::Algo::SHA1;
        a.digits = (int)integer(it, "digits", 6);
        if (!otp::validDigits(a.digits)) a.digits = 6;
        a.period = (int)integer(it, "period", 30);
        if (!otp::validPeriod(a.period)) a.period = 30;
        json_t* hotp = json_object_get(it, "hotp");
        a.counterBased = json_is_true(hotp);
        a.counter = (uint64_t)integer(it, "counter", 0);
    }
    return true;
}

SecureString dumpCodes(const std::vector<OtpEntry>& all)
{
    Root root{json_object()};
    json_t* arr = json_array();
    for (const OtpEntry& e : all) {
        const otp::Account& a = e.account;
        json_t* o = json_object();
        json_object_set_new(o, "id", json_integer(e.id));
        set(o, "issuer", a.issuer);
        set(o, "name", a.name);
        set(o, "secret", a.secret);
        json_object_set_new(o, "algo", json_integer((int)a.algo));
        json_object_set_new(o, "digits", json_integer(a.digits));
        json_object_set_new(o, "period", json_integer(a.period));
        json_object_set_new(o, "hotp", json_boolean(a.counterBased));
        json_object_set_new(o, "counter", json_integer((long long)a.counter));
        json_array_append_new(arr, o);
    }
    json_object_set_new(root.j, "codes", arr);
    return dump(root.j);
}

void wipe(std::vector<Login>& all)
{
    for (Login& l : all) {
        l.title.wipe(); l.username.wipe(); l.password.wipe(); l.website.wipe(); l.notes.wipe();
    }
    std::vector<Login>().swap(all);
}

void wipe(std::vector<OtpEntry>& all)
{
    for (OtpEntry& e : all) { e.account.issuer.wipe(); e.account.name.wipe(); e.account.secret.wipe(); }
    std::vector<OtpEntry>().swap(all);
}

} // namespace vaultjson
