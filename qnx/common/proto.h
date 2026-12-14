/*
 * The device paths and devctl messages shared by Bystander's QNX processes.
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef BX_PROTO_H
#define BX_PROTO_H

#include <devctl.h>
#include <stdint.h>

#define PATH_TRIGGER "/dev/ecall/trigger"
#define PATH_STATUS "/dev/ecall/status"
#define PATH_INCIDENT "/dev/ecall/incident"
#define PATH_MODEM "/dev/modem0"
#define PATH_GNSS "/dev/gnss"
#define PATH_RCM "/dev/rcm"

/* One user per program. Paths are owned by the group of the program that may
 * command them, so file permissions say the same thing the security policy
 * enforces. */
#define BX_UID_ECALL 700
#define BX_UID_RCM 701
#define BX_UID_GNSS 702
#define BX_UID_MODEM 703
#define BX_UID_IVI 710
#define BX_UID_TECH 720
#define BX_GID_TRIGGER 750 /* the crash sensor and the technician */

#define BX_BLOCK_SAMPLES 100 /* 10 ms at 10 kHz */

/* rcmsim to ecalld: one block of accelerometer samples in 0.01 g. The CRC
 * covers everything before it, so a damaged frame is refused, not integrated. */
typedef struct {
    uint32_t sequence;
    uint16_t count;
    uint16_t fs_khz;
    int16_t xy[BX_BLOCK_SAMPLES][2];
    uint32_t crc;
} bx_block_t;

typedef struct {
    uint32_t dropped_blocks;
    uint32_t state;
} bx_block_reply_t;

#define BX_MODEM_MTU 2048

typedef struct {
    uint32_t len;
    char data[BX_MODEM_MTU];
} bx_datagram_t;

typedef struct {
    double latitude_deg, longitude_deg, heading_deg;
    double n1_latitude_deg, n1_longitude_deg;
    double n2_latitude_deg, n2_longitude_deg;
    int32_t trusted, have_recent;
} bx_gnss_t;

typedef struct {
    char record[64];       /* pulse file name under /proc/boot */
    int32_t corrupt_every; /* fault injection: damage every Nth block, 0 none */
    int32_t second_after_ms; /* fault injection: replay again after, 0 none */
} bx_replay_t;

#define DCMD_BX_BLOCK __DIOTF(_DCMD_MISC, 0x41, bx_block_t)
#define DCMD_BX_MANUAL __DION(_DCMD_MISC, 0x42)
#define DCMD_BX_SEND __DIOT(_DCMD_MISC, 0x43, bx_datagram_t)
#define DCMD_BX_RECV __DIOF(_DCMD_MISC, 0x44, bx_datagram_t)
#define DCMD_BX_FIX __DIOF(_DCMD_MISC, 0x45, bx_gnss_t)
#define DCMD_BX_REPLAY __DIOT(_DCMD_MISC, 0x46, bx_replay_t)

#endif
