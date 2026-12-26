import sys, hashlib
sys.path.insert(0, 'E:/hackios/hakios-xnu-kernel/tools')
import image
base, kernel, root, out = sys.argv[1:5]
extra = sys.argv[5:]
ents = image.payload_entries(open(base, 'rb').read())
k = open(kernel, 'rb').read()
r = b'' if root == '-' else open(root, 'rb').read()
res = []
for n, b in ents:
    if n == 'kernel':
        b = k
    elif n == 'ramdisk' and root != '-':
        b = r
    elif n == 'cmdline':
        s = b.split(b'\0')[0].decode()
        if 'cpumask=0xf' in s:
            s = s.replace('cpumask=0xf', 'cpus=7')
        if 'adreno_speed=9' in s:
            s = s.replace('adreno_speed=9', 'adreno_speed=10')
        for x in extra:
            if x.startswith('@'):
                a, b = x[1:].split('|', 1)
                s = s.replace(a, b)
            else:
                s += ' ' + x
        b = s.encode() + b'\0'
    res.append((n, b))
data = image.payload_pack(res)
open(out, 'wb').write(data)
print('payload', out, len(data), hashlib.md5(data).hexdigest())
