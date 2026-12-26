#!/bin/bash
cd /root
cp /mnt/e/hackios/mars-data/hakios-port/tmp-bt/metadata-dump14.bin meta14.img
debugfs -R "ls -l /" meta14.img 2>/dev/null | grep -E "hakios_(prep18|kmsg18|logcat18)"
for f in hakios_prep18.log hakios_kmsg18.log hakios_logcat18.log; do echo "== $f"; debugfs -R "stat $f" meta14.img 2>/dev/null | grep -E "Size:"; done
echo "==== prep18"
debugfs -R "cat hakios_prep18.log" meta14.img 2>/dev/null | head -20
echo "==== kmsg18 tail"
debugfs -R "cat hakios_kmsg18.log" meta14.img 2>/dev/null | tail -80
echo "==== kmsg18 fsck/vold/userdata/init_user/mount"
debugfs -R "cat hakios_kmsg18.log" meta14.img 2>/dev/null | grep -aE "fsck|vold|userdata|init_user0|fscrypt|mount_all|dm-41|reboot|shutdown|hakios|prep|post-fs-data|exec 10|exec 9" | grep -av "audit" | tail -150
echo "==== logcat18 tail"
debugfs -R "cat hakios_logcat18.log" meta14.img 2>/dev/null | tail -40
