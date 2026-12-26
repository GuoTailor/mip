import sys, struct, zlib

def load(p):
    d = open(p, 'rb').read()
    assert d[:8] == b'\x89PNG\r\n\x1a\n'
    i = 8; idat = b''
    while i < len(d):
        n, = struct.unpack('>I', d[i:i+4]); t = d[i+4:i+8]; c = d[i+8:i+8+n]; i += 12+n
        if t == b'IHDR':
            w, h, bd, ct, _, _, il = struct.unpack('>IIBBBBB', c)
            assert bd == 8 and il == 0
            ch = {0:1, 2:3, 4:2, 6:4}[ct]
        elif t == b'IDAT':
            idat += c
    raw = zlib.decompress(idat)
    stride = w * ch + 1
    assert len(raw) == stride * h
    return w, h, ch, raw

def save(p, w, h, ch, rows):
    ct = {1:0, 3:2, 4:6}[ch]
    raw = b''.join(b'\0' + r for r in rows)
    def chunk(t, c):
        return struct.pack('>I', len(c)) + t + c + struct.pack('>I', zlib.crc32(t + c) & 0xffffffff)
    out = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, ct, 0, 0, 0))
    out += chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b'')
    open(p, 'wb').write(out)

if __name__ == '__main__':
    name, x, y, wd, ht, out = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4]), int(sys.argv[5]), sys.argv[6]
    w, h, ch, raw = load(name)
    stride = w * ch + 1
    rows = []
    for yy in range(y, min(y + ht, h)):
        row = raw[yy * stride + 1:(yy + 1) * stride]
        rows.append(row[x * ch:(x + wd) * ch])
    save(out, wd, min(ht, h - y), ch, rows)
