p = '/root/f2fsbuild/fsck/main.c'
s = open(p).read()

old = 'static void hakios_log(const char *fmt, ...)\n{'
if old not in s:
    raise SystemExit('hakios_log missing')

marker = '''static void hakios_mark(const char *msg)
{
	int fd;
	size_t len = strlen(msg);
	const char *files[] = {
		"/metadata/hakios_fsck12.log",
		"/cache/hakios_fsck12.log",
	};
	unsigned fi;
	for (fi = 0; fi < sizeof(files) / sizeof(files[0]); fi++) {
		fd = open(files[fi], O_WRONLY | O_CREAT | O_APPEND, 0644);
		if (fd >= 0) {
			ssize_t r = write(fd, msg, len);
			(void)r;
			close(fd);
		}
	}
	fd = open("/dev/block/bootdevice/by-name/logdump", O_WRONLY);
	if (fd >= 0) {
		ssize_t r = pwrite(fd, msg, len, 0);
		(void)r;
		close(fd);
	}
	fd = open("/dev/block/bootdevice/by-name/misc", O_WRONLY);
	if (fd >= 0) {
		ssize_t r = pwrite(fd, msg, len, 0x1000);
		(void)r;
		close(fd);
	}
	fd = open("/dev/kmsg", O_WRONLY);
	if (fd >= 0) {
		ssize_t r = write(fd, msg, len);
		(void)r;
		close(fd);
	}
}

'''
s = s.replace(old, marker + old, 1)

anchor = '\tf2fs_init_configuration();\n'
if anchor not in s:
    raise SystemExit('init anchor missing')
s = s.replace(anchor, '\thakios_mark("HAKIOS12_FSCK_EXEC\\n");\n' + anchor, 1)

anchor2 = 'quick_err:\n\tf2fs_release_sparse_resource();\n'
if anchor2 not in s:
    raise SystemExit('quick_err anchor missing')
s = s.replace(anchor2, 'quick_err:\n\thakios_mark("HAKIOS12_FSCK_QUICKERR\\n");\n\tf2fs_release_sparse_resource();\n', 1)

anchor3 = '\thakios_log("hakios v11 fsck done ret=%d bug_on=%d fix_on=%d force=%d\\n", ret, c.bug_on, c.fix_on, c.force);\n'
if anchor3 not in s:
    raise SystemExit('done anchor missing')
s = s.replace(anchor3, anchor3 + '\thakios_mark("HAKIOS12_FSCK_DONE\\n");\n', 1)

open(p, 'w').write(s)
print('patched4')
