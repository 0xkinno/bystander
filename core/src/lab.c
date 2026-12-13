/*
 * The crash lab: the whole call, from recorded pulse to desk, on one clock.
 * It drives the same trigger, journal, encoder and state machine the QNX
 * service uses; only the car, the network and the desk are simulated. Time
 * here is simulated and says nothing about how long QNX takes to do anything.
 * SPDX-License-Identifier: Apache-2.0
 */
#include "bx/bx.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define LINK_MS 60        /* simulated one-way network delay */
#define RESTART_MS 1500   /* simulated length of a restart, not to scale */
#define END_MS 12000
#define SEVERITY_HOLD_MS BX_SEVERITY_MS

typedef struct {
    uint8_t slot[2][BX_SLOT_SIZE];
} medium_t;

typedef struct {
    medium_t medium;           /* survives a reset */
    bx_fsm_t fsm;              /* volatile */
    bx_trigger_t trigger;      /* volatile */
    char to_desk[BX_SIP_MAX], to_car[BX_SIP_MAX];
    size_t to_desk_len, to_car_len;
    long to_desk_at, to_car_at;
    long now;
    long desk_up_at;
    char incidents[4][33];
    int n_incidents, attempts_at_desk;
    char out[24576];
    size_t out_len;
    int n_events;
    int journal_on;
} lab_t;

static lab_t lab;

static void emit(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(lab.out + lab.out_len, sizeof lab.out - lab.out_len, fmt, ap);
    va_end(ap);
    if (n > 0 && lab.out_len + (size_t)n < sizeof lab.out) {
        lab.out_len += (size_t)n;
    }
}

static void event(const char *who, const char *what, const char *detail)
{
    if (lab.n_events >= 120) {
        return;
    }
    emit("%s{\"t\":%ld,\"who\":\"%s\",\"what\":\"%s\",\"detail\":\"%s\"}",
         lab.n_events++ ? "," : "", lab.now, who, what, detail);
}

static int medium_read(void *ctx, unsigned s, void *buf, size_t len)
{
    memcpy(buf, ((medium_t *)ctx)->slot[s], len);
    return 0;
}

static int medium_write(void *ctx, unsigned s, const void *buf, size_t len)
{
    memcpy(((medium_t *)ctx)->slot[s], buf, len);
    return 0;
}

static int car_send(void *ctx, const char *d, size_t len)
{
    (void)ctx;
    memcpy(lab.to_desk, d, len);
    lab.to_desk_len = len;
    lab.to_desk_at = lab.now + LINK_MS;
    return 0;
}

static void car_event(void *ctx, const char *what, const char *detail)
{
    (void)ctx;
    event("car", what, detail);
}

static void boot(void)
{
    bx_ops_t ops = {{medium_read, medium_write, &lab.medium}, car_send, car_event, NULL};
    bx_fsm_init(&lab.fsm, &ops, "10.0.2.15", 5062, "+353000000000");
    lab.fsm.journal_enabled = lab.journal_on;
    bx_trigger_init(&lab.trigger, 10000.0);
}

static void desk_receive(void)
{
    static const char mark[] = "Call-ID: ";
    char id[33] = {0};
    int is_invite = memcmp(lab.to_desk, "INVITE ", 7) == 0;
    int is_info = memcmp(lab.to_desk, "INFO ", 5) == 0;
    lab.to_desk_len = 0;
    if (lab.now < lab.desk_up_at) {
        event("desk", "unreachable", "datagram lost");
        return;
    }
    if (is_info) {
        event("desk", "new_msd_received", "answer to the request");
        return;
    }
    const char *p = NULL;
    for (size_t i = 0; i + sizeof mark < BX_SIP_MAX; i++) {
        if (memcmp(lab.to_desk + i, mark, sizeof mark - 1) == 0) {
            p = lab.to_desk + i + sizeof mark - 1;
            break;
        }
    }
    if (!is_invite || !p) {
        return;
    }
    memcpy(id, p, 32);
    int known = 0;
    for (int i = 0; i < lab.n_incidents; i++) {
        known |= strcmp(lab.incidents[i], id) == 0;
    }
    if (!known && lab.n_incidents < 4) {
        memcpy(lab.incidents[lab.n_incidents++], id, sizeof id);
    }
    lab.attempts_at_desk++;
    event("desk", known ? "same_incident_again" : "incident_opened", id);
    lab.to_car_len = (size_t)snprintf(lab.to_car, sizeof lab.to_car,
        "SIP/2.0 200 OK\r\nCall-ID: %s@bystander\r\nCSeq: 1 INVITE\r\n\r\n"
        "<ack received=\"true\" ref=\"msd\"/>", id);
    lab.to_car_at = lab.now + LINK_MS;
}

/*
 * pulse: n pairs of int16 (x, y) in 0.01 g at 10 kHz, starting at t0_ms.
 * reset_ms: the car's computer resets this long after impact; negative for none.
 * desk_up_ms: the desk ignores everything before this time.
 * ask_ms: the call-taker asks for fresh data at this time; negative for never.
 * Returns a JSON description of what happened.
 */
const char *bx_lab_run(const int16_t *pulse, int n, int t0_ms, int reset_ms, int journal_on,
                       int desk_up_ms, int ask_ms)
{
    bx_vehicle_t car = {"WVWZZZ3CZWE000001", BX_VEH_M1, BX_PROP_GASOLINE, 1, 1, 0, 0};
    bx_fix_t fix = {53.908200, -9.429033, 272.0, 1, 53.908194, -9.428728, 53.908169, -9.428426, 1};
    uint8_t id[16] = {0x6f, 0x1c, 0x42, 0x9a, 0x0d, 0x3e, 0x4b, 0x71,
                      0x92, 0x55, 0xc8, 0x14, 0x7a, 0x20, 0x9b, 0xe2};
    bx_msd_t msd;
    long refine_at = -1, up_at = 0, trigger_t = -1;
    int up = 1, resets = 0, asked = 0;
    double p = 0.0, dvx = 0.0, dvy = 0.0;
    uint8_t last_msd[BX_MSD_MAX];
    int last_len = 0;

    memset(&lab, 0, sizeof lab);
    lab.journal_on = journal_on;
    lab.desk_up_at = desk_up_ms;
    lab.to_desk_at = lab.to_car_at = -1;
    emit("{\"events\":[");
    boot();

    for (lab.now = t0_ms; lab.now < END_MS; lab.now++) {
        if (reset_ms >= 0 && !resets && lab.now >= reset_ms) {
            resets = 1;
            up = 0;
            up_at = lab.now + RESTART_MS;
            refine_at = -1;
            event("car", "reset", "computer restarts, memory lost");
        }
        if (!up && lab.now >= up_at) {
            up = 1;
            boot();
            event("car", "booted", "call service starts from the boot image");
            bx_fsm_boot(&lab.fsm, (uint64_t)(lab.now - t0_ms));
        }
        long first = (lab.now - t0_ms) * 10;
        for (int k = 0; up && k < 10; k++) {
            long i = first + k;
            double ax = 0, ay = 0;
            if (i >= 0 && i < n) {
                ax = pulse[2 * i] * 0.01 * 9.80665;
                ay = pulse[2 * i + 1] * 0.01 * 9.80665;
            }
            int rc = bx_trigger_step(&lab.trigger, ax, ay);
            if (rc == 1) {
                trigger_t = lab.now;
                event("car", "trigger", "8 km/h within 150 ms");
                bx_msd_build(&msd, &car, &fix, &lab.trigger, 1797126007u);
                msd.has_oad = 0; /* never send a half-measured crash */
                bx_fsm_trigger(&lab.fsm, &msd, id, (uint64_t)(lab.now - t0_ms));
                lab.fsm.next_try_ms = (uint64_t)(lab.now - t0_ms) + SEVERITY_HOLD_MS;
                refine_at = lab.now + SEVERITY_HOLD_MS - 1;
            }
        }
        if (up && refine_at >= 0 && lab.now >= refine_at) {
            bx_msd_build(&msd, &car, &fix, &lab.trigger, 1797126007u);
            bx_fsm_refine(&lab.fsm, &msd);
            dvx = lab.trigger.dvx_kmh;
            dvy = lab.trigger.dvy_kmh;
            p = bx_severity_of(&lab.trigger, &car);
            refine_at = -1;
        }
        if (lab.to_desk_len && lab.now >= lab.to_desk_at) {
            desk_receive();
        }
        if (ask_ms >= 0 && !asked && lab.now >= ask_ms && lab.n_incidents && !lab.to_car_len) {
            asked = 1;
            lab.to_car_len = (size_t)snprintf(lab.to_car, sizeof lab.to_car,
                "INFO sip:car SIP/2.0\r\nCall-ID: %s@bystander\r\nCSeq: 2 INFO\r\n"
                "Info-Package: EmergencyCallData.eCall.MSD\r\n\r\n"
                "<request action=\"send-data\" datatype=\"eCall.MSD\"/>", lab.incidents[0]);
            lab.to_car_at = lab.now + LINK_MS;
            event("desk", "asked_for_new_data", "SIP INFO, send-data");
        }
        if (lab.to_car_len && lab.now >= lab.to_car_at) {
            if (up) {
                bx_fsm_receive(&lab.fsm, lab.to_car, lab.to_car_len, (uint64_t)(lab.now - t0_ms));
            }
            lab.to_car_len = 0;
        }
        if (up) {
            bx_fsm_tick(&lab.fsm, (uint64_t)(lab.now - t0_ms));
            if (lab.fsm.have_record) {
                last_len = lab.fsm.rec.msd_len;
                memcpy(last_msd, lab.fsm.rec.msd, (size_t)last_len);
            }
        }
    }

    char hex[2 * BX_MSD_MAX + 1];
    bx_hex(last_msd, (size_t)last_len, hex);
    bx_msd_t d;
    int decoded = last_len && bx_msd_decode(last_msd, (size_t)last_len, &d) == 0;
    int measured = decoded && d.has_oad; /* did the crash measurement reach the message? */
    if (!measured) {
        dvx = dvy = p = 0.0;
    }
    emit("],\"incidents\":%d,\"attempts\":%d,\"delivered\":%s,\"trigger_ms\":%ld,"
         "\"dvx_kmh\":%.1f,\"dvy_kmh\":%.1f,\"injury_probability\":%.4f,\"injury_band\":\"%s\","
         "\"msd_hex\":\"%s\"",
         lab.n_incidents, lab.attempts_at_desk, lab.n_incidents ? "true" : "false", trigger_t,
         dvx, dvy, p, !measured ? "" : bx_severity_name(bx_severity_band(p)), hex);
    if (decoded) {
        emit(",\"msd\":{\"message_id\":%u,\"automatic\":%s,\"vin\":\"%s\",\"latitude\":%.6f,"
             "\"longitude\":%.6f,\"heading\":%d,\"passengers\":%u,\"impact\":%d,\"timestamp\":%u}",
             (unsigned)d.message_id, d.automatic ? "true" : "false", d.vin, bx_mas_to_deg(d.latitude_mas),
             bx_mas_to_deg(d.longitude_mas), d.direction_2deg <= 179 ? d.direction_2deg * 2 : -1,
             (unsigned)d.passengers, (unsigned)d.impact_location, (unsigned)d.timestamp);
    }
    emit("}");
    return lab.out;
}

/* A fixed buffer for the browser to copy a pulse into. */
static int16_t pulse_buffer[2 * 40000];
int16_t *bx_lab_pulse_buffer(void) { return pulse_buffer; }
int bx_lab_pulse_capacity(void) { return 40000; }

/* Runs the trigger alone over a recording that is not a crash. xy holds n
 * pairs in m/s^2. Returns how many calls it would have started. */
int bx_lab_scan(const float *xy, int n, double fs_hz, double *peak_kmh)
{
    static bx_trigger_t t;
    int calls = 0;
    bx_trigger_init(&t, fs_hz);
    for (int i = 0; i < n; i++) {
        calls += bx_trigger_step(&t, xy[2 * i], xy[2 * i + 1]) == 1;
    }
    if (peak_kmh) {
        *peak_kmh = t.peak_kmh;
    }
    return calls;
}
