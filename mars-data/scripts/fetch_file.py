#!/usr/bin/env python3
"""Fetch a file from the running iOS via annsh 'cat PATH [OFFSET]' base64 chunks.

usage: fetch_file.py REMOTE_PATH OUT_LOCAL_PATH
"""
import base64, re, subprocess, sys

RSH = r'E:/hackios/mars26/tools/marsauto/rsh.py'
remote, out_path = sys.argv[1], sys.argv[2]
buf = bytearray()
off = 0
while True:
    r = subprocess.run([sys.executable, RSH, '-', f'cat {remote} {off}'],
                       capture_output=True, text=True, timeout=120)
    text = r.stdout + r.stderr
    got = 0
    end = None
    for line in text.splitlines():
        m = re.match(r'^cat (\d+) ([A-Za-z0-9+/=]+)$', line.strip())
        if m:
            at = int(m.group(1))
            data = base64.b64decode(m.group(2))
            if at != len(buf):
                print(f'gap/overlap: at={at} len={len(buf)}', file=sys.stderr)
                if at > len(buf):
                    sys.exit(1)
                continue
            buf += data
            got += len(data)
            continue
        m = re.match(r'^cat end (\d+) next (\d+)$', line.strip())
        if m:
            end = (int(m.group(1)), int(m.group(2)))
    if end is None:
        print('no cat end; tail:', text[-400:], file=sys.stderr)
        sys.exit(2)
    size, nxt = end
    off = nxt
    print(f'fetched {len(buf)}/{size}', file=sys.stderr)
    if len(buf) >= size or got == 0 and off >= size:
        break
open(out_path, 'wb').write(bytes(buf))
print(f'wrote {out_path} {len(buf)} bytes')
