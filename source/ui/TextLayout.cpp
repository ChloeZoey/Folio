#include "ui/TextLayout.hpp"

#include <algorithm>
#include <cmath>

#include "core/Utf8.hpp"
#include "ui/Gfx.hpp"

void TextLayout::update(const Gfx& g, const std::string& text, float width, float scale)
{
    if (text == text_ && width == width_ && scale == scale_ && !lines_.empty()) return;
    text_ = text;
    width_ = width;
    scale_ = scale;
    lines_.clear();

    size_t lineStart = 0;
    size_t lastBreak = std::string::npos;   // byte after the last space on this line
    float x = 0;
    for (size_t i = 0; i < text.size();) {
        size_t n = 1;
        const u32 cp = utf8::decode(text, i, &n);
        if (cp == '\n') {
            lines_.push_back({lineStart, i});
            i += n;
            lineStart = i;
            lastBreak = std::string::npos;
            x = 0;
            continue;
        }
        const float w = g.charWidth(cp, scale);
        if (x + w > width && i > lineStart) {
            // Wrap at the last space if there was one, else mid-word.
            size_t cut = (lastBreak != std::string::npos && lastBreak > lineStart) ? lastBreak : i;
            lines_.push_back({lineStart, cut});
            lineStart = cut;
            lastBreak = std::string::npos;
            x = g.measure(text, lineStart, i, scale);
            continue;   // re-measure this character on the new line
        }
        x += w;
        i += n;
        if (cp == ' ') lastBreak = i;
    }
    lines_.push_back({lineStart, text.size()});
}

int TextLayout::lineOf(size_t offset) const
{
    for (int i = (int)lines_.size() - 1; i >= 0; i--) {
        if (offset >= lines_[i].start) return i;
    }
    return 0;
}

float TextLayout::xOf(const Gfx& g, const std::string& text, size_t offset) const
{
    const Line& l = lines_[lineOf(offset)];
    return g.measure(text, l.start, std::min(offset, l.end), scale_);
}

size_t TextLayout::offsetAt(const Gfx& g, const std::string& text, int line, float x) const
{
    if (lines_.empty()) return 0;
    line = std::max(0, std::min(line, (int)lines_.size() - 1));
    const Line& l = lines_[line];
    float cx = 0;
    size_t i = l.start;
    while (i < l.end) {
        size_t n = 1;
        float w = g.charWidth(utf8::decode(text, i, &n), scale_);
        if (cx + w * 0.5f > x) break;
        cx += w;
        i += n;
    }
    return i;
}
