#pragma once
// Small helpers over jansson for reading/writing data files.

#include <cstdlib>
#include <jansson.h>
#include <string>

#include "core/SecureMem.hpp"

namespace json {

// Makes jansson zero every block before freeing it (its parse buffers, string
// values, object keys, json_dumps' growing output), so secrets read from or
// written to a vault leave no copies in freed memory. Global and for every
// thread: called once at startup, before any other thread uses jansson.
// json_dumps' result then comes from it too: free it with freeText.
inline void useZeroingAllocator() { json_set_alloc_funcs(std::malloc, secmem::freeZeroed); }
inline void freeText(char* text) { secmem::freeZeroed(text); }

// Owning handle so json_t references are released automatically.
class Ref {
public:
    Ref() = default;
    explicit Ref(json_t* j) : j_(j) {}
    ~Ref() { if (j_) json_decref(j_); }
    Ref(const Ref&) = delete;
    Ref& operator=(const Ref&) = delete;
    Ref(Ref&& o) noexcept : j_(o.j_) { o.j_ = nullptr; }
    json_t* get() const { return j_; }
    explicit operator bool() const { return j_ != nullptr; }
private:
    json_t* j_ = nullptr;
};

Ref load(const std::string& fullPath);   // empty Ref if missing or malformed
bool save(const std::string& fullPath, json_t* root);

std::string str(json_t* obj, const char* key, const char* def = "");
long long integer(json_t* obj, const char* key, long long def = 0);
bool boolean(json_t* obj, const char* key, bool def = false);
double real(json_t* obj, const char* key, double def = 0.0);

// Setters that take ownership of the new value (json_object_set_new).
inline void set(json_t* obj, const char* key, const std::string& v) { json_object_set_new(obj, key, json_string(v.c_str())); }
inline void set(json_t* obj, const char* key, const char* v) { json_object_set_new(obj, key, json_string(v)); }
inline void set(json_t* obj, const char* key, long long v) { json_object_set_new(obj, key, json_integer(v)); }
inline void set(json_t* obj, const char* key, int v) { json_object_set_new(obj, key, json_integer(v)); }
inline void set(json_t* obj, const char* key, bool v) { json_object_set_new(obj, key, json_boolean(v)); }
inline void set(json_t* obj, const char* key, double v) { json_object_set_new(obj, key, json_real(v)); }

} // namespace json
