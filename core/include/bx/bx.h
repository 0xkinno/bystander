/*
 * Bystander core: the portable part of the in-vehicle emergency call.
 * No dynamic allocation anywhere in the call path. Builds with any C11
 * compiler: host tests, WebAssembly, and qcc for QNX 8.0.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef BX_H
#define BX_H

#include <stddef.h>
#include <stdint.h>

/* ---- CRC-32 (IEEE 802.3, reflected) ------------------------------------- */
uint32_t bx_crc32(const void *data, size_t len);

/* ---- ASN.1 unaligned PER, the subset the MSD needs ---------------------- */
typedef struct {
    uint8_t *buf;
    size_t cap_bits;
    size_t pos;
    int err;
} bx_bits_t;

void bx_bits_init(bx_bits_t *b, uint8_t *buf, size_t cap_bytes);
void bx_put_bits(bx_bits_t *b, uint64_t value, unsigned n); /* MSB first */
uint64_t bx_get_bits(bx_bits_t *b, unsigned n);
size_t bx_bytes_used(const bx_bits_t *b);

/* ---- Minimum Set of Data ------------------------------------------------ */
/* Field order and sizes follow the MSDASN1Module published by ETSI for
 * EN 15722 (MSD format version 1). The optional additional data block is the
 * Euro NCAP "triggering incident" concept (Technical Bulletin PC 201). */
#define BX_MSD_MAX 140
#define BX_POS_UNKNOWN 0x7FFFFFFF
#define BX_DIR_UNKNOWN 0xFF

enum bx_vehicle_type { BX_VEH_M1 = 1, BX_VEH_N1 = 4 };

enum bx_impact {
    BX_IMPACT_UNKNOWN = 0, BX_IMPACT_NONE, BX_IMPACT_FRONT, BX_IMPACT_REAR,
    BX_IMPACT_DRIVER_SIDE, BX_IMPACT_OTHER_SIDE, BX_IMPACT_OTHER
};

enum bx_propulsion {
    BX_PROP_GASOLINE = 1 << 0, BX_PROP_DIESEL = 1 << 1, BX_PROP_CNG = 1 << 2,
    BX_PROP_LPG = 1 << 3, BX_PROP_ELECTRIC = 1 << 4, BX_PROP_HYDROGEN = 1 << 5
};

typedef struct {
    uint8_t message_id;
    uint8_t automatic;
    uint8_t test_call;
    uint8_t position_trusted;
    uint8_t vehicle_type;       /* 1..13, value of the VehicleType enum */
    char vin[18];               /* 17 characters, ISO 3779 alphabet */
    uint8_t propulsion;         /* bx_propulsion bit mask */
    uint32_t timestamp;         /* seconds since 1970 UTC, 0 = unknown */
    int32_t latitude_mas;       /* milliarcseconds */
    int32_t longitude_mas;
    uint8_t direction_2deg;     /* 0..179, 0xFF unknown */
    uint8_t has_n1, has_n2, has_passengers, passengers;
    int16_t n1_dlat, n1_dlon;   /* units of 100 mas, -512..511 */
    int16_t n2_dlat, n2_dlon;
    /* Euro NCAP additional data, only for automatic calls */
    uint8_t has_oad, impact_location, has_rollover, rollover;
    uint8_t dv_range_limit_kmh; /* 100..255 */
    int16_t dvx_kmh, dvy_kmh;   /* -255..255, over 250 ms */
} bx_msd_t;

int bx_msd_encode(const bx_msd_t *m, uint8_t *out, size_t cap);   /* length or -1 */
int bx_msd_decode(const uint8_t *in, size_t len, bx_msd_t *out);  /* 0 or -1 */
int bx_vin_valid(const char *vin);
/* The additional data block alone, as it sits inside the OCTET STRING. */
int bx_oad_encode(const bx_msd_t *m, uint8_t *out, size_t cap);

/* ---- Crash trigger ------------------------------------------------------ */
/*
 * Continuous delta-V algorithm modelled on 49 CFR 563. An event starts when
 * the change of velocity reaches 0.8 km/h within 20 ms; the call trigger fires
 * when it reaches 8 km/h within 150 ms in the horizontal plane. 8 km/h is the
 * event-recorder threshold used here as the call trigger. A production car
 * takes its trigger from the airbag control unit.
 */
#define BX_TRIGGER_KMH 8.0
#define BX_WINDOW_MS 150
#define BX_SEVERITY_MS 250
#define BX_ONSET_KMH 0.8
#define BX_ONSET_MS 20
#define BX_RING 4096
#define BX_SENSOR_LIMIT_G 400.0 /* beyond this a sample is a fault, not motion */

typedef struct {
    double fs_hz;
    int n_window, n_onset, n_severity;
    double ring_x[BX_RING], ring_y[BX_RING];
    int head;
    long count;
    double sum_x, sum_y;        /* over the trigger window, m/s^2 samples */
    double onset_x, onset_y;    /* over the onset window */
    double sev_x, sev_y;        /* integrated since onset, up to 250 ms */
    long onset_at;              /* sample index of event onset, -1 if none */
    long fired_at;              /* sample index of the trigger, -1 if none */
    double peak_kmh;            /* largest windowed delta-V seen */
    double dvx_kmh, dvy_kmh;    /* signed, over 250 ms after onset */
    int impacts;                /* separate above-threshold events */
    long quiet_since;
    int above;
    unsigned long rejected;     /* faulty samples refused */
} bx_trigger_t;

void bx_trigger_init(bx_trigger_t *t, double fs_hz);
/* ax, ay in m/s^2, vehicle axes: x forward, y to the right. Returns 1 on the
 * sample that first crosses the threshold, 2 on a further separate impact of
 * the same incident, 0 otherwise. */
int bx_trigger_step(bx_trigger_t *t, double ax, double ay);
enum bx_impact bx_impact_from_dv(double dvx_kmh, double dvy_kmh, int driver_on_left);

/* ---- Injury likelihood (informs the call-taker only) -------------------- */
typedef enum { BX_SEV_UNLIKELY = 0, BX_SEV_POSSIBLE, BX_SEV_LIKELY } bx_band_t;
typedef struct {
    double delta_v_mph;
    enum bx_impact impact;
    int all_belted;
    int multiple_impacts;
    int body; /* 0 car, 1 utility, 2 van, 3 pickup */
} bx_sev_in_t;
double bx_severity_probability(const bx_sev_in_t *in); /* P(ISS >= 15) */
bx_band_t bx_severity_band(double p);
const char *bx_severity_name(bx_band_t band);

/* ---- Crash journal ------------------------------------------------------ */
#define BX_JOURNAL_MAGIC 0x42585431u /* "BXT1" */
#define BX_SLOT_SIZE 512

typedef enum {
    BX_ST_ARMED = 0, BX_ST_JOURNALLED, BX_ST_CALLING, BX_ST_RETRY_WAIT,
    BX_ST_DELIVERED, BX_ST_CLOSED
} bx_state_t;
const char *bx_state_name(bx_state_t s);

typedef struct {
    uint32_t magic, version;
    uint64_t seq;
    uint8_t incident_id[16];
    uint32_t state;
    uint32_t attempts;
    uint32_t boots;             /* how many boots have carried this incident */
    uint16_t msd_len;
    uint8_t msd[BX_MSD_MAX];
    uint32_t trigger_unix;
    uint32_t crc;               /* CRC-32 of every byte before this field */
} bx_record_t;

typedef struct {
    int (*read)(void *ctx, unsigned slot, void *buf, size_t len);        /* 0 ok */
    int (*write)(void *ctx, unsigned slot, const void *buf, size_t len); /* 0 ok, durable */
    void *ctx;
} bx_journal_io_t;

/* Commits rec into the slot that does not hold the newest record, so a torn
 * write can damage at most the older copy. Sets rec->seq and rec->crc. */
int bx_journal_commit(const bx_journal_io_t *io, bx_record_t *rec);
/* 0 loaded, 1 empty, -1 read error. *slot_out, if not NULL, gets the slot. */
int bx_journal_load(const bx_journal_io_t *io, bx_record_t *out, int *slot_out);

/* ---- SIP, RFC 8147 next-generation eCall -------------------------------- */
#define BX_SIP_MAX 2048

typedef struct {
    const char *local_ip;
    int local_port;
    const char *caller;          /* "+353..." stand-in subscriber number */
    char incident_hex[33];
    uint32_t cseq;
    int automatic;
    double latitude_deg, longitude_deg;
} bx_call_t;

int bx_sip_invite(const bx_call_t *c, const uint8_t *msd, size_t msd_len, char *out, size_t cap);
int bx_sip_info_msd(const bx_call_t *c, const uint8_t *msd, size_t msd_len, char *out, size_t cap);

typedef enum {
    BX_SIP_OTHER = 0,
    BX_SIP_OK_ACKED,      /* 200 to our INVITE with <ack received="true"> */
    BX_SIP_OK_NOT_ACKED,  /* 200 without a positive acknowledgement */
    BX_SIP_MSD_REFUSED,   /* <ack received="false"> */
    BX_SIP_REQUEST_MSD,   /* INFO asking for a new MSD */
    BX_SIP_BYE
} bx_sip_kind_t;

/* Parses a datagram from the desk. incident_hex must match the Call-ID. */
bx_sip_kind_t bx_sip_parse(const char *msg, size_t len, const char *incident_hex);
/* Builds the 200 OK that answers an INFO or BYE from the desk. */
int bx_sip_reply_ok(const char *request, size_t len, char *out, size_t cap);

/* ---- The call state machine --------------------------------------------- */
typedef struct {
    bx_journal_io_t journal;
    int (*send)(void *ctx, const char *datagram, size_t len); /* 0 ok */
    void (*event)(void *ctx, const char *what, const char *detail);
    void *ctx;
} bx_ops_t;

#define BX_RETRY_FIRST_MS 500
#define BX_RETRY_CAP_MS 4000
#define BX_CLOSE_AFTER_MS 30000

typedef struct {
    bx_ops_t ops;
    bx_record_t rec;
    bx_call_t call;
    bx_state_t state;
    uint64_t next_try_ms;
    uint32_t backoff_ms;
    uint64_t delivered_ms;
    int have_record;
    int journal_enabled;
    int resumed;
} bx_fsm_t;

void bx_fsm_init(bx_fsm_t *f, const bx_ops_t *ops, const char *local_ip, int local_port,
                 const char *caller);
/* Reads the journal. Returns 1 if an open incident was found and resumed. */
int bx_fsm_boot(bx_fsm_t *f, uint64_t now_ms);
/* A new crash or manual SOS. Writes the call down before anything is sent.
 * If an incident is already open this updates it: same incident, new MSD. */
int bx_fsm_trigger(bx_fsm_t *f, bx_msd_t *msd, const uint8_t incident_id[16], uint64_t now_ms);
/* Replaces the MSD of a journalled call that has not been sent yet, once the
 * full 250 ms delta-V is known. A reset before this still sends the first one. */
int bx_fsm_refine(bx_fsm_t *f, bx_msd_t *msd);
void bx_fsm_tick(bx_fsm_t *f, uint64_t now_ms);
void bx_fsm_receive(bx_fsm_t *f, const char *datagram, size_t len, uint64_t now_ms);

/* ---- From sensors to the message ----------------------------------------- */
typedef struct {
    double latitude_deg, longitude_deg, heading_deg;
    int trusted;
    double n1_latitude_deg, n1_longitude_deg; /* the fix before this one */
    double n2_latitude_deg, n2_longitude_deg; /* the one before that */
    int have_recent;
} bx_fix_t;

typedef struct {
    char vin[18];
    uint8_t vehicle_type, propulsion, passengers, all_belted, driver_on_left;
    int test_call;
} bx_vehicle_t;

/* The one vehicle this build describes. The guest service and the crash lab
 * both take it from here, so a recording names the same struck side in both.
 * The crash recordings are of left-hand drive vehicles. */
const bx_vehicle_t *bx_vehicle_default(void);

/* trigger may be NULL for a manual call, which carries no additional data. */
void bx_msd_build(bx_msd_t *m, const bx_vehicle_t *v, const bx_fix_t *fix,
                  const bx_trigger_t *trigger, uint32_t unix_time);
/* The injury estimate for a trigger, as shown beside the incident. */
double bx_severity_of(const bx_trigger_t *t, const bx_vehicle_t *v);

void bx_hex(const uint8_t *in, size_t n, char *out); /* writes 2n+1 bytes */
double bx_mas_to_deg(int32_t mas);
int32_t bx_deg_to_mas(double deg);

#endif
