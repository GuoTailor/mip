import sys, os, struct
sys.path.insert(0, os.path.expanduser('~/pacwork/zeta'))
import zeta_dyld_cache as dc
new = dc.Cache(os.path.expanduser('~/pacwork/cache-out/dyld_shared_cache_arm64e'))
for a in [int(x,16) for x in sys.argv[1:]]:
    i2,o2,_ = new.locate(a)
    wn = struct.unpack_from('<I', new.files[i2].data, o2)[0]
    print(hex(a), 'word', hex(wn), 'file', new.files[i2].path.name, 'offset', hex(o2))
