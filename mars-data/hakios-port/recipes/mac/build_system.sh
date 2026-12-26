#!/bin/bash
set -e
export PATH="$HOME/hakios-port/tools/prefix/bin:$HOME/hakios-port/tools/abin:$HOME/mars26-work/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"
cd "$HOME/hakios-port/hakios-xnu-kernel"
export IOS="$HOME/hakios-port/ios26"
export OBJ="$IOS/obj"
export LAUNCHDAEMONS="$IOS/jobs26"
export WORK="$IOS/image-tree-prune"
export WALLPAPER=yellow
python3 darwin/tools/mkimage26.py --prune "$IOS/system.apfs"
