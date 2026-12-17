#pragma once
// Minimal UTF-8 helpers. Text is stored as UTF-8; cursor positions are byte
// offsets that always sit on a character boundary.

#include <3ds/types.h>
#include <string>

namespace utf8 {

inline bool isContinuation(unsigned char c) { return (c & 0xC0) == 0x80; }

// Byte offset of the next / previous character boundary.
inline size_t next(const std::string& s, size_t i)
{
    if (i >= s.size()) return s.size();
    i++;
    while (i < s.size() && isContinuation((unsigned char)s[i])) i++;
    return i;
}

inline size_t prev(const std::string& s, size_t i)
{
    if (i == 0) return 0;
    i--;
    while (i > 0 && isContinuation((unsigned char)s[i])) i--;
    return i;
}

// Decodes the code point at byte offset i (invalid bytes decode as U+FFFD).
inline u32 decode(const std::string& s, size_t i, size_t* len = nullptr)
{
    const unsigned char c = (unsigned char)s[i];
    u32 cp;
    size_t n;
    if (c < 0x80) { cp = c; n = 1; }
    else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; n = 2; }
    else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; n = 3; }
    else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; n = 4; }
    else { if (len) *len = 1; return 0xFFFD; }
    if (i + n > s.size()) { if (len) *len = 1; return 0xFFFD; }
    for (size_t k = 1; k < n; k++) {
        const unsigned char cc = (unsigned char)s[i + k];
        if (!isContinuation(cc)) { if (len) *len = 1; return 0xFFFD; }
        cp = (cp << 6) | (cc & 0x3F);
    }
    if (len) *len = n;
    return cp;
}

inline size_t length(const std::string& s)   // in characters
{
    size_t n = 0;
    for (size_t i = 0; i < s.size(); i = next(s, i)) n++;
    return n;
}

} // namespace utf8
