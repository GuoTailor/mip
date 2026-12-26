import sys, hashlib
sys.path.insert(0, 'E:/hackios/hakios-xnu-kernel/tools')
sys.path.insert(0, 'E:/hackios/hakios-xnu-kernel/arch/arm64/boot')
import image, identity
kernel, root, out = sys.argv[1], sys.argv[2], sys.argv[3]
extra = sys.argv[4:]
src = 'E:/hackios/mars-data/hakios-port/tmp-troll/run-space3.bin'
ents = image.payload_entries(open(src, 'rb').read())
k = open(kernel, 'rb').read()
r = open(root, 'rb').read()
res = []
for n, b in ents:
    if n == 'kernel':
        b = k
    elif n == 'ramdisk':
        b = r
    elif n == 'cmdline':
        s = b.split(b'\0')[0].decode().replace('wifi_loud=1 ', '')
        if 'identity=' not in s:
            s += ' identity=%016x' % identity.seed_of('mars')
        for x in extra:
            if x.startswith('+'):
                s += ' ' + x[1:]
        b = s.encode() + b'\0'
    res.append((n, b))
data = image.payload_pack(res)
open(out, 'wb').write(data)
print('payload', out, len(data), hashlib.md5(data).hexdigest(), 'root', len(r))
