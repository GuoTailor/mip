#!/bin/bash
set -e
cd /mnt/e/hackios/mars-data/tmp-parser
AIR=/mnt/e/hackios/hakios-xnu-kernel/graphics/arcturus/tools/mesa/air
gcc -O1 -g -Iinc -I"$AIR" main.c "$AIR/air_bitcode.c" "$AIR/air_module.c" "$AIR/air_layout.c" -o airparse 2>/dev/null
