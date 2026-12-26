import os, struct, sys
orig_path, new_path = sys.argv[1], sys.argv[2]
BLK = 1 << 20
osize = os.path.getsize(orig_path)
nsize = os.path.getsize(new_path)
out = sys.stdout.buffer
out.write(b'APDLT1\0\0' + struct.pack('<QQ', osize, nsize))
fo = open(orig_path, 'rb')
fn = open(new_path, 'rb')
off = 0
records = 0
while off < nsize:
    nb = fn.read(BLK)
    if len(nb) < BLK:
        nb = nb + bytes(BLK - len(nb))
    if off < osize:
        ob = fo.read(BLK)
        if len(ob) < BLK:
            ob = ob + bytes(BLK - len(ob))
        if nb == ob:
            off += BLK
            continue
    elif nb == bytes(len(nb)):
        off += BLK
        continue
    out.write(struct.pack('<QI', off, len(nb)) + nb)
    records += 1
    off += BLK
out.write(struct.pack('<QI', 0xffffffffffffffff, 0))
out.flush()
print('delta records', records, file=sys.stderr)
