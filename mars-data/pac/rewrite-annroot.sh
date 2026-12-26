#!/bin/bash
set -e
ulimit -n 8192
export PATH="$HOME/pacwork/bin:$PATH"
U="$HOME/mars26-work/userland/userland"
rm -rf "$HOME/pacwork/out-annroot" "$HOME/pacwork/out-annroot.json" "$HOME/pacwork/out-annroot.files.json"
cd "$HOME/pacwork/zeta"
python3 rewrite-zeta-userland-tree.py --root "$U/root" --output "$HOME/pacwork/out-annroot" \
  --report "$HOME/pacwork/out-annroot.json" --file-list "$HOME/pacwork/out-annroot.files.json" --jobs 4 || true
python3 - "$HOME/pacwork/out-annroot.json" <<'PY'
import json,sys
d=json.load(open(sys.argv[1]))
print(d['totals'])
for f in d['failures'][:10]: print('FAIL', f)
PY
python3 "$HOME/pacwork/apply_tree.py" "$U/root" "$HOME/pacwork/out-annroot.files.json"
cd "$U"
python3 ../tools/apfs/mkapfs.py -z --plain fw -o root26.apfs annibale=root | tail -1
ls -l root26.apfs
echo ANNROOT_DONE
