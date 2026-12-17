#pragma once
// Debug builds only: `./build.sh AUTOOPEN=<name>` opens a scene at startup
// so tools/shot.sh can screenshot it. Does nothing in normal builds.

class App;
void debugAutoOpen(App& app);

// True when the debug build was asked for "<scene>/demo": scenes may then
// fill themselves with sample data for screenshots.
bool debugDemo();

// True when the debug AUTOOPEN string contains `flag` (e.g. "/week").
bool debugFlag(const char* flag);
