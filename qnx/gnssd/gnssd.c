/*
 * gnssd: the satellite positioning stand-in. It plays a recorded track of
 * fixes, one a second, and serves the latest three on /dev/gnss.
 * SPDX-License-Identifier: Apache-2.0
 *
 *   gnssd [-f track.csv] [-u uid]     track lines: latitude,longitude,heading
 */
#include "proto.h"
#include "rm.h"
#include "util.h"

#define MAX_FIXES 600

static struct { double lat, lon, heading; } track[MAX_FIXES];
static int n_fixes, at = 2, ticks;

static bx_gnss_t current(void)
{
    bx_gnss_t g;
    memset(&g, 0, sizeof g);
    if (n_fixes >= 3) {
        g.latitude_deg = track[at].lat;
        g.longitude_deg = track[at].lon;
        g.heading_deg = track[at].heading;
        g.n1_latitude_deg = track[at - 1].lat;
        g.n1_longitude_deg = track[at - 1].lon;
        g.n2_latitude_deg = track[at - 2].lat;
        g.n2_longitude_deg = track[at - 2].lon;
        g.trusted = 1;
        g.have_recent = 1;
    }
    return g;
}

static int gnss_devctl(unsigned dcmd, void *data, size_t in, size_t cap, size_t *out, uid_t uid)
{
    (void)in;
    (void)uid;
    if (dcmd != (unsigned)DCMD_BX_FIX || cap < sizeof(bx_gnss_t)) {
        return ENOSYS;
    }
    bx_gnss_t g = current();
    memcpy(data, &g, sizeof g);
    *out = sizeof g;
    return EOK;
}

static int gnss_text(char *buf, int cap)
{
    bx_gnss_t g = current();
    return snprintf(buf, (size_t)cap, "gnss:     stand-in (recorded track)\nposition: %.6f %.6f\nheading:  %.0f\n",
                    g.latitude_deg, g.longitude_deg, g.heading_deg);
}

static void advance(void)
{
    /* One fix a second; the car stays at the last one, where it stopped. */
    if (++ticks % 10 == 0 && at + 1 < n_fixes) {
        at++;
    }
}

int main(int argc, char **argv)
{
    const char *file = "/proc/boot/track.csv";
    int uid = BX_UID_GNSS, opt;
    while ((opt = getopt(argc, argv, "f:u:")) != -1) {
        if (opt == 'f') file = optarg;
        else if (opt == 'u') uid = atoi(optarg);
    }
    FILE *f = fopen(file, "r");
    char line[128];
    while (f && n_fixes < MAX_FIXES && fgets(line, sizeof line, f)) {
        if (sscanf(line, "%lf,%lf,%lf", &track[n_fixes].lat, &track[n_fixes].lon, &track[n_fixes].heading) == 3) {
            n_fixes++;
        }
    }
    if (f) {
        fclose(f);
    }
    if (n_fixes < 3) {
        fprintf(stderr, "gnssd: no track in %s; position will be reported untrusted\n", file);
    }
    if (rm_init() != 0 || rm_add(PATH_GNSS, 0660, BX_UID_ECALL, gnss_text, gnss_devctl) != 0) {
        perror("gnssd: attach");
        return 1;
    }
    rm_every(100, 40, advance);
    if (drop_and_lock((uid_t)uid) != 0) {
        perror("gnssd: drop privileges");
    }
    rm_run();
    return 0;
}
