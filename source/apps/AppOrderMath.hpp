#pragma once
// Launcher order logic, kept free of 3DS APIs so it is unit-tested on the PC
// (tests/apporder_test.cpp). The order is saved as app names, so it survives
// apps being added, removed or reordered in the catalog.

#include <string>
#include <vector>

namespace appOrder {

// Slot -> catalog index for a saved list of names: names are matched without
// regard to case, unknown names and repeats are skipped, and apps the list
// doesn't mention (new ones) follow in catalog order.
std::vector<int> resolve(const std::vector<std::string>& saved, const std::vector<std::string>& catalog);

// Moves the entry at `from` to `to` (the others shift to make room).
// Out-of-range positions are clamped. Returns the position it ended up at.
int move(std::vector<int>& order, int from, int to);

// True when `order` is simply 0, 1, 2, ...
bool isIdentity(const std::vector<int>& order);

} // namespace appOrder
