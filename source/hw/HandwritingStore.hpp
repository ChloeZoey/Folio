#pragma once
// The shared handwriting recognizer plus what it has learned about this
// user (their way of writing letters they corrected, and words they use),
// kept in handwriting.json. Learned words reveal what was written, so the
// file is private data: encrypted with the rest when encryption is on.

namespace hw { class Recognizer; }

namespace hwstore {

// Starts building the recognizer (letter shapes, romfs:/words.txt) on a
// background thread, so the first text box opens without a pause.
void preload();
void finishPreload();   // before exit: wait for the loader thread
// Waits for that if needed, then adds what was learned (handwriting.json).
hw::Recognizer& recognizer();
void markDirty();
void save();   // if anything changed (and the file could be read)

} // namespace hwstore
