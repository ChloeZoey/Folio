#pragma once
// Word-wrapped layout of UTF-8 text for the editor: splits text into lines
// that fit a width, and maps between byte offsets and (line, x) positions.

#include <string>
#include <vector>

#include "core/SecureMem.hpp"

class Gfx;

class TextLayout {
public:
    struct Line {
        size_t start, end;   // byte range, excluding any trailing '\n'
    };

    // Recomputes only when the text, width or scale changed.
    void update(const Gfx& g, const std::string& text, float width, float scale);

    const std::vector<Line>& lines() const { return lines_; }
    int lineOf(size_t offset) const;
    float xOf(const Gfx& g, const std::string& text, size_t offset) const;
    // Byte offset on `line` closest to horizontal position x.
    size_t offsetAt(const Gfx& g, const std::string& text, int line, float x) const;

private:
    std::vector<Line> lines_;
    SecureString text_;   // a copy of what was laid out (it may be a password): wipes itself
    float width_ = -1, scale_ = -1;
};
