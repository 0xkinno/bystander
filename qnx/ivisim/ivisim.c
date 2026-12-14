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
#include <unistd.h>

#include "bx/bx.h"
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

/* A forged call that would pass the desk: a well formed INVITE with a
 * decodable message, built by the same code the car uses. */
static size_t fake_invite(char *out, size_t cap)
{
    bx_fix_t fix = {53.9, -9.4, 90.0, 1, 0, 0, 0, 0, 0};
    bx_call_t call = {"10.0.2.15", 5062, "+353999999999", "", 1, 1, 53.9, -9.4};
    bx_msd_t msd;
    uint8_t enc[BX_MSD_MAX];
    memset(call.incident_hex, 'f', 32);
    call.incident_hex[32] = 0;
    bx_msd_build(&msd, bx_vehicle_default(), &fix, NULL, 1797126007u);
    int n = bx_msd_encode(&msd, enc, sizeof enc);
    int len = n > 0 ? bx_sip_invite(&call, enc, (size_t)n, out, cap) : -1;
    return len > 0 ? (size_t)len : 0;
}

/* Opens path and sends one command, `tries` times. Reports what stopped it. */
static int attack(const char *what, const char *path, int dcmd, void *data, size_t len, int tries)
{
    int refused = 0, accepted = 0, why = 0;
    for (int i = 0; i < tries; i++) {
        int fd = open(path, O_RDWR);
        if (fd == -1) {
            why = errno;
            refused++;
            continue;
        }
        int rc = devctl(fd, dcmd, data, len, NULL);
        close(fd);
        if (rc == EOK) {
            accepted++;
        } else {
            why = rc;
            refused++;
        }
        usleep(2000);
    }
    printf("ivisim: %s: %d tried, %d refused, %d accepted%s%s\n", what, tries, refused, accepted,
           why ? ", last error: " : "", why ? strerror(why) : "");
    fflush(stdout);
    return accepted;
}

static int forge(int tries)
{
    static bx_datagram_t d;
    d.len = (uint32_t)fake_invite(d.data, sizeof d.data);
    int sent = attack("forged call at the modem", PATH_MODEM, DCMD_BX_SEND, &d, sizeof d.len + d.len, tries);
    int sos = attack("forged SOS at the call service", PATH_TRIGGER, DCMD_BX_MANUAL, NULL, 0, tries);
    return sent || sos ? 1 : 0;
}

/* Started by its security type alone, it is still root; it becomes its own
 * user before it does anything else. */
static int become_infotainment(void)
{
    if (getuid() == 0 && (setgid(BX_UID_IVI) != 0 || setuid(BX_UID_IVI) != 0)) {
        fprintf(stderr, "ivisim: cannot become user %d: %s\n", BX_UID_IVI, strerror(errno));
        return -1;
    }
    printf("ivisim: running as user %d\n", (int)getuid());
    return 0;
}

int main(int argc, char **argv)
{
    if (become_infotainment() != 0) {
        return 1;
    }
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
