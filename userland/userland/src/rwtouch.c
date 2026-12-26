/*
 * rwtouch: replay touches through /dev/hakios-touch (see board/input.h).
 *
 * usage: rwtouch STEP...
 *   wait SECONDS                 pause
 *   tap X Y                      a short touch
 *   swipe X0 Y0 X1 Y1 [MS]       drag from one point to the other in MS milliseconds (default 300)
 *   pinch CX CY D0 D1 [MS]       two fingers at CX-D0/CX+D0, CY spread to CX-D1/CX+D1, CY in MS ms (default 300)
 *   drag X0 Y0 X1 Y1 MS HOLD [GRAB]
 *                                the same, then stay at the end HOLD milliseconds before letting go
 *                                (what is dragged is held where it was taken, neither flung nor sprung back);
 *                                GRAB milliseconds of staying still first, for what has to be picked up
 *                                before it will move -- an icon of the home screen wants about 700
 *   flick X0 Y0 X1 Y1 MS         as a finger flicks: from rest, faster and faster (the way t squared grows), and
 *                                let go on the move at the end -- swipe and drag stay still a sample's time before
 *                                letting go, which UIKit reads as a drag that stopped, not a fling
 *   hold X Y MS                  touch and stay
 *   zigzag X Y0 Y1 MS N [STEP]   touch at Y0, go to Y1 in MS milliseconds and back again, N times, then let go;
 *                                a sample every STEP milliseconds (default 8, what the touch screen gives, as
 *                                swipe and drag give them):
 *                                for measuring how far behind the finger the screen is (tools/latency.py)
 *   button NAME [NAME...] [MS]   press one or more buttons together (home, lock, volup, voldown):
 *                                "button lock volup 1500" is the power menu's chord
 *   read                         print the samples that arrive, forever (to watch the queue)
 *   notify NAME                  post a Darwin notification (com.hakios.unlock: see inject_sb.c)
 *   open BUNDLE                  open the application with that bundle identifier (com.apple.Preferences), whatever
 *                                page its icon is on and wherever (SpringBoard's inject_sb.c: com.hakios.open)
 *   url URL                      have SpringBoard open a URL (needs the entitlement battery_test has, which
 *                                root26-darwin.sh signs in; SpringBoardServices' SBSOpenSensitiveURLAndUnlock)
 *   sysctl NAME [VALUE]          read a sysctl (or write an integer one), e.g. hw.backlight.level
 *   clock                        how long short sleeps really take (a check of the kernel's timers)
 *   ps                           every process: pid, parent, uid and name (sysctl KERN_PROC_ALL)
 *   kill NAME                    SIGKILL every process whose name is NAME (e.g. SpringBoard)
 *   rm PATH                      remove one file
 *   mv OLD NEW                   rename a file (ONE filesystem)
 *   stat PATH                    lstat PATH: st_dev, mode and size
 *   setupdone                    mark the first-boot setup assistant done in com.apple.purplebuddy (SetupDone,
 *                                SetupFinishedAllSteps, ForceNoBuddy, SetupVersion, SetupState, SetupLastExit),
 *                                keeping the other keys: what SetupAssistant writes and SpringBoard and
 *                                FileProviderDaemon read (BYSetupAssistantNeedsToRun / launch sentinel)
 *   semtest                      try a named POSIX semaphore open/create/close/unlink and print the results
 *   privlog                      turn on private log arguments (Enable-Private-Data) for the next boot
 *   mkdir PATH                   create one directory
 *   pathtest PATH                try the opens and getattrlist FileProvider's VFSItem asks of a path
 *   cd PATH                      change directory for the steps that follow (paths may be quoted, "a b")
 *   tail PATH [MAXLINES]         the last MAXLINES lines (100 by default) of a file
 *   ls PATH [MAX]                the entries of a directory: kind, size, name (200 at most, or MAX)
 *   cat PATH [MAX]               the first MAX bytes (4096 by default) of a file, control bytes as '.'
 *   b64 PATH [MAX]               a file's first MAX bytes (8192 by default) in base64, wrapped at 96 columns
 *   grep PATH TERMS [MAXBYTES [MAXLINES]]
 *                                the lines of a file holding any of TERMS (separated by |)
 *   server                       stay running and execute the steps of each command the host sends
 *                                through the loader's command mailbox (kern.hakios.hostcmd, "oem sh");
 *                                output is framed with "hostcmd: seq N start" and "... exit RC"
 * Positions are fractions of the screen: 0 0 is the top left corner, 1 1 the bottom right.
 * Example, "swipe up from the bottom edge two minutes after boot":
 *   rwtouch wait 120 swipe 0.5 0.99 0.5 0.4 250
 */
#include <CoreFoundation/CoreFoundation.h>
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <mach/mach_time.h>
#include <notify.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <stdbool.h>
#include <sys/attr.h>
#include <sys/mount.h>
#include <sys/qos.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "board/input.h"

static int device;

static void
diag_kill(const char *name)
{
	int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0 };
	size_t len = 0;
	struct kinfo_proc *list;
	int count, killed = 0;

	if (sysctl(mib, 4, NULL, &len, NULL, 0) != 0 || len == 0 || (list = malloc(len)) == NULL) {
		printf("rwtouch: kill: sysctl: %s\n", strerror(errno));
		return;
	}
	if (sysctl(mib, 4, list, &len, NULL, 0) != 0) {
		free(list);
		return;
	}
	count = (int)(len / sizeof(*list));
	for (int i = 0; i < count; i++) {
		if (strcmp(list[i].kp_proc.p_comm, name) == 0 && kill(list[i].kp_proc.p_pid, SIGKILL) == 0) {
			printf("rwtouch: kill %s[%d]: sent\n", name, list[i].kp_proc.p_pid);
			killed++;
		}
	}
	printf("rwtouch: kill %s: %d sent\n", name, killed);
	free(list);
}

static void
diag_ps(void)
{
	int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0 };
	size_t len = 0;
	struct kinfo_proc *list;
	int count;

	if (sysctl(mib, 4, NULL, &len, NULL, 0) != 0 || len == 0 || (list = malloc(len)) == NULL) {
		printf("rwtouch: ps: sysctl: %s\n", strerror(errno));
		return;
	}
	if (sysctl(mib, 4, list, &len, NULL, 0) != 0) {
		printf("rwtouch: ps: sysctl: %s\n", strerror(errno));
		free(list);
		return;
	}
	count = (int)(len / sizeof(*list));
	printf("rwtouch: ps: %d processes\n", count);
	for (int i = 0; i < count; i++) {
		struct kinfo_proc *k = &list[i];
		const char *name = k->kp_proc.p_comm;

		printf("  %5d %5d %4u %s\n", k->kp_proc.p_pid, k->kp_eproc.e_ppid, k->kp_eproc.e_ucred.cr_uid, name);
	}
	free(list);
}

static void
diag_ls(const char *path, int max)
{
	DIR *d = opendir(path);
	struct dirent *e;

	if (d == NULL) {
		printf("rwtouch: ls %s: %s\n", path, strerror(errno));
		return;
	}
	printf("rwtouch: ls %s:\n", path);
	while ((e = readdir(d)) != NULL && max-- > 0) {
		char full[1024];
		struct stat st;
		char kind = '?';

		snprintf(full, sizeof(full), "%s/%s", path, e->d_name);
		if (lstat(full, &st) == 0) {
			kind = S_ISDIR(st.st_mode) ? 'd' : S_ISLNK(st.st_mode) ? 'l' : S_ISREG(st.st_mode) ? '-' : '?';
			printf("  %c %10lld %s\n", kind, (long long)st.st_size, e->d_name);
		} else {
			printf("  %c %10s %s\n", kind, "-", e->d_name);
		}
	}
	closedir(d);
}

static void
diag_grep(const char *path, const char *terms, int maxbytes, int maxlines)
{
	static char line[2048];
	FILE *f = fopen(path, "r");

	if (f == NULL) {
		printf("rwtouch: grep %s: %s\n", path, strerror(errno));
		return;
	}
	printf("rwtouch: grep %s /%s/:\n", path, terms);
	int read_before = 0, printed = 0;

	while (read_before < maxbytes && fgets(line, sizeof(line), f) != NULL && printed < maxlines) {
		int hit = 0;

		read_before += (int)strlen(line);
		for (const char *t = terms; *t != 0;) {
			const char *end = strchr(t, '|');
			size_t len = end != NULL ? (size_t)(end - t) : strlen(t);
			char term[256];

			if (len != 0 && len < sizeof(term)) {
				memcpy(term, t, len);
				term[len] = 0;
				if (strstr(line, term) != NULL) {
					hit = 1;
					break;
				}
			}
			t = end != NULL ? end + 1 : t + len;
		}
		if (hit) {
			fputs(line, stdout);
			printed++;
		}
	}
	fclose(f);
	printf("rwtouch: grep done %d lines, %d bytes read\n", printed, read_before);
}

static void
diag_b64(const char *path, int max)
{
	static char buf[65536];
	static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	int fd = open(path, O_RDONLY);
	ssize_t n;

	if (fd < 0) {
		printf("rwtouch: b64 %s: %s\n", path, strerror(errno));
		return;
	}
	if (max <= 0 || max > (int)sizeof(buf)) {
		max = 8192;
	}
	n = read(fd, buf, (size_t)max);
	close(fd);
	printf("rwtouch: b64 %s: %zd bytes\n", path, n);
	for (ssize_t i = 0; i < n; i += 3) {
		unsigned v = (unsigned char)buf[i] << 16;
		int left = (int)(n - i);

		if (left > 1) {
			v |= (unsigned char)buf[i + 1] << 8;
		}
		if (left > 2) {
			v |= (unsigned char)buf[i + 2];
		}
		putchar(alphabet[(v >> 18) & 63]);
		putchar(alphabet[(v >> 12) & 63]);
		putchar(left > 1 ? alphabet[(v >> 6) & 63] : '=');
		putchar(left > 2 ? alphabet[v & 63] : '=');
		if ((i / 3) % 24 == 23) {
			putchar('\n');
		}
	}
	putchar('\n');
}

static void
diag_cat(const char *path, int max)
{
	static char buf[65536];
	int fd = open(path, O_RDONLY);
	ssize_t n;

	if (fd < 0) {
		printf("rwtouch: cat %s: %s\n", path, strerror(errno));
		return;
	}
	if (max <= 0 || max > (int)sizeof(buf)) {
		max = 4096;
	}
	n = read(fd, buf, (size_t)max);
	close(fd);
	printf("rwtouch: cat %s: %zd bytes\n", path, n);
	for (ssize_t i = 0; i < n; i++) {
		unsigned char c = (unsigned char)buf[i];

		putchar(c == '\n' || c == '\t' || (c >= 32 && c < 127) ? c : '.');
	}
	if (n > 0 && buf[n - 1] != '\n') {
		putchar('\n');
	}
}

static void
post_finger(uint32_t type, uint32_t finger, double x, double y)
{
	struct hakios_touch t = { .type = type, .finger = finger,
	    .x = (uint32_t)(x * 65535.0 + 0.5), .y = (uint32_t)(y * 65535.0 + 0.5) };

	if (write(device, &t, sizeof(t)) != (ssize_t)sizeof(t)) {
		perror("rwtouch: write");
		exit(1);
	}
}

static void
post(uint32_t type, double x, double y)
{
	post_finger(type, 0, x, y);
}

static void
diag_sysctl(const char *name, const char *value)
{
	int mib[8];
	size_t len = sizeof(mib) / sizeof(mib[0]);
	int v, error;

	if (sysctlnametomib(name, mib, &len) != 0) {
		printf("rwtouch: sysctl %s: %s\n", name, strerror(errno));
		return;
	}
	if (value != NULL) {
		v = atoi(value);
		error = sysctl(mib, (u_int)len, NULL, NULL, &v, sizeof(v));
		printf("rwtouch: sysctl %s = %d (write %d): %s\n", name, v, v, error == 0 ? "ok" : strerror(errno));
		return;
	}
	{
		size_t size = sizeof(v);
		error = sysctl(mib, (u_int)len, &v, &size, NULL, 0);
		if (error != 0) {
			printf("rwtouch: sysctl %s: %s\n", name, strerror(errno));
		} else if (size == sizeof(v)) {
			printf("rwtouch: sysctl %s = %d\n", name, v);
		} else if (size == 1) {
			printf("rwtouch: sysctl %s = %u\n", name, *(unsigned char *)&v);
		} else {
			printf("rwtouch: sysctl %s = %zu bytes (%d)\n", name, size, v);
		}
	}
}

static uint32_t
button_code(const char *name)
{
	if (strcmp(name, "home") == 0) {
		return HAKIOS_BUTTON_HOME;
	}
	if (strcmp(name, "lock") == 0) {
		return HAKIOS_BUTTON_LOCK;
	}
	if (strcmp(name, "volup") == 0) {
		return HAKIOS_BUTTON_VOLUME_UP;
	}
	if (strcmp(name, "voldown") == 0) {
		return HAKIOS_BUTTON_VOLUME_DOWN;
	}
	return 0;
}

static void
button(uint32_t which, int ms)
{
	struct hakios_touch t = { .type = HAKIOS_BUTTON_DOWN, .finger = which };

	if (write(device, &t, sizeof(t)) != (ssize_t)sizeof(t)) {
		perror("rwtouch: write");
		exit(1);
	}
	usleep((useconds_t)ms * 1000);
	t.type = HAKIOS_BUTTON_UP;
	write(device, &t, sizeof(t));
}

static void
buttons(const uint32_t *codes, int count, int ms)
{
	struct hakios_touch t = { .type = HAKIOS_BUTTON_DOWN };

	for (int i = 0; i < count; i++) {
		t.finger = codes[i];
		if (write(device, &t, sizeof(t)) != (ssize_t)sizeof(t)) {
			perror("rwtouch: write");
			exit(1);
		}
	}
	usleep((useconds_t)ms * 1000);
	t.type = HAKIOS_BUTTON_UP;
	for (int i = 0; i < count; i++) {
		t.finger = codes[i];
		write(device, &t, sizeof(t));
	}
}

#define SAMPLE_MS       8               /* a sample every so many milliseconds: what the touch screen gives */

static mach_timebase_info_data_t timebase;

/* Until `at` microseconds after `start` (mach_absolute_time()): on a clock of its own, not one sleep after another */
static void
sleep_until(uint64_t start, uint64_t at)
{
	uint64_t now_us;

	do {
		now_us = (mach_absolute_time() - start) * timebase.numer / timebase.denom / 1000;
		if (now_us < at) {
			usleep((useconds_t)(at - now_us));
		}
	} while (now_us < at);
}

/*
 * A sample every SAMPLE_MS on the way, each where the finger would be by then. (Once one sleep of a
 * frame after another: those came out at 21 ms apart, 48 samples a second, fewer than the display's
 * 60 frames, and an application that is moved by the samples drew no more frames than that.)
 */
static void
flick(double x0, double y0, double x1, double y1, int ms)
{
	uint64_t start, total_us = (uint64_t)(ms > 0 ? ms : 1) * 1000;

	post(HAKIOS_TOUCH_DOWN, x0, y0);
	start = mach_absolute_time();
	for (uint64_t at = SAMPLE_MS * 1000;; at += SAMPLE_MS * 1000) {
		double part;

		if (at > total_us) {
			at = total_us;
		}
		part = (double)at / (double)total_us;
		part *= part;
		sleep_until(start, at);
		post(HAKIOS_TOUCH_MOVE, x0 + (x1 - x0) * part, y0 + (y1 - y0) * part);
		if (at == total_us) {
			break;
		}
	}
	/* (off the glass where the next sample would have been, at the speed it had: still moving) */
	{
		const double ahead = 2.0 * SAMPLE_MS * 1000 / (double)total_us;
		double ux = x1 + (x1 - x0) * ahead, uy = y1 + (y1 - y0) * ahead;

		ux = ux < 0 ? 0 : ux > 1 ? 1 : ux;
		uy = uy < 0 ? 0 : uy > 1 ? 1 : uy;
		sleep_until(start, total_us + SAMPLE_MS * 1000);
		post(HAKIOS_TOUCH_UP, ux, uy);
	}
}

static void
drag(double x0, double y0, double x1, double y1, int ms, int hold, int grab)
{
	uint64_t start, total_us = (uint64_t)(ms > 0 ? ms : 1) * 1000;

	post(HAKIOS_TOUCH_DOWN, x0, y0);
	/*
	 * grab: stay where the finger landed before moving at all. An icon of the home screen is
	 * picked up by a long press and only then dragged, and it has to be one touch throughout --
	 * a press that ends puts up the icon's menu instead.
	 */
	for (int waited = 0; waited < grab; waited += 100) {
		usleep(100000);
		post(HAKIOS_TOUCH_MOVE, x0, y0);
	}
	start = mach_absolute_time();
	for (uint64_t at = SAMPLE_MS * 1000;; at += SAMPLE_MS * 1000) {
		double part;

		if (at > total_us) {
			at = total_us;
		}
		part = (double)at / (double)total_us;
		sleep_until(start, at);
		post(HAKIOS_TOUCH_MOVE, x0 + (x1 - x0) * part, y0 + (y1 - y0) * part);
		if (at == total_us) {
			break;
		}
	}
	usleep(16000);
	if (hold > 0) {
		/* (a sample now and then, as a finger that stays still still gives) */
		for (int waited = 0; waited < hold; waited += 100) {
			usleep(100000);
			post(HAKIOS_TOUCH_MOVE, x1, y1);
		}
	}
	post(HAKIOS_TOUCH_UP, x1, y1);
}

static double
clamp01(double v)
{
	return v < 0 ? 0 : v > 1 ? 1 : v;
}

/* Two fingers spreading from D0 to D1 either side of CX, both moving on every sample. */
static void
pinch(double cx, double cy, double d0, double d1, int ms)
{
	uint64_t start, total_us = (uint64_t)(ms > 0 ? ms : 1) * 1000;

	post_finger(HAKIOS_TOUCH_DOWN, 0, clamp01(cx - d0), cy);
	post_finger(HAKIOS_TOUCH_DOWN, 1, clamp01(cx + d0), cy);
	start = mach_absolute_time();
	for (uint64_t at = SAMPLE_MS * 1000;; at += SAMPLE_MS * 1000) {
		double part, d;

		if (at > total_us) {
			at = total_us;
		}
		part = (double)at / (double)total_us;
		d = d0 + (d1 - d0) * part;
		sleep_until(start, at);
		post_finger(HAKIOS_TOUCH_MOVE, 0, clamp01(cx - d), cy);
		post_finger(HAKIOS_TOUCH_MOVE, 1, clamp01(cx + d), cy);
		if (at == total_us) {
			break;
		}
	}
	sleep_until(start, total_us + SAMPLE_MS * 1000);
	post_finger(HAKIOS_TOUCH_UP, 0, clamp01(cx - d1), cy);
	post_finger(HAKIOS_TOUCH_UP, 1, clamp01(cx + d1), cy);
}

static void
zigzag(double x, double y0, double y1, int ms, int times, int step_ms)
{
	uint64_t start, legs = (uint64_t)times * 2, total_us = legs * (uint64_t)ms * 1000;

	post(HAKIOS_TOUCH_DOWN, x, y0);
	start = mach_absolute_time();
	for (uint64_t at = (uint64_t)step_ms * 1000; at <= total_us; at += (uint64_t)step_ms * 1000) {
		uint64_t leg = at / ((uint64_t)ms * 1000), within = at % ((uint64_t)ms * 1000);
		double part = (double)within / (ms * 1000.0), y;

		if (leg >= legs) {
			leg = legs - 1;
			part = 1;
		}
		y = leg % 2 == 0 ? y0 + (y1 - y0) * part : y1 + (y0 - y1) * part;
		sleep_until(start, at);
		post(HAKIOS_TOUCH_MOVE, x, y);
	}
	usleep(16000);
	post(HAKIOS_TOUCH_UP, x, y0);
}

static void
diag_pathtest(const char *path)
{
	static const int flags[] = { O_RDONLY, O_RDONLY | 0x200000, O_RDONLY | O_NONBLOCK, 0x200104 };
	struct attrlist al;
	char buf[4096];
	int i, r;

	for (i = 0; i < (int)(sizeof(flags) / sizeof(flags[0])); i++) {
		int fd;

		errno = 0;
		fd = open(path, flags[i]);
		printf("rwtouch: open(%s, %#x): %d errno %d (%s)\n", path, flags[i], fd, fd < 0 ? errno : 0,
		    fd < 0 ? strerror(errno) : "ok");
		if (fd >= 0) {
			close(fd);
		}
	}
	bzero(&al, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME | ATTR_CMN_OBJTYPE | ATTR_CMN_OBJID |
	    ATTR_CMN_OBJPERMANENTID | ATTR_CMN_PAROBJID | ATTR_CMN_FILEID | ATTR_CMN_PARENTID |
	    ATTR_CMN_GEN_COUNT | ATTR_CMN_DOCUMENT_ID;
	al.dirattr = ATTR_DIR_ENTRYCOUNT | ATTR_DIR_MOUNTSTATUS;
	errno = 0;
	r = getattrlist(path, &al, buf, sizeof(buf), FSOPT_ATTR_CMN_EXTENDED | FSOPT_PACK_INVAL_ATTRS);
	printf("rwtouch: getattrlist(%s): %d errno %d (%s)\n", path, r, r < 0 ? errno : 0,
	    r < 0 ? strerror(errno) : "ok");
	{
		int fd = open(path, 0x200104);

		if (fd >= 0) {
			struct stat st;
			struct statfs sfs;

			errno = 0;
			r = fcntl(fd, 63);
			printf("rwtouch: fcntl(F_GETPROTECTIONCLASS): %d errno %d (%s)\n", r, r < 0 ? errno : 0,
			    r < 0 ? strerror(errno) : "ok");
			errno = 0;
			r = fcntl(fd, 77);
			printf("rwtouch: fcntl(F_GETPROTECTIONLEVEL): %d errno %d (%s)\n", r, r < 0 ? errno : 0,
			    r < 0 ? strerror(errno) : "ok");
			errno = 0;
			r = fstat(fd, &st);
			printf("rwtouch: fstat: %d errno %d (%s)\n", r, r < 0 ? errno : 0,
			    r < 0 ? strerror(errno) : "ok");
			errno = 0;
			r = fstatfs(fd, &sfs);
			printf("rwtouch: fstatfs: %d errno %d (%s)\n", r, r < 0 ? errno : 0,
			    r < 0 ? strerror(errno) : "ok");
			errno = 0;
			r = fgetattrlist(fd, &al, buf, sizeof(buf), FSOPT_ATTR_CMN_EXTENDED | FSOPT_PACK_INVAL_ATTRS);
			printf("rwtouch: fgetattrlist: %d errno %d (%s)\n", r, r < 0 ? errno : 0,
			    r < 0 ? strerror(errno) : "ok");
			close(fd);
		}
	}
}

static void
diag_tail(const char *path, int maxlines)
{
	static char buf[1 << 20];
	FILE *f = fopen(path, "r");
	off_t size;
	size_t n;

	if (f == NULL) {
		printf("rwtouch: tail %s: %s\n", path, strerror(errno));
		return;
	}
	fseeko(f, 0, SEEK_END);
	size = ftello(f);
	if (size > (off_t)sizeof(buf)) {
		fseeko(f, size - (off_t)sizeof(buf), SEEK_SET);
	} else {
		fseeko(f, 0, SEEK_SET);
	}
	n = fread(buf, 1, sizeof(buf) - 1, f);
	fclose(f);
	buf[n] = 0;
	if (size > (off_t)sizeof(buf)) {
		char *nl = strchr(buf, '\n');
		if (nl != NULL) {
			memmove(buf, nl + 1, strlen(nl + 1) + 1);
		}
	}
	/* count lines and print the last maxlines of them */
	int total = 0;
	for (char *p = buf; *p != 0; p++) {
		if (*p == '\n') {
			total++;
		}
	}
	int skip = total > maxlines ? total - maxlines : 0, at = 0;
	for (char *p = buf; *p != 0; ) {
		char *nl = strchr(p, '\n');
		size_t len = nl != NULL ? (size_t)(nl - p + 1) : strlen(p);
		if (at >= skip) {
			fwrite(p, 1, len, stdout);
		}
		at++;
		p += len;
	}
	if (n > 0 && buf[n - 1] != '\n') {
		printf("\n");
	}
}

static void
diag_privlog(void)
{
	const char *dir = "/private/var/preferences/Logging";
	const char *path = "/private/var/preferences/Logging/com.apple.system.logging.plist";
	CFMutableDictionaryRef dict = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks,
	    &kCFTypeDictionaryValueCallBacks);
	CFDataRef out;
	int fd;

	if (dict == NULL) {
		return;
	}
	CFDictionarySetValue(dict, CFSTR("Enable-Private-Data"), kCFBooleanTrue);
	out = CFPropertyListCreateData(kCFAllocatorDefault, dict, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
	CFRelease(dict);
	if (out == NULL) {
		printf("rwtouch: privlog: no data\n");
		return;
	}
	mkdir("/private/var/preferences", 0755);
	mkdir(dir, 0755);
	fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) {
		printf("rwtouch: privlog: open %s: %s\n", path, strerror(errno));
	} else {
		ssize_t n = write(fd, CFDataGetBytePtr(out), (size_t)CFDataGetLength(out));
		close(fd);
		chmod(path, 0644);
		chown(path, 0, 0);
		printf("rwtouch: privlog: wrote %zd bytes: %s\n", n, n < 0 ? strerror(errno) : "ok");
	}
	CFRelease(out);
	sync();
}

static void
diag_semtest(void)
{
	sem_t *s, *t;

	errno = 0;
	s = sem_open("hakios.semtest", O_CREAT, 0600, 1);
	printf("rwtouch: sem_open(create hakios.semtest): %s errno %d (%s)\n",
	    s == SEM_FAILED ? "SEM_FAILED" : "ok", s == SEM_FAILED ? errno : 0,
	    s == SEM_FAILED ? strerror(errno) : "none");
	if (s == SEM_FAILED) {
		return;
	}
	errno = 0;
	t = sem_open("hakios.semtest", 0);
	printf("rwtouch: sem_open(open hakios.semtest): %s errno %d (%s)\n",
	    t == SEM_FAILED ? "SEM_FAILED" : "ok", t == SEM_FAILED ? errno : 0,
	    t == SEM_FAILED ? strerror(errno) : "none");
	if (t != SEM_FAILED) {
		sem_close(t);
	}
	sem_close(s);
	errno = 0;
	printf("rwtouch: sem_unlink(hakios.semtest): %d errno %d (%s)\n",
	    sem_unlink("hakios.semtest"), errno, strerror(errno));
}

static void
diag_setupdone(void)
{
	const char *path = "/private/var/mobile/Library/Preferences/com.apple.purplebuddy.plist";
	const char *tmp = "/private/var/mobile/Library/Preferences/com.apple.purplebuddy.plist.hakios";
	CFMutableDictionaryRef dict = NULL;
	CFDataRef data = NULL, out;
	CFPropertyListRef pl;
	struct stat st;
	CFNumberRef ver;
	CFDateRef when;
	int64_t version = 99;
	const UInt8 *bytes;
	CFIndex len;
	int fd = -1;
	ssize_t n;

	errno = 0;
	if (stat(path, &st) == 0 && (fd = open(path, O_RDONLY)) >= 0) {
		bytes = NULL;
		if (st.st_size > 0 && st.st_size < (1 << 20)) {
			UInt8 *buf = malloc((size_t)st.st_size);

			if (buf != NULL) {
				n = read(fd, buf, (size_t)st.st_size);
				if (n > 0) {
					data = CFDataCreate(kCFAllocatorDefault, buf, (CFIndex)n);
				}
				free(buf);
			}
		}
		close(fd);
		if (data != NULL) {
			pl = CFPropertyListCreateWithData(kCFAllocatorDefault, data, kCFPropertyListImmutable, NULL, NULL);
			if (pl != NULL) {
				if (CFGetTypeID(pl) == CFDictionaryGetTypeID()) {
					dict = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, (CFDictionaryRef)pl);
				}
				CFRelease(pl);
			}
			CFRelease(data);
		}
	}
	if (dict == NULL) {
		dict = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks,
		    &kCFTypeDictionaryValueCallBacks);
	}
	if (dict == NULL) {
		printf("rwtouch: setupdone: no dictionary\n");
		return;
	}
	CFDictionarySetValue(dict, CFSTR("SetupDone"), kCFBooleanTrue);
	CFDictionarySetValue(dict, CFSTR("SetupFinishedAllSteps"), kCFBooleanTrue);
	CFDictionarySetValue(dict, CFSTR("ForceNoBuddy"), kCFBooleanTrue);
	CFDictionarySetValue(dict, CFSTR("SetupState"), CFSTR("SetupUsingAssistant"));
	ver = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &version);
	if (ver != NULL) {
		CFDictionarySetValue(dict, CFSTR("SetupVersion"), ver);
		CFRelease(ver);
	}
	when = CFDateCreate(kCFAllocatorDefault, CFAbsoluteTimeGetCurrent());
	if (when != NULL) {
		CFDictionarySetValue(dict, CFSTR("SetupLastExit"), when);
		CFRelease(when);
	}
	out = CFPropertyListCreateData(kCFAllocatorDefault, dict, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
	CFRelease(dict);
	if (out == NULL) {
		printf("rwtouch: setupdone: no data\n");
		return;
	}
	bytes = CFDataGetBytePtr(out);
	len = CFDataGetLength(out);
	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) {
		printf("rwtouch: setupdone: open %s: %s\n", tmp, strerror(errno));
		CFRelease(out);
		return;
	}
	n = write(fd, bytes, (size_t)len);
	close(fd);
	CFRelease(out);
	if (n != len) {
		printf("rwtouch: setupdone: write: %s\n", n < 0 ? strerror(errno) : "short");
		unlink(tmp);
		return;
	}
	chmod(tmp, 0644);
	chown(tmp, 501, 501);
	printf("rwtouch: setupdone: rename: %s\n", rename(tmp, path) == 0 ? "ok" : strerror(errno));
	sync();
}

static int
run_steps(int argc, char **argv, int start)
{
	for (int i = start; i < argc; i++) {
		const char *step = argv[i];
		int left = argc - i - 1;

		if (strcmp(step, "wait") == 0 && left >= 1) {
			usleep((useconds_t)(atof(argv[i + 1]) * 1e6));
			i += 1;
		} else if (strcmp(step, "tap") == 0 && left >= 2) {
			double x = atof(argv[i + 1]), y = atof(argv[i + 2]);

			post(HAKIOS_TOUCH_DOWN, x, y);
			usleep(60000);
			post(HAKIOS_TOUCH_UP, x, y);
			i += 2;
		} else if (strcmp(step, "zigzag") == 0 && left >= 5) {
			int step_ms = left >= 6 && atoi(argv[i + 6]) > 0 ? atoi(argv[i + 6]) : 8;

			zigzag(atof(argv[i + 1]), atof(argv[i + 2]), atof(argv[i + 3]), atoi(argv[i + 4]), atoi(argv[i + 5]), step_ms);
			i += left >= 6 && atoi(argv[i + 6]) > 0 ? 6 : 5;
		} else if (strcmp(step, "hold") == 0 && left >= 3) {
			double x = atof(argv[i + 1]), y = atof(argv[i + 2]);

			post(HAKIOS_TOUCH_DOWN, x, y);
			usleep((useconds_t)atoi(argv[i + 3]) * 1000);
			post(HAKIOS_TOUCH_UP, x, y);
			i += 3;
		} else if (strcmp(step, "button") == 0 && left >= 1) {
			uint32_t codes[4];
			int count = 0, used = 0, ms = 0;

			while (count < 4 && used < left) {
				uint32_t code = button_code(argv[i + 1 + used]);

				if (code == 0) {
					break;
				}
				codes[count++] = code;
				used++;
			}
			if (count == 0) {
				fprintf(stderr, "rwtouch: buttons are home, lock, volup and voldown\n");
				return 2;
			}
			if (used < left && argv[i + 1 + used][0] >= '0' && argv[i + 1 + used][0] <= '9') {
				ms = atoi(argv[i + 1 + used]);
				used++;
			}
			if (count == 1) {
				button(codes[0], ms ? ms : 80);
			} else {
				buttons(codes, count, ms ? ms : 80);
			}
			i += used;
		} else if (strcmp(step, "swipe") == 0 && left >= 4) {
			int ms = left >= 5 && argv[i + 5][0] >= '0' && argv[i + 5][0] <= '9' ? atoi(argv[i + 5]) : 0;

			drag(atof(argv[i + 1]), atof(argv[i + 2]), atof(argv[i + 3]), atof(argv[i + 4]), ms ? ms : 300, 0, 0);
			i += ms ? 5 : 4;
		} else if (strcmp(step, "pinch") == 0 && left >= 4) {
			int ms = left >= 5 && argv[i + 5][0] >= '0' && argv[i + 5][0] <= '9' ? atoi(argv[i + 5]) : 0;

			pinch(atof(argv[i + 1]), atof(argv[i + 2]), atof(argv[i + 3]), atof(argv[i + 4]), ms ? ms : 300);
			i += ms ? 5 : 4;
		} else if (strcmp(step, "sysctl") == 0 && left >= 1) {
			const char *value = left >= 2 && (argv[i + 2][0] == '-' || (argv[i + 2][0] >= '0' && argv[i + 2][0] <= '9')) ?
			    argv[i + 2] : NULL;

			diag_sysctl(argv[i + 1], value);
			i += value != NULL ? 2 : 1;
		} else if (strcmp(step, "flick") == 0 && left >= 5) {
			flick(atof(argv[i + 1]), atof(argv[i + 2]), atof(argv[i + 3]), atof(argv[i + 4]), atoi(argv[i + 5]));
			i += 5;
		} else if (strcmp(step, "drag") == 0 && left >= 6) {
			int grab = left >= 7 && argv[i + 7][0] >= '0' && argv[i + 7][0] <= '9' ? atoi(argv[i + 7]) : 0;

			drag(atof(argv[i + 1]), atof(argv[i + 2]), atof(argv[i + 3]), atof(argv[i + 4]), atoi(argv[i + 5]),
			    atoi(argv[i + 6]), grab);
			i += grab ? 7 : 6;
		} else if (strcmp(step, "open") == 0 && left >= 1) {
			int fd = open("/private/var/tmp/hakios-open", O_WRONLY | O_CREAT | O_TRUNC, 0644);
			bool written = fd >= 0 && write(fd, argv[i + 1], strlen(argv[i + 1])) == (ssize_t)strlen(argv[i + 1]);

			if (fd >= 0) {
				fchmod(fd, 0644);
				close(fd);
			}
			printf("rwtouch: open %s: %s\n", argv[i + 1],
			    written && notify_post("com.hakios.open") == NOTIFY_STATUS_OK ? "asked of SpringBoard" : "FAILED");
			i += 1;
		} else if (strcmp(step, "url") == 0 && left >= 1) {
			void *sbs = dlopen("/System/Library/PrivateFrameworks/SpringBoardServices.framework/SpringBoardServices", RTLD_NOW);
			int (*open_sensitive)(CFURLRef, Boolean) = sbs ?
			    (int (*)(CFURLRef, Boolean))dlsym(sbs, "SBSOpenSensitiveURLAndUnlock") : NULL;
			CFURLRef url = CFURLCreateWithBytes(NULL, (const UInt8 *)argv[i + 1], (CFIndex)strlen(argv[i + 1]),
			    kCFStringEncodingUTF8, NULL);
			int rc = open_sensitive != NULL && url != NULL ? open_sensitive(url, true) : 0;

			printf("rwtouch: url %s: %s\n", argv[i + 1],
			    open_sensitive == NULL ? "no SBSOpenSensitiveURLAndUnlock" : url == NULL ? "not a URL" :
			    rc ? "asked of SpringBoard" : "REFUSED");
			if (url != NULL) {
				CFRelease(url);
			}
			i += 1;
		} else if (strcmp(step, "notify") == 0 && left >= 1) {
			uint32_t status = notify_post(argv[i + 1]);

			printf("rwtouch: notification %s: %s\n", argv[i + 1], status == NOTIFY_STATUS_OK ? "posted" : "FAILED");
			i += 1;
		} else if (strcmp(step, "clock") == 0) {
			static const useconds_t lengths[] = { 1000, 16000, 100000 };
			mach_timebase_info_data_t timebase;

			mach_timebase_info(&timebase);
			for (unsigned k = 0; k < sizeof(lengths) / sizeof(lengths[0]); k++) {
				uint64_t start = mach_absolute_time(), worst = 0, total;

				for (int n = 0; n < 20; n++) {
					uint64_t before = mach_absolute_time(), took;

					usleep(lengths[k]);
					took = mach_absolute_time() - before;
					worst = took > worst ? took : worst;
				}
				total = (mach_absolute_time() - start) * timebase.numer / timebase.denom / 1000;
				printf("rwtouch: 20 sleeps of %u us took %llu us (the longest %llu us)\n", lengths[k],
				    (unsigned long long)total, (unsigned long long)(worst * timebase.numer / timebase.denom / 1000));
			}
		} else if (strcmp(step, "ps") == 0) {
			diag_ps();
		} else if (strcmp(step, "kill") == 0 && left >= 1) {
			diag_kill(argv[i + 1]);
			i += 1;
		} else if (strcmp(step, "rm") == 0 && left >= 1) {
			printf("rwtouch: rm %s: %s\n", argv[i + 1], unlink(argv[i + 1]) == 0 ? "removed" : strerror(errno));
			i += 1;
		} else if (strcmp(step, "mv") == 0 && left >= 2) {
			printf("rwtouch: mv %s -> %s: %s\n", argv[i + 1], argv[i + 2],
			    rename(argv[i + 1], argv[i + 2]) == 0 ? "ok" : strerror(errno));
			i += 2;
		} else if (strcmp(step, "stat") == 0 && left >= 1) {
			struct stat st;

			if (lstat(argv[i + 1], &st) == 0) {
				printf("rwtouch: lstat %s: dev %d (%#x) mode %#o size %lld\n", argv[i + 1], (int)st.st_dev,
				    (unsigned)st.st_dev, (unsigned)st.st_mode, (long long)st.st_size);
			} else {
				printf("rwtouch: lstat %s: %s\n", argv[i + 1], strerror(errno));
			}
			i += 1;
		} else if (strcmp(step, "setupdone") == 0) {
			diag_setupdone();
		} else if (strcmp(step, "semtest") == 0) {
			diag_semtest();
		} else if (strcmp(step, "privlog") == 0) {
			diag_privlog();
		} else if (strcmp(step, "mkdir") == 0 && left >= 1) {
			printf("rwtouch: mkdir %s: %s\n", argv[i + 1],
			    mkdir(argv[i + 1], 0755) == 0 ? "ok" : strerror(errno));
			i += 1;
		} else if (strcmp(step, "pathtest") == 0 && left >= 1) {
			diag_pathtest(argv[i + 1]);
			i += 1;
		} else if (strcmp(step, "cd") == 0 && left >= 1) {
			printf("rwtouch: cd %s: %s\n", argv[i + 1],
			    chdir(argv[i + 1]) == 0 ? "ok" : strerror(errno));
			i += 1;
		} else if (strcmp(step, "tail") == 0 && left >= 1) {
			diag_tail(argv[i + 1], left >= 2 ? atoi(argv[i + 2]) : 100);
			i += left >= 2 ? 2 : 1;
		} else if (strcmp(step, "ls") == 0 && left >= 1) {
			diag_ls(argv[i + 1], left >= 2 ? atoi(argv[i + 2]) : 200);
			i += left >= 2 ? 2 : 1;
		} else if (strcmp(step, "cat") == 0 && left >= 1) {
			diag_cat(argv[i + 1], left >= 2 ? atoi(argv[i + 2]) : 4096);
			i += left >= 2 ? 2 : 1;
		} else if (strcmp(step, "b64") == 0 && left >= 1) {
			diag_b64(argv[i + 1], left >= 2 ? atoi(argv[i + 2]) : 0);
			i += left >= 2 ? 2 : 1;
		} else if (strcmp(step, "grep") == 0 && left >= 2) {
			diag_grep(argv[i + 1], argv[i + 2], left >= 3 ? atoi(argv[i + 3]) : (4 << 20),
			    left >= 4 ? atoi(argv[i + 4]) : 800);
			i += left >= 4 ? 4 : left >= 3 ? 3 : 2;
		} else if (strcmp(step, "read") == 0) {
			struct hakios_touch t;

			while (read(device, &t, sizeof(t)) == (ssize_t)sizeof(t)) {
				if (t.type >= HAKIOS_BUTTON_DOWN) {
					printf("rwtouch: button %u %s\n", t.finger, t.type == HAKIOS_BUTTON_DOWN ? "down" : "up");
					continue;
				}
				printf("rwtouch: %s finger %u at %.3f %.3f\n", t.type == HAKIOS_TOUCH_DOWN ? "down" :
				    t.type == HAKIOS_TOUCH_MOVE ? "move" : "up  ", t.finger, t.x / 65535.0, t.y / 65535.0);
			}
			return 0;
		} else {
			fprintf(stderr, "rwtouch: bad step \"%s\"\n", step);
			return 2;
		}
		usleep(50000);
	}
	return 0;
}

/*
 * The host command channel: poll kern.hakios.hostcmd ("SEQ TEXT", written by the loader's
 * "oem sh", read from the shared loader live area) and run each new command's step list in
 * this process. The output goes to the console (the kernel log) between two markers, so the
 * host can find it with the sequence number the loader returned.
 */
static int
hostcmd_server(void)
{
	unsigned long long last = 0;
	char line[192];

	setvbuf(stdout, NULL, _IONBF, 0);
	printf("hostcmd: server ready\n");
	for (;;) {
		size_t len = sizeof(line);

		if (sysctlbyname("kern.hakios.hostcmd", line, &len, NULL, 0) == 0 && len > 0) {
			unsigned long long seq;
			char *text;
			char buf[160];

			line[len < sizeof(line) ? len : sizeof(line) - 1] = 0;
			seq = strtoull(line, &text, 10);
			while (*text == ' ' || *text == '\t') {
				text++;
			}
			if (seq != 0 && seq != last) {
				char *args[40];
				int nargs = 0, rc;
				char *p;

				last = seq;
				snprintf(buf, sizeof(buf), "%s", text);
				printf("hostcmd: seq %llu start\n", seq);
				args[nargs++] = "rwtouch";
				for (p = buf; *p != 0 && nargs < (int)(sizeof(args) / sizeof(args[0])); ) {
					while (*p == ' ' || *p == '\t') {
						p++;
					}
					if (*p == 0) {
						break;
					}
					if (*p == '"') {
						char *dst;

						p++;
						args[nargs++] = p;
						dst = p;
						while (*p != 0 && *p != '"') {
							if (*p == '\\' && p[1] != 0) {
								p++;
							}
							*dst++ = *p++;
						}
						if (*p == '"') {
							p++;
						}
						*dst = 0;
					} else {
						args[nargs++] = p;
						while (*p != 0 && *p != ' ' && *p != '\t') {
							p++;
						}
						if (*p != 0) {
							*p++ = 0;
						}
					}
				}
				rc = nargs > 1 ? run_steps(nargs, args, 1) : 0;
				printf("hostcmd: seq %llu exit %d\n", seq, rc);
			}
		}
		usleep(20000);
	}
}

int
main(int argc, char **argv)
{
	/* a gesture is a matter of timing: do not let the rest of a busy system stretch it */
	pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
	mach_timebase_info(&timebase);
	device = open(HAKIOS_TOUCH_DEVICE, O_RDWR);
	if (device < 0) {
		perror("rwtouch: " HAKIOS_TOUCH_DEVICE);
		return 1;
	}
	if (argc >= 2 && strcmp(argv[1], "server") == 0) {
		return hostcmd_server();
	}
	return run_steps(argc, argv, 1);
}
