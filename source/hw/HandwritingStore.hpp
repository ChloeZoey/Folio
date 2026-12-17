#pragma once
// The shared handwriting recognizer plus what it has learned about this
// user (their way of writing letters they corrected, and words they use),
// kept in handwriting.json. Learned words reveal what was written, so the
// file is private data: encrypted with the rest when encryption is on.

namespace hw { class Recognizer; }

namespace hwstore {

// Built on first use: letter shapes, romfs:/words.txt, then handwriting.json.
hw::Recognizer& recognizer();
void markDirty();
void save();   // if anything changed (and the file could be read)

} // namespace hwstore
