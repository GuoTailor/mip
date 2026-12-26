#!/bin/bash
set -e
IOS="$HOME/wbuild/ios26"
MD=/mnt/e/hackios/mars-data
cp "$MD/dyld_shared_cache_arm64e.31" "$IOS/dyld-strip/dyld_shared_cache_arm64e.31"
chmod +x "$IOS/dyld-strip/dyld_shared_cache_arm64e.31"
mkdir -p "$IOS/rootfs/private/preboot"
tar xzf "$MD/wsl_inputs.tar.gz" -C "$IOS" obj jobs26
tar xzf "$MD/wsl_inputs.tar.gz" -C "$IOS/rootfs" private/preboot/Cryptexes/ExclaveOS
md5sum "$IOS/dyld-strip/dyld_shared_cache_arm64e.31"
ls -la "$IOS/obj/stage0" "$IOS/jobs26" | head -5
ls "$IOS/rootfs/private/preboot/Cryptexes/ExclaveOS/System/ExclaveKit/System/Library/PrivateFrameworks/SILManagerAssets.framework" | wc -l
# check every dyld-strip hash against the Mac's manifest
(cd "$IOS/dyld-strip" && md5sum * | sort -k2) > /tmp/wsl_strip2.md5
python3 - <<'PY'
mac={}
for l in open('/mnt/e/hackios/mars-data/mac_strip.md5'):
    h,n=l.strip().split(' ',1); mac[n]=h
bad=0; n=0
for l in open('/tmp/wsl_strip2.md5'):
    p=l.strip().split(None,1); h=p[0]; name=p[1].lstrip(' *'); n+=1
    if mac.get(name)!=h:
        bad+=1; print('DIFF', name, h, mac.get(name))
print('checked', n, 'bad', bad)
PY
