import os
Z = os.path.expanduser('~/pacwork/zeta')

for fn in os.listdir(Z):
    if fn.endswith('.py'):
        p = os.path.join(Z, fn)
        d = open(p, 'rb').read()
        if b'\r\n' in d:
            open(p, 'wb').write(d.replace(b'\r\n', b'\n'))

def rd(n): return open(os.path.join(Z, n), 'rb').read().decode()
def wr(n, s): open(os.path.join(Z, n), 'wb').write(s.encode())

def repl(name, old, new, tag):
    s = rd(name)
    if old in s:
        wr(name, s.replace(old, new))
        print('patched', tag)
    else:
        print('skip (already/different)', tag)

# 1) rewrite-zeta-userland.py: keep original CodeDirectory flags/platform, allow missing trust cache entry
repl('rewrite-zeta-userland.py',
"""    flags = directory['flags'] | (CS_RUNTIME if info['filetype'] == 2 else 0)
    struct.pack_into('>I', data, directory['at'] + CD_FLAGS, flags)
    data[directory['at'] + CD_PLATFORM] = PLATFORM_IDENTIFIER
""",
"""    flags = directory['flags']   # k90 miniamfi: keep the original flags unchanged
""", 'userland flags')

repl('rewrite-zeta-userland.py',
"""    attributes = entries.get(bytes.fromhex(report['original_cdhash']))
    require(attributes is not None, 'the original image is not in the supplied Apple trust caches')
""",
"""    attributes = entries.get(bytes.fromhex(report['original_cdhash']))
    if attributes is None:
        attributes = bytes([CS_HASHTYPE_SHA256, 0, 0, 0])   # k90 miniamfi: no trust cache required
""", 'userland trust')

# 2) rewrite-zeta-userland-tree.py
repl('rewrite-zeta-userland-tree.py',
"""        attributes = STATE['entries'].get(bytes.fromhex(report['original_cdhash']))
        rewriter.require(attributes is not None, 'the original image is not in the supplied Apple trust caches')
""",
"""        attributes = STATE['entries'].get(bytes.fromhex(report['original_cdhash']))
        if attributes is None:
            attributes = bytes([2, 0, 0, 0])   # k90 miniamfi: no trust cache required
""", 'tree trust')

# 3) rewrite-zeta-dyld-cache.py
repl('rewrite-zeta-dyld-cache.py',
"""            attributes = trusted.get(bytes.fromhex(original_cdhash))
            if attributes is None:
                raise ValueError(f'{cache_file.path.name}: original cdhash is not in the Apple trust caches')
""",
"""            attributes = trusted.get(bytes.fromhex(original_cdhash)) or bytes([2, 0, 0, 0])
""", 'dsc trust')

repl('rewrite-zeta-dyld-cache.py',
"parser.add_argument('--apple-trust-cache', action='append', required=True, type=Path)",
"parser.add_argument('--apple-trust-cache', action='append', required=False, default=[], type=Path)", 'dsc arg')

for name in ('rewrite-zeta-userland.py', 'rewrite-zeta-userland-tree.py'):
    repl(name,
    "parser.add_argument('--apple-trust-cache', required=True, action='append'",
    "parser.add_argument('--apple-trust-cache', required=False, action='append', default=[]", 'arg ' + name)
print('done')
