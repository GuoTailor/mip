#!/bin/bash
cd /root/fixboot_v4/rd
for f in system/bin/vold system/bin/init system/bin/recovery system/bin/fs_mgr system/bin/fsck.f2fs /tmp/magisk.bin; do
  [ -f "$f" ] || continue
  if strings "$f" | grep -q "init_user0_fail"; then echo "FOUND in $f"; strings "$f" | grep -B3 -A3 "init_user0_fail" | head -20; fi
done
strings system/bin/vold | grep -i -E "prompt_and_wipe|init_user0|boot-recovery|recovery" | head -20
