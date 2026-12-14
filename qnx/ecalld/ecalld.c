/*
 * ecalld: the call service.
 *
 *   /dev/ecall/trigger   devctl: blocks of accelerometer samples, manual SOS
 *   /dev/ecall/status    cat: what the call is doing
 *   /dev/ecall/incident  cat: the decoded Minimum Set of Data
 *
 * One thread. It receives on its resource manager channel, so while it handles
 * a crash block it runs at the sender's priority. The same thread drives the
 * call from a 20 ms pulse. Nothing is sent before it is in the journal.
 * SPDX-License-Identifier: Apache-2.0
 *
 *   ecalld [-j journal-device] [-n] [-u uid]
 *     -j  raw device or file with two 512-byte slots   (default /dev/hd1)
 *     -u  user to run as once everything is open (default 700, 0 stays root)
 *     -w  test only: make the trigger path world writable, so that only the security
 *         policy stands between another program and it
 *     -n  no journal (the conventional build and the ablation)
 */
#include <ha/ham.h>
#include <sys/netmgr.h>
#include <sys/trace.h>

#include "bx/bx.h"
#include "proto.h"
#include "rm.h"
#include "util.h"

static bx_fsm_t fsm;
static bx_trigger_t trigger;
static const char *journal_path = "/dev/hd1";
static int journal_fd = -1;
static int modem_fd = -1, gnss_fd = -1;
static uint64_t refine_at;
static unsigned long bad_blocks, blocks;
static uint32_t last_sequence;
static double injury_p;
static int have_estimate;

/* ---- Journal: two 512-byte slots on a raw device ------------------------ */
static int journal_read(void *ctx, unsigned slot, void *buf, size_t len)
{
    (void)ctx;
    return pread(journal_fd, buf, len, (off_t)slot * BX_SLOT_SIZE) == (ssize_t)len ? 0 : -1;
}

static int journal_write(void *ctx, unsigned slot, const void *buf, size_t len)
{
    (void)ctx;
    if (pwrite(journal_fd, buf, len, (off_t)slot * BX_SLOT_SIZE) != (ssize_t)len) {
        return -1;
    }
    return fsync(journal_fd);
}

/* ---- Modem and events --------------------------------------------------- */
static int modem_send(void *ctx, const char *datagram, size_t len)
{
    (void)ctx;
    static bx_datagram_t d;
    if (modem_fd == -1) {
        modem_fd = open(PATH_MODEM, O_RDWR);
    }
    if (modem_fd == -1 || len > sizeof d.data) {
        return -1;
    }
    d.len = (uint32_t)len;
    memcpy(d.data, datagram, len);
    int rc = devctl(modem_fd, DCMD_BX_SEND, &d, sizeof d.len + len, NULL);
    if (rc == EBADF || rc == ESRCH) {
        close(modem_fd);
        modem_fd = -1;
    }
    return rc == EOK ? 0 : -1;
}

/* State changes go to the system log, the console and the kernel trace. */
static void on_event(void *ctx, const char *what, const char *detail)
{
    (void)ctx;
    TraceEvent(_NTO_TRACE_INSERTUSRSTREVENT, _NTO_TRACE_USERFIRST + 1, what);
    printf("ecalld: %s %s\n", what, detail);
    fflush(stdout);
}

/* ---- From sensors to the call ------------------------------------------- */
static bx_fix_t read_fix(void)
{
    bx_fix_t fix;
    bx_gnss_t g;
    memset(&fix, 0, sizeof fix);
    memset(&g, 0, sizeof g);
    fix.heading_deg = -1;
    if (gnss_fd == -1) {
        gnss_fd = open(PATH_GNSS, O_RDWR);
    }
    if (gnss_fd != -1 && devctl(gnss_fd, DCMD_BX_FIX, &g, sizeof g, NULL) == EOK && g.trusted) {
        fix.latitude_deg = g.latitude_deg;
        fix.longitude_deg = g.longitude_deg;
        fix.heading_deg = g.heading_deg;
        fix.n1_latitude_deg = g.n1_latitude_deg;
        fix.n1_longitude_deg = g.n1_longitude_deg;
        fix.n2_latitude_deg = g.n2_latitude_deg;
        fix.n2_longitude_deg = g.n2_longitude_deg;
        fix.have_recent = g.have_recent;
        fix.trusted = 1;
    }
    return fix;
}

static void new_incident_id(uint8_t id[16])
{
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd == -1 || read(fd, id, 16) != 16) {
        uint64_t a = ClockCycles(), b = (uint64_t)time(NULL);
        memcpy(id, &a, 8);
        memcpy(id + 8, &b, 8);
    }
    if (fd != -1) {
        close(fd);
    }
}

static void start_call(int automatic)
{
    bx_msd_t msd;
    bx_fix_t fix = read_fix();
    uint8_t id[16];
    uint64_t now = now_ms();
    new_incident_id(id);
    bx_msd_build(&msd, bx_vehicle_default(), &fix, automatic ? &trigger : NULL, (uint32_t)time(NULL));
    /* Never send a half-measured crash: speed change and impact side are added
     * only once the pulse is complete (refine). A reset in between means the
     * desk is told nothing about them, not something too small. */
    msd.has_oad = 0;
    if (bx_fsm_trigger(&fsm, &msd, id, now) != 0) {
        return;
    }
    if (automatic) {
        /* Written down now; sent once the 250 ms delta-V is complete. */
        refine_at = now + BX_SEVERITY_MS;
        fsm.next_try_ms = refine_at;
    }
}

static void refine(void)
{
    bx_msd_t msd;
    bx_fix_t fix = read_fix();
    bx_msd_build(&msd, bx_vehicle_default(), &fix, &trigger, (uint32_t)time(NULL));
    bx_fsm_refine(&fsm, &msd);
    injury_p = bx_severity_of(&trigger, bx_vehicle_default());
    have_estimate = 1;
}

static int take_block(const bx_block_t *b)
{
    if (b->count == 0 || b->count > BX_BLOCK_SAMPLES || b->fs_khz != 10 ||
        b->crc != bx_crc32(b, offsetof(bx_block_t, crc))) {
        bad_blocks++;
        return EBADMSG;
    }
    /* A gap between records starts a fresh window but keeps the incident. */
    if (b->sequence != last_sequence + 1 || (trigger.count > 100000 && trigger.fired_at < 0)) {
        bx_trigger_init(&trigger, 10000.0);
    }
    last_sequence = b->sequence;
    blocks++;
    for (int i = 0; i < b->count; i++) {
        int rc = bx_trigger_step(&trigger, b->xy[i][0] * 0.01 * 9.80665, b->xy[i][1] * 0.01 * 9.80665);
        if (rc == 1) {
            start_call(1);
        } else if (rc == 2 && fsm.have_record && fsm.state != BX_ST_CLOSED) {
            start_call(1); /* same open incident: a new message, not a new call */
        }
    }
    return EOK;
}

static int trigger_devctl(unsigned dcmd, void *data, size_t in, size_t cap, size_t *out, uid_t uid)
{
    (void)cap;
    (void)out;
    (void)uid;
    if (dcmd == (unsigned)DCMD_BX_BLOCK) {
        return in >= sizeof(bx_block_t) ? take_block(data) : EINVAL;
    }
    if (dcmd == (unsigned)DCMD_BX_MANUAL) {
        start_call(0);
        return EOK;
    }
    return ENOSYS; /* there is deliberately no way to cancel a call */
}

/* ---- What an operator reads --------------------------------------------- */
static int status_text(char *buf, int cap)
{
    bx_msd_t m;
    int have = fsm.have_record && bx_msd_decode(fsm.rec.msd, fsm.rec.msd_len, &m) == 0;
    int n = snprintf(buf, (size_t)cap, "state:        %s\n", bx_state_name(fsm.state));
    if (have) {
        n += snprintf(buf + n, (size_t)(cap - n),
                      "incident:     %s (seq %u)\n"
                      "trigger:      %s\n"
                      "attempts:     %u across %u boot(s); same incident\n",
                      fsm.call.incident_hex, (unsigned)m.message_id,
                      m.automatic ? "automatic, delta-V 8 km/h within 150 ms" : "manual SOS",
                      (unsigned)fsm.rec.attempts, (unsigned)fsm.rec.boots);
        if (m.has_oad) {
            n += snprintf(buf + n, (size_t)(cap - n), "delta-v:      x %d km/h, y %d km/h over 250 ms\n",
                          m.dvx_kmh, m.dvy_kmh);
        }
    }
    n += snprintf(buf + n, (size_t)(cap - n),
                  "journal:      %s%s\n"
                  "desk:         %s\n"
                  "sensor:       %lu blocks, %lu refused%s\n",
                  fsm.journal_enabled ? journal_path : "OFF (this build has none)",
                  fsm.journal_enabled && fsm.have_record ? ", record present" : "",
                  fsm.state >= BX_ST_DELIVERED ? "200 OK, MSD acknowledged" : "no acknowledgement yet",
                  blocks, bad_blocks, bad_blocks ? "  FAULT: damaged frames from the sensor" : "");
    return n;
}

static int incident_text(char *buf, int cap)
{
    bx_msd_t m;
    if (!fsm.have_record || bx_msd_decode(fsm.rec.msd, fsm.rec.msd_len, &m) != 0) {
        return snprintf(buf, (size_t)cap, "no incident\n");
    }
    static const char *const impacts[] = {"unknown", "none", "front", "rear", "driver side (near side)",
                                          "passenger side (far side)", "other"};
    int n = snprintf(buf, (size_t)cap,
                     "incident:     %s\n"
                     "message:      %u, %s%s\n"
                     "vin:          %s\n"
                     "position:     %.6f %.6f (%s)\n"
                     "heading:      %d deg\n"
                     "passengers:   %u\n"
                     "time:         %u (UNIX)\n",
                     fsm.call.incident_hex, (unsigned)m.message_id, m.automatic ? "automatic" : "manual",
                     m.test_call ? " (test)" : "", m.vin, bx_mas_to_deg(m.latitude_mas),
                     bx_mas_to_deg(m.longitude_mas), m.position_trusted ? "trusted" : "low confidence",
                     m.direction_2deg <= 179 ? m.direction_2deg * 2 : -1, (unsigned)m.passengers,
                     (unsigned)m.timestamp);
    if (m.has_oad) {
        n += snprintf(buf + n, (size_t)(cap - n), "impact:       %s, delta-v x %d y %d km/h\n",
                      impacts[m.impact_location], m.dvx_kmh, m.dvy_kmh);
    }
    if (have_estimate) {
        n += snprintf(buf + n, (size_t)(cap - n), "injury:       %s (P = %.2f, informs triage only)\n",
                      bx_severity_name(bx_severity_band(injury_p)), injury_p);
    }
    n += snprintf(buf + n, (size_t)(cap - n), "msd bytes:    %u\n", (unsigned)fsm.rec.msd_len);
    return n;
}

/* ---- The 20 ms tick ----------------------------------------------------- */
static void tick(void)
{
    static bx_datagram_t d;
    uint64_t now = now_ms();
    ham_heartbeat();
    if (refine_at && now >= refine_at) {
        refine_at = 0;
        refine();
    }
    if (fsm.have_record && fsm.state != BX_ST_CLOSED) {
        if (modem_fd == -1) {
            modem_fd = open(PATH_MODEM, O_RDWR);
        }
        while (modem_fd != -1 && devctl(modem_fd, DCMD_BX_RECV, &d, sizeof d, NULL) == EOK && d.len > 0) {
            bx_fsm_receive(&fsm, d.data, d.len, now);
        }
    }
    bx_fsm_tick(&fsm, now);
}

int main(int argc, char **argv)
{
    int uid = BX_UID_ECALL, journal = 1, opt;
    mode_t mode = 0660;
    while ((opt = getopt(argc, argv, "j:nu:w")) != -1) {
        if (opt == 'j') journal_path = optarg;
        else if (opt == 'n') journal = 0;
        else if (opt == 'w') mode = 0666; /* test only: leave refusal to the security policy */
        else if (opt == 'u') uid = atoi(optarg);
    }
    if (journal) {
        journal_fd = open_wait(journal_path, O_RDWR, 60);
        if (journal_fd == -1) {
            /* Calling without a journal is better than not calling, and it is
             * said out loud: status shows OFF. */
            fprintf(stderr, "ecalld: FAULT journal %s: %s\n", journal_path, strerror(errno));
            journal = 0;
        }
    }

    bx_ops_t ops = {{journal_read, journal_write, NULL}, modem_send, on_event, NULL};
    bx_fsm_init(&fsm, &ops, "10.0.2.15", 5062, "+353000000000");
    fsm.journal_enabled = journal;
    bx_trigger_init(&trigger, 10000.0);

    if (rm_init() != 0 ||
        rm_add(PATH_TRIGGER, mode, BX_GID_TRIGGER, NULL, trigger_devctl) != 0 ||
        rm_add(PATH_STATUS, 0444, 0, status_text, NULL) != 0 ||
        rm_add(PATH_INCIDENT, 0444, 0, incident_text, NULL) != 0) {
        perror("ecalld: attach");
        return 1;
    }
    modem_fd = open(PATH_MODEM, O_RDWR); /* never wait: a crash must be taken at once */
    gnss_fd = open_wait(PATH_GNSS, O_RDWR, 2);

    bx_fsm_boot(&fsm, now_ms()); /* an unfinished call comes back first */

    ham_entity_t *self = ham_attach_self("ecalld", HAMHBEATMIN, 2, 3, 0) /* 3 s of silence */;
    if (!self) {
        printf("ecalld: FAULT watchdog attach: %s\n", strerror(errno));
    } else {
        ham_condition_t *hung = ham_condition(self, CONDHBEATMISSEDHIGH, "hung", 0);
        if (hung) {
            ham_action_notify_signal(hung, "kill", ND_LOCAL_NODE, getpid(), SIGKILL, 0, 0, 0);
        }
    }
    if (rm_every(20, 60, tick) != 0) {
        perror("ecalld: timer");
        return 1;
    }
    if (drop_and_lock((uid_t)uid) != 0) {
        perror("ecalld: drop privileges");
    }
    rm_run();
    return 0;
}
