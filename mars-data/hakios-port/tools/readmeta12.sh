#!/bin/bash
cd /root
cp /mnt/e/hackios/mars-data/hakios-port/tmp-bt/metadata-dump12.bin meta12.img
debugfs -R "ls -l /" meta12.img 2>/dev/null | grep -E "hakios_(prep16|kmsg16|logcat16)"
echo "==== prep16"
debugfs -R "cat hakios_prep16.log" meta12.img 2>/dev/null | head -30
echo "==== kmsg16 tail"
debugfs -R "cat hakios_kmsg16.log" meta12.img 2>/dev/null | tail -50
echo "==== kmsg16 fsck/vold/init_user/mount"
debugfs -R "cat hakios_kmsg16.log" meta12.img 2>/dev/null | grep -aE "fsck|vold|userdata|init_user0|fscrypt|mount_all|dm-41|reboot|shutdown|hakios|prep|post-fs-data|post-fs" | grep -av "audit" | tail -100
echo "==== logcat16 vold/fsck/init_user"
debugfs -R "cat hakios_logcat16.log" meta12.img 2>/dev/null | grep -aE " vold |fsck|libfs_mgr|init_user0|fscrypt|userdata|mount_all|dm-41|hakios|prep|InitFatal" | grep -av "audit" | tail -120
