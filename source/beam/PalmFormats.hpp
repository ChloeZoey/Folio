#pragma once
// Items as Palm OS 3.5's built-in apps beam them, and back (pure; host-tested
// in tests/palm_test.cpp against samples in the form Palm's own beaming code
// writes them).
//
// Sending to a Palm (the object's Name extension and Creator ID pick the app):
//   contact -> vCard 2.1 ("Ada Lovelace.vcf", creator 'addr'): N, ORG,
//              TEL;CELL / TEL;HOME;VOICE / TEL;WORK;VOICE, EMAIL;INTERNET,
//              ADR, NOTE, BDAY. Non-ASCII text goes as
//              CHARSET=ISO-8859-1;ENCODING=QUOTED-PRINTABLE, line breaks as
//              quoted-printable =0D=0A, as Palm writes them.
//   event   -> vCalendar 1.0 VEVENT (".vcs", 'date'): local DTSTART/DTEND
//              (an untimed event is DTSTART:yyyymmdd alone), RRULE in Palm's
//              forms (D1 #0, W1 FR #0, MD1 18 #0, yearly as MD12 18 #0), the
//              title in DESCRIPTION and the note in ATTACH (Palm's mapping).
//   to-do   -> vCalendar 1.0 VTODO (".vcs", 'date': Date Book hands VTODOs
//              to To Do): DUE:yyyymmdd, STATUS, PRIORITY, DESCRIPTION, ATTACH.
//   note    -> a memo: plain text, CRLF line ends ("<first two words>.txt",
//              'memo'). A list goes the same way, one "[ ] item" a line.
// Text for the Palm is in its character set (Windows-1252, a superset of
// Latin-1); what it can't show becomes '?'. Memos are cut to 4 KB, the Memo
// Pad limit.
//
// Receiving: vCard 2.1/3.0 (several cards in one object too), vCalendar 1.0
// VEVENT and VTODO (also with SUMMARY, UTC times, VALUE=DATE), plain text and
// Palm's MIME multipart "Beam Category" bundles. Everything then goes through
// beam::sanitize like any other incoming item.

#include <string>
#include <vector>

#include "beam/Item.hpp"
#include "beam/Obex.hpp"

namespace beam {
namespace palm {

constexpr size_t kMemoBytes = 4000;
constexpr int kMaxItemsPerObject = 100;

bool toObject(const Item& item, obex::Object& out);
// Several items as one object, the way a Palm beams a category (Beam
// Category): contacts and memos (notes, lists) as a MIME multipart/mixed
// with one record a part (boundary "simple boundary", as Palm OS writes it),
// events and to-dos as one vCalendar holding every VEVENT / VTODO. `name`
// names the object ("Personal.txt"). False if they don't go to one Palm app,
// hold a scribble (Note Pad takes one drawing a beam), are more than
// kMaxItemsPerObject or come to more than kMaxItemBytes.
bool toCategoryObject(const std::vector<Item>& items, const std::string& name, obex::Object& out);

// `utcOffsetMinutes`: the console's offset, for vCalendar times in UTC (Z).
// inkColor: the pen color for a Note Pad drawing turned into a scribble.
std::vector<Item> fromObject(const obex::Object& o, int utcOffsetMinutes, uint32_t inkColor = 0xFF362A1E);
std::vector<Item> fromText(const std::string& text, int utcOffsetMinutes);   // sniffs vCard, vCalendar, MIME, memo

std::string vcard(const Contact& c);
std::string vcalEvent(const Event& e);
std::string vcalTodo(const Task& t);
std::string memoText(const std::string& body);   // CRLF, Palm charset, cut to kMemoBytes
std::string memoName(const std::string& body);   // "Grocery list.txt"

std::string toPalmCharset(const std::string& utf8);
std::string fromPalmCharset(const std::string& bytes);   // Windows-1252 to UTF-8
std::string qpEncode(const std::string& bytes);          // no soft breaks
std::string qpDecode(const std::string& text);

} // namespace palm
} // namespace beam
