#!/bin/bash
set -e
ulimit -n 8192
export PATH="$HOME/pacwork/bin:$PATH"
S="${SUDO_PASS:?set SUDO_PASS (Mac admin password)}"
cd "$HOME/pacwork"
rm -f os-grown-prev.dmg
cp -c os-grown.dmg os-grown-prev.dmg
cd "$HOME/pacwork/zeta"
python3 "$HOME/pacwork/merge_proof.py" "$HOME/pacwork/dscwork-small" "$HOME/pacwork/dscwork-huge"
rm -rf "$HOME/pacwork/cache-out3" "$HOME/pacwork/cache-report3.json"
CACHE=/tmp/d94sys/System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64e
time python3 rewrite-zeta-dyld-cache.py --cache "$CACHE" --proof "$HOME/pacwork/dscwork-small" \
  --output "$HOME/pacwork/cache-out3" --report "$HOME/pacwork/cache-report3.json"
OUT=$(hdiutil attach -nomount -noverify -imagekey diskimage-class=CRawDiskImage "$HOME/pacwork/os-grown.dmg")
echo "$OUT"
DEV=$(echo "$OUT" | awk '/EF57347C/ {print $1}' | head -1)
mkdir -p /tmp/d94os
echo "$S" | sudo -S mount_apfs -o rw "${DEV}s1" /tmp/d94os 2>&1
mount | grep d94os
echo "$S" | sudo -S python3 "$HOME/pacwork/apply_cache_delta.py" "$HOME/pacwork/cache-report2.json" "$HOME/pacwork/cache-report3.json" "$HOME/pacwork/cache-out3" /tmp/d94os
sync
echo "$S" | sudo -S umount /tmp/d94os
hdiutil detach "$DEV" 2>/dev/null || true
cd "$HOME/pacwork"
python3 delta.py os-grown-prev.dmg os-grown.dmg 2>/tmp/patch3.log | gzip -1 -c > /tmp/os-patch3.delta.gz
cat /tmp/patch3.log
ls -l /tmp/os-patch3.delta.gz
shasum -a 256 os-grown.dmg
echo UPDATE_OS_CACHE3_DONE
