/* Cheats list (TSFP): hold BACK (Switch: -) for half a second. A quick tap
 * of BACK still reaches the game (it is held back while the press might be a
 * hold, then sent on release). While the list is open the game gets no input:
 * up/down choose, A applies, B or BACK close it.
 *
 * TSFP's data (found 12-07, statically):
 *   0x00069900(n)        profile n: 0x7C0050 + n * 0x1F54 when the slot is in
 *                        use ([0x7BEDC0 + n * 0x1F54] != 0) and bit 0x800000
 *                        of [0x7DE458] is clear, else the default 0x6F11C0
 *   0x001CD200(on)       the developers' UNLOCK FEATURES switch (0x001CCF00,
 *                        frontNetwork.c, flag 0x75AEF4): on = -1 into profile
 *                        +0xBF0 .. +0xC4B (the unlock bit fields) and 4 into
 *                        the 48 award slots at +0x49C (0x18 apart)
 *   [0x7B0C7C]           the local player's controls (recomp_manual.c,
 *                        gyro); +0x14 -> the player, whose +0x7C -> its
 *                        character data
 * Health and ammo are not known yet: PROBE: SNAPSHOT / PROBE: COMPARE log
 * what changed in those three objects (and the objects the player points
 * at) between two presses, to find them on the console ([probe] lines).
 * TC:NYC's list: docs/tcny_clx_cheats.c.orig. */
#include "clx_settings.h"
#include "platform/overlay.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern ptrdiff_t g_xbox_mem_offset;

static volatile uint32_t *g32(uint32_t va)
{
    return (volatile uint32_t *)((uintptr_t)g_xbox_mem_offset + va);
}

static int valid(uint32_t va)
{
    return va > 0x10000 && va < 0x07F00000u;
}

static unsigned now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000);
}

static uint32_t controls(void)
{
    uint32_t c;
    if (!g_xbox_mem_offset)
        return 0;
    c = *g32(0x7B0C7C);
    return valid(c) ? c : 0;
}

/* In a level: the controls point at a player. */
static int in_game(void)
{
    uint32_t c = controls();
    return c && valid(*g32(c + 0x14));
}

static uint32_t profile(void)
{
    if (!g_xbox_mem_offset)
        return 0;
    if (!(*g32(0x7DE458) & 0x800000u) && *g32(0x7BEDC0))
        return 0x7C0050u;
    return 0x6F11C0u;
}

/* ── The cheats ───────────────────────────────────────────────────── */

static const char *do_unlock(void)
{
    uint32_t p = profile(), o;
    if (!p)
        return "NOT READY";
    for (o = 0xBF0; o < 0xC4C; o += 4)
        *g32(p + o) = 0xFFFFFFFFu;
    for (o = 0; o < 0x480; o += 0x18)
        *g32(p + 0x49C + o) = 4;
    printf("[cheat] everything unlocked in profile %08X (game's UNLOCK FEATURES)\n", p);
    return "DONE";
}

/* ── Probe: what changed between two presses ───────────────────────── */

#define PR_MAX 40
static struct { uint32_t va, size; char name[24]; uint32_t *data; } s_pr[PR_MAX];
static int s_npr, s_probe_no;

static void pr_add(uint32_t va, uint32_t size, const char *name)
{
    int i;
    if (!valid(va) || s_npr >= PR_MAX)
        return;
    for (i = 0; i < s_npr; i++)
        if (s_pr[i].va == va)
            return;
    s_pr[s_npr].va = va;
    s_pr[s_npr].size = size;
    snprintf(s_pr[s_npr].name, sizeof s_pr[s_npr].name, "%s", name);
    s_pr[s_npr].data = (uint32_t *)malloc(size);
    if (!s_pr[s_npr].data)
        return;
    memcpy(s_pr[s_npr].data, (const void *)g32(va), size);
    s_npr++;
}

static void pr_free(void)
{
    int i;
    for (i = 0; i < s_npr; i++)
        free(s_pr[i].data);
    s_npr = 0;
}

static const char *do_snapshot(void)
{
    uint32_t c = controls(), pl, ch, o;
    char nm[24];
    if (!c || !valid(pl = *g32(c + 0x14))) {
        /* Build 12: [0x7B0C7C] is empty in play (HW run 12). The game's
         * entity table [0x72F5E8] (0x2E8 bytes each, handle >> 22 = index)
         * and the heap objects its first 256 entries point at (+0x7C,
         * +0x80) instead. */
        uint32_t t = *g32(0x72F5E8), i;
        if (!valid(t))
            return "NO ENTITIES";
        pr_free();
        pr_add(t, 256 * 0x2E8, "entities");
        for (i = 0; i < 256 && s_npr < PR_MAX; i++) {
            uint32_t e = t + i * 0x2E8, k;
            for (k = 0x7C; k <= 0x80; k += 4) {
                uint32_t v = *g32(e + k);
                if (valid(v) && v > 0x89CD60u) {
                    snprintf(nm, sizeof nm, "ent%u+%X", i, k);
                    pr_add(v, 0x800, nm);
                }
            }
        }
        s_probe_no++;
        printf("[probe] snapshot %d: entity table %08X, %d regions\n", s_probe_no, t, s_npr);
        return "TAKEN";
    }
    pr_free();
    pr_add(c, 0x1800, "ctl");
    pr_add(pl, 0x1000, "player");
    ch = *g32(pl + 0x7C);
    pr_add(ch, 0x1000, "char");
    /* What the player points at (inventory, health parts...): heap objects,
     * not the XBE's own code and data. */
    for (o = 0; o < 0x400 && s_npr < PR_MAX; o += 4) {
        uint32_t v = *g32(pl + o);
        if (valid(v) && v != c && v != pl && v != ch && v > 0x89CD60u) {
            snprintf(nm, sizeof nm, "player+%X", o);
            pr_add(v, 0x400, nm);
        }
    }
    s_probe_no++;
    printf("[probe] snapshot %d: ctl %08X player %08X char %08X, %d regions\n",
           s_probe_no, c, pl, ch, s_npr);
    return "TAKEN";
}

static int plausible_float(uint32_t u)
{
    float f;
    memcpy(&f, &u, 4);
    return isfinite(f) && (u == 0 || (fabsf(f) > 1e-6f && fabsf(f) < 1e6f));
}

static const char *do_compare(void)
{
    int i, lines = 0, changed = 0;
    if (!s_npr)
        return "SNAPSHOT FIRST";
    printf("[probe] compare with snapshot %d (positions and timers change too):\n", s_probe_no);
    for (i = 0; i < s_npr; i++) {
        uint32_t o, n = s_pr[i].size / 4;
        for (o = 0; o < n; o++) {
            uint32_t a = s_pr[i].data[o], b = g32(s_pr[i].va)[o];
            float fa, fb;
            if (a == b)
                continue;
            changed++;
            if (lines >= 250)
                continue;
            memcpy(&fa, &a, 4);
            memcpy(&fb, &b, 4);
            if (plausible_float(a) && plausible_float(b) && (a > 0xFFFF || b > 0xFFFF))
                printf("[probe] %s %08X +%03X  %.4f -> %.4f\n", s_pr[i].name, s_pr[i].va, o * 4,
                       (double)fa, (double)fb);
            else
                printf("[probe] %s %08X +%03X  %d -> %d (%08X -> %08X)\n", s_pr[i].name,
                       s_pr[i].va, o * 4, (int)a, (int)b, a, b);
            lines++;
        }
        memcpy(s_pr[i].data, (const void *)g32(s_pr[i].va), s_pr[i].size);
    }
    printf("[probe] %d dwords changed (%d logged); snapshot renewed\n", changed, lines);
    s_probe_no++;
    return "LOGGED";
}

/* ── Zoom (gyro) ────────────────────────────────────────────────────
 * R3 zooms the weapon in TSFP; the gyro aims only while zoomed
 * (recomp_manual.c). The game's own zoom state is not known yet, so each
 * R3 press (button bit 0x80) toggles it here; CLX_GYRO_ZOOM=0 = always. */
static int s_zoom;

int clx_gyro_zoomed(void) { return s_zoom; }

/* Build 13: the Switch's L (the Xbox White button, report byte 9) toggles
 * it too, as the user asked. */
static void zoom_track(const unsigned char *r)
{
    static int was_r3, was_l;
    int r3 = (r[2] & 0x80) != 0, l = r[9] > 0x80;
    if ((r3 && !was_r3) || (l && !was_l)) {
        s_zoom = !s_zoom;
        printf("[gyro] %s: zoom %s\n", r3 && !was_r3 ? "R3" : "L", s_zoom ? "on (gyro aims)" : "off");
    }
    was_r3 = r3;
    was_l = l;
}

/* ── The list ─────────────────────────────────────────────────────── */

typedef struct {
    const char *label;
    const char *(*run)(void);
} Cheat;

static const Cheat k_cheats[] = {
    { "UNLOCK EVERYTHING",                 do_unlock },
    { "PROBE: SNAPSHOT",                   do_snapshot },
    { "PROBE: COMPARE",                    do_compare },
};
#define NCHEATS ((int)(sizeof k_cheats / sizeof k_cheats[0]))

static int s_open, s_sel;
static const char *s_msg;
static int s_msg_row = -1;

int clx_cheats_is_open(void) { return s_open; }

static void paint(void)
{
    const int sc = 2, lh = 20, w = 580, x0 = (OVL_W - w) / 2;
    const int h = 40 + NCHEATS * lh + 28, y0 = (OVL_H - h) / 2;
    const uint32_t white = OVL_RGBA(235, 235, 235, 255), grey = OVL_RGBA(150, 150, 160, 255);
    const uint32_t gold = OVL_RGBA(255, 210, 60, 255), green = OVL_RGBA(120, 230, 120, 255);
    int i;

    ovl_begin();
    ovl_rect(x0, y0, w, h, OVL_RGBA(14, 16, 24, 225));
    ovl_rect(x0, y0, w, 2, gold);
    ovl_text(x0 + (w - ovl_text_width(3, "CHEATS")) / 2, y0 + 10, 3, gold, "CHEATS");
    for (i = 0; i < NCHEATS; i++) {
        int y = y0 + 40 + i * lh;
        uint32_t c = i == s_sel ? gold : white;
        if (i == s_sel)
            ovl_rect(x0 + 6, y - 3, w - 12, lh, OVL_RGBA(60, 64, 96, 255));
        ovl_text(x0 + 16, y, sc, c, k_cheats[i].label);
        if (i == s_msg_row && s_msg)
            ovl_text(x0 + w - 20 - ovl_text_width(sc, s_msg), y, sc, green, s_msg);
    }
    ovl_text(x0 + 16, y0 + h - 20, 1, grey, "UP/DOWN CHOOSE   A APPLY   B CLOSE");
    ovl_publish(1);
}

/* The note, as in Sims3-NX: a small dark rounded card bottom left with
 * "HOLD (-) FOR CHEATS", outside levels only, for 1 minute from when it
 * first shows, or until the list is opened; then never again. */
static int s_hint_shown, s_hint_done;

static void round_rect(int x, int y, int w, int h, int r, uint32_t c)
{
    int i;
    for (i = 0; i < h; i++) {
        int dy = i < r ? r - i : i >= h - r ? i - (h - r - 1) : 0, dx = 0;
        if (dy)
            while ((dx + 1) * (dx + 1) + dy * dy <= r * r)
                dx++;
        else
            dx = r;
        ovl_rect(x + r - dx, y + i, w - 2 * (r - dx), 1, c);
    }
}

static void disc(int cx, int cy, int r, uint32_t c)
{
    int dy;
    for (dy = -r; dy <= r; dy++) {
        int dx = 0;
        while ((dx + 1) * (dx + 1) + dy * dy <= r * r)
            dx++;
        ovl_rect(cx - dx, cy + dy, 2 * dx + 1, 1, c);
    }
}

static void hint_tick(void)
{
    static unsigned first;
    unsigned now = now_ms();
    int want;
    if (!s_hint_done && (s_open || (first && (int)(now - first) >= 60000))) {
        s_hint_done = 1;
        printf("[cheat] hint done\n");
    }
    want = !s_hint_done && g_xbox_mem_offset && !in_game() && !s_open && !clx_menu_is_open()
           && !clx_prompt_is_on();
    if (want && !s_hint_shown) {
        const uint32_t card = OVL_RGBA(18, 26, 40, 230), grey = OVL_RGBA(165, 178, 196, 255);
        const uint32_t white = OVL_RGBA(245, 247, 250, 255), key = OVL_RGBA(90, 104, 128, 255);
        const char *label = "FOR CHEATS";
        int w = 7 + ovl_text_width(1, "HOLD") + 4 + 11 + 4 + ovl_text_width(1, label) + 7;
        int x = 12, y = OVL_H - 28, tx = x + 7;
        ovl_begin();
        round_rect(x, y, w, 15, 4, card);
        ovl_text(tx, y + 4, 1, grey, "HOLD");
        tx += ovl_text_width(1, "HOLD") + 4;
        disc(tx + 5, y + 7, 5, key);
        ovl_text(tx + 5 - ovl_text_width(1, "-") / 2, y + 4, 1, white, "-");
        tx += 11 + 4;
        ovl_text(tx, y + 4, 1, white, label);
        ovl_publish(1);
        s_hint_shown = 1;
        if (!first)
            first = now | 1;
        printf("[cheat] hint shown\n");
    } else if (!want && s_hint_shown) {
        if (!s_open && !clx_menu_is_open() && !clx_prompt_is_on())
            ovl_publish(0);
        s_hint_shown = 0;
    }
}

/* Called for every pad report before the settings menu sees it. Returns 1
 * when it used the report (the list is open). */
int clx_cheats_hook(unsigned char *r, unsigned host)
{
    static int holding, pulse;
    static unsigned prev, down_at, rep_at;
    unsigned b = host | r[2] | (unsigned)r[3] << 8, now = now_ms(), edge;
    int16_t ly = (int16_t)(r[14] | r[15] << 8), ry = (int16_t)(r[18] | r[19] << 8);

    static int cheats = -1;

    if (!s_open && !clx_menu_is_open())
        zoom_track(r);
    /* Build 13: the list and its "HOLD (-) FOR CHEATS" note are off in the
     * release (health/ammo not found yet); CLX_CHEATS=1 in clx_env.txt. */
    if (cheats < 0) {
        const char *e = getenv("CLX_CHEATS");
        cheats = e && *e == '1';
        printf("[cheat] list %s\n", cheats ? "on (hold -)" : "off (CLX_CHEATS=1 turns it on)");
    }
    if (!cheats)
        return 0;
    hint_tick();

    if (ly > 16000 || ry > 16000) b |= 0x01;
    if (ly < -16000 || ry < -16000) b |= 0x02;
    if (r[4] > 0x80) b |= 0x10000;
    if (r[5] > 0x80) b |= 0x20000;
    edge = b & ~prev;
    prev = b;

    if (!s_open) {
        if (clx_menu_is_open())
            return 0;
        /* A finished tap: send BACK on to the game for a few polls. */
        if (pulse > 0) {
            pulse--;
            r[2] |= 0x20;
            return 0;
        }
        if ((edge & 0x20) && !(b & 0x10)) {        /* BACK alone: maybe a hold */
            holding = 1;
            down_at = now;
        }
        if (holding) {
            if (b & 0x10) {                        /* + too: the settings combo */
                holding = 0;
                return 0;
            }
            if (!(b & 0x20)) {                     /* released early: a tap */
                holding = 0;
                pulse = 6;
                r[2] |= 0x20;
                return 0;
            }
            r[2] &= (unsigned char)~0x20;          /* still deciding */
            if ((int)(now - down_at) < 500)
                return 0;
            holding = 0;
            s_open = 1;
            s_msg = NULL;
            s_msg_row = -1;
            rep_at = now + 350;
            paint();
            printf("[cheat] list open\n");
            return 1;
        }
        return 0;
    }

    /* Open: the game sees nothing. BACK's own release must not close it. */
    if ((edge & 0x20) || (edge & 0x20000)) {
        s_open = 0;
        ovl_publish(0);
        printf("[cheat] list closed\n");
    } else {
        int dir = 0;
        if (edge & 0x03)
            rep_at = now + 350;
        else if ((b & 0x03) && (int)(now - rep_at) >= 0) {
            edge |= b & 0x03;
            rep_at = now + 120;
        }
        if (edge & 0x01) dir = -1;
        if (edge & 0x02) dir = 1;
        if (dir) {
            s_sel = (s_sel + dir + NCHEATS) % NCHEATS;
            paint();
        }
        if (edge & 0x10000) {
            s_msg = k_cheats[s_sel].run();
            s_msg_row = s_sel;
            paint();
        }
    }
    memset(r + 2, 0, 18);
    return 1;
}
