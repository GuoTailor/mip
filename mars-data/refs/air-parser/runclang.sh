#!/bin/bash
cd /mnt/e/hackios/mars-data/tmp-parser
AIR=/mnt/e/hackios/hakios-xnu-kernel/graphics/arcturus/tools/mesa/air
clang -O2 -Iinc -I"$AIR" main.c "$AIR/air_bitcode.c" "$AIR/air_module.c" "$AIR/air_layout.c" -o airparse-clang 2>&1 | tail -5
cd /mnt/e/hackios/mars-data
./tmp-parser/airparse-clang spec-path_edges-0.bc spec-path_edges-1.bc
