#!/bin/bash
cd /root/fixboot_v4/rd
strings -t x init | grep -E "\.rc|overlay|rootdir|system/etc/init" | head -60
