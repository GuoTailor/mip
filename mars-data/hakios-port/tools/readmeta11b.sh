#!/bin/bash
cd /root
echo "==== kmsg fsck/vold/userdata/init_user0/reboot"
debugfs -R "cat hakios_kmsg15.log" meta11.img 2>/dev/null | grep -aE "fsck|vold|userdata|init_user0|fscrypt|mount_all|dm-41|hakios_prep|reboot|shutdown|remount" | grep -av "audit" | tail -120
echo "==== logcat non-audit vold/fsck/init"
debugfs -R "cat hakios_logcat15.log" meta11.img 2>/dev/null | grep -aE " vold | fsck|libfs_mgr|init_user0|fscrypt|userdata|mount_all|dm-41|hakios|prep" | grep -av "avc:" | tail -120
