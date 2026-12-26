import json, os, sys
import numpy as np
sys.path.insert(0, os.path.expanduser('~/pacwork/zeta'))
import zeta_dyld_cache as dc
work = sys.argv[1]
summary_path = os.path.join(work, 'summary.json')
s = json.load(open(summary_path))
cache = dc.Cache(os.path.expanduser('~/pacwork/cache-out2/dyld_shared_cache_arm64e'))
fixed = 0
for path, e in s['images'].items():
    if 'file' in e:
        continue
    if not e.get('edit_count', 0):
        e['file'] = 0
        continue
    z = np.load(os.path.join(work, e['result_file']))
    edits = z['edits']
    if len(edits) == 0:
        e['file'] = 0
        continue
    addr = int(edits[0][0])
    idx, off, room = cache.locate(addr)
    e['file'] = idx
    fixed += 1
for e in s['islands']:
    if 'file' not in e:
        raise SystemExit('island missing file')
json.dump(s, open(summary_path, 'w'), indent=1)
print('fixed', fixed, 'images missing file; total images', len(s['images']), 'islands', len(s['islands']))
