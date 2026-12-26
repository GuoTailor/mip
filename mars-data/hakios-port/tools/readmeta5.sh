#!/bin/bash
cd /root
cp /mnt/e/hackios/mars-data/hakios-port/tmp-bt/metadata-dump5.bin meta5.img
echo "=== ls"
debugfs -R "ls -l /" meta5.img 2>/dev/null | grep -E "hakios"
for f in hakios_rec6.log hakios_fsck6.log hakios_stage6 hakios_logcat6.txt; do
  echo "==== $f"
  debugfs -R "cat $f" meta5.img 2>/dev/null | head -120
done
