#pragma once
// Reading a contacts (.vcf) or calendar (.ics / .vcs) file uploaded on the
// Wi-Fi Transfer pages (pure: host-tested in tests/import_test.cpp).
//
// A phone's whole export can be thousands of lines, so the file isn't read
// in one go: it is cut into its cards, events and to-dos (BEGIN:VCARD ...
// END:VCARD and so on; reminders inside an event, VALARM, are left out) and
// each one goes through the reader Beam uses for Palm objects
// (beam::palm::fromText: vCard 2.1/3.0/4.0, vCalendar 1.0 and iCalendar,
// folded lines, quoted-printable, CRLF or LF), then beam::sanitize.
// Pictures and other binary values (PHOTO, LOGO, SOUND, KEY) are dropped
// before that: they're most of a phone export's bytes and Folio keeps none.
//
// Duplicates: a contact with the same name and a phone number or email in
// common (or neither has any) as one already in Folio or earlier in the
// file; an event with the same title, day and time; a to-do with the same
// title and due date.

#include <cstddef>
#include <string>
#include <vector>

#include "apps/DataStores.hpp"

namespace importer {

constexpr size_t kMaxEntries = 2000;   // per file

enum class Kind : unsigned char { Contact, Event, Task };
enum class Dup : unsigned char { None, InFolio, InFile };

struct Entry {
    Kind kind = Kind::Contact;
    Dup dup = Dup::None;
    Contact contact;
    Event event;
    Task task;
};

struct Result {
    std::vector<Entry> entries;
    int skipped = 0;          // parts that couldn't be read (or had nothing Folio keeps)
    int binaryDropped = 0;    // photos and the like left out
    bool truncated = false;   // more than kMaxEntries
    bool recognized = false;  // had any BEGIN:VCARD / VEVENT / VTODO
};

// `data[offset, offset + length)` is the file. `utcOffsetMinutes`: the
// console's offset east of UTC, for times written in UTC.
Result parse(const std::string& data, size_t offset, size_t length, int utcOffsetMinutes);
inline Result parse(const std::string& data, int utcOffsetMinutes) { return parse(data, 0, data.size(), utcOffsetMinutes); }

// Marks entries already in Folio (the given stores) or earlier in the list.
void markDuplicates(std::vector<Entry>& entries, const std::vector<Contact>& contacts, const std::vector<Event>& events,
                    const std::vector<Task>& tasks);

bool sameContact(const Contact& a, const Contact& b);
bool sameEvent(const Event& a, const Event& b);
bool sameTask(const Task& a, const Task& b);

// For the preview: "Ada Lovelace", "Dentist", ...
std::string title(const Entry& e);

} // namespace importer
