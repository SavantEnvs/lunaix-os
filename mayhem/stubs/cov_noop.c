// The run-once -standalone reproducers link no fuzzer runtime: the renamed gcc coverage hook
// (see cov_shim.c) is empty there.
void
__lunaix_cov_trace_pc(void)
{
}
