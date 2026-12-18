#include "apps/ExpenseStore.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "core/AppVault.hpp"
#include "core/Date.hpp"
#include <cstring>
#include "core/Json.hpp"
#include "core/PrivateStore.hpp"
#include "core/Settings.hpp"
#include "core/Storage.hpp"

namespace expenses {

namespace {

const char* const kFile = "expenses.json";
const char* const kDefaults[kExpenseCategories] = {"Food", "Transport", "Shopping", "Bills", "Fun", "Health", "Other"};

struct Data {
    bool loaded = false;
    bool blocked = false;   // the file exists but couldn't be read: refuse to save over it
    bool demo = false;      // sample data for screenshots: never saved
    bool isProtected = false;   // expenses.vault: the Expenses app's own password
    bool locked = false;        // protected and not unlocked: nothing loaded, nothing saved
    std::vector<Expense> entries;
    SecureString currency = "$";              // all wipe themselves (protected Expenses)
    long long budget = 0;
    SecureString names[kExpenseCategories];
};
Data g;

AppVault& vault() { return AppVault::get(AppVault::Expenses); }

SecureString serialize(const Data& d)
{
    json::Ref root(json_object());
    json::set(root.get(), "currency", d.currency);
    json::set(root.get(), "budget", d.budget);
    json_t* cats = json_array();
    for (const std::string& n : d.names) json_array_append_new(cats, json_string(n.c_str()));
    json_object_set_new(root.get(), "categories", cats);
    json_t* arr = json_array();
    for (const Expense& e : d.entries) {
        json_t* o = json_object();
        json::set(o, "id", e.id);
        json::set(o, "date", e.date);
        json::set(o, "cents", e.cents);
        json::set(o, "cat", e.category);
        json::set(o, "income", e.income);
        json::set(o, "note", e.note);
        json_array_append_new(arr, o);
    }
    json_object_set_new(root.get(), "entries", arr);
    char* dumped = json_dumps(root.get(), JSON_INDENT(1) | JSON_PRESERVE_ORDER);
    if (!dumped) return "";
    SecureString text(dumped);
    json::freeText(dumped);   // zeroed, then freed
    return text;
}

void load()
{
    const bool demo = g.demo;
    g = Data();
    g.demo = demo;
    g.currency = settings().currency.empty() ? "$" : settings().currency;   // until expenses.json has its own
    g.loaded = true;
    SecureString text;
    if (vault().onCard()) {
        // Protected: the plain file is never read (or written).
        g.isProtected = true;
        if (!vault().isOpen()) { g.locked = true; return; }
        if (vault().demo()) return;
        if (!vault().read(text)) { g.blocked = true; return; }
        // A plain copy left by an interrupted change of protection.
        if (storage::exists(storage::path(kFile))) storage::removeFile(storage::path(kFile));
    } else {
        const secure::Read r = secure::read(kFile, text);
        g.blocked = r == secure::Read::Locked || r == secure::Read::Corrupt;
        if (r != secure::Read::Ok) return;
    }
    json_error_t err;
    json::Ref root(json_loadb(text.data(), text.size(), 0, &err));
    text.wipe();
    secmem::zero(&err, sizeof err);   // an error message can quote the text
    if (!root || !json_is_object(root.get())) {
        g.blocked = true;
        return;
    }
    json_t* o = root.get();
    g.currency = json::str(o, "currency", "$");
    if (g.currency.empty()) g.currency = "$";
    g.budget = std::max(0LL, json::integer(o, "budget"));
    size_t i;
    json_t* v;
    json_array_foreach(json_object_get(o, "categories"), i, v) {
        if (i < (size_t)kExpenseCategories && json_is_string(v)) g.names[i] = json_string_value(v);
    }
    json_array_foreach(json_object_get(o, "entries"), i, v) {
        Expense e;
        e.id = (int)json::integer(v, "id");
        e.date = (int)json::integer(v, "date");
        e.cents = json::integer(v, "cents");
        e.category = std::clamp((int)json::integer(v, "cat"), 0, kExpenseCategories - 1);
        e.income = json::boolean(v, "income");
        json_t* note = json_object_get(v, "note");
        if (json_is_string(note)) e.note.assign(json_string_value(note), json_string_length(note));
        if (e.date && e.cents > 0) g.entries.push_back(std::move(e));
    }
}

} // namespace

std::vector<Expense>& all()
{
    if (!g.loaded) load();
    return g.entries;
}

bool save()
{
    all();
    if (g.blocked || g.demo || g.locked) return false;
    if (g.isProtected) {   // sealed with the Expenses password on the storage worker
        const SecureString text = serialize(g);
        return !text.empty() && vault().write(text);
    }
    // Copied now, written out on the storage worker (see secure::writeLater).
    return secure::writeLater(kFile, [d = g](std::string& text) {
        text = serialize(d);
        return !text.empty();
    });
}

bool isProtected() { all(); return g.isProtected; }
bool locked() { all(); return g.locked; }

void unload()
{
    for (Expense& e : g.entries) e.note.wipe();
    g.currency.wipe();
    for (SecureString& n : g.names) n.wipe();
    const bool demo = g.demo;
    g = Data();
    g.demo = demo;
    g.currency = settings().currency.empty() ? "$" : settings().currency;   // until expenses.json has its own
}

SecureString toText() { all(); return serialize(g); }

bool writePlainFile(const std::string& text)
{
    if (!secure::write(kFile, text)) return false;
    storage::flush();
    SecureString back;
    return secure::read(kFile, back) == secure::Read::Ok && back == text;
}

int newId()
{
    int id = 1;
    for (const Expense& e : all()) id = std::max(id, e.id + 1);
    return id;
}

Expense* find(int id)
{
    for (Expense& e : all()) if (e.id == id) return &e;
    return nullptr;
}

void remove(int id)
{
    auto& v = all();
    v.erase(std::remove_if(v.begin(), v.end(), [id](const Expense& e) { return e.id == id; }), v.end());
}

std::string& currency() { all(); return g.currency; }
long long& budget() { all(); return g.budget; }

const char* defaultCategoryName(int c) { return kDefaults[std::clamp(c, 0, kExpenseCategories - 1)]; }

std::string categoryName(int c)
{
    all();
    c = std::clamp(c, 0, kExpenseCategories - 1);
    return g.names[c].empty() ? kDefaults[c] : g.names[c];
}

void setCategoryName(int c, const std::string& name)
{
    all();
    if (c < 0 || c >= kExpenseCategories) return;
    g.names[c] = name == kDefaults[c] ? "" : name;
}

std::vector<std::string> categoryNames()
{
    std::vector<std::string> v;
    for (int c = 0; c < kExpenseCategories; c++) v.push_back(categoryName(c));
    return v;
}

bool exportCsv(int year, int month, std::string& file, int* count)
{
    if (locked()) return false;   // only from the unlocked app
    char name[48];
    snprintf(name, sizeof name, "exports/expenses-%04d-%02d.csv", year, month);
    file = name;
    if (count) *count = money::totalsFor(all(), year, month).entries;
    storage::makeDir(storage::path("exports"));
    return storage::writeTextAtomic(storage::path(file), money::toCsv(all(), year, month, categoryNames()));
}

void seedDemo(int today)
{
    if (!all().empty()) return;
    g.demo = true;
    g.budget = 120000;
    const struct { int daysAgo; long long cents; int cat; bool income; const char* note; } k[] = {
        {0, 1250, 0, false, "Lunch with Sam"}, {0, 450, 0, false, "Coffee"}, {0, 275, 1, false, "Bus"},
        {1, 6499, 2, false, "Winter boots (sale)"}, {1, 1890, 4, false, "Movie night"},
        {2, 8420, 0, false, "Groceries"}, {3, 250000, 0, true, "Paycheck"}, {3, 4500, 1, false, "Gas"},
        {4, 12000, 3, false, "Phone + internet"}, {5, 2350, 5, false, "Pharmacy"},
        {6, 3999, 4, false, "Concert tickets"}, {8, 6300, 0, false, "Groceries"}, {9, 1500, 6, false, "Gift wrap"},
        {12, 95000, 3, false, "Rent share"},
        {35, 78000, 3, false, ""}, {38, 21000, 0, false, ""}, {40, 9000, 2, false, ""},
        {66, 70000, 3, false, ""}, {70, 30000, 0, false, ""}, {96, 82000, 3, false, ""}, {100, 41000, 4, false, ""},
        {128, 69000, 3, false, ""}, {130, 25000, 0, false, ""}, {160, 72000, 3, false, ""}, {161, 9000, 5, false, ""},
    };
    for (const auto& x : k) {
        Expense e;
        e.id = newId();
        e.date = date::addDays(today, -x.daysAgo);
        e.cents = x.cents;
        e.category = x.cat;
        e.income = x.income;
        e.note = x.note;
        g.entries.push_back(e);
    }
}

} // namespace expenses
