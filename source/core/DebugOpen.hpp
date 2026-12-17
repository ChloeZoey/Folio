#pragma once
// Debug builds only: `./build.sh AUTOOPEN=<name>` opens a scene at startup
// so tools/shot.sh can screenshot it. Does nothing in normal builds.

class App;
void debugAutoOpen(App& app);
