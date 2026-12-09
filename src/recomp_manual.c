/* TimeSplitters: Future Perfect (Xbox, XDK 5849, D3D8 non-LTCG) -- hand-written overrides.
 *
 * Built 12-06 from the TC:NYC port's file (docs/tcny_recomp_manual.c.orig) with TSFP's
 * addresses (docs/HOOKS.md) and Sims 2's _ftol2 / ecx vblank (non-LTCG D3D).
 *
 * Started from conker-lr-recomp's src/recomp_manual.c (docs/conker_recomp_manual.c.orig).
 * Kept: the XDK 5849 library hooks (CRT memmove, D3D fence wait and interrupt
 * handlers, DirectSound DSP/watchdog, D3D write-combine flush), with TC:NYC's
 * addresses (docs/HOOKS.md says how each was found). Dropped: Conker's game
 * patches. */
/**
 * Manual function overrides and ICALL diagnostics
 *
 * This file provides:
 *   - recomp_lookup_manual()  : intercept specific Xbox VAs with hand-written code
 *   - recomp_icall_fail_log() : log when an indirect call target can't be resolved
 *   - ICALL trace ring buffer  : globals used by the RECOMP_ICALL macro
 *
 * The recomp pipeline generates an auto-dispatch table (recomp_lookup) that
 * resolves most function addresses. recomp_lookup_manual() is called FIRST,
 * giving you a chance to override any function with a custom implementation.
 *
 * Common reasons to add manual overrides:
 *   - Trace a function to understand call flow (wrap the generated version)
 *   - Fix a function the lifter translated incorrectly
 *   - Stub out a function that crashes (return early, set eax to a safe value)
 *   - Redirect a function to a native implementation (e.g., skip CRT init)
 *   - Intercept D3D/audio calls for custom rendering or sound
 */

#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>

/* The generated register model (g_eax/g_esp are thread-local there) and the
 * XBOX_PTR/MEM32 accessors; the register names below are its macros. */
#define RECOMP_GENERATED_CODE
/* Hand-written functions here do not open with RECOMP_RR_DECL: guest
 * accesses use the global base, not the lifted code's local copy. */
#define RECOMP_MB_LOCAL 0
#include "recomp_funcs.h"
#include "platform/frame_stats.h"
#include "clx_settings.h"
#include "clx_mouse.h"

/* ── ICALL trace ring buffer ───────────────────────────────── */

/*
 * These globals are written by the RECOMP_ICALL macro (defined in
 * recomp_types.h) every time an indirect call is dispatched. When a
 * crash occurs, the VEH handler or recomp_icall_fail_log() can dump
 * the last 16 call targets to help you trace what happened.
 *
 * The runtime owns them: xbox_kernel defines all three in
 * src/kernel/xbox_memory_layout.c, and recomp_types.h declares them extern.
 * Declare, do not define -- a definition here as well is a duplicate symbol,
 * and a project copied from this template failed to link on all three:
 *
 *   xbox_memory_layout.obj : error LNK2005: g_icall_count already defined
 *                            in recomp_manual.obj
 */
extern volatile uint32_t g_icall_trace[16];
extern volatile uint32_t g_icall_trace_idx;
extern volatile uint64_t g_icall_count;

typedef void (*recomp_func_t)(void);

/* ── Register state (defined in xbox_memory_layout.c) ──────── */

extern ptrdiff_t g_xbox_mem_offset;

/* ══ Library hooks (CRT / D3D / DSOUND) ═══════════════════════════════════
 *
 * Copied from FlatOut 2 (XDK 5849, the same library build as Conker). The
 * mechanism is the same in every XDK title; only the addresses move. No FO2
 * XBE was at hand for scripts/match_hooks.py, so each address was found by
 * behaviour and constants (library-hooks.md, "No match") and checked in the
 * disassembly: `ret N`, the register holding `this`, the constants. How each
 * was found: see git history. */

/* ── CRT memmove/memcpy ───────────────────────────────────────
 *
 * Conker links one copy of the MSVC CRT memmove, 0x003C9800 (FlatOut 2 had
 * two, 0x00218550 and 0x0021BFD0; memcpy is the same body). Found by its
 * prologue bytes (55 8B EC 57 56 8B 75 0C 8B 4D 10 8B 7D 08). Their tail and backward-copy paths dispatch
 * through UnwindDown-style vectors indexed with a *negative* register -- the
 * table address in the instruction is the end of the table -- which the
 * lifter's forward table reader cannot follow, so those jumps were lowered
 * to indirect tail calls into the middle of the function and failed to
 * resolve: every copy whose length was not a multiple of 4, and every
 * overlapping backward copy, silently lost its tail.
 *
 * Replaced by the host memmove. cdecl (dst, src, count), returns dst, and
 * esi/edi are preserved, as the original restores them. Generated bodies are
 * skipped by tools.recomp --exclude-manual reading this file. FlatOut 2 also
 * had a title-own SSE memcpy (0x001C8380, a computed jump into a movsb run)
 * replaced the same way. Conker's SSE/MMX copy, 0x0045DB10, has no computed
 * jumps (plain loops and a tail by bit tests), so it is lifted as is. */
static void crt_memmove(void)
{
    uint32_t dst = MEM32(esp + 4);
    uint32_t src = MEM32(esp + 8);
    uint32_t n   = MEM32(esp + 12);

    if (n)
        memmove((void *)XBOX_PTR(dst), (const void *)XBOX_PTR(src), n);
    eax = dst;
    esp += 4;   /* return address; cdecl, the caller pops the arguments */
}

void sub_003C9800(void) { crt_memmove(); }

/* The game's MMX copy uses computed jumps into its alignment and tail
 * copy sequences. The lift dispatches those local labels as guest calls
 * and can skip both the copy and its cdecl epilogue. */
void sub_000245C0(void)
{
    g_df = 0;
    crt_memmove();
}


/* ── Gyro aim (TSFP 12-07) ───────────────────────────────────────
 *
 * The player's controls are read by 0x000D2470: the pad record [player
 * 0x6B93C0] (0x6B93D0 + 0x3C each; sticks as bytes 0..255 at +0x1C..+0x28,
 * 0x80 = centre) goes through the axis getter 0x00042970 (player, axis 1-6;
 * -1..1 after the dead zone) into a control packet on its stack, handed to
 * 0x0017DA00 (player, packet) from 0x000D2B1D. Its modes:
 *   0x000D2821  the look branch: axes [ctl+0x6C] / [ctl+0x68] (the layout's
 *               look stick), quadratic curve, 110 / 50 degrees a second, a
 *               ramp [ctl+0xF80] and the zoom; packet +0 = this frame's yaw
 *               change, +4 = pitch change, in degrees
 *   0x000D262D  axes 1-4 as they are into packet +0..+0xC
 *   0x000D2510  axes 3/4 for another mode
 * (ctl = [0x7B0C7C]; [ctl+0x1500] = 0 negates the vertical.) The axis
 * getter's caller says which branch ran; in the look branch the gyro's
 * degrees are added to the packet's yaw/pitch change -- past the stick's dead
 * zone, curve and ramp. Signs are learned from the stick: while the right
 * stick is pushed past half, the packet's sign for "stick right" / "stick
 * up" is kept (until then right = -, up = +). [gyro] lines in the log;
 * [ctl] lines count the branches (which one the on-foot controls use). */
extern void sub_00042970_gen(void);
extern void sub_0017DA00_gen(void);
int clx_gyro_aim(float dt, int inverted, float *right, float *up);

static int s_ctl_branch;    /* 1 look (0xD2821), 2 raw sticks (0xD262D), 3 (0xD2510) */

/* Build 12 (HW run 12: 0x000D2470 never ran in play -- 0x4E7944 is the
 * demo playback flag, so that is not the on-foot path): the gyro goes into
 * the axis getter itself. Axes 3 / 4 (the right stick, -1..1 after the dead
 * zone) get the stick deflection that would turn the view as fast as the pad
 * turns, through the inverse of a square curve with full stick = CLX_GYRO_YAW
 * (110) / CLX_GYRO_PITCH (50) degrees a second -- the rates 0x000D2821 uses;
 * TSFP's on-foot aim is not traced yet, so gyro_sens tunes it. Only while
 * zoomed (R3 toggles it, clx_cheats.c tracks the presses; CLX_GYRO_ZOOM=0:
 * always). The pad is read at most once per 8 ms and the rate kept, as the
 * getter runs several times a frame. "[axis]" lines every 10 s count who
 * asks for the right stick while it is pushed: the aim code, for a later
 * build to add degrees in it directly. */
int clx_gyro_zoomed(void);

static float s_gy_rate[2];          /* deg/s right, up (stick-up units) */
static float s_gy_k[2] = { -1.0f, -1.0f };
static int s_gy_zoom_only = -1;

static void gyro_rate_tick(void)
{
    static struct timespec last;
    struct timespec now;
    float dt, right = 0.0f, up = 0.0f;
    clock_gettime(CLOCK_MONOTONIC, &now);
    dt = last.tv_sec ? (float)(now.tv_sec - last.tv_sec) + (float)(now.tv_nsec - last.tv_nsec) * 1e-9f : 0.0f;
    if (last.tv_sec && dt < 0.008f)
        return;
    last = now;
    if (s_gy_k[0] < 0.0f) {
        const char *e = getenv("CLX_GYRO_YAW"), *p = getenv("CLX_GYRO_PITCH"), *z = getenv("CLX_GYRO_ZOOM");
        s_gy_k[0] = e && atof(e) > 1.0 ? (float)atof(e) : 110.0f;
        s_gy_k[1] = p && atof(p) > 1.0 ? (float)atof(p) : 50.0f;
        s_gy_zoom_only = !(z && *z == '0');
        fprintf(stderr, "[gyro] into the right stick: full stick = %.0f / %.0f deg/s, %s\n",
                (double)s_gy_k[0], (double)s_gy_k[1], s_gy_zoom_only ? "while zoomed (R3)" : "always");
    }
    if (dt <= 0.0f || (s_gy_zoom_only && !clx_gyro_zoomed()) || !clx_gyro_aim(dt, 0, &right, &up)) {
        s_gy_rate[0] = s_gy_rate[1] = 0.0f;
        return;
    }
    s_gy_rate[0] = right / dt;
    s_gy_rate[1] = up / dt;
}

static void axis_hist(uint32_t ra, uint32_t axis, double v)
{
    static uint32_t ras[16], cnt[16], axs[16];
    static time_t t0;
    static int lines;
    time_t t = time(NULL);
    int i;
    if (fabs(v) > 0.25) {
        for (i = 0; i < 16 && ras[i] && !(ras[i] == ra && axs[i] == axis); i++)
            ;
        if (i < 16) {
            ras[i] = ra;
            axs[i] = axis;
            cnt[i]++;
        }
    }
    if (!t0)
        t0 = t;
    if (t - t0 >= 10) {
        t0 = t;
        if (ras[0] && lines < 40) {
            char buf[512];
            int n = 0;
            lines++;
            for (i = 0; i < 16 && ras[i]; i++)
                n += snprintf(buf + n, sizeof buf - n, " %08X/a%u:%u", ras[i], axs[i], cnt[i]);
            fprintf(stderr, "[axis] right stick pushed, readers (return/axis:count):%s\n", buf);
        }
        memset(ras, 0, sizeof ras);
        memset(cnt, 0, sizeof cnt);
    }
}

void sub_00042970(void)
{
    uint32_t ra = MEM32(esp), player = MEM32(esp + 4), axis = MEM32(esp + 8);
    if (ra == 0x000D2875u || ra == 0x000D289Au)
        s_ctl_branch = 1;
    else if (ra == 0x000D267Fu || ra == 0x000D268Du)
        s_ctl_branch = 2;
    else if (ra == 0x000D253Au || ra == 0x000D2548u)
        s_ctl_branch = 3;
    sub_00042970_gen();
    /* Pad 1's gyro is for the player pad 1 plays (0x6B93C0: player -> Xbox
     * port, pad 1 on port 0), not for everyone in split screen. */
    if ((axis == 3 || axis == 4) && player < 4 && MEM32(0x6B93C0 + player * 4) == 0) {
        double *v = &g_fp_stack[g_fp_top & 7];
        int i = axis - 3;
        axis_hist(ra, axis, *v);
        gyro_rate_tick();
        if (s_gy_rate[i] != 0.0f) {
            /* s|s| * K = the stick's rate; add the gyro's and take the root. */
            double s = *v, q = s * fabs(s) + (double)(s_gy_rate[i] / s_gy_k[i]);
            *v = q < 0 ? -sqrt(-q) : sqrt(q);
        }
    }
}

static float pkt_f(uint32_t va) { float f; uint32_t u = MEM32(va); memcpy(&f, &u, 4); return f; }
static void pkt_set(uint32_t va, float f) { uint32_t u; memcpy(&u, &f, 4); MEM32(va) = u; }

static void gyro_packet(uint32_t pkt, int branch)
{
    static int yaw_dir = -1, pitch_dir = 1, learned_x, learned_y, lines;
    static struct timespec last;
    struct timespec now;
    float dt, right = 0.0f, up = 0.0f, yaw, pitch;
    uint32_t ctl = MEM32(0x7B0C7C), rec, rx, ry;
    int got;

    clock_gettime(CLOCK_MONOTONIC, &now);
    dt = last.tv_sec ? (float)(now.tv_sec - last.tv_sec) + (float)(now.tv_nsec - last.tv_nsec) * 1e-9f : 0.0f;
    last = now;
    if (branch != 1 || !pkt)
        return;
    yaw = pkt_f(pkt);
    pitch = pkt_f(pkt + 4);
    rec = 0x6B93D0u + 0x3Cu * (MEM32(0x6B93C0) & 3);
    rx = MEM32(rec + 0x24);
    ry = MEM32(rec + 0x28);
    if (rx < 256 && (rx > 0xC0 || rx < 0x40) && fabsf(yaw) > 1e-4f) {
        int d = ((yaw > 0) == (rx > 0x80)) ? 1 : -1;
        if (d != yaw_dir || !learned_x)
            fprintf(stderr, "[gyro] stick right turns the packet's yaw %s\n", d > 0 ? "+" : "-");
        yaw_dir = d;
        learned_x = 1;
    }
    if (ry < 256 && (ry > 0xC0 || ry < 0x40) && fabsf(pitch) > 1e-4f) {
        int d = ((pitch > 0) == (ry > 0x80)) ? 1 : -1;
        if (d != pitch_dir || !learned_y)
            fprintf(stderr, "[gyro] stick byte up (>0x80) moves the packet's pitch %s (ctl+0x1500 = %u)\n",
                    d > 0 ? "+" : "-", ctl ? MEM32(ctl + 0x1500) : 0);
        pitch_dir = d;
        learned_y = 1;
    }
    got = 0;   /* build 12: the gyro goes into the axis getter (sub_00042970) */
    (void)dt;
    if (!got)
        return;
    pkt_set(pkt, yaw + right * (float)yaw_dir);
    pkt_set(pkt + 4, pitch + up * (float)pitch_dir);
    if (got == 2 && lines < 60) {
        lines++;
        fprintf(stderr, "[gyro] packet yaw %.3f pitch %.3f -> %.3f %.3f (sticks %u %u, dirs %d %d)\n",
                (double)yaw, (double)pitch, (double)pkt_f(pkt), (double)pkt_f(pkt + 4),
                rx, ry, yaw_dir, pitch_dir);
    }
}

void sub_0017DA00(void)
{
    static unsigned n[4], lines;
    static time_t t0;
    if (MEM32(esp) == 0x000D2B1Du) {
        time_t t = time(NULL);
        n[s_ctl_branch & 3]++;
        if (!t0)
            t0 = t;
        if (t - t0 >= 10 && lines < 40) {
            lines++;
            fprintf(stderr, "[ctl] packets by branch: look %u, raw %u, 0xD2510 %u, other %u\n",
                    n[1], n[2], n[3], n[0]);
            n[0] = n[1] = n[2] = n[3] = 0;
            t0 = t;
        }
        gyro_packet(MEM32(esp + 8), s_ctl_branch);
    }
    s_ctl_branch = 0;
    sub_0017DA00_gen();
}


/* ── D3D fence wait, D3D_BlockOnTime (0x003D6870) ────────────
 *
 * stdcall (fence, flags), ret 8. The XDK 5849 D3D device (NFSU2/Carbon's
 * code) is reached through the global at 0x003E3F58 (FO2 0x0024C9D8):
 *   +0x2C  write sequence, bumped as fences are inserted
 *   +0x30  pointer to the semaphore the GPU releases as it completes work
 * and this spins until *(+0x30) catches up with the fence it was asked for.
 *
 * Without the pushbuffer executor nothing ever releases the semaphore, so the
 * GPU is reported caught up. With it (RECOMP_PB_EXEC) the real semaphore is
 * handed to the executor once and the original wait runs against it.
 *
 * Found: the ret-8 function in D3D that loads the device global (the D3D
 * section's most used global), compares +0x2C with *(+0x30) and spins on
 * *(+0x30), else waits on the event at +0x1DCC (FO2 0x00240240). */
#define CLX_D3D_DEVICE_PTR 0x003E3F58u
extern void nv2a_pb_set_semaphore_target(uint32_t guest_va);
extern void sub_003D6870_gen(void);
extern uint32_t (*recomp_lat_game_seq)(void);
extern int xbox_Nv2aExecSleep(void);
extern int xbox_Nv2aWaitWord(uint32_t va, uint32_t fence, unsigned ms);

/* RECOMP_LAT_TRACE: the fence the frame being built will carry. */
static uint32_t clx_lat_seq(void)
{
    uint32_t dev = MEM32(CLX_D3D_DEVICE_PTR);
    return dev ? MEM32(dev + 0x2C) : 0;
}

void sub_003D6870(void)
{
    static int exec = -1, low = -1;
    uint32_t dev = MEM32(CLX_D3D_DEVICE_PTR);
    uint32_t sem = dev ? MEM32(dev + 0x30) : 0;

    if (exec < 0) {
        exec = getenv("RECOMP_PB_EXEC") != NULL;
        recomp_lat_game_seq = clx_lat_seq;
    }
    if (exec) {
        static uint32_t registered;
        if (sem && sem != registered) {
            nv2a_pb_set_semaphore_target(sem);
            fprintf(stderr, "[D3D] GPU semaphore at 0x%08X\n", sem);
            registered = sem;
        }
        /* Low latency (default; CLX_LOW_LATENCY=0 for the title's own):
         * Present (0x0053D700) waits on fence[(count - 1) & 1] at +0x1974,
         * which 0x0053D6C0 stored two Presents ago -- two frames in flight
         * between reading the pad and the executor. Wait on fence[count & 1]
         * instead (the last Present's): one frame less of input lag. Same
         * change as flatout2-sw 7c8478f (MIT toolkit; idea, Conker's own
         * addresses). Call sites: returns 0x00000000 and 0x00000000. */
        if (low < 0) {
            const char *e = getenv("CLX_LOW_LATENCY");
            low = e && *e == '1';   /* TC:NYC: off until Present's call sites are found */
            fprintf(stderr, "[D3D] low latency %s\n", low
                    ? "on: Present waits on the last frame (CLX_LOW_LATENCY=0 off)"
                    : "off (the title's two frames in flight)");
        }
        if (low && dev && (MEM32(esp) == 0x00000000u || MEM32(esp) == 0x00000000u)) {
            uint32_t last = MEM32(dev + 0x1974 + (MEM32(dev + 0x2478) & 1) * 4);
            if (last && (int32_t)(last - MEM32(esp + 4)) > 0)
                MEM32(esp + 4) = last;
        }
        {   /* RECOMP_FRAME_STATS: the game thread's wait for GPU progress */
            struct timespec t0, t1;
            clock_gettime(CLOCK_MONOTONIC, &t0);
            /* The lifted function polls *sem until it reaches the fence
             * (0x0053C2C0: while (seq - fence) < (seq - *sem)): a core at
             * 100% on a PC, and on the Switch a sleep of at most 250 us a
             * turn. Sleep until the executor's semaphore release instead
             * (xbox_Nv2aWaitWord), then run the function, which finds the
             * fence passed. Only for a fence already submitted (not the
             * current sequence, which the function would insert first) and
             * no block callback at +0x19FC (the title's own wait work);
             * 100 ms at most, then the original wait takes over. Idea from
             * cdetv's conker-live-recompiled 0.1.4 (MIT); own code. */
            if (dev && sem && xbox_Nv2aExecSleep()) {
                static int said;
                uint32_t fence = MEM32(esp + 4);
                if (!said++)
                    fprintf(stderr, "[D3D] GPU-time wait sleeps (CLX_EXEC_SLEEP=0 spins)\n");
                if ((int32_t)(MEM32(dev + 0x2C) - fence) > 0 && !MEM32(dev + 0x19FC))
                    xbox_Nv2aWaitWord(sem, fence, 100);
            }
            sub_003D6870_gen();
            clock_gettime(CLOCK_MONOTONIC, &t1);
            fs_add(FS_GAME_WAIT, (uint64_t)(t1.tv_sec - t0.tv_sec) * 1000000000ull
                                 + (uint64_t)t1.tv_nsec - (uint64_t)t0.tv_nsec);
        }
        return;
    }
    if (sem)
        MEM32(sem) = MEM32(dev + 0x2C);     /* "GPU" is always caught up */
    eax = 0;
    esp += 4 + 8;                           /* return address, 2 stdcall args */
}


/* ── D3D interrupt handlers at DISPATCH_LEVEL ────────────────
 *
 * D3D services the GPU from its DPC (0x(DPC)) and, with the interrupt
 * masked, from its own busy-waits (BlockUntilIdle and friends) on the game
 * thread: both call the vblank handler (0x003DC2E0) and the PGRAPH handler
 * (0x003DC850), which queues flips. On the Xbox the two never interleave --
 * one is a DPC, the other runs with the interrupt off. Here the DPC runs on
 * the kernel timer thread, and lifted code hands over the guest lock at any
 * function entry, so the vblank count could move between D3D computing a
 * flip's target vblank and checking it. D3D retires a flip only when the
 * count *equals* its target, so that flip stayed pending forever and
 * PersistDisplay, which waits for pending flips, never returned: the hang
 * starting a Quick Race or Career. Run at DISPATCH_LEVEL (the dispatch lock,
 * kernel_hal.c), neither can be interrupted by the other.
 *
 * Raising blocks on the lock that the timer thread holds while it waits for
 * the guest lock, so the guest lock is let go for the raise, as a kernel
 * call would; already at DISPATCH (inside the DPC) there is nothing to take.
 *
 * Conker: vblank handler 0x003DC2E0 (FO2 0x00242AF0), PGRAPH handler
 * 0x003DC850 (FO2 0x00243060). Found by their register offsets: the vblank
 * handler writes PCRTC_INTR (+0x600100) and spins on PMC_INTR bit 24 (+0x100);
 * PGRAPH reads PGRAPH_INTR/NSOURCE (+0x400100/+0x400108). The six callers
 * call both, as in FO2. Unlike FO2, Conker's LTCG D3D passes the block to
 * the vblank handler in eax, not ecx (every caller: mov eax, esi/edi). */
extern uint8_t xbox_KfRaiseIrql(uint8_t irql);
extern void xbox_KfLowerIrql(uint8_t irql);
extern uint8_t xbox_CurrentIrql(void);
extern int xbox_gil_suspend(void);
extern void xbox_gil_resume(int depth);
extern void xbox_Nv2aVblankTaken(void);

static uint8_t d3d_isr_enter(void)
{
    uint8_t old = xbox_CurrentIrql();

    if (old < 2) {
        int d = xbox_gil_suspend();
        old = xbox_KfRaiseIrql(2);
        xbox_gil_resume(d);
    }
    return old;
}

static void d3d_isr_leave(uint8_t old)
{
    if (old < 2)
        xbox_KfLowerIrql(old);
}

/* Flips retired by a handler call: D3D's retire index, at +0x1BC of the
 * block both handlers take (Conker: 0x00540EA0 bumps +0x1BC on a retire,
 * +0x1C0 is the vblank count) (their own reads index the pending-flip
 * slots from it). The pushbuffer executor's FLIP_STALL waits on these, as
 * PGRAPH waits on the retire's PGRAPH_INCREMENT write. */
extern void nv2a_pb_flip_retired(unsigned n);

/* Vblank handler, block in eax (LTCG). It ends by writing PCRTC_INTR and spinning until
 * PMC_INTR bit 24 drops. Its callers (the DPC, D3D's busy-waits) have read
 * the bits before calling it, so this is the vblank being taken: clear them
 * now, and the spin ends at once instead of holding the guest lock until the
 * runtime's ack thread comes round. */
extern void sub_003DC2E0_gen(void);

void sub_003DC2E0(void)
{
    uint32_t blk = ecx;   /* TSFP: thiscall (non-LTCG D3D, as Sims 2/FO2; Conker/TC:NYC: eax) */
    /* Read only once at DISPATCH: read before, a retire by the other
     * handler (DPC thread vs a D3D busy-wait) in between was counted by
     * both, the executor's flip index ran one off for good, and every
     * FLIP_STALL then waited out its 250 ms (Carbon, console, 3.7 fps). */
    uint8_t old = d3d_isr_enter();
    uint32_t head = MEM32(blk + 0x1BC);

    xbox_Nv2aVblankTaken();
    sub_003DC2E0_gen();
    nv2a_pb_flip_retired(MEM32(blk + 0x1BC) - head);
    d3d_isr_leave(old);
}

/* PGRAPH handler, thiscall, ecx = the device's hardware block (+0 =
 * 0xFD000000). Reads a software-method trap from PGRAPH_INTR / NSOURCE /
 * TRAPPED_ADDR / TRAPPED_DATA, acknowledges it by writing PGRAPH_INTR back,
 * and acts on it: NOP(5) sets the event BlockOnTime sleeps on, a flip trap
 * queues the flip. The acknowledge is write-1-to-clear on
 * hardware and a no-op on RAM. Left pending, every turn of a busy-wait took
 * the same trap again (tens of thousands of flips a second, until the flip
 * targets were millions of vblanks ahead); guessed from the handler's
 * PGRAPH_FIFO writes, a trap posted during a call was sometimes dropped (the
 * fence event never set). So the executor posts traps under a lock held here
 * around the call, and a call that found one reports it taken, which clears
 * it (nv2a_pb_exec.c). */
extern void sub_003DC850_gen(void);
extern void nv2a_pb_trap_lock(void);
extern void nv2a_pb_trap_unlock(void);
extern void nv2a_pb_trap_taken(void);
extern void nv2a_pb_trap_mark(int out);

void sub_003DC850(void)
{
    volatile uint32_t *nv = (volatile uint32_t *)XBOX_PTR(0xFD000000u);
    uint32_t blk = ecx;
    uint8_t old = d3d_isr_enter();
    uint32_t head = MEM32(blk + 0x1BC);     /* at DISPATCH, as above */
    uint32_t nsource;

    nv2a_pb_trap_lock();
    nsource = nv[0x400108 / 4];
    /* The flip trap is NOP((interval << 5) | 1) (0x00541410 case 1: bits 0-2
     * of param >> 5 = vblanks per flip, bit 3 = immediate). Conker presents
     * with interval 2, a 30 fps cap; CLX_FPS_CAP=60 rewrites it to 1. */
    if (nsource && (nv[0x400704 / 4] & 0x1FFC) == 0x100) {
        static int uncap = -1;
        uint32_t d = nv[0x400708 / 4];
        if (uncap < 0) {
            const char *e = getenv("CLX_FPS_CAP");
            uncap = e && atoi(e) >= 60;
        }
        if (uncap && (d & 0x1F) == 1 && ((d >> 5) & 7) == 2) {
            static int said;
            nv[0x400708 / 4] = (d & ~(7u << 5)) | (1u << 5);
            if (!said++)
                fprintf(stderr, "[fps] flip interval 2 -> 1 vblank (CLX_FPS_CAP=60)\n");
        }
    }
    if (nsource) nv2a_pb_trap_mark(0);
    sub_003DC850_gen();
    if (nsource) nv2a_pb_trap_mark(1);
    nv2a_pb_flip_retired(MEM32(blk + 0x1BC) - head);   /* a flip queued on its vblank retires at once */
    if (nsource)
        nv2a_pb_trap_taken();
    nv2a_pb_trap_unlock();
    d3d_isr_leave(old);
}



/* ── DirectSound DSP command post (0x0040A0C5) ───────────────
 *
 * thiscall, ecx = the DSP-side object. Copies a command block into the GP
 * DSP's scratch area, stores the command code at scratch + 0x810, and spins
 * until the DSP zeroes it (this loop does re-read memory). The scratch block
 * is ***(this + 8 + 0x10), the same chain the runtime's RECOMP_DSP_ACK notes
 * describe. There is no DSP, so register the word with the runtime's
 * completion list before running the original body.
 *
 * Conker 0x0040A0C5 (FO2 0x00252E89): the only `add reg, 0x810` in DSOUND,
 * followed by the store and the `cmp [reg], 0 / jne` spin; ret 4. */
extern int xbox_ApuDspAckWord(uint32_t va);
extern void sub_0040A0C5_gen(void);

void sub_0040A0C5(void)
{
    uint32_t obj = MEM32(ecx + 8);
    uint32_t blk = obj ? MEM32(obj + 0x10) : 0;
    uint32_t scratch = blk ? MEM32(blk) : 0;

    if (scratch)
        xbox_ApuDspAckWord(scratch + 0x810);
    sub_0040A0C5_gen();
}


/* ── DirectSound EP watchdog reset (0x0040A847) ──────────────
 *
 * thiscall, no arguments. FlatOut 2's DSOUND (the 5849 build Carbon has, flags 0x400B;
 * NFSU1/NFSU2 have no such check) ends its per-frame work (FO2 0x0025384B) by
 * reading a word in the EP DSP's memory through the pointer at 0x0026CF50
 * (Conker 0x00412AA0)
 * (0xFE85A018); the EP firmware keeps 0xCCCCCC there. Anything else means
 * the DSP died, and it calls this: reset the whole APU (both AC'97
 * channels, a 10 ms stall). The runtime's DSPs are stubbed and the APU model
 * reads their memory as 0, so the title reset the APU every frame (~60/s)
 * and the intro movie, paced by the audio clock, froze on one frame.
 *
 * The DSP memory cannot just start holding writes: DSOUND's mailboxes there
 * "complete" today because they read back 0. So only the watchdog's call
 * (return address 0x0040AB2B) is skipped; DirectSound's own resets run.
 *
 * Conker 0x0040A847 (FO2 0x0025360B): the function called when
 * `cmp dword [[0x00412AA0]], 0xCCCCCC` fails; it resets both AC'97 channels
 * (0x004CE34C). The watchdog's call returns to 0x0040AB2B (FO2 0x002538EF;
 * the same distance from the reset function, 0x2E4). */
extern void sub_0040A847_gen(void);

void sub_0040A847(void)
{
    if (MEM32(esp) == 0x0040AB2Bu) {
        esp += 4;                       /* return address; no arguments */
        return;
    }
    sub_0040A847_gen();
}



/* ── DirectSound AC'97 channel reset (0x00410738) ────────────
 *
 * thiscall, ecx = channel object. Sets RR (bit 1) in the channel's NABM
 * control byte, then waits for the controller to clear it -- except MSVC
 * hoisted the load out of the loop, so the original reads the byte once and
 * spins on the register copy forever unless the bit is already clear at that
 * one read:
 *
 *     mov  byte [eax+0xFEC0010B], 2
 *     mov  cl, [eax+0xFEC0010B]
 *     and  cl, 2
 *   L: test cl, cl
 *     jne  L
 *
 * On hardware the reset has completed by then. The Windows runtime answers it
 * with a write trap on the NABM page; there is no fault handling on POSIX or
 * Switch, so this is the same function with the reset completing at once.
 * Everything else -- the lock taken through 0x004067F0/0x00406812, the
 * buffer-descriptor base store, the 0xFEC0017C write for channel 1 and the
 * 0x00410542 re-arm -- is as the original does it.
 *
 * TSFP 0x00410738 (Conker 0x004CE34C, FO2 0x002596A8), found by `mov byte [eax+0FEC0010Bh], 2`;
 * the same instructions as FO2's. Lock 0x004067F0/0x00406812 (FO2
 * 0x0024EF10/0x0024EF32), re-arm 0x00410542 (FO2 0x002594B2), NABM table
 * 0x00412448 (FO2 0x0026C8F8), return addresses 0x0041074C/0x0041079F/
 * 0x004107A7. */
void sub_00410738(void)
{
    uint32_t ebp_saved = g_ebp, frame, chan, nabm;

    PUSH32(esp, ebp_saved);
    frame = esp;
    g_ebp = frame;
    g_seh_ebp = frame;
    esp -= 8;
    MEM32(frame - 4) = 0;
    PUSH32(esp, esi);
    esi = ecx;
    chan = esi;

    ecx = frame - 8;
    PUSH32(esp, 0x0041074Cu); RECOMP_ABI_CALL(0x004067F0u, sub_004067F0);

    nabm = MEM32(MEM32(chan) * 4 + 0x00412448u);
    MEM8(nabm + 0xFEC0010Bu) = 2;
    MEM8(nabm + 0xFEC0010Bu) &= (uint8_t)~2u;   /* reset complete */
    eax = nabm;
    SET_LO8(ecx, 0);

    MEM32(nabm + 0xFEC00100u) = MEM32(chan + 0x1C);
    if (MEM32(chan) == 1)
        MEM32(0xFEC0017Cu) = MEM32(chan + 0x28);

    PUSH32(esp, 1);
    PUSH32(esp, 1);
    ecx = chan;
    PUSH32(esp, MEM8(chan + 0x24));
    PUSH32(esp, MEM8(chan + 0x25));
    eax = MEM8(chan + 0x25);
    g_ebp = frame;
    g_seh_ebp = frame;
    PUSH32(esp, 0x0041079Fu); RECOMP_ABI_CALL(0x00410542u, sub_00410542);

    ecx = frame - 8;
    g_ebp = frame;
    g_seh_ebp = frame;
    PUSH32(esp, 0x004107A7u); RECOMP_ABI_CALL(0x00406812u, sub_00406812);

    POP32(esp, esi);
    esp = frame;
    POP32(esp, ebp_saved);
    g_ebp = ebp_saved;
    esp += 4;
}

/* ── Float to integer, _ftol2 (0x003C848C) ──────────────────
 *
 * MSVC's CRT _ftol2: st(0) truncated to a 64-bit integer in edx:eax, popped.
 * Every (int)float cast in the title calls it; same body as Carbon's
 * 0x0032C47C (NFSU2's hottest main-thread function in a race, 4.4%).
 * It rounds with fistp
 * (the control word's mode), then corrects towards zero by the sign of the
 * float (x - r): x >= 0 and x - r < 0 -> r - 1; x < 0 (sign of (float)x)
 * and x - r > 0 -> r + 1. r == 0 or the integer indefinite is returned as
 * is. Exact, including ecx, the frame it publishes and the x87 top.
 * RECOMP_NATIVE=0 lifted, RECOMP_NATIVE_CHECK=1 both and compare.
 *
 * Conker 0x003C848C (FO2 0x00218FD4), found by its body bytes
 * (fst [esp+18h] / fistp qword [esp+10h] / fild qword [esp+10h]). */
extern void sub_003C848C_gen(void);

__attribute__((noinline, cold)) static int64_t ftol_fist_slow(double x, uint16_t cw)
{
    return recomp_fist(x, cw, 64);
}

static inline int64_t ftol_fist(double x, uint16_t cw)
{
    if (__builtin_expect(((cw >> 10) & 3u) == 0 && fabs(x) < 0x1p63, 1))
        return (int64_t)rint(x);        /* host rounding is never changed: nearest */
    return ftol_fist_slow(x, cw);       /* other modes, NaN, out of range */
}

static inline void ftol2_native(double x, uint32_t *peax, uint32_t *pedx, uint32_t *pecx)
{
    int64_t r = ftol_fist(x, g_fp_control_word);
    uint32_t lo = (uint32_t)r, hi = (uint32_t)((uint64_t)r >> 32), d;
    float fx = (float)x, fd;
    uint32_t sx;

    if (lo == 0 && (hi & 0x7FFFFFFFu) == 0) {   /* 0 or the indefinite */
        *peax = lo;
        *pedx = hi;
        return;
    }
    fd = (float)(x - (double)r);
    memcpy(&d, &fd, 4);
    memcpy(&sx, &fx, 4);
    if (sx & 0x80000000u) {
        d ^= 0x80000000u;
        r += d >= 0x80000001u;          /* carry of d + 0x7FFFFFFF */
    } else {
        r -= d >= 0x80000001u;          /* borrow */
    }
    *peax = (uint32_t)r;
    *pedx = (uint32_t)((uint64_t)r >> 32);
    *pecx = d + 0x7FFFFFFFu;
}

/* Modes other than plain native, out of line so that the hot path below is
 * small enough for LTO to inline into its lifted callers. */
static int s_ftol_mode = -1;            /* 0 lifted, 1 native, 2 native + check */

__attribute__((noinline, cold)) static void ftol2_slow(void)
{
    double x = g_fp_stack[g_fp_top & 7];
    uint32_t a, d, c = ecx, frame = esp - 4u;

    if (s_ftol_mode < 0) {
        const char *e = getenv("RECOMP_NATIVE"), *k = getenv("RECOMP_NATIVE_CHECK");
        s_ftol_mode = (e && *e == '0') ? 0 : (k && *k == '1') ? 2 : 1;
    }
    if (s_ftol_mode == 0) {
        sub_003C848C_gen();
        return;
    }
    ftol2_native(x, &a, &d, &c);
    if (s_ftol_mode == 2) {
        static unsigned long calls, bad;
        int top = (g_fp_top + 1) & 7;
        uint32_t sp = esp + 4u;
        sub_003C848C_gen();
        calls++;
        if ((eax != a || edx != d || ecx != c || g_fp_top != top || esp != sp
             || g_ebp != frame) && bad++ < 20)
            fprintf(stderr, "[native] sub_003C848C mismatch for %.17g: lifted %08X:%08X "
                    "ecx %08X, native %08X:%08X ecx %08X\n", x, edx, eax, ecx, d, a, c);
        if ((calls & 0xFFFFFF) == 0)
            fprintf(stderr, "[native] sub_003C848C: %lu calls, %lu mismatches\n", calls, bad);
        return;
    }
    eax = a;
    edx = d;
    ecx = c;
    g_fp_top = (g_fp_top + 1) & 7;
    g_ebp = g_seh_ebp = frame;
    esp += 4;
}

inline void sub_003C848C(void)
{
    uint32_t a, d, c, frame;
    int top;

    if (__builtin_expect(s_ftol_mode != 1, 0)) {
        ftol2_slow();                   /* first call, lifted or check mode */
        return;
    }
    top = g_fp_top;
    c = ecx;
    frame = esp - 4u;
    ftol2_native(g_fp_stack[top & 7], &a, &d, &c);
    eax = a;
    edx = d;
    ecx = c;
    g_fp_top = (top + 1) & 7;
    g_ebp = g_seh_ebp = frame;          /* as its push ebp / mov ebp, esp left them */
    esp += 4;                           /* return address */
}

/* ── D3D write-combine flush (0x003D6630) ───────────────────
 *
 * Sets PFB +0x100410 bit 16 and spins until the hardware clears it, after
 * an sfence. Guest memory here is coherent: there is nothing to flush, and
 * the spin only ended when the runtime's spin waits timed out. The PGRAPH
 * handler calls it for every NOP(12)/(13) trap (Eden: ~1000 traps/s, 410 us
 * each, 52% of the executor's time spent waiting for the handler), and the
 * main thread spent ~12% here. Same registers on return, no write, no spin. */
void sub_003D6630(void)
{
    eax = MEM32(MEM32(0x003E3F58u) + 0x1C28);   /* the PFB base, as it left it */
    ecx = 0x10000;
    esp += 4;                                   /* ret */
}


/* ── Wait for the game clock, yielding (0x00156840) ─────────────────────
 *
 * HW run 1 (12-06): after the legal screen the main thread spun here at 99%
 * holding the guest lock. The function waits (no call in the loop, so the
 * lifter's spin-hint pass did not mark it: MSVC hoisted the flag load out)
 *
 *     eax = [0x74A998]                        ; read once
 *   L: if (eax == 0 && 1.0f > [0x749848]) goto L
 *
 * for the clock float [0x749848], which only the game's timer thread
 * (sub_00156CB0 -> sub_00156890, addss) advances. On the Xbox that thread
 * preempts the loop; here it needs the guest lock, which the loop never
 * hands over, and the D3D DPC starved with it (PGRAPH trap pending forever).
 * So wait here with the spin hint (it releases the guest lock every 64
 * turns) until the loop's exit holds, then run the original, which passes
 * straight through. */
extern void sub_00156840_gen(void);

void sub_00156840(void)
{
    if (!MEM32(0x004E7A94u) && !MEM32(0x0074A998u)) {
        float one;
        uint32_t w = MEM32(0x00475C78u);
        memcpy(&one, &w, 4);
        for (;;) {
            float clk;
            uint32_t c = MEM32(0x00749848u);
            memcpy(&clk, &c, 4);
            if (MEM32(0x0074A998u) || !(one > clk))
                break;
            RECOMP_SPIN_HINT();
        }
    }
    sub_00156840_gen();
}


/* ── Manual function overrides ─────────────────────────────── */

/*
 * Return a function pointer to override the given Xbox VA, or NULL
 * to fall through to the auto-generated dispatch table.
 *
 * This is called on every indirect call (RECOMP_ICALL) and every
 * direct call through the dispatch table, so keep it fast. A chain
 * of if-statements on uint32_t compiles to a simple comparison
 * sequence; for large override tables, consider a sorted array
 * with binary search.
 *
 * Examples of common override patterns:
 *
 *   // Trace wrapper: log entry/exit around the generated function
 *   extern void sub_00012345(void);
 *   static void traced_sub_00012345(void) {
 *       fprintf(stderr, "[TRACE] sub_00012345 entered, eax=0x%08X\n", g_eax);
 *       sub_00012345();
 *       fprintf(stderr, "[TRACE] sub_00012345 returned, eax=0x%08X\n", g_eax);
 *   }
 *
 *   // Stub: skip a function entirely (return 0 in eax)
 *   static void stub_00067890(void) {
 *       g_eax = 0;
 *   }
 *
 *   // Fix: replace a broken lifted function with correct C
 *   static void fixed_sub_000ABCDE(void) {
 *       // Read arguments from stack/registers per calling convention
 *       uint32_t arg1 = g_ecx;
 *       uint32_t arg2 = MEM32(g_esp + 4);
 *       // ... correct implementation ...
 *       g_eax = result;
 *   }
 */
recomp_func_t recomp_lookup_manual(uint32_t xbox_va)
{
    /*
     * TODO: Add your overrides here. Examples:
     *
     * if (xbox_va == 0x00012345) return traced_sub_00012345;
     * if (xbox_va == 0x00067890) return stub_00067890;
     * if (xbox_va == 0x000ABCDE) return fixed_sub_000ABCDE;
     */

    (void)xbox_va;
    return (recomp_func_t)0;
}

/* ── ICALL failure logging ─────────────────────────────────── */

/*
 * Called when RECOMP_ICALL cannot resolve a target address.
 * This usually means one of:
 *   - A vtable dispatch to an address not in the dispatch table
 *   - A function pointer loaded from uninitialized or corrupt memory
 *   - A kernel thunk address that the bridge doesn't handle
 *
 * During early bring-up you will see many of these. Most are harmless
 * (the ICALL macro pops the dummy return address and continues).
 * Focus on the ones that cause crashes or incorrect behavior.
 */
void recomp_icall_fail_log(uint32_t va)
{
    fprintf(stderr, "[ICALL] Failed to resolve VA 0x%08X (total calls: %llu)\n",
            va, (unsigned long long)g_icall_count);

    /* Dump last 16 call targets from the ring buffer */
    fprintf(stderr, "  Recent ICALL targets:\n");
    for (int i = 0; i < 16; i++) {
        int idx = (g_icall_trace_idx - 16 + i) & 15;
        if (g_icall_trace[idx])
            fprintf(stderr, "    [%2d] 0x%08X\n", i, g_icall_trace[idx]);
    }
    fflush(stderr);
}

/* An indirect call whose target is not code: a null or wild function pointer.
 *
 * Skipping these is right -- calling a data address is worse -- but skipping
 * them *silently* is not. They almost always arrive inside a loop, so the
 * symptom is a hang with no output rather than a diagnosable null vtable call.
 *
 * Rate-limited per address: a spin can produce millions of these, and the
 * useful information is which addresses occur, not how often.
 */
void recomp_icall_not_code_log(uint32_t va)
{
    /* (TC:NYC had a listener-walk guard here; not used for TSFP.)
     *
     * clear its bad slots; the walk re-reads each slot, so it goes on safely. */
    enum { SLOTS = 16 };
    static uint32_t seen[SLOTS];
    static uint64_t hits[SLOTS];
    static int count;
    int i;

    for (i = 0; i < count; i++)
        if (seen[i] == va)
            break;
    if (i == count) {
        if (count == SLOTS)
            return;
        seen[count] = va;
        hits[count] = 0;
        count++;
    }
    hits[i]++;
    /* Report at 1, 10, 100, 1000 ... rather than once. A single line says a
     * wild pointer was skipped; the progression says it is being skipped in a
     * loop, which is the difference between a curiosity and the reason the
     * title is hung. */
    {
        uint64_t n = hits[i];
        while (n >= 10 && n % 10 == 0)
            n /= 10;
        if (n != 1)
            return;
    }
    fprintf(stderr, "[ICALL] target 0x%08X is not code -- skipped %llu time(s) "
                    "(null or wild function pointer, at call #%llu)\n",
            va, (unsigned long long)hits[i],
            (unsigned long long)g_icall_count);
    fflush(stderr);
}

/* ── Untranslated instructions ───────────────────────────────────────────
 *
 * The lifter emits RECOMP_UNIMPL(text, va) at every instruction it has no
 * translation for, in place of the bare comment it used to leave. The
 * instruction is still a no-op; this only stops the omission being silent.
 * RECOMP_UNIMPL_TRAP=1 aborts at the first hit, at the guest address of the
 * cause rather than wherever the damage surfaces. */
#include <stdlib.h>

void recomp_unimpl(const char *text, uint32_t va)
{
    static int printed;
    const char *trap = getenv("RECOMP_UNIMPL_TRAP");
    int stop = trap && *trap && *trap != '0';

    if (printed < 50 || stop) {
        printed++;
        fprintf(stderr,
                "[UNIMPL] untranslated instruction REACHED: `%s` at 0x%08X"
                " (a no-op; set RECOMP_UNIMPL_TRAP=1 to stop here)\n",
                text, va);
        fflush(stderr);
    }
    if (stop) abort();
}

/* The camera's right-stick response curve (0x002F9E50 reads this table at
 * 0x00747798: six (input, output) pairs). Its first segment is a deadzone:
 * input below 0.4 gives 0, so a small mouse pulse did nothing. While the
 * mouse is captured, replace it with a straight line; restore the game's
 * table when the mouse is released, so a real pad keeps its own feel.
 * (PC mouse camera, clx_mouse.c; from blackn0x's PR 3.) */

/* ── Conker-only hooks other modules still call (no-ops for TSFP) ── */
void clx_camera_curve_mouse(int on) { (void)on; }
int32_t clx_bubble_wrap(void) { return 40; }
int32_t clx_bubble_line_limit(void) { return 6; }
float clx_bubble_height(void) { return 240.0f; }
