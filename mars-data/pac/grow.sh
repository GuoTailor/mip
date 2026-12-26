#!/bin/bash
cd "$HOME/pacwork/zeta"
rm -f "$HOME/pacwork/os-grown.dmg" "$HOME/pacwork/os-grown.json"
time python3 grow-zeta-apfs-container.py --input "$HOME/mars26-work/ipsw/v17/os.dmg" --output "$HOME/pacwork/os-grown.dmg" --fill-cib --report "$HOME/pacwork/os-grown.json"
cat "$HOME/pacwork/os-grown.json"
