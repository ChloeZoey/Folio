#include "ui/EditMath.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace editmath {

bool isWordByte(unsigned char c) { return c >= 0x80 || isalnum(c) || c == '\''; }

void wordAt(const std::string& text, size_t pos, size_t& start, size_t& end)
{
    pos = std::min(pos, text.size());
    size_t p = pos;
    // Between words: prefer the one just before, then the one after.
    if ((p == text.size() || !isWordByte((unsigned char)text[p])) && (p == 0 || !isWordByte((unsigned char)text[p - 1]))) {
        size_t b = p;
        while (b > 0 && !isWordByte((unsigned char)text[b - 1]) && text[b - 1] != '\n') b--;
        if (b > 0 && isWordByte((unsigned char)text[b - 1])) {
            p = b;
        } else {
            size_t a = p;
            while (a < text.size() && !isWordByte((unsigned char)text[a])) a++;
            if (a == text.size()) { start = end = pos; return; }
            p = a;
        }
    }
    start = end = p;
    while (start > 0 && isWordByte((unsigned char)text[start - 1])) start--;
    while (end < text.size() && isWordByte((unsigned char)text[end])) end++;
}

size_t prevWordStart(const std::string& text, size_t pos)
{
    pos = std::min(pos, text.size());
    while (pos > 0 && !isWordByte((unsigned char)text[pos - 1])) pos--;
    while (pos > 0 && isWordByte((unsigned char)text[pos - 1])) pos--;
    return pos;
}

size_t nextWordEnd(const std::string& text, size_t pos)
{
    while (pos < text.size() && !isWordByte((unsigned char)text[pos])) pos++;
    while (pos < text.size() && isWordByte((unsigned char)text[pos])) pos++;
    return pos;
}

std::string cleanPaste(const std::string& text, bool multiLine, size_t room)
{
    std::string out;
    size_t chars = 0;
    for (size_t i = 0; i < text.size() && chars < room;) {
        const unsigned char c = (unsigned char)text[i];
        size_t n = 1;
        if (c >= 0xF0) n = 4;
        else if (c >= 0xE0) n = 3;
        else if (c >= 0xC0) n = 2;
        else if (c >= 0x80) { i++; continue; }   // a stray continuation byte
        if (i + n > text.size()) break;
        bool ok = true;
        for (size_t k = 1; k < n; k++) ok = ok && ((unsigned char)text[i + k] & 0xC0) == 0x80;
        if (!ok) { i++; continue; }
        if (c == '\r') {
            i++;
            continue;
        }
        if (c == '\n') {
            out += multiLine ? '\n' : ' ';
        } else if (c == '\t') {
            out += ' ';
        } else if (c < 0x20 || c == 0x7F) {
            i++;
            continue;
        } else {
            out.append(text, i, n);
        }
        i += n;
        chars++;
    }
    return out;
}

// ------------------------------------------------------------ UndoHistory

void UndoHistory::before(const std::string& text, size_t cursor, Kind kind, double now)
{
    const bool continues = open_ && kind != Other && kind == kind_ && now - last_ < kPause;
    last_ = now;
    kind_ = kind;
    open_ = kind != Other;
    redo_.clear();   // a new change: what was undone can't come back
    if (continues) return;
    undo_.push_back(Snap{SecureString(text), cursor});
    if (undo_.size() > kMaxSteps) undo_.erase(undo_.begin());
}

bool UndoHistory::undo(std::string& text, size_t& cursor)
{
    if (undo_.empty()) return false;
    redo_.push_back(Snap{SecureString(text), cursor});
    Snap& s = undo_.back();
    text = s.text;
    cursor = std::min(s.cursor, text.size());
    undo_.pop_back();
    open_ = false;
    return true;
}

bool UndoHistory::redo(std::string& text, size_t& cursor)
{
    if (redo_.empty()) return false;
    undo_.push_back(Snap{SecureString(text), cursor});
    Snap& s = redo_.back();
    text = s.text;
    cursor = std::min(s.cursor, text.size());
    redo_.pop_back();
    open_ = false;
    return true;
}

void UndoHistory::clear()
{
    undo_.clear();
    redo_.clear();
    open_ = false;
}

// ---------------------------------------------------------- ShakeDetector

void ShakeDetector::reset() { *this = ShakeDetector(); }

bool ShakeDetector::feed(float x, float y, float z, float dt)
{
    if (!init_) {
        init_ = true;
        gx_ = x; gy_ = y; gz_ = z;
        return false;
    }
    t_ += dt;
    if (cooldown_ > 0) cooldown_ -= dt;
    // Gravity: a slow average (about 0.4 s), so tilting isn't a jolt.
    const float k = std::min(1.0f, dt / 0.4f);
    gx_ += (x - gx_) * k; gy_ += (y - gy_) * k; gz_ += (z - gz_) * k;
    const float ex = x - gx_, ey = y - gy_, ez = z - gz_;
    const float mag = std::sqrt(ex * ex + ey * ey + ez * ez);
    if (t_ < kWarmup) return false;
    if (mag < kCalm) { armed_ = true; return false; }
    if (mag < kJolt) return false;

    const float dot = ex * dx_ + ey * dy_ + ez * dz_;   // against the last jolt's direction
    const bool reversed = count_ > 0 && dot < -0.3f * mag;
    if (!armed_ && !reversed) return false;   // still the same jolt
    armed_ = false;
    if (reversed && t_ - lastJolt_ <= kMaxGap) count_++;
    else count_ = 1;
    lastJolt_ = t_;
    dx_ = ex / mag; dy_ = ey / mag; dz_ = ez / mag;
    if (count_ >= kJolts && cooldown_ <= 0) {
        count_ = 0;
        cooldown_ = kCooldown;
        return true;
    }
    return false;
}

} // namespace editmath
