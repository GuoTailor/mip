#!/bin/sh
set -e
B="$HOME/mars26-work/air-build/build/src/gallium/drivers/freedreno/libannibaleair.dylib"
cp "$B" /tmp/libannibaleair.dylib
strip -x /tmp/libannibaleair.dylib
codesign --force --sign - /tmp/libannibaleair.dylib
mkdir -p "$HOME/mars26-work/air-build/out"
cp /tmp/libannibaleair.dylib "$HOME/mars26-work/air-build/out/libannibaleair-a660-air33.dylib"
cp /tmp/libannibaleair.dylib "$HOME/mars26-work/userland/userland/root/lib/libannibaleair.dylib"
cd "$HOME/mars26-work/userland/userland"
"$HOME/mars26/venv-mesa/bin/python3" ../tools/apfs/mkapfs.py -z --plain fw -o /tmp/root26-a660-air33.apfs annibale=root
shasum -a 256 /tmp/libannibaleair.dylib /tmp/root26-a660-air33.apfs
ls -l /tmp/root26-a660-air33.apfs
