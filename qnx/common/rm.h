/*
 * A small single-threaded resource manager: several paths on one dispatch
 * loop, each with a text view for read() and a devctl() handler, plus one
 * periodic pulse delivered into the same loop. One thread means no locks, and
 * that thread runs at the priority of whichever client it is serving.
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef BX_RM_H
#define BX_RM_H

#include <stddef.h>
#include <sys/types.h>

typedef int (*rm_devctl_fn)(unsigned dcmd, void *data, size_t in_bytes, size_t cap,
                            size_t *out_bytes, uid_t client_uid);
typedef int (*rm_text_fn)(char *buf, int cap);
typedef void (*rm_tick_fn)(void);

int rm_init(void);
/* gid owns the path. With a security policy on the image, secpol_resmgr_attach
 * also applies the policy's mount_point rules to it. */
int rm_add(const char *path, mode_t mode, gid_t gid, rm_text_fn text, rm_devctl_fn devctl);
int rm_every(int period_ms, int priority, rm_tick_fn tick);
void rm_run(void); /* never returns */

#endif
