#!/bin/bash
# usage: getlog.sh name
export MSYS_NO_PATHCONV=1
cd /e/hackios/mars-data
timeout 15 fastboot -s xnuloader oem log >/dev/null 2>&1
timeout 15 fastboot -s xnuloader get_staged "$1" 2>&1 | tail -1
ls -l "$1"
