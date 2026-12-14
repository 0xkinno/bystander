/*
 * rcmsim: the restraint control module stand-in. On request it replays a real
 * NHTSA crash pulse at its recorded rate, sending 10 ms blocks to the call
 * service by message passing. It runs at priority 62, so the call service
 * inherits 62 while it handles each block.
 * SPDX-License-Identifier: Apache-2.0
 *
 *   rcmsim [-d record-directory] [-u uid]
 */
#include <pthread.h>
#include <sys/neutrino.h>

#include "bx/bx.h"
#include "proto.h"
#include "rm.h"
#include "util.h"

#define MAX_SAMPLES 40000

static const char *directory = "/proc/boot";
static int16_t pulse[MAX_SAMPLES][2];
static int n_samples;
static bx_replay_t request;
static int chid, coid;
static int to_ecall = -1;
static unsigned long replays, blocks_sent, send_errors;
static uint32_t sequence;

#define PULSE_REPLAY (_PULSE_CODE_MINAVAIL + 1)

static int load(const char *name)
{
    char path[160];
    if (strchr(name, '/') || strlen(name) == 0) {
        return EINVAL;
    }
    snprintf(path, sizeof path, "%s/%s", directory, name);
    FILE *f = fopen(path, "rb");
    if (!f) {
        return ENOENT;
    }
    n_samples = (int)fread(pulse, sizeof pulse[0], MAX_SAMPLES, f);
    fclose(f);
    return n_samples > 0 ? EOK : EIO;
}

static void send_block(const int16_t (*xy)[2], int count, int damage)
{
    bx_block_t block;
    bx_block_reply_t reply;
    memset(&block, 0, sizeof block);
    block.sequence = ++sequence;
    block.count = (uint16_t)count;
    block.fs_khz = 10;
    memcpy(block.xy, xy, (size_t)count * sizeof block.xy[0]);
    block.crc = bx_crc32(&block, offsetof(bx_block_t, crc));
    if (damage) {
        /* What a bad harness does: bytes change after the checksum was made. */
        memset(block.xy, 0x7F, sizeof block.xy / 2);
    }
    if (to_ecall == -1) {
        to_ecall = open(PATH_TRIGGER, O_RDWR);
    }
    int rc = to_ecall == -1 ? EBADF : devctl(to_ecall, DCMD_BX_BLOCK, &block, sizeof block, NULL);
    (void)reply;
    if (rc != EOK) {
        send_errors++;
        if (rc == EBADF || rc == ESRCH) { /* the call service restarted */
            close(to_ecall);
            to_ecall = -1;
        }
    } else {
        blocks_sent++;
    }
}

static void replay_once(void)
{
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    int n = 0;
    for (int i = 0; i < n_samples; i += BX_BLOCK_SAMPLES) {
        int count = n_samples - i < BX_BLOCK_SAMPLES ? n_samples - i : BX_BLOCK_SAMPLES;
        n++;
        send_block((const int16_t(*)[2])&pulse[i], count,
                   request.corrupt_every > 0 && n % request.corrupt_every == 0);
        next.tv_nsec += 10000000L;
        if (next.tv_nsec >= 1000000000L) {
            next.tv_nsec -= 1000000000L;
            next.tv_sec++;
        }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    }
}

static void *replayer(void *arg)
{
    (void)arg;
    for (;;) {
        struct _pulse p;
        if (MsgReceivePulse(chid, &p, sizeof p, NULL) != 0 || p.code != PULSE_REPLAY) {
            continue;
        }
        replays++;
        replay_once();
        if (request.second_after_ms > 0) {
            usleep((useconds_t)request.second_after_ms * 1000u);
            replay_once();
        }
    }
    return NULL;
}

static int rcm_devctl(unsigned dcmd, void *data, size_t in, size_t cap, size_t *out, uid_t uid)
{
    (void)cap;
    (void)out;
    (void)uid;
    if (dcmd != (unsigned)DCMD_BX_REPLAY || in < sizeof(bx_replay_t)) {
        return ENOSYS;
    }
    memcpy(&request, data, sizeof request);
    request.record[sizeof request.record - 1] = '\0';
    int rc = load(request.record);
    if (rc != EOK) {
        return rc;
    }
    return MsgSendPulse(coid, -1, PULSE_REPLAY, 0) == 0 ? EOK : errno;
}

static int rcm_text(char *buf, int cap)
{
    return snprintf(buf, (size_t)cap,
                    "rcm:      stand-in (replays real NHTSA records)\nrecord:   %s\nreplays:  %lu\nblocks:   %lu\nerrors:   %lu\n",
                    request.record[0] ? request.record : "none", replays, blocks_sent, send_errors);
}

int main(int argc, char **argv)
{
    int uid = BX_UID_RCM, opt;
    while ((opt = getopt(argc, argv, "d:u:")) != -1) {
        if (opt == 'd') directory = optarg;
        else if (opt == 'u') uid = atoi(optarg);
    }
    chid = ChannelCreate(_NTO_CHF_PRIVATE);
    coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);
    pthread_t thread;
    pthread_attr_t attr;
    struct sched_param sp;
    memset(&sp, 0, sizeof sp);
    sp.sched_priority = 62;
    pthread_attr_init(&attr);
    pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
    pthread_attr_setschedparam(&attr, &sp);
    if (chid == -1 || coid == -1 || pthread_create(&thread, &attr, replayer, NULL) != 0) {
        perror("rcmsim: replay thread");
        return 1;
    }
    if (rm_init() != 0 || rm_add(PATH_RCM, 0660, BX_UID_TECH, rcm_text, rcm_devctl) != 0) {
        perror("rcmsim: attach");
        return 1;
    }
    /* The replay thread already has its priority; nothing else is needed. */
    if (setgid(BX_GID_TRIGGER) != 0 || (uid != 0 && setuid((uid_t)uid) != 0)) {
        perror("rcmsim: drop privileges");
    }
    rm_run();
    return 0;
}
