import os
p = os.path.expanduser('~/pacwork/zeta/prove-zeta-dyld-cache.py')
s = open(p, 'rb').read().decode()
if '--max-instr-bytes' not in s:
    old = "    parser.add_argument('--only', action='append', help='prove only images whose path ends with this')\n"
    new = old + "    parser.add_argument('--max-instr-bytes', type=int, default=0, help='skip images with more instruction bytes')\n"
    assert old in s
    s = s.replace(old, new)
    old2 = "    if args.only:\n        order = [i for i in order if any(images[i].path.endswith(o) for o in args.only)]\n"
    new2 = old2 + """    if args.max_instr_bytes:
        size_of = {i: sum(s['size'] for s in images[i].sections if s['flags'] & dc.INSTRUCTIONS) for i in order}
        before = len(order)
        order = [i for i in order if size_of[i] <= args.max_instr_bytes]
        print(f'max-instr-bytes: proving {len(order)} of {before} images', file=sys.stderr, flush=True)
"""
    assert old2 in s
    s = s.replace(old2, new2)
    open(p, 'wb').write(s.encode())
    print('patched prove')
else:
    print('already patched')
