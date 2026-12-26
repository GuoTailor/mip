root = '/root/f2fsbuild'

# defrag.c logging
p = root + '/fsck/defrag.c'
s = open(p).read()
old = """\t/* read from */
\tret = dev_read_block(raw, from);
\tASSERT(ret >= 0);

\t/* write to */
\tret = dev_write_block(raw, to);
\tASSERT(ret >= 0);
"""
new = """\t/* read from */
\tret = dev_read_block(raw, from);
\tif (ret < 0)
\t\tfprintf(stderr, "hakios v12 migrate: read fail from=%llu to=%llu ret=%d errno=%d\\n",
\t\t\t(unsigned long long)from, (unsigned long long)to, ret, errno);
\tASSERT(ret >= 0);

\t/* write to */
\tret = dev_write_block(raw, to);
\tif (ret < 0)
\t\tfprintf(stderr, "hakios v12 migrate: write fail from=%llu to=%llu ret=%d errno=%d\\n",
\t\t\t(unsigned long long)from, (unsigned long long)to, ret, errno);
\tASSERT(ret >= 0);
"""
assert old in s
s = s.replace(old, new, 1)

old = """\t/* flush NAT/SIT journal entries */
\tflush_journal_entries(sbi);

\tfor (idx = from; idx < from + len; idx++) {
\t\tu64 target = to;

\t\tse = get_seg_entry(sbi, GET_SEGNO(sbi, idx));
\t\toffset = OFFSET_IN_SEG(sbi, idx);

\t\tif (!f2fs_test_bit(offset, (const char *)se->cur_valid_map))
\t\t\tcontinue;

\t\tif (find_next_free_block(sbi, &target, left, se->type, false)) {
\t\t\tMSG(0, "Not enough space to migrate blocks");
\t\t\treturn -1;
\t\t}
"""
new = """\tint hakios_cnt = 0;

\t/* flush NAT/SIT journal entries */
\tflush_journal_entries(sbi);

\tfor (idx = from; idx < from + len; idx++) {
\t\tu64 target = to;

\t\tse = get_seg_entry(sbi, GET_SEGNO(sbi, idx));
\t\toffset = OFFSET_IN_SEG(sbi, idx);

\t\tif (!f2fs_test_bit(offset, (const char *)se->cur_valid_map))
\t\t\tcontinue;

\t\tif (hakios_cnt < 8)
\t\t\tfprintf(stderr, "hakios v12 defrag: tail valid idx=%llu seg=%llu off=%llu type=%d target0=%llu\\n",
\t\t\t\t(unsigned long long)idx, (unsigned long long)GET_SEGNO(sbi, idx),
\t\t\t\t(unsigned long long)offset, se->type, (unsigned long long)target);
\t\thakios_cnt++;

\t\tif (find_next_free_block(sbi, &target, left, se->type, false)) {
\t\t\tMSG(0, "Not enough space to migrate blocks");
\t\t\treturn -1;
\t\t}
\t\tif (hakios_cnt <= 8)
\t\t\tfprintf(stderr, "hakios v12 defrag: migrated target=%llu\\n", (unsigned long long)target);
"""
assert old in s
s = s.replace(old, new, 1)

old = """\t/* update curseg info; can update sit->types */
\tmove_curseg_info(sbi, to, left);
"""
new = """\tfprintf(stderr, "hakios v12 defrag: total tail valid blocks=%d\\n", hakios_cnt);
\t/* update curseg info; can update sit->types */
\tmove_curseg_info(sbi, to, left);
"""
assert old in s
s = s.replace(old, new, 1)
open(p, 'w').write(s)

# resize.c logging in shrink
p = root + '/fsck/resize.c'
s = open(p).read()
old = """\ttmp_end_blkaddr = new_end_blkaddr + offset;
\terr = f2fs_defragment(sbi, tmp_end_blkaddr,
"""
new = """\ttmp_end_blkaddr = new_end_blkaddr + offset;
\tfprintf(stderr, "hakios v12 shrink: old_main=%llu new_main=%llu off=%llu old_end=%llu new_end=%llu tmp_end=%llu old_block_count=%llu new_block_count=%llu new_seg_main=%u\\n",
\t\t(unsigned long long)old_main_blkaddr, (unsigned long long)new_main_blkaddr,
\t\t(unsigned long long)offset, (unsigned long long)old_end_blkaddr,
\t\t(unsigned long long)new_end_blkaddr, (unsigned long long)tmp_end_blkaddr,
\t\t(unsigned long long)get_sb(block_count), (unsigned long long)get_newsb(block_count),
\t\tget_newsb(segment_count_main));
\terr = f2fs_defragment(sbi, tmp_end_blkaddr,
"""
assert old in s
s = s.replace(old, new, 1)
open(p, 'w').write(s)
print('patched ok')
