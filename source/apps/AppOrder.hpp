#pragma once
// The launcher's app order (rearranged by the user), persisted to
// launcher.json as {"order": ["Clock", "Timer", ...]}. An empty or missing
// list means the catalog order. See AppOrderMath for how names are matched.

#include <vector>

namespace appOrder {

// Slot -> catalog index (apps::get); every app exactly once. Loaded on first use.
const std::vector<int>& get();
void set(const std::vector<int>& order);   // saves
void reset();                              // back to the catalog order; saves
bool isCustom();

} // namespace appOrder
