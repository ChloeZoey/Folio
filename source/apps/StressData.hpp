#pragma once
// A heavy user's data, a year or two of it, for stress testing: 500 notes
// (some 5-20 KB) and 300 scribble pages, 730 journal entries, 50 lists of up
// to 200 items, 3,000 expenses, 1,000 contacts, 1,500 events (some
// repeating), 500 to-dos, 50 habits with two years of history, 100
// countdowns and 100 voice memos (the list only). Same data every time.
//
// Used by tools/bench.sh and by debug builds (AUTOOPEN=<scene>/stress, which
// makes storage read-only first so none of it is ever saved). Not compiled
// into normal builds.

namespace stress {

// Replaces what the stores hold with the generated data. `save` writes each
// store (and the scribble ink) as it goes; otherwise it only stays in memory.
void generate(bool save);

} // namespace stress
