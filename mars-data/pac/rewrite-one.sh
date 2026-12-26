#!/bin/bash
export PATH="$HOME/pacwork/bin:$PATH"
mkdir -p "$HOME/pacwork/out"
rm -f "$HOME/pacwork/out/launchd" "$HOME/pacwork/out/launchd.json"
cd "$HOME/pacwork/zeta"
time python3 rewrite-zeta-userland.py --input /tmp/d94os/sbin/launchd --output "$HOME/pacwork/out/launchd" --report "$HOME/pacwork/out/launchd.json"
cat "$HOME/pacwork/out/launchd.json" | head -40
