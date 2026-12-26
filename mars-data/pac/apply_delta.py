import gzip, os, shutil, struct, sys

orig_path, delta_path, out_path = sys.argv[1], sys.argv[2], sys.argv[3]
f = gzip.open(delta_path, 'rb') if delta_path.endswith('.gz') else open(delta_path, 'rb')
magic = f.read(8)
assert magic == b'APDLT1\0\0', magic
osize, nsize = struct.unpack('<QQ', f.read(16))
assert os.path.getsize(orig_path) == osize, (os.path.getsize(orig_path), osize)
# start from a copy of the original (reuse the already-copied output if present)
if not (os.path.exists(out_path) and os.path.getsize(out_path) == osize):
    shutil.copyfile(orig_path, out_path)
with open(out_path, 'r+b') as out:
    out.truncate(nsize)
    n = 0
    total = 0
    while True:
        off, length = struct.unpack('<QI', f.read(12))
        if off == 0xffffffffffffffff:
            break
        data = f.read(length)
        assert len(data) == length
        out.seek(off)
        out.write(data)
        n += 1
        total += length
    out.flush()
print('applied records', n, 'bytes', total, 'size', os.path.getsize(out_path))
