#!/bin/bash
cd /root/fixboot_v4/rd
strings system/bin/adbd | grep -E "adb_keys|authorized|unauthorized" | head -20
strings system/bin/recovery | grep -E "adb_keys|adb_auth" | head
