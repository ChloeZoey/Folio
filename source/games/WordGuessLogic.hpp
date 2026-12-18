#pragma once
// Word guess: the rules, the word lists, statistics and the save file, with
// no 3DS dependencies (host-tested in tests/wordguess_test.cpp).
//
// A hidden five-letter word, six tries. Each guess must be a word from the
// list; every letter of it is then marked as in the right place, in the word
// but elsewhere, or not in the word. Repeated letters are counted: guessing
// "eerie" against "there" marks only as many e's as "there" has, right
// places first, then the others left to right.
//
// Words (source/games/WordGuessWords.inc, made by tools/gen_words5.py from
// Folio's SCOWL word list): ~860 common words that can be answers, in a fixed
// shuffled order, and ~5100 accepted guesses. The daily word is the same for
// everyone on a given date: answers[days since 1970-01-01 % count].

#include <cstdint>
#include <string>
#include <vector>

#include "games/GameHub.hpp"

namespace wordguess {

constexpr int kLen = 5;
constexpr int kRows = 6;

enum Mark : uint8_t {
    Unknown = 0,   // not guessed yet (keyboard) / still being typed (board)
    Absent = 1,    // not in the word (or no more of it)
    Present = 2,   // in the word, somewhere else
    Correct = 3,   // right letter, right place
};

// Marks `guess` against `answer` (both kLen lower-case letters).
void score(const char* guess, const char* answer, Mark out[kLen]);

// --- word lists ---------------------------------------------------------------
int answerCount();
std::string answerAt(int i);       // 0 <= i < answerCount()
int guessCount();
std::string guessAt(int i);        // sorted
bool isWord(const std::string& w);   // accepted as a guess (every answer is)
bool isAnswer(const std::string& w);

// Day number (days since 1970-01-01) of a packed yyyymmdd date.
long dayNumber(int packedDate);
// The daily word's index for a packed date, and the word itself.
int dailyIndex(int packedDate);
std::string dailyWord(int packedDate);
// A random answer for Practice, from a seed (avoiding `avoid` if possible).
std::string practiceWord(uint32_t seed, const std::string& avoid = "");

// --- one game -----------------------------------------------------------------
struct Game {
    std::string answer;                 // empty: no game
    int date = 0;                       // Daily: the packed date it belongs to (0 for Practice)
    std::vector<std::string> guesses;   // submitted, oldest first
    std::string typing;                 // the row being typed

    enum Submit { Added, TooShort, NotWord, AlreadyOver };

    void start(const std::string& word, int forDate = 0);
    bool active() const { return !answer.empty(); }
    bool won() const { return !guesses.empty() && guesses.back() == answer; }
    bool lost() const { return !won() && (int)guesses.size() >= kRows; }
    bool over() const { return won() || lost(); }
    // Typing: a-z (upper case is lowered), ignored when the row is full or the game over.
    bool type(char c);
    bool erase();
    Submit submit();
    // Marks of submitted row `row`.
    void marks(int row, Mark out[kLen]) const;
    // What is known about each letter a-z (the best mark it has had).
    void letterMarks(Mark out[26]) const;
};

// --- statistics -----------------------------------------------------------------
struct Stats {
    int played = 0, wins = 0;
    int streak = 0, best = 0;        // wins in a row (Daily: on consecutive days)
    int dist[kRows] = {0};           // wins by number of guesses
    int lastDate = 0;                // Daily: date of the last finished game

    // A finished game. Daily: `date` is its packed date; a win continues the
    // streak only if the last one was the day before. Practice: date 0.
    void record(bool won, int guessesUsed, int date = 0);
    // The streak as of `today` (Daily: broken if yesterday's word was missed).
    int currentStreak(int today) const;
    int winPercent() const { return played ? (wins * 100 + played / 2) / played : 0; }
};

// --- the save file ----------------------------------------------------------------
struct Save {
    Game daily, practice;
    Stats dailyStats, practiceStats;
    int mode = 0;                // 0 Daily, 1 Practice
    bool highContrast = false;
    bool write = false;          // handwriting input was on
};

// `hub`, if given, is written as the "hub" object (see hubJson).
std::string toJson(const Save& s, const std::string& hub = "");
bool fromJson(const std::string& text, Save& out);   // false: unreadable (out is then defaults)

// The Games hub's summary on the packed date `today`.
games::Hub hubSummary(const Save& s, int today);
// The "hub" object for the save: today's summary, with "date": today and,
// under "later", the summary as of `tomorrow` (what the hub shows once the
// day has changed, before the game is opened again).
std::string hubJson(const Save& s, int today, int tomorrow);

} // namespace wordguess
