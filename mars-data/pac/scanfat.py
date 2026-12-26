import os, struct, sys
for root in sys.argv[1:]:
    for d, _, ns in os.walk(root):
        for n in ns:
            p = os.path.join(d, n)
            try:
                if not os.path.isfile(p) or os.path.islink(p): continue
                h = open(p, 'rb').read(16)
            except OSError:
                continue
            if len(h) < 8: continue
            m, ct = struct.unpack('<II', h[:8])
            if m in (0xcafebabe, 0xbebafeca):
                print('FAT', p, h.hex())
            elif m == 0xfeedfacf and ct == 0x0100000c:
                st = struct.unpack('<I', h[8:12])[0] & 0xffffff
                if st == 2:
                    print('ARM64E', p)
