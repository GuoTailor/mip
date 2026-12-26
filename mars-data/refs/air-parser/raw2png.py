#!/usr/bin/env python3
# convert raw RGBA frame (1440x3200 stride 5760, or window-server surface 1320x2868 stride 5312) to a png,
# optionally scaled down by integer factor: raw2png.py in.raw out.png [factor]
import sys, struct, zlib
src, dst = sys.argv[1], sys.argv[2]
k = int(sys.argv[3]) if len(sys.argv) > 3 else 1
d = open(src, 'rb').read()
if len(d) == 1440 * 3200 * 4:
    w, h, bpr = 1440, 3200, 5760
elif len(d) >= 5312 * 2868:
    w, h, bpr = 1320, 2868, 5312
else:
    sys.exit('raw2png: unknown size %d' % len(d))
w2, h2 = w // k, h // k
out = bytearray()
for y in range(h2):
    out.append(0)
    row = d[(y * k) * bpr:(y * k) * bpr + w * 4]
    if k == 1:
        out.extend(row)
    else:
        out.extend(b''.join(row[x * k * 4:x * k * 4 + 4] for x in range(w2)))
def chunk(t, b):
    return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b) & 0xffffffff)
open(dst, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w2, h2, 8, 6, 0, 0, 0)) +
                      chunk(b'IDAT', zlib.compress(bytes(out), 3)) + chunk(b'IEND', b''))
print(dst, w2, h2)
