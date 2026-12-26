import os, sys, struct
needle = struct.pack('<I', int(sys.argv[1], 16))
paths = sys.argv[2:]
def check(p):
    try:
        if not os.path.isfile(p): return
        data = open(p, 'rb').read()
    except OSError:
        return
    i = data.find(needle)
    if i >= 0:
        print('FOUND', p, 'count', data.count(needle), 'first', hex(i), flush=True)
for root in paths:
    if os.path.isfile(root):
        check(root)
    else:
        for d, _, names in os.walk(root):
            for n in names:
                check(os.path.join(d, n))
