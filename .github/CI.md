# Continuous integration

Each pull request to `Master` or `main` starts 22 jobs. Pushes to either branch run the same checks. To repeat a check on a branch, select its workflow under **Actions**, then choose **Run workflow**.

| Workflow | Configurations | What a pass tells the reviewer |
| --- | --- | --- |
| [Build and CTest](workflows/ci.yml) | Ubuntu x86_64 GCC Release and Debug, Ubuntu x86_64 Clang Release, Ubuntu ARM64 GCC Release, macOS ARM64 and x86_64 AppleClang Release, Windows x64 and ARM64 MSVC Release | The C++17 targets build for the runner's architecture and each of the 37 required tests passes. |
| [Sanitizers](workflows/sanitizers.yml) | Ubuntu Clang Debug | All 37 cases and the quick benchmark complete with address, leak and undefined behavior checks enabled. |
| [SonarCloud Code Analysis](workflows/sonarcloud.yml) | Ubuntu 24.04, GCC 13, Debug | Checks 37 tests, exports line and branch coverage and waits for the SonarCloud quality gate on trusted builds. |
| [Benchmark smoke checks](workflows/benchmarks.yml) | Ubuntu x86_64 GCC and Clang, Ubuntu ARM64 GCC, macOS ARM64 and x86_64 AppleClang, Windows x64 and ARM64 MSVC | The quick run produces a data row in each of 4 CSV tables and a JSON profile whose `cpu_arch` matches the runner. The n-body benchmark prints one row for each of its 3 layouts and 2 kernels. On Ubuntu, the n-body runner stops on a CPU pin it cannot apply and keeps going when a `perf` counter is missing. |
| [Experimental Linux targets](workflows/experimental-targets.yml) | RV64GC, ppc64le and i686, GCC 13 cross builds run under qemu-user | The portable build (`ENABLE_NATIVE_SIMD=OFF`) compiles for each target and the 37 required tests pass under emulation. These jobs report a failure without failing the run. |
| [C++17 public API](workflows/public-api.yml) | Ubuntu GCC and Clang | Each public header compiles as the only include in a translation unit. A separate application links `dos::solvers` and `dos::dsl` and checks one Jacobi update. |

## Check a target architecture

After the build, each Build and CTest job reads the headers of the test and benchmark executables and checks their CPU architecture, so that an emulated or cross-built binary does not pass by mistake. The job summary lists each executable with its architecture. To check a local build:

```sh
python3 .github/scripts/check_binary_arch.py build x86_64 test_units solver_benchmark nbody_benchmark
```

The Windows ARM64 job configures Visual Studio with `-A ARM64`.

## Reproduce an experimental target

On Ubuntu 24.04, install the cross compiler and qemu, then use the toolchain file of the target. CTest runs each test through qemu.

```sh
sudo apt-get install g++-riscv64-linux-gnu qemu-user
cmake -S . -B build/riscv64 -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/linux-riscv64.cmake \
  -DCMAKE_BUILD_TYPE=Release -DENABLE_NATIVE_SIMD=OFF
cmake --build build/riscv64 --parallel
ctest --test-dir build/riscv64 --output-on-failure
```

Use `linux-powerpc64le` with `g++-powerpc64le-linux-gnu`, or `linux-i686` with `g++-i686-linux-gnu`. The i386 ABI aligns `double` to 4 bytes inside a struct, so without `-DCMAKE_CXX_FLAGS=-malign-double` the build stops on the `static_assert` checks: `AoSCell` is 92 B instead of 112 B and `ColdCellMetadata` 28 B instead of 32 B. With the flag, the 37 cases pass. The flag changes the ABI of every struct holding a `double`, so link only code built with it.

## Reproduce the public API check

The [consumer project](checks/public-api/CMakeLists.txt) uses the repository as a CMake subdirectory. On its 3 by 3 grid, the four boundary neighbors have pressure 2.0 and the source term is zero. The center must reach 2.0 after one sweep.

```sh
cmake -S .github/checks/public-api -B build/public-api -DBUILD_TESTING=OFF -DCMAKE_CXX_STANDARD=17 -DCMAKE_BUILD_TYPE=Release
cmake --build build/public-api --parallel
ctest --test-dir build/public-api --no-tests=error --output-on-failure
```

## Documentation deployment

The [Pages workflow](workflows/docs.yml) builds and deploys the documentation on changes to the site, its figure assets, build tools or workflow on `Master`. Use Node.js 24 and run `npm ci` from the repository root. Start the development server with `npm run docs:dev`. Run `npm run docs:build` and `npm run docs:preview` to inspect the production site at the Pages subpath.

## Read a test result

The job summary counts passes in 2 groups. The first contains `RegressionTest_1` through `RegressionTest_32`. The second contains 5 focused tests.

| Case | Coverage |
| --- | --- |
| `units` | Compile-time dimensional arithmetic and the scalar storage size. |
| `layouts` | Cell sizes, alignment and field storage. |
| `dsl_fusion` | Fused expression values, allocation counts and mismatched field lengths. |
| `jacobi_2d` | Three boundary policies across six grid widths, with a tolerance of 1e-12 for layout agreement. |
| `nbody` | One analytic two-body force, then three steps and a last force evaluation with the AoS, SoA and AoSoA (W = 4 and 8) particle layouts, with and without hot/cold split, agreeing within a relative 1e-9, including partly filled tiles. |

CI reads CTest's JUnit report and checks each required name. A missing, skipped or failing required test appears by name in the summary. New cases run automatically. To make a new case mandatory, add its name to the [report checker](scripts/check_ctest_report.py).

## Reproduce a failure

From the repository root, use Python 3 and CTest 3.21 or later to reproduce the CI report.

```sh
cmake -S . -B build/ci-local -DCMAKE_BUILD_TYPE=Release
cmake --build build/ci-local --config Release --parallel
ctest --test-dir build/ci-local -C Release --output-on-failure --output-junit ctest-results.xml
python3 .github/scripts/check_ctest_report.py build/ci-local/ctest-results.xml
```

If the job stops during compilation, open the first failing build step. If CTest reports a failure, rerun that case with verbose output. For example, to inspect the 2D stencil test, run `ctest --test-dir build/ci-local -C Release -R '^jacobi_2d$' -V`.

## SonarCloud setup

1. Import this GitHub repository into SonarQube Cloud. Choose CI-based analysis and turn off automatic analysis if enabled.
2. Match the organization and project keys in [the scanner configuration](../sonar-project.properties) to the imported project. If the project key differs, update the README quality gate badge too.
3. Create a token with Execute Analysis permission and save it as `SONAR_TOKEN` in GitHub under **Settings > Secrets and variables > Actions**.
4. Run **SonarCloud Code Analysis** on `Master` to establish the baseline before reviewing pull request results.

CMake exports the compiler commands during configuration. Each run checks 37 CTest cases and the architecture of 8 executables. The scanner reads 3 reports from `build/sonar/`.

| Report | What it measures |
| --- | --- |
| `coverage.xml` | GCC 13 and gcovr 8.4 record line and branch coverage in `include/` and `src/` during CTest and benchmark runs. |
| `python-coverage.xml` | Coverage.py combines the CTest and binary checks, link checker tests and n-body plots. |
| `lcov.info` | Node 22 records coverage of `docs/javascripts/solver-ui.js` without loading third-party scripts. |

SonarCloud still analyzes `tests/` for issues. Only the test harness is excluded from coverage. The final scan receives the token and waits up to 300 seconds for the quality gate. Fork pull requests and Dependabot runs generate the reports and skip the upload.

## Reproduce the sanitizer check

To reproduce the sanitizer job on Ubuntu, use a separate build directory.

```sh
cmake -S . -B build/ci-san -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_BUILD_TYPE=Debug -DENABLE_NATIVE_SIMD=OFF \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
cmake --build build/ci-san --parallel
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1
ctest --test-dir build/ci-san -C Debug --output-on-failure --output-junit ctest-results.xml
python3 .github/scripts/check_ctest_report.py build/ci-san/ctest-results.xml
(cd build/ci-san && ./solver_benchmark --quick)
```

## Benchmark output

The quick suite exercises grid sweeps, 2D Jacobi, expression fusion and multicore execution. CI keeps timings, hardware profiles and compiler vectorization reports in the runner workspace. Its public summary reports which output checks passed. For a local diagnosis, run `(cd build/ci-local && ./solver_benchmark --quick)` and inspect the files in that build directory.
