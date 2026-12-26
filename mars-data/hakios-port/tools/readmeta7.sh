#!/bin/bash
cd /root
cp /mnt/e/hackios/mars-data/hakios-port/tmp-bt/metadata-dump7.bin meta7.img
debugfs -R "ls -l /" meta7.img 2>/dev/null | grep -E "hakios|fsck11"
for f in hakios_fsck11.log hakios_rec11.log; do echo "==== $f"; debugfs -R "cat $f" meta7.img 2>/dev/null | head -60; done
