#include <cxxabi.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

int
main(int argc, char **argv)
{
	const char *names[] = { "thread_start", "main", "c", "i", "pt",
	    "_ZN2os5abortEv", "write", "memcpy", "_start", "dl" };

	for (const char *n : names) {
		int st = 99;
		char *r = abi::__cxa_demangle(n, nullptr, nullptr, &st);
		printf("demangle %s -> status %d %s\n", n, st, r ? r : "(null)");
	}
	int fd = open(argv[1], O_RDWR | O_CREAT | O_TRUNC, 0600);
	int r = posix_fallocate(fd, 0, 32 << 20);
	printf("posix_fallocate %s -> %d (%s)\n", argv[1], r, strerror(r));
#ifdef MAP_NORESERVE
	printf("MAP_NORESERVE defined\n");
#else
	printf("MAP_NORESERVE not defined\n");
#endif
	unlink(argv[1]);
	return 0;
}
