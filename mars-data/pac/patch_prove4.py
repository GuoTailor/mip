import os
p = os.path.expanduser('~/pacwork/zeta/prove-zeta-dyld-cache.py')
s = open(p, 'rb').read().decode()
anchor = "    if args.resume:\n        import numpy as _np\n"
assert anchor in s
if "    pre_results, pre_reached = {}, {}\n    if args.resume:" not in s:
    s = s.replace(anchor, "    pre_results, pre_reached = {}, {}\n" + anchor, 1)
old = "    init(args.cache, ranges, targets, args.work)\n    pre_results, pre_reached = {}, {}\n"
new = "    init(args.cache, ranges, targets, args.work)\n"
assert old in s
s = s.replace(old, new)
open(p, 'wb').write(s.encode())
print('patched prove4')
