#include "games/DigitInk.hpp"

#include <algorithm>

namespace digitink {

int digitFor(const std::string& ch)
{
    if (ch.size() != 1) return 0;
    const char c = ch[0];
    if (c >= '1' && c <= '9') return c - '0';
    switch (c) {
    case 'l': case 'I': case '|': case '!': case 'i': return 1;
    case 'z': case 'Z': return 2;
    case 'S': case 's': return 5;
    case 'b': case 'G': return 6;
    case 'T': return 7;
    case 'B': return 8;
    case 'g': case 'q': return 9;
    default: return 0;
    }
}

int read(const hw::Recognizer& rec, const std::vector<hw::Stroke>& pixels)
{
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (const hw::Stroke& s : pixels)
        for (const hw::P& p : s) {
            x0 = std::min(x0, p.x); x1 = std::max(x1, p.x);
            y0 = std::min(y0, p.y); y1 = std::max(y1, p.y);
        }
    if (x0 > x1) return 0;
    // A digit stands about 1.45 line units tall (capital height), from the
    // baseline (y = 0) up. Very flat ink is scaled by its width instead.
    const float h = std::max({y1 - y0, (x1 - x0) * 0.6f, 6.0f});
    const float k = 1.45f / h;
    std::vector<hw::Stroke> line;
    for (const hw::Stroke& s : pixels) {
        if (s.empty()) continue;
        hw::Stroke t;
        for (const hw::P& p : s) t.push_back({(p.x - x0) * k, (p.y - y1) * k});
        if (t.size() == 1) t.push_back({t[0].x + 0.01f, t[0].y});
        line.push_back(std::move(t));
    }
    if (line.empty()) return 0;
    // The best candidate that is a digit; a true digit wins over a
    // look-alike that ranks only a little better.
    const std::vector<hw::Candidate> cands = rec.classify(line, 40);
    int lookAlike = 0;
    float lookCost = 0;
    for (const hw::Candidate& c : cands) {
        const int d = digitFor(c.ch);
        if (!d) continue;
        if (c.ch[0] >= '1' && c.ch[0] <= '9') {
            if (lookAlike && c.cost > lookCost * 1.25f + 0.05f) return lookAlike;
            return d;
        }
        if (!lookAlike) { lookAlike = d; lookCost = c.cost; }
    }
    return lookAlike;
}

} // namespace digitink
