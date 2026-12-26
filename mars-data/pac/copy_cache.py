#!/usr/bin/env python3
# copy rewritten dyld cache files from cache-out into a mounted os volume
import hashlib, os, sys
mount, cache_dir = sys.argv[1], sys.argv[2]
target = os.path.join(mount, 'System/Library/Caches/com.apple.dyld')
os.makedirs(target, exist_ok=True)
os.chown(target, 0, 0); os.chmod(target, 0o755)
def sha(p):
    h = hashlib.sha256()
    with open(p,'rb') as f:
        for b in iter(lambda: f.read(1<<22), b''): h.update(b)
    return h.hexdigest()
ok = bad = 0
for name in sorted(os.listdir(cache_dir)):
    src = os.path.join(cache_dir, name)
    if not os.path.isfile(src) or name.endswith('.symbols'):
        continue
    dst = os.path.join(target, name)
    data = open(src,'rb').read()
    with open(dst,'wb') as f: f.write(data)
    os.chown(dst, 0, 0); os.chmod(dst, 0o755)
    if sha(dst) != hashlib.sha256(data).hexdigest():
        print('cache verify FAIL', name); bad += 1
    else:
        ok += 1
print('cache copied', ok, 'bad', bad, 'to', target)
