// Fuzzes the flattened device tree (FDT/dtb) loader as the kernel runs it at boot:
// dt_load() builds the node tree, resolves phandles and interrupt maps; then every node's
// properties and register rows are read back through the dt_getprop / dtpx_* accessors.
#include <hal/devtree.h>
#include "libc_min.h"

extern void init_export___init_devtree(void);
extern void stub_valloc_reset(void);
extern void stub_changeling_reset(void);

static void
visit(struct dtn_base* base)
{
    static const char* names[] = { "compatible", "reg", "status", "interrupts",
                                   "interrupt-parent", "ranges", "phandle",
                                   "#address-cells", "#size-cells", "dma-coherent" };
    for (size_t i = 0; i < sizeof(names) / sizeof(*names); i++) {
        struct dtp_val* v = dt_getprop(base, names[i]);
        if (v && v->str_val) {
            volatile char c = 0;
            for (unsigned int k = 0; k < v->size; k++) c ^= v->str_val[k];
        }
    }

    struct dtn* node = dtn_from(base);
    dt_proplet reg = { dtprop_compx(base->addr_c), dtprop_compx(base->sz_c), dtprop_end };
    struct dtpropx propx;
    struct dtprop_xval vals[2];

    dtpx_compile_proplet(reg);
    dtpx_prepare_with(&propx, &node->reg, reg);
    for (int row = 0; row < 64; row++) {
        if (!dtpx_extract_row(&propx, vals, 2) || !dtpx_next_row(&propx)) break;
    }
}

// Visit every node below `node` the way dt_begin_find() enumerates children (changeling_for_each).
// dt_find_next() is not used: at the last sibling it steps onto the list head and trips
// changeling_reveal()'s assert on any valid tree (hal/devtree/dt.c:724 compares the node's own link
// to the head instead of its successor).
static void
walk(struct dtn* node, int depth)
{
    morph_t *pos, *n;
    struct dtn_base* base;

    changeling_for_each(pos, n, &node->mobj)
    {
        base = &changeling_reveal(pos, dt_morpher)->base;
        visit(base);
        if (depth < 16) walk(dtn_from(base), depth + 1);
    }
}

int
LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    // dt_load() -> fdt_load() reads the fdt_header unconditionally and FATAL()s on a wrong magic by
    // design (the bootloader hands the kernel a dtb), so only blobs that carry one are loads.
    if (size < sizeof(struct fdt_header)) return -1;

    size_t sz = (size + 7) & ~(size_t)7;
    uint8_t* buf = aligned_alloc(8, sz);
    memcpy(buf, data, size);
    memset(buf + size, 0, sz - size);

    if (((struct fdt_header*)buf)->magic != FDT_MAGIC) {
        free(buf);
        return -1;
    }

    // a fresh devtree root per input; every allocation is released below
    init_export___init_devtree();
    if (dt_load((ptr_t)buf)) {
        struct dt_context* ctx = dt_main_context();
        if (ctx->root) walk(ctx->root, 0);
    }

    stub_changeling_reset();
    stub_valloc_reset();
    free(buf);
    return 0;
}
