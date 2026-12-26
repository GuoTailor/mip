#!/bin/bash
ulimit -n 8192
export PATH="$HOME/pacwork/bin:$PATH"
CACHE=/tmp/d94sys/System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64e
WORK=$HOME/pacwork/dscwork-huge
rm -rf "$WORK"; mkdir -p "$WORK"
cd "$HOME/pacwork/zeta"
time python3 prove-zeta-dyld-cache.py --cache "$CACHE" --work "$WORK" --jobs 3 --min-instr-bytes 8388609
ls -la "$WORK/summary.json"
