#!/usr/bin/env python3
"""Add darwin_var + darwin_nvram to the mars LUN 0 GPT by shrinking userdata (keeps existing darwin).

usage: carve-var.py DIR [--var-gib 32]
DIR holds gpt-head.bin (first 8 blocks of /dev/block/sda) and gpt-tail.bin (last 8 blocks).
Writes gpt-head.new and gpt-tail.new and prints the dd steps.
"""
import argparse, os, struct, sys, uuid, zlib

BS = 4096
APFS_CONTAINER = uuid.UUID('7c3457ef-0000-11aa-aa11-00306543ecac')
NVRAM_TYPE = uuid.UUID('7bf9472d-0d95-5e78-921b-9dcd5f9c61fa')
DISK = 61844480


def crc(b):
    return zlib.crc32(b) & 0xffffffff


def header_of(block):
    assert block[:8] == b'EFI PART', 'no GPT header'
    size = struct.unpack_from('<I', block, 12)[0]
    h = bytearray(block[:size])
    want = struct.unpack_from('<I', h, 16)[0]
    struct.pack_into('<I', h, 16, 0)
    return {'size': size, 'crc_right': crc(bytes(h)) == want,
            'my': struct.unpack_from('<Q', block, 24)[0],
            'alt': struct.unpack_from('<Q', block, 32)[0],
            'first': struct.unpack_from('<Q', block, 40)[0],
            'last': struct.unpack_from('<Q', block, 48)[0],
            'elba': struct.unpack_from('<Q', block, 72)[0],
            'cnt': struct.unpack_from('<I', block, 80)[0],
            'esz': struct.unpack_from('<I', block, 84)[0],
            'ecrc': struct.unpack_from('<I', block, 88)[0]}


def seal(block, entries):
    b = bytearray(block)
    h = header_of(b)
    struct.pack_into('<I', b, 88, crc(entries))
    struct.pack_into('<I', b, 16, 0)
    struct.pack_into('<I', b, 16, crc(bytes(b[:h['size']])))
    return bytes(b)


def table_of(blob, h, base):
    at = (h['elba'] - base) * BS
    raw = blob[at:at + h['cnt'] * h['esz']]
    assert len(raw) == h['cnt'] * h['esz'], 'table truncated'
    return raw


def entries_of(raw, h):
    out = []
    for i in range(h['cnt']):
        e = raw[i * h['esz']:(i + 1) * h['esz']]
        out.append((uuid.UUID(bytes_le=e[:16]), struct.unpack_from('<Q', e, 32)[0],
                    struct.unpack_from('<Q', e, 40)[0], struct.unpack_from('<Q', e, 48)[0],
                    e[56:128].decode('utf-16le').split('\0', 1)[0]))
    return out


def new_entry(es, type_guid, first, last, name):
    e = bytearray(es)
    e[:16] = type_guid.bytes_le
    e[16:32] = uuid.uuid4().bytes_le
    struct.pack_into('<QQQ', e, 32, first, last, 0)
    e[56:56 + 2 * len(name)] = name.encode('utf-16le')
    return bytes(e)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('dir')
    ap.add_argument('--var-gib', type=int, default=32)
    ap.add_argument('--disk-blocks', type=int, default=DISK)
    a = ap.parse_args()
    head = open(os.path.join(a.dir, 'gpt-head.bin'), 'rb').read()
    tail = open(os.path.join(a.dir, 'gpt-tail.bin'), 'rb').read()
    ph, bh = header_of(head[BS:2 * BS]), header_of(tail[7 * BS:8 * BS])
    assert ph['crc_right'] and bh['crc_right'], 'header crc wrong'
    assert ph['my'] == 1 and ph['alt'] == a.disk_blocks - 1
    assert bh['my'] == a.disk_blocks - 1 and bh['alt'] == 1
    praw = table_of(head, ph, 0)
    braw = table_of(tail, bh, a.disk_blocks - 8)
    assert crc(praw) == ph['ecrc'] and crc(braw) == bh['ecrc'], 'table crc wrong'
    pe, be = entries_of(praw, ph), entries_of(braw, bh)
    assert len(pe) == len(be)
    used = [i for i, e in enumerate(pe) if e[0].int != 0]
    byname = {e[4]: i for i, e in enumerate(pe) if e[0].int != 0}
    assert 'darwin' in byname and 'darwin_var' not in byname and 'darwin_nvram' not in byname
    u = byname['userdata']
    ufirst, ulast = pe[u][1], pe[u][2]
    var_blocks = a.var_gib * 2**30 // BS
    nvram_blocks = 32 * 2**20 // BS
    carve = var_blocks + nvram_blocks
    assert ulast - carve > ufirst
    new_ulast = ulast - carve
    var_first, var_last = new_ulast + 1, new_ulast + var_blocks
    nv_first, nv_last = var_last + 1, ulast
    assert nv_first == var_last + 1 and nv_last == ulast and nv_last - nv_first + 1 == nvram_blocks
    free = [i for i in range(ph['cnt']) if pe[i][0].int == 0 and i > max(used)][:2]
    assert len(free) == 2
    print(f'userdata {ufirst}..{ulast} -> ..{new_ulast} ({(new_ulast - ufirst + 1) * BS / 2**30:.2f} GiB)')
    print(f'darwin_var {var_first}..{var_last} ({(var_last - var_first + 1) * BS / 2**30:.2f} GiB) slot {free[0]}')
    print(f'darwin_nvram {nv_first}..{nv_last} ({(nv_last - nv_first + 1) * BS / 2**30:.2f} GiB) slot {free[1]}')
    es = ph['esz']
    var_e = new_entry(es, APFS_CONTAINER, var_first, var_last, 'darwin_var')
    nv_e = new_entry(es, NVRAM_TYPE, nv_first, nv_last, 'darwin_nvram')
    tables = []
    for raw in (praw, braw):
        t = bytearray(raw)
        struct.pack_into('<Q', t, u * es + 40, new_ulast)
        t[free[0] * es:(free[0] + 1) * es] = var_e
        t[free[1] * es:(free[1] + 1) * es] = nv_e
        tables.append(bytes(t))
    # seal
    new_head = bytearray(head)
    ph_off = (ph['elba'] - 0) * BS
    new_head[ph_off:ph_off + len(tables[0])] = tables[0]
    new_head[BS:2 * BS] = seal(head[BS:2 * BS], tables[0])
    new_tail = bytearray(tail)
    bh_off = (bh['elba'] - (a.disk_blocks - 8)) * BS
    new_tail[bh_off:bh_off + len(tables[1])] = tables[1]
    new_tail[7 * BS:8 * BS] = seal(tail[7 * BS:8 * BS], tables[1])
    new_head, new_tail = bytes(new_head), bytes(new_tail)
    # verify
    nph, nbh = header_of(new_head[BS:2 * BS]), header_of(new_tail[7 * BS:8 * BS])
    np_raw = table_of(new_head, nph, 0)
    nb_raw = table_of(new_tail, nbh, a.disk_blocks - 8)
    assert nph['crc_right'] and nbh['crc_right']
    assert crc(np_raw) == nph['ecrc'] and crc(nb_raw) == nbh['ecrc']
    npe, nbe = entries_of(np_raw, nph), entries_of(nb_raw, nbh)
    changed_p = {i for i in range(len(pe)) if pe[i] != npe[i]}
    changed_b = {i for i in range(len(be)) if be[i] != nbe[i]}
    assert changed_p == {u, free[0], free[1]} and changed_b == {u, free[0], free[1]}, (changed_p, changed_b)
    for i in (free[0], free[1]):
        assert npe[i][1:4] == nbe[i][1:4] and npe[i][4] == nbe[i][4]
    open(os.path.join(a.dir, 'gpt-head.new'), 'wb').write(new_head)
    open(os.path.join(a.dir, 'gpt-tail.new'), 'wb').write(new_tail)
    print('wrote gpt-head.new gpt-tail.new; verified')
    tail_changed = [i for i in range(8) if tail[i * BS:(i + 1) * BS] != new_tail[i * BS:(i + 1) * BS]]
    print('primary blocks to write: LBA 1..%d (skip=1 seek=1 count=%d)' % (ph['elba'] + len(tables[0]) // BS - 1,
          ph['elba'] + len(tables[0]) // BS - 1))
    print('backup blocks in tail changed:', tail_changed,
          '=> dd if=gpt-tail.new of=/dev/block/sda bs=4096 skip=%d seek=%d count=%d conv=notrunc,fsync' % (
              tail_changed[0], a.disk_blocks - 8 + tail_changed[0], tail_changed[-1] - tail_changed[0] + 1))


if __name__ == '__main__':
    main()
