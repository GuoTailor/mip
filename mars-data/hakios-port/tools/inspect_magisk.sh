#!/bin/bash
cd /root/fixboot_v4/rd
ls -la overlay.d/sbin
xz -dc overlay.d/sbin/init-ld.xz > /tmp/init-ld 2>/dev/null || true
file /tmp/init-ld
strings /tmp/init-ld | grep -i -E "overlay|\.rc|magisk|init\.rc|MAGISKTMP|" | head -80
echo ==== .backup/.magisk
cat .backup/.magisk
echo ==== .rmlist
cat .backup/.rmlist
