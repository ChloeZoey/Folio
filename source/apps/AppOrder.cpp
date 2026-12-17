#include "apps/AppOrder.hpp"

#include <string>

#include "apps/AppOrderMath.hpp"
#include "apps/AppRegistry.hpp"
#include "core/Json.hpp"
#include "core/Storage.hpp"

namespace appOrder {

namespace {
const char* const kFile = "launcher.json";
std::vector<int> g_order;
bool g_loaded = false;

std::vector<std::string> catalogNames()
{
    std::vector<std::string> names;
    for (int i = 0; i < apps::count(); i++) names.push_back(apps::get(i).name);
    return names;
}

void load()
{
    g_loaded = true;
    std::vector<std::string> saved;
    json::Ref root = json::load(storage::path(kFile));
    json_t* list = root ? json_object_get(root.get(), "order") : nullptr;
    if (json_is_array(list)) {
        size_t i;
        json_t* v;
        json_array_foreach(list, i, v) {
            if (json_is_string(v)) saved.push_back(json_string_value(v));
        }
    }
    g_order = resolve(saved, catalogNames());
}

void save()
{
    json::Ref root(json_object());
    json_t* list = json_array();
    if (!isIdentity(g_order))   // the catalog order is stored as an empty list
        for (int i : g_order) json_array_append_new(list, json_string(apps::get(i).name));
    json_object_set_new(root.get(), "order", list);
    json::save(storage::path(kFile), root.get());
}
} // namespace

const std::vector<int>& get()
{
    if (!g_loaded) load();
    return g_order;
}

void set(const std::vector<int>& order)
{
    g_loaded = true;
    g_order = order;
    save();
}

void reset()
{
    g_loaded = true;
    g_order = resolve({}, catalogNames());
    save();
}

bool isCustom() { return !isIdentity(get()); }

} // namespace appOrder
