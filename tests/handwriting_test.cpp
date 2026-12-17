// Host tests for the handwriting recognizer: a synthetic "writer" produces
// messy versions of the built-in shapes (slant, size, drift, wobble, jitter,
// spacing, random stroke order/direction) and we check what comes back.
// Because the writer draws from the same shapes the recognizer knows, this
// tests segmentation, scale adaptation and word decoding more than real-world
// accuracy; real handwriting needs testing on the console.
#include "hw/Handwriting.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <map>
#include <random>
#include <string>
#include <vector>

using namespace hw;

static std::mt19937 rng(getenv("HWSEED") ? (unsigned)atoi(getenv("HWSEED")) : 12345u);
static std::vector<Stroke> lastInk;
static float uni(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); }
static float gauss(float s) { return std::normal_distribution<float>(0, s)(rng); }

struct Writer {
    const Recognizer& rec;
    float messiness = 1.0f;

    std::vector<Stroke> write(const std::string& text) {
        std::vector<Stroke> out;
        const float scale = uni(0.85f, 1.2f);
        const float shear = uni(-0.15f, 0.25f) * messiness;
        float drift = uni(-0.15f, 0.15f);
        float x = uni(0, 0.5f);
        for (char ch : text) {
            if (ch == ' ') { x += uni(0.9f, 1.3f); continue; }
            std::vector<Stroke> glyph;
            std::string c(1, ch);
            if (ch == '.') glyph = {{{0, -0.04f}, {0.03f, -0.02f}}};
            else if (ch == ',') glyph = {{{0.06f, -0.06f}, {0.03f, 0.08f}, {-0.02f, 0.2f}}};
            else if (ch == '\'') glyph = {{{0.05f, -1.42f}, {0.02f, -1.15f}}};
            else if (ch == ':') glyph = {{{0, -0.82f}, {0.03f, -0.8f}}, {{0, -0.05f}, {0.03f, -0.03f}}};
            else {
                std::vector<const Recognizer::Shape*> v;
                for (const auto& s : rec.builtinShapes()) if (s.ch == c) v.push_back(&s);
                if (v.empty()) { printf("no shape for %c\n", ch); continue; }
                glyph = v[rng() % v.size()]->strokes;
            }
            // Per-character variation, then the word's slant, size and drift.
            const float cs = uni(0.92f, 1.08f), rot = uni(-0.06f, 0.06f) * messiness;
            float gx0 = 1e9f, gx1 = -1e9f;
            for (auto& s : glyph) for (auto& p : s) { gx0 = std::min(gx0, p.x); gx1 = std::max(gx1, p.x); }
            const float phase = uni(0, 6.28f), wob = 0.03f * messiness;
            for (auto& s : glyph) {
                Stroke st;
                for (size_t k = 0; k < s.size(); k++) {
                    float px = (s[k].x - gx0) * cs, py = s[k].y * cs;
                    const float rx = px * std::cos(rot) - py * std::sin(rot), ry = px * std::sin(rot) + py * std::cos(rot);
                    px = rx + wob * std::sin(phase + k * 0.4f) + gauss(0.012f * messiness);
                    py = ry + wob * std::cos(phase + k * 0.33f) + gauss(0.012f * messiness);
                    px -= shear * py;
                    st.push_back({(x + px) * scale, (py + drift) * scale});
                }
                if (rng() % 2) std::reverse(st.begin(), st.end());
                out.push_back(st);
            }
            // Strokes of one letter come out in a random order.
            std::shuffle(out.end() - (long)glyph.size(), out.end(), rng);
            x += (gx1 - gx0) * cs + uni(0.16f, 0.34f);
            drift += uni(-0.03f, 0.03f);
        }
        return out;
    }
};

int main()
{
    int fails = 0;
    auto check = [&](bool ok, const char* what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } };
    Recognizer rec;
    if (FILE* f = fopen("romfs/words.txt", "rb")) {
        std::string data;
        char buf[65536];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) data.append(buf, n);
        fclose(f);
        rec.lexicon().setDictionary(std::move(data));
    }
    printf("dictionary: %zu words\n", rec.lexicon().dictionarySize());
    check(rec.lexicon().rank("zebra") == 1 && rec.lexicon().rank("the") == 2 && rec.lexicon().rank("zxqv") == 0 &&
          rec.lexicon().rank("a") >= 1 && rec.lexicon().rank("zzzzzzzzzzzz") == 0, "lexicon lookups");

    // --- Clean shapes classify as themselves -------------------------------
    int clean = 0, cleanTotal = 0;
    for (const auto& s : rec.builtinShapes()) {
        auto c = rec.classify(s.strokes);
        cleanTotal++;
        if (c[0].ch == s.ch) clean++;
        else printf("  clean %s -> %s (%.2f) vs %s\n", s.ch.c_str(), c[0].ch.c_str(), c[0].cost,
                    [&] { for (auto& k : c) if (k.ch == s.ch) { static char b[32]; snprintf(b, 32, "%.2f", k.cost); return (const char*)b; } return "absent"; }());
    }
    printf("clean shapes: %d/%d\n", clean, cleanTotal);

    // --- Segmentation details ------------------------------------------------
    {
        // "it" with the i dotted after the t was written.
        const auto& sh = rec.builtinShapes();
        auto find = [&](const char* ch) { for (auto& s : sh) if (s.ch == ch) return s.strokes; return std::vector<Stroke>{}; };
        auto i = find("i"), t = find("t");
        std::vector<Stroke> ink{i[0]};
        for (auto s : t) { for (auto& p : s) p.x += 0.35f; ink.push_back(s); }
        ink.push_back(i[1]);   // the dot, last
        Result r = rec.recognize(ink);
        check(r.text == "it", "dot added after the next letter still joins the i");
        printf("  'it' with late dot -> \"%s\"\n", r.text.c_str());
    }

    // --- Keyboard suggestions -------------------------------------------------
    {
        auto show = [](const char* label, const std::vector<std::string>& v) {
            printf("  %-14s", label);
            for (auto& w : v) printf(" %s", w.c_str());
            printf("\n");
        };
        const auto th = rec.lexicon().complete("th", 3);
        const auto wo = rec.lexicon().complete("wo", 3);
        const auto ap = rec.lexicon().complete("appoi", 3);
        const auto teh = rec.lexicon().corrections("teh", 3);
        const auto freind = rec.lexicon().corrections("freind", 3);
        show("th ->", th);
        show("wo ->", wo);
        show("appoi ->", ap);
        show("teh ~>", teh);
        show("freind ~>", freind);
        check(th.size() == 3 && th[0] == "the", "'th' completes to 'the' first");
        check(!ap.empty() && ap[0] == "appointment", "'appoi' completes to 'appointment'");
        check(std::find(teh.begin(), teh.end(), "the") != teh.end(), "'teh' corrects to 'the'");
        check(std::find(freind.begin(), freind.end(), "friend") != freind.end(), "'freind' corrects to 'friend'");
        Lexicon lx;
        lx.learnText("Zorblax zorblax zorblax");
        check(!lx.complete("zo", 1).empty() && lx.complete("zo", 1)[0] == "zorblax", "learned words are suggested");
        check(lx.complete("zorblax", 3).empty(), "a complete word isn't suggested as its own completion");
    }

    // --- Learning a personal letter shape -----------------------------------
    {
        // Someone's personal 'k' happens to look like a triangle with a tail.
        std::vector<Stroke> odd{{{0, 0}, {0.4f, -1}, {0.8f, 0}, {0, 0}}, {{0.8f, -0.1f}, {1.0f, 0}}};
        const std::string before = rec.classify(odd)[0].ch;
        Recognizer taught;
        taught.addSample("k", odd);
        Recognizer reloaded;
        reloaded.loadSamples(taught.saveSamples());
        check(reloaded.sampleCount() == 1, "samples survive save/load");
        check(before != "k" && reloaded.classify(odd)[0].ch == "k", "taught shape is recognized after reload");
        printf("  odd 'k' read as '%s' before teaching, '%s' after\n", before.c_str(), reloaded.classify(odd)[0].ch.c_str());
        Lexicon lx;
        lx.learnText("Zorblax met Quuxa, zorblax!");
        Lexicon lx2;
        lx2.load(lx.save());
        check(lx2.rank("zorblax") == 2 && lx2.rank("quuxa") == 2 && lx2.rank("met") == 2 && lx2.rank("unseen") == 0,
              "learned words survive save/load");
    }

    // --- Words and phrases ---------------------------------------------------
    const char* words[] = {"hello", "world", "Hello", "The", "quick", "brown", "fox", "jumps", "over", "lazy", "dog",
                           "pocket", "meeting", "Call mom", "buy milk", "12:30", "2026", "May 5", "I am", "Okay!",
                           "why?", "e-mail", "don't", "end.", "a, b", "ZOO", "PDA", "x+y=z", "Sam & Max", "zebra",
                           "quartz", "jinx", "vexed", "glyph", "Wyoming", "8675309", "3.14", "Sunday", "pick up kids"};
    Writer w{rec};
    int ok = 0, total = 0;
    std::map<std::string, int> wrong;
    for (const char* word : words) {
        int good = 0;
        for (int trial = 0; trial < 12; trial++) {
            lastInk = w.write(word);
            Result r = rec.recognize(lastInk, false);
            bool hit = r.text == word;
            if (!hit) for (auto& a : r.alternatives) hit |= a == word && false;
            good += hit;
            if (!hit && wrong[word]++ < 2) printf("  %-12s -> %-12s alts:", word, r.text.c_str());
            if (!hit && wrong[word] <= 2) {
                for (auto& a : r.alternatives) printf(" [%s]", a.c_str());
                printf("\n     ");
                if (getenv("HWDEBUG") && std::string(word) == getenv("HWDEBUG")) {
                    for (auto& s : lastInk) {
                        float x0=1e9,x1=-1e9,y0=1e9,y1=-1e9;
                        for (auto& p : s) { x0=std::min(x0,p.x); x1=std::max(x1,p.x); y0=std::min(y0,p.y); y1=std::max(y1,p.y); }
                        printf("\n        stroke x %.2f..%.2f y %.2f..%.2f", x0, x1, y0, y1);
                    }
                }
                for (auto& g : r.groups) {
                    printf(" %s{", g.spaceBefore ? "| " : "");
                    for (size_t k = 0; k < g.cands.size() && k < 3; k++) printf("%s%s:%.2f", k ? " " : "", g.cands[k].ch.c_str(), g.cands[k].cost);
                    printf(" h%.2f}", g.bottom - g.top);
                }
                printf("\n");
            }
        }
        ok += good;
        total += 12;
    }
    const float acc = 100.0f * ok / total;
    printf("words exact: %d/%d (%.1f%%)\n", ok, total, acc);
    check(acc >= 85.0f, "word accuracy on synthetic writing >= 85%");
    printf(fails ? "handwriting: %d FAILED\n" : "handwriting: all passed\n", fails);
    return fails != 0;
}
