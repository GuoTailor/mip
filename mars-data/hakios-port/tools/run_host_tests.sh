#!/bin/bash
set -e
export PATH="$HOME/hakios-port/tools/prefix/bin:$HOME/hakios-port/tools/abin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"
cd "$HOME/hakios-port/hakios-xnu-kernel"
HERE=$PWD/workbench
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
"$HERE/../tools/kernel-view.sh" "$WORK/kernel"
SRC=$WORK/kernel/bsd/dev
mkdir -p "$WORK/identity"
python3 "$HERE/../arch/arm64/boot/mkidentity.py" --placeholder > "$WORK/identity/identity.h"
BOARDS=$WORK/boards
python3 "$HERE/../tools/gen_headers.py" --devices "$HERE/devices" --out "$BOARDS" hakios >/dev/null
(source "$HERE/../kernel/lib.sh" && focaltech_stub > "$BOARDS/focaltech_fw.h")
FLAGS=(-std=gnu11 -Wall -Wextra -Wno-unknown-pragmas -Wno-unused-parameter -O2 -pthread
	-I"$HERE" -I"$HERE/fakekernel" -I"$SRC" -I"$SRC/.." -I"$BOARDS" -I"$WORK/identity" -I"$HERE/../arch/arm64/boot"
	"$HERE/fakekernel/fakekernel.c")
for t in thermal_driver_test cpufreq_driver_test adreno_driver_test; do
	echo "== $t"
	clang "${FLAGS[@]}" "$HERE/$t.c" -o "$WORK/$t"
	for s in $("$WORK/$t"); do
		"$WORK/$t" "$s" || exit 1
	done
done
echo ALLPASS
