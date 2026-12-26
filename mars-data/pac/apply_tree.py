#!/usr/bin/env python3
# Install rewritten files listed in a zeta file-list onto a mounted APFS volume.
# Run as root: sudo python3 apply_tree.py /tmp/d94os out-os.files.json [--cache DIR]
import hashlib, json, os, sys

mount, listpath = sys.argv[1], sys.argv[2]
cache_dir = None
if len(sys.argv) >= 5 and sys.argv[3] == '--cache':
    cache_dir = sys.argv[4]

def sha(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for b in iter(lambda: f.read(1 << 22), b''):
            h.update(b)
    return h.hexdigest()

entries = json.load(open(listpath))
ok = bad = 0
for e in entries:
    src = e['source']
    dst = os.path.join(mount, e['path'].lstrip('/'))
    if not os.path.exists(os.path.dirname(dst)):
        print('missing dir', dst); bad += 1; continue
    data = open(src, 'rb').read()
    with open(dst, 'wb') as f:
        f.write(data)
    os.chown(dst, int(e['uid']), int(e['gid']))
    os.chmod(dst, int(e['mode'], 8))
    if sha(dst) != hashlib.sha256(data).hexdigest():
        print('verify FAIL', dst); bad += 1
    else:
        ok += 1
print('applied', ok, 'bad', bad, 'list', listpath)

if cache_dir:
    target = os.path.join(mount, 'System/Library/Caches/com.apple.dyld')
    os.makedirs(target, exist_ok=True)
    os.chown(target, 0, 0)
    os.chmod(target, 0o755)
    copied = bad2 = 0
    for name in sorted(os.listdir(cache_dir)):
        src = os.path.join(cache_dir, name)
        if not os.path.isfile(src):
            continue
        if name.endswith('.symbols'):
            continue   # not mapped at runtime; saves 1 GB on the volume
        dst = os.path.join(target, name)
        data = open(src, 'rb').read()
        with open(dst, 'wb') as f:
            f.write(data)
        os.chown(dst, 0, 0)
        os.chmod(dst, 0o755)
        if sha(dst) != hashlib.sha256(data).hexdigest():
            print('cache verify FAIL', name); bad2 += 1
        else:
            copied += 1
    print('cache copied', copied, 'bad', bad2, 'to', target)
