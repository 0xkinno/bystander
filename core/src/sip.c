/*
 * The SIP messages of a next-generation eCall (RFC 8147), and a strict parser
 * for the desk's answers. SPDX-License-Identifier: Apache-2.0
 */
#include "bx/bx.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define BOUNDARY "bystander-part"

typedef struct {
    char *p;
    size_t cap, len;
    int err;
} out_t;

static void put_raw(out_t *o, const void *data, size_t n)
{
    if (o->err || o->len + n + 1 > o->cap) {
        o->err = 1;
        return;
    }
    memcpy(o->p + o->len, data, n);
    o->len += n;
    o->p[o->len] = '\0';
}

static void put(out_t *o, const char *s)
{
    put_raw(o, s, strlen(s));
}

static void body_msd(out_t *b, const bx_call_t *c, const uint8_t *msd, size_t msd_len)
{
    char head[256];
    snprintf(head, sizeof head,
             "--" BOUNDARY "\r\n"
             "Content-Type: application/EmergencyCallData.eCall.MSD\r\n"
             "Content-ID: <msd-%u-%s@bystander>\r\n"
             "Content-Disposition: by-reference;handling=optional\r\n\r\n",
             (unsigned)c->cseq, c->incident_hex);
    put(b, head);
    put_raw(b, msd, msd_len);
    put(b, "\r\n");
}

/* Headers shared by INVITE and INFO, then the body with its length. */
static int finish(const bx_call_t *c, const char *method, const char *extra,
                  const out_t *body, char *out, size_t cap)
{
    out_t o = {out, cap, 0, 0};
    char head[900];
    const char *urn = c->automatic ? "urn:service:sos.ecall.automatic" : "urn:service:sos.ecall.manual";
    int n = snprintf(head, sizeof head,
             "%s %s SIP/2.0\r\n"
             "Via: SIP/2.0/UDP %s:%d;branch=z9hG4bK-%s-%u\r\n"
             "Max-Forwards: 70\r\n"
             "To: %s\r\n"
             "From: <sip:%s@%s>;tag=bx-%.8s\r\n"
             "Call-ID: %s@bystander\r\n"
             "CSeq: %u %s\r\n"
             "Contact: <sip:%s@%s:%d>\r\n"
             "%s"
             "Call-Info: <cid:msd-%u-%s@bystander>;purpose=EmergencyCallData.eCall.MSD\r\n"
             "X-Bystander-Incident: %s\r\n"
             "Content-Type: multipart/mixed; boundary=" BOUNDARY "\r\n"
             "Content-Length: %zu\r\n\r\n",
             method, urn, c->local_ip, c->local_port, c->incident_hex, (unsigned)c->cseq,
             urn, c->caller, c->local_ip, c->incident_hex, c->incident_hex,
             (unsigned)c->cseq, method, c->caller, c->local_ip, c->local_port, extra,
             (unsigned)c->cseq, c->incident_hex, c->incident_hex, body->len);
    if (n < 0 || (size_t)n >= sizeof head || body->err) {
        return -1;
    }
    put_raw(&o, head, (size_t)n);
    put_raw(&o, body->p, body->len);
    return o.err ? -1 : (int)o.len;
}

int bx_sip_invite(const bx_call_t *c, const uint8_t *msd, size_t msd_len, char *out, size_t cap)
{
    char store[BX_SIP_MAX];
    char part[900];
    out_t b = {store, sizeof store, 0, 0};

    /* No voice is sent: the offer is present so a desk can see the call shape. */
    snprintf(part, sizeof part,
             "--" BOUNDARY "\r\n"
             "Content-Type: application/sdp\r\n\r\n"
             "v=0\r\no=- 0 0 IN IP4 %s\r\ns=eCall\r\nc=IN IP4 %s\r\nt=0 0\r\n"
             "m=audio 49170 RTP/AVP 8\r\na=inactive\r\n",
             c->local_ip, c->local_ip);
    put(&b, part);
    snprintf(part, sizeof part,
             "--" BOUNDARY "\r\n"
             "Content-Type: application/pidf+xml\r\n"
             "Content-ID: <loc-%s@bystander>\r\n"
             "Content-Disposition: by-reference;handling=optional\r\n\r\n"
             "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
             "<presence xmlns=\"urn:ietf:params:xml:ns:pidf\" "
             "xmlns:gp=\"urn:ietf:params:xml:ns:pidf:geopriv10\" "
             "xmlns:gml=\"http://www.opengis.net/gml\" entity=\"pres:%s@bystander\">"
             "<tuple id=\"car\"><status><gp:geopriv><gp:location-info>"
             "<gml:Point srsName=\"urn:ogc:def:crs:EPSG::4326\"><gml:pos>%.6f %.6f</gml:pos></gml:Point>"
             "</gp:location-info><gp:usage-rules/><gp:method>gps</gp:method></gp:geopriv></status>"
             "</tuple></presence>\r\n",
             c->incident_hex, c->incident_hex, c->latitude_deg, c->longitude_deg);
    put(&b, part);
    body_msd(&b, c, msd, msd_len);
    put(&b, "--" BOUNDARY "--\r\n");

    snprintf(part, sizeof part,
             "Geolocation: <cid:loc-%s@bystander>\r\n"
             "Geolocation-Routing: no\r\n"
             "Accept: application/sdp, application/pidf+xml, application/EmergencyCallData.Control+xml\r\n"
             "Recv-Info: EmergencyCallData.eCall.MSD\r\n"
             "Allow: INVITE, ACK, CANCEL, BYE, INFO, OPTIONS\r\n",
             c->incident_hex);
    return finish(c, "INVITE", part, &b, out, cap);
}

int bx_sip_info_msd(const bx_call_t *c, const uint8_t *msd, size_t msd_len, char *out, size_t cap)
{
    char store[BX_SIP_MAX];
    out_t b = {store, sizeof store, 0, 0};
    body_msd(&b, c, msd, msd_len);
    put(&b, "--" BOUNDARY "--\r\n");
    return finish(c, "INFO", "Info-Package: EmergencyCallData.eCall.MSD\r\n"
                             "Content-Disposition: Info-Package\r\n",
                  &b, out, cap);
}

/* Case-insensitive search inside a length-bounded buffer. */
static const char *find_ci(const char *hay, size_t n, const char *needle)
{
    size_t m = strlen(needle);
    for (size_t i = 0; m && i + m <= n; i++) {
        size_t k = 0;
        while (k < m && tolower((unsigned char)hay[i + k]) == tolower((unsigned char)needle[k])) {
            k++;
        }
        if (k == m) {
            return hay + i;
        }
    }
    return NULL;
}

/* Finds a header line in the header section. Returns the value and its length. */
static const char *header(const char *msg, size_t len, const char *name, size_t *value_len)
{
    const char *end = find_ci(msg, len, "\r\n\r\n");
    size_t head_len = end ? (size_t)(end - msg) + 2 : len;
    size_t name_len = strlen(name);
    const char *line = msg;
    while (line < msg + head_len) {
        const char *eol = find_ci(line, head_len - (size_t)(line - msg), "\r\n");
        if (!eol) {
            break;
        }
        if ((size_t)(eol - line) > name_len && line[name_len] == ':' &&
            find_ci(line, name_len, name) == line) {
            const char *v = line + name_len + 1;
            while (v < eol && *v == ' ') {
                v++;
            }
            *value_len = (size_t)(eol - v);
            return v;
        }
        line = eol + 2;
    }
    return NULL;
}

bx_sip_kind_t bx_sip_parse(const char *msg, size_t len, const char *incident_hex)
{
    size_t n = 0;
    if (len < 12 || len > BX_SIP_MAX) {
        return BX_SIP_OTHER;
    }
    const char *call_id = header(msg, len, "Call-ID", &n);
    if (!call_id || strlen(incident_hex) != 32 || n < 32 || memcmp(call_id, incident_hex, 32) != 0) {
        return BX_SIP_OTHER;
    }
    int ack_true = find_ci(msg, len, "<ack received=\"true\"") != NULL;
    int ack_false = find_ci(msg, len, "<ack received=\"false\"") != NULL;
    if (memcmp(msg, "SIP/2.0 200", 11) == 0) {
        const char *cseq = header(msg, len, "CSeq", &n);
        if (!cseq || !find_ci(cseq, n, "INVITE")) {
            return BX_SIP_OTHER;
        }
        return ack_true ? BX_SIP_OK_ACKED : ack_false ? BX_SIP_MSD_REFUSED : BX_SIP_OK_NOT_ACKED;
    }
    if (memcmp(msg, "INFO ", 5) == 0 && find_ci(msg, len, "<request action=\"send-data\"")) {
        return BX_SIP_REQUEST_MSD;
    }
    if (memcmp(msg, "BYE ", 4) == 0) {
        return BX_SIP_BYE;
    }
    return BX_SIP_OTHER;
}

int bx_sip_reply_ok(const char *request, size_t len, char *out, size_t cap)
{
    static const char *const echo[] = {"Via", "To", "From", "Call-ID", "CSeq"};
    out_t o = {out, cap, 0, 0};
    put(&o, "SIP/2.0 200 OK\r\n");
    for (unsigned i = 0; i < sizeof echo / sizeof echo[0]; i++) {
        size_t n = 0;
        const char *v = header(request, len, echo[i], &n);
        if (v) {
            put(&o, echo[i]);
            put(&o, ": ");
            put_raw(&o, v, n);
            put(&o, "\r\n");
        }
    }
    put(&o, "Content-Length: 0\r\n\r\n");
    return o.err ? -1 : (int)o.len;
}
