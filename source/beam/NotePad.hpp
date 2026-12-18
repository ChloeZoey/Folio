#pragma once
// Palm OS Note Pad records (creator 'npad', the hand-drawn notes app on Palm
// OS 3.5 and later), and Folio scribbles to and from them.
//
// The record, as pilot-link's notepad reader describes it (only the layout
// was taken from it, no code). Big-endian:
//   created, changed   7 x u16 each: sec, min, hour, day, month, year, unknown
//   flags              u16: 0x01 body, 0x02 name, 0x04 alarm
//   [alarm]            7 x u16, when flags has 0x04
//   [name]             NUL-terminated, padded to an even length, with 0x02
//   [body]             with 0x01: u32 bodyLen, width, height, unknown,
//                      dataType, dataLen, then dataLen bytes
// The picture is one bit a pixel, 1 = black, leftmost pixel in the high bit,
// each row a whole number of 16-bit words (Note Pad's width 152 is stored as
// 160 bits). dataType 0 is the rows as they are, 1 is (count, byte) pairs
// (the byte repeated count times, rows run together), 2 is a PNG (Palm OS 5;
// not read here).
//
// A scribble is Folio's ink ("SCB2": strokes on a 320 x 200 page, see
// ScribbleScene). A picture becomes strokes along each row's runs of black
// pixels, scaled up to fill the page; ink goes the other way by drawing the
// strokes into a picture the size of Note Pad's.

#include <cstdint>
#include <string>
#include <vector>

namespace beam {
namespace notepad {

struct Stamp {
    int year = 0, month = 0, day = 0, hour = 0, min = 0, sec = 0;
};

struct Image {
    std::string title;          // "" if the note has none
    int width = 0, height = 0;  // pixels, the width as the record gives it
    int rowBytes = 0;           // bytes a row takes in `bits`
    std::vector<uint8_t> bits;  // rowBytes * height
    Stamp created;
    bool black(int x, int y) const
    {
        return x >= 0 && y >= 0 && x < width && y < height && (bits[(size_t)y * rowBytes + x / 8] & (0x80 >> (x & 7)));
    }
};

// False (with a reason) unless `rec` is a whole Note Pad record with a
// picture Folio can read.
bool parse(const std::string& rec, Image& out, std::string* why = nullptr);

// A Note Pad record (flags: body and name) with the picture run-length coded.
std::string build(const Image& img, const Stamp& when);

constexpr int kPageW = 320, kPageH = 200;   // a scribble's page
constexpr int kPalmW = 152;                 // Note Pad's picture width

// The picture as scribble ink ("SCB2" on a white page), strokes in `color`.
// "" if there is nothing black in it.
std::string inkFromImage(const Image& img, uint32_t color);

// Scribble ink ("SCB1"/"SCB2") drawn into a Note Pad picture, the reverse of
// inkFromImage: 152 wide, as tall as the last Note Pad note read from a Palm
// (100 until one is), so a Palm drawing comes back as it was. False if the
// ink can't be read or has no strokes.
bool imageFromInk(const std::string& ink, Image& out);

} // namespace notepad
} // namespace beam
