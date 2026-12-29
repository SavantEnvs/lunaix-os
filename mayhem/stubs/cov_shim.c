// gcc's -fsanitize-coverage=trace-pc calls __sanitizer_cov_trace_pc() on every basic block, but
// libFuzzer's runtime aborts if that old flavour is hit. build.sh renames the hook in the gcc-built
// objects to __lunaix_cov_trace_pc (objcopy --redefine-sym), and this maps each call site (its
// return address) onto one of N inline 8-bit counters, the flavour libFuzzer supports. Slots are hashed, so two
// sites can share one; that only coarsens the feedback.
#include <stdint.h>

#define NSLOTS (1u << 16)
static uint8_t counters[NSLOTS];

extern void __sanitizer_cov_8bit_counters_init(uint8_t* start, uint8_t* stop);

__attribute__((constructor)) static void
cov_shim_init(void)
{
    __sanitizer_cov_8bit_counters_init(counters, counters + NSLOTS);
}

void
__lunaix_cov_trace_pc(void)
{
    uintptr_t pc = (uintptr_t)__builtin_return_address(0);
    uint8_t* c = &counters[(pc * 0x9E3779B97F4A7C15ull) >> 48];
    if (*c != 255) (*c)++;
}
