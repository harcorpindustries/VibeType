#!/usr/bin/env python3
"""Shrinks PNG files without changing a pixel.

The screenshot tools write PNGs with uncompressed (stored) data, which is
simple and dependency-free in C but makes each image about 17 MB. This
rewrites the image data with zlib at its highest level, drops the alpha
channel when every pixel is opaque, and keeps only the chunks a viewer
needs. Standard library only.

    python3 tools/png_compact.py FILE.png...
"""
import struct
import sys
import zlib

SIG = b"\x89PNG\r\n\x1a\n"


def chunks(data):
    pos = len(SIG)
    while pos < len(data):
        (n,) = struct.unpack(">I", data[pos:pos + 4])
        kind = data[pos + 4:pos + 8]
        yield kind, data[pos + 8:pos + 8 + n]
        pos += 12 + n


def chunk(kind, body):
    return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))


def unfilter(raw, width, height, bpp):
    """Undo PNG row filters (the tools write filter 0, but be correct)."""
    stride = width * bpp
    out = bytearray(stride * height)
    prev = bytearray(stride)
    pos = 0
    for y in range(height):
        f = raw[pos]
        row = bytearray(raw[pos + 1:pos + 1 + stride])
        pos += 1 + stride
        if f == 1:
            for i in range(bpp, stride):
                row[i] = (row[i] + row[i - bpp]) & 255
        elif f == 2:
            row = bytearray((a + b) & 255 for a, b in zip(row, prev))
        elif f == 3:
            for i in range(stride):
                left = row[i - bpp] if i >= bpp else 0
                row[i] = (row[i] + ((left + prev[i]) >> 1)) & 255
        elif f == 4:
            for i in range(stride):
                a = row[i - bpp] if i >= bpp else 0
                b = prev[i]
                c = prev[i - bpp] if i >= bpp else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pred = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
                row[i] = (row[i] + pred) & 255
        elif f != 0:
            raise ValueError(f"unknown PNG filter {f}")
        out[y * stride:(y + 1) * stride] = row
        prev = row
    return out


def compact(path):
    with open(path, "rb") as f:
        data = f.read()
    if not data.startswith(SIG):
        raise ValueError(f"{path}: not a PNG")
    ihdr, idat = None, b""
    for kind, body in chunks(data):
        if kind == b"IHDR":
            ihdr = body
        elif kind == b"IDAT":
            idat += body
    width, height, depth, colour, _, _, interlace = struct.unpack(">IIBBBBB", ihdr)
    if depth != 8 or colour not in (2, 6) or interlace:
        raise ValueError(f"{path}: only 8-bit RGB or RGBA without interlacing")
    bpp = 4 if colour == 6 else 3
    pixels = unfilter(zlib.decompress(idat), width, height, bpp)
    if bpp == 4 and all(a == 255 for a in pixels[3::4]):
        del pixels[3::4]
        bpp, colour = 3, 2
    stride = width * bpp
    rows = b"".join(b"\x00" + bytes(pixels[y * stride:(y + 1) * stride]) for y in range(height))
    packed = zlib.compress(rows, 9)
    out = (SIG + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, colour, 0, 0, 0))
           + chunk(b"IDAT", packed) + chunk(b"IEND", b""))
    if len(out) < len(data):
        with open(path, "wb") as f:
            f.write(out)
    return len(data), min(len(out), len(data))


def main(paths):
    for p in paths:
        before, after = compact(p)
        print(f"{p}: {before / 1e6:.1f} MB -> {after / 1e6:.2f} MB")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
