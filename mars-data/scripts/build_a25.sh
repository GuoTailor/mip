#!/bin/sh
cd "$HOME/mars26-work/air-build/build" || exit 1
"$HOME/mars26/venv-mesa/bin/ninja" src/gallium/drivers/freedreno/libannibaleair.dylib > /tmp/a25-ninja.log 2>&1
rc=$?
echo "ninja rc=$rc"
grep -n "error:" /tmp/a25-ninja.log | head -20
tail -5 /tmp/a25-ninja.log
exit $rc
