#!/bin/bash
ulimit -n 8192
export PATH="$HOME/pacwork/bin:$PATH"
CACHE=/tmp/d94sys/System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64e
WORK=$HOME/pacwork/dscwork-big
rm -rf "$WORK"; mkdir -p "$WORK"
cd "$HOME/pacwork/zeta"
time python3 prove-zeta-dyld-cache.py --cache "$CACHE" --work "$WORK" --jobs 1 \
  --only /UIKitCore --only /SpringBoard --only Foundation.framework/Foundation --only SwiftUI.framework/SwiftUI
ls -la "$WORK/summary.json"
python3 - "$WORK/summary.json" <<'PY'
import json,sys
s=json.load(open(sys.argv[1]))
for k,v in s['images'].items():
    print(k, 'seconds', v.get('seconds'), 'edits', v.get('edit_count'), 'unproven', v.get('unproven_count'))
PY
