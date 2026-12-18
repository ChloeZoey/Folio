#pragma once
// What Beam sends: one note, contact, event, to-do or whole list (or several
// together, see toBundle), in the same
// JSON the stores write (DataStores, ListStore), inside a small envelope:
//   {"folio":"beam","v":1,"type":"list","item":{ ...the store's object... }}
// Everything received is sanitized here before anyone sees it: valid UTF-8,
// no control characters, length caps per field, numbers clamped to what the
// apps can show, dates checked. Pure; host-tested in tests/beam_test.cpp.
//
// A scribble note carries its ink (the scribble file's "SCB2" bytes) in
// `ink`, base64 in the JSON. Never beamable: voice memos, and anything
// private (Journal, Expenses, Passwords, 2FA): this type has no room for them.

#include <cstdint>
#include <string>
#include <vector>

#include "apps/DataStores.hpp"
#include "apps/ListStore.hpp"

namespace beam {

enum class Kind : unsigned char { None = 0, Note = 1, Contact = 2, Event = 3, Task = 4, List = 5 };

struct Item {
    Kind kind = Kind::None;
    Note note;
    Contact contact;
    Event event;
    Task task;
    CheckList list;
    std::string ink;   // a scribble note's ink ("SCB1"/"SCB2"); empty otherwise
};

constexpr size_t kMaxItemBytes = 64 * 1024;   // an item's JSON, and anything a Palm sends
constexpr int kMaxItemsPerSession = 20;      // separate items (offers) a session
constexpr int kMaxBundleItems = 200;         // items beamed together in one bundle
constexpr size_t kMaxBundleBytes = 512 * 1024;
constexpr uint8_t kBundleKind = 6;           // the wire kind of a bundle (FolioLink Offer)
constexpr int kMaxListItems = 500;
constexpr size_t kMaxNoteBytes = 32 * 1024;
constexpr size_t kMaxInkBytes = 44 * 1024;   // base64 of it still fits kMaxItemBytes

const char* kindName(Kind k);        // "note", "contact" ... (also the JSON "type")
Kind kindFromName(const std::string& s);

std::string toJson(const Item& item);
// Parses and sanitizes; false (with a reason for the log) if it isn't a
// usable item. Ids are reset to 0: the receiver gives new ones.
bool fromJson(const std::string& json, Item& out, std::string* why = nullptr);

// Cleans every field in place (as fromJson does). False if nothing usable is
// left (an empty note, a contact without a name...).
bool sanitize(Item& item);

// Valid packed date (year 1..9999); `yearOptional` allows year 0 (birthdays).
bool validDate(int packed, bool yearOptional = false);

// Several items beamed together ("All contacts", "All notes in Personal"):
// "FBN1", then for each item a 4-byte big-endian length and its toJson().
// fromBundle parses and sanitizes each (fromJson); unreadable ones are
// skipped and counted. False if the bundle itself is malformed, holds more
// than kMaxBundleItems or nothing usable.
std::string toBundle(const std::vector<Item>& items);
bool fromBundle(const std::string& data, std::vector<Item>& out, int* unreadable = nullptr);
// "12 contacts", "3 items" (mixed kinds), or one item's title.
std::string describe(const std::vector<Item>& items);

// For the accept prompt: "Groceries" and "a list, 12 items".
std::string title(const Item& item);
std::string summary(const Item& item);

} // namespace beam
