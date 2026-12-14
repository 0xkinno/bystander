/* Two-slot crash journal. SPDX-License-Identifier: Apache-2.0 */
#include "bx/bx.h"

#include <stddef.h>
#include <string.h>

_Static_assert(sizeof(bx_record_t) <= BX_SLOT_SIZE, "a record must fit one slot");

static int record_ok(const bx_record_t *r)
{
    return r->magic == BX_JOURNAL_MAGIC && r->version == 1 && r->msd_len <= BX_MSD_MAX &&
           r->state <= BX_ST_CLOSED && r->crc == bx_crc32(r, offsetof(bx_record_t, crc));
}

static int read_slot(const bx_journal_io_t *io, unsigned slot, bx_record_t *out)
{
    uint8_t raw[BX_SLOT_SIZE];
    if (io->read(io->ctx, slot, raw, sizeof raw) != 0) {
        return -1;
    }
    memcpy(out, raw, sizeof *out);
    return record_ok(out) ? 1 : 0;
}

int bx_journal_load(const bx_journal_io_t *io, bx_record_t *out, int *slot_out)
{
    bx_record_t r[2];
    int a = read_slot(io, 0, &r[0]);
    int b = read_slot(io, 1, &r[1]);
    int pick = -1;
    if (a == 1 && b == 1) {
        /* Serial number arithmetic: the newer slot stays newer when the
         * counter wraps. */
        pick = (int64_t)(r[1].seq - r[0].seq) > 0 ? 1 : 0;
    } else if (a == 1) {
        pick = 0;
    } else if (b == 1) {
        pick = 1;
    }
    if (pick < 0) {
        return (a < 0 && b < 0) ? -1 : 1;
    }
    *out = r[pick];
    if (slot_out) {
        *slot_out = pick;
    }
    return 0;
}

int bx_journal_commit(const bx_journal_io_t *io, bx_record_t *rec)
{
    bx_record_t newest;
    uint8_t raw[BX_SLOT_SIZE];
    int slot = -1;
    uint64_t seq = 1;
    if (bx_journal_load(io, &newest, &slot) == 0) {
        seq = newest.seq + 1;
    }
    unsigned target = slot == 0 ? 1u : 0u;

    rec->magic = BX_JOURNAL_MAGIC;
    rec->version = 1;
    rec->seq = seq;
    rec->crc = bx_crc32(rec, offsetof(bx_record_t, crc));
    memset(raw, 0, sizeof raw);
    memcpy(raw, rec, sizeof *rec);
    return io->write(io->ctx, target, raw, sizeof raw);
}
