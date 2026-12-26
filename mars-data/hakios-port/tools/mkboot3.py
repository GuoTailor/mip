import struct, zlib, gzip, sys, hashlib
sys.path.insert(0, 'E:/hackios/hakios-xnu-kernel/tools')
sys.path.insert(0, 'E:/hackios/hakios-xnu-kernel/arch/arm64/boot')
import image, mkboot
src, loader, out = sys.argv[1:4]
data = open(src, 'rb').read()
ksize, rsize = struct.unpack_from('<II', data, 8)
page = 4096
kernel = data[page:page+ksize]
stream = zlib.decompressobj(16 + zlib.MAX_WBITS)
blob = stream.decompress(kernel)
dtb = stream.unused_data
at = len(blob)
payload = front = None
while True:
    at = blob.rfind(b'XNUP', 0, at)
    if at < 0: raise SystemExit('no payload')
    size = struct.unpack_from('<I', blob, at+4)[0]
    if at+8+size <= len(blob) and len(blob)-(at+8+size) < 16:
        payload = blob[at:at+8+size]; front = blob[:at]; break
ents = image.payload_entries(payload)
l = open(loader, 'rb').read()
res = [(n, l if n == 'loader.efi' else b) for n, b in ents]
newpayload = image.payload_pack(res)
newblob = front + newpayload
newblob += b'\0' * (-len(newblob) % 16)
img = mkboot.boot_image(gzip.compress(newblob, 6, mtime=0) + dtb, 3)
open(out, 'wb').write(img)
print('wrote', out, len(img), hashlib.md5(img).hexdigest(), 'loader', len(l), hashlib.md5(l).hexdigest())
