#!/bin/bash
set -e
SRC="$HOME/wbuild/ios26/cryptex/os/System/Library/Caches/com.apple.dyld"
OUT="$HOME/wbuild/ios26/dyld-strip"
mkdir -p "$OUT"
shopt -s nullglob
files=("$SRC"/dyld_shared_cache_arm64e "$SRC"/dyld_shared_cache_arm64e.[0-9]*)
echo files=${#files[@]}
time /tmp/pacstrip cache "$OUT" "${files[@]}" > /tmp/pacstrip_cache.log 2>&1
tail -5 /tmp/pacstrip_cache.log
ls "$OUT" | wc -l
du -sh "$OUT"
