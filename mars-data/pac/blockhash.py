import hashlib, sys
path, out = sys.argv[1], sys.argv[2]
BLK = 1 << 20
with open(path, 'rb') as f, open(out, 'w') as w:
    i = 0
    while True:
        b = f.read(BLK)
        if not b:
            break
        if len(b) < BLK:
            b = b + b'\0' * (BLK - len(b))
        w.write('%d %s\n' % (i, hashlib.blake2b(b, digest_size=16).hexdigest()))
        i += 1
print('blocks', i)
