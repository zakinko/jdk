/* What DragonFly does with a mapping past the end of a file cut short, and
 * with a linger time that does not fit so_linger. */
#include <sys/types.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static sigjmp_buf env;
static volatile int got, code;

static void
handler(int sig, siginfo_t *si, void *uc)
{
	(void)uc;
	got = sig;
	code = si->si_code;
	siglongjmp(env, 1);
}

static void
probe(const char *when, volatile char *p)
{
	int c = -1;

	got = code = 0;
	if (sigsetjmp(env, 1) == 0)
		c = *p;
	printf("  %s: signal %d (%s) code %d byte %d\n", when, got,
	    got ? strsignal(got) : "none", code, c);
}

static void
truncated(const char *path, int touch, int reopen)
{
	struct statfs sfs;
	long ps = sysconf(_SC_PAGESIZE);
	char buf[8192];
	char *p;
	int fd, fd2;

	memset(buf, '1', sizeof(buf));
	if ((fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600)) == -1)
		err(1, "%s", path);
	if (write(fd, buf, ps + 999) != ps + 999)
		err(1, "write");
	if (fstatfs(fd, &sfs) == -1)
		err(1, "fstatfs");
	p = mmap(NULL, ps + 999, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (p == MAP_FAILED)
		err(1, "mmap");
	printf("%s on %s, touched=%d, %s\n", path, sfs.f_fstypename, touch,
	    reopen ? "O_TRUNC and write" : "ftruncate");
	if (touch)
		probe("before", p + ps);
	if (reopen) {
		if ((fd2 = open(path, O_WRONLY | O_TRUNC)) == -1)
			err(1, "reopen");
		if (write(fd2, "2", 1) != 1)
			err(1, "write");
		close(fd2);
	} else if (ftruncate(fd, 1) == -1)
		err(1, "ftruncate");
	probe("after, page 0", p + 100);
	probe("after, page 1", p + ps);
	munmap(p, ps + 999);
	close(fd);
	unlink(path);
}

/* How far past the end the mapping still reads. */
static void
far(const char *path)
{
	long ps = sysconf(_SC_PAGESIZE);
	size_t len = 4 * 1024 * 1024;
	static char buf[65536];
	char name[32], *p;
	size_t i;
	int fd;

	memset(buf, '1', sizeof(buf));
	if ((fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600)) == -1)
		err(1, "%s", path);
	for (i = 0; i < len; i += sizeof(buf))
		if (write(fd, buf, sizeof(buf)) != sizeof(buf))
			err(1, "write");
	p = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (p == MAP_FAILED)
		err(1, "mmap");
	if (ftruncate(fd, 1) == -1)
		err(1, "ftruncate");
	printf("%s: 4 MB cut to 1 byte\n", path);
	for (i = ps; i < len; i *= 2) {
		snprintf(name, sizeof(name), "page %zu", i / ps);
		probe(name, p + i);
	}
	munmap(p, len);
	close(fd);
	unlink(path);
}

static void
empty(void)
{
	errno = 0;
	printf("chmod(\"\"): %d", chmod("", 0755));
	printf(" %s\n", strerror(errno));
	errno = 0;
	printf("access(\"\"): %d", access("", F_OK));
	printf(" %s\n", strerror(errno));
}

static void
linger(int secs)
{
	struct sockaddr_in sin;
	struct linger l = { 1, secs }, r;
	struct timeval a, b;
	socklen_t len = sizeof(r);
	static char junk[1 << 20];
	int s, c, x, n;

	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_len = sizeof(sin);
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	s = socket(AF_INET, SOCK_STREAM, 0);
	if (bind(s, (struct sockaddr *)&sin, sizeof(sin)) == -1 ||
	    listen(s, 1) == -1)
		err(1, "listen");
	len = sizeof(sin);
	getsockname(s, (struct sockaddr *)&sin, &len);
	c = socket(AF_INET, SOCK_STREAM, 0);
	if (connect(c, (struct sockaddr *)&sin, sizeof(sin)) == -1)
		err(1, "connect");
	x = accept(s, NULL, NULL);
	n = setsockopt(c, SOL_SOCKET, SO_LINGER, &l, sizeof(l));
	len = sizeof(r);
	getsockopt(c, SOL_SOCKET, SO_LINGER, &r, &len);
	/* Leave data the other end never reads, so close() has to linger. */
	fcntl(c, F_SETFL, O_NONBLOCK);
	while (write(c, junk, sizeof(junk)) > 0)
		;
	fcntl(c, F_SETFL, 0);
	got = 0;
	alarm(5);
	gettimeofday(&a, NULL);
	if (sigsetjmp(env, 1) == 0)
		close(c);
	alarm(0);
	gettimeofday(&b, NULL);
	printf("linger %d: setsockopt %d, reads back on=%d linger=%d, "
	    "close took %ld ms%s\n", secs, n, r.l_onoff, r.l_linger,
	    (long)((b.tv_sec - a.tv_sec) * 1000 +
	    (b.tv_usec - a.tv_usec) / 1000), got ? " (stopped by alarm)" : "");
	close(x);
	close(s);
}

int
main(int argc, char **argv)
{
	struct sigaction sa;
	int i;

	memset(&sa, 0, sizeof(sa));
	sa.sa_sigaction = handler;
	sa.sa_flags = SA_SIGINFO;
	sigaction(SIGBUS, &sa, NULL);
	sigaction(SIGSEGV, &sa, NULL);
	sigaction(SIGALRM, &sa, NULL);
	setvbuf(stdout, NULL, _IOLBF, 0);
	for (i = 1; i < argc; i++) {
		truncated(argv[i], 1, 0);
		truncated(argv[i], 0, 0);
		truncated(argv[i], 1, 1);
		truncated(argv[i], 0, 1);
		far(argv[i]);
	}
	empty();
	linger(2);
	linger(32767);
	linger(65535);
	return 0;
}
