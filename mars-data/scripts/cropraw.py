#!/usr/bin/env python3
"""cropraw.py in.raw out.png x0 y0 x1 y1 [scale] [onwhite] -- crop mars BGRA raw, optional alpha over white."""
import struct, sys, zlib

raw_path, png_path = sys.argv[1], sys.argv[2]
x0, y0, x1, y1 = [int(v) for v in sys.argv[3:7]]
scale = int(sys.argv[7]) if len(sys.argv) > 7 else 1
onwhite = len(sys.argv) > 8 and sys.argv[8] == '1'
w, h, stride = 1320, 2868, 5312
d = open(raw_path, 'rb').read()
assert len(d) == stride * h, (len(d), stride * h)
cw, ch = x1 - x0, y1 - y0
ow, oh = cw * scale, ch * scale
out = bytearray()
for yy in range(ch):
    y = y0 + yy
    line = bytearray(ow * 3 + 1)
    for xx in range(cw):
        o = y * stride + (x0 + xx) * 4
        b, g, r, a = d[o], d[o + 1], d[o + 2], d[o + 3]
        if onwhite:
            r = (r * a + 255 * (255 - a)) // 255
            g = (g * a + 255 * (255 - a)) // 255
            b = (b * a + 255 * (255 - a)) // 255
        for sx in range(scale):
            p = 1 + (xx * scale + sx) * 3
            line[p] = r; line[p + 1] = g; line[p + 2] = b
    for _ in range(scale):
        out += line

def chunk(t, c):
    return struct.pack('>I', len(c)) + t + c + struct.pack('>I', zlib.crc32(t + c) & 0xffffffff)

png = (b'\x89PNG\r\n\x1a\n' +
       chunk(b'IHDR', struct.pack('>IIBBBBB', ow, oh, 8, 2, 0, 0, 0)) +
       chunk(b'IDAT', zlib.compress(bytes(out), 6)) +
       chunk(b'IEND', b''))
open(png_path, 'wb').write(png)
