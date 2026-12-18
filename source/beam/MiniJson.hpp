#pragma once
// A small, strict JSON reader and writer for Beam's item payloads (pure, so
// the item codec is host-tested; the 3DS build's jansson isn't on the PC).
// Numbers are integers (a fraction is cut off); depth, size and element
// counts are capped so hostile input can't exhaust memory.

#include <string>
#include <utility>
#include <vector>

namespace beam {
namespace mj {

struct Value {
    enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
    bool b = false;
    long long n = 0;
    std::string s;
    std::vector<Value> arr;
    std::vector<std::pair<std::string, Value>> obj;

    const Value* get(const char* key) const;   // object member, or nullptr
    std::string str(const char* key, const char* def = "") const;
    long long num(const char* key, long long def = 0) const;
    bool boolean(const char* key, bool def = false) const;
};

struct Limits {
    size_t maxBytes = 256 * 1024;
    int maxDepth = 8;
    size_t maxElements = 20000;   // values in total
};

// Whole text must be one value (surrounding whitespace allowed).
bool parse(const std::string& text, Value& out, const Limits& limits = Limits());

// Writer helpers.
std::string quote(const std::string& s);   // "..." with escapes; invalid UTF-8 bytes become U+FFFD
class ObjWriter {
public:
    ObjWriter& add(const char* key, const std::string& v);
    ObjWriter& add(const char* key, const char* v) { return add(key, std::string(v)); }
    ObjWriter& add(const char* key, long long v);
    ObjWriter& add(const char* key, int v) { return add(key, (long long)v); }
    ObjWriter& add(const char* key, bool v);
    ObjWriter& raw(const char* key, const std::string& json);   // an already-written value
    std::string done() const { return "{" + body_ + "}"; }

private:
    void sep(const char* key);
    std::string body_;
};

} // namespace mj
} // namespace beam
