// Host stand-in for the paging header: kernel/fs/iso9660/file.c only needs PAGE_SIZE from it.
#ifndef MAYHEM_SHIM_PAGETABLE_H
#define MAYHEM_SHIM_PAGETABLE_H
#define PAGE_SIZE 4096
#endif
