/*
 * Does a thread keep its SVE registers over an involuntary context switch
 * when its last synchronous exception was a system call?
 */
#include <sys/param.h>
#include <sys/cpuset.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/wait.h>

#include <err.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define	MAXVL	256
#define	ROUNDS	100

static uint8_t buf[2 * MAXVL];

static long
nivcsw(void)
{
	struct rusage ru;

	if (getrusage(RUSAGE_SELF, &ru) == -1)
		err(1, "getrusage");
	return (ru.ru_nivcsw);
}

/* Fill z0 and z31, spin without entering the kernel, store them. */
static void
fill_spin_store(uint64_t spins)
{
	__asm __volatile(
	    ".arch_extension sve\n"
	    "	ptrue	p0.b\n"
	    "	mov	z0.b, #0x5a\n"
	    "	mov	z31.b, #0x5a\n"
	    "1:	subs	%0, %0, #1\n"
	    "	b.ne	1b\n"
	    "	st1b	{z0.b}, p0, [%1]\n"
	    "	st1b	{z31.b}, p0, [%2]\n"
	    : "+r" (spins)
	    : "r" (buf), "r" (buf + MAXVL)
	    : "v0", "v31", "p0", "cc", "memory");
}

static void
run(int fault, size_t vl, uint64_t spins)
{
	volatile char *page;
	long before;
	size_t i;
	int lost, low, r, switched;

	lost = low = switched = 0;
	for (r = 0; r < ROUNDS; r++) {
		page = mmap(NULL, PAGE_SIZE, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE, -1, 0);
		if (page == MAP_FAILED)
			err(1, "mmap");
		memset(buf, 0, sizeof(buf));
		fill_spin_store(1);	/* have SVE enabled already */
		before = nivcsw();	/* the last system call */
		if (fault)
			page[0] = 1;	/* now it is a data abort */
		fill_spin_store(spins);
		if (nivcsw() != before) {
			switched++;
			for (i = 0; i < 16; i++)
				if (buf[i] != 0x5a || buf[MAXVL + i] != 0x5a)
					break;
			low += i != 16;
			for (i = 16; i < vl; i++)
				if (buf[i] != 0x5a || buf[MAXVL + i] != 0x5a)
					break;
			lost += i != vl;
		}
		munmap(__DEVOLATILE(void *, page), PAGE_SIZE);
	}
	printf("last exception %-11s: %3d rounds preempted, "
	    "%3d lost bits 128 and up, %d lost the low 128\n",
	    fault ? "data abort" : "system call", switched, lost, low);
}

int
main(int argc, char **argv)
{
	cpuset_t set;
	uint64_t spins, vl;
	pid_t pid;

	spins = argc > 1 ? strtoull(argv[1], NULL, 0) : 100000000;
	CPU_ZERO(&set);
	CPU_SET(0, &set);
	if (cpuset_setaffinity(CPU_LEVEL_WHICH, CPU_WHICH_PID, -1,
	    sizeof(set), &set) == -1)
		err(1, "cpuset_setaffinity");
	__asm __volatile(".arch_extension sve\n rdvl %0, #1" : "=r" (vl));
	printf("vector length %ju bits\n", (uintmax_t)vl * 8);
	fflush(stdout);
	if (vl <= 16 || vl > MAXVL)
		errx(1, "unusable vector length");

	/* Something else to run on the same CPU. */
	if ((pid = fork()) == -1)
		err(1, "fork");
	if (pid == 0)
		for (;;)
			__asm __volatile("nop");
	run(0, vl, spins);
	run(1, vl, spins);
	run(0, vl, spins);
	run(1, vl, spins);
	kill(pid, SIGKILL);
	waitpid(pid, NULL, 0);
	return (0);
}
