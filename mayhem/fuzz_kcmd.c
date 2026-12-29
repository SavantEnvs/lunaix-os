// Fuzzes the kernel command line parser (key=value options -> option hashtable) and the lookup.
// kcmd.c is included so the static `options` table can be reset between inputs.
#include "../lunaix-os/kernel/kcmd.c"

#include "libc_min.h"

extern void stub_valloc_reset(void);

int
LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    // the loader hands the kernel a NUL-terminated string
    char* cmd = malloc(size + 1);
    memcpy(cmd, data, size);
    cmd[size] = 0;

    hashtable_init(options);
    kcmd_parse_cmdline(cmd);

    // look every token up again
    for (char *p = cmd, *q; *p; p = q) {
        while (*p == ' ') p++;
        q = p;
        while (*q && *q != ' ') q++;
        char saved = *q;
        char* eq = memchr(p, '=', q - p);
        char* e = eq ? eq : q;
        if (e > p) {
            *e = 0;
            char* val;
            kcmd_get_option(p, &val);
            *e = eq ? '=' : saved;
        }
        if (!*q) break;
        if (*q == 0) break;
    }

    memset(options, 0, sizeof(options));
    stub_valloc_reset();
    free(cmd);
    return 0;
}
