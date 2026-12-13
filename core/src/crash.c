/* Crash trigger and injury likelihood. SPDX-License-Identifier: Apache-2.0 */
#include "bx/bx.h"

#include <math.h>
#include <string.h>

#define G_MS2 9.80665
/* Impacts closer together than this belong to one push of the structure. */
#define BX_REARM_QUIET_MS 200

static double to_kmh(const bx_trigger_t *t, double sum)
{
    return sum / t->fs_hz * 3.6;
}

void bx_trigger_init(bx_trigger_t *t, double fs_hz)
{
    memset(t, 0, sizeof *t);
    t->fs_hz = fs_hz;
    t->n_window = (int)(fs_hz * BX_WINDOW_MS / 1000.0 + 0.5);
    t->n_onset = (int)(fs_hz * BX_ONSET_MS / 1000.0 + 0.5);
    t->n_severity = (int)(fs_hz * BX_SEVERITY_MS / 1000.0 + 0.5);
    if (t->n_window >= BX_RING) {
        t->n_window = BX_RING - 1;
    }
    t->onset_at = -1;
    t->fired_at = -1;
}

int bx_trigger_step(bx_trigger_t *t, double ax, double ay)
{
    const double limit = BX_SENSOR_LIMIT_G * G_MS2;
    int result = 0;

    /* A sample that no car structure can produce is a broken sensor or a
     * corrupted frame. It is counted and treated as no acceleration. */
    if (!isfinite(ax) || !isfinite(ay) || fabs(ax) > limit || fabs(ay) > limit) {
        t->rejected++;
        ax = 0.0;
        ay = 0.0;
    }

    int old_w = (t->head - t->n_window + BX_RING) % BX_RING;
    int old_o = (t->head - t->n_onset + BX_RING) % BX_RING;
    if (t->count >= t->n_window) {
        t->sum_x -= t->ring_x[old_w];
        t->sum_y -= t->ring_y[old_w];
    }
    if (t->count >= t->n_onset) {
        t->onset_x -= t->ring_x[old_o];
        t->onset_y -= t->ring_y[old_o];
    }
    t->ring_x[t->head] = ax;
    t->ring_y[t->head] = ay;
    t->sum_x += ax;
    t->sum_y += ay;
    t->onset_x += ax;
    t->onset_y += ay;
    t->head = (t->head + 1) % BX_RING;

    if (t->onset_at < 0 && to_kmh(t, hypot(t->onset_x, t->onset_y)) >= BX_ONSET_KMH) {
        t->onset_at = t->count;
        /* Severity integrates from the onset, including the onset window. */
        t->sev_x = t->onset_x - ax;
        t->sev_y = t->onset_y - ay;
    }
    if (t->onset_at >= 0 && t->count - t->onset_at < t->n_severity) {
        t->sev_x += ax;
        t->sev_y += ay;
        t->dvx_kmh = to_kmh(t, t->sev_x);
        t->dvy_kmh = to_kmh(t, t->sev_y);
    }

    double windowed = to_kmh(t, hypot(t->sum_x, t->sum_y));
    if (windowed > t->peak_kmh) {
        t->peak_kmh = windowed;
    }
    if (windowed >= BX_TRIGGER_KMH) {
        if (!t->above) {
            t->above = 1;
            if (t->fired_at < 0) {
                t->fired_at = t->count;
                t->impacts = 1;
                result = 1;
            } else if (t->count - t->quiet_since >= (long)(t->fs_hz * BX_REARM_QUIET_MS / 1000.0)) {
                t->impacts++;
                result = 2;
            }
        }
    } else if (t->above && windowed < BX_TRIGGER_KMH / 2.0) {
        t->above = 0;
        t->quiet_since = t->count;
    }

    /* An onset that never became a trigger is forgotten after the window. */
    if (t->onset_at >= 0 && t->fired_at < 0 && t->count - t->onset_at > t->n_severity) {
        t->onset_at = -1;
        t->sev_x = t->sev_y = 0.0;
        t->dvx_kmh = t->dvy_kmh = 0.0;
    }
    t->count++;
    return result;
}

enum bx_impact bx_impact_from_dv(double dvx_kmh, double dvy_kmh, int driver_on_left)
{
    /* Delta-V opposes the side that was struck: a frontal hit slows the car
     * (negative x), a hit on the left side pushes it right (positive y). */
    if (fabs(dvx_kmh) < 1.0 && fabs(dvy_kmh) < 1.0) {
        return BX_IMPACT_UNKNOWN;
    }
    if (fabs(dvx_kmh) >= fabs(dvy_kmh)) {
        return dvx_kmh < 0 ? BX_IMPACT_FRONT : BX_IMPACT_REAR;
    }
    int left_side_struck = dvy_kmh > 0;
    return (left_side_struck == !!driver_on_left) ? BX_IMPACT_DRIVER_SIDE : BX_IMPACT_OTHER_SIDE;
}

/*
 * Kononen, Flannagan and Wang, "Identification and validation of a logistic
 * regression model for predicting serious injuries associated with motor
 * vehicle crashes", Accident Analysis and Prevention 43 (2011) 112-122,
 * Table 3 (notification cases, n = 6624). Outcome: ISS 15 or higher.
 * The paper's age and sex terms are left at their reference level because the
 * car does not know them. The impact direction terms are relative to rear.
 */
#define K_INTERCEPT (-15.208)
#define K_LN_DV_MPH 3.603
#define K_FRONT 1.089
#define K_RIGHT 2.020
#define K_LEFT 2.867
#define K_ALL_BELTED (-1.450)
#define K_UTILITY (-0.203)
#define K_VAN (-1.116)
#define K_PICKUP 0.167
#define K_MULTIPLE 0.639

double bx_severity_probability(const bx_sev_in_t *in)
{
    if (!(in->delta_v_mph > 1.0)) {
        return 0.0;
    }
    double z = K_INTERCEPT + K_LN_DV_MPH * log(in->delta_v_mph);
    switch (in->impact) {
    case BX_IMPACT_FRONT: z += K_FRONT; break;
    case BX_IMPACT_DRIVER_SIDE: z += K_LEFT; break;   /* left-hand drive */
    case BX_IMPACT_OTHER_SIDE: z += K_RIGHT; break;
    case BX_IMPACT_REAR: break;
    default: z += K_FRONT; break;
    }
    if (in->all_belted) {
        z += K_ALL_BELTED;
    }
    if (in->multiple_impacts) {
        z += K_MULTIPLE;
    }
    z += in->body == 1 ? K_UTILITY : in->body == 2 ? K_VAN : in->body == 3 ? K_PICKUP : 0.0;
    return 1.0 / (1.0 + exp(-z));
}

/* 0.20 is the cut point the paper's expert panel recommends for notification. */
bx_band_t bx_severity_band(double p)
{
    return p >= 0.20 ? BX_SEV_LIKELY : p >= 0.05 ? BX_SEV_POSSIBLE : BX_SEV_UNLIKELY;
}

const char *bx_severity_name(bx_band_t band)
{
    return band == BX_SEV_LIKELY ? "serious injury likely"
         : band == BX_SEV_POSSIBLE ? "serious injury possible"
         : "serious injury unlikely";
}
