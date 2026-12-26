#!/bin/bash
set -e
ulimit -n 8192
export PATH="$HOME/pacwork/bin:$PATH"
cd "$HOME/pacwork/zeta"
python3 "$HOME/pacwork/merge_proof.py" "$HOME/pacwork/dscwork-small" "$HOME/pacwork/dscwork-big"
rm -rf "$HOME/pacwork/cache-out" "$HOME/pacwork/cache-report.json"
CACHE=/tmp/d94sys/System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64e
time python3 rewrite-zeta-dyld-cache.py --cache "$CACHE" --proof "$HOME/pacwork/dscwork-small" \
  --output "$HOME/pacwork/cache-out" --report "$HOME/pacwork/cache-report.json"
ls -la "$HOME/pacwork/cache-out" | head -5
du -sh "$HOME/pacwork/cache-out"
