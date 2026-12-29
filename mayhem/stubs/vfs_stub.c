// The slice of the VFS / cake allocator that kernel/fs/iso9660 calls, on the host. Behaviour
// follows kernel/fs/vfs.c and kernel/mm/cake.c for what the filesystem relies on: vfs_i_alloc()
// returns a zeroed inode bound to the superblock with the fs's init_inode hook run; cake_grab()
// returns zeroed pieces of the pile's size.
#include <lunaix/fs.h>
#include <lunaix/mm/cake.h>
#include <lunaix/mm/valloc.h>

struct hstr vfs_dot = HSTR(".", 1);
struct hstr vfs_ddot = HSTR("..", 2);

static unsigned int piece_size;

struct cake_pile*
cake_new_pile(char* name, unsigned int piece, unsigned int pg_per_cake, int options)
{
    piece_size = piece;
    return (struct cake_pile*)&piece_size;
}

void*
cake_grab(struct cake_pile* pile)
{
    return vzalloc(piece_size);
}

int
cake_release(struct cake_pile* pile, void* area)
{
    vfree(area);
    return 1;
}

struct v_inode*
vfs_i_alloc(struct v_superblock* sb)
{
    struct v_inode* inode = vzalloc(sizeof(*inode));
    inode->sb = sb;
    llist_init_head(&inode->aka_dnodes);
    llist_init_head(&inode->xattrs);
    if (sb->ops.init_inode) sb->ops.init_inode(sb, inode);
    return inode;
}

struct v_inode*
vfs_i_find(struct v_superblock* sb, u32_t i_id)
{
    return NULL;
}

void
vfs_i_addhash(struct v_inode* inode)
{
}

void
vfs_assign_inode(struct v_dnode* assign_to, struct v_inode* inode)
{
    assign_to->inode = inode;
}

// iso9660_init() registers the filesystem; the harness mounts directly and never calls it.
struct filesystem* fsm_new_fs(char* name, size_t name_len) { return 0; }
void fsm_register(struct filesystem* fs) {}
