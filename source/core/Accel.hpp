#pragma once
// The accelerometer is off unless a screen needs it (it draws power): the
// Level and the text editor (shake to undo) ask for it while they are open.
// Counted, so one closing doesn't switch it off under another.

namespace accel {
void acquire();
void release();
} // namespace accel
