#!/bin/bash
set -e
export PATH="$HOME/hakios-port/tools/prefix/bin:$HOME/hakios-port/tools/abin:$HOME/mars26-work/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"
cd "$HOME/hakios-port/hakios-xnu-kernel"
PYTHON3="$HOME/hakios-port/tools/prefix/bin/python3.12" ./kernel/build.sh -j8
