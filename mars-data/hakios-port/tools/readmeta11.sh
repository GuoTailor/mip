#!/bin/bash
cd /root
cp /mnt/e/hackios/mars-data/hakios-port/tmp-bt/metadata-dump11.bin meta11.img
debugfs -R "ls -l /" meta11.img 2>/dev/null | grep -E "hakios_(prep15|kmsg15|logcat15)"
echo "==== prep15"
debugfs -R "cat hakios_prep15.log" meta11.img 2>/dev/null | head -80
echo "==== kmsg15 tail"
debugfs -R "cat hakios_kmsg15.log" meta11.img 2>/dev/null | tail -60
echo "==== logcat15 grep"
debugfs -R "cat hakios_logcat15.log" meta11.img 2>/dev/null | grep -aiE "fsck|vold|init_user0|init_user|fscrypt|dm-41|userdata|hakios|avc.*fsck|reboot" | tail -80
