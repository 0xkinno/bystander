/* Shared start-up helpers. SPDX-License-Identifier: Apache-2.0 */
#ifndef BX_UTIL_H
#define BX_UTIL_H

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/neutrino.h>
#include <sys/procmgr.h>
#include <time.h>
#include <unistd.h>

static inline uint64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u;
}

/* Gives up root, then gives up every ability and locks that choice. Call only
 * after all paths are attached and all resources are open. */
static inline int drop_and_lock(uid_t uid)
{
    if (uid != 0 && getuid() == 0 && (setgid(uid) != 0 || setuid(uid) != 0)) {
        return -1;
    }
    return procmgr_ability(0,
                           PROCMGR_ADN_ROOT | PROCMGR_ADN_NONROOT | PROCMGR_AOP_DENY | PROCMGR_AOP_LOCK |
                               PROCMGR_AID_EOL);
}

/* Waits for a path another component attaches. */
static inline int open_wait(const char *path, int flags, int seconds)
{
    for (int i = 0; i < seconds * 100; i++) {
        int fd = open(path, flags);
        if (fd != -1) {
            return fd;
        }
        struct timespec pause = {0, 10000000};
        nanosleep(&pause, NULL);
    }
    return -1;
}

#endif
