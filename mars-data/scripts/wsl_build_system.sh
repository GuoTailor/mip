#!/bin/bash
set -e
IOS="$HOME/wbuild/ios26"
REPO=/mnt/e/hackios/hakios-xnu-kernel
export PATH=/usr/local/bin:/usr/bin:/bin
ln -sfn "$IOS/cryptex-app" "$IOS/cryptex/app"
export IOS OBJ="$IOS/obj" LAUNCHDAEMONS="$IOS/jobs26" WORK="$IOS/image-tree-prune" WALLPAPER=yellow PACSTRIP=/tmp/pacstrip STAGE0="$IOS/obj/stage0" METAL_LIBS=1
time python3 "$REPO/darwin/tools/mkimage26.py" --prune "$IOS/system.apfs" > /tmp/wsl_mkimage.log 2>&1
rc=$?
echo rc=$rc
tail -5 /tmp/wsl_mkimage.log
stat -c "%s %n" "$IOS/system.apfs"
sha256sum "$IOS/system.apfs"
ls -la "$IOS/image-tree-prune/System/Library/Frameworks/MetalPerformanceShaders.framework/Frameworks/MPSImage.framework/default.metallib" "$IOS/image-tree-prune/System/Library/PrivateFrameworks/RenderBox.framework/default.metallib"
