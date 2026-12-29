// Fuzzes the early-boot FDT memory scan: the kernel walks the raw dtb for /memory and
// /reserved-memory ranges and the boot reserved-memory map before any allocator exists.
#include <hal/devtree.h>
#include "libc_min.h"

int
LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    // fdt_load() reads the fdt_header unconditionally and FATAL()s on a wrong magic by design.
    if (size < sizeof(struct fdt_header)) return -1;

    size_t sz = (size + 7) & ~(size_t)7;
    uint8_t* buf = aligned_alloc(8, sz);
    memcpy(buf, data, size);
    memset(buf + size, 0, sz - size);

    if (((struct fdt_header*)buf)->magic != FDT_MAGIC) {
        free(buf);
        return -1;
    }

    struct fdt_blob fdt;
    struct fdt_memscan mscan;
    struct dt_memory_node mnode;

    fdt_load(&fdt, (ptr_t)buf);

    fdt_loc_t rsv = { .ptr = fdt.plat_rsvd_base };
    for (int i = 0; i < 64 && fdt_next_boot_rsvdmem(&fdt, &rsv, &mnode); i++) {}

    fdt_memscan_begin(&mscan, &fdt);
    for (int n = 0; n < 64 && fdt_memscan_nextnode(&mscan, &fdt); n++) {
        for (int r = 0; r < 64 && fdt_memscan_nextrange(&mscan, &mnode); r++) {}
    }

    free(buf);
    return 0;
}
