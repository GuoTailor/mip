#!/bin/bash
cd /root
cp /mnt/e/hackios/mars-data/hakios-port/tmp-bt/metadata-dump6.bin meta6.img
echo "=== ls"
debugfs -R "ls -l /" meta6.img 2>/dev/null
for f in hakios_rec10.log hakios_rec8.log hakios_fsck6.log hakios_stage6 bootstat/last_boot_reason; do
  echo "==== $f"
  debugfs -R "cat $f" meta6.img 2>/dev/null | head -80
done
