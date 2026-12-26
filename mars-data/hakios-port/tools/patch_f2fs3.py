p = '/root/f2fsbuild/fsck/main.c'
s = open(p).read()

helper = '''
static void hakios_log(const char *fmt, ...)
{
	char buf[512];
	int n;
	va_list ap;
	int fd;

	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	if (n <= 0)
		return;
	if (n > (int)sizeof(buf))
		n = sizeof(buf);
	fd = open("/metadata/hakios_fsck11.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
	if (fd < 0)
		fd = open("/cache/hakios_fsck11.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
	if (fd >= 0) {
		ssize_t r = write(fd, buf, (size_t)n);
		(void)r;
		close(fd);
	}
	{
		ssize_t r = write(2, buf, (size_t)n);
		(void)r;
	}
}
'''

anchor = 'int main(int argc, char **argv)\n{'
if anchor not in s:
    raise SystemExit('main anchor missing')
s = s.replace(anchor, helper + '\n' + anchor, 1)

old = '\tf2fs_parse_options(argc, argv);\n'
if old not in s:
    raise SystemExit('parse anchor missing')
logcall = '''	f2fs_parse_options(argc, argv);
	{
		int hi;
		hakios_log("hakios v11 fsck start pid=%d argc=%d", getpid(), argc);
		for (hi = 0; hi < argc && hi < 8; hi++)
			hakios_log(" argv[%d]=%s", hi, argv[hi]);
		hakios_log("\\n");
	}
'''
s = s.replace(old, logcall, 1)

old2 = '\tif (!c.show_file_map)\n\t\tprintf("\\nDone: %lf secs\\n", (get_boottime_ns() - start) / 1000000000.0);\n\treturn ret;\n'
if old2 not in s:
    raise SystemExit('end anchor missing')
new2 = ('\tif (!c.show_file_map)\n\t\tprintf("\\nDone: %lf secs\\n", (get_boottime_ns() - start) / 1000000000.0);\n'
        '\thakios_log("hakios v11 fsck done ret=%d bug_on=%d fix_on=%d force=%d\\n", ret, c.bug_on, c.fix_on, c.force);\n'
        '\treturn ret;\n')
s = s.replace(old2, new2, 1)

old3 = 'quick_err:\n\tf2fs_release_sparse_resource();\n\treturn ret;\n}'
if old3 not in s:
    raise SystemExit('err anchor missing')
new3 = ('quick_err:\n\tf2fs_release_sparse_resource();\n'
        '\thakios_log("hakios v11 fsck quick_err ret=%d\\n", ret);\n\treturn ret;\n}')
s = s.replace(old3, new3, 1)

if '#include <stdarg.h>' not in s:
    s = s.replace('#include <getopt.h>\n', '#include <getopt.h>\n#include <stdarg.h>\n', 1)

open(p, 'w').write(s)
print('patched3')
