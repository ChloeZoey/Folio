// Builds the handwriting recognizer's data-derived letter shapes
// (source/hw/UjiGlyphs.inc) from the UJI Pen Characters (Version 2) dataset:
// online pen trajectories of isolated characters by 60 writers, CC BY 4.0,
// https://archive.ics.uci.edu/dataset/177/uji+pen+characters+version+2
// (Prat, Castro, Llorens, Marzal and Vilar; doi:10.24432/C5FG8S).
//
// Only the 40 writers of the dataset's "trn" half are used for the shapes, so
// its 20 "tst" writers stay unseen and can measure the recognizer honestly:
// --eval writes their characters, and words made of their characters, as
// recorded-samples files for tests/handwriting_test (HWSAMPLES=...).
//
// For each character the trn samples are placed on the writing line (the
// dataset has no line, so each sample is scaled to the character's usual
// extent, taken from the hand-made shapes in GlyphData.inc), turned into $P
// point clouds, and clustered (k-medoids on the recognizer's own distance);
// the medoids, i.e. real samples that best stand for the common ways of
// writing the character, become templates.
//
// Build and run: tools/gen_uji.sh <path to ujipenchars2.txt> (see there).
#include "hw/Handwriting.hpp"
#include "hw/Pad.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace hw;

struct Sample { std::string ch, writer; bool trn; std::vector<Stroke> strokes; };

// Characters taken from the dataset: those the recognizer knows by shape.
// (Small marks . , ' : ; " are recognized by size and position instead.)
static bool wanted(const std::string& c)
{
    return c.size() == 1 && (isalnum((unsigned char)c[0]) || strchr("!?()@", c[0]));
}

static std::vector<Sample> load(const char* path)
{
    std::ifstream in(path);
    if (!in) { fprintf(stderr, "can't read %s\n", path); exit(1); }
    std::vector<Sample> out;
    std::string line;
    while (std::getline(in, line)) {
        if (line.compare(0, 5, "WORD ") != 0) continue;
        std::istringstream h(line.substr(5));
        std::string ch, id;
        h >> ch >> id;
        Sample s;
        s.ch = ch;
        s.writer = id.substr(0, id.rfind('-'));
        s.trn = id.compare(0, 4, "trn_") == 0;
        std::getline(in, line);
        int n = 0;
        if (sscanf(line.c_str(), " NUMSTROKES %d", &n) != 1) continue;
        for (int k = 0; k < n && std::getline(in, line); k++) {
            const size_t hash = line.find('#');
            if (hash == std::string::npos) break;
            std::istringstream pts(line.substr(hash + 1));
            Stroke st;
            float x, y;
            while (pts >> x >> y)
                if (st.empty() || st.back().x != x || st.back().y != y) st.push_back({x, y});
            if (!st.empty()) s.strokes.push_back(st);
        }
        if (!s.strokes.empty() && wanted(s.ch)) out.push_back(std::move(s));
    }
    return out;
}

struct Extent { float top, bottom; };

// Places a sample on the writing line: scaled to the character's usual
// height, left edge at x = 0. False if it can't be (a flat or empty sample).
static bool place(Sample& s, const Extent& e)
{
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (auto& st : s.strokes)
        for (auto& p : st) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
    if (y1 - y0 < 1e-3f || (y1 - y0) < 0.15f * (x1 - x0)) return false;
    const float k = (e.bottom - e.top) / (y1 - y0);
    for (auto& st : s.strokes)
        for (auto& p : st) { p.x = (p.x - x0) * k; p.y = e.top + (p.y - y0) * k; }
    return true;
}

// k-medoids (greedy build, then swaps) on a distance matrix; returns indices.
static std::vector<int> kMedoids(const std::vector<std::vector<float>>& d, int k)
{
    const int n = (int)d.size();
    k = std::min(k, n);
    std::vector<int> med;
    std::vector<float> nearest(n, 1e9f);
    auto total = [&](const std::vector<int>& m) {
        float sum = 0;
        for (int i = 0; i < n; i++) {
            float b = 1e9f;
            for (int j : m) b = std::min(b, d[i][j]);
            sum += b;
        }
        return sum;
    };
    for (int round = 0; round < k; round++) {
        int best = -1;
        float bestSum = 1e18f;
        for (int c = 0; c < n; c++) {
            if (std::find(med.begin(), med.end(), c) != med.end()) continue;
            float sum = 0;
            for (int i = 0; i < n; i++) sum += std::min(nearest[i], d[i][c]);
            if (sum < bestSum) { bestSum = sum; best = c; }
        }
        med.push_back(best);
        for (int i = 0; i < n; i++) nearest[i] = std::min(nearest[i], d[i][best]);
    }
    float cur = total(med);
    for (bool improved = true; improved;) {
        improved = false;
        for (size_t m = 0; m < med.size(); m++)
            for (int c = 0; c < n; c++) {
                if (std::find(med.begin(), med.end(), c) != med.end()) continue;
                std::vector<int> t = med;
                t[m] = c;
                const float s = total(t);
                if (s < cur - 1e-4f) { cur = s; med = t; improved = true; }
            }
    }
    return med;
}

// Recorded-samples line: pad pixels as the console records them.
static std::string toPixels(const std::vector<Stroke>& ink)
{
    std::string out;
    char buf[32];
    for (size_t s = 0; s < ink.size(); s++) {
        if (s) out += '|';
        int lx = -9999, ly = -9999;
        bool first = true;
        for (const P& p : ink[s]) {
            const int x = (int)std::lround(p.x * hwpad::kXHeight + hwpad::kPadX);
            const int y = (int)std::lround(p.y * hwpad::kXHeight + hwpad::kBaseline);
            if (x == lx && y == ly) continue;
            snprintf(buf, sizeof buf, "%s%d,%d", first ? "" : " ", x, y);
            out += buf;
            first = false;
            lx = x;
            ly = y;
        }
    }
    return out;
}

int main(int argc, char** argv)
{
    const char* data = nullptr;
    const char* incPath = nullptr;
    const char* evalDir = nullptr;
    int k = 4, minCluster = 1;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--inc") && i + 1 < argc) incPath = argv[++i];
        else if (!strcmp(argv[i], "--eval") && i + 1 < argc) evalDir = argv[++i];
        else if (!strcmp(argv[i], "-k") && i + 1 < argc) k = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-m") && i + 1 < argc) minCluster = atoi(argv[++i]);
        else data = argv[i];
    }
    if (!data) {
        fprintf(stderr, "usage: hw_templates ujipenchars2.txt [--inc out.inc] [--eval dir] [-k per-char] [-m min cluster size]\n");
        return 1;
    }

    // Usual extent of each character on the line, from the hand-made shapes.
    Recognizer rec;
    std::map<std::string, std::vector<float>> tops, bottoms;
    for (const auto& sh : rec.builtinShapes()) {
        float y0 = 1e9f, y1 = -1e9f;
        for (auto& st : sh.strokes)
            for (auto& p : st) { y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
        tops[sh.ch].push_back(y0);
        bottoms[sh.ch].push_back(y1);
    }
    auto med = [](std::vector<float> v) { std::sort(v.begin(), v.end()); return v[v.size() / 2]; };
    std::map<std::string, Extent> extent;
    for (auto& kv : tops) extent[kv.first] = {med(kv.second), med(bottoms[kv.first])};

    std::vector<Sample> all = load(data);
    std::vector<Sample> placed;
    for (Sample& s : all)
        if (extent.count(s.ch) && place(s, extent[s.ch])) placed.push_back(s);
    fprintf(stderr, "%zu samples, %zu placed on the line\n", all.size(), placed.size());

    if (incPath) {
        std::map<std::string, std::vector<const Sample*>> byChar;
        for (const Sample& s : placed)
            if (s.trn) byChar[s.ch].push_back(&s);
        std::vector<std::string> labels;
        std::vector<int> out;
        int count = 0;
        for (auto& [ch, v] : byChar) {
            std::vector<std::vector<Recognizer::CPt>> clouds;
            for (auto* s : v) clouds.push_back(Recognizer::normalize(s->strokes));
            std::vector<std::vector<float>> d(v.size(), std::vector<float>(v.size(), 0));
            for (size_t i = 0; i < v.size(); i++)
                for (size_t j = i + 1; j < v.size(); j++) d[i][j] = d[j][i] = Recognizer::match(clouds[i], clouds[j]);
            const int label = (int)labels.size();
            labels.push_back(ch);
            // Only shapes that stand for enough samples: a common way of
            // writing the character, not one writer's quirk.
            const std::vector<int> meds = kMedoids(d, k);
            std::vector<int> members(meds.size(), 0);
            for (size_t i = 0; i < v.size(); i++) {
                size_t best = 0;
                for (size_t j = 1; j < meds.size(); j++)
                    if (d[i][meds[j]] < d[i][meds[best]]) best = j;
                members[best]++;
            }
            for (size_t mi = 0; mi < meds.size(); mi++) {
                if (members[mi] < minCluster) continue;
                const int m = meds[mi];
                // Store the strokes resampled to a few points each (the
                // recognizer resamples again; this only keeps the data small).
                const auto& strokes = v[m]->strokes;
                out.push_back(label);
                out.push_back((int)strokes.size());
                float len = 0;
                for (auto& st : strokes)
                    for (size_t i = 1; i < st.size(); i++) len += std::hypot(st[i].x - st[i - 1].x, st[i].y - st[i - 1].y);
                const float step = std::max(len / 40.0f, 1e-3f);
                for (auto& st : strokes) {
                    Stroke r{st[0]};
                    float acc = 0;
                    for (size_t i = 1; i < st.size(); i++) {
                        acc += std::hypot(st[i].x - st[i - 1].x, st[i].y - st[i - 1].y);
                        if (acc >= step || i + 1 == st.size()) { r.push_back(st[i]); acc = 0; }
                    }
                    out.push_back((int)r.size());
                    for (auto& p : r) { out.push_back((int)std::lround(p.x * 1000)); out.push_back((int)std::lround(p.y * 1000)); }
                }
                count++;
            }
        }
        out.push_back(-1);
        FILE* f = fopen(incPath, "w");
        if (!f) { fprintf(stderr, "can't write %s\n", incPath); return 1; }
        fprintf(f, "// Generated by tools/hw_templates.cpp from UJI Pen Characters (Version 2), CC BY 4.0:\n"
                   "// F. Prat, M. J. Castro, D. Llorens, A. Marzal and J. M. Vilar, doi:10.24432/C5FG8S,\n"
                   "// https://archive.ics.uci.edu/dataset/177/uji+pen+characters+version+2\n"
                   "// (medoids of its 40 trn writers' samples, placed on the writing line). Do not edit by hand.\n"
                   "// Layout as kGlyphData: label index, stroke count, then per stroke: point count, x, y... (x1000); -1 ends.\n");
        fprintf(f, "static const char* const kUjiLabels[] = {");
        for (size_t i = 0; i < labels.size(); i++) fprintf(f, "%s\"%s\"", i ? ", " : "", labels[i].c_str());
        fprintf(f, "};\nstatic const int16_t kUjiData[] = {\n");
        for (size_t i = 0; i < out.size(); i += 16) {
            fprintf(f, "   ");
            for (size_t j = i; j < out.size() && j < i + 16; j++) fprintf(f, " %d,", out[j]);
            fprintf(f, "\n");
        }
        fprintf(f, "};\n");
        fclose(f);
        fprintf(stderr, "%d templates of %zu characters, %zu values\n", count, labels.size(), out.size());
    }

    if (evalDir) {
        // The tst writers' characters one by one, on the guide lines...
        std::map<std::string, std::map<std::string, std::vector<const Sample*>>> byWriter;
        for (const Sample& s : placed)
            if (!s.trn) byWriter[s.writer][s.ch].push_back(&s);
        std::string path = std::string(evalDir) + "/uji_chars.txt";
        FILE* f = fopen(path.c_str(), "w");
        fprintf(f, "# hw-samples writer=uji-tst-chars hand=?\n");
        for (auto& [w, chars] : byWriter)
            for (auto& [ch, v] : chars)
                for (auto* s : v)
                    if (isalnum((unsigned char)ch[0])) fprintf(f, "%s\t%s\n", ch.c_str(), toPixels(s->strokes).c_str());
        fclose(f);

        // ...and words made of them, at varied sizes and spacing.
        static const char* const kWords[] = {
            "the", "of", "and", "to", "in", "is", "you", "that", "it", "he", "was", "for", "on", "are", "with",
            "as", "his", "they", "be", "at", "one", "have", "this", "from", "or", "had", "by", "not", "word",
            "but", "what", "some", "we", "can", "out", "other", "were", "all", "there", "when", "up", "use",
            "your", "how", "said", "each", "she", "which", "do", "their", "time", "if", "will", "way", "about",
            "many", "then", "them", "write", "would", "like", "so", "these", "her", "long", "make", "thing",
            "see", "him", "two", "has", "look", "more", "day", "could", "go", "come", "did", "number", "people",
            "my", "over", "know", "water", "than", "call", "first", "who", "may", "down", "side", "been", "now",
            "find", "quick", "jazz", "box", "very", "get", "zip", "fix", "job", "big", "give", "good", "back",
            "next", "after", "quiz", "milk", "buy", "I", "The", "OK", "Call Mom", "Monday", "Hello", "New York",
            "12", "2026", "42", "3:30", "don't", "I'm", "PDA", "TV"};
        // Three sets: the characters at their usual proportions; "styled",
        // each word with its own proportions (ascenders, capitals and
        // descenders taller or shorter against the x-height); and "tight",
        // styled with letters that touch and overlap.
        for (int styled = 0; styled < 3; styled++) {
        std::mt19937 rng(styled == 2 ? 13 : styled ? 11 : 7);
        auto uni = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
        path = std::string(evalDir) + (styled == 2 ? "/uji_words_tight.txt" : styled ? "/uji_words_styled.txt" : "/uji_words.txt");
        f = fopen(path.c_str(), "w");
        fprintf(f, "# hw-samples writer=uji-tst-words hand=?\n");
        const int nWords = (int)(sizeof kWords / sizeof kWords[0]);
        for (auto& [w, chars] : byWriter) {
            for (int t = 0; t < 30; t++) {
                const std::string word = kWords[rng() % nWords];
                std::vector<Stroke> ink;
                float x = 0;
                bool ok = true;
                // Some people leave wide gaps between letters (and then also
                // between words), some let letters touch or overlap.
                const float gapMax = styled == 2 ? uni(0.0f, 0.2f) : uni(0.25f, 0.85f), gapMin = styled == 2 ? -0.3f : -0.05f;
                const float tall = styled ? uni(1.15f, 1.75f) : 1.45f, deep = styled ? uni(0.3f, 0.75f) : 0.5f;
                auto proportion = [&](float y) { return y < -1 ? -1 + (y + 1) * (tall - 1) / 0.45f : y > 0 ? y * deep / 0.5f : y; };
                for (char c : word) {
                    if (c == ' ') { x += uni(std::max(1.0f, 1.6f * gapMax), 2.0f); continue; }
                    std::vector<Stroke> g;
                    const float cs = uni(0.9f, 1.1f), dy = uni(-0.08f, 0.08f);
                    if (c == ':') g = {{{0, -0.85f}, {0.04f, -0.82f}}, {{0, -0.06f}, {0.04f, -0.03f}}};
                    else if (c == '\'') g = {{{0.05f, -1.45f}, {0.02f, -1.1f}}};
                    else {
                        auto it = chars.find(std::string(1, c));
                        if (it == chars.end()) { ok = false; break; }
                        g = it->second[rng() % it->second.size()]->strokes;
                    }
                    float gx1 = 0;
                    for (auto& st : g)
                        for (auto& p : st) { p.x = x + p.x * cs; p.y = proportion(p.y) * cs + dy; gx1 = std::max(gx1, p.x); }
                    for (auto& st : g) ink.push_back(st);
                    x = gx1 + uni(gapMin, gapMax);
                }
                if (!ok || ink.empty()) continue;
                // Word size and position on the pad (x-height guide = 1).
                float s = uni(0.75f, 1.5f);
                s = std::min(s, 9.0f / x);
                const float base = uni(-0.5f, 0.35f), x0 = uni(0.1f, std::max(0.2f, 9.4f - x * s));
                for (auto& st : ink)
                    for (auto& p : st) { p.x = x0 + p.x * s; p.y = base + p.y * s; }
                fprintf(f, "%s\t%s\n", word.c_str(), toPixels(ink).c_str());
            }
        }
        fclose(f);
        }
        fprintf(stderr, "eval files written to %s\n", evalDir);
    }
    return 0;
}
