#pragma once
// Wiping secrets from memory (passwords, 2FA secrets, protected Journal and
// Expenses data, the screen lock's PIN or password).
//
// Two layers:
//   - Freed memory: core/SecureMem.cpp replaces the global operator new and
//     delete so every C++ block (std::string, std::vector, std::function,
//     scenes...) is zeroed, all of it (malloc_usable_size), before it goes
//     back to the heap; json::useZeroingAllocator (core/Json.hpp) does the
//     same for jansson. So copies made while typing, parsing, sorting or
//     growing a buffer are gone once freed.
//   - Live memory: what is still in use when an app locks has to be wiped
//     by hand: secmem::wipe, and SecureString, which wipes itself, its
//     small-string buffer included (short strings are kept inside the
//     std::string object itself, where no allocator sees them).
//
// Header-only apart from the allocator hooks, so host tests can use it.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace secmem {

// Zeros n bytes in a way the compiler can't drop as a dead store (memset
// through a volatile function pointer, as mbedtls_platform_zeroize does).
inline void zero(void* p, size_t n)
{
    static void* (*const volatile kMemset)(void*, int, size_t) = memset;
    if (p && n) kMemset(p, 0, n);
}

// Zeros a whole malloc'd block (as much as malloc_usable_size says it holds)
// and frees it. Null is fine. The free function given to jansson.
void freeZeroed(void* p);

// Zeros everything the string has ever held and empties it: its whole heap
// buffer (up to capacity, not just size), then, back in the small-string
// buffer inside the object, all of that too.
inline void wipe(std::string& s)
{
    s.resize(s.capacity());   // never reallocates; the unused tail is written too
    zero(&s[0], s.size());
    s.clear();
    s.shrink_to_fit();        // the heap buffer (if any) is freed, zeroed by operator delete
    s.resize(s.capacity());   // now the buffer inside the object (libstdc++: 15 bytes)
    zero(&s[0], s.size());
    s.clear();
}

inline void wipe(std::vector<uint8_t>& v)
{
    zero(v.data(), v.size());
    std::vector<uint8_t>().swap(v);   // freed (zeroed by operator delete)
}

// Set when something secret may still be in the frame's text buffers (a
// revealed password, a protected app that just locked); App scrubs them
// before the next frame (Gfx::scrubText). Any thread may set it.
void requestScrub();
bool takeScrubRequest();

} // namespace secmem

// A std::string for secrets: wiped when it is destroyed or assigned over (so
// nothing is left in its small-string buffer or behind its new contents).
// Passes as a std::string everywhere (it is one). Note: the std::string
// copies others make of it are not SecureStrings; on the heap they are
// zeroed when freed (operator delete), but locals keep their short-string
// bytes on the stack.
class SecureString : public std::string {
public:
    SecureString() = default;
    SecureString(const char* s) : std::string(s) {}
    SecureString(const char* s, size_t n) : std::string(s, n) {}
    SecureString(size_t n, char c) : std::string(n, c) {}
    SecureString(const std::string& s) : std::string(s) {}
    SecureString(std::string&& s) noexcept : std::string(std::move(s)) {}
    SecureString(const SecureString& s) : std::string(s) {}
    // The source keeps any short-string bytes until its own destructor wipes them.
    SecureString(SecureString&& s) noexcept : std::string(std::move(static_cast<std::string&>(s))) {}
    template <class It> SecureString(It first, It last) : std::string(first, last) {}
    ~SecureString() { secmem::wipe(*this); }

    // Assigning wipes the old contents first: in place, a shorter value would
    // leave the end of the old one in the buffer, and libstdc++'s move
    // assignment hands the old buffer to the source.
    SecureString& operator=(const SecureString& s)
    {
        if (this != &s) { secmem::wipe(*this); std::string::operator=(s); }
        return *this;
    }
    SecureString& operator=(SecureString&& s) noexcept
    {
        if (this != &s) { secmem::wipe(*this); std::string::operator=(std::move(static_cast<std::string&>(s))); }
        return *this;
    }
    SecureString& operator=(const std::string& s)
    {
        if (this != &s) { secmem::wipe(*this); std::string::operator=(s); }
        return *this;
    }
    SecureString& operator=(std::string&& s)
    {
        if (this != &s) { secmem::wipe(*this); std::string::operator=(std::move(s)); }
        return *this;
    }
    SecureString& operator=(const char* s)
    {
        secmem::wipe(*this);
        std::string::operator=(s);
        return *this;
    }

    void wipe() { secmem::wipe(*this); }
};
