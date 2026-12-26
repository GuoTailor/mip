import sys, os
sys.path.insert(0, os.path.expanduser('~/pacwork/zeta'))
import zeta_dyld_cache as dc
cache = dc.Cache('/tmp/d94sys/System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64e')
keys = ('UIKitCore','libswiftCore.dylib','Foundation.framework/Foundation','CoreFoundation','FrontBoard','SpringBoard','BackBoard','GraphicsServices','QuartzCore','Metal.framework/Metal','libobjc','libsystem','libxpc','libdispatch','libdyld','CoreGraphics','IOKit','liblockdown','MobileGestalt','libpm','libignition','libsystem_kernel','libSystem.B')
rows = []
for address, path in cache.images:
    if any(k in path for k in keys) or path.endswith(tuple('/'+k for k in keys)):
        im = dc.Image(cache, address, path)
        n = sum(s['size'] for s in im.instruction_sections())
        rows.append((n, path))
for n, p in sorted(rows, reverse=True)[:60]:
    print('%7.2f MB %s' % (n/1048576.0, p))
