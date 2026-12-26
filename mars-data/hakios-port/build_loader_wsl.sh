#!/bin/bash
set -e
cd /mnt/e/hackios/hakios-xnu-kernel
export HAKIOS="$PWD"
export PATH="/usr/lib/llvm-18/bin:$PATH"
mkdir -p /mnt/e/hackios/mars-data/hakios-port
# mars' UEFI reserves 56 MB for the payload at 0xF0000000 (0xF0000000..0xF3800000 in its memory map):
# a bigger download would be written past the reservation.
IDENTITY=/mnt/e/hackios/mars-data/iphone17-2/DeviceTree.d94ap.bin \
LOADER_CFLAGS="-DPAYLOAD_MAX_SIZE=0x03800000ULL" LOADER_CC=clang LOADER_LINK=lld-link \
LOADER_OUT=/mnt/e/hackios/mars-data/hakios-port \
  bash arch/arm64/boot/build.sh
