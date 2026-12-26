#!/bin/bash
cd /root
cp /mnt/e/hackios/mars-data/hakios-port/tmp-bt/metadata-dump8.bin meta8.img
debugfs -R "ls -l /" meta8.img 2>/dev/null | grep -E "hakios_fsck12|hakios_rec12"
for f in hakios_fsck12.log hakios_rec12.log; do echo "==== $f"; debugfs -R "cat $f" meta8.img 2>/dev/null | head -40; done
