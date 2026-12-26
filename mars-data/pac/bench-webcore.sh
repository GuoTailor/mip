#!/bin/bash
ulimit -n 8192
export PATH="$HOME/pacwork/bin:$PATH"
CACHE=/tmp/d94sys/System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64e
WORK=$HOME/pacwork/dscwork-bench
rm -rf "$WORK"; mkdir -p "$WORK"
cd "$HOME/pacwork/zeta"
/usr/bin/time -l python3 prove-zeta-dyld-cache.py --cache "$CACHE" --work "$WORK" --jobs 1 --only /WebCore
python3 - <<'PY'
import json,os
s=json.load(open(os.path.expanduser('~/pacwork/dscwork-bench/summary.json')))
for k,v in s['images'].items():
    print(k, 'seconds', v.get('seconds'), 'edits', v.get('edit_count'), 'unproven', v.get('unproven_count'))
PY
