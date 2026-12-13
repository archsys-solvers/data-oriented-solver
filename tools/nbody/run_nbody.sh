#!/usr/bin/env bash
# N-body layout sweep on Linux: build, test, timings, perf stat, cachegrind and
# heapline. Writes results and build details in $OUT_DIR (default: nbody_results/local).
#
#   tools/nbody/run_nbody.sh            full run
#   QUICK=1 tools/nbody/run_nbody.sh    short sweep (smoke test)
#   PIN_CPU=4                           CPU used by taskset (default: no pinning)
#   HEAPLINE_DIR=/path/to/heapline      source tree of the heapline heap tracer
#                                       (https://github.com/ethan-puyaubreau/heapline);
#                                       the footprint step runs only when it is set
#
# perf and valgrind are optional too: a missing tool skips its step. Their
# counts cover the whole process, initialization included, not only the kernel.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="${BUILD_DIR:-$ROOT/build/nbody}"
OUT="${OUT_DIR:-$ROOT/nbody_results/local}"
HEAPLINE_DIR="${HEAPLINE_DIR:-}"
PIN_CPU="${PIN_CPU:-}"
QUICK="${QUICK:-0}"
LAYOUTS=(aos soa aosoa)
mkdir -p "$OUT"

pin() { if [[ -n "$PIN_CPU" ]] && command -v taskset >/dev/null; then taskset -c "$PIN_CPU" "$@"; else "$@"; fi; }

echo "== build"
cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON >/dev/null
cmake --build "$BUILD" --target nbody_benchmark test_nbody -j >/dev/null
ctest --test-dir "$BUILD" -R '^nbody$' --output-on-failure | tail -3
BENCH="$BUILD/nbody_benchmark"

if [[ -f "$BUILD/compile_commands.json" ]]; then
  cp "$BUILD/compile_commands.json" "$OUT/nbody_compile_commands.json"
else
  rm -f "$OUT/nbody_compile_commands.json"
  echo "Compiler command export unavailable with this CMake generator." >&2
fi

echo "== machine"
{
  echo "date: $(date -Iseconds)"
  echo "kernel: $(uname -sr)"
  echo "commit: $(git -C "$ROOT" rev-parse HEAD)$(git -C "$ROOT" diff --quiet HEAD -- || echo ' (modified)')"
  echo "compiler: $(grep -m1 CMAKE_CXX_COMPILER: "$BUILD/CMakeCache.txt" | cut -d= -f2) $(grep -m1 CMAKE_CXX_COMPILER_VERSION "$BUILD/CMakeFiles/"*/CMakeCXXCompiler.cmake 2>/dev/null | grep -o '"[^"]*"')"
  lscpu | grep -E "Model name|^CPU\(s\)|L1d|L2|L3"
  echo "pinned cpu: ${PIN_CPU:-none}"
} | tee "$OUT/machine.txt"

# ---------------------------------------------------------------- 1. timing
echo "== timing sweep"
if [[ "$QUICK" == 1 ]]; then
  FORCE_N=(512 2048 8192);  INT_N=(10000 1000000)
else
  FORCE_N=(256 512 1024 2048 4096 8192 16384 32768)
  INT_N=(10000 30000 100000 300000 1000000 3000000 10000000)
fi
"$BENCH" --header | tee "$OUT/sweep_force.csv" > "$OUT/sweep_integrate.csv"
for n in "${FORCE_N[@]}"; do
  reps=5; (( n >= 16384 )) && reps=3
  for l in "${LAYOUTS[@]}"; do pin "$BENCH" --layout "$l" --kernel force --n "$n" --reps "$reps" >> "$OUT/sweep_force.csv"; done
done
for n in "${INT_N[@]}"; do
  reps=30; (( n >= 1000000 )) && reps=10
  for l in "${LAYOUTS[@]}"; do pin "$BENCH" --layout "$l" --kernel integrate --n "$n" --reps "$reps" >> "$OUT/sweep_integrate.csv"; done
done

# ---------------------------------------------------------------- 2. perf stat
echo "== perf stat"
PERF="$(ls /usr/lib/linux-tools/*/perf 2>/dev/null | head -1 || true)"   # distro wrapper /usr/bin/perf fails on WSL kernels
[[ -z "$PERF" ]] && PERF="$(command -v perf || true)"
perf_ok() { [[ -n "$PERF" ]] && "$PERF" stat -x, -e cycles true 2>&1 | grep -qE '^[0-9]+,'; }
EVENTS=cycles,instructions,cache-references,cache-misses,L1-dcache-load-misses
if perf_ok; then
  echo "layout,kernel,n,cycles,instructions,ipc,cache_references,cache_misses,l1d_load_misses" > "$OUT/perf.csv"
  rm -f "$OUT/perf_unavailable.txt"
  for spec in "force 8192" "integrate 4000000"; do
    set -- $spec; k=$1; n=$2
    for l in "${LAYOUTS[@]}"; do
      "$PERF" stat -x, -e "$EVENTS" -o "$OUT/.perf_raw" -- $( [[ -n "$PIN_CPU" ]] && echo taskset -c "$PIN_CPU" ) \
        "$BENCH" --layout "$l" --kernel "$k" --n "$n" --reps 3 > /dev/null
      # Hybrid CPUs name the events cpu_core/cycles/ and so on.
      get() { grep -E ",(cpu_core/)?$1/?," "$OUT/.perf_raw" | head -1 | cut -d, -f1; }
      cy=$(get cycles); in=$(get instructions)
      echo "$l,$k,$n,$cy,$in,$(python3 -c "print(round($in/$cy,3))"),$(get cache-references),$(get cache-misses),$(get L1-dcache-load-misses)" >> "$OUT/perf.csv"
    done
  done
  rm -f "$OUT/.perf_raw"
else
  echo "Hardware counters unavailable here (WSL2/VM without PMU): perf stat reports <not supported>." \
    > "$OUT/perf_unavailable.txt"
  echo "  skipped: $(cat "$OUT/perf_unavailable.txt")"
  rm -f "$OUT/perf.csv"
fi

# ----------------------------------------------------- 3. cachegrind (simulated)
echo "== cachegrind"
if command -v valgrind >/dev/null; then
  # Simulate the L1d and the L2 of the measured CPU (cachegrind's LL stands in
  # for the L2), read from sysfs, and record the geometry.
  geom() {  # level, type -> size,ways,line for cachegrind
    local d
    for d in /sys/devices/system/cpu/cpu"${PIN_CPU:-0}"/cache/index*; do
      if [[ "$(cat "$d/level")" == "$1" && "$(cat "$d/type")" == "$2" ]]; then
        echo "$(( $(tr -d K < "$d/size") * 1024 )),$(cat "$d/ways_of_associativity"),$(cat "$d/coherency_line_size")"
        return
      fi
    done
  }
  D1="$(geom 1 Data)"; L2="$(geom 2 Unified)"
  echo "cachegrind D1=$D1 LL=$L2" >> "$OUT/machine.txt"
  echo "layout,kernel,n,d_refs,d1_misses,ll_misses,d1_miss_rate_pct" > "$OUT/cachegrind.csv"
  CG_FORCE=4096; CG_INT=300000; [[ "$QUICK" == 1 ]] && { CG_FORCE=1024; CG_INT=100000; }
  for spec in "force $CG_FORCE" "integrate $CG_INT"; do
    set -- $spec; k=$1; n=$2
    for l in "${LAYOUTS[@]}"; do
      log="$(valgrind --tool=cachegrind --cache-sim=yes --I1=32768,8,64 --D1="$D1" --LL="$L2" \
        --cachegrind-out-file=/dev/null "$BENCH" --layout "$l" --kernel "$k" --n "$n" --reps 1 2>&1 >/dev/null)"
      num() { echo "$log" | grep -E "^==[0-9]+== $1" | head -1 | sed -E 's/^==[0-9]+== [^:]*:[ ]*//' | awk '{gsub(",","",$1); print $1}'; }
      refs=$(num "D refs"); d1=$(num "D1  misses"); ll=$(num "LLd misses")
      echo "$l,$k,$n,$refs,$d1,$ll,$(python3 -c "print(round(100*$d1/$refs,3))")" >> "$OUT/cachegrind.csv"
    done
  done
else
  echo "valgrind not installed, skipped"
fi

# -------------------------------------------------------------- 4. heapline
echo "== heapline"
if [[ -n "$HEAPLINE_DIR" && -f "$HEAPLINE_DIR/CMakeLists.txt" ]]; then
  HB="$BUILD/heapline"
  cmake -S "$HEAPLINE_DIR" -B "$HB" -DCMAKE_BUILD_TYPE=Release -DHEAPLINE_ENABLE_TESTS=OFF >/dev/null
  cmake --build "$HB" -j >/dev/null
  LIB="$(find "$HB" -name 'libheapline.so' | head -1)"
  echo "layout,split,kernel,n,allocs,frees,peak_heap_bytes,vmhwm_bytes,resident_model_bytes" > "$OUT/heapline.csv"
  HN=4000000; [[ "$QUICK" == 1 ]] && HN=200000
  for split in 0 1; do
    for l in "${LAYOUTS[@]}"; do
      [[ "$l" == aos && "$split" == 1 ]] && continue      # AoS cannot split cold fields
      rec="$OUT/.hl.csv"; rm -f "$rec"
      args=(--layout "$l" --kernel integrate --n "$HN" --reps 1); [[ "$split" == 1 ]] && args+=(--split)
      line=$(HEAPLINE_OUTPUT="$rec" LD_PRELOAD="$LIB" "$BENCH" "${args[@]}" 2>/dev/null)
      model=$(echo "$line" | cut -d, -f11)
      # record columns: rank,host,pid,job,elapsed_s,allocs,frees,peak_heap_bytes,...,vmhwm_bytes,...
      tail -1 "$rec" | awk -F, -v l="$l" -v s="$split" -v n="$HN" -v m="$model" \
        '{print l","s",integrate,"n","$6","$7","$8","$11","m}' >> "$OUT/heapline.csv"
    done
  done
  rm -f "$OUT/.hl.csv"
else
  echo "HEAPLINE_DIR not set, skipped"
fi

echo "== done: $OUT"
