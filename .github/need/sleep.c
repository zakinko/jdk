#include <stdio.h>
#include <time.h>

int
main(void)
{
	struct timespec a, b, r = { 0, 10000 };
	int i;

	clock_gettime(CLOCK_MONOTONIC, &a);
	for (i = 0; i < 200; i++)
		nanosleep(&r, NULL);
	clock_gettime(CLOCK_MONOTONIC, &b);
	printf("nanosleep 10us takes %.1f us\n",
	    ((b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec)) / 200e3);
	return 0;
}
