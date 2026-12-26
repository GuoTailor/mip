import sys, os
sys.path.insert(0, os.path.expanduser('~/pacwork/zeta'))
import zeta_dyld_cache as dc
cache = dc.Cache(os.path.expanduser('~/pacwork/cache-out2/dyld_shared_cache_arm64e'))
target = int(sys.argv[1], 16)
for address, path in cache.images:
    im = dc.Image(cache, address, path)
    secs = im.instruction_sections()
    for s in secs:
        if s['addr'] <= target < s['addr'] + s['size']:
            print('MATCH', path, 'base', hex(address), 'section', s['name'], hex(s['addr']), hex(s['size']), 'off', hex(target - s['addr']))
    if 'ANECompiler' in path:
        print('ANE image base', hex(address), 'segs', [(s['name'], hex(s['vmaddr']), hex(s['size'])) for s in im.segments[:4]])
