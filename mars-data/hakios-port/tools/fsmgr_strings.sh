#!/bin/bash
cd /root/fixboot_v4/rd
ls system/lib64 | grep -i -E "fs_mgr|fstab|ext4|f2fs" | head
strings system/lib64/libfs_mgr.so | grep -E "fsck|f2fs|check" | head -60
