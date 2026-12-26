#!/bin/bash
cd /root/fixboot_v4/rd
echo === init props
strings system/bin/init | grep -E "^(vold|ro\.crypto|sys\.user|sys\.boot|dev\.boot|init\.svc\.vold|apexd\.|odsign\.)" | sort -u | head -60
echo === vold props
strings system/bin/vold | grep -E "^(vold|ro\.crypto|sys\.user|sys\.boot|dev\.boot|apexd\.|odsign\.)" | sort -u | head -60
