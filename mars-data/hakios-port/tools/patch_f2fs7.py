p = '/root/f2fsbuild/fsck/fsck.c'
s = open(p).read()
old = """\t/* fix global metadata */
\tif (force || (c.fix_on && f2fs_dev_is_writable())) {
\t\tstruct f2fs_checkpoint *cp = F2FS_CKPT(sbi);

\t\tif (force || c.bug_on || c.bug_nat_bits || c.quota_fixed) {
"""
new = """\t/* fix global metadata */
\tif (force || (c.fix_on && f2fs_dev_is_writable())) {
\t\tstruct f2fs_checkpoint *cp = F2FS_CKPT(sbi);

\t\tif (force || c.bug_on || c.bug_nat_bits || c.quota_fixed ||
\t\t\t\t\t\t(c.fix_on && c.force)) {
\t\t\tfprintf(stderr, "hakios v12 fsck: fix global metadata force=%d bug=%d nat_bits=%d quota=%d\\n",
\t\t\t\tforce, c.bug_on, c.bug_nat_bits, c.quota_fixed);
"""
assert old in s
s = s.replace(old, new, 1)
open(p, 'w').write(s)
print('patched ok')
