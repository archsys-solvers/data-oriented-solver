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

`--split` leaves out the cold fields of the SoA and AoSoA layouts. [`tools/nbody/run_nbody.sh`](https://github.com/archsys-solvers/data-oriented-solver/blob/Master/tools/nbody/run_nbody.sh) runs the sweep on Linux, with `perf stat`, cachegrind and an optional heap tracer when they are installed, and writes CSV files to `nbody_results/local/`.

When comparing two machines, use a fresh output directory under `nbody_results/local/` for each run. Keep `machine.txt` with the CSV files to record the full source commit. With Makefiles or Ninja, the script also saves `nbody_compile_commands.json`. The entry for `nbody_main.cpp` gives the exact compiler command, including flags such as `-march=native` and the n-body target's floating-point options.

### Apple M1 measurements

These plots use a single thread on an Apple M1 with AppleClang 21.0.0 and the CMake Release build. Each point uses one warm-up call followed by seven timed calls in one process. All three layouts retain their cold fields, and AoSoA uses eight lanes per tile. The layout run order rotates at each size.

[![Gravity throughput for AoS, SoA and AoSoA on Apple M1](../assets/fig_nbody_force.png)](../assets/fig_nbody_force.pdf)

The gravity plot divides $N^2$ pair evaluations, including self terms, by the median call time. At 8,192 particles, SoA reached 1.20 billion pair evaluations per second.

[![Modeled integration bandwidth for three particle layouts on Apple M1](../assets/fig_nbody_integrate.png)](../assets/fig_nbody_integrate.pdf)

The integration plot divides $120N$ useful bytes (nine double reads and six writes per particle) by the median time. At 1,048,576 particles, AoSoA took 2.44 ms and AoS took 4.39 ms. The CSV column `modeled_layout_gb_s` uses the layout byte model and the best time. Measuring physical memory traffic requires hardware counters.

Click either figure for its vector PDF. To repeat a point, run `./build/nbody_benchmark --layout soa --kernel force --n 8192 --reps 7`. A zero-duration sample exits with a diagnostic asking for a larger particle count.
