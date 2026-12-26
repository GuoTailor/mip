#!/bin/bash
D=/tmp/d94sys/System/Library/Caches/com.apple.dyld
ls -l "$D" | awk '{s+=$5} END {print "cache_total_bytes", s}'
ls -l "$D" | grep -v symbols | awk '{s+=$5} END {print "cache_no_symbols", s}'
du -sk "$HOME/pacwork/out-os" "$HOME/pacwork/out-sys" "$HOME/pacwork/out-app" 2>/dev/null
find "$HOME/pacwork/out-os" -type f 2>/dev/null | wc -l
