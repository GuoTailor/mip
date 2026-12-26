import os
p = os.path.expanduser('~/pacwork/zeta/prove-zeta-dyld-cache.py')
s = open(p, 'rb').read().decode()
if '--min-instr-bytes' not in s:
    old = "    parser.add_argument('--max-instr-bytes', type=int, default=0, help='skip images with more instruction bytes')\n"
    new = old + "    parser.add_argument('--min-instr-bytes', type=int, default=0, help='prove only images with at least this many instruction bytes')\n"
    assert old in s
    s = s.replace(old, new)
    old2 = "    if args.max_instr_bytes:\n        size_of = {i: sum(s['size'] for s in images[i].sections if s['flags'] & dc.INSTRUCTIONS) for i in order}\n        before = len(order)\n        order = [i for i in order if size_of[i] <= args.max_instr_bytes]\n        print(f'max-instr-bytes: proving {len(order)} of {before} images', file=sys.stderr, flush=True)\n"
    new2 = """    if args.max_instr_bytes or args.min_instr_bytes:
        size_of = {i: sum(s['size'] for s in images[i].sections if s['flags'] & dc.INSTRUCTIONS) for i in order}
        before = len(order)
        if args.max_instr_bytes:
            order = [i for i in order if size_of[i] <= args.max_instr_bytes]
        if args.min_instr_bytes:
            order = [i for i in order if size_of[i] >= args.min_instr_bytes]
        print(f'bytes filter: proving {len(order)} of {before} images', file=sys.stderr, flush=True)
"""
    assert old2 in s
    s = s.replace(old2, new2)
    open(p, 'wb').write(s.encode())
    print('patched min-instr')
else:
    print('already')
