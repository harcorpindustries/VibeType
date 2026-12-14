#!/usr/bin/env python3
"""Checks that VibeType's Windows programs only need DLLs every Windows PC has.

Reads the import and delay-import tables of each .exe given and fails if any
program imports a DLL outside the allowed list: Windows' own DLLs, the
Universal CRT (api-ms-win-crt-*, part of Windows 10 and later) and
VCRUNTIME140.dll. A missing DLL stops a program before its first line runs,
without a message when it is started from the tray, so this is checked on
every build.

In particular VCRUNTIME140_1.dll (C++ exception handling "FH4", which MSVC
uses by default) and MSVCP140.dll (the C++ library) are refused: they come
only with the Visual C++ 2019+ redistributable. HarfBuzz is built with
/d2FH4- for this reason.

Usage: check_pe_imports.py program.exe [...]
Standard library only.
"""
import struct
import sys

# Windows' own DLLs (all in System32 on Windows 10 and later).
SYSTEM = {
    "advapi32.dll", "avrt.dll", "bcrypt.dll", "bcryptprimitives.dll", "combase.dll",
    "comctl32.dll", "comdlg32.dll", "crypt32.dll", "d3d11.dll", "d3d12.dll", "dbghelp.dll",
    "dsound.dll", "dwmapi.dll", "dxgi.dll", "gdi32.dll", "imm32.dll", "kernel32.dll",
    "ntdll.dll", "ole32.dll", "oleaut32.dll", "opengl32.dll", "propsys.dll", "setupapi.dll",
    "shcore.dll", "shell32.dll", "shlwapi.dll", "uiautomationcore.dll", "user32.dll",
    "userenv.dll", "uxtheme.dll", "version.dll", "winmm.dll", "ws2_32.dll",
}
# The C runtime VibeType has always relied on (the service needs it too).
RUNTIME = {"vcruntime140.dll"}


def allowed(dll):
    d = dll.lower()
    return (d in SYSTEM or d in RUNTIME or d.startswith("api-ms-win-crt-")
            or d.startswith("api-ms-win-core-"))


def imports(path):
    """Names of the DLLs in the import and delay-import tables."""
    with open(path, "rb") as f:
        b = f.read()
    if b[:2] != b"MZ":
        raise ValueError(f"{path}: not a Windows program")
    pe = struct.unpack_from("<I", b, 0x3C)[0]
    if b[pe:pe + 4] != b"PE\0\0":
        raise ValueError(f"{path}: no PE header")
    nsec, = struct.unpack_from("<H", b, pe + 6)
    optsz, = struct.unpack_from("<H", b, pe + 20)
    opt = pe + 24
    magic, = struct.unpack_from("<H", b, opt)
    dirs = opt + (112 if magic == 0x20B else 96)
    sections = []
    for i in range(nsec):
        s = opt + optsz + 40 * i
        vsize, va, rsize, raw = struct.unpack_from("<IIII", b, s + 8)
        sections.append((va, max(vsize, rsize), raw))

    def offset(rva):
        for va, size, raw in sections:
            if va <= rva < va + size:
                return rva - va + raw
        raise ValueError(f"{path}: address 0x{rva:x} is in no section")

    def name(rva):
        o = offset(rva)
        return b[o:b.index(b"\0", o)].decode("ascii")

    out = []
    # (data directory, descriptor size, offset of the name in it)
    for index, step, at in ((1, 20, 12), (13, 32, 4)):
        rva, _size = struct.unpack_from("<II", b, dirs + 8 * index)
        if not rva:
            continue
        o = offset(rva)
        while True:
            n, = struct.unpack_from("<I", b, o + at)
            if not n:
                break
            out.append(name(n))
            o += step
    return out


def main():
    if len(sys.argv) < 2:
        print(__doc__.strip().splitlines()[-2], file=sys.stderr)
        return 2
    bad = 0
    for path in sys.argv[1:]:
        dlls = imports(path)
        refused = [d for d in dlls if not allowed(d)]
        print(f"{path}: {len(dlls)} DLLs" + (f", refused: {', '.join(refused)}" if refused else ", all allowed"))
        bad += len(refused)
    if bad:
        print("A program needs a DLL that not every Windows PC has; see the docstring.",
              file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
