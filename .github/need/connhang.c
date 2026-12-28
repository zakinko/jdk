/*
 * Connect to a listener on the loopback over and over, from several
 * threads.  A blocking connect(2) should return within the 75 seconds the
 * kernel gives a connection attempt; report one that has not after 100,
 * with what the kernel says of the sockets and of the threads.
 */
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include <err.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define NCLIENT	4
#define LIMIT	100

static struct client {
	pthread_t	thread;
	volatile time_t	start;		/* 0 when not in connect(2) */
	volatile long	count;
	volatile long	failed;
	volatile int	port;
	int		af;
	int		lfd;
} clients[NCLIENT];

static time_t
now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec;
}

static socklen_t
loopback(int af, struct sockaddr_storage *ss)
{
	struct sockaddr_in *sin = (struct sockaddr_in *)ss;
	struct sockaddr_in6 *sin6 = (struct sockaddr_in6 *)ss;

	memset(ss, 0, sizeof(*ss));
	if (af == AF_INET) {
		sin->sin_family = AF_INET;
		sin->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		return sizeof(*sin);
	}
	sin6->sin6_family = AF_INET6;
	sin6->sin6_addr = in6addr_loopback;
	return sizeof(*sin6);
}

static void *
server(void *arg)
{
	struct client *c = arg;
	char buf[64];
	int fd;

	for (;;) {
		if ((fd = accept(c->lfd, NULL, NULL)) == -1)
			continue;
		(void)read(fd, buf, sizeof(buf));
		close(fd);
	}
}

static void *
client(void *arg)
{
	struct client *c = arg;
	struct sockaddr_storage ss;
	socklen_t len;
	pthread_t t;
	int fd;

	len = loopback(c->af, &ss);
	if ((c->lfd = socket(c->af, SOCK_STREAM, 0)) == -1 ||
	    bind(c->lfd, (struct sockaddr *)&ss, len) == -1 ||
	    listen(c->lfd, 50) == -1 ||
	    getsockname(c->lfd, (struct sockaddr *)&ss, &len) == -1)
		err(1, "listener");
	c->port = ntohs(((struct sockaddr_in *)&ss)->sin_port);
	if (pthread_create(&t, NULL, server, c) != 0)
		errx(1, "pthread_create");
	for (;;) {
		if ((fd = socket(c->af, SOCK_STREAM, 0)) == -1)
			err(1, "socket");
		c->start = now();
		if (connect(fd, (struct sockaddr *)&ss, len) == -1)
			c->failed++;
		c->start = 0;
		c->count++;
		close(fd);
	}
}

int
main(int argc, char **argv)
{
	char cmd[256];
	time_t end, start;
	int i, hung = 0;

	end = now() + (argc > 1 ? atoi(argv[1]) : 300);
	for (i = 0; i < NCLIENT; i++) {
		clients[i].af = (i & 1) ? AF_INET6 : AF_INET;
		if (pthread_create(&clients[i].thread, NULL, client,
		    &clients[i]) != 0)
			errx(1, "pthread_create");
	}
	while (now() < end && !hung) {
		sleep(1);
		for (i = 0; i < NCLIENT; i++) {
			start = clients[i].start;
			if (start == 0 || now() - start < LIMIT)
				continue;
			hung = 1;
			printf("pid %d: connect to port %d has not returned "
			    "in %d s, after %ld\n", (int)getpid(),
			    clients[i].port, LIMIT, clients[i].count);
			fflush(stdout);
			snprintf(cmd, sizeof(cmd), "netstat -an -p tcp | "
			    "grep -E '[.]%d ' | head -20; ps -H -l -p %d; "
			    "netstat -s -p tcp | grep -iE 'drop|overflow|"
			    "timeout|full|syn'", clients[i].port,
			    (int)getpid());
			system(cmd);
		}
	}
	for (i = 0; i < NCLIENT; i++)
		printf("pid %d: %s %ld connects, %ld failed\n", (int)getpid(),
		    clients[i].af == AF_INET ? "inet" : "inet6",
		    clients[i].count, clients[i].failed);
	return hung;
}
