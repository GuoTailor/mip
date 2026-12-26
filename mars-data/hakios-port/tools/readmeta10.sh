#!/bin/bash
cd /root
cp /mnt/e/hackios/mars-data/hakios-port/tmp-bt/metadata-dump10.bin meta10.img
debugfs -R "ls -l /" meta10.img 2>/dev/null | grep -E "hakios_prep|hakios_fsck14"
for f in hakios_prep.log hakios_fsck14.log; do echo "==== $f"; debugfs -R "cat $f" meta10.img 2>/dev/null | head -80; done
