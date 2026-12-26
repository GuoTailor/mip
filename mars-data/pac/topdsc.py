import sys, os
sys.path.insert(0, os.path.expanduser('~/pacwork/zeta'))
import zeta_dyld_cache as dc
cache = dc.Cache('/tmp/d94sys/System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64e')
rows = []
total = 0
for address, path in cache.images:
    im = dc.Image(cache, address, path)
    secs = im.instruction_sections()
    n = sum(s['size'] for s in secs)
    total += n
    rows.append((n, path))
rows.sort(reverse=True)
print('images', len(rows), 'total_instr_bytes', total, hex(total))
for n, p in rows[:15]:
    print(n, p)
