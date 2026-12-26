import os
p = os.path.expanduser('~/pacwork/zeta/prove-zeta-dyld-cache.py')
s = open(p, 'rb').read().decode()
if '--resume' not in s:
    old = "    parser.add_argument('--min-instr-bytes', type=int, default=0, help='prove only images with at least this many instruction bytes')\n"
    new = old + "    parser.add_argument('--resume', action='store_true', help='skip images whose result npz already exists in --work')\n"
    assert old in s; s = s.replace(old, new)

    old = "    init(args.cache, ranges, targets, args.work)\n"
    new = "    init(args.cache, ranges, targets, args.work)\n    pre_results, pre_reached = {}, {}\n"
    assert old in s; s = s.replace(old, new)

    old = "    if args.only:\n        order = [i for i in order if any(images[i].path.endswith(o) for o in args.only)]\n"
    new = old + """    if args.resume:
        import numpy as _np
        kept = []
        for i in order:
            f = args.work / (result_name(images[i].path) + '.npz')
            if f.exists():
                try:
                    z = _np.load(f)
                    edits = z['edits']
                    pre_results[i] = dict(result_file=f.name, edit_count=int(edits.shape[0]),
                        unproven_count=int(z['unproven'].shape[0]) if 'unproven' in z.files else 0,
                        unlowerable=[], edits_by_evidence={}, reproven_with_calls=False, seconds=0)
                    pre_reached[i] = [int(t) for t in (z['reached'] if 'reached' in z.files else [])]
                    continue
                except Exception:
                    pass
            kept.append(i)
        print(f'resume: {len(kept)} of {len(order)} images remain', file=sys.stderr, flush=True)
        order = kept
"""
    assert old in s; s = s.replace(old, new)

    old = "    results, reached = run([(i, ()) for i in order], 'own roots')\n"
    new = old + "    results.update(pre_results)\n    reached.update(pre_reached)\n"
    assert old in s; s = s.replace(old, new)
    open(p, 'wb').write(s.encode())
    print('patched resume')
else:
    print('already')
