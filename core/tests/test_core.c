/* Unit, edge and property tests for the core. SPDX-License-Identifier: Apache-2.0 */
#include "bx/bx.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, checks;
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

#define G 9.80665

/* ---- MSD ---------------------------------------------------------------- */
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

static void test_msd(void)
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

    CHECK(bx_vin_valid("WVWZZZ3CZWE000001"));
    CHECK(!bx_vin_valid("WVWZZZ3CZWE00000I")); /* I is not in the alphabet */
    CHECK(!bx_vin_valid("SHORT"));
    m.vin[0] = 'O';
    CHECK(bx_msd_encode(&m, buf, sizeof buf) < 0);
    m = sample_msd();
    m.vehicle_type = 14;
    CHECK(bx_msd_encode(&m, buf, sizeof buf) < 0);
    m = sample_msd();
    CHECK(bx_msd_encode(&m, buf, 10) < 0);

    /* Truncated and corrupted input must be refused, never crash. */
    m = sample_msd();
    n = bx_msd_encode(&m, buf, sizeof buf);
    for (int cut = 0; cut < n; cut++) {
        CHECK(bx_msd_decode(buf, (size_t)cut, &back) != 0);
    }
    srand(7);
    for (int i = 0; i < 20000; i++) {
        uint8_t junk[BX_MSD_MAX];
        size_t len = (size_t)(rand() % BX_MSD_MAX);
        for (size_t k = 0; k < len; k++) {
            junk[k] = (uint8_t)rand();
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

static void test_trigger(void)
{
    CHECK(pulse(7.9, 100, 0, 300, 1, NULL) == 0);
    CHECK(pulse(8.1, 100, 0, 300, 1, NULL) == 1);
    CHECK(pulse(8.1, 100, 1, 300, 1, NULL) == 1);
    CHECK(pulse(8.1, 400, 0, 300, 1, NULL) == 0); /* too slow: braking */
    CHECK(pulse(100, 3000, 0, 300, 1, NULL) == 0);/* a full stop from speed */
    int impacts = 0;
    CHECK(pulse(20, 80, 0, 3000, 2, &impacts) == 1);
    CHECK(impacts == 2);

    static bx_trigger_t t;
    bx_trigger_init(&t, 10000);
    CHECK(bx_trigger_step(&t, NAN, 0) == 0);
    CHECK(bx_trigger_step(&t, INFINITY, 0) == 0);
    for (int i = 0; i < 2000; i++) {
        CHECK(bx_trigger_step(&t, 1.0e9, 0) == 0); /* saturated garbage */
    }
    CHECK(t.rejected == 2002 && t.fired_at < 0);

    CHECK(bx_impact_from_dv(-40, 3, 1) == BX_IMPACT_FRONT);
    CHECK(bx_impact_from_dv(20, -2, 1) == BX_IMPACT_REAR);
    CHECK(bx_impact_from_dv(-2, 25, 1) == BX_IMPACT_DRIVER_SIDE);
    CHECK(bx_impact_from_dv(-2, -25, 1) == BX_IMPACT_OTHER_SIDE);
}

/* ---- Severity ----------------------------------------------------------- */
static void test_severity(void)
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

static void test_journal(void)
{
    static mem_t mem;
    memset(&mem, 0, sizeof mem);
    mem.tear_at = BX_SLOT_SIZE;
    bx_journal_io_t io = {mem_read, mem_write, &mem};
    bx_record_t r, out;
    CHECK(bx_journal_load(&io, &out, NULL) == 1);

    memset(&r, 0, sizeof r);
    r.msd_len = 4;
    r.state = BX_ST_JOURNALLED;
    CHECK(bx_journal_commit(&io, &r) == 0);
    r.state = BX_ST_CALLING;
    CHECK(bx_journal_commit(&io, &r) == 0);
    CHECK(bx_journal_load(&io, &out, NULL) == 0 && out.seq == 2 && out.state == BX_ST_CALLING);

    /* Tear the next write at every byte: the last good record must survive,
     * or the new one must be complete. Never anything else. */
    for (size_t tear = 0; tear <= sizeof(bx_record_t) + 8; tear++) {
        static mem_t copy;
        copy = mem;
        copy.tear_at = tear;
        bx_journal_io_t cio = {mem_read, mem_write, &copy};
        bx_record_t next = r;
        next.state = BX_ST_DELIVERED;
        bx_journal_commit(&cio, &next);
        CHECK(bx_journal_load(&cio, &out, NULL) == 0);
        CHECK((out.seq == 2 && out.state == BX_ST_CALLING) || (out.seq == 3 && out.state == BX_ST_DELIVERED));
    }
}

/* ---- State machine and SIP ---------------------------------------------- */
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
    g->sent[len] = 0;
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

static void test_fsm(void)
{
    static bx_fsm_t f, g;
    memset(&rig, 0, sizeof rig);
    rig.mem.tear_at = BX_SLOT_SIZE;
    uint8_t id[16];
    for (int i = 0; i < 16; i++) {
        id[i] = (uint8_t)(0xA0 + i);
    }
    rig_fsm(&f);
    CHECK(bx_fsm_boot(&f, 0) == 0);
    bx_msd_t m = sample_msd();
    CHECK(bx_fsm_trigger(&f, &m, id, 10) == 0);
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

    /* Reset: a new instance reads the journal and sends the same incident. */
    rig_fsm(&g);
    CHECK(bx_fsm_boot(&g, 5000) == 1);
    CHECK(strcmp(g.call.incident_hex, f.call.incident_hex) == 0);
    bx_fsm_tick(&g, 5000);
    CHECK(rig.sends == 3 && g.rec.attempts == 3 && g.rec.boots == 2);

    answer(&g, "ffffffffffffffffffffffffffffffff", "true", 5001);
    CHECK(g.state != BX_ST_DELIVERED); /* another incident's answer */
    answer(&g, g.call.incident_hex, "false", 5002);
    CHECK(g.state != BX_ST_DELIVERED);
    answer(&g, g.call.incident_hex, "true", 5003);
    CHECK(g.state == BX_ST_DELIVERED);

    /* The call-taker asks for fresh data. */
    char info[500];
    int n = snprintf(info, sizeof info,
                     "INFO sip:car SIP/2.0\r\nVia: v\r\nCall-ID: %s@bystander\r\nCSeq: 9 INFO\r\n\r\n"
                     "<request action=\"send-data\" datatype=\"eCall.MSD\"/>", g.call.incident_hex);
    bx_fsm_receive(&g, info, (size_t)n, 6000);
    bx_msd_t back;
    CHECK(bx_msd_decode(g.rec.msd, g.rec.msd_len, &back) == 0 && back.message_id == 2);
    CHECK(strncmp(rig.sent, "INFO ", 5) == 0);

    bx_fsm_tick(&g, 5003 + BX_CLOSE_AFTER_MS);
    CHECK(g.state == BX_ST_CLOSED);
    rig_fsm(&f);
    CHECK(bx_fsm_boot(&f, 0) == 0); /* a closed incident is not repeated */

    /* Without a journal a reset loses the call: the reason it exists. */
    memset(&rig, 0, sizeof rig);
    rig.mem.tear_at = BX_SLOT_SIZE;
    rig_fsm(&f);
    f.journal_enabled = 0;
    CHECK(bx_fsm_trigger(&f, &m, id, 0) == 0);
    rig_fsm(&g);
    g.journal_enabled = 0;
    CHECK(bx_fsm_boot(&g, 100) == 0);
}

int main(void)
{
    test_msd();
    test_trigger();
    test_severity();
    test_journal();
    test_fsm();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
