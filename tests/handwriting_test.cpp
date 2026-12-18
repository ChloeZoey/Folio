// Host tests for the handwriting recognizer: a synthetic "writer" produces
// messy versions of the built-in shapes (slant, size, drift, wobble, jitter,
// spacing, random stroke order/direction) and we check what comes back.
// Because the writer draws from the same shapes the recognizer knows, this
// tests segmentation, scale adaptation and word decoding more than real-world
// accuracy; real handwriting needs testing on the console.
#include "hw/Handwriting.hpp"
#include "hw/Pad.hpp"

#include <algorithm>
#include <cmath>
#include <dirent.h>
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
    // "Console" mode: like the real pad. Any size and position (not on the
    // guide lines), 60 Hz touch samples (sparse on fast strokes), whole
    // pixels, and clipped to the pad. Pad pixels: x-height guide = 32 px,
    // baseline 98 px below the pad top, 44 px above its bottom.
    bool console = false;

    // What the touch screen reports for a pen moving along `s` (line units).
    Stroke touchSample(const Stroke& s) {
        const float px = 1.0f / 32;                       // one pixel
        const float step = uni(2.5f, 7.0f) * px;          // pen speed / 60 Hz
        Stroke out;
        auto emit = [&](P p) {
            p.x = std::round(p.x / px + gauss(0.4f)) * px;
            p.y = std::round(p.y / px + gauss(0.4f)) * px;
            p.y = std::min(std::max(p.y, -98 * px), 44 * px);
            if (out.empty() || std::fabs(out.back().x - p.x) + std::fabs(out.back().y - p.y) >= px) out.push_back(p);
        };
        emit(s[0]);
        float carry = 0;
        for (size_t i = 1; i < s.size(); i++) {
            const float dx = s[i].x - s[i - 1].x, dy = s[i].y - s[i - 1].y, d = std::hypot(dx, dy);
            float t = step - carry;
            while (t <= d) { emit({s[i - 1].x + dx * t / d, s[i - 1].y + dy * t / d}); t += step; }
            carry = d - (t - step);
        }
        emit(s.back());
        if (out.size() == 1) out.push_back({out[0].x + 0.6f * px, out[0].y + 0.6f * px});
        return out;
    }

    std::vector<Stroke> write(const std::string& text) {
        std::vector<Stroke> out;
        // On the console the ink has to fit the pad: 98 px above the guide
        // baseline and 44 px below it (x-height guide 32 px), i.e. -3.06..1.37.
        const float scale = console ? uni(0.7f, 2.1f) : uni(0.85f, 1.2f);
        const float shear = uni(-0.15f, 0.25f) * messiness;
        float drift = console ? uni(-3.0f + 1.5f * scale, 1.3f - 0.55f * scale) / scale : uni(-0.15f, 0.15f);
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
                if (console) st = touchSample(st);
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

// Scores the recognizer on samples recorded on the console (Settings >
// Advanced > Handwriting samples): HWSAMPLES=path, where path is a samples
// file or a folder of them (hw-samples/, one file per writer); several can
// be given separated by ':'. Lines are "word<TAB>x,y x,y|x,y ..." with an
// optional third field (point times) that is ignored; lines starting with
// '#' are headers ("# hw-samples writer=Sam hand=left next=12").
struct SampleScore { int ok = 0, total = 0; };

static void scoreFile(const Recognizer& rec, const std::string& path, std::map<std::string, SampleScore>& byHand)
{
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) { printf("can't open %s\n", path.c_str()); return; }
    static char line[1 << 20];
    SampleScore sc;
    std::string hand = "?";
    printf("%s\n", path.c_str());
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#') {
            if (const char* h = strstr(line, " hand=")) hand = std::string(h + 6, strcspn(h + 6, " \r\n"));
            continue;
        }
        char* tab = strchr(line, '\t');
        if (!tab) continue;
        *tab = 0;
        const std::string want = line;
        std::vector<Stroke> ink(1);
        for (char* p = tab + 1; *p && *p != '\n' && *p != '\r' && *p != '\t';) {
            if (*p == '|') { ink.emplace_back(); p++; continue; }
            if (*p == ' ') { p++; continue; }
            int x, y, n;
            if (sscanf(p, "%d,%d%n", &x, &y, &n) != 2) break;
            ink.back().push_back(hwpad::toLine((float)x, (float)y));
            p += n;
        }
        ink.erase(std::remove_if(ink.begin(), ink.end(), [](const Stroke& s) { return s.empty(); }), ink.end());
        if (ink.empty()) continue;
        // HWCLASSIFY=1: one character each, already on the guide lines;
        // scores the character classifier alone.
        Result r;
        if (getenv("HWCLASSIFY")) r.text = rec.classify(ink)[0].ch;
        else r = rec.recognize(ink, false);
        sc.ok += r.text == want;
        sc.total++;
        if (r.text != want) {
            printf("  %-14s -> %s\n", want.c_str(), r.text.c_str());
            if (getenv("HWVERBOSE")) {
                printf("     xh %.2f:", r.xHeight);
                for (auto& g : r.groups) {
                    printf(" %s{", g.spaceBefore ? "| " : "");
                    for (size_t k = 0; k < g.cands.size() && k < 3; k++) printf("%s%s:%.2f", k ? " " : "", g.cands[k].ch.c_str(), g.cands[k].cost);
                    printf(" h%.2f}", g.bottom - g.top);
                }
                printf("\n");
            }
        }
    }
    fclose(f);
    printf("  %d/%d right\n", sc.ok, sc.total);
    byHand[hand].ok += sc.ok;
    byHand[hand].total += sc.total;
}

static void scoreSamples(const Recognizer& rec, const char* paths)
{
    std::vector<std::string> files;
    std::string all = paths;
    for (size_t pos = 0; pos <= all.size();) {
        size_t end = all.find(':', pos);
        if (end == std::string::npos) end = all.size();
        std::string p = all.substr(pos, end - pos);
        pos = end + 1;
        if (p.empty()) continue;
        if (DIR* d = opendir(p.c_str())) {
            std::vector<std::string> names;
            while (dirent* e = readdir(d)) {
                const std::string n = e->d_name;
                if (n.size() > 4 && n.compare(n.size() - 4, 4, ".txt") == 0) names.push_back(p + "/" + n);
            }
            closedir(d);
            std::sort(names.begin(), names.end());
            files.insert(files.end(), names.begin(), names.end());
        } else {
            files.push_back(p);
        }
    }
    std::map<std::string, SampleScore> byHand;
    for (const auto& f : files) scoreFile(rec, f, byHand);
    SampleScore sum;
    for (const auto& [hand, sc] : byHand) {
        if (byHand.size() > 1) printf("hand %-5s: %d/%d right\n", hand.c_str(), sc.ok, sc.total);
        sum.ok += sc.ok;
        sum.total += sc.total;
    }
    printf("recorded samples: %d/%d right (%zu file%s)\n", sum.ok, sum.total, files.size(), files.size() == 1 ? "" : "s");
}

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
    if (const char* sp = getenv("HWSAMPLES")) { scoreSamples(rec, sp); return 0; }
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
    for (int mode = 0; mode < 2; mode++) {
        Writer w{rec};
        w.console = mode == 1;
        printf(mode ? "-- console-like writing (any size/position, 60 Hz pixels) --\n" : "-- neat writing on the guide lines --\n");
        int ok = 0, total = 0;
        std::map<std::string, int> wrong;
        for (const char* word : words) {
            for (int trial = 0; trial < 12; trial++) {
                lastInk = w.write(word);
                Result r = rec.recognize(lastInk, false);
                const bool hit = r.text == word;
                ok += hit;
                total++;
                if (!hit && wrong[word]++ < 1 && getenv("HWVERBOSE")) {
                    printf("  %-12s -> %-12s alts:", word, r.text.c_str());
                    for (auto& a : r.alternatives) printf(" [%s]", a.c_str());
                    printf("\n     ");
                    for (auto& g : r.groups) {
                        printf(" %s{", g.spaceBefore ? "| " : "");
                        for (size_t k = 0; k < g.cands.size() && k < 3; k++) printf("%s%s:%.2f", k ? " " : "", g.cands[k].ch.c_str(), g.cands[k].cost);
                        printf(" h%.2f}", g.bottom - g.top);
                    }
                    printf("\n");
                }
            }
        }
        const float acc = 100.0f * ok / total;
        printf("words exact: %d/%d (%.1f%%)\n", ok, total, acc);
        check(acc >= 85.0f, mode ? "console-like word accuracy >= 85%" : "neat word accuracy >= 85%");
    }
    printf(fails ? "handwriting: %d FAILED\n" : "handwriting: all passed\n", fails);
    return fails != 0;
}
