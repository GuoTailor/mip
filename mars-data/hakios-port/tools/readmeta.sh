#!/bin/bash
cd /root
for f in hakios_rec.log hakios_fsck.log hakios_stage; do
  echo "==== $f"
  debugfs -R "cat $f" meta.img 2>/dev/null | head -100
done
