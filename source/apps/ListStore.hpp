#pragma once
// Lists app data: named checklists (groceries, packing...) kept in
// lists.json, encrypted along with the other personal data when encryption
// is on (see core/PrivateStore.hpp).

#include <string>
#include <vector>

#include "apps/ListMath.hpp"

struct CheckList {
    int id = 0;
    std::string name;
    int color = 0;              // index into the Lists palette
    int icon = 0;               // listmath::Icon
    bool hideDone = false;      // checked items not shown at all
    bool doneCollapsed = false; // the Done section folded up
    int used = 0;               // bigger = opened more recently
    std::vector<listmath::Item> items;   // in the user's order
};

namespace lists {
std::vector<CheckList>& all();   // in the user's order
void save();
int newId();
CheckList* find(int id);
void markUsed(int id);           // the list was just opened
const CheckList* mostRecent();   // last opened (nullptr if there are none)
}
