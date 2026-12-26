import os, sys, struct
from collections import Counter
CPU_ARM64 = 0x0100000c
for root in sys.argv[1:]:
    c = Counter(); kinds = Counter(); sigbad = []
    for d, _, names in os.walk(root):
        for n in names:
            p = os.path.join(d, n)
            try:
                st = os.lstat(p)
                if not os.path.isfile(p) or st.st_size < 32: continue
                with open(p, 'rb') as f: head = f.read(16); f.seek(0); data = None
            except OSError:
                continue
            magic, cputype, subtype, filetype = struct.unpack('<4I', head)
            if magic == 0xfeedfacf and cputype == CPU_ARM64:
                base = subtype & 0x00ffffff
                if base == 2 and filetype in (2,6,7,8):
                    c['arm64e_thin'] += 1
                    c[f'ft{filetype}'] += 1
                    c[f'subtype{hex(subtype)}'] += 1
                elif base == 2:
                    c[f'arm64e_ft{filetype}'] += 1
                elif base == 0:
                    c[f'arm64_ft{filetype}'] += 1
                else:
                    c[f'other_sub_{hex(subtype)}_ft{filetype}'] += 1
            elif magic == 0xcafebabe or magic == 0xbebafeca:
                c['fat'] += 1
            elif magic == 0xfeedface:
                c['armv7'] += 1
    print(root, dict(sorted(c.items())))
