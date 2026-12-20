#!/usr/bin/env bash
# Checks how run_nbody.sh handles a CPU pin it cannot apply and perf counters
# it cannot read, with stand-ins for taskset, perf and Valgrind. Run from anywhere:
#
#   tools/nbody/test_run_nbody.sh
#
# Uses QUICK=1 and the build directory of run_nbody.sh (BUILD_DIR to change it).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
RUN="$ROOT/tools/nbody/run_nbody.sh"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
fail() { echo "FAIL: $*" >&2; exit 1; }

# A taskset that cannot pin to any CPU.
mkdir -p "$WORK/bin-nopin"
cat > "$WORK/bin-nopin/taskset" <<'SH'
#!/bin/sh
echo "taskset: failed to set pid 0's affinity: Invalid argument" >&2
exit 1
SH

# A perf that counts cycles and cache events but not instructions.
mkdir -p "$WORK/bin-perf"
cat > "$WORK/bin-perf/perf" <<'SH'
#!/bin/sh
out=
while [ $# -gt 0 ]; do
  case "$1" in
    -o) out="$2"; shift 2 ;;
    --) shift; break ;;
    stat|-x,) shift ;;
    -e) shift 2 ;;
    *) break ;;
  esac
done
"$@" > /dev/null; status=$?
if [ -n "$out" ]; then exec 2> "$out"; fi
{
  echo "1000000,,cycles,1000000,100.00,,"
  echo "<not supported>,,instructions,0,100.00,,"
  echo "5000,,cache-references,1000000,100.00,,"
  echo "500,,cache-misses,1000000,100.00,,"
  echo "200,,L1-dcache-load-misses,1000000,100.00,,"
} >&2
exit $status
SH

# A failed run, an incomplete summary, and four valid rows.
cat > "$WORK/bin-perf/valgrind" <<'SH'
#!/bin/sh
case "$*" in
  *"--layout aos --kernel force "*) echo "valgrind: Unrecognised instruction" >&2; exit 1 ;;
  *"--layout soa --kernel force "*) echo "==42== D refs: 1,000" >&2; exit 0 ;;
esac
echo "==42== D refs: 1,000" >&2
echo "==42== D1  misses: 50" >&2
echo "==42== LLd misses: 10" >&2
SH
chmod +x "$WORK"/bin-*/*

echo "== pin that cannot be applied"
out="$WORK/nopin"
if PATH="$WORK/bin-nopin:$PATH" PIN_CPU=4 QUICK=1 OUT_DIR="$out" "$RUN" > "$WORK/nopin.log" 2>&1; then
  fail "run_nbody.sh exited 0 with a pin that taskset cannot apply"
fi
grep -q "cannot pin to CPU 4" "$WORK/nopin.log" || fail "no error message about the pin"
[[ ! -e "$out/sweep_force.csv" ]] || fail "timings ran without the requested pin"

echo "== perf without the instructions counter"
out="$WORK/perf"
PATH="$WORK/bin-perf:$PATH" PERF="$WORK/bin-perf/perf" QUICK=1 OUT_DIR="$out" "$RUN" > "$WORK/perf.log" 2>&1 \
  || { tail -20 "$WORK/perf.log"; fail "run_nbody.sh stopped when a perf counter was missing"; }
[[ "$(wc -l < "$out/perf.csv")" -eq 7 ]] || fail "perf.csv should have a header and 6 rows"
grep -q '^aos,force,8192,1000000,,,5000,500,200$' "$out/perf.csv" || fail "unexpected perf.csv row: $(sed -n 2p "$out/perf.csv")"
grep -q instructions "$out/perf_missing.txt" || fail "perf_missing.txt does not name the missing counter"
[[ "$(wc -l < "$out/cachegrind.csv")" -eq 5 ]] || fail "expected 4 complete cachegrind rows"
grep -Fxq 'aosoa,force,1024,1000,50,10,5.0' "$out/cachegrind.csv" || fail "lost the next valid cachegrind row"
grep -q '^== done' "$WORK/perf.log" || fail "the sweep did not reach its end"

echo "PASS"
