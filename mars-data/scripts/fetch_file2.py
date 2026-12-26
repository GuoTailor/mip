#!/usr/bin/env python3
"""Robust fetch via annsh cat PATH OFFSET base64 lines; requests from len(buf) every time."""
import base64, re, subprocess, sys
RSH = r'E:/hackios/mars26/tools/marsauto/rsh.py'
remote, out_path = sys.argv[1], sys.argv[2]
buf = bytearray()
size = None
stall = 0
for it in range(400):
    r = subprocess.run([sys.executable, RSH, '-', f'cat {remote} {len(buf)}'],
                       capture_output=True, text=True, timeout=120)
    text = r.stdout + r.stderr
    got = 0
    for line in text.splitlines():
        m = re.match(r'^cat (\d+) ([A-Za-z0-9+/=]+)$', line.strip())
        if m:
            at = int(m.group(1))
            data = base64.b64decode(m.group(2))
            if at == len(buf):
                buf += data; got += len(data)
            continue
        m = re.match(r'^cat end (\d+) next (\d+)$', line.strip())
        if m:
            size = int(m.group(1))
    print(f'it{it} buf={len(buf)} size={size}', file=sys.stderr)
    if size is not None and len(buf) >= size:
        break
    if got == 0:
        stall += 1
        if stall > 5:
            if size is not None and len(buf) >= size: break
            print('stalled', file=sys.stderr); sys.exit(3)
    else:
        stall = 0
open(out_path, 'wb').write(bytes(buf))
print(f'wrote {out_path} {len(buf)} bytes')
