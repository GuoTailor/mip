#!/bin/bash
set -e
mkdir -p /tmp/d94sys
if mount | grep -q "/tmp/d94sys"; then echo already; exit 0; fi
OUT=$(hdiutil attach -nomount -noverify -readonly -imagekey diskimage-class=CRawDiskImage "$HOME/mars26-work/ipsw/v17/systemos.dmg")
echo "$OUT"
DEV=$(echo "$OUT" | awk '/EF57347C/ {print $1}' | head -1)
echo "container=$DEV"
printf "%s\n" "${SUDO_PASS:?}" | sudo -S mount_apfs -o ro "${DEV}s1" /tmp/d94sys 2>&1
mount | grep d94sys
