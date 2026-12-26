#!/bin/bash
cd /root
cp /mnt/e/hackios/mars-data/hakios-port/tmp-bt/metadata-dump13.bin meta13.img
debugfs -R "ls -l /" meta13.img 2>/dev/null | grep -E "hakios_(prep17|kmsg17|logcat17)"
echo "==== prep17"
debugfs -R "cat hakios_prep17.log" meta13.img 2>/dev/null | head -30
echo "==== kmsg17 count"
debugfs -R "stat hakios_kmsg17.log" meta13.img 2>/dev/null | grep -E "Size|Inode"
echo "==== logcat17 count"
debugfs -R "stat hakios_logcat17.log" meta13.img 2>/dev/null | grep -E "Size|Inode"
echo "==== kmsg17 fsck/vold/init_user/mount (tail)"
debugfs -R "cat hakios_kmsg17.log" meta13.img 2>/dev/null | grep -aE "fsck|vold|userdata|init_user0|fscrypt|mount_all|dm-41|reboot|shutdown|hakios|prep|post-fs-data|exec 10|exec 9" | grep -av "audit" | tail -120
echo "==== logcat17 vold/fsck/init_user (tail)"
debugfs -R "cat hakios_logcat17.log" meta13.img 2>/dev/null | grep -aE " vold |fsck|libfs_mgr|init_user0|fscrypt|userdata|mount_all|dm-41|hakios|prep|InitFatal|post-fs-data" | grep -av "audit" | tail -150
