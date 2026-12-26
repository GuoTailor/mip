#!/bin/bash
set -e
ulimit -n 8192
export PATH="$HOME/pacwork/bin:$PATH"
S="${SUDO_PASS:?set SUDO_PASS (Mac admin password)}"
cd "$HOME/pacwork"
for name in root26 flashboot; do
  cp -f "$HOME/mars26-work/userland/userland/$name.apfs" "$HOME/pacwork/$name-fix.apfs"
  OUT=$(hdiutil attach -nomount -noverify -imagekey diskimage-class=CRawDiskImage "$HOME/pacwork/$name-fix.apfs")
  echo "$OUT"
  DEV=$(echo "$OUT" | awk '/EF57347C/ {print $1}' | head -1)
  mkdir -p "/tmp/ann-$name"
  echo "$S" | sudo -S mount_apfs -o rw "${DEV}s1" "/tmp/ann-$name" 2>&1
  mount | grep "ann-$name"
  rm -rf "$HOME/pacwork/out-$name" "$HOME/pacwork/out-$name.json" "$HOME/pacwork/out-$name.files.json"
  cd "$HOME/pacwork/zeta"
  python3 rewrite-zeta-userland-tree.py --root "/tmp/ann-$name" --output "$HOME/pacwork/out-$name" --report "$HOME/pacwork/out-$name.json" --file-list "$HOME/pacwork/out-$name.files.json" --jobs 4 || true
  echo "$S" | sudo -S python3 "$HOME/pacwork/apply_tree.py" "/tmp/ann-$name" "$HOME/pacwork/out-$name.files.json"
  sync
  echo "$S" | sudo -S umount "/tmp/ann-$name"
  hdiutil detach "$DEV" 2>/dev/null || true
  cd "$HOME/pacwork"
done
echo ANNIBALE_REWRITE_DONE
