/* Cheats list: hold BACK (Switch: -) for half a second. A quick tap of BACK
 * still reaches the game (it is held back while the press might be a hold,
 * then sent on release). While the list is open the game gets no input:
 * up/down choose, A applies (or toggles), B or BACK close it.
 *
 * TC:NYC's player data (found 11-21, PC harness):
 *   [0x00360E00]          the career object (the HUD's money is read from it)
 *     +0x1E0              money (dollars); +0x1E4 the HUD's displayed count
 *     +0x200 / +0x204     good / bad cop points
 *     +0x2A8 .. +0x2E0    crime level per precinct zone (15 dwords)
 *     +0x1B8 -> object    the player character (class base ctor
 *                         sub_00112880, vtable 0x2D9654); its health part
 *                         (sub_00118CC0, vtable 0x2D9768) sits at +0x6F0
 *                         and keeps health as a float at its +0xAC (100.0),
 *                         so health = float at character +0x79C
 * Every offset can be overridden for testing: CLX_CHEAT_<NAME>=<hex>.
 * CLX_CHEAT_TEST=<list> applies cheats once, 60 s into play, without the
 * menu (money,good,bad0,crimereset,nocrime,hp50,taco); it also logs both
 * characters' health every 2 s. */
#include "clx_settings.h"
#include "platform/overlay.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern ptrdiff_t g_xbox_mem_offset;

#define CAREER_PTR 0x00360E00u

static uint32_t off_money = 0x1E0, off_money_shown = 0x1E4;
static uint32_t off_good = 0x200, off_bad = 0x204;
static uint32_t off_crime = 0x2A8, n_crime = 15, crime_reset = 1;
static uint32_t off_player = 0x1B8, off_char = 0x6A4, off_hp = 0xBC, hp_max = 100, taco_cost = 20;

static volatile uint32_t *g32(uint32_t va)
{
    return (volatile uint32_t *)((uintptr_t)g_xbox_mem_offset + va);
}

static int valid(uint32_t va)
{
    return va > 0x1000 && va < 0x08000000u;
}

static uint32_t career(void)
{
    uint32_t c;
    if (!g_xbox_mem_offset)
        return 0;
    c = *g32(CAREER_PTR);
    return valid(c) ? c : 0;
}

/* The player character: [career +0x1B8] is a controller object whose
 * +0x6A4 points at the character (found 11-21 on PC by scanning for health
 * parts and lowering each; the game's own regen then raised it back). The
 * [career +0x1BC] object has the same pointer at +0x2A4. A character is
 * recognised by its health part's vtable (its own vtable 0x2D9654 on PC
 * may differ for a derived class, so it is not required). On the Switch the
 * fixed offsets missed once (build 38, "NOT IN GAME"), so when they fail
 * both controller objects are searched for the character they point at
 * most often (on PC the player had 17 + 17 such pointers). */
/* The game's own "current player character" pointer (its ZOMBIEFIED cheat
 * reads it too): set indoors and outdoors alike, where [career +0x1B8] is
 * empty inside the precinct (that is why the taco said NOT IN GAME on the
 * Switch, build 38). Found 11-21 on PC by scanning statics. */
#define PLAYER_PTR 0x0037D284u

static int is_char(uint32_t ch)
{
    return valid(ch) && valid(ch + 0x800) && *g32(ch + 0x6F0) == 0x002D9768u;
}

static uint32_t search_char(uint32_t a, uint32_t b, int log)
{
    uint32_t cand[16], cnt[16], base[2], k, f, best = 0, bestn = 0;
    int n = 0, i;
    base[0] = a;
    base[1] = b;
    for (k = 0; k < 2; k++) {
        if (!valid(base[k]))
            continue;
        for (f = 0; f < 0x2000; f += 4) {
            uint32_t v = *g32(base[k] + f);
            if (!valid(v))
                continue;
            for (i = 0; i < n && cand[i] != v; i++)
                ;
            if (i < n) {
                cnt[i]++;
                continue;
            }
            if (n < 16 && is_char(v)) {
                cand[n] = v;
                cnt[n++] = 1;
                if (log)
                    printf("[cheat] char %08X at %c+%X vt %08X hp %.2f\n", v, "AB"[k], f,
                           *g32(v), *(volatile float *)((uintptr_t)g_xbox_mem_offset + v + 0x79C));
            }
        }
    }
    for (i = 0; i < n; i++)
        if (cnt[i] > bestn) {
            bestn = cnt[i];
            best = cand[i];
        }
    if (log)
        printf("[cheat] search: %d characters, best %08X (%u refs)\n", n, best, bestn);
    return best;
}

static uint32_t player_x(int log)
{
    uint32_t c = career(), a, b, ch;
    if (!c)
        return 0;
    if (is_char(ch = *g32(PLAYER_PTR)))
        return ch;
    a = *g32(c + off_player);
    b = *g32(c + 0x1BC);
    if (valid(a) && is_char(ch = *g32(a + off_char)))
        return ch;
    if (valid(b) && is_char(ch = *g32(b + 0x2A4)))
        return ch;
    if (log)
        printf("[cheat] player not at the usual place: 1B8 %08X (+6A4 %08X) 1BC %08X (+2A4 %08X)\n",
               a, valid(a) ? *g32(a + off_char) : 0, b, valid(b) ? *g32(b + 0x2A4) : 0);
    return search_char(a, b, log);
}

static uint32_t player(void) { return player_x(0); }

/* In a game (not the title or main menu): the player controller exists. */
static int in_game(void)
{
    uint32_t c = career();
    return c && (is_char(*g32(PLAYER_PTR)) || valid(*g32(c + off_player)));
}

/* Health. The float at character +0x79C is ENDURANCE (it drains while
 * running and refills by itself; the game's UNLIMITED ENDURANCE pins it):
 * build 39's taco filled that, so it said HEALTH FULL after damage. Real
 * health lives in the damage part [character +0xBC] (its +4 points back at
 * the character): float +0x10, lowered by the damage code sub_0019D3B0
 * (reached from sub_00090740 through target +0xBC; DOUBLE DAMAGE doubles
 * it there), never below +0xC. 100 when full (PC, 11-21). */
static volatile float s_no_hp;

static volatile float *hp_of(uint32_t ch)
{
    uint32_t d;
    if (!valid(ch))
        return &s_no_hp;
    d = *g32(ch + off_hp);
    if (!valid(d) || *g32(d + 4) != ch)
        return &s_no_hp;
    return (volatile float *)((uintptr_t)g_xbox_mem_offset + d + 0x10);
}

static void env_hex(const char *name, uint32_t *v)
{
    const char *e = getenv(name);
    if (e && *e)
        *v = (uint32_t)strtoul(e, NULL, 16);
}

static unsigned now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000);
}

/* ── The cheats ───────────────────────────────────────────────────── */

static const char *do_money(void)
{
    uint32_t c = career();
    if (!c)
        return "NOT IN GAME";
    *g32(c + off_money) += 1000;
    printf("[cheat] money %u\n", *g32(c + off_money));
    return "+$1000";
}

static const char *do_good(void)
{
    uint32_t c = career();
    if (!c)
        return "NOT IN GAME";
    *g32(c + off_good) += 50;
    printf("[cheat] good cop points %u\n", *g32(c + off_good));
    return "+50 GOOD COP";
}

static const char *do_bad0(void)
{
    uint32_t c = career();
    if (!c)
        return "NOT IN GAME";
    *g32(c + off_bad) = 0;
    printf("[cheat] bad cop points 0\n");
    return "BAD COP 0";
}

static const char *do_crime(uint32_t level)
{
    uint32_t c = career(), i;
    if (!c)
        return "NOT IN GAME";
    for (i = 0; i < n_crime; i++)
        *g32(c + off_crime + i * 4) = level;
    printf("[cheat] crime levels -> %u\n", level);
    return level ? "CRIME RESET" : "NO CRIMES";
}

/* Crime-level writes: removed from the list 11-21 (after "NO CRIMES" the
 * crimes never came back on HW); kept for CLX_CHEAT_TEST only. */
static const char *do_crime_reset(void) { return do_crime(crime_reset); }
static const char *do_no_crime(void) { return do_crime(0); }

/* A taco: costs $20 and refills health gradually, 10 per second, up to
 * full. The refill stops if the character changes (death, load). Pressing
 * again while one is still being eaten is free and changes nothing (HW
 * 11-25: repeated presses charged $20 each for one refill). */
static uint32_t s_taco_p;
static float s_taco_left;
static unsigned s_taco_at;

static const char *do_taco(void)
{
    uint32_t c = career(), p = player_x(1);
    float hp;
    if (!c || !in_game())
        return "NOT IN GAME";
    if (!p)
        return "NO PLAYER FOUND";
    hp = *hp_of(p);
    if (!(hp > 0.0f) || hp > (float)hp_max * 4)
        return "NO HEALTH";
    if (hp >= (float)hp_max && !s_taco_p)
        return "HEALTH FULL";
    if (s_taco_p)
        return "STILL EATING";
    if (*g32(c + off_money) < taco_cost)
        return "NO MONEY";
    *g32(c + off_money) -= taco_cost;
    s_taco_p = p;
    s_taco_left += (float)hp_max;
    s_taco_at = now_ms();
    printf("[cheat] taco: health %.1f, money %u\n", hp, *g32(c + off_money));
    return "YUM!";
}

static void taco_tick(void)
{
    unsigned now;
    float hp, step;
    if (!s_taco_p)
        return;
    now = now_ms();
    if (!in_game() || !is_char(s_taco_p)) {
        s_taco_p = 0;
        s_taco_left = 0;
        return;
    }
    step = (float)(now - s_taco_at) * 0.010f;   /* 10 health a second */
    if (step < 0.5f)
        return;
    s_taco_at = now;
    hp = *hp_of(s_taco_p);
    if (!(hp > 0.0f)) {                          /* down: no reviving */
        s_taco_p = 0;
        s_taco_left = 0;
        return;
    }
    if (step > s_taco_left)
        step = s_taco_left;
    hp += step;
    s_taco_left -= step;
    if (hp >= (float)hp_max) {
        hp = (float)hp_max;
        s_taco_left = 0;
    }
    *hp_of(s_taco_p) = hp;
    if (s_taco_left <= 0.0f) {
        s_taco_p = 0;
        printf("[cheat] taco done: health %.1f\n", hp);
    }
}

/* UNLIMITED HEALTH: while on, the player's health is put back to full on
 * every pad poll (about 60 a second), so only a single hit bigger than a
 * full bar can still take the player down. Health at 0 is left alone (no
 * reviving mid death animation). */
static int s_god;

static void god_tick(void)
{
    uint32_t p;
    volatile float *hp;
    if (!s_god || !in_game())
        return;
    p = player();
    if (!p)
        return;
    hp = hp_of(p);
    if (hp == &s_no_hp)
        return;
    if (*hp > 0.0f && *hp < (float)hp_max)
        *hp = (float)hp_max;
}

static const char *do_god(void)
{
    s_god = !s_god;
    printf("[cheat] unlimited health %s\n", s_god ? "on" : "off");
    return s_god ? "ON" : "OFF";
}

/* The game's own cheat flags. Its cheat switch sub_00046570 sets these
 * bytes when a code is typed in; here each one is a toggle, written back
 * every pad poll so a save load cannot quietly clear it. (The game's
 * UNLIMITED ENDURANCE, 0x3735E5, did not keep health up on HW, 11-21; the
 * taco replaced it.) */
typedef struct {
    uint32_t va;
    int on, last;
} Flag;

static Flag k_flags[] = {
    { 0x003735E4u, 0, -1 },   /* UNLIMITED AMMO */
    { 0x00348DF6u, 0, -1 },   /* SUPER COP */
    { 0x00348DF7u, 0, -1 },   /* DOUBLE DAMAGE */
    { 0x00348DF5u, 0, -1 },   /* ULTRA EASY MODE */
    { 0x00348DF8u, 0, -1 },   /* RED GONE WILD */
};
#define NFLAGS ((int)(sizeof k_flags / sizeof k_flags[0]))

static void flags_tick(void)
{
    int i;
    if (!g_xbox_mem_offset)
        return;
    for (i = 0; i < NFLAGS; i++) {
        Flag *f = &k_flags[i];
        volatile uint8_t *m;
        if (!f->on && f->last <= 0)
            continue;
        m = (volatile uint8_t *)((uintptr_t)g_xbox_mem_offset + f->va);
        if (*m != (uint8_t)f->on)
            *m = (uint8_t)f->on;
        f->last = f->on;
    }
}

static const char *flip(int i)
{
    k_flags[i].on = !k_flags[i].on;
    printf("[cheat] flag %08X %s\n", k_flags[i].va, k_flags[i].on ? "on" : "off");
    return k_flags[i].on ? "ON" : "OFF";
}

static const char *do_ammo(void)    { return flip(0); }
static const char *do_supercop(void){ return flip(1); }
static const char *do_double(void)  { return flip(2); }
static const char *do_easy(void)    { return flip(3); }
static const char *do_red(void)     { return flip(4); }

/* One-shot unlocks, the same writes the game's own codes make. */
static const char *do_races(void)          /* STREET RACES OPEN (sub_000464F0) */
{
    uint32_t c = career();
    volatile uint8_t *m;
    if (!c)
        return "NOT IN GAME";
    m = (volatile uint8_t *)((uintptr_t)g_xbox_mem_offset + c);
    m[0xF50] = 0xFF;
    m[0xF51] |= 0x03;
    printf("[cheat] street races open\n");
    return "OPEN";
}

static const char *do_fights(void)         /* FIGHTS OPEN */
{
    uint32_t c = career(), i;
    volatile uint8_t *m;
    if (!c)
        return "NOT IN GAME";
    m = (volatile uint8_t *)((uintptr_t)g_xbox_mem_offset + c);
    for (i = 0xF54; i < 0xF6A; i += 2)
        m[i] = 1;
    printf("[cheat] fights open\n");
    return "OPEN";
}

static const char *do_music(void)          /* ALL MUSIC UNLOCKED */
{
    uint32_t c = career(), i;
    volatile uint8_t *m;
    if (!c)
        return "NOT IN GAME";
    m = (volatile uint8_t *)((uintptr_t)g_xbox_mem_offset + c);
    for (i = 0; i < 0x200; i += 4)
        m[0x105A + i] = 1;
    printf("[cheat] all music unlocked\n");
    return "UNLOCKED";
}

/* ── The list ─────────────────────────────────────────────────────── */

typedef struct {
    const char *label;
    const char *(*run)(void);
    int flag;   /* index into k_flags + 1, 0 = not a toggle, -1 = s_god */
} Cheat;

static const Cheat k_cheats[] = {
    { "BUY A TACO ($20, REFILLS HEALTH)", do_taco,        0 },
    { "UNLIMITED HEALTH",                 do_god,        -1 },
    { "UNLIMITED AMMO",                   do_ammo,        1 },
    { "SUPER COP",                        do_supercop,    2 },
    { "DOUBLE DAMAGE",                    do_double,      3 },
    { "ULTRA EASY MODE",                  do_easy,        4 },
    { "RED GONE WILD",                    do_red,         5 },
    { "ADD $1000",                        do_money,       0 },
    { "ADD 50 GOOD COP POINTS",           do_good,        0 },
    { "BAD COP POINTS TO 0",              do_bad0,        0 },
    { "STREET RACES OPEN",                do_races,       0 },
    { "FIGHTS OPEN",                      do_fights,      0 },
    { "ALL MUSIC UNLOCKED",               do_music,       0 },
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
        const char *val = NULL;
        if (i == s_sel)
            ovl_rect(x0 + 6, y - 3, w - 12, lh, OVL_RGBA(60, 64, 96, 255));
        ovl_text(x0 + 16, y, sc, c, k_cheats[i].label);
        if (k_cheats[i].flag < 0)
            val = s_god ? "ON" : "OFF";
        else if (k_cheats[i].flag)
            val = k_flags[k_cheats[i].flag - 1].on ? "ON" : "OFF";
        if (i == s_msg_row && s_msg)
            val = s_msg;
        if (val)
            ovl_text(x0 + w - 20 - ovl_text_width(sc, val), y, sc,
                     i == s_msg_row ? green : c, val);
    }
    ovl_text(x0 + 16, y0 + h - 20, 1, grey, "UP/DOWN CHOOSE   A APPLY   B CLOSE");
    ovl_publish(1);
}

static void apply_test(void)
{
    static int done;
    static unsigned first;
    const char *t = getenv("CLX_CHEAT_TEST");
    if (!t || !*t)
        return;
    if (done) {                                  /* log health every 2 s */
        static unsigned at;
        uint32_t c = career(), a, b;
        if (c && (int)(now_ms() - at) >= 2000) {
            at = now_ms();
            a = *g32(c + 0x1B8);
            b = *g32(c + 0x1BC);
            {
                uint32_t pl = player();
                uint32_t dm = pl ? *g32(pl + 0xBC) : 0;
                printf("[cheat] player %08X endurance %.2f dmg %08X owner %08X +C %.2f +10 %.2f +14 %.2f +18 %.2f\n",
                       pl, pl ? *(volatile float *)((uintptr_t)g_xbox_mem_offset + pl + 0x79C) : -1.0f, dm, valid(dm) ? *g32(dm + 4) : 0,
                       valid(dm) ? *(volatile float *)((uintptr_t)g_xbox_mem_offset + dm + 0xC) : -1.0f,
                       valid(dm) ? *(volatile float *)((uintptr_t)g_xbox_mem_offset + dm + 0x10) : -1.0f,
                       valid(dm) ? *(volatile float *)((uintptr_t)g_xbox_mem_offset + dm + 0x14) : -1.0f,
                       valid(dm) ? *(volatile float *)((uintptr_t)g_xbox_mem_offset + dm + 0x18) : -1.0f);
            }
            if (getenv("CLX_CHEAT_GLOBALS")) {   /* statics pointing at a character */
                uint32_t va, n = 0;
                printf("[cheat] globals: 1B8 %08X 1BC %08X ingame %d\n", a, b, in_game());
                for (va = 0x2C0000; va < 0x480000u && n < 40; va += 4) {
                    uint32_t v = *g32(va);
                    if (is_char(v)) {
                        n++;
                        printf("[cheat] global %08X -> %08X hp %.2f\n", va, v, *hp_of(v));
                    }
                }
            }
            if (getenv("CLX_CHEAT_SCAN")) {      /* every health part in RAM */
                uint32_t va, n = 0;
                for (va = 0x10000; va < 0x04000000u && n < 64; va += 4) {
                    uint32_t o, base[3], k, f;
                    if (*g32(va) != 0x002D9768u)
                        continue;
                    n++;
                    o = va - 0x6F0;
                    printf("[cheat] scan part %08X obj %08X vt %08X hp %.2f refs:",
                           va, o, *g32(o),
                           *(volatile float *)((uintptr_t)g_xbox_mem_offset + va + 0xAC));
                    base[0] = c; base[1] = a; base[2] = b;   /* who points at it */
                    for (k = 0; k < 3; k++)
                        if (valid(base[k]))
                            for (f = 0; f < 0x2000; f += 4)
                                if (*g32(base[k] + f) == o || *g32(base[k] + f) == va)
                                    printf(" %c+%X", "CAB"[k], f);
                    printf("\n");
                    {   /* CLX_CHEAT_SCAN=<n>: drop the n-th one (1-based) to 30 */
                        static int hit;
                        if ((uint32_t)atoi(getenv("CLX_CHEAT_SCAN")) == n && !hit) {
                            hit = 1;
                            *(volatile float *)((uintptr_t)g_xbox_mem_offset + va + 0xAC) = 30.0f;
                            printf("[cheat] scan: part %u health -> 30\n", n);
                        }
                    }
                }
                printf("[cheat] scan career A0..B4:");
                for (va = 0xA0; va <= 0xB4; va += 4)
                    printf(" %08X", *g32(c + va));
                printf("  1A0..1BC:");
                for (va = 0x1A0; va <= 0x1BC; va += 4)
                    printf(" %08X", *g32(c + va));
                printf("\n");
            }
        }
        return;
    }
    if (!career() || (!player() && !getenv("CLX_CHEAT_GLOBALS"))) {
        first = 0;
        return;
    }
    if (!first)
        first = now_ms() | 1;
    if (now_ms() - first < 20000)
        return;
    done = 1;
    printf("[cheat] test: %s\n", t);
    if (strstr(t, "money")) do_money();
    if (strstr(t, "good")) do_good();
    if (strstr(t, "bad0")) do_bad0();
    if (strstr(t, "crimereset")) do_crime_reset();
    if (strstr(t, "nocrime")) do_no_crime();
    if (strstr(t, "hp50")) {
        uint32_t p = player();
        if (p) {
            printf("[cheat] test: health was %.1f\n", *hp_of(p));
            *hp_of(p) = 30.0f;
        }
    }
    if (strstr(t, "taco")) {
        printf("[cheat] test taco: %s\n", do_taco());
        printf("[cheat] test taco again: %s\n", do_taco());
    }
    if (strstr(t, "god")) printf("[cheat] test god: %s\n", do_god());
}

/* Called for every pad report before the settings menu sees it. Returns 1
 * when it used the report (the list is open). */
/* The note, as in Sims3-NX: a small dark rounded card bottom left with
 * "HOLD (-) FOR CHEATS", on the title and main menus only (a career but no
 * player controller yet), for 1 minute from when it first shows, or until
 * the list is opened; then never again. (The title screen briefly has a
 * player controller too, so in_game only hides it, it does not end it.)
 * Any other overlay (this list, the settings menu, a prompt) takes the
 * picture over while it is up; the note comes back once it is gone. */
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
    want = !s_hint_done && career() && !in_game() && !s_open && !clx_menu_is_open() && !clx_prompt_is_on();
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
        /* Only clear it when nothing else has drawn over it. */
        if (!s_open && !clx_menu_is_open() && !clx_prompt_is_on())
            ovl_publish(0);
        s_hint_shown = 0;
    }
}

int clx_cheats_hook(unsigned char *r, unsigned host)
{
    static int init, holding, pulse;
    static unsigned prev, down_at, rep_at;
    unsigned b = host | r[2] | (unsigned)r[3] << 8, now = now_ms(), edge;
    int16_t ly = (int16_t)(r[14] | r[15] << 8), ry = (int16_t)(r[18] | r[19] << 8);

    /* TSFP: every address below is TC:NYC's (career, player, cheat flags) and
     * would write into TSFP's memory. Off until TSFP's own are found. */
    if (1) { (void)r; (void)host; (void)ly; (void)ry; (void)init; return 0; }
    if (!init) {
        init = 1;
        env_hex("CLX_CHEAT_MONEY", &off_money);
        env_hex("CLX_CHEAT_GOOD", &off_good);
        env_hex("CLX_CHEAT_BAD", &off_bad);
        env_hex("CLX_CHEAT_CRIME", &off_crime);
        env_hex("CLX_CHEAT_CRIME_N", &n_crime);
        env_hex("CLX_CHEAT_CRIME_RESET", &crime_reset);
        env_hex("CLX_CHEAT_PLAYER", &off_player);
        env_hex("CLX_CHEAT_CHAR", &off_char);
        env_hex("CLX_CHEAT_HP", &off_hp);
        env_hex("CLX_CHEAT_HP_MAX", &hp_max);
        {
            const char *e = getenv("CLX_CHEAT_TACO_COST");   /* decimal */
            if (e && *e)
                taco_cost = (uint32_t)strtoul(e, NULL, 10);
        }
    }
    (void)off_money_shown;
    flags_tick();
    taco_tick();
    god_tick();
    apply_test();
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
