#!/bin/bash
ulimit -n 8192
export PATH="$HOME/pacwork/bin:$PATH"
ROOT="$1"
OUT="$2"
JOBS="${3:-10}"
rm -rf "$OUT" "$OUT.json" "$OUT.files.json"
cd "$HOME/pacwork/zeta"
time python3 rewrite-zeta-userland-tree.py --root "$ROOT" --output "$OUT" --report "$OUT.json" --file-list "$OUT.files.json" --jobs "$JOBS"
