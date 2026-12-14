/*
 * modemd: the modem stand-in and the only way out of the car for emergency
 * traffic. It owns one UDP socket to the desk and serves /dev/modem0.
 * SPDX-License-Identifier: Apache-2.0
 *
 *   modemd [-h desk-address] [-p desk-port] [-l local-port] [-u uid]
 */
#include <arpa/inet.h>
#include <ha/ham.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include "bx/bx.h"
#include "proto.h"
#include "rm.h"
#include "util.h"

static int sock = -1;
static struct sockaddr_in desk;
static unsigned long sent, received, send_errors;

static int modem_devctl(unsigned dcmd, void *data, size_t in, size_t cap, size_t *out, uid_t uid)
{
    (void)uid;
    bx_datagram_t *d = data;
    if (dcmd == (unsigned)DCMD_BX_SEND) {
        if (in < sizeof d->len || d->len > BX_MODEM_MTU || d->len > in - sizeof d->len) {
            return EINVAL;
        }
        if (sendto(sock, d->data, d->len, 0, (struct sockaddr *)&desk, sizeof desk) != (ssize_t)d->len) {
            send_errors++;
            return EIO;
        }
        sent++;
        return EOK;
    }
    if (dcmd == (unsigned)DCMD_BX_RECV) {
        if (cap < sizeof *d) {
            return EMSGSIZE;
        }
        struct sockaddr_in from;
        socklen_t from_len = sizeof from;
        ssize_t n = recvfrom(sock, d->data, sizeof d->data, MSG_DONTWAIT, (struct sockaddr *)&from, &from_len);
        /* Only the desk may speak to the car. */
        if (n > 0 && (from.sin_addr.s_addr != desk.sin_addr.s_addr || from.sin_port != desk.sin_port)) {
            n = 0;
        }
        d->len = n > 0 ? (uint32_t)n : 0;
        received += n > 0;
        *out = sizeof d->len + d->len;
        return EOK;
    }
    return ENOSYS;
}

static int modem_text(char *buf, int cap)
{
    return snprintf(buf, (size_t)cap, "modem:    stand-in (UDP)\ndesk:     %s:%u\nsent:     %lu\nreceived: %lu\nerrors:   %lu\n",
                    inet_ntoa(desk.sin_addr), (unsigned)ntohs(desk.sin_port), sent, received, send_errors);
}

static void beat(void)
{
    ham_heartbeat();
}

int main(int argc, char **argv)
{
    const char *host = "10.0.2.2";
    int port = 5060, local = 5062, uid = BX_UID_MODEM, opt;
    mode_t mode = 0660;
    while ((opt = getopt(argc, argv, "h:p:l:u:w")) != -1) {
        if (opt == 'w') mode = 0666; /* test only, as in ecalld */
        if (opt == 'h') host = optarg;
        else if (opt == 'p') port = atoi(optarg);
        else if (opt == 'l') local = atoi(optarg);
        else if (opt == 'u') uid = atoi(optarg);
    }

    struct sockaddr_in me;
    memset(&me, 0, sizeof me);
    me.sin_family = AF_INET;
    me.sin_port = htons((uint16_t)local);
    desk.sin_family = AF_INET;
    desk.sin_port = htons((uint16_t)port);
    if (inet_pton(AF_INET, host, &desk.sin_addr) != 1) {
        fprintf(stderr, "modemd: bad desk address %s\n", host);
        return 1;
    }
    /* The network stack may still be coming up this early in the boot. */
    for (int i = 0; i < 6000 && sock == -1; i++) {
        int s = socket(AF_INET, SOCK_DGRAM, 0);
        if (s != -1 && bind(s, (struct sockaddr *)&me, sizeof me) == 0) {
            sock = s;
            break;
        }
        if (s != -1) {
            close(s);
        }
        usleep(10000);
    }
    if (sock == -1) {
        perror("modemd: socket");
        return 1;
    }

    if (rm_init() != 0 || rm_add(PATH_MODEM, mode, BX_UID_ECALL, modem_text, modem_devctl) != 0) {
        perror("modemd: attach");
        return 1;
    }
    /* Watched by the High Availability Manager when it is running. */
    if (ham_attach_self("modemd", HAMHBEATMIN, 2, 3, 0) != NULL) {
        rm_every(100, 58, beat);
    }
    if (drop_and_lock((uid_t)uid) != 0) {
        perror("modemd: drop privileges");
    }
    rm_run();
    return 0;
}
