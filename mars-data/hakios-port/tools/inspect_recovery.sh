#!/bin/bash
cd /root/fixboot_v4/rd
strings system/bin/recovery | grep -i -E "vold\.miui|factoryreset|wipe_data|init_user0|mount.*data|/data|fstab|decrypt|keymaster|sideload" | head -80
