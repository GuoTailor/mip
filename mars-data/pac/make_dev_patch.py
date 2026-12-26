import gzip, os, struct, sys
gz_path, blocks_path, script_path = sys.argv[1], sys.argv[2], sys.argv[3]
DARWIN_BASE_MB = 55552768 // 256  # 217003
f = gzip.open(gz_path, 'rb')
magic = f.read(8)
assert magic == b'APDLT1\0\0'
osize, nsize = struct.unpack('<QQ', f.read(16))
runs = []
blocks_written = 0
cur = None  # [img_mb, src_mb, count]
with open(blocks_path, 'wb') as out:
    while True:
        hdr = f.read(12)
        if len(hdr) < 12:
            break
        off, length = struct.unpack('<QI', hdr)
        if off == 0xffffffffffffffff:
            break
        data = f.read(length)
        assert len(data) == length and off % 1048576 == 0 and length == 1048576, (off, length)
        out.write(data)
        img_mb = off // 1048576
        if cur is not None and img_mb == cur[0] + cur[2]:
            cur[2] += 1
        else:
            if cur is not None:
                runs.append(cur)
            cur = [img_mb, blocks_written, 1]
        blocks_written += 1
if cur is not None:
    runs.append(cur)
lines = ['#!/system/bin/sh', 'set -e']
for img_mb, src_mb, count in runs:
    dst = DARWIN_BASE_MB + img_mb
    lines.append('dd if=/data/local/tmp/os-patch.blocks of=/dev/block/sda bs=1048576 skip=%d seek=%d count=%d conv=notrunc 2>/dev/null' % (src_mb, dst, count))
lines += ['sync', 'echo PATCH_APPLIED %d' % blocks_written]
open(script_path, 'w', newline='\n').write('\n'.join(lines) + '\n')
print('records', blocks_written, 'runs', len(runs), 'blocks bytes', blocks_written * 1048576, 'osize', osize, 'nsize', nsize)
