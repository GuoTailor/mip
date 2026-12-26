import struct, sys, os
old_p, patch_p, out_p = sys.argv[1:4]
BS = 4096
with open(patch_p, 'rb') as p:
    magic = p.read(4)
    assert magic == b'HP1\0', magic
    nblocks, _ = struct.unpack('<QQ', p.read(16))
    # stream old into out shifted by 2 blocks
    oldsize = os.path.getsize(old_p)
    assert oldsize // BS + 2 == nblocks, (oldsize//BS+2, nblocks)
    lits = []
    with open(old_p, 'rb') as o, open(out_p, 'wb') as out:
        out.write(b'\0' * (2 * BS))
        while True:
            chunk = o.read(1 << 20)
            if not chunk: break
            out.write(chunk)
        out.truncate(nblocks * BS)
        n = 0
        while True:
            rec = p.read(4)
            if len(rec) < 4: break
            idx, = struct.unpack('<I', rec)
            blk = p.read(BS)
            assert len(blk) == BS
            out.seek(idx * BS)
            out.write(blk)
            n += 1
    print('literals', n, 'blocks', nblocks, 'size', os.path.getsize(out_p), flush=True)
