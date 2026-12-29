#!/usr/bin/env bash
#
# mayhem/build.sh — build lunaix-os's host-testable units as fuzz targets, plus upstream's own unit tests.
#
# Lunaix is a hobby kernel with no host build of its own; the only things that run on a host are
# the unit tests under lunaix-os/tests/units (device-tree, btrie), which compile the kernel sources
# against stubs. The fuzz harnesses follow the same recipe: the real kernel .c files, compiled with
# the sanitizers, linked against mayhem/stubs (spike/syslog/valloc stand-ins).
set -euo pipefail

[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}"
: "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS CC LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
K="$SRC/lunaix-os"

# 1) upstream's unit tests, with the project's NORMAL flags (gcc, as upstream's makefile expects:
#    it passes gcc-only -Wno-* options). The glibc type guards avoid gid_t/uid_t/pid_t redefinition
#    clashes between <unistd.h> and lunaix/types.h on a modern host.
(
  unset SANITIZER_FLAGS DEBUG_FLAGS LIB_FUZZING_ENGINE CFLAGS LDFLAGS CXXFLAGS
  cd "$K/tests/units"
  CFLAGS="-D__gid_t_defined -D__uid_t_defined -D__pid_t_defined $COVERAGE_FLAGS" LDFLAGS="$COVERAGE_FLAGS" \
    make all CC=gcc
)

# 2) the fuzz harnesses, sanitized.
#    The kernel sources MUST be compiled with gcc: they declare the dtb's big-endian fields with
#    __attribute__((scalar_storage_order("big-endian"))) (compiler.h `_be`), which clang ignores,
#    so a clang build reads every dtb field byte-swapped. gcc has no -fsanitize=fuzzer, so gcc
#    emits -fsanitize-coverage=trace-pc, whose hook libFuzzer's runtime refuses; the gcc objects get the
#    hook renamed (objcopy) and mayhem/stubs/cov_shim.c feeds it to libFuzzer's pc-guard counters;
#    the final link is by clang.
GCC=gcc
INC="-idirafter $K/includes -I $K/tests/includes -isystem $K/tests/units/stubs/includes"
DEFS="-DCONFIG_USE_DEVICETREE -D__off_t_defined -D__gid_t_defined -D__uid_t_defined -D__pid_t_defined -Wp,-w -w"
GFLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize-coverage=trace-pc"
OBJ=/tmp/lunaix-fuzz-obj
rm -rf "$OBJ" && mkdir -p "$OBJ"

# The dtb parser walks property payloads that sit at 4-byte offsets inside the blob but are typed
# `union dtp_baseval` (8-byte aligned); UBSan's alignment check then fires on every valid dtb, even
# upstream's own samples, and is benign on the x86 host. -fno-sanitize=alignment is applied to the
# device-tree sources and their two harnesses only; every other UBSan check and ASan stay halting.
# The same goes for the ISO9660 driver, which reads packed on-disk structs through `*(u32_t*)` casts
# (mount.c:41 `*(u32_t*)vdesc->std_id` at byte offset 1 of every valid volume descriptor).
RELAX=""
obj() { # <src> -> $OBJ/<name>.o
  local o="$OBJ/$(basename "$1" .c).o"
  $GCC $GFLAGS $RELAX $INC $DEFS -c "$1" -o "$o"
  objcopy --redefine-sym __sanitizer_cov_trace_pc=__lunaix_cov_trace_pc "$o"
}
RELAX="-fno-sanitize=alignment"
for f in "$K/hal/devtree/dt.c" "$K/hal/devtree/dt_interrupt.c" "$K/hal/devtree/dtspec.c" \
         "$SRC/mayhem/stubs/changeling_reset.c"; do
  obj "$f"
done
RELAX=""
for f in "$K/libs/hash.c" "$SRC/mayhem/stubs/stubs.c" "$SRC/mayhem/stubs/vfs_stub.c"; do
  obj "$f"
done
# ISO9660 driver. file.c includes the paging headers (arch-specific); it only needs PAGE_SIZE, which
# mayhem/stubs/shim provides.
ISO_SRCS="mount directory inode rockridge utils file"
for f in $ISO_SRCS; do
  RELAX="-fno-sanitize=alignment" INC="-I $SRC/mayhem/stubs/shim $INC" obj "$K/kernel/fs/iso9660/$f.c"
done
ISO="$(for f in $ISO_SRCS; do printf '%s ' "$OBJ/$f.o"; done)"
# clang-built, uncovered helpers: leak hook, coverage hooks (libFuzzer / standalone), standalone driver
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/stubs/lsan_off.c" -o "$OBJ/lsan_off.o"
$CC $DEBUG_FLAGS -c "$SRC/mayhem/stubs/cov_shim.c" -o "$OBJ/cov_shim.o"
$CC $DEBUG_FLAGS -c "$SRC/mayhem/stubs/cov_noop.c" -o "$OBJ/cov_noop.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OBJ/standalone_main.o"
COMMON="$OBJ/stubs.o $OBJ/lsan_off.o $OBJ/hash.o"
DT="$OBJ/dt.o $OBJ/dt_interrupt.o $OBJ/dtspec.o $OBJ/changeling_reset.o"

link() { # <harness> <objs...>
  local h="$1"; shift
  case "$h" in fuzz_kcmd|fuzz_lcntls) RELAX="" ;; *) RELAX="-fno-sanitize=alignment" ;; esac
  obj "$SRC/mayhem/$h.c"
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OBJ/$h.o" "$OBJ/cov_shim.o" "$@" -o "/mayhem/$h"
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS "$OBJ/$h.o" "$OBJ/standalone_main.o" "$OBJ/cov_noop.o" "$@" -o "/mayhem/$h-standalone"
}
link fuzz_dt_load $DT $COMMON
link fuzz_fdt_memscan $DT $COMMON
link fuzz_kcmd $COMMON
link fuzz_iso9660 $ISO $OBJ/vfs_stub.o $COMMON
# Terminal line discipline: lcntl.c, ansi_cntl.c, term_io.c, rbuffer.c. process.h / kpreempt.h are
# shadowed by mayhem/stubs/shim_term (they only pull in arch-specific mm and cpu headers).
TERM_SRCS="hal/term/lcntls/lcntl hal/term/lcntls/ansi_cntl hal/term/term_io kernel/ds/rbuffer"
for f in $TERM_SRCS; do
  INC="-I $SRC/mayhem/stubs/shim_term $INC" obj "$K/$f.c"
done
TERM="$(for f in $TERM_SRCS; do printf '%s ' "$OBJ/$(basename $f).o"; done)"
INC="-I $SRC/mayhem/stubs/shim_term $INC" link fuzz_lcntls $TERM $COMMON

# 3) scripts/elftool.c: the host tool that parses an ELF file given with -i (file-input target, no
#    harness: Mayhemfile runs `/mayhem/elftool -p -i @@`). Plain clang, no kernel headers involved.
$CC $SANITIZER_FLAGS $DEBUG_FLAGS "$K/scripts/elftool.c" "$OBJ/lsan_off.o" -o /mayhem/elftool
