#!/bin/bash
# Write the re-laid-out darwin partition (os grown 16.9GB, then systemos, then appos)
set -e
export MSYS_NO_PATHCONV=1
cd /e/hackios/mars-data/final
adb -s fe59b3e9 push os.dmg /data/local/tmp/os.dmg
adb -s fe59b3e9 shell 'su -c "dd if=/data/local/tmp/os.dmg of=/dev/block/sda bs=1048576 seek=217003 conv=notrunc,fsync 2>/dev/null; sync; rm -f /data/local/tmp/os.dmg; echo OS_WRITTEN"'
adb -s fe59b3e9 push systemos.dmg /data/local/tmp/systemos.dmg
adb -s fe59b3e9 shell 'su -c "dd if=/data/local/tmp/systemos.dmg of=/dev/block/sda bs=1048576 seek=233131 conv=notrunc,fsync 2>/dev/null; sync; rm -f /data/local/tmp/systemos.dmg; echo SYSTEMOS_WRITTEN"'
adb -s fe59b3e9 push appos.dmg /data/local/tmp/appos.dmg
adb -s fe59b3e9 shell 'su -c "dd if=/data/local/tmp/appos.dmg of=/dev/block/sda bs=1048576 seek=238149 conv=notrunc,fsync 2>/dev/null; sync; rm -f /data/local/tmp/appos.dmg; echo APPOS_WRITTEN"'
adb -s fe59b3e9 shell 'su -c "for l in 55552768 59681536 60966144; do echo -n $l\" \"; dd if=/dev/block/sda bs=4096 skip=$l count=1 2>/dev/null | dd bs=1 skip=32 count=4 2>/dev/null; echo; done"'
echo DONE
