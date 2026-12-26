#!/bin/bash
cd /e/hackios/mars-data
export MSYS_NO_PATHCONV=1
adb -s fe59b3e9 reboot bootloader
for i in $(seq 1 60); do fastboot devices 2>/dev/null | grep -q fe59b3e9 && break; sleep 1; done
echo "fastboot device up"
fastboot -s fe59b3e9 boot boot-mars-uefi.img
for i in $(seq 1 60); do fastboot -s xnuloader getvar product 2>&1 | grep -qi xnuloader && break; sleep 1; done
fastboot -s xnuloader getvar product 2>&1 | head -2
echo "--- stage ---"
fastboot -s xnuloader stage userland-payload.bin
echo "--- run ---"
fastboot -s xnuloader oem run
sleep 3
fastboot -s xnuloader getvar result 2>&1 | head -2
echo "--- log ---"
fastboot -s xnuloader oem log
fastboot -s xnuloader get_staged loader-log.txt
ls -l loader-log.txt
tail -c 3000 loader-log.txt
