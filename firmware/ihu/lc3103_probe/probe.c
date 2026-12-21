#include "probe.h"
#include <stdio.h>
#include <inttypes.h>

void expire(probe *p, uint32_t now)
{
    if (now - p->issued >= CODE_US) p->code = 0;
    if (now - p->last >= GAP_US) p->cooling = false;
}

static uint32_t boot_id(const char *s)
{
    uint32_t value = 0;
    if (strlen(s) != 8) return 0;
    for (; *s; s++) {
        const char *digits = "0123456789abcdef";
        const char *digit = strchr(digits, *s);
        if (!digit) return 0;
        value = (value << 4) | (uint32_t)(digit - digits);
    }
    return value;
}

static action command(probe *p, uint32_t now)
{
    uint32_t code = p->code;
    p->code = 0; /* Every completed line consumes the previous interlock. */
    if (!strcmp(p->line, "safe")) return SHOW;
    if (!strcmp(p->line, "status")) {
        if (!p->locked && !p->cooling && p->boot && p->sequence < UINT16_MAX) {
            if (p->serial == UINT16_MAX) p->locked = true;
            else {
                p->issued = now;
                /* One code per boot and issue number. Never wrap either field. */
                p->code = ((uint32_t)p->boot << 16) | ++p->serial;
            }
        }
        return SHOW;
    }
    if (!code || (code >> 16) != p->boot || p->locked || p->cooling || p->sequence == UINT16_MAX) return REFUSED;
    char pulse[24], discover[24];
    snprintf(pulse, sizeof pulse, "pulse %08" PRIx32, code);
    snprintf(discover, sizeof discover, "discover %08" PRIx32 " ", code);
    if (!strcmp(p->line, pulse)) {
        p->frame = (cf_frame){.id = PULSE_ID, .size = 8, .data = {'B','Q','0','2'}};
        ul_p32(p->frame.data + 4, ++p->sequence);
    } else if (!strncmp(p->line, discover, strlen(discover))) {
        p->expected_boot = boot_id(p->line + strlen(discover));
        if (!p->expected_boot) return REFUSED;
        /* Synthetic primary A, slot zero. Valid only on the isolated fixture. */
        if (!dr_request(DR_EPS_NODE, ++p->sequence, (uint32_t)BQ02_REVISION << 12,
                        &p->frame)) return REFUSED;
    } else return REFUSED;
    p->last = now;
    p->cooling = true;
    return SHOOT;
}

/* LF or CRLF. A damaged line, including a UART loss marker (-1),
 * cannot be spliced to a later command, even across timer wrap. */
action feed(probe *p, int c, uint32_t now)
{
    expire(p, now);
    if (c == '\n') {
        p->line[p->used] = 0;
        p->used = 0;
        p->cr = false;
        if (!p->discard) return command(p, now);
        p->discard = false;
        return REFUSED;
    }
    if (p->discard) return MORE;
    if (!p->cr && c == '\r') p->cr = true;
    else if (p->cr || c < 32 || c > 126 || p->used == sizeof p->line - 1) {
        p->discard = true;
        p->code = 0;
    } else p->line[p->used++] = (char)c;
    return MORE;
}

bool valid_reply(const probe *p, const cf_frame *reply)
{
    return p->frame.id == DR_QUERY_ID && dr_matches(reply, DR_EPS_NODE, p->sequence) &&
           ul_u32(reply->data + 4) == p->expected_boot;
}
