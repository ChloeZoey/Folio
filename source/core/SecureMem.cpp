// The global operator new/delete, replaced so freed C++ memory is zeroed
// (see core/SecureMem.hpp). new is plain malloc, as libstdc++'s own; delete
// zeros the whole block (malloc_usable_size: newlib on the console, glibc
// in the host tests) and frees it. Every C++ allocation in Folio goes
// through here, on every thread.
//
// The over-aligned (std::align_val_t) forms are left to libstdc++: nothing
// secret uses over-aligned types.

#include "core/SecureMem.hpp"

#include <atomic>
#include <cstdlib>
#include <malloc.h>
#include <new>

namespace secmem {

void freeZeroed(void* p)
{
    if (!p) return;
    zero(p, malloc_usable_size(p));
    free(p);
}

namespace {
std::atomic<bool> g_scrub{false};
}

void requestScrub() { g_scrub.store(true); }
bool takeScrubRequest() { return g_scrub.exchange(false); }

} // namespace secmem

namespace {
void* allocate(size_t n)
{
    for (;;) {
        if (void* p = malloc(n ? n : 1)) return p;
        std::new_handler h = std::get_new_handler();
        if (!h) abort();   // as an uncaught std::bad_alloc would (Folio builds without exceptions)
        h();
    }
}

void* allocateNoThrow(size_t n) noexcept { return malloc(n ? n : 1); }
} // namespace

void* operator new(size_t n) { return allocate(n); }
void* operator new[](size_t n) { return allocate(n); }
void* operator new(size_t n, const std::nothrow_t&) noexcept { return allocateNoThrow(n); }
void* operator new[](size_t n, const std::nothrow_t&) noexcept { return allocateNoThrow(n); }

void operator delete(void* p) noexcept { secmem::freeZeroed(p); }
void operator delete[](void* p) noexcept { secmem::freeZeroed(p); }
void operator delete(void* p, size_t) noexcept { secmem::freeZeroed(p); }
void operator delete[](void* p, size_t) noexcept { secmem::freeZeroed(p); }
void operator delete(void* p, const std::nothrow_t&) noexcept { secmem::freeZeroed(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { secmem::freeZeroed(p); }
