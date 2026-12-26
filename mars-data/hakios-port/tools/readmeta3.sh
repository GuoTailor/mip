#!/bin/bash
cd /root
cp /mnt/e/hackios/mars-data/hakios-port/tmp-bt/metadata-dump3.bin meta3.img
echo "=== ls"
debugfs -R "ls -l /" meta3.img 2>/dev/null | grep -E "hakios|bootstat|watchdog"
for f in hakios_rec3.log hakios_fsck3.log hakios_stage3 hakios_norm.log; do
  echo "==== $f"
  debugfs -R "cat $f" meta3.img 2>/dev/null | head -80
done
