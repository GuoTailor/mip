#!/bin/bash
cd /root/fixboot_v4/rd
strings system/lib64/libfs_mgr.so | grep -E -- "-c 10000|--debug-cache| -a |f2fs.* -|fsck\.f2fs|fsck\.ext4" | head -30
strings system/lib64/libfs_mgr.so | grep -E "fsck.f2fs|fsck.ext4" -A2 -B2 | head -40
