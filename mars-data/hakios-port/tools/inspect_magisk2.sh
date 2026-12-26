#!/bin/bash
cd /root/fixboot_v4/rd
xz -dc overlay.d/sbin/magisk.xz > /tmp/magisk.bin
file /tmp/magisk.bin
strings /tmp/magisk.bin | grep -E "overlay\.d|init\.rc|MAGISKTMP|magisk\.rc|/metadata|post-fs-data|\.rc" | head -60
echo ==== init strings
strings init | grep -E "overlay|init\.rc|magisk|MAGISKTMP|tmpfs" | head -40
