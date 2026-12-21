/* Host-only. Exercise the exact operator line parser and the merged Feather peer. */
#include "probe.h"
#include "responder.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>

static action line(probe *p, const char *s, uint32_t now)
{
    while (*s) assert(feed(p, *s++, now) == MORE);
    return feed(p, '\n', now);
}

static void prepare(probe *p, const char *name, char out[32], uint32_t now)
{
    assert(line(p, "status\r", now) == SHOW && p->code);
    snprintf(out, 32, "%s %08" PRIx32, name, p->code);
    if (!strcmp(name, "discover")) strcat(out, " 0000002a");
}

static void interlocks(void)
{
    char cmd[32];
    probe p = {.boot = 0x101};
    assert(line(&p, "pulse 00000000", 0) == REFUSED);
    const char *bad[] = {"pulse", "discover", "send 6a0", "eps", "safe ", "status\rX",
                         "0123456789012345678901234567890123456789", "pulse 00000000"};
    for (unsigned i = 0; i < sizeof bad / sizeof *bad; i++) {
        prepare(&p, "pulse", cmd, 10);
        assert(line(&p, bad[i], 11) == REFUSED && !p.code);
        assert(line(&p, cmd, 12) == REFUSED);
    }
    prepare(&p, "discover", cmd, 13);
    assert(line(&p, "safe", 14) == SHOW && !p.code);
    assert(line(&p, cmd, 15) == REFUSED);
    prepare(&p, "pulse", cmd, 16);
    assert(feed(&p, 'p', 17) == MORE);
    assert(feed(&p, -1, 17) == MORE && !p.code);
    assert(line(&p, cmd + 1, 18) == REFUSED);
    prepare(&p, "pulse", cmd, 19);
    assert(feed(&p, 0, 19) == MORE);
    assert(line(&p, cmd, 19) == REFUSED);
    prepare(&p, "pulse", cmd, 20);
    assert(line(&p, "status", 21) == SHOW);
    assert(line(&p, cmd, 22) == REFUSED);
    const char *boots[] = {"", " 00000000", " x000002a", " 0000002a ", " 2a"};
    for (unsigned i = 0; i < sizeof boots / sizeof *boots; i++) {
        assert(line(&p, "status", 24) == SHOW);
        snprintf(cmd, sizeof cmd, "discover %08" PRIx32 "%s", p.code, boots[i]);
        assert(line(&p, cmd, 25) == REFUSED);
    }
    assert(!p.sequence);
    uint32_t t = UINT32_MAX - 555;
    prepare(&p, "pulse", cmd, t);
    assert(line(&p, cmd, t + CODE_US) == REFUSED);
    prepare(&p, "pulse", cmd, t);
    assert(line(&p, cmd, t + 1) == SHOOT && !p.code);
    assert(line(&p, "status", t + GAP_US) == SHOW && !p.code);
    assert(line(&p, cmd, t + GAP_US + 1) == REFUSED);
    prepare(&p, "pulse", cmd, t + GAP_US + 1);
    p.locked = true;
    assert(line(&p, cmd, t + GAP_US + 1) == REFUSED);
    assert(line(&p, "status", 3000000) == SHOW && !p.code);
    p.locked = false;
    p.sequence = UINT16_MAX;
    assert(line(&p, "status", 3000001) == SHOW && !p.code);
}

static void boot_guard(void)
{
    char old[32], fresh[32];
    uint32_t t = UINT32_MAX - 1000;
    probe p = {.boot = 0x101, .last = t, .cooling = true};
    assert(line(&p, "status", t + GAP_US - 1) == SHOW && !p.code);
    prepare(&p, "pulse", old, t + GAP_US);
    assert(line(&p, old, t + GAP_US) == SHOOT);
    probe next = {.boot = 0x102, .last = t, .cooling = true};
    prepare(&next, "pulse", fresh, t + GAP_US);
    assert(strcmp(fresh, old) && line(&next, old, t + GAP_US) == REFUSED);
    assert(!next.sequence && !next.code);
    next.serial = UINT16_MAX - 1;
    prepare(&next, "pulse", fresh, 5000000);
    assert(line(&next, "status", 5000001) == SHOW && next.locked && !next.code);
    probe missing = {0};
    assert(line(&missing, "status", 5000000) == SHOW && !missing.code);
}

static void peer_modes(void)
{
    probe p = {.boot = 0x101};
    bq_peer peer = {.boot = 42};
    char cmd[32];
    cf_frame f;
    assert(bq_arm(&peer, ACK_ONLY));
    prepare(&p, "discover", cmd, 0);
    assert(line(&p, cmd, 1) == SHOOT);
    bq_receive(&peer, &p.frame, 0);
    assert(!bq_next(&peer, &f, 1));
    bq_stop(&peer, NO_FAULT);
    assert(bq_arm(&peer, EPS_READ_ONLY));
    prepare(&p, "pulse", cmd, 3000000);
    assert(line(&p, cmd, 3000000) == SHOOT);
    assert(p.frame.id == 0x310 && p.frame.size == 8 && !memcmp(p.frame.data, "BQ02", 4));
    assert(ul_u32(p.frame.data + 4) == 2);
    bq_receive(&peer, &p.frame, 3000);
    assert(!bq_next(&peer, &f, 3001));
    for (int i = 3; i <= 100; i++) {
        uint32_t t = i * 3000u;
        prepare(&p, "discover", cmd, t * 1000);
        assert(line(&p, cmd, t * 1000) == SHOOT);
        assert(p.frame.id == 0x700 && p.frame.size == 8 && ul_u16(p.frame.data + 2) == i);
        assert(ul_u32(p.frame.data + 4) == (BQ02_REVISION << 12));
        bq_receive(&peer, &p.frame, t);
        assert(bq_next(&peer, &f, t) && valid_reply(&p, &f));
        bq_sent(&peer, t, true);
        cf_frame bad = f;
        bad.id = 0x702;
        assert(!valid_reply(&p, &bad));
        bad = f;
        bad.size--;
        assert(!valid_reply(&p, &bad));
        bad = f;
        bad.data[3]--;
        assert(!valid_reply(&p, &bad));
        bad = f;
        ul_p32(bad.data + 4, 0);
        assert(!valid_reply(&p, &bad));
        ul_p32(bad.data + 4, 43);
        assert(!valid_reply(&p, &bad));
        assert(!peer.reports && peer.phase == PROBED);
    }
}

int main(void)
{
    interlocks();
    boot_guard();
    peer_modes();
    puts("PASS source controls and Feather discovery");
}
