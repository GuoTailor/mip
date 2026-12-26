import sys, os, importlib.util
from pathlib import Path
sys.path.insert(0, os.path.expanduser('~/pacwork/zeta'))
spec = importlib.util.spec_from_file_location('tree', os.path.expanduser('~/pacwork/zeta/rewrite-zeta-userland-tree.py'))
tree = importlib.util.module_from_spec(spec); spec.loader.exec_module(tree)
root = Path('/tmp/d94os'); out = Path(os.path.expanduser('~/pacwork/out-os'))
groups = tree.candidates(root)
missing = []
for paths in groups.values():
    p = paths[0]
    if not (out / p.lstrip('/')).exists():
        try:
            st = (root / p.lstrip('/')).stat()
            sz = st.st_size
        except OSError:
            sz = -1
        missing.append((sz, p))
missing.sort(reverse=True)
print('groups', len(groups), 'missing', len(missing), 'out_exists', sum(1 for g in groups.values() if (out/g[0].lstrip('/')).exists()))
for sz, p in missing[:30]:
    print(sz, p)
