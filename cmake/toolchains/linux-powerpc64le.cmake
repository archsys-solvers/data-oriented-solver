# Cross build for Linux on powerpc64le with the Ubuntu powerpc64le-linux-gnu-g++ package. CTest
# runs the binaries with qemu-ppc64le (package qemu-user).
#
#   cmake -S . -B build/powerpc64le -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/linux-powerpc64le.cmake -DENABLE_NATIVE_SIMD=OFF
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR powerpc64le)
set(CMAKE_CXX_COMPILER powerpc64le-linux-gnu-g++)
set(CMAKE_FIND_ROOT_PATH /usr/powerpc64le-linux-gnu)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
set(CMAKE_CROSSCOMPILING_EMULATOR qemu-ppc64le -L /usr/powerpc64le-linux-gnu)
