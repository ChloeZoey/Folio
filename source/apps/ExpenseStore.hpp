#pragma once
// The Expenses app's data: entries plus the app's own settings (currency
// symbol, monthly budget, category names), all in expenses.json, written
// through secure::write so it is encrypted along with the other personal data.
//
//   {"currency": "$", "budget": 50000, "categories": ["Food", ...],
//    "entries": [{"id": 1, "date": 20261216, "cents": 1250, "cat": 0,
//                 "income": false, "note": "Lunch"}, ...]}
//
// Amounts are integer cents. CSV exports (exports/expenses-YYYY-MM.csv) are
// plain text on purpose, for a computer to open.

#include <string>
#include <vector>

#include "apps/ExpenseMath.hpp"

namespace expenses {

std::vector<Expense>& all();
bool save();               // false if the file couldn't be read (locked, damaged): never overwritten then
int newId();
Expense* find(int id);
void remove(int id);

std::string& currency();   // default "$"
long long& budget();       // monthly, in cents; 0 = none

// Category names (editable); an empty name falls back to the default.
std::string categoryName(int category);
void setCategoryName(int category, const std::string& name);
const char* defaultCategoryName(int category);
std::vector<std::string> categoryNames();

// Writes the month to exports/expenses-YYYY-MM.csv (not encrypted). Returns
// false if it couldn't; `file` gets the name relative to the data folder.
bool exportCsv(int year, int month, std::string& file, int* count);

// Optional password protection (core/AppVault, expenses.vault). While
// Expenses is protected and not unlocked in its app, all() is empty, the
// settings are the defaults and nothing is saved: the home screen and
// Transfer see nothing.
bool isProtected();
bool locked();                 // protected and not unlocked
void unload();                 // forget (wipe) the data; the next all() reads again
std::string toText();          // everything as expenses.json holds it
// Removing protection: writes expenses.json (waits for the card) and reads it back.
bool writePlainFile(const std::string& text);

// Debug screenshots: sample data, kept in memory (never saved).
void seedDemo(int today);

} // namespace expenses
