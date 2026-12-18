#pragma once
// Just enough of libctru for core/Crypto.cpp to build on the PC (benchmarks).
#include <cstddef>
#include <cstdint>
#include <cstdlib>

typedef int32_t Result;
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int64_t s64;
#define R_SUCCEEDED(r) ((r) >= 0)

inline Result psInit() { return 0; }
inline void psExit() {}
inline Result PS_GenerateRandomBytes(void* out, size_t n)
{
    for (size_t i = 0; i < n; i++) ((uint8_t*)out)[i] = (uint8_t)rand();
    return 0;
}
inline u64 svcGetSystemTick() { return 0; }

// core/AppVault.cpp hooks APT to close open vaults on sleep/HOME; the PC never
// sleeps, so the hook is recorded and never called.
typedef enum { APTHOOK_ONSUSPEND = 0, APTHOOK_ONRESTORE, APTHOOK_ONSLEEP, APTHOOK_ONWAKEUP, APTHOOK_ONEXIT } APT_HookType;
typedef void (*aptHookFn)(APT_HookType hook, void* param);
typedef struct tag_aptHookCookie {
    struct tag_aptHookCookie* next;
    aptHookFn callback;
    void* param;
} aptHookCookie;
inline void aptHook(aptHookCookie* cookie, aptHookFn callback, void* param)
{
    cookie->next = nullptr;
    cookie->callback = callback;
    cookie->param = param;
}
