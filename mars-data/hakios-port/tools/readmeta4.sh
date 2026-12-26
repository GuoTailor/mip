#!/bin/bash
cd /root
cp /mnt/e/hackios/mars-data/hakios-port/tmp-bt/metadata-dump4.bin meta4.img
echo "=== ls"
debugfs -R "ls -l /" meta4.img 2>/dev/null | grep -E "hakios"
for f in hakios_rec4.log hakios_norm4.log hakios_fsck4.log hakios_stage4 hakios_loops hakios_rec.log; do
  echo "==== $f"
  debugfs -R "cat $f" meta4.img 2>/dev/null | head -80
done
