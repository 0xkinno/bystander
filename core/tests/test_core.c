/* Unit, edge and property tests for the core. Each test is named for what it
 * proves. SPDX-License-Identifier: Apache-2.0 */
#include "bx/bx.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, checks, tests;
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
#define RUN(t) do { tests++; t(); } while (0)

/* A fixed generator, so every run of the property tests sees the same cases. */
static uint32_t rng_state = 2463534242u;
static uint32_t rng(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}
static int range(int lo, int hi)
{
    uint32_t r = rng();
    return (r % 8 == 0) ? lo : (r % 8 == 1) ? hi : lo + (int)(rng() % (uint32_t)(hi - lo + 1));
}

/* ---- Message ------------------------------------------------------------ */
static bx_msd_t sample_msd(void)
{
    bx_msd_t m;
    memset(&m, 0, sizeof m);
    m.message_id = 1;
    m.automatic = 1;
    m.position_trusted = 1;
    m.vehicle_type = BX_VEH_M1;
    strcpy(m.vin, "WVWZZZ3CZWE000001");
    m.propulsion = BX_PROP_GASOLINE | BX_PROP_ELECTRIC;
    m.timestamp = 1797126007u;
    m.latitude_mas = bx_deg_to_mas(53.8541);
    m.longitude_mas = bx_deg_to_mas(-9.2985);
    m.direction_2deg = 135;
    m.has_n1 = m.has_n2 = m.has_passengers = 1;
    m.n1_dlat = -20;
    m.n1_dlon = 31;
    m.n2_dlat = -512;
    m.n2_dlon = 511;
    m.passengers = 1;
    m.has_oad = 1;
    m.impact_location = BX_IMPACT_FRONT;
    m.dv_range_limit_kmh = 125;
    m.dvx_kmh = -45;
    m.dvy_kmh = 10;
    return m;
}

static void test_message_round_trips_and_matches_the_published_example(void)
{
    uint8_t buf[BX_MSD_MAX];
    bx_msd_t m = sample_msd(), back;
    int n = bx_msd_encode(&m, buf, sizeof buf);
    CHECK(n > 0 && n <= BX_MSD_MAX);
    CHECK(bx_msd_decode(buf, (size_t)n, &back) == 0);
    CHECK(memcmp(&m, &back, sizeof m) == 0);
    /* The worked example in Euro NCAP PC 201, annex A.2.4. */
    static const uint8_t published[5] = {0x08, 0x32, 0xD2, 0x84, 0x80};
    uint8_t oad[16];
    CHECK(bx_oad_encode(&m, oad, sizeof oad) == 5 && memcmp(oad, published, 5) == 0);
}

static void test_message_encoder_refuses_values_out_of_range(void)
{
    uint8_t buf[BX_MSD_MAX];
    bx_msd_t m = sample_msd();
    CHECK(bx_vin_valid("WVWZZZ3CZWE000001"));
    CHECK(!bx_vin_valid("WVWZZZ3CZWE00000I")); /* I is not in the alphabet */
    CHECK(!bx_vin_valid("SHORT"));
    m.vin[0] = 'O';
    CHECK(bx_msd_encode(&m, buf, sizeof buf) < 0);
    m = sample_msd();
    m.vehicle_type = 14;
    CHECK(bx_msd_encode(&m, buf, sizeof buf) < 0);
    m = sample_msd();
    m.dvx_kmh = 256;
    CHECK(bx_msd_encode(&m, buf, sizeof buf) < 0);
    m = sample_msd();
    CHECK(bx_msd_encode(&m, buf, 10) < 0);
}

static void random_msd(bx_msd_t *m, int present)
{
    static const char alphabet[] = "0123456789ABCDEFGHJKLMNPRSTUVWXYZ";
    memset(m, 0, sizeof *m);
    m->message_id = (uint8_t)range(0, 255);
    m->automatic = (uint8_t)range(0, 1);
    m->test_call = (uint8_t)range(0, 1);
    m->position_trusted = (uint8_t)range(0, 1);
    m->vehicle_type = (uint8_t)range(1, 13);
    for (int i = 0; i < 17; i++) {
        m->vin[i] = alphabet[range(0, (int)sizeof alphabet - 2)];
    }
    m->propulsion = (uint8_t)range(0, 63);
    m->timestamp = rng();
    m->latitude_mas = (int32_t)rng();
    m->longitude_mas = (int32_t)rng();
    m->direction_2deg = (uint8_t)range(0, 255);
    if (present & 1) {
        m->has_n1 = 1;
        m->n1_dlat = (int16_t)range(-512, 511);
        m->n1_dlon = (int16_t)range(-512, 511);
    }
    if (present & 2) {
        m->has_n2 = 1;
        m->n2_dlat = (int16_t)range(-512, 511);
        m->n2_dlon = (int16_t)range(-512, 511);
    }
    if (present & 4) {
        m->has_passengers = 1;
        m->passengers = (uint8_t)range(0, 255);
    }
    if (present & 8) {
        m->has_oad = 1;
        m->impact_location = (uint8_t)range(0, 6);
        m->dv_range_limit_kmh = (uint8_t)range(100, 255);
        m->dvx_kmh = (int16_t)range(-255, 255);
        m->dvy_kmh = (int16_t)range(-255, 255);
        if (present & 16) {
            m->has_rollover = 1;
            m->rollover = (uint8_t)range(0, 1);
        }
    }
}

static void test_ten_thousand_random_messages_round_trip_with_every_optional_field(void)
{
    for (int i = 0; i < 10000; i++) {
        bx_msd_t m, back;
        uint8_t buf[BX_MSD_MAX];
        random_msd(&m, i % 32); /* every present and absent combination */
        int n = bx_msd_encode(&m, buf, sizeof buf);
        CHECK(n > 0);
        CHECK(n > 0 && bx_msd_decode(buf, (size_t)n, &back) == 0 && memcmp(&m, &back, sizeof m) == 0);
    }
}

static void test_message_decoder_refuses_truncated_and_random_bytes_without_crashing(void)
{
    uint8_t buf[BX_MSD_MAX];
    bx_msd_t m = sample_msd(), back;
    int n = bx_msd_encode(&m, buf, sizeof buf);
    for (int cut = 0; cut < n; cut++) {
        CHECK(bx_msd_decode(buf, (size_t)cut, &back) != 0);
    }
    for (int i = 0; i < 20000; i++) {
        uint8_t junk[BX_MSD_MAX];
        size_t len = rng() % BX_MSD_MAX;
        for (size_t k = 0; k < len; k++) {
            junk[k] = (uint8_t)rng();
        }
        (void)bx_msd_decode(junk, len, &back);
    }
}

/* ---- Trigger ------------------------------------------------------------ */
/* A square pulse of dv km/h lasting ms, along x (forward) or y. */
static int pulse(double dv_kmh, double ms, int lateral, double gap_ms, int repeats, int *impacts)
{
    static bx_trigger_t t;
    const double fs = 10000.0;
    bx_trigger_init(&t, fs);
    double a = -dv_kmh / 3.6 / (ms / 1000.0);
    int fired = 0;
    for (int r = 0; r < repeats; r++) {
        for (int i = 0; i < (int)(ms * fs / 1000); i++) {
            int rc = bx_trigger_step(&t, lateral ? 0 : a, lateral ? a : 0);
            fired += rc == 1;
        }
        for (int i = 0; i < (int)(gap_ms * fs / 1000); i++) {
            bx_trigger_step(&t, 0, 0);
        }
    }
    if (impacts) {
        *impacts = t.impacts;
    }
    return fired;
}

static void test_trigger_fires_at_8_1_and_not_at_7_9_kmh_in_150_ms(void)
{
    CHECK(pulse(7.9, 100, 0, 300, 1, NULL) == 0);
    CHECK(pulse(8.1, 100, 0, 300, 1, NULL) == 1);
}

static void test_the_same_speed_change_spread_over_400_ms_does_not_fire(void)
{
    CHECK(pulse(8.0, 400, 0, 300, 1, NULL) == 0);
    CHECK(pulse(8.1, 400, 0, 300, 1, NULL) == 0); /* braking */
    CHECK(pulse(100, 3000, 0, 300, 1, NULL) == 0);/* a full stop from speed */
}

static void test_a_purely_lateral_impact_fires(void)
{
    CHECK(pulse(8.1, 100, 1, 300, 1, NULL) == 1);
}

static void test_not_a_number_and_saturated_frames_are_refused(void)
{
    static bx_trigger_t t;
    bx_trigger_init(&t, 10000);
    CHECK(bx_trigger_step(&t, NAN, 0) == 0);
    CHECK(bx_trigger_step(&t, INFINITY, 0) == 0);
    for (int i = 0; i < 2000; i++) {
        CHECK(bx_trigger_step(&t, 1.0e9, 0) == 0);
    }
    CHECK(t.rejected == 2002 && t.fired_at < 0);
}

static void test_a_second_impact_3_s_later_is_counted_on_the_same_event(void)
{
    int impacts = 0;
    CHECK(pulse(20, 80, 0, 3000, 2, &impacts) == 1);
    CHECK(impacts == 2);
}

static void test_the_struck_side_follows_the_drivers_side(void)
{
    CHECK(bx_impact_from_dv(-40, 3, 1) == BX_IMPACT_FRONT);
    CHECK(bx_impact_from_dv(20, -2, 1) == BX_IMPACT_REAR);
    CHECK(bx_impact_from_dv(-2, 25, 1) == BX_IMPACT_DRIVER_SIDE);
    CHECK(bx_impact_from_dv(-2, -25, 1) == BX_IMPACT_OTHER_SIDE);
    /* The one vehicle both the guest and the lab describe. */
    const bx_vehicle_t *v = bx_vehicle_default();
    CHECK(v->driver_on_left == 1 && bx_vin_valid(v->vin) && v->vehicle_type == BX_VEH_M1);
    CHECK(bx_impact_from_dv(-2, 25, v->driver_on_left) == BX_IMPACT_DRIVER_SIDE);
}

/* ---- Injury estimate ---------------------------------------------------- */
static void test_injury_estimate_follows_the_published_model(void)
{
    bx_sev_in_t in = {30.0, BX_IMPACT_FRONT, 1, 0, 0};
    double p = bx_severity_probability(&in);
    double z = -15.208 + 3.603 * log(30.0) + 1.089 - 1.450;
    CHECK(fabs(p - 1.0 / (1.0 + exp(-z))) < 1e-12);
    bx_sev_in_t side = in;
    side.impact = BX_IMPACT_DRIVER_SIDE;
    CHECK(bx_severity_probability(&side) > p);
    in.all_belted = 0;
    CHECK(bx_severity_probability(&in) > p);
    in.delta_v_mph = 0;
    CHECK(bx_severity_probability(&in) == 0.0);
    CHECK(bx_severity_band(0.25) == BX_SEV_LIKELY);
    CHECK(bx_severity_band(0.06) == BX_SEV_POSSIBLE);
    CHECK(bx_severity_band(0.01) == BX_SEV_UNLIKELY);
}

/* ---- Journal ------------------------------------------------------------ */
typedef struct {
    uint8_t slot[2][BX_SLOT_SIZE];
    size_t tear_at; /* bytes that reach the medium before power is lost */
} mem_t;

static int mem_read(void *ctx, unsigned s, void *buf, size_t len)
{
    memcpy(buf, ((mem_t *)ctx)->slot[s], len);
    return 0;
}

static int mem_write(void *ctx, unsigned s, const void *buf, size_t len)
{
    mem_t *m = ctx;
    memcpy(m->slot[s], buf, m->tear_at < len ? m->tear_at : len);
    return 0;
}

static void two_records(mem_t *mem, bx_record_t *r)
{
    memset(mem, 0, sizeof *mem);
    mem->tear_at = BX_SLOT_SIZE;
    bx_journal_io_t io = {mem_read, mem_write, mem};
    memset(r, 0, sizeof *r);
    r->msd_len = 4;
    r->state = BX_ST_JOURNALLED;
    bx_journal_commit(&io, r);
    r->state = BX_ST_CALLING;
    bx_journal_commit(&io, r);
}

static void test_a_slot_write_cut_at_any_byte_leaves_a_loadable_record(void)
{
    static mem_t mem, copy;
    bx_record_t r, out;
    two_records(&mem, &r);
    for (size_t tear = 0; tear <= BX_SLOT_SIZE; tear++) {
        copy = mem;
        copy.tear_at = tear;
        bx_journal_io_t io = {mem_read, mem_write, &copy};
        bx_record_t next = r;
        next.state = BX_ST_DELIVERED;
        bx_journal_commit(&io, &next);
        CHECK(bx_journal_load(&io, &out, NULL) == 0);
        CHECK((out.seq == 2 && out.state == BX_ST_CALLING) || (out.seq == 3 && out.state == BX_ST_DELIVERED));
    }
}

static void test_the_newer_record_wins_when_the_sequence_number_wraps(void)
{
    static mem_t mem;
    bx_record_t r, out;
    two_records(&mem, &r);
    bx_journal_io_t io = {mem_read, mem_write, &mem};
    /* Put the last record before the wrap into both slots. */
    r.seq = UINT64_MAX;
    r.crc = bx_crc32(&r, offsetof(bx_record_t, crc));
    memcpy(mem.slot[0], &r, sizeof r);
    memcpy(mem.slot[1], &r, sizeof r);
    bx_record_t next = r;
    next.state = BX_ST_DELIVERED;
    CHECK(bx_journal_commit(&io, &next) == 0 && next.seq == 0);
    CHECK(bx_journal_load(&io, &out, NULL) == 0 && out.seq == 0 && out.state == BX_ST_DELIVERED);
}

static void test_two_corrupt_slots_read_as_empty_never_as_a_call(void)
{
    static mem_t mem;
    bx_record_t r, out;
    bx_journal_io_t io = {mem_read, mem_write, &mem};
    for (int i = 0; i < 2000; i++) {
        two_records(&mem, &r);
        for (int s = 0; s < 2; s++) {
            mem.slot[s][rng() % (offsetof(bx_record_t, crc) + 4)] ^= (uint8_t)(1u << (rng() % 8));
        }
        int rc = bx_journal_load(&io, &out, NULL);
        /* One flipped bit anywhere the checksum covers, or in it, is seen. */
        CHECK(rc == 1);
    }
}

/* ---- Call state machine and SIP ----------------------------------------- */
typedef struct {
    mem_t mem;
    char sent[BX_SIP_MAX];
    size_t sent_len;
    int sends;
    int journalled_before_first_send;
} rig_t;

static rig_t rig;

static int rig_send(void *ctx, const char *d, size_t len)
{
    rig_t *g = ctx;
    bx_record_t r;
    bx_journal_io_t io = {mem_read, mem_write, &g->mem};
    if (g->sends == 0) {
        g->journalled_before_first_send = bx_journal_load(&io, &r, NULL) == 0 && r.msd_len > 0;
    }
    memcpy(g->sent, d, len);
    g->sent[len < BX_SIP_MAX ? len : BX_SIP_MAX - 1] = 0;
    g->sent_len = len;
    g->sends++;
    return 0;
}

static void answer(bx_fsm_t *f, const char *incident, const char *ack, uint64_t now)
{
    char msg[600];
    int n = snprintf(msg, sizeof msg,
                     "SIP/2.0 200 OK\r\nCall-ID: %s@bystander\r\nCSeq: 1 INVITE\r\n\r\n"
                     "<ack received=\"%s\" ref=\"x\"/>", incident, ack);
    bx_fsm_receive(f, msg, (size_t)n, now);
}

static void rig_fsm(bx_fsm_t *f)
{
    bx_ops_t ops = {{mem_read, mem_write, &rig.mem}, rig_send, NULL, &rig};
    bx_fsm_init(f, &ops, "10.0.2.15", 5062, "+353000000000");
}

static void rig_reset(void)
{
    memset(&rig, 0, sizeof rig);
    rig.mem.tear_at = BX_SLOT_SIZE;
}

static const uint8_t incident[16] = {0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7,
                                     0xA8, 0xA9, 0xAA, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF};

static void test_the_call_is_written_down_before_the_first_send(void)
{
    static bx_fsm_t f;
    rig_reset();
    rig_fsm(&f);
    CHECK(bx_fsm_boot(&f, 0) == 0);
    bx_msd_t m = sample_msd();
    CHECK(bx_fsm_trigger(&f, &m, incident, 10) == 0);
    CHECK(rig.sends == 0 && f.state == BX_ST_JOURNALLED);
    bx_fsm_tick(&f, 10);
    CHECK(rig.sends == 1 && rig.journalled_before_first_send);
    CHECK(strncmp(rig.sent, "INVITE urn:service:sos.ecall.automatic SIP/2.0\r\n", 48) == 0);
    CHECK(strstr(rig.sent, "purpose=EmergencyCallData.eCall.MSD") != NULL);
    CHECK(strstr(rig.sent, "application/EmergencyCallData.eCall.MSD") != NULL);
    bx_fsm_tick(&f, 100);
    CHECK(rig.sends == 1);          /* back-off respected */
    bx_fsm_tick(&f, 600);
    CHECK(rig.sends == 2);
}

static void test_only_a_positive_acknowledgement_for_this_incident_delivers(void)
{
    static bx_fsm_t f;
    rig_reset();
    rig_fsm(&f);
    bx_msd_t m = sample_msd();
    bx_fsm_trigger(&f, &m, incident, 0);
    bx_fsm_tick(&f, 0);
    answer(&f, "ffffffffffffffffffffffffffffffff", "true", 1);
    CHECK(f.state != BX_ST_DELIVERED); /* another incident's answer */
    answer(&f, f.call.incident_hex, "false", 2);
    CHECK(f.state != BX_ST_DELIVERED);
    answer(&f, f.call.incident_hex, "true", 3);
    CHECK(f.state == BX_ST_DELIVERED);
}

static void test_a_second_impact_updates_the_message_not_the_incident(void)
{
    static bx_fsm_t f;
    rig_reset();
    rig_fsm(&f);
    bx_msd_t m = sample_msd(), back;
    bx_fsm_trigger(&f, &m, incident, 0);
    bx_fsm_tick(&f, 0);
    char first[33];
    memcpy(first, f.call.incident_hex, sizeof first);
    uint8_t other[16] = {1};
    bx_msd_t again = sample_msd();
    CHECK(bx_fsm_trigger(&f, &again, other, 3000) == 0);
    CHECK(strcmp(first, f.call.incident_hex) == 0);
    CHECK(bx_msd_decode(f.rec.msd, f.rec.msd_len, &back) == 0 && back.message_id == 2);
}

static void test_the_call_taker_can_ask_for_new_data(void)
{
    static bx_fsm_t f;
    rig_reset();
    rig_fsm(&f);
    bx_msd_t m = sample_msd(), back;
    bx_fsm_trigger(&f, &m, incident, 0);
    bx_fsm_tick(&f, 0);
    answer(&f, f.call.incident_hex, "true", 1);
    char info[500];
    int n = snprintf(info, sizeof info,
                     "INFO sip:car SIP/2.0\r\nVia: v\r\nCall-ID: %s@bystander\r\nCSeq: 9 INFO\r\n\r\n"
                     "<request action=\"send-data\" datatype=\"eCall.MSD\"/>", f.call.incident_hex);
    bx_fsm_receive(&f, info, (size_t)n, 6000);
    CHECK(bx_msd_decode(f.rec.msd, f.rec.msd_len, &back) == 0 && back.message_id == 2);
    CHECK(strncmp(rig.sent, "INFO ", 5) == 0);
    bx_fsm_tick(&f, 1 + BX_CLOSE_AFTER_MS);
    CHECK(f.state == BX_ST_CLOSED);
    rig_fsm(&f);
    CHECK(bx_fsm_boot(&f, 0) == 0); /* a closed incident is not repeated */
}

static void test_a_reset_at_every_state_boundary_keeps_one_incident_and_counts_attempts(void)
{
    /* stop: 0 journalled, 1 first send, 2 second send, 3 delivered */
    for (int stop = 0; stop < 4; stop++) {
        static bx_fsm_t f, g;
        rig_reset();
        rig_fsm(&f);
        bx_msd_t m = sample_msd();
        bx_fsm_trigger(&f, &m, incident, 0);
        if (stop >= 1) bx_fsm_tick(&f, 0);
        if (stop >= 2) bx_fsm_tick(&f, 600);
        if (stop >= 3) answer(&f, f.call.incident_hex, "true", 700);
        int before = rig.sends;
        for (int boot = 2; boot <= 3; boot++) { /* two resets in a row */
            rig_fsm(&g);
            CHECK(bx_fsm_boot(&g, 5000) == 1);
            CHECK(strcmp(g.call.incident_hex, f.call.incident_hex) == 0);
            if (stop >= 3) {
                CHECK(g.state == BX_ST_DELIVERED);
            } else {
                CHECK(g.rec.boots == (uint32_t)boot);
                bx_fsm_tick(&g, 5000);
                CHECK(g.rec.attempts == (uint32_t)(before + boot - 1));
            }
        }
        CHECK(stop < 3 || rig.sends == before); /* delivered is not sent again */
    }
}

static void test_without_a_journal_a_reset_loses_the_call(void)
{
    static bx_fsm_t f, g;
    rig_reset();
    rig_fsm(&f);
    f.journal_enabled = 0;
    bx_msd_t m = sample_msd();
    CHECK(bx_fsm_trigger(&f, &m, incident, 0) == 0);
    rig_fsm(&g);
    g.journal_enabled = 0;
    CHECK(bx_fsm_boot(&g, 100) == 0);
}

static void test_twenty_thousand_damaged_desk_messages_never_crash_and_are_never_wrongly_accepted(void)
{
    static const char id[] = "a0a1a2a3a4a5a6a7a8a9aaabacadaeaf";
    static const char *const seeds[] = {
        "SIP/2.0 200 OK\r\nCall-ID: a0a1a2a3a4a5a6a7a8a9aaabacadaeaf@bystander\r\nCSeq: 1 INVITE\r\n\r\n"
        "<ack received=\"true\" ref=\"x\"/>",
        "INVITE sip:car SIP/2.0\r\nCall-ID: a0a1a2a3a4a5a6a7a8a9aaabacadaeaf@bystander\r\nCSeq: 1 INVITE\r\n\r\n",
        "INFO sip:car SIP/2.0\r\nCall-ID: a0a1a2a3a4a5a6a7a8a9aaabacadaeaf@bystander\r\nCSeq: 2 INFO\r\n\r\n"
        "<request action=\"send-data\" datatype=\"eCall.MSD\"/>",
    };
    for (int i = 0; i < 20000; i++) {
        int which = i % 3;
        size_t len = strlen(seeds[which]);
        /* Exactly sized, so a read past the end is caught by the sanitizer. */
        char *msg = malloc(len);
        memcpy(msg, seeds[which], len);
        int flips = 1 + (int)(rng() % 6);
        for (int k = 0; k < flips; k++) {
            msg[rng() % len] = (char)rng();
        }
        size_t cut = (i % 4 == 0) ? rng() % len : len;
        bx_sip_kind_t got = bx_sip_parse(msg, cut, id);
        if (got == BX_SIP_OK_ACKED) {
            /* Accepted only if everything that makes it an acknowledgement is
             * still there. */
            CHECK(cut >= 11 && memcmp(msg, "SIP/2.0 200", 11) == 0);
        }
        CHECK(got != BX_SIP_OK_ACKED || which == 0);
        CHECK(bx_sip_parse(msg, cut, "00000000000000000000000000000000") != BX_SIP_OK_ACKED);
        char out[BX_SIP_MAX];
        (void)bx_sip_reply_ok(msg, cut, out, sizeof out);
        free(msg);
    }
    /* Cut anywhere before the acknowledgement is complete: never accepted. */
    size_t full = (size_t)(strstr(seeds[0], "\"true\"") + 6 - seeds[0]);
    for (size_t cut = 0; cut < full; cut++) {
        CHECK(bx_sip_parse(seeds[0], cut, id) != BX_SIP_OK_ACKED);
    }
}

int main(void)
{
    RUN(test_message_round_trips_and_matches_the_published_example);
    RUN(test_message_encoder_refuses_values_out_of_range);
    RUN(test_ten_thousand_random_messages_round_trip_with_every_optional_field);
    RUN(test_message_decoder_refuses_truncated_and_random_bytes_without_crashing);
    RUN(test_trigger_fires_at_8_1_and_not_at_7_9_kmh_in_150_ms);
    RUN(test_the_same_speed_change_spread_over_400_ms_does_not_fire);
    RUN(test_a_purely_lateral_impact_fires);
    RUN(test_not_a_number_and_saturated_frames_are_refused);
    RUN(test_a_second_impact_3_s_later_is_counted_on_the_same_event);
    RUN(test_the_struck_side_follows_the_drivers_side);
    RUN(test_injury_estimate_follows_the_published_model);
    RUN(test_a_slot_write_cut_at_any_byte_leaves_a_loadable_record);
    RUN(test_the_newer_record_wins_when_the_sequence_number_wraps);
    RUN(test_two_corrupt_slots_read_as_empty_never_as_a_call);
    RUN(test_the_call_is_written_down_before_the_first_send);
    RUN(test_only_a_positive_acknowledgement_for_this_incident_delivers);
    RUN(test_a_second_impact_updates_the_message_not_the_incident);
    RUN(test_the_call_taker_can_ask_for_new_data);
    RUN(test_a_reset_at_every_state_boundary_keeps_one_incident_and_counts_attempts);
    RUN(test_without_a_journal_a_reset_loses_the_call);
    RUN(test_twenty_thousand_damaged_desk_messages_never_crash_and_are_never_wrongly_accepted);
    printf("%d tests, %d checks, %d failures\n", tests, checks, failures);
    return failures ? 1 : 0;
}
