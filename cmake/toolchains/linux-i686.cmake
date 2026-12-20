# Cross build for Linux on i686 with the Ubuntu g++-i686-linux-gnu package. CTest
# runs the binaries with qemu-i386 (package qemu-user).
#
# Use 8-byte double alignment for the 112 B AoSCell and 32 B ColdCellMetadata.
#   cmake -S . -B build/i686 -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/linux-i686.cmake \
#     -DENABLE_NATIVE_SIMD=OFF -DCMAKE_CXX_FLAGS=-malign-double
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR i686)
set(CMAKE_CXX_COMPILER i686-linux-gnu-g++)
set(CMAKE_FIND_ROOT_PATH /usr/i686-linux-gnu)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
set(CMAKE_CROSSCOMPILING_EMULATOR qemu-i386 -L /usr/i686-linux-gnu)
