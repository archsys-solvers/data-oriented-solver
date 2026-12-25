---
title: Tests & Benchmarks
---

# Tests & Benchmarks

The project includes an automated test suite of 37 unit tests and a multi-workload benchmark harness that measures stencil sweeps, expression-template loop fusion, multi-threading scaling, and scattered cell lookups.

## Automated Test Suite

Run the full test suite using CTest:

```bash
ctest --test-dir build --output-on-failure
```

The 37 automated tests cover six core functional domains:

| Test Group | Tests | Description |
| :--- | :---: | :--- |
| **`units`** | 1 | Verifies compile-time dimensional exponents and asserts `sizeof(Quantity) == sizeof(double)`. |
| **`layouts`** | 1 | Asserts exact byte sizes, 64-byte alignment boundaries, and hot/cold field partitioning. |
| **`dsl_fusion`** | 1 | Instruments global heap allocations to verify **zero temporary allocations** during expression evaluation. |
| **`jacobi_2d`** | 1 | Validates cross-layout numerical equivalence between AoS, SoA, and AoSoA across 6 grid sizes ($10^{-12}$ tolerance). |
| **`nbody`** | 1 | Checks one analytic two-body force, then the agreement of the AoS, SoA and AoSoA particle layouts, with and without hot/cold split, including partly filled tiles ($10^{-9}$ relative tolerance). |
| **Regression Suite** | 32 | Exercises line solvers, Dirichlet/Neumann/Periodic boundary conditions, and edge-case domain dimensions. |

To run an individual test with verbose diagnostics:

```bash
ctest --test-dir build -R '^jacobi_2d$' -V
```

## Running the Benchmark Harness

The compiled benchmark binary `./build/solver_benchmark` executes performance sweeps and records timings in CSV format.

### Quick Smoke Test

For rapid local testing during development, pass `--quick`:

```bash
mkdir -p build/results
(cd build/results && ../solver_benchmark --suite all --quick)
```

The `--quick` flag runs smaller grids (starting at 4,096 cells) to finish in seconds.

### Full Empirical Sweep

To reproduce full-scale benchmark measurements (from 16,384 up to 4,194,304 cells):

```bash
mkdir -p build/results
(cd build/results && ../solver_benchmark --suite all)
```

## Benchmark Suites & Output Artifacts

| Suite Name | Workload Description | Output CSV | Key Metrics Recorded |
| :--- | :--- | :--- | :--- |
| `grid` | 1D line stencils and scattered random cell queries | `benchmark_results.csv` | Sweeps/sec, execution time (ms), bandwidth (GB/s) |
| `grid2d` | 2D 5-point Jacobi relaxation across AoS, SoA, AoSoA | `jacobi_2d.csv` | Grid width, cell count, time per sweep, layout speedup |
| `dsl` | Eager temporary vectors vs. fused expression templates | `dsl_benchmark.csv` | Evaluation time (ms), allocated heap bytes avoided |
| `multicore` | OpenMP / thread-pool scaling across physical CPU cores | `multicore_benchmark.csv` | Core count, parallel speedup, thread efficiency |

### Hardware Profile Capture

Every benchmark execution automatically generates `platform_profile.json` in the active working directory:

```json
{
  "cpu_model": "Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz",
  "simd_bits": 512,
  "l1_cache_bytes": 49152,
  "l2_cache_bytes": 1310720,
  "l3_cache_bytes": 50331648,
  "compiler": "Clang 18.1.3",
  "stream_copy_bandwidth_gbps": 42.8
}
```

This ensures full reproducibility when sharing or comparing benchmark data across different machines.

## N-Body Benchmark

`./build/nbody_benchmark` measures one layout and one kernel per process and prints one CSV row, so `perf stat`, `valgrind --tool=cachegrind` or an `LD_PRELOAD` heap tracer can wrap a single measurement:

```bash
./build/nbody_benchmark --header
./build/nbody_benchmark --layout soa --kernel force --n 8192 --reps 5
./build/nbody_benchmark --layout aosoa --kernel integrate --n 4000000 --reps 10 --split
```

`--split` leaves out the cold fields of the SoA and AoSoA layouts. [`tools/nbody/run_nbody.sh`](https://github.com/archsys-solvers/data-oriented-solver/blob/Master/tools/nbody/run_nbody.sh) runs the sweep on Linux, with `perf stat`, cachegrind and an optional heap tracer when they are installed, and writes CSV files to `nbody_results/local/`. With `PIN_CPU` set, it stops before building if `taskset` cannot pin to that CPU. A counter that `perf` cannot read is left empty in `perf.csv` and named in `perf_missing.txt`, and a cachegrind run that gives no counts is skipped; the rest of the sweep continues. [`tools/nbody/test_run_nbody.sh`](https://github.com/archsys-solvers/data-oriented-solver/blob/Master/tools/nbody/test_run_nbody.sh) checks both cases with stand-ins for `taskset` and `perf`.

When comparing two machines, use a fresh output directory under `nbody_results/local/` for each run. Keep `machine.txt` with the CSV files to record the full source commit. With Makefiles or Ninja, the script also saves `nbody_compile_commands.json`. The entry for `nbody_main.cpp` gives the exact compiler command, including flags such as `-march=native` and the n-body target's floating-point options.

### Apple M1 measurements

These plots use a single thread on an Apple M1 with AppleClang 21.0.0 and the CMake Release build. Each point uses one warm-up call followed by seven timed calls in one process. All three layouts retain their cold fields, and AoSoA uses eight lanes per tile. The layout run order rotates at each size.

[![Gravity throughput for AoS, SoA and AoSoA on Apple M1](../assets/fig_nbody_force.png)](../assets/fig_nbody_force.pdf)

The gravity plot divides $N^2$ pair evaluations, including self terms, by the median call time. At 8,192 particles, SoA reached 1.20 billion pair evaluations per second.

[![Modeled integration bandwidth for three particle layouts on Apple M1](../assets/fig_nbody_integrate.png)](../assets/fig_nbody_integrate.pdf)

The integration plot divides $120N$ useful bytes (nine double reads and six writes per particle) by the median time. At 1,048,576 particles, AoSoA took 2.44 ms and AoS took 4.39 ms. The CSV column `modeled_layout_gb_s` uses the layout byte model and the best time. Measuring physical memory traffic requires hardware counters.

Click either figure for its vector PDF. To repeat a point, run `./build/nbody_benchmark --layout soa --kernel force --n 8192 --reps 7`. A zero-duration sample exits with a diagnostic asking for a larger particle count.

### Intel i7-13700HX measurements

Ethan Puyaubreau ran the benchmarks on one logical CPU of an i7-13700HX under WSL2 (Ubuntu 24.04). He pinned the process with `taskset` and used GCC 13.3 in Release mode. All three layouts kept their cold fields. AoSoA used eight lanes per tile. Hardware counters and clock frequency were unavailable for these runs.

[![Intel i7-13700HX throughput. At 8,192 particles, AoSoA rises from 0.452 to 0.982 billion pairs per second between x86-64-v2 and x86-64-v3. SoA leads integration at all three sizes.](../assets/fig_nbody_i7.png)](../assets/fig_nbody_i7.pdf)

The figure shows the best of 10 timed calls after one warm-up. The full gravity sweep used 3 to 10 timed calls per point.

#### Gravity by compiler target

From N = 256 to 32,768, SoA runs the gravity kernel 2.06 to 2.21 times faster than AoS, and AoSoA is within 3% of SoA from N = 512. The kernel is bound by compute, so the gap depends on what GCC vectorizes for each layout. For AoS, GCC 13 keeps one scalar square root and one scalar division per interaction. The SoA loop uses 4-wide `vsqrtpd` and `vdivpd`.

The same source built for three targets on this CPU, gravity at N = 8,192, in billions of pair evaluations per second (best of 10 calls; the ratios at N = 1,024 are within 0.04 of these):

| Built for | AoS | SoA | AoSoA | SoA / AoS | AoSoA / AoS |
| :--- | ---: | ---: | ---: | ---: | ---: |
| `x86-64-v2` (SSE4.2) | 0.459 | 0.897 | 0.452 | 1.95 | 0.99 |
| `x86-64-v3` (AVX2) | 0.458 | 0.989 | 0.982 | 2.16 | 2.15 |
| `native` | 0.465 | 0.978 | 0.983 | 2.10 | 2.12 |

Built for SSE4.2, GCC vectorizes the SoA loop two doubles at a time but leaves the 8-lane AoSoA loop scalar, so AoSoA runs at the speed of AoS.

To repeat the 8,192-particle comparison on Linux with GCC 13, pick one available logical CPU. The example uses CPU 4. Set `ENABLE_NATIVE_SIMD=OFF` so CMake does not append `-march=native` after the selected target.

```bash
cpu=4
for target in x86-64-v2 x86-64-v3 native; do
  dir="build/gravity-$target"
  cmake -S . -B "$dir" -DCMAKE_CXX_COMPILER=g++-13 -DCMAKE_BUILD_TYPE=Release \
    -DENABLE_NATIVE_SIMD=OFF -DCMAKE_CXX_FLAGS="-march=$target" \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
  cmake --build "$dir" --target nbody_benchmark --parallel
  "$dir/nbody_benchmark" --header > "$dir/gravity.csv"
  for layout in aos soa aosoa; do
    taskset -c "$cpu" "$dir/nbody_benchmark" --layout "$layout" \
      --kernel force --n 8192 --reps 10 >> "$dir/gravity.csv"
  done
done
```

Each `gravity.csv` contains three rows. Divide each layout's `g_work_per_s` by the AoS value in the same file to get its speedup.

#### Integration by particle count

The native build (`-O3 -march=native`, AVX2) reports millions of particle updates per second. The median was within 6% of the best of 10 calls.

| N | AoS array | AoS | SoA | AoSoA |
| ---: | ---: | ---: | ---: | ---: |
| 10<sup>6</sup> | 112 MB | 173 | 405 | 313 |
| 3 × 10<sup>6</sup> | 336 MB | 165 | 374 | 284 |
| 10<sup>7</sup> | 1.1 GB | 166 | 343 | 278 |

SoA updates 2.1 to 2.3 times as many particles per second as AoS. The benchmark models each AoS update as a 112 B read and a 112 B write. The step uses 120 B across nine reads and six writes. With the data in cache, results varied by up to a factor of 1.6 between sweeps on this machine, so they are not reported.

At N = 4,000,000, the heap tracer [heapline](https://github.com/ethan-puyaubreau/heapline) reports the same peak heap for the three layouts, 448.1 MB, within 0.03% of 112 bytes per particle. With `--split`, SoA and AoSoA peak at 320.1 MB, 29% less.
