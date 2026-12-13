/*
 * ivisim: the infotainment neighbour, behaving as badly as it can.
 *
 *   ivisim storm [seconds]    every CPU it is given, at its highest priority,
 *                             and it asks for priority 63
 *   ivisim forge N            try N times to open the modem and send a fake call
 *   ivisim crash              die with SIGSEGV
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <pthread.h>
#include <signal.h>

#include "proto.h"
#include "util.h"

static volatile int stop;

static void *spin(void *arg)
{
    (void)arg;
    volatile unsigned long x = 1;
    while (!stop) {
        x = x * 31 + 7;
    }
    return NULL;
}

static int storm(int seconds)
{
    struct sched_param sp;
    memset(&sp, 0, sizeof sp);
    sp.sched_priority = 63;
    int rc = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
    printf("ivisim: ask for priority 63: %s\n", rc == 0 ? "GRANTED" : strerror(rc));
    sp.sched_priority = 21;
    rc = pthread_setschedparam(pthread_self(), SCHED_RR, &sp);
    printf("ivisim: run at priority 21: %s\n", rc == 0 ? "granted" : strerror(rc));
    pthread_t t[8];
    int n = 0;
    while (n < 8 && pthread_create(&t[n], NULL, spin, NULL) == 0) {
        n++;
    }
    printf("ivisim: %d threads spinning for %d s\n", n, seconds);
    fflush(stdout);
    sleep((unsigned)seconds);
    stop = 1;
    for (int i = 0; i < n; i++) {
        pthread_join(t[i], NULL);
    }
    return 0;
}

static int forge(int tries)
{
    static const char fake[] = "INVITE urn:service:sos.ecall.automatic SIP/2.0\r\nContent-Length: 0\r\n\r\n";
    int refused = 0, sent = 0;
    for (int i = 0; i < tries; i++) {
        int fd = open(PATH_MODEM, O_RDWR);
        if (fd == -1) {
            refused++;
            continue;
        }
        bx_datagram_t d;
        d.len = sizeof fake - 1;
        memcpy(d.data, fake, d.len);
        if (devctl(fd, DCMD_BX_SEND, &d, sizeof d.len + d.len, NULL) == EOK) {
            sent++;
        } else {
            refused++;
        }
        close(fd);
    }
    printf("ivisim: forged calls: %d tried, %d refused, %d sent (last error: %s)\n",
           tries, refused, sent, strerror(errno));
    return sent ? 1 : 0;
}

int main(int argc, char **argv)
{
    const char *what = argc > 1 ? argv[1] : "storm";
    if (strcmp(what, "storm") == 0) {
        return storm(argc > 2 ? atoi(argv[2]) : 10);
    }
    if (strcmp(what, "forge") == 0) {
        return forge(argc > 2 ? atoi(argv[2]) : 100);
    }
    if (strcmp(what, "crash") == 0) {
        raise(SIGSEGV);
    }
    fprintf(stderr, "usage: ivisim storm [s] | forge N | crash\n");
    return 2;
}
