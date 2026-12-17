#pragma once
// Lists app logic, kept free of 3DS APIs so it is unit-tested on the PC
// (tests/lists_test.cpp): quantities typed with the item, the rows a list
// shows (open items, then a "Done" section), and reordering.

#include <string>
#include <vector>

namespace listmath {

struct Item {
    int id = 0;
    std::string text;
    int qty = 0;         // 0 = none (a quantity of 1 is stored as 0 too)
    bool done = false;
};

constexpr int kMaxQty = 999;

// "2x Eggs", "2 x eggs", "2×Eggs", "Eggs x2" and "Eggs × 2" give qty 2 and
// "Eggs". Anything else is the text as typed (trimmed), qty 0.
std::string parseQty(const std::string& typed, int& qty);
// The other way, for editing: "2x Eggs" (or just the text without a quantity).
std::string withQty(const std::string& text, int qty);

// What a list shows: its open items in order, then (if any are checked) a
// "Done" header unless checked items are hidden, then the checked items
// unless the section is collapsed. The item `keepOpenId` (just checked, about
// to sink) stays where it was among the open items.
struct Row {
    enum Kind { ItemRow, DoneHeader } kind;
    int item;   // index into the items (-1 for the header)
};
std::vector<Row> rows(const std::vector<Item>& items, bool collapsed, bool hidden, int keepOpenId = 0);

int doneCount(const std::vector<Item>& items);
int openCount(const std::vector<Item>& items);

// Moves the open item at position `from` (counting open items only) to
// position `to`; the other open items shift to make room and checked items
// keep their places. Out-of-range `to` is clamped. Returns the position it
// ended up at, or -1 if `from` is not an open item.
int moveOpen(std::vector<Item>& items, int from, int to);

void uncheckAll(std::vector<Item>& items);
int clearChecked(std::vector<Item>& items);   // returns how many were removed
int nextId(const std::vector<Item>& items);

// List icons (drawn by the Lists app), and a guess from a list's name.
enum Icon { IconList, IconCart, IconBag, IconSuitcase, IconGift, IconStar, IconHome, IconHeart, kIcons };
int guessIcon(const std::string& name);

} // namespace listmath
