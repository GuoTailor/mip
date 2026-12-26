#!/bin/bash
cd "$HOME/wbuild/ios26/rootfs" && find . -type f | sort > /tmp/wsl_rootfs.files
python3 - <<'PY'
mac=set(l.strip() for l in open('/mnt/e/hackios/mars-data/mac_rootfs.files'))
wsl=set(l.strip() for l in open('/tmp/wsl_rootfs.files'))
onlymac=sorted(mac-wsl); onlywsl=sorted(wsl-mac)
print('mac',len(mac),'wsl',len(wsl),'onlymac',len(onlymac),'onlywsl',len(onlywsl))
from collections import Counter
for side,items in (('onlymac',onlymac),('onlywsl',onlywsl)):
    c=Counter('/'.join(x.split('/')[:5]) for x in items)
    print(side, c.most_common(15))
    print(side,'sample', items[:15])
PY
