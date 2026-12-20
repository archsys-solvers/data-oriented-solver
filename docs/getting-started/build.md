---
title: Prerequisites & Build
---

# Prerequisites & Build

The solver is written in standard **C++17** and requires only **CMake 3.20+** and the C++ standard library. It does not require any external third-party dependencies, making it straightforward to build, test, and integrate into existing simulation pipelines.

## Compiler Requirements

| Toolchain | Minimum Supported | Recommended / Tested | Supported SIMD Extensions |
| :--- | :--- | :--- | :--- |
| **LLVM Clang** | 15.0+ | 18.1+ | AVX-512, AVX2, ARM64 NEON |
| **Apple Clang** | 14.0+ (Xcode 14) | 15.0+ (Xcode 15/16) | ARM64 NEON |
| **GCC** | 11.0+ | 13.2+ | AVX-512, AVX2, SSE4.2 |
| **MSVC** | VS 2022 (v143) | VS 2022 (17.8+) | AVX2 |
| **CMake** | 3.20+ | 3.28+ | All platforms |

## Quick Build & Test

=== "Linux / macOS"

    ```bash
    # 1. Clone repository
    git clone https://github.com/archsys-solvers/data-oriented-solver.git
    cd data-oriented-solver

    # 2. Configure Release build (native CPU flags depend on platform)
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

    # 3. Compile across all CPU cores
    cmake --build build --parallel

    # 4. Verify test suite (all 37 tests)
    ctest --test-dir build --output-on-failure
    ```

=== "Windows (MSVC)"

    ```cmd
    git clone https://github.com/archsys-solvers/data-oriented-solver.git
    cd data-oriented-solver

    cmake -S . -B build
    cmake --build build --config Release --parallel
    ctest --test-dir build -C Release --output-on-failure
    ```

=== "Custom Clang / GCC Toolchain"

    ```bash
    # Explicitly select Clang 18 or GCC 13
    cmake -S . -B build \
      -DCMAKE_CXX_COMPILER=clang++-18 \
      -DCMAKE_BUILD_TYPE=Release

    cmake --build build -j$(nproc)
    ctest --test-dir build --output-on-failure
    ```

## CPU flags by platform

CMake enables `ENABLE_NATIVE_SIMD` by default. The extra compiler flag depends on the target and toolchain.

| Target | Compiler | Extra flag |
| --- | --- | --- |
| x86-64 | GCC or Clang | `-march=native` |
| x86-64 | MSVC | `/arch:AVX2` |
| ARM64 on Linux | GCC or Clang | `-mcpu=native` |
| Apple Silicon | AppleClang | None |
| ARM64 on Windows | MSVC | None |

On Apple Silicon, AppleClang 21 uses `-O3 -std=c++17` in Release builds. On Windows x64, the default MSVC build targets AVX2.

To test without these extra flags, use a separate build directory so you can compare both builds.

```bash
cmake -S . -B build-portable -DCMAKE_BUILD_TYPE=Release -DENABLE_NATIVE_SIMD=OFF
cmake --build build-portable --config Release --parallel
ctest --test-dir build-portable -C Release --output-on-failure
```

## Cross-build for Linux

CI runs 37 tests under QEMU for RISC-V 64, ppc64le and i686. On Ubuntu 24.04, use a separate build directory for each target. For example, to repeat the i686 job:

```bash
sudo apt-get install g++-i686-linux-gnu qemu-user
cmake -S . -B build/i686 -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/linux-i686.cmake \
  -DCMAKE_BUILD_TYPE=Release -DENABLE_NATIVE_SIMD=OFF -DCMAKE_CXX_FLAGS=-malign-double
cmake --build build/i686 --parallel
ctest --test-dir build/i686 --output-on-failure
```

The default i686 ABI aligns `double` to 4 bytes. The `-malign-double` flag restores the 112 B cell and 32 B metadata layouts used in the tests. Use the same alignment for any code that shares these records. The RISC-V and ppc64le builds use their default alignment.

## Minimal 2D Jacobi Example

The following standalone example demonstrates how to set up a 3x3 grid, initialize source terms, and run a Jacobi sweep using `SoALayout`:

```cpp
#include <dos/solvers/jacobi_soa.hpp>
#include <iostream>

int main() {
    // Define a 3x3 grid (9 cells including one-cell halo boundaries)
    const dos::GridDimensions grid{3, 3};
    dos::SoALayout cells(grid.size());

    // Initialize interior cell source term (cell index 4 is the center cell)
    cells.rhs(4) = 0.0;

    // Run one 5-point Jacobi relaxation sweep with Dirichlet boundary = 2.0
    dos::JacobiSoA{}(cells, grid, {}, dos::Dirichlet{2.0});

    std::cout << "Interior pressure at cell (1, 1): " << cells.p(4) << "\n";
    return (cells.p(4) == 2.0) ? 0 : 1;
}
```

=== "Direct Compilation"

    ```bash
    c++ -std=c++17 -O3 -Iinclude sweep.cpp -o build/sweep
    ./build/sweep
    ```

=== "CMake Integration"

    ```cmake
    cmake_minimum_required(VERSION 3.20)
    project(my_simulation LANGUAGES CXX)

    # Embed data-oriented-solver as a submodule or subdirectory
    add_subdirectory(vendor/data-oriented-solver EXCLUDE_FROM_ALL)

    add_executable(my_app main.cpp)
    target_link_libraries(my_app PRIVATE dos::solvers)
    ```

## Local Documentation Preview

To preview this documentation site locally with live reloading:

```bash
# Install Zensical documentation generator
python3 -m pip install -r requirements-docs.txt

# Start live preview server (serves on http://127.0.0.1:8000)
zensical serve
```
