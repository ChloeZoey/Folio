#include "hw/Handwriting.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace hw {

namespace {
#include "hw/GlyphData.inc"
#include "hw/UjiGlyphs.inc"

constexpr int kN = 24;               // points per cloud
constexpr int kQuickStep = 2;        // the quick shortlist score uses every other point
constexpr float kInf = 1e9f;

// Tuning (cost units are $P cloud distances; a good match is roughly 0.3-1.0).
constexpr float kExtentWeight = 1.1f;     // per line unit of top/bottom mismatch
constexpr float kExtentSlack = 0.18f;     // mismatch that costs nothing
constexpr float kSpaceGap = 0.85f;        // gap (line units) that means a new word
constexpr float kWeakSpace = 1.4f;        // a gap below this may still be inside a word...
constexpr float kJoinBias = 0.1f;         // ...when reading it as one word costs less than this more
constexpr float kJoinPerGap = 0.3f;       // (and this per line unit of gap above kSpaceGap)
constexpr float kMixPenalty = 0.8f;       // digit next to a letter
constexpr float kCaseUpPenalty = 0.7f;    // capital right after a lowercase letter
constexpr float kCaseDownPenalty = 0.35f; // lowercase after two capitals ("HELlo")
constexpr float kMidPunctPenalty = 0.6f;  // punctuation inside a word
constexpr float kCapStartPenalty = 0.1f;  // a word starting with a capital (when not at a sentence start)
constexpr float kCapTwinPenalty = 0.03f;  // the same for letters whose capital is only bigger (o, s, z...)
constexpr float kLeadPunctPenalty = 0.3f; // a word starting with . , ! ? ; :
constexpr float kOddWordPenalty = 0.3f;   // unknown word with an apostrophe or mixed case inside
constexpr float kOverlapJoin = 0.6f;      // strokes overlapping this much (of the narrower) are one character
constexpr float kOverlapJoin2 = 0.8f;     // ...and atoms overlapping this much
constexpr float kSmallMark = 0.4f;     // strokes smaller than this are marks (. , ' :)
constexpr float kWordBonus = 0.25f;      // known word
constexpr float kWordBonusPerChar = 0.08f;
constexpr float kDictBonus = 0.12f;       // any dictionary word
constexpr float kDictBonusPerChar = 0.05f;
constexpr float kLoneLetterBonus = 0.5f;  // share of that for a single letter other than a or I
constexpr float kRarePunct = 0.15f;      // prior against less common symbols
constexpr float kCharCost = 0.12f;
constexpr float kWidthVariants[] = {0.55f};   // (the shapes from real handwriting cover wider ones)
constexpr float kWidthPenalty = 0.04f;
constexpr float kScaleWordWeight = 0.3f;  // how much known words count when choosing the writing size
constexpr size_t kFull = 16;              // templates given the full $P match (best by the quick score)...
constexpr int kFullPerChar = 3;           // ...at most this many per character
constexpr float kNoDotPenalty = 0.15f;    // an i or j without a dot
constexpr int kBeam = 40;
constexpr int kTopK = 8;
constexpr size_t kMaxSamplesPerChar = 6;

enum Cls { Lower, Upper, Digit, Punct };

Cls clsOf(const std::string& c)
{
    if (c.size() != 1) return Punct;
    const char ch = c[0];
    if (ch >= 'a' && ch <= 'z') return Lower;
    if (ch >= 'A' && ch <= 'Z') return Upper;
    if (ch >= '0' && ch <= '9') return Digit;
    return Punct;
}

bool isLetter(Cls k) { return k == Lower || k == Upper; }

// Letters whose capital is the same shape, only bigger.
bool caseTwin(const std::string& c) { return c.size() == 1 && strchr("ckopsuvwxzlCKOPSUVWXZI", c[0]); }
bool isXHeightLetter(const std::string& c) { return c.size() == 1 && strchr("acemnorsuvwxz", c[0]); }

struct Box {
    float x0 = kInf, y0 = kInf, x1 = -kInf, y1 = -kInf;
    void add(const P& p) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
    void add(const Stroke& s) { for (const P& p : s) add(p); }
    float w() const { return x1 - x0; }
    float h() const { return y1 - y0; }
    float big() const { return std::max(w(), h()); }
};

float median(std::vector<float> v)
{
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

std::string lowerStr(std::string s)
{
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

// Most frequent English words, roughly most frequent first (for ranking
// keyboard suggestions; also counted as common words).
const char* const kFrequentWords =
    "the of and to a in is it you that he was for on are with as i his they be at one have this from or had by "
    "not word but what some we can out other were all there when up use your how said an each she which do their "
    "time if will way about many then them write would like so these her long make thing see him two has look "
    "more day could go come did number sound no most people my over know water than call first who may down side "
    "been now find any new work part take get place made live where after back little only round man year came "
    "show every good me give our under name very through just form sentence great think say help low line differ "
    "turn cause much mean before move right boy old too same tell does set three want air well also play small "
    "end put home read hand port large spell add even land here must big high such follow act why ask men change "
    "went light kind off need house picture try us again animal point mother world near build self earth father "
    "head stand own page should country found answer school grow study still learn plant cover food sun four "
    "between state keep eye never last let thought city tree cross farm hard start might story saw far sea draw "
    "left late run don't while press close night real life few north open seem together next white children "
    "begin got walk example ease paper group always music those both mark often letter until mile river car feet "
    "care second book carry took science eat room friend began idea fish mountain stop once base hear horse cut "
    "sure watch color face wood main enough plain girl usual young ready above ever red list though feel talk "
    "bird soon body dog family direct pose leave song measure door product black short numeral class wind "
    "question happen complete ship area half rock order fire south problem piece told knew pass since top whole "
    "king space heard best hour better true during hundred five remember step early hold west ground interest "
    "reach fast verb sing listen six table travel less morning ten simple several toward war lay against pattern "
    "slow center love person money serve appear road map rain rule govern pull cold notice voice unit power town "
    "fine certain fly fall lead dark machine note wait plan figure star box noun field rest correct able pound "
    "done beauty drive stood contain front teach week final gave green oh quick develop ocean warm free minute "
    "strong special mind behind clear tail produce fact street inch multiply nothing course stay wheel full "
    "force blue object decide surface deep moon island foot system busy test record boat common gold possible "
    "plane age dry wonder laugh thousand ago ran check game shape yes hot miss brought heat snow tire bring "
    "distant fill east paint language among thanks thank please today tomorrow tonight yesterday hello hi okay "
    "ok meeting call email text buy milk eggs bread coffee dinner lunch breakfast birthday doctor appointment "
    "monday tuesday wednesday thursday friday saturday sunday i'm it's can't won't didn't isn't that's i'll "
    "you're we're they're let's i've";

const char* const kCommonWords =
    "a about above after again against all almost also always am an and another any are around as ask at away "
    "back bad be because been before being best better between big both bring but buy by call came can car "
    "change city close come could day did different do does done door down during each early eat end enough even "
    "evening every eye face fact family far feel few find first five for found four friend from full game gave "
    "get give go good got great group had hand happy hard has have he head hear help her here high him his home "
    "hope hour house how i idea if important in into is it its job just keep kind know last late later leave left "
    "less let life like line list little live long look lot love made make man many may me mean meet might mind "
    "minute miss money month more morning most mother move much must my name need never new next nice night no "
    "not note nothing now number of off often oh ok okay old on once one only open or order other our out over "
    "own paper part people person phone pick place plan play please point put question quite read ready really "
    "remember right room run said same saw say school second see seem send set she should show side since small "
    "so some something soon start stay still stop story such sure take talk tell than thank thanks that the their "
    "them then there these they thing think this those though three through time to today together told tomorrow "
    "too took top try turn two under until up us use very wait walk want was watch water way we week well went "
    "were what when where which while who why will with without word work world would write year yes yesterday "
    "yet you your hello hi hey bye dear love call email text buy milk eggs bread coffee tea dinner lunch breakfast "
    "monday tuesday wednesday thursday friday saturday sunday january february march april june july august "
    "september october november december birthday meeting doctor dentist gym store pay bill bills rent car keys";
} // namespace

// ================================================================== Lexicon

Lexicon::Lexicon()
{
    std::istringstream in(kCommonWords);
    std::string w;
    while (in >> w) common_.insert(w);
    std::istringstream fin(kFrequentWords);
    int rank = 0;
    while (fin >> w) {
        common_.insert(w);
        frequent_.emplace(w, rank++);
    }
}

int Lexicon::rank(const std::string& w) const
{
    if (common_.count(w) || learned_.count(w)) return 2;
    size_t lo = 0, hi = dictIndex_.size();
    while (lo < hi) {
        const size_t mid = (lo + hi) / 2;
        const char* e = dict_.c_str() + dictIndex_[mid];
        const size_t len = strcspn(e, "\n");
        const int c = strncmp(e, w.c_str(), std::max(len, w.size()));
        if (c == 0 && len == w.size()) return 1;
        const int order = c != 0 ? c : (len < w.size() ? -1 : 1);
        if (order < 0) lo = mid + 1;
        else hi = mid;
    }
    return 0;
}

void Lexicon::setDictionary(std::string sortedWords)
{
    dict_ = std::move(sortedWords);
    dictIndex_.clear();
    size_t start = 0;
    while (start < dict_.size()) {
        size_t end = dict_.find('\n', start);
        if (end == std::string::npos) { dict_ += '\n'; end = dict_.size() - 1; }
        if (end > start) dictIndex_.push_back((uint32_t)start);
        start = end + 1;
    }
}

void Lexicon::learn(const std::string& word)
{
    std::string w;
    for (char c : word)
        if (isalnum((unsigned char)c) || c == '\'') w += (char)tolower((unsigned char)c);
    while (!w.empty() && w.back() == '\'') w.pop_back();
    if (w.size() < 2 || w.size() > 24) return;
    if (common_.count(w)) return;
    learned_[w]++;
    if (learned_.size() > 5000) {   // keep the file small: forget words seen only once
        for (auto it = learned_.begin(); it != learned_.end();)
            it = it->second <= 1 ? learned_.erase(it) : std::next(it);
        for (auto& kv : learned_) kv.second--;
    }
}

void Lexicon::learnText(const std::string& text)
{
    std::string w;
    for (char c : text) {
        if (isalnum((unsigned char)c) || c == '\'') w += c;
        else { learn(w); w.clear(); }
    }
    learn(w);
}

std::string Lexicon::save() const
{
    std::string out;
    for (const auto& kv : learned_) out += kv.first + " " + std::to_string(kv.second) + "\n";
    return out;
}

void Lexicon::load(const std::string& data)
{
    std::istringstream in(data);
    std::string w;
    int n;
    while (in >> w >> n) learned_[w] = n;
}

std::vector<std::string> Lexicon::complete(const std::string& prefix, size_t max) const
{
    // Score: frequent words by rank, the user's words by how often they used
    // them, other dictionary words by shortness. Higher is better.
    std::map<std::string, float> score;
    auto consider = [&](const std::string& w, float sc) {
        if (w.size() <= prefix.size()) return;
        auto it = score.find(w);
        if (it == score.end() || it->second < sc) score[w] = sc;
    };
    auto inRange = [&](const std::string& w) { return w.compare(0, prefix.size(), prefix) == 0; };
    for (auto it = common_.lower_bound(prefix); it != common_.end() && inRange(*it); ++it) {
        auto f = frequent_.find(*it);
        consider(*it, f != frequent_.end() ? 3.0f - f->second / 400.0f : 1.5f);
    }
    for (auto it = learned_.lower_bound(prefix); it != learned_.end() && inRange(it->first); ++it) {
        auto f = frequent_.find(it->first);
        const float base = f != frequent_.end() ? 3.0f - f->second / 400.0f : 1.5f;
        consider(it->first, base + std::min(it->second, 8) * 0.4f);
    }
    // Dictionary: the shortest few completions (short words are usually the common ones).
    size_t lo = 0, hi = dictIndex_.size();
    while (lo < hi) {
        const size_t mid = (lo + hi) / 2;
        const char* e = dict_.c_str() + dictIndex_[mid];
        if (std::string(e, strcspn(e, "\n")) < prefix) lo = mid + 1;   // first entry >= prefix
        else hi = mid;
    }
    std::vector<std::string> dictWords;
    for (size_t i = lo; i < dictIndex_.size() && dictWords.size() < 600; i++) {
        const char* e = dict_.c_str() + dictIndex_[i];
        if (strncmp(e, prefix.c_str(), prefix.size()) != 0) break;
        dictWords.emplace_back(e, strcspn(e, "\n"));
    }
    std::stable_sort(dictWords.begin(), dictWords.end(), [](const std::string& a, const std::string& b) { return a.size() < b.size(); });
    for (size_t i = 0; i < dictWords.size() && i < max * 2; i++) consider(dictWords[i], 1.0f - 0.05f * (float)dictWords[i].size());

    std::vector<std::pair<std::string, float>> ranked(score.begin(), score.end());
    std::stable_sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    std::vector<std::string> out;
    for (size_t i = 0; i < ranked.size() && out.size() < max; i++) out.push_back(ranked[i].first);
    return out;
}

std::vector<std::string> Lexicon::corrections(const std::string& w, size_t max) const
{
    // Known words one edit away (a missing, extra, swapped or wrong letter).
    if (w.size() < 2 || w.size() > 20) return {};
    std::map<std::string, float> found;
    auto tryWord = [&](const std::string& c) {
        if (c == w || c.empty() || found.count(c)) return;
        const int r = rank(c);
        if (r == 0) return;
        auto f = frequent_.find(c);
        auto l = learned_.find(c);
        found[c] = (f != frequent_.end() ? 3.0f - f->second / 400.0f : r == 2 ? 1.5f : 0.5f) +
                   (l != learned_.end() ? std::min(l->second, 8) * 0.4f : 0.0f);
    };
    const char* const kLetters = "abcdefghijklmnopqrstuvwxyz'";
    for (size_t i = 0; i <= w.size(); i++) {
        if (i < w.size()) tryWord(w.substr(0, i) + w.substr(i + 1));                              // deletion
        if (i + 1 < w.size()) tryWord(w.substr(0, i) + w[i + 1] + w[i] + w.substr(i + 2));        // swap
        for (const char* c = kLetters; *c; c++) {
            if (i < w.size()) tryWord(w.substr(0, i) + *c + w.substr(i + 1));                     // substitution
            tryWord(w.substr(0, i) + *c + w.substr(i));                                           // insertion
        }
    }
    std::vector<std::pair<std::string, float>> ranked(found.begin(), found.end());
    std::stable_sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    std::vector<std::string> out;
    for (size_t i = 0; i < ranked.size() && out.size() < max; i++) out.push_back(ranked[i].first);
    return out;
}

// =============================================================== Recognizer

Recognizer::Recognizer()
{
    size_t i = 0;
    while (kGlyphData[i] != -1) {
        Shape shape;
        shape.ch = kGlyphLabels[kGlyphData[i++]];
        const int strokes = kGlyphData[i++];
        for (int s = 0; s < strokes; s++) {
            const int n = kGlyphData[i++];
            Stroke st;
            for (int k = 0; k < n; k++, i += 2) st.push_back({kGlyphData[i] / 1000.0f, kGlyphData[i + 1] / 1000.0f});
            shape.strokes.push_back(std::move(st));
        }
        templates_.push_back(makeTemplate(shape.ch, shape.strokes, false));
        // People write narrower or wider than these shapes (a narrow 'n'
        // otherwise looks like a '4'), and the matcher keeps proportions, so
        // also add squeezed and stretched copies, slightly less preferred.
        // Letters whose second stroke starts on the first (the arch of an h,
        // n, m, r, b, p) are often written in one go, back up the stem.
        std::vector<std::vector<Stroke>> forms{shape.strokes};
        if (shape.strokes.size() == 2 && shape.strokes[0].size() >= 2) {
            const P a = shape.strokes[0].front(), e = shape.strokes[0].back(), s2 = shape.strokes[1][0];
            const float len = std::hypot(e.x - a.x, e.y - a.y);
            const float t = len > 0 ? ((s2.x - a.x) * (e.x - a.x) + (s2.y - a.y) * (e.y - a.y)) / (len * len) : -1;
            const float off = len > 0 ? std::fabs((s2.x - a.x) * (e.y - a.y) - (s2.y - a.y) * (e.x - a.x)) / len : 1;
            bool straight = len > 0;
            for (const P& p : shape.strokes[0])
                straight = straight && std::fabs((p.x - a.x) * (e.y - a.y) - (p.y - a.y) * (e.x - a.x)) / len < 0.05f;
            if (straight && t > 0.05f && t < 0.95f && off < 0.08f) {
                Stroke one = shape.strokes[0];
                for (const P& p : shape.strokes[1]) one.push_back(p);   // straight back up to the arch
                Template rt = makeTemplate(shape.ch, {one}, false);
                rt.penalty = 0.01f;
                templates_.push_back(std::move(rt));
                forms.push_back({one});
            }
        }
        Box b;
        for (const Stroke& st : shape.strokes) b.add(st);
        if (b.w() > 0.3f && b.h() > 0.3f) for (const auto& form : forms) {
            for (float f : kWidthVariants) {
                std::vector<Stroke> v = form;
                for (Stroke& st : v)
                    for (P& p : st) p.x = b.x0 + (p.x - b.x0) * f;
                Template t = makeTemplate(shape.ch, v, false);
                t.penalty = kWidthPenalty * std::fabs(std::log(f));
                templates_.push_back(std::move(t));
            }
        }
        shapes_.push_back(std::move(shape));
    }
    // Shapes from real people's handwriting (see tools/hw_templates.cpp).
    for (i = 0; kUjiData[i] != -1;) {
        const std::string ch = kUjiLabels[kUjiData[i++]];
        std::vector<Stroke> strokes(kUjiData[i++]);
        for (Stroke& st : strokes) {
            const int n = kUjiData[i++];
            for (int k = 0; k < n; k++, i += 2) st.push_back({kUjiData[i] / 1000.0f, kUjiData[i + 1] / 1000.0f});
        }
        templates_.push_back(makeTemplate(ch, strokes, false));
    }
}

std::vector<Recognizer::CP> Recognizer::normalize(const std::vector<Stroke>& strokes)
{
    std::vector<CP> pts;
    for (size_t s = 0; s < strokes.size(); s++)
        for (const P& p : strokes[s]) pts.push_back({p.x, p.y, (int)s});
    if (pts.empty()) return {};

    // Resample to kN points spread evenly along the ink (not across pen lifts).
    float length = 0;
    for (size_t i = 1; i < pts.size(); i++)
        if (pts[i].id == pts[i - 1].id) length += std::hypot(pts[i].x - pts[i - 1].x, pts[i].y - pts[i - 1].y);
    std::vector<CP> out;
    if (length < 1e-5f) {
        for (int i = 0; i < kN; i++) out.push_back(pts[i * pts.size() / kN]);
    } else {
        const float interval = length / (kN - 1);
        float acc = 0;
        out.push_back(pts[0]);
        for (size_t i = 1; i < pts.size(); i++) {
            if (pts[i].id != pts[i - 1].id) continue;
            const float d = std::hypot(pts[i].x - pts[i - 1].x, pts[i].y - pts[i - 1].y);
            if (d > 0 && acc + d >= interval) {
                const float t = (interval - acc) / d;
                CP q{pts[i - 1].x + t * (pts[i].x - pts[i - 1].x), pts[i - 1].y + t * (pts[i].y - pts[i - 1].y), pts[i].id};
                out.push_back(q);
                pts.insert(pts.begin() + (long)i, q);
                acc = 0;
            } else {
                acc += d;
            }
        }
        while ((int)out.size() < kN) out.push_back(pts.back());
        out.resize(kN);
    }

    // Uniform scale (keeps the aspect ratio: '-' stays flat), centered.
    float minX = kInf, minY = kInf, maxX = -kInf, maxY = -kInf, cx = 0, cy = 0;
    for (const CP& p : out) {
        minX = std::min(minX, p.x); maxX = std::max(maxX, p.x);
        minY = std::min(minY, p.y); maxY = std::max(maxY, p.y);
    }
    const float size = std::max(std::max(maxX - minX, maxY - minY), 1e-3f);
    for (CP& p : out) {
        p.x = (p.x - minX) / size;
        p.y = (p.y - minY) / size;
        cx += p.x;
        cy += p.y;
    }
    cx /= kN;
    cy /= kN;
    for (CP& p : out) { p.x -= cx; p.y -= cy; }
    return out;
}

namespace {
// One greedy $P matching pass from `start`; early points weigh more. Gives
// up (returning at least `limit`) once the sum reaches `limit`.
float cloudDistance(const std::vector<Recognizer::CPt>& p, const std::vector<Recognizer::CPt>& q, int start, float limit)
{
    bool matched[kN] = {};
    float sum = 0;
    int i = start;
    do {
        float best = kInf;
        int idx = 0;
        for (int j = 0; j < kN; j++) {
            if (matched[j]) continue;
            const float dx = p[i].x - q[j].x, dy = p[i].y - q[j].y;
            const float d = dx * dx + dy * dy;
            if (d < best) { best = d; idx = j; }
        }
        matched[idx] = true;
        const float weight = 1.0f - (float)((i - start + kN) % kN) / kN;
        sum += weight * std::sqrt(best);
        if (sum >= limit) return sum;
        i = (i + 1) % kN;
    } while (i != start);
    return sum;
}
} // namespace

float Recognizer::quickMatch(const std::vector<CP>& a, const std::vector<CP>& b)
{
    // Every other point, each matched to its nearest neighbour in b (no
    // one-to-one constraint): a rough but cheap shortlist score.
    float sum = 0;
    for (int i = 0; i < kN; i += kQuickStep) {
        float best = kInf;
        for (int j = 0; j < kN; j += kQuickStep) {
            const float dx = a[i].x - b[j].x, dy = a[i].y - b[j].y;
            best = std::min(best, dx * dx + dy * dy);
        }
        float back = kInf;
        for (int j = 0; j < kN; j += kQuickStep) {
            const float dx = b[i].x - a[j].x, dy = b[i].y - a[j].y;
            back = std::min(back, dx * dx + dy * dy);
        }
        sum += std::sqrt(best) + std::sqrt(back);
    }
    return sum / kN * (float)kQuickStep;
}

float Recognizer::match(const std::vector<CP>& a, const std::vector<CP>& b)
{
    const int step = (int)std::floor(std::sqrt((float)kN));
    float best = kInf;
    for (int i = 0; i < kN; i += step) {
        best = std::min(best, cloudDistance(a, b, i, best));
        best = std::min(best, cloudDistance(b, a, i, best));
    }
    return best / kN * 4.0f;   // roughly 0..4; a clean match is under 1
}

Recognizer::Template Recognizer::makeTemplate(const std::string& ch, const std::vector<Stroke>& strokes, bool user) const
{
    Template t;
    t.ch = ch;
    t.cloud = normalize(strokes);
    Box b;
    for (const Stroke& s : strokes) b.add(s);
    t.top = b.y0;
    t.bottom = b.y1;
    t.width = b.w();
    t.user = user;
    if (user) t.strokes = strokes;
    return t;
}

std::vector<Candidate> Recognizer::classify(const std::vector<Stroke>& strokes, int topK) const
{
    cache_.clear();
    Group g;
    Box b;
    for (size_t i = 0; i < strokes.size(); i++) { g.strokes.push_back((int)i); b.add(strokes[i]); }
    g.x0 = b.x0; g.x1 = b.x1; g.top = b.y0; g.bottom = b.y1;
    return classifyGroup(strokes, g, topK);
}

std::vector<Candidate> Recognizer::classifyGroup(const std::vector<Stroke>& all, const Group& g, int topK) const
{
    std::vector<Stroke> strokes;
    Box box;
    bool allSmall = true, hasMark = false;
    for (int i : g.strokes) {
        strokes.push_back(all[i]);
        Box sb;
        sb.add(all[i]);
        box.add(all[i]);
        if (sb.big() >= kSmallMark) allSmall = false;
        else hasMark = true;
    }

    // Small marks: recognized by where they sit on the line, not their shape.
    if (allSmall) {
        std::vector<Candidate> out;
        auto add = [&](const char* ch, float cost) { out.push_back(Candidate{ch, cost}); };
        if (strokes.size() >= 2) {
            Box hi, lo;   // upper and lower mark
            hi.add(strokes[0]);
            lo.add(strokes[1]);
            if (hi.y0 > lo.y0) std::swap(hi, lo);
            // A short stem with a dot over it (an i written small), or a
            // short stroke over a dot (!).
            const bool hiDot = hi.big() < 0.6f * lo.h(), loDot = lo.big() < 0.6f * hi.h();
            // (Quick short stems can come out only a few pixels long.)
            auto stem = [](const Box& b) { return b.h() > 0.2f || (b.h() > 0.1f && b.h() > 1.5f * b.w()); };
            if (strokes.size() == 2 && lo.y0 - hi.y1 > 0.05f && ((hiDot && stem(lo)) || (loDot && stem(hi)))) {
                const float dx = std::fabs((hi.x0 + hi.x1) - (lo.x0 + lo.x1)) * 0.5f;
                if (dx < 0.35f) {
                    if (hiDot) { add("i", 0.15f); add("!", 0.5f); add(":", 0.8f); }
                    else { add("!", 0.15f); add("i", 0.6f); add(":", 0.8f); }
                    return out;
                }
            }
            if (lo.y0 - hi.y1 > 0.2f) {   // stacked: colon or semicolon
                const bool comma = lo.y1 > 0.12f && lo.h() > 0.12f;
                add(comma ? ";" : ":", 0.3f);
                add(comma ? ":" : ";", 0.8f);
                return out;
            }
            if ((hi.y0 + hi.y1) * 0.5f < -0.8f) {
                add("\"", 0.3f);
                add("'", 1.0f);
                return out;
            }
        }
        const float cy = (box.y0 + box.y1) * 0.5f;
        if (box.y1 > 0.12f && box.h() > 0.12f) { add(",", 0.3f); add(".", 0.9f); add("'", 1.4f); }
        else if (cy > -0.5f) { add(".", 0.3f); add(",", 0.9f); }
        else if (cy < -0.8f) { add("'", 0.3f); add(".", 1.1f); add(",", 1.3f); }
        else if (box.w() > 2.5f * box.h()) { add("-", 0.4f); add(".", 0.9f); }
        else { add(".", 0.6f); add("-", 0.9f); }
        return out;
    }

    // Shape distances don't depend on size or position (clouds are
    // normalized), so they are cached per set of strokes for the whole
    // recognize() call, which tries several writing sizes.
    std::vector<int> key = g.strokes;
    std::sort(key.begin(), key.end());
    MatchCache& mc = cache_[key];
    if (mc.quick.empty()) {
        const std::vector<CP> cloud = normalize(strokes);
        mc.cloud = cloud;
        mc.quick.resize(templates_.size());
        mc.full.assign(templates_.size(), -1.0f);
        for (size_t t = 0; t < templates_.size(); t++) mc.quick[t] = quickMatch(cloud, templates_[t].cloud);
    }
    // Stage 1: the cheap one-pass distance plus fit on the line ranks every
    // template; stage 2: the full $P match for the most promising ones only.
    struct Pre { size_t t; float ext, quick; };
    std::vector<Pre> pre;
    pre.reserve(templates_.size());
    for (size_t ti = 0; ti < templates_.size(); ti++) {
        const Template& t = templates_[ti];
        const float ext = kExtentWeight * (std::max(0.0f, std::fabs(box.y0 - t.top) - kExtentSlack) +
                                           std::max(0.0f, std::fabs(box.y1 - t.bottom) - kExtentSlack));
        if (ext > 2.5f) continue;   // far too tall/short: not worth matching
        pre.push_back({ti, ext + t.penalty, mc.quick[ti] + ext + t.penalty});
    }
    // The best few of each character only, so the full matches cover more
    // characters (there are several shapes per character). Sorting all of
    // them would cost more than the matching: sort the best part first.
    auto byQuick = [](const Pre& a, const Pre& b) { return a.quick < b.quick; };
    const size_t head = std::min(pre.size(), kFull * 4);
    std::nth_element(pre.begin(), pre.begin() + (long)head - (head > 0), pre.end(), byQuick);
    std::sort(pre.begin(), pre.begin() + (long)head, byQuick);
    std::vector<Pre> shortlist;
    std::map<std::string, int> perChar;
    for (size_t i = 0; i < pre.size() && shortlist.size() < kFull; i++) {
        if (i == head) std::sort(pre.begin() + (long)head, pre.end(), byQuick);
        if (perChar[templates_[pre[i].t].ch]++ < kFullPerChar) shortlist.push_back(pre[i]);
    }
    std::map<std::string, float> best;
    for (const Pre& p : shortlist) {
        if (mc.full[p.t] < 0) mc.full[p.t] = match(mc.cloud, templates_[p.t].cloud);
        const float cost = mc.full[p.t] + p.ext;
        auto it = best.find(templates_[p.t].ch);
        if (it == best.end() || cost < it->second) best[templates_[p.t].ch] = cost;
    }
    std::vector<Candidate> out;
    for (const auto& kv : best) {
        if (g.dotted && !strchr("ij!?", kv.first[0])) continue;
        // An i or j without its dot is more likely an l, I or 1 (or a ) for j).
        out.push_back({kv.first, kv.second + (!hasMark && (kv.first == "i" || kv.first == "j") ? kNoDotPenalty : 0.0f)});
    }
    std::sort(out.begin(), out.end(), [](const Candidate& a, const Candidate& b) { return a.cost < b.cost; });
    if ((int)out.size() > topK) out.resize(topK);
    if (out.empty()) out.push_back({"?", 5.0f});
    return out;
}

// Splits ink into "atoms": strokes that surely belong together. Whether two
// neighbouring atoms are one character (c + l = d, the halves of a k) is left
// to decodeWord, where context and known words can help decide.
std::vector<Group> Recognizer::segment(const std::vector<Stroke>& strokes) const
{
    std::vector<Group> groups;
    auto overlap = [](float a0, float a1, float b0, float b1) { return std::min(a1, b1) - std::max(a0, b0); };
    auto addTo = [](Group& g, int i, const Box& b) {
        g.strokes.push_back(i);
        g.x0 = std::min(g.x0, b.x0); g.x1 = std::max(g.x1, b.x1);
        g.top = std::min(g.top, b.y0); g.bottom = std::max(g.bottom, b.y1);
    };

    // Letter strokes first, then marks, so a dot written before its stem
    // still finds it.
    std::vector<int> order;
    for (int pass = 0; pass < 2; pass++)
        for (size_t i = 0; i < strokes.size(); i++) {
            if (strokes[i].empty()) continue;
            Box b;
            b.add(strokes[i]);
            if ((b.big() < kSmallMark) == (pass == 1)) order.push_back((int)i);
        }

    std::vector<int> marks;
    for (int i : order) {
        Box b;
        b.add(strokes[i]);
        if (b.big() < kSmallMark) { marks.push_back(i); continue; }
        // Only strokes that really overlap are surely one character (a t and
        // its bar); strokes that merely touch are decided by decodeWord.
        int bestG = -1;
        float bestR = 0;
        for (size_t k = 0; k < groups.size(); k++) {
            const Group& g = groups[k];
            const float inter = overlap(b.x0, b.x1, g.x0, g.x1);
            const float r = inter / std::max(0.06f, std::min(b.w(), g.x1 - g.x0));
            if (r > bestR) { bestR = r; bestG = (int)k; }
        }
        if (bestG >= 0 && bestR >= kOverlapJoin) {
            addTo(groups[bestG], i, b);
        } else {
            Group g;
            g.x0 = g.top = kInf;
            g.x1 = g.bottom = -kInf;
            addTo(g, i, b);
            groups.push_back(g);
        }
    }

    // A mark joins a letter only as the dot of i/j (above a short, narrow
    // stem) or of !/? (below a stroke that stops above the baseline); each
    // letter takes one dot, closest pairs first. Anything else (period,
    // comma, apostrophe) stands alone.
    struct Pair { int mark; int group; float d; };
    std::vector<Pair> pairs;
    for (int m : marks) {
        Box b;
        b.add(strokes[m]);
        const float cx = (b.x0 + b.x1) * 0.5f, cy = (b.y0 + b.y1) * 0.5f;
        for (size_t k = 0; k < groups.size(); k++) {
            const Group& g = groups[k];
            const bool stem = g.x1 - g.x0 < 0.5f && g.bottom - g.top > 0.5f;
            const bool iDot = stem && cy < g.top - 0.05f && g.top > -1.4f && cy > g.top - 1.0f;
            const bool bangDot = cy > -0.4f && g.bottom < -0.25f && g.bottom - g.top > 0.6f;
            if (!iDot && !bangDot) continue;
            // Distance to the stroke end nearest the mark (the top of the stem
            // for an i-dot). The ink is deslanted, so this is mostly horizontal.
            float best = kInf;
            for (int si : g.strokes)
                for (const P& p : strokes[si])
                    if ((iDot && p.y < g.top + 0.25f) || (!iDot && p.y > g.bottom - 0.25f))
                        best = std::min(best, std::fabs(p.x - cx));
            if (best < 0.25f) pairs.push_back({m, (int)k, best});
        }
    }
    std::sort(pairs.begin(), pairs.end(), [](const Pair& a, const Pair& b) { return a.d < b.d; });
    std::vector<bool> markUsed(strokes.size(), false), dotted(groups.size(), false);
    for (const Pair& pr : pairs) {
        if (markUsed[pr.mark] || dotted[pr.group]) continue;
        markUsed[pr.mark] = dotted[pr.group] = true;
        Box b;
        b.add(strokes[pr.mark]);
        addTo(groups[pr.group], pr.mark, b);
        groups[pr.group].dotted = true;
    }
    for (int m : marks) {
        if (markUsed[m]) continue;
        Box b;
        b.add(strokes[m]);
        Group g;
        g.x0 = g.top = kInf;
        g.x1 = g.bottom = -kInf;
        g.marks = true;
        addTo(g, m, b);
        groups.push_back(g);
    }
    std::sort(groups.begin(), groups.end(), [](const Group& a, const Group& b) { return a.x0 + a.x1 < b.x0 + b.x1; });

    // Atoms mostly on top of each other are one character; so are two marks
    // stacked like a colon.
    for (size_t i = 0; i + 1 < groups.size();) {
        Group& a = groups[i];
        Group& b = groups[i + 1];
        bool merge;
        if (a.marks != b.marks) {
            merge = false;
        } else if (a.marks) {
            merge = std::fabs((a.x0 + a.x1) - (b.x0 + b.x1)) * 0.5f < 0.25f &&
                    std::fabs((a.top + a.bottom) - (b.top + b.bottom)) * 0.5f > 0.3f;
        } else {
            const float gap = b.x0 - a.x1;
            merge = -gap / std::max(0.15f, std::min(a.x1 - a.x0, b.x1 - b.x0)) > kOverlapJoin2;
        }
        if (merge) {
            for (int k : b.strokes) a.strokes.push_back(k);
            a.dotted = a.dotted || b.dotted;
            a.x0 = std::min(a.x0, b.x0); a.x1 = std::max(a.x1, b.x1);
            a.top = std::min(a.top, b.top); a.bottom = std::max(a.bottom, b.bottom);
            groups.erase(groups.begin() + (long)i + 1);
            if (i > 0) i--;
        } else {
            i++;
        }
    }
    for (Group& g : groups) g.cands = classifyGroup(strokes, g, kTopK);
    // A space is a gap well above this writer's usual gap between letters.
    std::vector<float> gaps;
    for (size_t i = 1; i < groups.size(); i++) gaps.push_back(groups[i].x0 - groups[i - 1].x1);
    float spaceGap = kSpaceGap;
    if (gaps.size() >= 3) {
        std::vector<float> g = gaps;
        std::nth_element(g.begin(), g.begin() + (long)g.size() / 2, g.end());
        spaceGap = std::max(spaceGap, 2.4f * g[g.size() / 2]);
    }
    for (size_t i = 1; i < groups.size(); i++) groups[i].spaceBefore = gaps[i - 1] > spaceGap;
    return groups;
}

std::vector<Recognizer::Reading> Recognizer::decodeWord(const std::vector<Stroke>& strokes, const std::vector<Group>& atoms,
                                                         size_t from, size_t to, bool capitalizeFirst) const
{
    // Character candidates for atoms [i, i+n) read as one character.
    constexpr int kMaxSpan = 3;
    std::vector<Group> spans((to - from) * kMaxSpan);
    std::vector<bool> spanOk((to - from) * kMaxSpan, false);
    for (size_t i = from; i < to; i++) {
        Group g = atoms[i];
        spans[(i - from) * kMaxSpan] = g;
        spanOk[(i - from) * kMaxSpan] = true;
        for (int n = 2; n <= kMaxSpan && i + n <= to; n++) {
            const Group& next = atoms[i + n - 1];
            bool dot = false;
            if (g.marks || next.marks) {
                // A mark segment() left alone may still be the dot of an i
                // or j written with a lead-in or a dot off to the side: let
                // the word decide.
                if (g.marks == next.marks || (g.marks && n > 2)) break;
                const Group& m = g.marks ? g : next;
                const Group& o = g.marks ? next : g;
                const float mx = (m.x0 + m.x1) * 0.5f, my = (m.top + m.bottom) * 0.5f;
                dot = m.strokes.size() == 1 && !o.dotted && o.bottom - o.top > 0.35f && my < o.top + 0.05f &&
                      my > o.top - 1.1f && mx > o.x0 - 0.3f && mx < o.x1 + 0.3f;
                if (!dot) break;
            } else if (next.x0 - g.x1 > 0.12f || std::max(g.x1, next.x1) - g.x0 > 1.8f) {
                break;
            }
            for (int k : next.strokes) g.strokes.push_back(k);
            g.marks = false;
            g.dotted = g.dotted || next.dotted || dot;
            g.x0 = std::min(g.x0, next.x0);
            g.x1 = std::max(g.x1, next.x1);
            g.top = std::min(g.top, next.top);
            g.bottom = std::max(g.bottom, next.bottom);
            g.cands = classifyGroup(strokes, g, kTopK);
            spans[(i - from) * kMaxSpan + n - 1] = g;
            spanOk[(i - from) * kMaxSpan + n - 1] = true;
        }
    }

    struct State { std::vector<std::string> chars; std::vector<int> spanIdx; float cost; float bonus; };
    std::vector<std::vector<State>> at(to - from + 1);
    at[0].push_back({{}, {}, 0, 0});
    for (size_t pos = 0; pos < to - from; pos++) {
        std::vector<State>& here = at[pos];
        std::sort(here.begin(), here.end(), [](const State& a, const State& b) { return a.cost < b.cost; });
        if ((int)here.size() > kBeam) here.resize(kBeam);
        for (const State& s : here) {
            for (int n = 1; n <= kMaxSpan && pos + n <= to - from; n++) {
                const int si = (int)pos * kMaxSpan + n - 1;
                if (!spanOk[si]) break;
                for (const Candidate& c : spans[si].cands) {
                    // Every character costs a little, so two clean pieces (o + l)
                    // don't beat one character (d) just by being simple shapes.
                    float p = c.cost * (float)n + kCharCost;   // weighted by the atoms it covers
                    const Cls k = clsOf(c.ch);
                    if (k == Punct && strchr("()&@+=/!?;\"", c.ch[0])) p += kRarePunct;
                    if (s.chars.empty()) {
                        if (caseTwin(c.ch)) {   // only a tie-breaker: size on the line usually decides
                            if (capitalizeFirst && k == Lower) p += 0.04f;
                            if (!capitalizeFirst && k == Upper) p += kCapTwinPenalty;
                        } else if (!capitalizeFirst && k == Upper && c.ch != "I") {
                            // Many people's t, h, k, y... look like capitals: in
                            // the middle of a sentence a word starts lowercase
                            // unless the shape clearly says otherwise ("I" aside).
                            p += kCapStartPenalty;
                        }
                        if (k == Punct && !strchr("(\"'-+@&$", c.ch[0])) p += kLeadPunctPenalty;
                    } else {
                        const std::string& pc = s.chars.back();
                        const Cls q = clsOf(pc);
                        if ((k == Digit && isLetter(q)) || (isLetter(k) && q == Digit)) p += kMixPenalty;
                        if (k == Upper && q == Lower) p += kCaseUpPenalty;
                        if (k == Lower && q == Upper && s.chars.size() >= 2 && clsOf(s.chars[s.chars.size() - 2]) == Upper)
                            p += kCaseDownPenalty;
                        // Punctuation inside a word needs strong evidence: a
                        // letter after . , ! ? ; " ) (or after a mark that
                        // follows other punctuation) is rarely right.
                        if (k != Punct && q == Punct) {
                            const bool numeric = k == Digit && s.chars.size() >= 2 && clsOf(s.chars[s.chars.size() - 2]) == Digit &&
                                                 strchr(".:,/-", pc[0]);
                            if (!numeric && strchr(".,!?;\")", pc[0])) p += kMidPunctPenalty;
                        }
                        if (k == Punct && q == Punct && !(pc == c.ch && strchr("!?.", pc[0]))) p += kMidPunctPenalty;
                    }
                    State nx{s.chars, s.spanIdx, s.cost + p, 0};
                    nx.chars.push_back(c.ch);
                    nx.spanIdx.push_back(si);
                    at[pos + n].push_back(std::move(nx));
                }
            }
        }
        here.clear();
        here.shrink_to_fit();
    }

    std::vector<State>& fin = at[to - from];
    // Known words get a bonus that grows with length (long words are strong evidence).
    for (State& s : fin) {
        std::string w;
        for (const auto& c : s.chars) w += c;
        std::string core = lowerStr(w);
        while (!core.empty() && strchr(".,!?;:\"'", core.back())) core.pop_back();
        // Numbers count as known words too.
        const bool number = !core.empty() && std::all_of(core.begin(), core.end(), [](char c) { return isdigit((unsigned char)c) || strchr(":.,/-", c); }) &&
                            isdigit((unsigned char)core[0]) && isdigit((unsigned char)core.back());
        // (Single letters are in the dictionary, but only "a" and "I" are
        // words people write on their own.)
        const int rank = core.empty() ? 0 : number ? 1 : lexicon_.rank(core);
        const float len = (float)std::min<size_t>(core.size(), 8);
        s.bonus = rank == 2 ? kWordBonus + kWordBonusPerChar * len : rank == 1 ? kDictBonus + kDictBonusPerChar * len : 0;
        // Single letters are in the dictionary, but only "a" and "I" are
        // words people often write on their own.
        if (core.size() == 1 && isalpha((unsigned char)core[0]) && rank < 2) s.bonus *= kLoneLetterBonus;
        // A known word must also be written in a sensible case: all lower,
        // all caps, or capitalized ("tHe" or "ThE" is no "the").
        bool lowerAfterFirst = true, allUpper = true;
        for (size_t i = 0; i < w.size(); i++) {
            const bool up = isupper((unsigned char)w[i]) != 0, low = islower((unsigned char)w[i]) != 0;
            if (i > 0 && up) lowerAfterFirst = false;
            if (low) allUpper = false;
        }
        if (!lowerAfterFirst && !allUpper) s.bonus = 0;
        if (rank == 0) {
            bool odd = !lowerAfterFirst && !allUpper;
            for (size_t i = 1; i + 1 < core.size(); i++) odd = odd || (core[i] == '\'' || core[i] == '.' || core[i] == ',');
            if (odd) s.bonus -= kOddWordPenalty;
        }
    }
    std::sort(fin.begin(), fin.end(), [](const State& a, const State& b) { return a.cost - a.bonus < b.cost - b.bonus; });
    std::vector<Reading> out;
    std::set<std::string> seen;
    for (const State& s : fin) {
        Reading r;
        for (const auto& c : s.chars) r.text += c;
        if (!seen.insert(r.text).second) continue;
        r.chars = s.chars;
        for (int si : s.spanIdx) r.groups.push_back(spans[si]);
        r.cost = s.cost - s.bonus;
        r.shapeCost = s.cost;
        out.push_back(std::move(r));
        if (out.size() >= 6) break;
    }
    return out;
}

float Recognizer::read(const std::vector<Stroke>& strokes, bool capitalizeFirst, Result& r) const
{
    r = Result{};
    const std::vector<Group> atoms = segment(strokes);
    if (atoms.empty()) return kInf;
#ifdef HW_TRACE
    for (const Group& g : atoms)
        fprintf(stderr, "      atom %s[%.2f..%.2f] y[%.2f..%.2f] n%zu %s:%.2f %s:%.2f\n", g.spaceBefore ? "| " : "", g.x0, g.x1, g.top,
                g.bottom, g.strokes.size(), g.cands[0].ch.c_str(), g.cands[0].cost, g.cands.size() > 1 ? g.cands[1].ch.c_str() : "",
                g.cands.size() > 1 ? g.cands[1].cost : 0.0f);
#endif

    std::vector<std::vector<Reading>> words;
    std::vector<size_t> starts;   // first atom of each word
    for (size_t i = 0; i < atoms.size();) {
        size_t j = i + 1;
        while (j < atoms.size() && !atoms[j].spaceBefore) j++;
        // Some people space their letters widely: a gap that only just made a
        // space is taken back when the two pieces read better as one word
        // ("a ll" -> "all").
        const bool weak = !words.empty() && atoms[i].x0 - atoms[i - 1].x1 < kWeakSpace;
        std::vector<Reading> w = decodeWord(strokes, atoms, i, j, capitalizeFirst && words.empty());
        if (weak && !w.empty() && !words.back().empty()) {
            std::vector<Reading> joined = decodeWord(strokes, atoms, starts.back(), j, capitalizeFirst && words.size() == 1);
            const float gap = atoms[i].x0 - atoms[i - 1].x1;
            if (!joined.empty() && joined[0].cost + kJoinBias + kJoinPerGap * (gap - kSpaceGap) < words.back()[0].cost + w[0].cost) {
                words.back() = std::move(joined);
                i = j;
                continue;
            }
        }
        words.push_back(std::move(w));
        starts.push_back(i);
        i = j;
    }
    float total = 0;
    for (const auto& w : words)
        total += w.empty() ? kInf : w[0].shapeCost - kScaleWordWeight * (w[0].shapeCost - w[0].cost);
    auto join = [&](size_t replaceWord, size_t option) {
        std::string text;
        for (size_t k = 0; k < words.size(); k++) {
            if (k) text += ' ';
            text += words[k][k == replaceWord ? option : 0].text;
        }
        return text;
    };
    r.text = join(SIZE_MAX, 0);
    for (size_t k = 0; k < words.size(); k++) {
        const Reading& best = words[k][0];
        for (size_t c = 0; c < best.chars.size(); c++) {
            Group g = best.groups[c];
            g.spaceBefore = k > 0 && c == 0;
            r.groups.push_back(g);
            r.chars.push_back(best.chars[c]);
        }
    }

    // Alternatives: other readings of the least certain word, then a case variant.
    size_t unsure = 0;
    float margin = kInf;
    for (size_t k = 0; k < words.size(); k++) {
        if (words[k].size() < 2) continue;
        const float m = words[k][1].cost - words[k][0].cost;
        if (m < margin) { margin = m; unsure = k; }
    }
    std::set<std::string> seen{r.text};
    auto offer = [&](const std::string& t) { if (!t.empty() && seen.insert(t).second) r.alternatives.push_back(t); };
    for (size_t o = 1; o < words[unsure].size() && r.alternatives.size() < 3; o++) offer(join(unsure, o));
    std::string flipped = r.text;
    if (!flipped.empty() && isalpha((unsigned char)flipped[0]))
        flipped[0] = isupper((unsigned char)flipped[0]) ? (char)tolower(flipped[0]) : (char)toupper(flipped[0]);
    offer(flipped);
    return total / (float)atoms.size();
}

Result Recognizer::recognize(const std::vector<Stroke>& raw, bool capitalizeFirst) const
{
    Result best;
    if (raw.empty()) return best;
    cache_.clear();

    // Undo the writer's slant, measured on the near-vertical parts of the ink,
    // so letters (and i-dots) line up over their own column.
    float num = 0, den = 0;
    for (const Stroke& st : raw)
        for (size_t k = 1; k < st.size(); k++) {
            const float dx = st[k].x - st[k - 1].x, dy = st[k].y - st[k - 1].y;
            if (std::fabs(dy) < 1e-4f || std::fabs(dx) > 0.5f * std::fabs(dy)) continue;
            num += dx * (dy < 0 ? -1 : 1);
            den += std::fabs(dy);
        }
    const float slant = den > 0.8f ? std::min(0.5f, std::max(-0.5f, num / den)) : 0.0f;
    std::vector<Stroke> input;
    {
        // Drop stray specks far above or below the writing (a resting palm or
        // a slip of the stylus), which would otherwise read as punctuation.
        float tallest = 0;
        for (const Stroke& st : raw) { Box b; b.add(st); tallest = std::max(tallest, b.h()); }
        std::vector<float> mids, hs;
        for (const Stroke& st : raw) {
            Box b;
            b.add(st);
            if (b.h() >= 0.35f * tallest) { mids.push_back((b.y0 + b.y1) * 0.5f); hs.push_back(b.h()); }
        }
        const float mid = mids.empty() ? 0.0f : median(mids), h = hs.empty() ? 1.0f : median(hs);
        for (const Stroke& st : raw) {
            Box b;
            b.add(st);
            const bool speck = b.big() < 0.25f * h && std::fabs((b.y0 + b.y1) * 0.5f - mid) > 2.2f * h;
            if (!speck) input.push_back(st);
        }
        if (input.empty()) input = raw;
    }
    for (Stroke& st : input)
        for (P& p : st) p.x -= slant * p.y;

    // People don't write on the guide lines, so find the writing size from
    // the ink: most strokes span the x-height (or a bit more, for ascenders
    // and descenders) and most end on the baseline. Try sizes around that
    // estimate and the guides' own, refine from the best reading's letters,
    // and keep the most consistent reading.
    std::vector<float> heights, bottoms;
    float tallest = 0;
    for (const Stroke& st : input) {
        Box b;
        b.add(st);
        tallest = std::max(tallest, b.h());
    }
    for (const Stroke& st : input) {
        Box b;
        b.add(st);
        if (b.h() >= 0.35f * tallest) { heights.push_back(b.h()); bottoms.push_back(b.y1); }
    }
    const float hMed = heights.empty() ? 1.0f : median(heights);
    const float inkBase = bottoms.empty() ? 0.0f : median(bottoms);

    float bestCost = kInf;
    std::vector<std::pair<float, float>> tried;
    auto attempt = [&](float xh, float base) {
        xh = std::min(4.0f, std::max(0.4f, xh));
        for (const auto& t : tried)
            if (std::fabs(t.first / xh - 1) < 0.06f && std::fabs(t.second - base) < 0.08f * xh) return;
        tried.push_back({xh, base});
        std::vector<Stroke> strokes = input;
        for (Stroke& st : strokes)
            for (P& p : st) { p.x /= xh; p.y = (p.y - base) / xh; }
        Result r;
        const float cost = read(strokes, capitalizeFirst, r);
#ifdef HW_TRACE
        fprintf(stderr, "   try xh %.2f base %.2f -> %-12s %.3f\n", xh, base, r.text.c_str(), cost);
#endif
        if (cost < bestCost) {
            bestCost = cost;
            best = std::move(r);
            best.ink = std::move(strokes);
            best.xHeight = xh;
            best.baseline = base;
        }
    };
    attempt(1.0f, 0.0f);   // on the guides
    for (float k : {1.0f, 0.82f, 0.68f}) attempt(hMed * k, inkBase);

    // Refine from the letters of the best reading.
    for (int pass = 0; pass < 2; pass++) {
        std::vector<float> small, tall, base;
        for (size_t i = 0; i < best.groups.size() && i < best.chars.size(); i++) {
            const Group& g = best.groups[i];
            const std::string& c = best.chars[i];
            if (isXHeightLetter(c)) small.push_back(g.bottom - g.top);
            else if (clsOf(c) == Upper || clsOf(c) == Digit || (c.size() == 1 && strchr("bdfhklt", c[0])))
                tall.push_back((g.bottom - g.top) / 1.45f);
            if (c.size() == 1 && !strchr("gjpqy,;()", c[0]) && clsOf(c) != Punct) base.push_back(g.bottom);
        }
        if (small.empty() && tall.empty()) break;
        // best's ink is already normalized by (xh0, base0): measure in those units.
        const auto cur = tried.empty() ? std::make_pair(1.0f, 0.0f) : std::make_pair(best.xHeight, best.baseline);
        const float rel = !small.empty() ? median(small) : median(tall);
        const float shift = base.empty() ? 0.0f : median(base);
        attempt(cur.first * rel, cur.second + shift * cur.first);
    }
    return best;
}

// ============================================================ user samples

void Recognizer::addSample(const std::string& ch, const std::vector<Stroke>& strokes)
{
    if (ch.empty() || strokes.empty()) return;
    size_t count = 0;
    for (const Template& t : templates_) count += t.user && t.ch == ch;
    if (count >= kMaxSamplesPerChar) {   // forget the oldest sample of this character
        for (auto it = templates_.begin(); it != templates_.end(); ++it)
            if (it->user && it->ch == ch) { templates_.erase(it); break; }
    }
    templates_.push_back(makeTemplate(ch, strokes, true));
}

size_t Recognizer::sampleCount() const
{
    size_t n = 0;
    for (const Template& t : templates_) n += t.user;
    return n;
}

std::string Recognizer::saveSamples() const
{
    // One sample per line: character, tab, strokes separated by ';', points "x,y" by spaces.
    std::string out;
    char buf[32];
    for (const Template& t : templates_) {
        if (!t.user) continue;
        out += t.ch + "\t";
        for (size_t s = 0; s < t.strokes.size(); s++) {
            if (s) out += ';';
            for (size_t k = 0; k < t.strokes[s].size(); k++) {
                snprintf(buf, sizeof buf, "%s%.3f,%.3f", k ? " " : "", t.strokes[s][k].x, t.strokes[s][k].y);
                out += buf;
            }
        }
        out += '\n';
    }
    return out;
}

void Recognizer::loadSamples(const std::string& data)
{
    std::istringstream in(data);
    std::string line;
    while (std::getline(in, line)) {
        const size_t tab = line.find('\t');
        if (tab == std::string::npos || tab == 0) continue;
        std::vector<Stroke> strokes(1);
        const char* p = line.c_str() + tab + 1;
        while (*p) {
            if (*p == ';') { strokes.emplace_back(); p++; continue; }
            if (*p == ' ') { p++; continue; }
            char* end;
            const float x = strtof(p, &end);
            if (end == p || *end != ',') break;
            const float y = strtof(end + 1, &end);
            strokes.back().push_back({x, y});
            p = end;
        }
        strokes.erase(std::remove_if(strokes.begin(), strokes.end(), [](const Stroke& s) { return s.empty(); }), strokes.end());
        if (!strokes.empty()) templates_.push_back(makeTemplate(line.substr(0, tab), strokes, true));
    }
}

} // namespace hw
