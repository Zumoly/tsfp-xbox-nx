/* Button icons in the style of the pad in hand (button_glyphs=switch|xbox|ps).
 *
 * Conker draws its button icons from small DXT5 textures: the face buttons
 * (A green, B red, X blue, Y yellow, 32x32: text tags {A}..{Y} and the pause
 * board), the triggers ({L} {R}, 64x64) and six frames of a thumbstick
 * ({JOYSTICK}, 64x64). Found with RECOMP_TEX_DUMP in the pause menu and in a
 * text line holding every button tag; identified here by the hash of their
 * decoded pixels (nv2a_tex_hash), so any code that draws them is covered.
 * Our own glyphs (tools/make_glyphs.py) replace them. The Switch glyph keeps
 * the Xbox letter (A stays A): xinput_nx.c maps the Switch buttons by name
 * unless RECOMP_PAD_LAYOUT=position, and then the glyph follows the position
 * too (the Xbox bottom button A is the Switch's B). PlayStation glyphs are
 * always by position (cross at the bottom), as SDL maps that pad. Issue 17,
 * item 8: the icons said B where A had to be pressed. */
#include "clx_settings.h"
#include "clx_glyphs.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint64_t nv2a_tex_hash(uint32_t w, uint32_t h, const uint32_t *argb);   /* nv2a_pb_exec.c */

static const struct { uint64_t hash; uint8_t sw, swpos, ps; const char *what; } k_icons[] = {
    { 0x8ed39c7c2236f710ull, G_SW_A,  G_SW_B,  G_PS_CROSS,    "A (bottom)" },
    { 0x88e558833202f82bull, G_SW_B,  G_SW_A,  G_PS_CIRCLE,   "B (right)" },
    { 0xd3712c0b8c068c34ull, G_SW_X,  G_SW_Y,  G_PS_SQUARE,   "X (left)" },
    { 0x87544c442f306ef5ull, G_SW_Y,  G_SW_X,  G_PS_TRIANGLE, "Y (top)" },
    { 0xc0d2fad48ed248adull, G_SW_ZL, G_SW_ZL, G_PS_L2,       "left trigger" },
    { 0xf9f4a966c7bc1aceull, G_SW_ZR, G_SW_ZR, G_PS_R2,       "right trigger" },
    { 0x936e1b56fc7fb244ull, G_STICK, G_STICK, G_STICK,       "stick" },
    { 0xc675dd504025ce78ull, G_STICK, G_STICK, G_STICK,       "stick" },
    { 0xc8f5451829ab7d2dull, G_STICK, G_STICK, G_STICK,       "stick" },
    { 0xcfd4d4893f83d98cull, G_STICK, G_STICK, G_STICK,       "stick" },
    { 0xfee2a68c4527a2bfull, G_STICK, G_STICK, G_STICK,       "stick" },
    { 0xff58563da7c62c9aull, G_STICK, G_STICK, G_STICK,       "stick" },
};

static int switch_positional(void)
{
    static int pos = -1;
    if (pos < 0) {
        const char *e = getenv("RECOMP_PAD_LAYOUT");
        pos = e && strcmp(e, "position") == 0;
    }
    return pos;
}

/* TC:NYC draws its button icons as glyphs of the text font (Lang text tokens
 * like $INPUT_LOCK$ -> "\x01\x80\x80\x80\x80\x15", HUD hints, menu prompts):
 * a 128x448 LIN_A4R4G4B4 sheet, found with RECOMP_TEX_DUMP. One row holds the
 * face buttons as 13x13 icons on an 18-pixel pitch: A (green) at x 2, Y at
 * 20, B (red) at 38, X (blue) at 56, y 234. With RECOMP_PAD_LAYOUT=position
 * (Switch B = Xbox A, Y = X) the A/B and X/Y cells are swapped, so a prompt
 * shows the button to press; the text around it is untouched. */
#define TCNY_FONT_HASH 0xffb7b26960a61053ull

static void tcny_swap_cells(uint32_t *argb, uint32_t w, uint32_t xa, uint32_t xb)
{
    uint32_t x, y;
    for (y = 229; y <= 251; y++)
        for (x = 0; x < 17; x++) {
            uint32_t *a = &argb[y * w + xa + x], *b = &argb[y * w + xb + x], t = *a;
            *a = *b;
            *b = t;
        }
}

/* nv2a_tex_hook: a decoded texture level, before the renderer uploads it. */
void clx_buttons_hook(uint32_t va, uint32_t color, uint32_t w, uint32_t h, uint32_t *argb)
{
    static unsigned logged;
    uint64_t hs;
    unsigned i, x, y;

    (void)va;
    if (color == 0x1D && w == 128 && h == 448 && switch_positional()
            && nv2a_tex_hash(w, h, argb) == TCNY_FONT_HASH) {
        static int said;
        tcny_swap_cells(argb, w, 0, 36);        /* A <-> B */
        tcny_swap_cells(argb, w, 18, 54);       /* Y <-> X */
        if (!said++)
            printf("[buttons] font: A/B and X/Y icons swapped (RECOMP_PAD_LAYOUT=position)\n");
        return;
    }
    if (!g_clx.glyphs)
        return;
    if (color != 0x0F || w != h || (w != 32 && w != 64))
        return;
    hs = nv2a_tex_hash(w, h, argb);
    for (i = 0; i < sizeof k_icons / sizeof k_icons[0]; i++) {
        if (k_icons[i].hash != hs)
            continue;
        {
            int g = g_clx.glyphs == 2 ? k_icons[i].ps
                  : switch_positional() ? k_icons[i].swpos : k_icons[i].sw;
            const uint32_t *src = k_glyphs[g].px;
            uint32_t n = k_glyphs[g].size;
            for (y = 0; y < h; y++)                  /* nearest, if the sizes differ */
                for (x = 0; x < w; x++)
                    argb[y * w + x] = src[(y * n / h) * n + x * n / w];
        }
        if (!(logged & (1u << i))) {
            logged |= 1u << i;
            printf("[buttons] Xbox %s icon drawn in %s style%s\n", k_icons[i].what,
                   g_clx.glyphs == 2 ? "PlayStation" : "Switch",
                   g_clx.glyphs == 2 || switch_positional() ? " (by position)" : " (by name)");
        }
        return;
    }
}
