#!/bin/bash
# full boot to iOS with resident loader; serial fastboot steps
set -x
adb -s fe59b3e9 reboot bootloader
for i in $(seq 1 60); do
  out=$(fastboot devices 2>&1)
  case "$out" in *fe59b3e9*) break;; esac
  sleep 1
done
sleep 2
timeout 30 fastboot -s fe59b3e9 boot E:/hackios/mars-data/hakios-port/hakios-resident.img
for i in $(seq 1 60); do
  out=$(fastboot devices 2>&1)
  case "$out" in *xnuloader*) break;; esac
  sleep 1
done
sleep 3
timeout 20 fastboot -s xnuloader oem ramdisk
timeout 300 fastboot -s xnuloader stage E:/hackios/mars-data/hakios-port/system-sil.apfs
fastboot devices
echo BOOT-STAGED
