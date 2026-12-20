"""Check that executables in a CMake build target the expected CPU architecture.

Reads the machine field of ELF, PE and Mach-O headers, so it needs no tool
from the platform:

    python .github/scripts/check_binary_arch.py build arm64 test_units solver_benchmark
"""
import argparse
import os
from pathlib import Path
import struct
import sys

ELF = {0x03: "x86", 0x14: "ppc", 0x15: "ppc64", 0x28: "arm", 0x3E: "x86_64", 0xB7: "arm64", 0xF3: "riscv"}
PE = {0x014C: "x86", 0x8664: "x86_64", 0xAA64: "arm64", 0x01C4: "arm"}
MACHO = {0x00000007: "x86", 0x01000007: "x86_64", 0x0000000C: "arm", 0x0100000C: "arm64"}


def architecture(path):
    with path.open("rb") as executable:
        data = executable.read(64)
        if data[:2] == b"MZ" and len(data) == 64:
            executable.seek(struct.unpack_from("<I", data, 0x3C)[0])
            header = executable.read(6)
            if len(header) == 6 and header[:4] == b"PE\0\0":
                return PE.get(struct.unpack_from("<H", header, 4)[0], "unknown")
    if data[:4] == b"\x7fELF" and len(data) >= 20:
        bits = 64 if data[4] == 2 else 32
        order = "<" if data[5] == 1 else ">"
        name = ELF.get(struct.unpack_from(order + "H", data, 18)[0], "unknown")
        if name == "riscv":
            name += str(bits)
        if name == "ppc64":
            name += "le" if order == "<" else ""
        return name
    if len(data) >= 8 and data[:4] in (b"\xcf\xfa\xed\xfe", b"\xce\xfa\xed\xfe"):
        return MACHO.get(struct.unpack_from("<i", data, 4)[0], "unknown")
    return "not an executable"


def find(build, name):
    # Visual Studio puts the executables one level deeper, in a Release or
    # Debug folder (build/Release, build/tests/Release).
    for candidate in (name, name + ".exe"):
        for path in sorted(build.rglob(candidate), key=lambda p: len(p.parts)):
            if path.is_file() and "CMakeFiles" not in path.parts:
                return path
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("build", type=Path, help="CMake build directory")
    parser.add_argument("expected", help="x86, x86_64, arm64, riscv64, ppc64le, ...")
    parser.add_argument("targets", nargs="+", help="executable names, without .exe")
    args = parser.parse_args()

    lines = ["| Executable | Architecture |", "| --- | --- |"]
    wrong = []
    for name in args.targets:
        path = find(args.build, name)
        found = architecture(path) if path else "missing"
        lines.append(f"| `{name}` | {found} |")
        if found != args.expected:
            wrong.append(f"{name}: {found}")
    message = f"### Target architecture, expected {args.expected}\n\n" + "\n".join(lines) + "\n"
    print(message)
    if "GITHUB_STEP_SUMMARY" in os.environ:
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as output:
            output.write(message)
    if wrong:
        print("Unexpected architecture: " + ", ".join(wrong), file=sys.stderr)
    return int(bool(wrong))


if __name__ == "__main__":
    sys.exit(main())
