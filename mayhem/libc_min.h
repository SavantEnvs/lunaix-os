// The kernel's own headers (lunaix/types.h) typedef uid_t, ino_t, dev_t, ... differently from glibc,
// so a harness cannot include <stdlib.h> next to them. Declare the few libc calls it needs directly.
#ifndef MAYHEM_LIBC_MIN_H
#define MAYHEM_LIBC_MIN_H
#include <stddef.h>
#include <stdint.h>
extern void* malloc(size_t);
extern void* aligned_alloc(size_t, size_t);
extern void free(void*);
extern void* memcpy(void*, const void*, size_t);
extern void* memset(void*, int, size_t);
extern void* memchr(const void*, int, size_t);
#endif
