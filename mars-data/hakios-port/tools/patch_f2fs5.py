import sys, io

root = '/root/f2fsbuild'

# 1. header: add reserved-sectors field after safe_resize
hp = root + '/include/f2fs_fs.h'
s = open(hp).read()
old = "\t/* resize parameters */\n\tint safe_resize;\n"
new = "\t/* resize parameters */\n\tint safe_resize;\n\tu_int64_t hakios_reserved_sectors;\n"
assert old in s and 'hakios_reserved_sectors' not in s
s = s.replace(old, new, 1)
open(hp, 'w').write(s)

# 2. main.c: resize -r option + logging
mp = root + '/fsck/main.c'
s = open(mp).read()

old = '\t} else if (!strcmp("resize.f2fs", prog)) {\n#ifdef WITH_RESIZE\n\t\tconst char *option_string = "d:fst:iV";\n\n\t\tc.func = RESIZE;\n'
new = ('\t} else if (!strcmp("resize.f2fs", prog)) {\n#ifdef WITH_RESIZE\n'
       '\t\tconst char *option_string = "d:fst:r:iV";\n'
       '\t\tint hakios_i;\n'
       '\t\tfprintf(stderr, "hakios v12 resize args argc=%d", argc);\n'
       '\t\tfor (hakios_i = 1; hakios_i < argc; hakios_i++)\n'
       '\t\t\tfprintf(stderr, " [%d]=%s", hakios_i, argv[hakios_i]);\n'
       '\t\tfprintf(stderr, "\\n");\n\n'
       '\t\tc.func = RESIZE;\n')
assert old in s
s = s.replace(old, new, 1)

old = "\t\t\tcase 'i':\n\t\t\t\tc.large_nat_bitmap = 1;\n\t\t\t\tbreak;\n"
new = ("\t\t\tcase 'r':\n"
       "\t\t\t\tif (strncmp(optarg, \"0x\", 2))\n"
       "\t\t\t\t\tret = sscanf(optarg, \"%\"PRIu64\"\", &c.hakios_reserved_sectors);\n"
       "\t\t\t\telse\n"
       "\t\t\t\t\tret = sscanf(optarg, \"%\"PRIx64\"\", &c.hakios_reserved_sectors);\n"
       "\t\t\t\tfprintf(stderr, \"hakios v12 resize -r %s -> %llu\\n\", optarg,\n"
       "\t\t\t\t\t(unsigned long long)c.hakios_reserved_sectors);\n"
       "\t\t\t\tbreak;\n"
       "\t\t\tcase 'i':\n\t\t\t\tc.large_nat_bitmap = 1;\n\t\t\t\tbreak;\n")
assert old in s
s = s.replace(old, new, 1)

old = """static int do_resize(struct f2fs_sb_info *sbi)
{
\tif (!c.target_sectors)
\t\tc.target_sectors = c.total_sectors;

\tif (c.target_sectors > c.total_sectors) {
\t\tASSERT_MSG("Out-of-range Target=0x%"PRIx64" / 0x%"PRIx64"",
\t\t\t\tc.target_sectors, c.total_sectors);
\t\treturn -1;
\t}

\treturn f2fs_resize(sbi);
}"""
new = """static int do_resize(struct f2fs_sb_info *sbi)
{
\tstruct f2fs_super_block *sb = F2FS_RAW_SUPER(sbi);
\tint ret;

\tif (!c.target_sectors)
\t\tc.target_sectors = c.total_sectors;

\t/* MIUI resize.f2fs -r <sectors>: reserve sectors at end of device */
\tif (c.hakios_reserved_sectors) {
\t\tif (c.hakios_reserved_sectors >= c.total_sectors) {
\t\t\tfprintf(stderr, "hakios v12 resize: reserved %llu >= total %llu\\n",
\t\t\t\t(unsigned long long)c.hakios_reserved_sectors,
\t\t\t\t(unsigned long long)c.total_sectors);
\t\t\treturn -1;
\t\t}
\t\tc.target_sectors = c.total_sectors - c.hakios_reserved_sectors;
\t}

\tif (c.target_sectors > c.total_sectors) {
\t\tASSERT_MSG("Out-of-range Target=0x%"PRIx64" / 0x%"PRIx64"",
\t\t\t\tc.target_sectors, c.total_sectors);
\t\treturn -1;
\t}

\t{
\t\tu64 new_blocks = c.target_sectors * c.sector_size >> get_sb(log_blocksize);
\t\tif (new_blocks < get_sb(block_count) && !c.safe_resize) {
\t\t\tfprintf(stderr, "hakios v12 resize: shrink %llu -> %llu blocks, enabling safe_resize\\n",
\t\t\t\t(unsigned long long)get_sb(block_count),
\t\t\t\t(unsigned long long)new_blocks);
\t\t\tc.safe_resize = 1;
\t\t}
\t\tfprintf(stderr, "hakios v12 resize: total=%llu target=%llu reserved=%llu block_count=%llu safe=%d\\n",
\t\t\t(unsigned long long)c.total_sectors,
\t\t\t(unsigned long long)c.target_sectors,
\t\t\t(unsigned long long)c.hakios_reserved_sectors,
\t\t\t(unsigned long long)get_sb(block_count), c.safe_resize);
\t}
\tret = f2fs_resize(sbi);
\tfprintf(stderr, "hakios v12 resize: f2fs_resize ret=%d\\n", ret);
\treturn ret;
}"""
assert old in s
s = s.replace(old, new, 1)
open(mp, 'w').write(s)
print('patched ok')
