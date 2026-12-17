#pragma once
// Find's search over every store (no 3DS APIs: benchmarked on the PC by
// tools/bench.sh). Case-insensitive for ASCII letters.

#include <string>
#include <vector>

namespace findsearch {

enum Kind { TaskHit, ContactHit, NoteHit, EventHit, CountdownHit, HabitHit, JournalHit, kKinds };
struct Hit {
    Kind kind;
    int id;               // journal entries: the entry's date
    std::string title;
    std::string snippet;  // a short line around the match (never a whole note)
};

std::vector<Hit> search(const std::string& query);

} // namespace findsearch
