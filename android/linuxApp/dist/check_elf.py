#!/usr/bin/env python3
"""Checks the release's programs and libraries against what the image has.

    check_elf.py <the release's folder>

Every library that an ELF file in it needs must be in the release, or be one
of IMAGE (docs/linux/design/04-linux-shell.md), and none may need a glibc newer
than GLIBC. Needs binutils' readelf.
"""
import os
import re
import subprocess
import sys

GLIBC = (2, 39)

# The image's: the C library, the system's own doors to the display, sound
# and input, and zlib.
IMAGE = {
    "ld-linux-aarch64.so.1", "libc.so.6", "libm.so.6", "libdl.so.2", "libpthread.so.0", "librt.so.1",
    "libz.so.1", "libdrm.so.2", "libSDL2-2.0.so.0", "libEGL.so.1", "libGLESv2.so.2", "libgbm.so.1",
    "libasound.so.2", "libudev.so.1", "libvulkan.so.1",
}


def is_elf(path):
    if os.path.islink(path) or not os.path.isfile(path):
        return False
    with open(path, "rb") as f:
        return f.read(4) == b"\x7fELF"


def readelf(*args):
    return subprocess.run(["readelf", "-W", *args], check=True, capture_output=True, text=True).stdout


def main():
    top = sys.argv[1]
    files = [os.path.join(d, n) for d, _, names in os.walk(top) for n in names]
    elfs = sorted(f for f in files if is_elf(f))
    ours = {os.path.basename(f) for f in files}
    bad = []
    used = set()
    for path in elfs:
        name = os.path.relpath(path, top)
        if "AArch64" not in readelf("-h", path):
            bad.append(f"{name}: not for arm64")
        for lib in re.findall(r"\(NEEDED\).*\[(.+?)\]", readelf("-d", path)):
            if lib in ours:
                continue
            used.add(lib)
            if lib not in IMAGE:
                bad.append(f"{name}: needs {lib}")
        for v in set(re.findall(r"GLIBC_(\d+(?:\.\d+)+)", readelf("--version-info", path))):
            if tuple(map(int, v.split("."))) > GLIBC:
                bad.append(f"{name}: needs glibc {v}")
    print(f"{len(elfs)} ELF files; from the image: {' '.join(sorted(used))}")
    for b in bad:
        print("FAILED:", b)
    return 1 if bad or not elfs else 0


if __name__ == "__main__":
    sys.exit(main())
