/* Use real binary pairs from provision.py. Simulate only the flash writer and time. */
#include "authority.h"
#include <assert.h>
#include <stdio.h>

static uint8_t a[40], b[40], retired[40], replacement[40];
static const uint32_t uid_a[] = {0x01234567, 0x89abcdef, 0xfedcba98};
static const uint32_t uid_b[] = {0x11223344, 0x55667788, 0x99aabbcc};
static uint64_t journal[EA_SLOTS];
static unsigned writes;

static void read_record(const char *path, uint8_t *record)
{
    FILE *input = fopen(path, "rb");
    assert(input && fread(record, 1, EA_RECORD_BYTES, input) == EA_RECORD_BYTES);
    assert(fgetc(input) == EOF && !fclose(input));
}

static bool append(unsigned i, uint64_t value)
{
    assert(i < EA_SLOTS && journal[i] == UINT64_MAX);
    writes++;
    journal[i] = value;
    return true;
}

static bool torn(unsigned i, uint64_t value)
{
    journal[i] = (uint32_t)value;
    return true;
}

static bool failed(unsigned i, uint64_t value)
{
    (void)i;
    (void)value;
    return false;
}

static void denied(const uint8_t *record, const uint32_t *uid, ea_fault fault)
{
    ea_node n;
    cf_frame f;
    unsigned before = writes;
    ea_start(&n, record, uid, journal, append);
    assert(writes == before && n.state == EA_SILENT && !n.boot && n.fault == fault);
    assert(!ea_primary(&n) && !ea_probe(&n, 1, 0, &f));
}

static void invalid_assignments(void)
{
    uint8_t r[40] = {0};
    denied(r, uid_a, EA_RECORD);
    memset(r, 0xff, sizeof(r));
    denied(r, uid_b, EA_RECORD);
    denied(a, uid_b, EA_UID);
    denied(b, uid_a, EA_UID);
    for (unsigned i = 0; i < 3; ++i) {
        uint32_t uid[3];
        memcpy(uid, uid_a, sizeof(uid));
        uid[i] ^= 1;
        denied(a, uid, EA_UID);
    }
    for (unsigned i = 0; i < sizeof(r); ++i) {
        memcpy(r, a, sizeof(r));
        r[i] ^= 1;
        denied(r, uid_a, EA_RECORD);
    }
    /* Invalid semantics even with a recomputed CRC. */
    for (unsigned i = 0; i < 9; ++i) {
        memcpy(r, a, sizeof(r));
        switch (i) {
        case 0: r[4] = 0; break;
        case 1: r[5] = 3; break;
        case 2: ul_p32(r + 6, 0); break;
        case 3: ul_p32(r + 6, EA_REV_MAX + 1); break;
        case 4: ul_p32(r + 10, 0); break;
        case 5: memcpy(r + 26, r + 14, 12); break;
        case 6: memset(r + 26, 0, 12); break;
        case 7: memset(r + 26, 0xff, 12); break;
        case 8: r[3] = '1'; break; /* legacy format with a valid CRC */
        }
        ul_p16(r + 38, ul_crc(r, 38));
        denied(r, uid_a, EA_RECORD);
    }
}

static void boots(void)
{
    ea_node n;
    memset(journal, 0xff, sizeof(journal));
    ea_start(&n, a, uid_a, journal, failed);
    assert(n.state == EA_SILENT && n.fault == EA_JOURNAL);
    ea_start(&n, a, uid_a, journal, torn);
    assert(n.state == EA_SILENT && n.fault == EA_JOURNAL);
    denied(a, uid_a, EA_JOURNAL);
    memset(journal, 0xff, sizeof(journal));
    ea_start(&n, a, uid_a, journal, append);
    assert(ea_primary(&n) && n.boot == 0x1000 && n.assembly == 42);
    denied(b, uid_b, EA_JOURNAL);
    unsigned start = EA_HEADER_WORDS;
    journal[start + 1] = journal[start];
    journal[start] = UINT64_MAX;
    denied(a, uid_a, EA_JOURNAL);
    journal[start + 1] = UINT64_MAX;
    denied(a, uid_a, EA_JOURNAL); /* header only */
    for (unsigned i = start; i < EA_SLOTS; i++) {
        uint32_t id = 0x1000 + i - start;
        journal[i] = ((uint64_t)~id << 32) | id;
    }
    denied(a, uid_a, EA_JOURNAL);
    journal[EA_SLOTS - 1] = UINT64_MAX;
    ea_start(&n, a, uid_a, journal, append);
    assert(ea_primary(&n) && n.boot == 0x1000 + EA_SLOTS - start - 1);
    denied(a, uid_a, EA_JOURNAL);
    memset(journal, 0xff, sizeof(journal));
    journal[0] = UINT64_C(0xffffefff00001000); /* old unbound journal */
    denied(a, uid_a, EA_JOURNAL);
    for (unsigned i = 1; i <= EA_HEADER_WORDS; i++) {
        memset(journal, 0xff, sizeof(journal));
        memcpy(journal, a, 8 * i);
        denied(a, uid_a, EA_JOURNAL);
    }
}

static void role_history(void)
{
    ea_node n;
    uint8_t alternate[40];
    memset(journal, 0xff, sizeof(journal));
    ea_start(&n, a, uid_a, journal, append);
    ea_start(&n, retired, uid_a, journal, append);
    assert(n.state == EA_MONITOR && n.boot == 0x2001);
    memcpy(alternate, a, sizeof(alternate));
    ul_p32(alternate + 6, 2);
    ul_p16(alternate + 38, ul_crc(alternate, 38));
    denied(alternate, uid_a, EA_JOURNAL); /* same revision, different primary */
    for (unsigned i = 10; i <= 26; i += 16) {
        memcpy(alternate, retired, sizeof(alternate));
        alternate[i] ^= 1; /* different assembly or peer */
        ul_p16(alternate + 38, ul_crc(alternate, 38));
        denied(alternate, uid_a, EA_JOURNAL);
    }
    ea_start(&n, retired, uid_a, journal, append);
    assert(n.state == EA_MONITOR && n.boot == 0x2002);
    memcpy(alternate, a, sizeof(alternate));
    ul_p32(alternate + 6, 3);
    ul_p16(alternate + 38, ul_crc(alternate, 38));
    ea_start(&n, alternate, uid_a, journal, append);
    assert(ea_primary(&n) && n.boot == 0x3003);
    denied(retired, uid_a, EA_JOURNAL);
    journal[EA_HEADER_WORDS + 1] ^= UINT64_C(0x0000080000000800);
    denied(alternate, uid_a, EA_JOURNAL); /* inconsistent history, complement intact */
}

static void probes(void)
{
    ea_node n;
    cf_frame f, reply;
    memset(journal, 0xff, sizeof(journal));
    ea_start(&n, a, uid_a, journal, append);
    assert(n.state == EA_SAFE && !n.pending && !n.received);
    assert(!ea_probe(&n, 0, 0, &f) && !ea_probe(&n, DR_LTE_NODE, 0, &f));
    assert(!ea_probe(&n, DR_PAYLOAD_NODE, 0, &f));
    assert(ea_probe(&n, 1, 0, &f) && ea_allowed(&n, &f));
    assert(f.id == 0x700 && f.size == 8 && f.data[1] == 1 && ul_u32(f.data + 4) == n.boot);
    for (unsigned i = 0; i < 8; ++i) {
        cf_frame forged = f;
        forged.data[i] ^= 1;
        assert(!ea_allowed(&n, &forged));
    }
    cf_frame power = f;
    power.id = 0x6a0;
    assert(!ea_allowed(&n, &power) && !ea_probe(&n, DR_COMMS_NODE, 1, &f));
    assert(dr_respond(&f, 1, 99, &reply));
    ea_start(&n, a, uid_a, journal, append);
    assert(n.boot == 0x1001 && !n.pending && !ea_allowed(&n, &f));
    uint32_t t = UINT32_MAX - 20;
    assert(ea_probe(&n, 1, t, &f));
    ea_observe(&n, &reply, t + 1);
    assert(n.pending && !n.observation.seen);
    assert(dr_respond(&f, 1, 100, &reply));
    reply.id++;
    ea_observe(&n, &reply, t + 2);
    assert(n.pending && !n.observation.seen);
    reply.id--;
    ea_observe(&n, &reply, t + DR_TIMEOUT_MS);
    assert(!n.pending && !n.observation.seen);
    assert(!ea_probe(&n, 2, t + 1999, &f) && ea_probe(&n, 2, t + 2000, &f));
    assert(dr_respond(&f, 2, 101, &reply));
    ea_observe(&n, &reply, t + 2001);
    assert(!n.pending && n.observation.boot == 101 && !ea_allowed(&n, &f));
    reply.data[7]++;
    ea_observe(&n, &reply, t + 2002);
    assert(n.observation.boot == 101 && n.state == EA_SAFE);
    assert(ea_probe(&n, 1, t + 4000, &f));
    ea_inhibit(&n, EA_BUS);
    assert(!ea_allowed(&n, &f) && !n.pending && !n.observation.seen);
    assert(!ea_probe(&n, 1, t + 6000, &f));
    ea_start(&n, retired, uid_a, journal, append);
    assert(n.state == EA_MONITOR && !ea_primary(&n));
    denied(a, uid_a, EA_JOURNAL);
}

static void monitor_and_transfer(void)
{
    ea_node n;
    cf_frame f;
    memset(journal, 0xff, sizeof(journal));
    ea_start(&n, b, uid_b, journal, append);
    assert(n.state == EA_MONITOR && n.boot == 0x1800);
    assert(!ea_probe(&n, 1, 0, &f) && !ea_probe(&n, 2, 0, &f));
    assert(dr_request(1, 2, 0x2000, &f));
    ea_observe(&n, &f, 0);
    assert(!n.observation.seen);
    assert(dr_request(1, 2, 0x1000, &f));
    ea_observe(&n, &f, 1);
    assert(n.observation.state == DR_ONLINE && !ea_allowed(&n, &f));
    ea_expire(&n, DR_STALE_MS);
    assert(n.observation.state == DR_ONLINE);
    f.id = 0x711;
    ea_observe(&n, &f, DR_STALE_MS + 1);
    assert(n.observation.state == DR_STALE && n.observation.last_seen == 1 && n.last_id == 0x711);
    assert(dr_request(1, 4, 0x1005, &f));
    ea_observe(&n, &f, 40000);
    ea_expire(&n, 70000);
    for (unsigned i = 0; i < 3; ++i) {
        assert(dr_request(1, i == 0 ? 5 : i + 2, i == 0 ? 0x1004 : 0x1005, &f));
        ea_observe(&n, &f, 70001 + i);
        assert(n.observation.state == DR_STALE && n.observation.boot == 0x1005);
        assert(n.observation.last_seen == 40000 && n.observed_nonce == 4);
    }
    assert(dr_request(2, 5, 0x1005, &f));
    ea_observe(&n, &f, 70100);
    assert(n.observation.state == DR_ONLINE && n.observed_nonce == 5);
    assert(dr_request(1, 1, 0x1006, &f));
    ea_observe(&n, &f, 70200);
    assert(n.observation.boot == 0x1006 && n.observed_nonce == 1);
    assert(!ea_probe(&n, 2, UINT32_MAX, &f) && n.state == EA_MONITOR);
    ea_inhibit(&n, EA_BUS);
    ea_observe(&n, &f, 70300);
    assert(n.state == EA_SILENT && !ea_primary(&n) && n.observation.state == DR_STALE);
    assert(n.observation.last_seen == 70200 && n.observation.boot == 0x1006 && n.observed_nonce == 1);
    ea_start(&n, b, uid_b, journal, append);
    assert(n.state == EA_MONITOR && !n.observation.seen);
    ea_start(&n, replacement, uid_b, journal, append);
    assert(ea_primary(&n) && n.boot == 0x2802 && !n.pending && ea_probe(&n, 1, 0, &f));
    denied(b, uid_b, EA_JOURNAL);
}

int main(int argc, char **argv)
{
    assert(argc == 5);
    read_record(argv[1], a);
    read_record(argv[2], b);
    read_record(argv[3], retired);
    read_record(argv[4], replacement);
    invalid_assignments();
    boots();
    role_history();
    probes();
    monitor_and_transfer();
    return 0;
}
