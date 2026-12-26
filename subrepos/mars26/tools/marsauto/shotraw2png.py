#!/usr/bin/env python3
"""Convert a mars BGRA raw scanout shot (1320x2868 stride 5312) to PNG without numpy/ffmpeg."""
import struct, sys, zlib

raw_path, png_path = sys.argv[1], sys.argv[2]
w, h, stride = 1320, 2868, 5312
d = open(raw_path, 'rb').read()
assert len(d) == stride * h, (len(d), stride * h)
out = bytearray()
for y in range(h):
    row = d[y * stride:y * stride + w * 4]
    line = bytearray(w * 3 + 1)
    line[0] = 0
    line[1::3] = row[2::4]
    line[2::3] = row[1::4]
    line[3::3] = row[0::4]
    out += line

def chunk(t, c):
    return struct.pack('>I', len(c)) + t + c + struct.pack('>I', zlib.crc32(t + c) & 0xffffffff)

png = (b'\x89PNG\r\n\x1a\n' +
       chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) +
       chunk(b'IDAT', zlib.compress(bytes(out), 6)) +
       chunk(b'IEND', b''))
open(png_path, 'wb').write(png)
