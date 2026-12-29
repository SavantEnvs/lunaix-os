// Fuzzes the ISO9660 filesystem driver on a fuzzed disk image: volume descriptor scan + mount,
// directory record parsing (with the Rock Ridge NM/PX/TF extensions), readdir, dir_lookup and file
// reads, all through the driver's own mount / inode / file operations.
//
// The input is the image from logical block 16 on: the 32 KiB system area before it is never
// parsed (the volume descriptor scan starts at LBA 16) and reads of it return zeros.
#include "libc_min.h"
#include <lunaix/fs.h>
#include <lunaix/device.h>
#include <lunaix/mm/valloc.h>
#include <lunaix/mm/cake.h>
#include "../lunaix-os/kernel/fs/iso9660/iso9660.h"

extern int iso9660_mount(struct v_superblock* vsb, struct v_dnode* mount_point);
extern void stub_valloc_reset(void);
extern struct cake_pile* drec_cache_pile;

#define SYSAREA 32768u

static const uint8_t* img;
static size_t img_len;

static int
blk_read(struct device* dev, void* buf, off_t offset, size_t len)
{
    if (offset < 0 || (size_t)offset + len < len) return -1;
    size_t end = (size_t)offset + len;
    if (end > SYSAREA + img_len) return -1;   // beyond the medium: I/O error
    uint8_t* out = buf;
    for (size_t i = 0; i < len; i++) {
        size_t pos = (size_t)offset + i;
        out[i] = pos < SYSAREA ? 0 : img[pos - SYSAREA];
    }
    return 0;
}

struct names {
    char name[8][256];
    int len[8];
    int n;
};

static void
collect(struct dir_context* dctx, const char* name, const int len, const int dtype)
{
    struct names* ns = dctx->cb_data;
    if (ns->n < 8 && len > 0 && len < 256) {
        memcpy(ns->name[ns->n], name, len);
        ns->name[ns->n][len] = 0;
        ns->len[ns->n] = len;
        ns->n++;
    }
}

static void
explore(struct v_superblock* sb, struct v_dnode* dir, int depth)
{
    struct v_inode* ino = dir->inode;
    if (!ino) return;

    // file content
    if (!check_directory_node(ino)) {
        static char buf[8192];
        ino->default_fops->read(ino, buf, sizeof(buf), 0);
        ino->default_fops->read(ino, buf, 100, 3000);
        ino->default_fops->read_page(ino, buf, 0);
        return;
    }
    if (depth > 3) return;

    struct names ns = { .n = 0 };
    struct dir_context dctx = { .cb_data = &ns, .read_complete_callback = collect };
    struct v_file file = { .inode = ino, .dnode = dir, .ops = ino->default_fops };

    for (u32_t pos = 0; pos < 24; pos++) {
        file.f_pos = pos;
        if (!ino->default_fops->readdir(&file, &dctx)) break;
    }

    for (int i = 0; i < ns.n; i++) {
        struct v_dnode* child = vzalloc(sizeof(*child));
        child->super_block = sb;
        child->parent = dir;
        child->name = HSTR(ns.name[i], ns.len[i]);
        hstr_rehash(&child->name, HSTR_FULL_HASH);
        if (ino->ops->dir_lookup(ino, child) == 0) explore(sb, child, depth + 1);
    }
}

int
LLVMFuzzerInitialize(int* argc, char*** argv)
{
    // what iso9660_init() does besides registering the fs (which needs the real fs manager)
    drec_cache_pile = cake_new_pile("iso_drec", sizeof(struct iso_drecache), 1, 0);
    hstr_rehash(&vfs_dot, HSTR_FULL_HASH);
    hstr_rehash(&vfs_ddot, HSTR_FULL_HASH);
    return 0;
}

int
LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    img = data;
    img_len = size;

    struct device* dev = vzalloc(sizeof(*dev));
    dev->ops.read = blk_read;

    struct v_superblock* sb = vzalloc(sizeof(*sb));
    sb->dev = dev;
    llist_init_head(&sb->sb_list);

    struct v_dnode* root = vzalloc(sizeof(*root));
    root->super_block = sb;

    if (iso9660_mount(sb, root) == 0) explore(sb, root, 0);

    stub_valloc_reset();
    return 0;
}
