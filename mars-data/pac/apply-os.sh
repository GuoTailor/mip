#!/bin/bash
set -e
S="${SUDO_PASS:?set SUDO_PASS (Mac admin password)}"
# unmount old os clone and app clone; keep systemos-test mounted (already applied) for now
echo "$S" | sudo -S umount /tmp/d94os 2>/dev/null || true
diskutil unmount force /Volumes/AppCryptex 2>/dev/null || true
# detach os-work (disk14/disk13) and appos-test (disk10/disk9)
hdiutil detach /dev/disk14 2>/dev/null || true
hdiutil detach /dev/disk13 2>/dev/null || true
hdiutil detach /dev/disk10 2>/dev/null || true
hdiutil detach /dev/disk9 2>/dev/null || true

# attach grown os image
OUT=$(hdiutil attach -nomount -noverify -imagekey diskimage-class=CRawDiskImage "$HOME/pacwork/os-grown.dmg")
echo "$OUT"
DEV=$(echo "$OUT" | awk '/EF57347C/ {print $1}' | head -1)
echo "os container $DEV"
mkdir -p /tmp/d94os
echo "$S" | sudo -S mount_apfs -o rw "${DEV}s1" /tmp/d94os 2>&1
mount | grep d94os
df -h /tmp/d94os

echo "$S" | sudo -S python3 "$HOME/pacwork/apply_tree.py" /tmp/d94os "$HOME/pacwork/out-os.files.json" --cache "$HOME/pacwork/cache-out"
sync
df -h /tmp/d94os
echo "$S" | sudo -S umount /tmp/d94os
hdiutil detach "$DEV" 2>/dev/null || true
echo APPLY_OS_DONE
