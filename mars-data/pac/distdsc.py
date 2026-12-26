import sys, os
from collections import Counter
sys.path.insert(0, os.path.expanduser('~/pacwork/zeta'))
import zeta_dyld_cache as dc
cache = dc.Cache('/tmp/d94sys/System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64e')
buckets = [(0,1<<20),(1<<20,4<<20),(4<<20,8<<20),(8<<20,16<<20),(16<<20,1<<62)]
cnt = Counter(); byt = Counter(); big = []
for address, path in cache.images:
    im = dc.Image(cache, address, path)
    n = sum(s['size'] for s in im.instruction_sections())
    for lo,hi in buckets:
        if lo <= n < hi:
            cnt[(lo,hi)] += 1; byt[(lo,hi)] += n; break
    if n >= 8<<20:
        big.append((n, path))
for b in buckets:
    print('%8d-%8d MB: %4d images, %8.1f MB' % (b[0]>>20, b[1]>>20, cnt[b], byt[b]/1048576.0))
print('big(>=8MB) count', len(big), 'bytes', sum(n for n,_ in big)/1048576.0)
for n,p in sorted(big, reverse=True):
    print('%6.1f MB %s' % (n/1048576.0, p))
