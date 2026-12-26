#!/bin/bash
set -e
cd /e/hackios/mars-data/ipsw
export MSYS_NO_PATHCONV=1
adb -s fe59b3e9 push systemos.dmg /data/local/tmp/systemos.dmg
adb -s fe59b3e9 shell 'su -c "dd if=/data/local/tmp/systemos.dmg of=/dev/block/sda bs=1048576 seek=226199 conv=notrunc,fsync 2>/dev/null; sync; rm -f /data/local/tmp/systemos.dmg; echo SYSTEMOS_WRITTEN"'
adb -s fe59b3e9 push appos.dmg /data/local/tmp/appos.dmg
adb -s fe59b3e9 shell 'su -c "dd if=/data/local/tmp/appos.dmg of=/dev/block/sda bs=4096 seek=59191552 conv=notrunc,fsync 2>/dev/null; sync; rm -f /data/local/tmp/appos.dmg; echo APPOS_WRITTEN"'
adb -s fe59b3e9 shell 'su -c "for lba in 55552768 57906944 59191552; do printf \"%s \" \$lba; dd if=/dev/block/sda bs=4096 skip=\$lba count=1 2>/dev/null | od -An -c -j32 -N4; done"'
