import json, os, shutil, sys
from pathlib import Path
import numpy as np

main = Path(sys.argv[1]); extra = Path(sys.argv[2])
ms = json.loads((main/'summary.json').read_text())
es = json.loads((extra/'summary.json').read_text())

def merge_npz(dst, src):
    if not dst.exists():
        shutil.copyfile(src, dst); return
    a = np.load(dst)['edits']; b = np.load(src)['edits']
    # columns: address, fileoff, original, ordinary, grade
    comb = np.concatenate([a, b], axis=0) if len(a) and len(b) else (a if len(a) else b)
    # dedupe on (fileoff, original) keeping first
    seen = {}
    for row in comb:
        key = (int(row[1]), int(row[2]))
        if key not in seen: seen[key] = row
    out = np.array(list(seen.values()), dtype=np.uint64).reshape(-1, 5)
    np.savez_compressed(dst, edits=out)

# merge image entries
for path, entry in es['images'].items():
    if path in ms['images']:
        continue
    ms['images'][path] = entry
    if entry['edit_count']:
        merge_npz(main/entry['result_file'], extra/entry['result_file'])

# merge islands by result_file
by_name = {e['result_file']: e for e in ms['islands']}
for e in es['islands']:
    name = e['result_file']
    if name not in by_name:
        ms['islands'].append(e); by_name[name] = e
        shutil.copyfile(extra/name, main/name)
    elif e.get('edit_count'):
        merge_npz(main/name, extra/name)
        by_name[name]['edit_count'] = int(np.load(main/name)['edits'].shape[0])

# recompute totals roughly
tot = {'edits':0,'unproven':0,'unlowerable':0}
for e in list(ms['images'].values()) + ms['islands']:
    tot['edits'] += e.get('edit_count',0)
    tot['unproven'] += e.get('unproven_count',0)
    tot['unlowerable'] += len(e.get('unlowerable',[]))
ms['totals'] = tot
(main/'summary.json').write_text(json.dumps(ms, indent=1) + '\n')
print('merged images', len(es['images']), 'islands', len(es['islands']), 'totals', tot)
