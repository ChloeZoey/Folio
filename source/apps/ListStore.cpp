#include "apps/ListStore.hpp"

#include <algorithm>
#include <cstdlib>

#include "core/Json.hpp"
#include "core/PrivateStore.hpp"

// lists.json: an array of lists, in the user's order:
//   [{"id":1, "name":"Groceries", "color":2, "icon":1, "hideDone":false,
//     "doneCollapsed":false, "used":3,
//     "items":[{"id":1, "text":"Eggs", "qty":2, "done":false}, ...]}, ...]

namespace {
const char kFile[] = "lists.json";
std::vector<CheckList> g_lists;
bool g_loaded = false;
bool g_blocked = false;   // the file exists but can't be read: never overwrite it

void load()
{
    g_loaded = true;
    std::string text;
    const secure::Read r = secure::read(kFile, text);
    g_blocked = r == secure::Read::Locked || r == secure::Read::Corrupt;
    if (r != secure::Read::Ok) return;
    json_error_t err;
    json::Ref root(json_loadb(text.data(), text.size(), 0, &err));
    if (!root || !json_is_array(root.get())) {
        g_blocked = true;
        return;
    }
    size_t i, k;
    json_t *v, *it;
    json_array_foreach(root.get(), i, v) {
        CheckList l;
        l.id = (int)json::integer(v, "id");
        l.name = json::str(v, "name");
        l.color = (int)json::integer(v, "color");
        l.icon = std::clamp((int)json::integer(v, "icon"), 0, listmath::kIcons - 1);
        l.hideDone = json::boolean(v, "hideDone");
        l.doneCollapsed = json::boolean(v, "doneCollapsed");
        l.used = (int)json::integer(v, "used");
        json_t* items = json_object_get(v, "items");
        if (json_is_array(items)) {
            json_array_foreach(items, k, it) {
                listmath::Item x;
                x.id = (int)json::integer(it, "id");
                x.text = json::str(it, "text");
                x.qty = std::clamp((int)json::integer(it, "qty"), 0, listmath::kMaxQty);
                x.done = json::boolean(it, "done");
                l.items.push_back(std::move(x));
            }
        }
        g_lists.push_back(std::move(l));
    }
}
} // namespace

namespace lists {

std::vector<CheckList>& all()
{
    if (!g_loaded) load();
    return g_lists;
}

void save()
{
    if (!g_loaded) load();
    if (g_blocked) return;
    // Copied now, written out on the storage worker (see secure::writeLater).
    secure::writeLater(kFile, [lists = g_lists](std::string& text) {
        json::Ref root(json_array());
        for (const CheckList& l : lists) {
            json_t* o = json_object();
            json::set(o, "id", l.id);
            json::set(o, "name", l.name);
            json::set(o, "color", l.color);
            json::set(o, "icon", l.icon);
            json::set(o, "hideDone", l.hideDone);
            json::set(o, "doneCollapsed", l.doneCollapsed);
            json::set(o, "used", l.used);
            json_t* items = json_array();
            for (const listmath::Item& x : l.items) {
                json_t* it = json_object();
                json::set(it, "id", x.id);
                json::set(it, "text", x.text);
                if (x.qty > 1) json::set(it, "qty", x.qty);
                json::set(it, "done", x.done);
                json_array_append_new(items, it);
            }
            json_object_set_new(o, "items", items);
            json_array_append_new(root.get(), o);
        }
        char* dumped = json_dumps(root.get(), JSON_INDENT(1) | JSON_PRESERVE_ORDER);
        if (!dumped) return false;
        text = dumped;
        free(dumped);
        return true;
    });
}

int newId()
{
    int id = 1;
    for (const CheckList& l : all()) id = std::max(id, l.id + 1);
    return id;
}

CheckList* find(int id)
{
    for (CheckList& l : all())
        if (l.id == id) return &l;
    return nullptr;
}

void markUsed(int id)
{
    CheckList* l = find(id);
    if (!l) return;
    int top = 0;
    for (const CheckList& x : g_lists) top = std::max(top, x.used);
    if (l->used == top && top > 0) return;   // already the latest: no write
    l->used = top + 1;
    save();
}

const CheckList* mostRecent()
{
    const CheckList* best = nullptr;
    for (const CheckList& l : all())
        if (!best || l.used > best->used) best = &l;
    return best;
}

} // namespace lists
