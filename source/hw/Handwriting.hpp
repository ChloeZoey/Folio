#pragma once
// Natural handwriting recognition (print, not cursive), with no 3DS
// dependencies so it can be unit-tested on a PC.
//
// Pipeline for one batch of ink (usually a word or a few words):
//   1. Segment strokes into characters by horizontal overlap (a dot or a
//      t-bar added later still joins its letter); spaces come from gaps.
//   2. Classify each character with the $P point-cloud recognizer (Vatavu,
//      Anthony & Wobbrock 2012): stroke order, direction and count don't
//      matter. Size and position on the writing line separate o/O, s/S, p/P,
//      and small marks (. , ') are recognized by size and position alone.
//   3. Decode words: letter/digit/case consistency plus a vocabulary of common
//      and learned words choose between close candidates.
//
// Coordinates are "line units": x right, y down, baseline at y = 0 and the
// top of a lowercase x at y = -1 (capitals reach about -1.45).

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace hw {

struct P { float x, y; };
using Stroke = std::vector<P>;

struct Candidate {
    std::string ch;
    float cost;   // lower is better
};

struct Group {                       // one character's worth of ink
    std::vector<int> strokes;        // indices into the input
    float x0, x1, top, bottom;
    bool spaceBefore = false;
    bool marks = false;              // only small marks (. , ' :)
    bool dotted = false;             // has a dot above/below (i, j, !, ?)
    std::vector<Candidate> cands;    // best first
};

struct Result {
    std::string text;                        // best reading
    std::vector<std::string> alternatives;   // other readings, best first (excludes text)
    std::vector<Group> groups;               // segmentation, left to right
    std::vector<std::string> chars;          // chosen character per group
    std::vector<Stroke> ink;                 // the input, deslanted and in line units (as groups index it)
    float xHeight = 1, baseline = 0;         // writing size and baseline found, in input units
};

// Known words: a built-in list of common English words, an optional full
// dictionary (one lowercase word per line, sorted), and words learned from
// what the user writes and saves.
class Lexicon {
public:
    Lexicon();
    // 0 = unknown, 1 = in the dictionary, 2 = common or learned.
    int rank(const std::string& lowerWord) const;
    bool contains(const std::string& lowerWord) const { return rank(lowerWord) > 0; }
    void setDictionary(std::string sortedWords);
    size_t dictionarySize() const { return dictIndex_.size(); }
    // Keyboard suggestions (all lowercase): words starting with `prefix`, best
    // first; and known words one typo away from `word`.
    std::vector<std::string> complete(const std::string& prefix, size_t max) const;
    std::vector<std::string> corrections(const std::string& word, size_t max) const;
    void learn(const std::string& word);           // any case; stored lowercase
    void learnText(const std::string& text);       // every word in it
    std::string save() const;
    void load(const std::string& data);
    size_t learnedCount() const { return learned_.size(); }

private:
    std::set<std::string> common_;
    std::map<std::string, int> frequent_;   // word -> frequency rank (0 = most frequent)
    std::map<std::string, int> learned_;
    std::string dict_;
    std::vector<uint32_t> dictIndex_;   // line starts in dict_
};

class Recognizer {
public:
    Recognizer();   // loads the built-in letter shapes

    Result recognize(const std::vector<Stroke>& strokes, bool capitalizeFirst = false) const;

    // Ranked guesses for strokes that form one character.
    std::vector<Candidate> classify(const std::vector<Stroke>& strokes, int topK = 6) const;

    // Remembers the user's way of writing a character (on corrections).
    void addSample(const std::string& ch, const std::vector<Stroke>& strokes);
    std::string saveSamples() const;
    void loadSamples(const std::string& data);
    size_t sampleCount() const;

    Lexicon& lexicon() { return lexicon_; }
    const Lexicon& lexicon() const { return lexicon_; }

    // Built-in shapes, for tests and demos: character plus strokes in line units.
    struct Shape { std::string ch; std::vector<Stroke> strokes; };
    const std::vector<Shape>& builtinShapes() const { return shapes_; }

    struct CPt { float x, y; int id; };   // a cloud point (public for helpers)
    // Shape matching, also used by tools/hw_templates.cpp to pick templates:
    // a resampled, scaled and centered point cloud, and the $P distance of two.
    static std::vector<CPt> normalize(const std::vector<Stroke>& strokes);
    static float match(const std::vector<CPt>& a, const std::vector<CPt>& b);

private:
    using CP = CPt;
    struct Template {
        std::string ch;
        std::vector<CP> cloud;
        float top, bottom, width;
        bool user;
        float penalty = 0;             // added to the match cost (squeezed/stretched variants)
        std::vector<Stroke> strokes;   // kept for user samples (saving)
    };

    static float quickMatch(const std::vector<CP>& a, const std::vector<CP>& b);
    Template makeTemplate(const std::string& ch, const std::vector<Stroke>& strokes, bool user) const;
    std::vector<Candidate> classifyGroup(const std::vector<Stroke>& all, const Group& g, int topK) const;
    std::vector<Group> segment(const std::vector<Stroke>& strokes) const;
    float read(const std::vector<Stroke>& strokes, bool capitalizeFirst, Result& r) const;   // avg cost
    struct Reading { std::string text; std::vector<std::string> chars; std::vector<Group> groups; float cost, shapeCost; };
    std::vector<Reading> decodeWord(const std::vector<Stroke>& strokes, const std::vector<Group>& atoms,
                                    size_t from, size_t to, bool capitalizeFirst) const;

    struct MatchCache { std::vector<CP> cloud; std::vector<float> quick, full; };
    mutable std::map<std::vector<int>, MatchCache> cache_;   // per recognize() call

    std::vector<Template> templates_;
    std::vector<Shape> shapes_;
    Lexicon lexicon_;
};

} // namespace hw
