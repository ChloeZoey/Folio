# Voice memos

Recording is unchanged by compression: the microphone's samples (mono, 16-bit, 10.9 kHz)
go into memory and are saved as a `.wav` the moment you stop, so nothing can be lost to a
slow encoder. Then a background worker at the lowest priority compresses the memo:

- **Codec:** Opus (libopus), speech mode.
  - Resampled by exactly 11/10 to 12 kHz (the mic hears nothing above 5.4 kHz anyway).
  - 20 ms frames, ~16 kbps VBR, encoder complexity 1.
  - In a standard Ogg Opus file (`memos/<id>.opus`) that phones, browsers and VLC play.
  - About 80–110 KB a minute instead of 1.3 MB (12–16x smaller; quiet pauses cost less).
- **Safe:** it writes `<id>.opus.part`, decodes all of it again to check it, renames it and
  only then deletes the `.wav`.
  - Closing Folio, deleting the memo, re-encrypting or restoring a backup part-way leaves the
    `.wav` (compressing starts over next time Voice opens).
  - With data encryption on, the Ogg bytes are encrypted (same PKV1 blocks as before), never
    the other way round.
- **Old 3DS:** encoding a minute of speech takes about 86 ms on a fast PC core.
  - Scaling by ~300x for a 268 MHz ARM11 without SIMD (a deliberately pessimistic factor)
    gives roughly 25–30 s of processor time per minute of audio, i.e. well under real time
    but not by a safe enough margin to do while recording; hence afterwards, in the
    background.
  - A 10-minute memo may take several minutes to compress (it only gets time the screen
    doesn't need), and the top screen shows *Compressing NN%*.
- **Playing** a compressed memo starts at once.
  - It is decoded (about 17 ms per minute on the PC, so a few seconds per minute on an Old
    3DS) on a thread below the UI while it plays, the part you're listening to (or scrubbing
    to) first.
  - If you jump past what's decoded, it says *Loading…* for a moment.
  - Scrubbing and skipping work as before.
- **Old memos** (recorded before this) play as they are. *Options (Y) ▸ Compress old
  memos…* says how much space they take and roughly what they'd take, compresses them in
  the background after you confirm, and reports the space saved.
- **Transfer** offers each compressed memo as its `.opus` (small) and as a `.wav` made on
  the fly (12 kHz, plays anywhere); memos not compressed yet download as `.wav`.
- Backups and the Transfer `.tar` include `.opus` files.

[← Back to the README](../README.md)
