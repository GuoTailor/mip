import sys, os
sys.path.insert(0, os.path.expanduser('~/pacwork/zeta'))
import zeta_dyld_cache as dc
cache = dc.Cache(os.path.expanduser('~/pacwork/cache-out/dyld_shared_cache_arm64e'))
addrs = sorted(int(x, 16) for x in sys.argv[1:])
for a in addrs:
    try:
        idx, off, room = cache.locate(a)
        print('%#x -> %s offset %#x room %#x' % (a, cache.files[idx].path.name, off, room))
    except Exception as e:
        print('%#x -> not in cache: %s' % (a, e))
# find image whose instruction section covers each address
for a in addrs:
    found = None
    for address, path in cache.images:
        im = dc.Image(cache, address, path)
        for s in im.instruction_sections():
            if s['addr'] <= a < s['addr'] + s['size']:
                found = (path, s['name'], a - s['addr']); break
        if found: break
    print('%#x image: %s' % (a, found))
