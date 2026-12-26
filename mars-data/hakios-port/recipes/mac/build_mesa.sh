#!/bin/bash
set -e
export PATH="$HOME/hakios-port/tools/abin:$HOME/hakios-port/tools/prefix/bin:$HOME/mars26-work/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"
cd "$HOME/hakios-port/hakios-xnu-kernel"
export XNUDEPS="$HOME/hakios-port/xnu-12377-hakios-deps"
export DARWIN_SDK="/Applications/Xcode.app/Contents/Developer/Platforms/iPhoneOS.platform/Developer/SDKs/iPhoneOS26.5.sdk"
export THEOS="$HOME/hakios-port/dummy-theos"
export IOS_ARCH=arm64e
bash graphics/arcturus/tools/mk-mesa.sh
