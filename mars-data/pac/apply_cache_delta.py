import json, os, shutil, sys
old_report, new_report, cache_out, mount = sys.argv[1:5]
old = {f['name']: f['sha256'] for f in json.load(open(old_report))['files']}
new = json.load(open(new_report))
target = os.path.join(mount, 'System/Library/Caches/com.apple.dyld')
os.makedirs(target, exist_ok=True)
changed = []
for f in new['files']:
    name = f['name']
    if name.endswith('.symbols'):
        continue
    if old.get(name) == f['sha256']:
        continue
    changed.append((os.path.join(cache_out, name), os.path.join(target, name)))
# free the old files' blocks first so COW writes fit the volume
for _, dst in changed:
    if os.path.exists(dst):
        os.unlink(dst)
for src, dst in changed:
    shutil.copyfile(src, dst)
    os.chown(dst, 0, 0); os.chmod(dst, 0o755)
print('changed cache files copied:', len(changed), [os.path.basename(d) for _, d in changed])
