/* See rm.h. SPDX-License-Identifier: Apache-2.0 */
#include <devctl.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct node;
#define IOFUNC_ATTR_T struct node
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <secpol/secpol.h>

#include "rm.h"

#define MSG_MAX 4096
#define TEXT_MAX 4096
#define MAX_NODES 6

struct node {
    iofunc_attr_t attr; /* must be first: iofunc works on it */
    rm_text_fn text;
    rm_devctl_fn devctl;
};

static struct node nodes[MAX_NODES];
static int n_nodes;
static dispatch_t *dpp;
static resmgr_connect_funcs_t connect_funcs;
static resmgr_io_funcs_t io_funcs;
static rm_tick_fn tick_fn;

static int io_read(resmgr_context_t *ctp, io_read_t *msg, iofunc_ocb_t *ocb)
{
    static char text[TEXT_MAX];
    int status = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (status != EOK) {
        return status;
    }
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) {
        return ENOSYS;
    }
    struct node *node = ocb->attr;
    int len = node->text ? node->text(text, sizeof text) : 0;
    if (len < 0 || len >= (int)sizeof text) {
        len = (int)strlen(text);
    }
    size_t off = (size_t)ocb->offset;
    size_t n = off < (size_t)len ? (size_t)len - off : 0;
    if (n > msg->i.nbytes) {
        n = msg->i.nbytes;
    }
    _IO_SET_READ_NBYTES(ctp, n);
    if (n == 0) {
        return _RESMGR_NPARTS(0);
    }
    ocb->offset += (off_t)n;
    SETIOV(ctp->iov, text + off, n);
    return _RESMGR_NPARTS(1);
}

static int io_devctl(resmgr_context_t *ctp, io_devctl_t *msg, iofunc_ocb_t *ocb)
{
    int status = iofunc_devctl_default(ctp, msg, ocb);
    if (status != _RESMGR_DEFAULT) {
        return status;
    }
    struct node *node = ocb->attr;
    if (!node->devctl) {
        return ENOSYS;
    }
    /* Only an opener with write access may command. */
    if (!(ocb->ioflag & _IO_FLAG_WR)) {
        return EPERM;
    }
    struct _client_info info;
    if (ConnectClientInfo(ctp->info.scoid, &info, 0) == -1) {
        return errno;
    }
    void *data = _DEVCTL_DATA(msg->i);
    size_t in_bytes = msg->i.nbytes;
    size_t cap = MSG_MAX - sizeof msg->i;
    size_t received = (size_t)ctp->info.srcmsglen > sizeof msg->i
                          ? (size_t)ctp->info.srcmsglen - sizeof msg->i : 0;
    int to_device = (msg->i.dcmd & DEVDIR_TO) != 0;
    if (to_device && (in_bytes > cap || received < in_bytes)) {
        return EMSGSIZE;
    }
    size_t out_bytes = 0;
    status = node->devctl((unsigned)msg->i.dcmd, data, to_device ? in_bytes : 0, cap,
                          &out_bytes, info.cred.euid);
    if (status != EOK) {
        return status;
    }
    memset(&msg->o, 0, sizeof msg->o);
    msg->o.nbytes = (uint32_t)out_bytes;
    return _RESMGR_PTR(ctp, &msg->o, sizeof msg->o + out_bytes);
}

static int on_pulse(message_context_t *ctp, int code, unsigned flags, void *handle)
{
    (void)ctp;
    (void)code;
    (void)flags;
    (void)handle;
    if (tick_fn) {
        tick_fn();
    }
    return 0;
}

int rm_init(void)
{
    dpp = dispatch_create_channel(-1, DISPATCH_FLAG_NOLOCK);
    if (!dpp) {
        return -1;
    }
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
    io_funcs.read = io_read;
    io_funcs.devctl = io_devctl;
    return 0;
}

int rm_add(const char *path, mode_t mode, gid_t gid, rm_text_fn text, rm_devctl_fn devctl)
{
    if (n_nodes >= MAX_NODES) {
        return -1;
    }
    struct node *node = &nodes[n_nodes++];
    resmgr_attr_t attr;
    memset(&attr, 0, sizeof attr);
    attr.nparts_max = 1;
    attr.msg_max_size = MSG_MAX;
    iofunc_attr_init(&node->attr, S_IFCHR | mode, NULL, NULL);
    node->attr.gid = gid;
    node->text = text;
    node->devctl = devctl;
    return secpol_resmgr_attach(NULL, dpp, &attr, path, _FTYPE_ANY, 0, &connect_funcs, &io_funcs,
                                &node->attr, 0) == -1 ? -1 : 0;
}

int rm_every(int period_ms, int priority, rm_tick_fn tick)
{
    int code = pulse_attach(dpp, MSG_FLAG_ALLOC_PULSE, 0, on_pulse, NULL);
    int coid = message_connect(dpp, MSG_FLAG_SIDE_CHANNEL);
    if (code == -1 || coid == -1) {
        return -1;
    }
    struct sigevent event;
    SIGEV_PULSE_INIT(&event, coid, priority, code, 0);
    timer_t timer;
    if (timer_create(CLOCK_MONOTONIC, &event, &timer) == -1) {
        return -1;
    }
    struct itimerspec spec;
    memset(&spec, 0, sizeof spec);
    spec.it_value.tv_nsec = (long)period_ms * 1000000L;
    spec.it_interval = spec.it_value;
    tick_fn = tick;
    return timer_settime(timer, 0, &spec, NULL);
}

void rm_run(void)
{
    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    if (!ctp) {
        perror("dispatch_context_alloc");
        exit(1);
    }
    for (;;) {
        dispatch_context_t *next = dispatch_block(ctp);
        if (next) {
            ctp = next;
            dispatch_handler(ctp);
        }
    }
}
