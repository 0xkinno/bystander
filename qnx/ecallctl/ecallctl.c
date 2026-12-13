/*
 * ecallctl: the technician's and tester's tool.
 *
 *   ecallctl status | incident
 *   ecallctl manual-sos
 *   ecallctl replay RECORD [--corrupt N] [--again MS]
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "proto.h"
#include "util.h"

static int cat(const char *path)
{
    char buf[4096];
    int fd = open(path, O_RDONLY);
    if (fd == -1) {
        fprintf(stderr, "ecallctl: %s: %s\n", path, strerror(errno));
        return 1;
    }
    ssize_t n;
    while ((n = read(fd, buf, sizeof buf)) > 0) {
        fwrite(buf, 1, (size_t)n, stdout);
    }
    close(fd);
    return 0;
}

static int command(const char *path, int dcmd, void *data, size_t len)
{
    int fd = open(path, O_RDWR);
    if (fd == -1) {
        fprintf(stderr, "ecallctl: %s: %s\n", path, strerror(errno));
        return 1;
    }
    int rc = devctl(fd, dcmd, data, len, NULL);
    close(fd);
    if (rc != EOK) {
        fprintf(stderr, "ecallctl: %s: %s\n", path, strerror(rc));
        return 1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *what = argc > 1 ? argv[1] : "status";
    if (strcmp(what, "status") == 0) {
        return cat(PATH_STATUS);
    }
    if (strcmp(what, "incident") == 0) {
        return cat(PATH_INCIDENT);
    }
    if (strcmp(what, "manual-sos") == 0) {
        return command(PATH_TRIGGER, DCMD_BX_MANUAL, NULL, 0);
    }
    if (strcmp(what, "replay") == 0 && argc > 2) {
        bx_replay_t r;
        memset(&r, 0, sizeof r);
        snprintf(r.record, sizeof r.record, "%s", argv[2]);
        for (int i = 3; i + 1 < argc; i += 2) {
            if (strcmp(argv[i], "--corrupt") == 0) r.corrupt_every = atoi(argv[i + 1]);
            if (strcmp(argv[i], "--again") == 0) r.second_after_ms = atoi(argv[i + 1]);
        }
        return command(PATH_RCM, DCMD_BX_REPLAY, &r, sizeof r);
    }
    fprintf(stderr, "usage: ecallctl status|incident|manual-sos|replay RECORD [--corrupt N] [--again MS]\n");
    return 2;
}
