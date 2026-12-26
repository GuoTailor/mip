#!/bin/bash
ulimit -n 8192
export PATH="$HOME/pacwork/bin:$PATH"
CACHE=/tmp/d94sys/System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64e
WORK=$HOME/pacwork/dscwork-test
rm -rf "$WORK"; mkdir -p "$WORK"
cd "$HOME/pacwork/zeta"
time python3 prove-zeta-dyld-cache.py --cache "$CACHE" --work "$WORK" --jobs 4 --only libSystem.B.dylib
ls -la "$WORK" | head
python3 - "$WORK/summary.json" <<'PY'
import json,sys
s=json.load(open(sys.argv[1]))
print('totals', s.get('totals'))
print('images', len(s.get('images',{})))
for k,v in list(s.get('images',{}).items())[:5]:
    print(k, v.get('edit_count'), v.get('unproven_count'), v.get('unlowerable_count'), v.get('anomalies'))
PY
