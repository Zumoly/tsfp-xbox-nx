/* Temporary probes used on the PC harness 11-18/19 to find the New Game crash
 * and the mission load stall (removed from recomp_manual.c). */

/* ── TEMP probe (PC harness, 11-18): who returns a stack address as a new
 * menu object? TCNY_PROBE=1 logs every create (message 12) result of
 * sub_00255490 and every result of the factory sub_0024FB20. */
extern void sub_00255490_gen(void);
extern void sub_0024FB20_gen(void);
static int tcny_probe(void)
{
    static int on = -1;
    if (on < 0) { const char *e = getenv("TCNY_PROBE"); on = e && *e == '1'; }
    return on;
}
/* TEMP probe: the level-start state machine (sub_00083C40 calls
 * this->[0x2A98](this, [0x2A9C], [0x2AA0]) each frame and stores the result in
 * [0x2A9C]). TCNY_PROBE_STATE=1 logs every change of the three words. */
extern void sub_00083C40_gen(void);
void sub_00083C40(void)
{
    static int on = -1;
    static uint32_t last_fn, last_st, last_arg, last_obj;
    uint32_t self = ecx;
    if (on < 0) { const char *e = getenv("TCNY_PROBE_STATE"); on = e && *e == '1'; }
    sub_00083C40_gen();
    if (on && self) {
        uint32_t fn = MEM32(self + 0x2A98), st = MEM32(self + 0x2A9C), arg = MEM32(self + 0x2AA0);
        if (fn != last_fn || st != last_st || arg != last_arg || self != last_obj) {
            fprintf(stderr, "[state] obj %08X fn %08X state %d arg %d\n", self, fn, (int)st, (int)arg);
            last_fn = fn; last_st = st; last_arg = arg; last_obj = self;
        }
    }
}

/* TEMP probe: city streamer readiness (sub_00147C40 = AND of three parts).
 * TCNY_PROBE_STATE=1 logs each part's answer when it changes. */
extern void sub_00146FC0_gen(void);
extern void sub_00146CA0_gen(void);
extern void sub_001472E0_gen(void);
extern void sub_00147C40_gen(void);
static void tcny_ready_log(const char *what, uint32_t self, uint32_t r, uint32_t *last)
{
    static int on = -1;
    if (on < 0) { const char *e = getenv("TCNY_PROBE_STATE"); on = e && *e == '1'; }
    if (on && r != *last) {
        fprintf(stderr, "[ready] %s this=%08X -> %u\n", what, self, r);
        *last = r;
    }
}
void sub_00146FC0(void) { static uint32_t l = 9; uint32_t s = ecx; sub_00146FC0_gen(); tcny_ready_log("146FC0 (+4FA0)", s, eax & 0xFF, &l); }
void sub_00146CA0(void) { static uint32_t l = 9; uint32_t s = ecx; sub_00146CA0_gen(); tcny_ready_log("146CA0 (+D0)", s, eax & 0xFF, &l); }
void sub_001472E0(void) { static uint32_t l = 9; uint32_t s = ecx; sub_001472E0_gen(); tcny_ready_log("1472E0 (+55B0)", s, eax & 0xFF, &l); }
void sub_00147C40(void)
{
    static uint32_t l = 9;
    static unsigned n;
    uint32_t s = ecx, v = MEM32(esp + 4);
    if (getenv("TCNY_PROBE_STATE") && n++ % 300 == 0 && v) {
        float f[4];
        memcpy(f, (const void *)XBOX_PTR(v), sizeof f);
        fprintf(stderr, "[ready] 147C40 pos %08X = (%g, %g, %g, %g) flags +1=%u +4=%u\n",
                v, f[0], f[1], f[2], f[3], MEM8(s + 1), MEM8(s + 4));
    }
    sub_00147C40_gen();
    tcny_ready_log("147C40 all", s, eax & 0xFF, &l);
}

/* TEMP probe: per-cell slot state machine sub_00137600 (thiscall slot,
 * args ctx, x, y; state at slot+0x24, cell at slot+4/+8, countdown +0x14,
 * resource +0x1C, wanted flag +0x2C). Logs a slot when (state, result,
 * cell) changes. TCNY_PROBE_STATE=1. */
extern void sub_00137600_gen(void);
void sub_00137600(void)
{
    static int on = -1;
    static struct { uint32_t slot, st, ret, x, y; } seen[64];
    static unsigned nseen;
    uint32_t slot = ecx, x = MEM32(esp + 8), y = MEM32(esp + 12), st0 = MEM32(slot + 0x24);
    unsigned i;
    if (on < 0) { const char *e = getenv("TCNY_PROBE_STATE"); on = e && *e == '1'; }
    sub_00137600_gen();
    if (!on)
        return;
    for (i = 0; i < nseen && seen[i].slot != slot; i++)
        ;
    if (i == nseen && nseen < 64)
        seen[nseen++].slot = slot;
    if (i < 64 && (seen[i].st != MEM32(slot + 0x24) || seen[i].ret != (eax & 0xFF)
                   || seen[i].x != x || seen[i].y != y)) {
        seen[i].st = MEM32(slot + 0x24); seen[i].ret = eax & 0xFF; seen[i].x = x; seen[i].y = y;
        fprintf(stderr, "[cell] slot %08X want (%d,%d) state %u->%u ret %u | cell (%d,%d)"
                " cnt %u res %08X wanted %u +18 %u vt %08X vt1 %08X\n",
                slot, (int)x, (int)y, st0, MEM32(slot + 0x24), eax & 0xFF,
                (int)MEM32(slot + 4), (int)MEM32(slot + 8), MEM32(slot + 0x14),
                MEM32(slot + 0x1C), MEM8(slot + 0x2C), MEM32(slot + 0x18),
                MEM32(slot), MEM32(slot) ? MEM32(MEM32(slot) + 4) : 0);
    }
}

/* TEMP probe: streamer asset requests (sub_001368D0, thiscall asset entry,
 * args queue, request) and their completion (sub_0013CB50, thiscall asset,
 * arg result). TCNY_PROBE_STATE=1. */
extern void sub_001368D0_gen(void);
extern void sub_0013CB50_gen(void);
void sub_001368D0(void)
{
    uint32_t a = ecx, q = MEM32(esp + 4), r = MEM32(esp + 8);
    if (getenv("TCNY_PROBE_STATE"))
        fprintf(stderr, "[asset] enqueue entry %08X queue %08X req %08X (+4 %08X state %u refs %u)\n",
                a, q, r, MEM32(a + 4), MEM16(a + 0xC), MEM16(a + 8));
    sub_001368D0_gen();
}
void sub_0013CB50(void)
{
    uint32_t a = ecx, r = MEM32(esp + 4);
    sub_0013CB50_gen();
    if (getenv("TCNY_PROBE_STATE"))
        fprintf(stderr, "[asset] complete entry %08X arg %08X -> state %u\n", a, r, MEM16(a + 0xC));
}

/* TEMP probe: the process method that never succeeds (vt1 of class
 * 0x002D9E0C): it waits for streamer assets 0x40 and 0x41. Logs their
 * entries every 300 calls. TCNY_PROBE_STATE=1. */
extern void sub_0013C240_gen(void);
void sub_0013C240(void)
{
    static unsigned n;
    uint32_t ctx = MEM32(esp + 4);
    sub_0013C240_gen();
    if (getenv("TCNY_PROBE_STATE") && n++ % 300 == 0 && ctx) {
        uint32_t table = MEM32(ctx + 0x2C), id;
        for (id = 0x40; id <= 0x41; id++) {
            uint32_t base = MEM32(table + id * 0x54 + 0x2C);
            uint32_t e = table + (id - base) * 0x54;
            fprintf(stderr, "[asset] wait id %02X entry %08X: +0 %08X +4 %08X refs %u state %u +10 %08X +14 %08X (base %u) ret %u\n",
                    id, e, MEM32(e), MEM32(e + 4), MEM16(e + 8), MEM16(e + 0xC),
                    MEM32(e + 0x10), MEM32(e + 0x14), base, eax & 0xFF);
        }
    }
}

/* TEMP probe: file layer chunk queue (sub_0024BC80 queue a chunk, thiscall
 * file entry; args unk, buf, ..., callback, cbarg) and the chunk completion
 * callbacks sub_0024C080 / sub_0024C120. TCNY_PROBE_STATE=1. */
extern void sub_0024BC80_gen(void);
extern void sub_0024C080_gen(void);
extern void sub_0024C120_gen(void);
void sub_0024BC80(void)
{
    if (getenv("TCNY_PROBE_STATE"))
        fprintf(stderr, "[chunk] queue file %08X args %08X %08X %08X %08X %08X %08X cb %08X cbarg %08X\n",
                ecx, MEM32(esp + 4), MEM32(esp + 8), MEM32(esp + 12), MEM32(esp + 16),
                MEM32(esp + 20), MEM32(esp + 24), MEM32(esp + 28), MEM32(esp + 32));
    sub_0024BC80_gen();
}
void sub_0024C080(void)
{
    if (getenv("TCNY_PROBE_STATE"))
        fprintf(stderr, "[chunk] done080 args %08X %08X %08X %08X\n",
                MEM32(esp + 4), MEM32(esp + 8), MEM32(esp + 12), MEM32(esp + 16));
    sub_0024C080_gen();
}
void sub_0024C120(void)
{
    if (getenv("TCNY_PROBE_STATE"))
        fprintf(stderr, "[chunk] done120 args %08X %08X %08X %08X\n",
                MEM32(esp + 4), MEM32(esp + 8), MEM32(esp + 12), MEM32(esp + 16));
    sub_0024C120_gen();
}

void sub_00255490(void)
{
    uint32_t msg = MEM32(esp + 4), self = ecx, sp = esp;
    sub_00255490_gen();
    if (tcny_probe() && esp - sp != 0x10)
        fprintf(stderr, "[probe] 255490 this=%08X msg %u: esp in %08X out %08X (delta %d, want 16)\n",
                self, msg, sp, esp, (int)(esp - sp));
    if (msg == 12 && tcny_probe())
        fprintf(stderr, "[probe] 255490 this=%08X msg 12 -> eax %08X (esp in %08X out %08X)\n",
                self, eax, sp, esp);
}
void sub_0024FB20(void)
{
    uint32_t hash = MEM32(esp + 4), self = ecx, sp = esp;
    sub_0024FB20_gen();
    if (tcny_probe())
        fprintf(stderr, "[probe] factory this=%08X type %08X -> eax %08X (esp in %08X out %08X)\n",
                self, hash, eax, sp, esp);
}

