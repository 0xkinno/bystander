/*
 * The call state machine. The rule it exists to keep: nothing is sent before
 * it is written down, and whatever is written down and not yet closed is sent
 * again, as the same incident, by whichever boot reads it.
 * SPDX-License-Identifier: Apache-2.0
 */
#include "bx/bx.h"

#include <stdio.h>
#include <string.h>

const char *bx_state_name(bx_state_t s)
{
    static const char *const names[] = {"ARMED", "JOURNALLED", "CALLING", "RETRY_WAIT",
                                        "DELIVERED", "CLOSED"};
    return (unsigned)s <= BX_ST_CLOSED ? names[s] : "UNKNOWN";
}

static void note(bx_fsm_t *f, const char *what, const char *detail)
{
    if (f->ops.event) {
        f->ops.event(f->ops.ctx, what, detail ? detail : "");
    }
}

static void commit(bx_fsm_t *f, bx_state_t state)
{
    f->state = state;
    f->rec.state = (uint32_t)state;
    if (!f->journal_enabled) {
        return;
    }
    if (bx_journal_commit(&f->ops.journal, &f->rec) != 0) {
        note(f, "journal_write_failed", bx_state_name(state));
    }
}

static void load_call(bx_fsm_t *f)
{
    bx_msd_t m;
    bx_hex(f->rec.incident_id, 16, f->call.incident_hex);
    if (bx_msd_decode(f->rec.msd, f->rec.msd_len, &m) == 0) {
        f->call.automatic = m.automatic;
        f->call.latitude_deg = bx_mas_to_deg(m.latitude_mas);
        f->call.longitude_deg = bx_mas_to_deg(m.longitude_mas);
    }
}

void bx_fsm_init(bx_fsm_t *f, const bx_ops_t *ops, const char *local_ip, int local_port,
                 const char *caller)
{
    memset(f, 0, sizeof *f);
    f->ops = *ops;
    f->call.local_ip = local_ip;
    f->call.local_port = local_port;
    f->call.caller = caller;
    f->state = BX_ST_ARMED;
    f->journal_enabled = 1;
}

static void send_invite(bx_fsm_t *f, uint64_t now_ms)
{
    char buf[BX_SIP_MAX];
    char detail[48];
    f->rec.attempts++;
    f->call.cseq = f->rec.attempts;
    commit(f, BX_ST_CALLING);
    int n = bx_sip_invite(&f->call, f->rec.msd, f->rec.msd_len, buf, sizeof buf);
    snprintf(detail, sizeof detail, "attempt %u", (unsigned)f->rec.attempts);
    if (n > 0 && f->ops.send(f->ops.ctx, buf, (size_t)n) == 0) {
        note(f, "invite_sent", detail);
    } else {
        note(f, "invite_send_failed", detail);
    }
    f->next_try_ms = now_ms + f->backoff_ms;
    f->backoff_ms = f->backoff_ms * 2 > BX_RETRY_CAP_MS ? BX_RETRY_CAP_MS : f->backoff_ms * 2;
}

int bx_fsm_boot(bx_fsm_t *f, uint64_t now_ms)
{
    bx_record_t r;
    if (!f->journal_enabled || bx_journal_load(&f->ops.journal, &r, NULL) != 0) {
        note(f, "armed", "no open incident");
        return 0;
    }
    if (r.state == BX_ST_CLOSED || r.msd_len == 0) {
        note(f, "armed", "last incident closed");
        return 0;
    }
    f->rec = r;
    f->have_record = 1;
    f->resumed = 1;
    f->rec.boots++;
    load_call(f);
    f->backoff_ms = BX_RETRY_FIRST_MS;
    f->next_try_ms = now_ms;
    if (r.state == BX_ST_DELIVERED) {
        f->state = BX_ST_DELIVERED;
        f->delivered_ms = now_ms;
        note(f, "resumed", "already delivered");
    } else {
        commit(f, BX_ST_RETRY_WAIT);
        note(f, "resumed", f->call.incident_hex);
    }
    return 1;
}

int bx_fsm_trigger(bx_fsm_t *f, bx_msd_t *msd, const uint8_t incident_id[16], uint64_t now_ms)
{
    uint8_t enc[BX_MSD_MAX];
    int update = f->have_record && f->state != BX_ST_CLOSED && f->state != BX_ST_ARMED;
    if (update) {
        bx_msd_t old;
        if (bx_msd_decode(f->rec.msd, f->rec.msd_len, &old) == 0) {
            msd->message_id = (uint8_t)(old.message_id + 1);
            msd->automatic |= old.automatic; /* an automatic call stays automatic */
        }
    } else {
        msd->message_id = 1;
    }
    int n = bx_msd_encode(msd, enc, sizeof enc);
    if (n < 0) {
        note(f, "msd_encode_failed", "");
        return -1;
    }
    if (!update) {
        memset(&f->rec, 0, sizeof f->rec);
        memcpy(f->rec.incident_id, incident_id, 16);
        f->rec.boots = 1;
        f->rec.trigger_unix = msd->timestamp;
        f->have_record = 1;
        f->resumed = 0;
    }
    memcpy(f->rec.msd, enc, (size_t)n);
    f->rec.msd_len = (uint16_t)n;
    load_call(f);
    commit(f, BX_ST_JOURNALLED);
    note(f, update ? "incident_updated" : "journalled", f->call.incident_hex);
    f->backoff_ms = BX_RETRY_FIRST_MS;
    f->next_try_ms = now_ms;
    return 0;
}

int bx_fsm_refine(bx_fsm_t *f, bx_msd_t *msd)
{
    uint8_t enc[BX_MSD_MAX];
    bx_msd_t old;
    if (f->state != BX_ST_JOURNALLED || f->rec.attempts != 0 ||
        bx_msd_decode(f->rec.msd, f->rec.msd_len, &old) != 0) {
        return -1;
    }
    msd->message_id = old.message_id;
    msd->automatic |= old.automatic;
    int n = bx_msd_encode(msd, enc, sizeof enc);
    if (n < 0) {
        return -1;
    }
    memcpy(f->rec.msd, enc, (size_t)n);
    f->rec.msd_len = (uint16_t)n;
    load_call(f);
    commit(f, BX_ST_JOURNALLED);
    return 0;
}

void bx_fsm_tick(bx_fsm_t *f, uint64_t now_ms)
{
    switch (f->state) {
    case BX_ST_JOURNALLED:
    case BX_ST_RETRY_WAIT:
    case BX_ST_CALLING:
        if (now_ms >= f->next_try_ms) {
            send_invite(f, now_ms);
        }
        break;
    case BX_ST_DELIVERED:
        if (now_ms - f->delivered_ms >= BX_CLOSE_AFTER_MS) {
            commit(f, BX_ST_CLOSED);
            note(f, "closed", f->call.incident_hex);
        }
        break;
    default:
        break;
    }
}

void bx_fsm_receive(bx_fsm_t *f, const char *datagram, size_t len, uint64_t now_ms)
{
    if (!f->have_record) {
        return;
    }
    char buf[BX_SIP_MAX];
    int n;
    switch (bx_sip_parse(datagram, len, f->call.incident_hex)) {
    case BX_SIP_OK_ACKED:
        if (f->state != BX_ST_DELIVERED && f->state != BX_ST_CLOSED) {
            f->delivered_ms = now_ms;
            commit(f, BX_ST_DELIVERED);
            note(f, "delivered", "200 OK, MSD acknowledged");
        }
        break;
    case BX_SIP_OK_NOT_ACKED:
    case BX_SIP_MSD_REFUSED:
        note(f, "not_acknowledged", "will send again");
        break;
    case BX_SIP_REQUEST_MSD: {
        bx_msd_t m;
        uint8_t enc[BX_MSD_MAX];
        n = bx_sip_reply_ok(datagram, len, buf, sizeof buf);
        if (n > 0) {
            f->ops.send(f->ops.ctx, buf, (size_t)n);
        }
        if (bx_msd_decode(f->rec.msd, f->rec.msd_len, &m) != 0) {
            break;
        }
        m.message_id++;
        int len_msd = bx_msd_encode(&m, enc, sizeof enc);
        if (len_msd < 0) {
            break;
        }
        memcpy(f->rec.msd, enc, (size_t)len_msd);
        f->rec.msd_len = (uint16_t)len_msd;
        commit(f, f->state);
        f->call.cseq = f->rec.attempts + m.message_id;
        n = bx_sip_info_msd(&f->call, f->rec.msd, f->rec.msd_len, buf, sizeof buf);
        if (n > 0 && f->ops.send(f->ops.ctx, buf, (size_t)n) == 0) {
            note(f, "new_msd_sent", "requested by the call-taker");
        }
        break;
    }
    case BX_SIP_BYE:
        n = bx_sip_reply_ok(datagram, len, buf, sizeof buf);
        if (n > 0) {
            f->ops.send(f->ops.ctx, buf, (size_t)n);
        }
        commit(f, BX_ST_CLOSED);
        note(f, "closed", "ended by the desk");
        break;
    default:
        break;
    }
}
