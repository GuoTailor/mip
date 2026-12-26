#!/bin/bash
set -e
S="${SUDO_PASS:?set SUDO_PASS (Mac admin password)}"
cd "$HOME/pacwork"
rm -f os-grown-prev.dmg
cp -c os-grown.dmg os-grown-prev.dmg
OUT=$(hdiutil attach -nomount -noverify -imagekey diskimage-class=CRawDiskImage "$HOME/pacwork/os-grown.dmg")
echo "$OUT"
DEV=$(echo "$OUT" | awk '/EF57347C/ {print $1}' | head -1)
mkdir -p /tmp/d94os
echo "$S" | sudo -S mount_apfs -o rw "${DEV}s1" /tmp/d94os 2>&1
mount | grep d94os
echo "$S" | sudo -S python3 "$HOME/pacwork/apply_shadow.py" "$HOME/pacwork/out-sys.files.json" /tmp/d94os
sync
echo "$S" | sudo -S umount /tmp/d94os
hdiutil detach "$DEV" 2>/dev/null || true
cd "$HOME/pacwork"
python3 delta.py os-grown-prev.dmg os-grown.dmg 2>/tmp/patch4.log | gzip -1 -c > /tmp/os-patch4.delta.gz
cat /tmp/patch4.log
ls -l /tmp/os-patch4.delta.gz
shasum -a 256 os-grown.dmg
echo UPDATE_OS_SHADOW_DONE
