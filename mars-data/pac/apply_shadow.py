import json, os, shutil, sys
listpath, mount = sys.argv[1], sys.argv[2]
entries = json.load(open(listpath))
n = skip = 0
for e in entries:
    src = e['source']
    dst = os.path.join(mount, e['path'].lstrip('/'))
    d = os.path.dirname(dst)
    try:
        os.makedirs(d, exist_ok=True)
    except OSError as err:
        print('skip (dir)', e['path'], err)
        skip += 1
        continue
    if not os.path.isdir(d):
        print('skip (parent not dir)', e['path'])
        skip += 1
        continue
    try:
        if os.path.lexists(dst):
            if os.path.isdir(dst) and not os.path.islink(dst):
                print('skip (target is dir)', e['path']); skip += 1; continue
            os.unlink(dst)
        shutil.copyfile(src, dst)
        os.chown(dst, int(e['uid']), int(e['gid']))
        os.chmod(dst, int(e['mode'], 8))
        n += 1
        print('shadow', e['path'])
    except OSError as err:
        print('skip (copy)', e['path'], err); skip += 1
print('shadowed', n, 'skipped', skip)
