#!/usr/bin/env python3
"""Summarize /private/var/db/annibale-draw.txt from AIR41+ ANNIBALE_DRAW_FILE=1."""
import re, struct, sys

NAMES = ["PROG_CONFIG","PROG","PROG_BINNING","PROG_INTERP","PROG_FB_RAST","LRZ","VTXSTATE",
         "VBO","CONST","DRIVER_PARAMS","PRIMITIVE_PARAMS","VS_TEX","HS_TEX","DS_TEX","GS_TEX",
         "FS_TEX","RASTERIZER","ZSA","BLEND","SCISSOR","BLEND_COLOR","SAMPLE_LOCATIONS","SO",
         "VS_BINDLESS","HS_BINDLESS","DS_BINDLESS","GS_BINDLESS","FS_BINDLESS","PRIM_MODE_SYSMEM",
         "PRIM_MODE_GMEM"]

def groups(mask):
    return ",".join(NAMES[i] for i in range(len(NAMES)) if mask & (1 << i)) or "-"

def f32(h):
    return struct.unpack('<f', struct.pack('<I', h))[0]

def main(path, max_draws=200, only=None):
    batches = []
    cur = []
    curseq = None
    last = None
    nd = 0
    for line in open(path, encoding='utf-8', errors='replace'):
        line = line.rstrip('\n')
        if line.startswith('D '):
            m = re.match(r'D (\d+) b(\d+) (\S+) dg ([0-9a-f]+) fbr (\d+) sc (\d+),(\d+)-(\d+),(\d+)', line)
            if not m:
                continue
            n, seq, name, dg, fbr, x0, y0, x1, y1 = m.groups()
            rec = dict(n=int(n), seq=int(seq), name=name, dg=int(dg, 16), fbr=int(fbr),
                       sc=(int(x0), int(y0), int(x1), int(y1)), cbs=[])
            if curseq is not None and rec['seq'] != curseq:
                batches.append((curseq, cur)); cur = []
            curseq = rec['seq']
            cur.append(rec); last = rec
        elif line.startswith(' C') and last is not None:
            m = re.match(r' C(\d+) en(\d+) off(\d+) sz(\d+)(.*)', line)
            if not m:
                continue
            ci, en, off, sz, rest = m.groups()
            toks = rest.split()
            words = []
            for t in toks:
                try:
                    words.append(int(t, 16))
                except ValueError:
                    words.append(t)
            last['cbs'].append(dict(ci=int(ci), en=int(en), off=int(off), sz=int(sz), words=words))
    if cur:
        batches.append((curseq, cur))
    print(f"file {path}: {len(batches)} batches, {sum(len(b[1]) for b in batches)} draws")
    shown = 0
    for seq, draws in batches:
        names = set(d['name'] for d in draws)
        if only and not any(only in n for n in names):
            continue
        print(f"== batch seq {seq}: {len(draws)} draws: {sorted(names)}")
        for d in draws:
            if shown >= max_draws:
                break
            shown += 1
            mark = "*" if 'glass_background' in d['name'] else " "
            cbs = "; ".join(f"c{c['ci']}en{c['en']}off{c['off']}sz{c['sz']}" for c in d['cbs'])
            print(f" {mark}D{d['n']} {d['name'][:44]:44s} sc {d['sc'][0]},{d['sc'][1]}-{d['sc'][2]},{d['sc'][3]} fbr {d['fbr']} dg {{{groups(d['dg'])}}}")
            print(f"      cbs: {cbs}")
            for c in d['cbs']:
                if c['ci'] == 1 and c['words'] and isinstance(c['words'][0], int) and len(c['words']) >= 64:
                    w = c['words']
                    print("      cb1 full: " + " ".join(f"{x:08x}" for x in w[:32]))
                    print("                " + " ".join(f"{x:08x}" for x in w[32:64]))
                    print("      cb1 f32[0:16]: " + " ".join(f"{f32(x):g}" for x in w[:16]))
                    print("      cb1 f32[32:48]: " + " ".join(f"{f32(x):g}" for x in w[32:48]))
            for c in d['cbs']:
                if c['ci'] == 6 and c['words']:
                    print("      cb6: " + " ".join(f"{x:08x}" if isinstance(x, int) else str(x) for x in c['words']))

if __name__ == '__main__':
    only = sys.argv[2] if len(sys.argv) > 2 else None
    main(sys.argv[1], only=only)
