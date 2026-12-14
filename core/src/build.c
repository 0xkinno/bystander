/* Turns sensor readings into the Minimum Set of Data. SPDX-License-Identifier: Apache-2.0 */
#include "bx/bx.h"

#include <math.h>
#include <string.h>

#define KMH_TO_MPH 0.621371192

static int clampi(double v, int lo, int hi)
{
    int i = (int)(v >= 0 ? v + 0.5 : v - 0.5);
    return i < lo ? lo : i > hi ? hi : i;
}

/* A recent position as an offset from a reference, in units of 100 mas. */
static void delta(double lat, double lon, double ref_lat, double ref_lon, int16_t *dlat, int16_t *dlon)
{
    *dlat = (int16_t)clampi((lat - ref_lat) * 36000.0, -512, 511);
    *dlon = (int16_t)clampi((lon - ref_lon) * 36000.0, -512, 511);
}

const bx_vehicle_t *bx_vehicle_default(void)
{
    static const bx_vehicle_t car = {
        .vin = "WVWZZZ3CZWE000001",
        .vehicle_type = BX_VEH_M1,
        .propulsion = BX_PROP_GASOLINE,
        .passengers = 1,
        .all_belted = 1,
        .driver_on_left = 1,
        .test_call = 0,
    };
    return &car;
}

void bx_msd_build(bx_msd_t *m, const bx_vehicle_t *v, const bx_fix_t *fix,
                  const bx_trigger_t *trigger, uint32_t unix_time)
{
    memset(m, 0, sizeof *m);
    m->message_id = 1;
    m->automatic = trigger != NULL;
    m->test_call = (uint8_t)v->test_call;
    m->position_trusted = (uint8_t)fix->trusted;
    m->vehicle_type = v->vehicle_type;
    memcpy(m->vin, v->vin, sizeof m->vin);
    m->propulsion = v->propulsion;
    m->timestamp = unix_time;
    m->latitude_mas = bx_deg_to_mas(fix->latitude_deg);
    m->longitude_mas = bx_deg_to_mas(fix->longitude_deg);
    m->direction_2deg = fix->heading_deg >= 0 && fix->heading_deg < 360
                            ? (uint8_t)((int)(fix->heading_deg / 2.0) % 180) : BX_DIR_UNKNOWN;
    if (fix->have_recent) {
        m->has_n1 = m->has_n2 = 1;
        delta(fix->n1_latitude_deg, fix->n1_longitude_deg, fix->latitude_deg, fix->longitude_deg,
              &m->n1_dlat, &m->n1_dlon);
        delta(fix->n2_latitude_deg, fix->n2_longitude_deg, fix->n1_latitude_deg, fix->n1_longitude_deg,
              &m->n2_dlat, &m->n2_dlon);
    }
    m->has_passengers = 1;
    m->passengers = v->passengers;
    if (trigger) {
        m->has_oad = 1;
        m->impact_location = (uint8_t)bx_impact_from_dv(trigger->dvx_kmh, trigger->dvy_kmh, v->driver_on_left);
        m->dv_range_limit_kmh = 255;
        m->dvx_kmh = (int16_t)clampi(trigger->dvx_kmh, -255, 255);
        m->dvy_kmh = (int16_t)clampi(trigger->dvy_kmh, -255, 255);
    }
}

double bx_severity_of(const bx_trigger_t *t, const bx_vehicle_t *v)
{
    bx_sev_in_t in;
    in.delta_v_mph = hypot(t->dvx_kmh, t->dvy_kmh) * KMH_TO_MPH;
    in.impact = bx_impact_from_dv(t->dvx_kmh, t->dvy_kmh, v->driver_on_left);
    in.all_belted = v->all_belted;
    in.multiple_impacts = t->impacts > 1;
    in.body = 0;
    return bx_severity_probability(&in);
}
