/* CRC-32, unaligned PER bit I/O and the MSD codec. SPDX-License-Identifier: Apache-2.0 */
#include "bx/bx.h"

#include <string.h>

uint32_t bx_crc32(const void *data, size_t len)
{
    const uint8_t *p = data;
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= p[i];
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}

void bx_bits_init(bx_bits_t *b, uint8_t *buf, size_t cap_bytes)
{
    b->buf = buf;
    b->cap_bits = cap_bytes * 8;
    b->pos = 0;
    b->err = 0;
}

void bx_put_bits(bx_bits_t *b, uint64_t value, unsigned n)
{
    if (b->err || n > 64 || b->pos + n > b->cap_bits) {
        b->err = 1;
        return;
    }
    for (unsigned i = n; i > 0; i--) {
        size_t byte = b->pos / 8;
        uint8_t mask = (uint8_t)(0x80u >> (b->pos % 8));
        if ((value >> (i - 1)) & 1u) {
            b->buf[byte] |= mask;
        } else {
            b->buf[byte] &= (uint8_t)~mask;
        }
        b->pos++;
    }
}

uint64_t bx_get_bits(bx_bits_t *b, unsigned n)
{
    uint64_t v = 0;
    if (b->err || n > 64 || b->pos + n > b->cap_bits) {
        b->err = 1;
        return 0;
    }
    for (unsigned i = 0; i < n; i++) {
        v = (v << 1) | ((b->buf[b->pos / 8] >> (7 - (b->pos % 8))) & 1u);
        b->pos++;
    }
    return v;
}

size_t bx_bytes_used(const bx_bits_t *b)
{
    return (b->pos + 7) / 8;
}

/* PrintableString FROM("A".."H"|"J".."N"|"P"|"R".."Z"|"0".."9"): 33 symbols,
 * six bits each, indexed in character-code order. */
static const char VIN_ALPHABET[] = "0123456789ABCDEFGHJKLMNPRSTUVWXYZ";

static int vin_index(char c)
{
    const char *p = c ? strchr(VIN_ALPHABET, c) : NULL;
    return p ? (int)(p - VIN_ALPHABET) : -1;
}

int bx_vin_valid(const char *vin)
{
    for (int i = 0; i < 17; i++) {
        if (vin_index(vin[i]) < 0) {
            return 0;
        }
    }
    return vin[17] == '\0';
}

static int in_range(long v, long lo, long hi)
{
    return v >= lo && v <= hi;
}

static int msd_valid(const bx_msd_t *m)
{
    if (!bx_vin_valid(m->vin) || !in_range(m->vehicle_type, 1, 13)) {
        return 0;
    }
    if (m->has_n1 && !(in_range(m->n1_dlat, -512, 511) && in_range(m->n1_dlon, -512, 511))) {
        return 0;
    }
    if (m->has_n2 && !(in_range(m->n2_dlat, -512, 511) && in_range(m->n2_dlon, -512, 511))) {
        return 0;
    }
    if (m->has_oad && !(in_range(m->impact_location, 0, 6) && in_range(m->dv_range_limit_kmh, 100, 255) &&
                        in_range(m->dvx_kmh, -255, 255) && in_range(m->dvy_kmh, -255, 255))) {
        return 0;
    }
    return 1;
}

static void put_delta(bx_bits_t *b, int lat, int lon)
{
    bx_put_bits(b, (uint64_t)(lat + 512), 10);
    bx_put_bits(b, (uint64_t)(lon + 512), 10);
}

/* The additional data is itself a PER encoding carried in an OCTET STRING. */
int bx_oad_encode(const bx_msd_t *m, uint8_t *out, size_t cap)
{
    bx_bits_t b;
    memset(out, 0, cap);
    bx_bits_init(&b, out, cap);
    bx_put_bits(&b, 0, 1);                      /* INCINFO extension bit */
    bx_put_bits(&b, m->has_rollover, 1);
    bx_put_bits(&b, 0, 1);                      /* IILocations extension bit */
    bx_put_bits(&b, m->impact_location, 3);
    if (m->has_rollover) {
        bx_put_bits(&b, m->rollover ? 1 : 0, 1);
    }
    bx_put_bits(&b, 0, 1);                      /* IIDeltaV extension bit */
    bx_put_bits(&b, (uint64_t)(m->dv_range_limit_kmh - 100), 8);
    bx_put_bits(&b, (uint64_t)(m->dvx_kmh + 255), 9);
    bx_put_bits(&b, (uint64_t)(m->dvy_kmh + 255), 9);
    return b.err ? -1 : (int)bx_bytes_used(&b);
}

int bx_msd_encode(const bx_msd_t *m, uint8_t *out, size_t cap)
{
    bx_bits_t b;
    if (!msd_valid(m)) {
        return -1;
    }
    memset(out, 0, cap);
    bx_bits_init(&b, out, cap);

    bx_put_bits(&b, 1, 8);                      /* ECallMessage.id: format 1 */
    bx_put_bits(&b, 0, 1);                      /* MSDMessage extension bit */
    bx_put_bits(&b, m->has_oad ? 1 : 0, 1);     /* optionalAdditionalData */

    bx_put_bits(&b, 0, 1);                      /* MSDStructure extension bit */
    bx_put_bits(&b, m->has_n1 ? 1 : 0, 1);
    bx_put_bits(&b, m->has_n2 ? 1 : 0, 1);
    bx_put_bits(&b, m->has_passengers ? 1 : 0, 1);

    bx_put_bits(&b, m->message_id, 8);
    bx_put_bits(&b, m->automatic ? 1 : 0, 1);
    bx_put_bits(&b, m->test_call ? 1 : 0, 1);
    bx_put_bits(&b, m->position_trusted ? 1 : 0, 1);
    bx_put_bits(&b, 0, 1);                      /* VehicleType extension bit */
    bx_put_bits(&b, (uint64_t)(m->vehicle_type - 1), 4);

    for (int i = 0; i < 17; i++) {
        bx_put_bits(&b, (uint64_t)vin_index(m->vin[i]), 6);
    }

    bx_put_bits(&b, 0, 1);                      /* propulsion extension bit */
    for (int i = 0; i < 6; i++) {               /* DEFAULT FALSE: presence */
        bx_put_bits(&b, (m->propulsion >> i) & 1u, 1);
    }
    for (int i = 0; i < 6; i++) {               /* present means TRUE */
        if ((m->propulsion >> i) & 1u) {
            bx_put_bits(&b, 1, 1);
        }
    }

    bx_put_bits(&b, m->timestamp, 32);
    bx_put_bits(&b, (uint32_t)m->latitude_mas + 0x80000000u, 32);
    bx_put_bits(&b, (uint32_t)m->longitude_mas + 0x80000000u, 32);
    bx_put_bits(&b, m->direction_2deg, 8);
    if (m->has_n1) {
        put_delta(&b, m->n1_dlat, m->n1_dlon);
    }
    if (m->has_n2) {
        put_delta(&b, m->n2_dlat, m->n2_dlon);
    }
    if (m->has_passengers) {
        bx_put_bits(&b, m->passengers, 8);
    }

    if (m->has_oad) {
        uint8_t oad[16];
        int n = bx_oad_encode(m, oad, sizeof oad);
        if (n < 0) {
            return -1;
        }
        bx_put_bits(&b, 2, 8);                  /* RELATIVE-OID length */
        bx_put_bits(&b, 8, 8);                  /* 8.1: Euro NCAP version 1 */
        bx_put_bits(&b, 1, 8);
        bx_put_bits(&b, (uint64_t)n, 8);        /* OCTET STRING length */
        for (int i = 0; i < n; i++) {
            bx_put_bits(&b, oad[i], 8);
        }
    }
    return b.err ? -1 : (int)bx_bytes_used(&b);
}

static void get_delta(bx_bits_t *b, int16_t *lat, int16_t *lon)
{
    *lat = (int16_t)((int)bx_get_bits(b, 10) - 512);
    *lon = (int16_t)((int)bx_get_bits(b, 10) - 512);
}

static int decode_oad(const uint8_t *in, size_t len, bx_msd_t *m)
{
    bx_bits_t b;
    bx_bits_init(&b, (uint8_t *)in, len);
    if (bx_get_bits(&b, 1)) {
        return -1;
    }
    m->has_rollover = (uint8_t)bx_get_bits(&b, 1);
    if (bx_get_bits(&b, 1)) {
        return -1;
    }
    m->impact_location = (uint8_t)bx_get_bits(&b, 3);
    if (m->has_rollover) {
        m->rollover = (uint8_t)bx_get_bits(&b, 1);
    }
    if (bx_get_bits(&b, 1)) {
        return -1;
    }
    m->dv_range_limit_kmh = (uint8_t)(bx_get_bits(&b, 8) + 100);
    m->dvx_kmh = (int16_t)((int)bx_get_bits(&b, 9) - 255);
    m->dvy_kmh = (int16_t)((int)bx_get_bits(&b, 9) - 255);
    return b.err ? -1 : 0;
}

int bx_msd_decode(const uint8_t *in, size_t len, bx_msd_t *m)
{
    bx_bits_t b;
    memset(m, 0, sizeof *m);
    if (len == 0 || len > BX_MSD_MAX) {
        return -1;
    }
    bx_bits_init(&b, (uint8_t *)in, len);
    if (bx_get_bits(&b, 8) != 1 || bx_get_bits(&b, 1) != 0) {
        return -1;
    }
    m->has_oad = (uint8_t)bx_get_bits(&b, 1);
    if (bx_get_bits(&b, 1)) {
        return -1;
    }
    m->has_n1 = (uint8_t)bx_get_bits(&b, 1);
    m->has_n2 = (uint8_t)bx_get_bits(&b, 1);
    m->has_passengers = (uint8_t)bx_get_bits(&b, 1);
    m->message_id = (uint8_t)bx_get_bits(&b, 8);
    m->automatic = (uint8_t)bx_get_bits(&b, 1);
    m->test_call = (uint8_t)bx_get_bits(&b, 1);
    m->position_trusted = (uint8_t)bx_get_bits(&b, 1);
    if (bx_get_bits(&b, 1)) {
        return -1;
    }
    m->vehicle_type = (uint8_t)(bx_get_bits(&b, 4) + 1);
    for (int i = 0; i < 17; i++) {
        unsigned idx = (unsigned)bx_get_bits(&b, 6);
        if (idx >= sizeof VIN_ALPHABET - 1) {
            return -1;
        }
        m->vin[i] = VIN_ALPHABET[idx];
    }
    if (bx_get_bits(&b, 1)) {
        return -1;
    }
    unsigned present = (unsigned)bx_get_bits(&b, 6);
    for (int i = 0; i < 6; i++) {
        if ((present >> (5 - i)) & 1u) {
            m->propulsion |= (uint8_t)(bx_get_bits(&b, 1) << i);
        }
    }
    m->timestamp = (uint32_t)bx_get_bits(&b, 32);
    m->latitude_mas = (int32_t)((uint32_t)bx_get_bits(&b, 32) - 0x80000000u);
    m->longitude_mas = (int32_t)((uint32_t)bx_get_bits(&b, 32) - 0x80000000u);
    m->direction_2deg = (uint8_t)bx_get_bits(&b, 8);
    if (m->has_n1) {
        get_delta(&b, &m->n1_dlat, &m->n1_dlon);
    }
    if (m->has_n2) {
        get_delta(&b, &m->n2_dlat, &m->n2_dlon);
    }
    if (m->has_passengers) {
        m->passengers = (uint8_t)bx_get_bits(&b, 8);
    }
    if (m->has_oad) {
        uint8_t oad[16];
        if (bx_get_bits(&b, 8) != 2 || bx_get_bits(&b, 8) != 8 || bx_get_bits(&b, 8) != 1) {
            return -1;
        }
        unsigned n = (unsigned)bx_get_bits(&b, 8);
        if (n > sizeof oad) {
            return -1;
        }
        for (unsigned i = 0; i < n; i++) {
            oad[i] = (uint8_t)bx_get_bits(&b, 8);
        }
        if (b.err || decode_oad(oad, n, m) != 0) {
            return -1;
        }
    }
    return (b.err || bx_bytes_used(&b) != len) ? -1 : 0;
}

double bx_mas_to_deg(int32_t mas)
{
    return (double)mas / 3600000.0;
}

int32_t bx_deg_to_mas(double deg)
{
    double v = deg * 3600000.0;
    return (int32_t)(v >= 0 ? v + 0.5 : v - 0.5);
}

void bx_hex(const uint8_t *in, size_t n, char *out)
{
    static const char d[] = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) {
        out[2 * i] = d[in[i] >> 4];
        out[2 * i + 1] = d[in[i] & 15];
    }
    out[2 * n] = '\0';
}
