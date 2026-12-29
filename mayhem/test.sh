#!/usr/bin/env bash
#
# mayhem/test.sh — RUN this repo's OWN functional test suite (already built by mayhem/build.sh).
# exit 0 = pass. EDIT per repo. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

# Upstream's host unit tests (lunaix-os/tests/units: device-tree + btrie), built by build.sh into
# <suite>/<name>.test. Each prints "All test done: P passed, F failed, S skipped" after asserting
# parsed values (node names, property values, memory ranges, btrie slots, ...). A binary that is
# missing, prints no summary, or reports no passed assertion counts as a failure.
U="$SRC/lunaix-os/tests/units"
passed=0 failed=0 skipped=0 ran=0
for t in "$U"/device-tree/*.test "$U"/btrie/*.test; do
  if [ ! -x "$t" ]; then echo "missing test runner: $t (build.sh should have produced it)" >&2; failed=$((failed+1)); continue; fi
  out=$(cd "$(dirname "$t")" && ./"$(basename "$t")" 2>&1); rc=$?
  echo "$out" | tail -n 25
  sum=$(printf '%s\n' "$out" | sed -n 's/^All test done: \([0-9]*\) passed, \([0-9]*\) failed, \([0-9]*\) skipped.*/\1 \2 \3/p' | tail -n1)
  if [ -z "$sum" ]; then echo "no summary from $t (rc=$rc)" >&2; failed=$((failed+1)); continue; fi
  set -- $sum
  if [ "$1" -eq 0 ]; then echo "$t asserted nothing" >&2; failed=$((failed+1)); continue; fi
  passed=$((passed+$1)); failed=$((failed+$2)); skipped=$((skipped+$3)); ran=$((ran+1))
  [ "$rc" -eq 0 ] || failed=$((failed+1))
done
# 6 device-tree suites + 1 btrie suite must all have run
[ "$ran" -eq 7 ] || { echo "expected 7 test runners, ran $ran" >&2; failed=$((failed+1)); }
emit_ctrf "lunaix-unit-tests" "$passed" "$failed" "$skipped"
