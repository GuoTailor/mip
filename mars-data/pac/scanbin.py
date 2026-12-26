import sys, struct, importlib.util
from pathlib import Path
sys.path.insert(0, str(Path.home()/'pacwork/zeta'))
spec = importlib.util.spec_from_file_location('rw', Path.home()/'pacwork/zeta/rewrite-zeta-userland.py')
rw = importlib.util.module_from_spec(spec); spec.loader.exec_module(rw)
for p in sys.argv[1:]:
    try:
        d = Path(p).read_bytes()
        magic, ct, st, ft, ncmds, szcmds = struct.unpack_from('<6I', d)
        if magic != 0xfeedfacf:
            print(p, 'magic', hex(magic)); continue
        print(p, 'ct', hex(ct), 'sub', hex(st), 'ft', ft, 'size', len(d))
        at=32; sig=None
        for _ in range(ncmds):
            cmd, size = struct.unpack_from('<II', d, at)
            if cmd==0x1d: sig=struct.unpack_from('<II', d, at+8)
            at+=size
        if sig:
            o,s = sig
            magic, ln, cnt = struct.unpack_from('>III', d, o)
            slots = dict(struct.unpack_from('>II', d, o+12+8*i) for i in range(cnt))
            print('   sig', hex(magic), ln, cnt, 'slots', {hex(k):v for k,v in slots.items()})
            if 0 in slots:
                cd = o+slots[0]
                cm, cl, ver, flags, ho, io, sp, cs, lim, hs, ht, _, pg = struct.unpack_from('>7I2I4B', d, cd)
                ident = d[cd+io:d.index(b'\0', cd+io)].decode('utf-8','replace')
                print('   CD flags', hex(flags), 'id', ident, 'pagesz', 1<<pg, 'slots', cs, 'limit', hex(lim), 'hashtype', ht, 'hsize', hs, 'sigoff', hex(o), 'sigsz', s)
                if 0x10000 in slots:
                    wm, wl = struct.unpack_from('>II', d, o+slots[0x10000])
                    print('   cms wrapper', hex(wm), wl)
    except Exception as e:
        print(p, 'ERR', type(e).__name__, e)
