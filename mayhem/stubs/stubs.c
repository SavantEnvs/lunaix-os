// Host stand-ins for the kernel services the fuzzed units call (spike, syslog, valloc).
// Same role as lunaix-os/tests/units/stubs, but: assertion failures abort() (a crash with a CWE, not
// a silent _exit), logging is silent (speed), and valloc tracks every allocation so a harness can
// release everything between inputs (each input then depends only on itself).
#include <lunaix/spike.h>
#include <lunaix/syslog.h>
#include <lunaix/mm/valloc.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>

// <stdlib.h> declares a conflicting valloc(), so name the libc allocator functions directly
extern void* malloc(size_t);
extern void* aligned_alloc(size_t, size_t);
extern void* calloc(size_t, size_t);
extern void* realloc(void*, size_t);
extern void free(void*);
extern void* memset(void*, int, size_t);
extern void abort(void) __attribute__((noreturn));

void
__assert_fail(const char* expr, const char* file, unsigned int line)
{
    fprintf(stderr, "assertion failed: %s (%s:%u)\n", expr, file, line);
    abort();
}

void
kprintf_m(const char* component, const char* fmt, va_list args)
{
    (void)component; (void)fmt; (void)args;
}

void
kprintf_v(const char* component, const char* fmt, ...)
{
    (void)component; (void)fmt;
}

static void** live;
static size_t nlive, caplive;

static void*
track(void* p)
{
    if (nlive == caplive) {
        caplive = caplive ? caplive * 2 : 256;
        live = realloc(live, caplive * sizeof(void*));
        if (!live) abort();
    }
    live[nlive++] = p;
    return p;
}

// free every allocation made through valloc*() since the last call
void
stub_valloc_reset(void)
{
    for (size_t i = 0; i < nlive; i++) free(live[i]);
    nlive = 0;
}

static void
untrack(void* p)
{
    for (size_t i = nlive; i-- > 0;) {
        if (live[i] == p) {
            live[i] = live[--nlive];
            free(p);
            return;
        }
    }
}

// 64-byte aligned like the kernel's allocator hands out (struct koption is align(64))
static void*
amalloc(size_t size, int zero)
{
    size = (size + 63) & ~(size_t)63;
    void* p = aligned_alloc(64, size ? size : 64);
    if (!p) abort();
    if (zero) memset(p, 0, size ? size : 64);
    return track(p);
}

void* valloc(unsigned int size) { return amalloc(size, 0); }
void* vzalloc(unsigned int size) { return amalloc(size, 1); }
void* vcalloc(unsigned int size, unsigned int count) { return amalloc((size_t)size * count, 1); }
void vfree(void* ptr) { untrack(ptr); }
void vfree_safe(void* ptr) { if (ptr) untrack(ptr); }
void* valloc_dma(unsigned int size) { return valloc(size); }
void* vzalloc_dma(unsigned int size) { return vzalloc(size); }
void vfree_dma(void* ptr) { untrack(ptr); }
void valloc_init() {}
void valloc_ensure_valid(void* ptr) { (void)ptr; }
