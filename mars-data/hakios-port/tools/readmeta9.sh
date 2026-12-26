#!/bin/bash
cd /root
cp /mnt/e/hackios/mars-data/hakios-port/tmp-bt/metadata-dump9.bin meta9.img
debugfs -R "ls -l /" meta9.img 2>/dev/null | grep -E "hakios"
for f in hakios_prep.log hakios_fsck12.log hakios_rec13.log; do echo "==== $f"; debugfs -R "cat $f" meta9.img 2>/dev/null | head -60; done
