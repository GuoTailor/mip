#!/bin/bash
set -e
export PATH="$HOME/hakios-port/tools/prefix/bin:$HOME/hakios-port/tools/abin:$HOME/mars26-work/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"
cd "$HOME/hakios-port/hakios-xnu-kernel"
export IOS="$HOME/hakios-port/ios26"
export OBJ="$IOS/obj"
export BUILD=23G90
export DARWIN_SDK="$HOME/hakios-port/sdk26.5"
export DARWIN_LD="/Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/bin/ld"
export LDID="$HOME/hakios-port/tools/abin/ldid"
export RC_JOBS="${RC_JOBS:-$HOME/hakios-port/hakios-xnu-kernel/darwin/userland/rc.jobs.unlock}"
bash darwin/userland/root26-darwin.sh
