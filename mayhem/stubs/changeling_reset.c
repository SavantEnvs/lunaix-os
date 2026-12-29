// kernel/changeling.c, compiled as-is, plus a reset of its static registry. dt_load()'s root object
// is linked into that registry; once a harness frees the input's allocations the registry would
// hold dangling nodes, so the harness clears it per input (each input then starts from scratch).
#include "../../lunaix-os/kernel/changeling.c"

void
stub_changeling_reset(void)
{
    llist_init_head(&chrysallidis);
    current_id = 0;
}
