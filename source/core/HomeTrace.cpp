// Diagnostics for the console freezing when HOME is pressed: logs each step
// libctru takes to hand the console to the HOME Menu (see aptJumpToHomeMenu
// in libctru's apt.c) to trace.txt, so the last line written shows where it
// stopped. The GSP calls are intercepted with the linker's --wrap (Makefile).
#include "core/HomeTrace.hpp"

#include <3ds.h>
#include <cstdio>

#include "core/Storage.hpp"

extern "C" {
Result __real_GSPGPU_SaveVramSysArea(void);
Result __real_GSPGPU_ImportDisplayCaptureInfo(GSPGPU_CaptureInfo* captureinfo);
Result __real_GSPGPU_ReleaseRight(void);
Result __real_GSPGPU_AcquireRight(u8 flags);

Result __wrap_GSPGPU_SaveVramSysArea(void)
{
    storage::trace("home: saving VRAM");
    const Result r = __real_GSPGPU_SaveVramSysArea();
    storage::trace("home: VRAM saved");
    return r;
}

Result __wrap_GSPGPU_ImportDisplayCaptureInfo(GSPGPU_CaptureInfo* captureinfo)
{
    storage::trace("home: screen capture starting");
    return __real_GSPGPU_ImportDisplayCaptureInfo(captureinfo);
}

Result __wrap_GSPGPU_ReleaseRight(void)
{
    storage::trace("home: releasing the GPU");
    const Result r = __real_GSPGPU_ReleaseRight();
    storage::trace("home: GPU released, jumping to HOME");
    return r;
}

Result __wrap_GSPGPU_AcquireRight(u8 flags)
{
    storage::trace("home: taking the GPU back");
    const Result r = __real_GSPGPU_AcquireRight(flags);
    storage::trace("home: GPU taken back");
    return r;
}
}

namespace {
aptHookCookie g_lateApt;
dspHookCookie g_lateDsp, g_earlyDsp;

const char* dspName(DSP_HookType t)
{
    switch (t) {
    case DSPHOOK_ONSLEEP: return "sleep";
    case DSPHOOK_ONWAKEUP: return "wakeup";
    case DSPHOOK_ONCANCEL: return "cancel";
    default: return "?";
    }
}

void trace2(const char* a, const char* b)
{
    char line[64];
    snprintf(line, sizeof line, "%s %s", a, b);
    storage::trace(line);
}
}

namespace hometrace {

// Hooks run newest first, so one added before citro3d's runs after it, and
// a DSP hook added before ndsp's runs after the sound engine's.
void beforeGraphics()
{
    aptHook(&g_lateApt, [](APT_HookType hook, void*) {
        if (hook == APTHOOK_ONSUSPEND) storage::trace("home: graphics suspended");
    }, nullptr);
}

void beforeSound()
{
    dspHook(&g_lateDsp, [](DSP_HookType t) { trace2("home: sound engine done:", dspName(t)); });
}

void afterSound()
{
    dspHook(&g_earlyDsp, [](DSP_HookType t) { trace2("home: DSP", dspName(t)); });
}

void fini()
{
    dspUnhook(&g_earlyDsp);
    dspUnhook(&g_lateDsp);
    aptUnhook(&g_lateApt);
}

} // namespace hometrace
