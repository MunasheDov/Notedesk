#pragma once

/*
 * app/test_w35_dos.h — Wave 35 DOS 32-bit DPMI Platform Backend Host Verification Suite.
 *
 * Directly tests the production pure-C11 DOS platform algorithms:
 *   - VBE 2.0/3.0 struct layout & 32->32/24bpp BGR/16bpp RGB565 pixel blitters
 *   - Software cursor sprite compositor (Arrow, I-Beam, Hand, Resize NS/EW) & edge clipping
 *   - BIOS INT 16h scancode + modifier key mapping & INT 33h mouse state tracking
 *   - Built-in crisp 8x16 VGA bitmap font rasterizer (native 16px & smooth scaled sizes)
 *   - Pure-C TrueType SFNT parser & anti-aliased Bezier scanline rasterizer
 *     (head/hhea/maxp/loca/cmap4/cmap12/hmtx/kern/glyf simple Bezier & compound glyphs)
 *   - Pure-C PNG encode/decode round-trip (base_png.h + base_inflate.h)
 */

#define OS_DOS_NEED_IMG_CODEC
#include "platform/os_dos_input.h"
#define OS_DOS_FONT_CORE_ONLY
#include "platform/os_dos_font.c"
#undef OS_DOS_FONT_CORE_ONLY
#undef OS_DOS_NEED_IMG_CODEC

static void w35_put_be16(u8 *p, u16 v) {
    p[0] = (u8)((v >> 8) & 0xFFu);
    p[1] = (u8)(v & 0xFFu);
}

static void w35_put_be32(u8 *p, u32 v) {
    p[0] = (u8)((v >> 24) & 0xFFu);
    p[1] = (u8)((v >> 16) & 0xFFu);
    p[2] = (u8)((v >> 8) & 0xFFu);
    p[3] = (u8)(v & 0xFFu);
}

static void test_w35_dos_vbe_blitters(void) {
    CHECK(sizeof(DosVbeInfo) == 512);
    CHECK(sizeof(DosVbeModeInfo) == 256);

    u32 src[4 * 2] = {
        0x00FF0000u, 0x0000FF00u, 0x000000FFu, 0x00123456u,
        0x00FFFFFFu, 0x00000000u, 0x00844221u, 0x00F8FCF8u,
    };

    /* 32bpp sub-rect blit with padded pitch */
    u8 dst32[2 * 20];
    mem_set(dst32, 0xAAu, sizeof(dst32));
    os_dos_blit_xrgb_to_xrgb32(dst32, 20, src, 4, 1, 0, 2, 2);
    CHECK(dst32[0] == 0xAAu);
    CHECK(dst32[4] == 0x00u && dst32[5] == 0xFFu && dst32[6] == 0x00u);
    CHECK(dst32[8] == 0xFFu && dst32[9] == 0x00u && dst32[10] == 0x00u);
    CHECK(dst32[12] == 0xAAu);
    CHECK(dst32[24] == 0x00u && dst32[25] == 0x00u && dst32[26] == 0x00u);
    CHECK(dst32[28] == 0x21u && dst32[29] == 0x42u && dst32[30] == 0x84u);

    /* 24bpp BGR888 conversion accuracy & pitch safety */
    u8 dst24[2 * 16];
    mem_set(dst24, 0x55u, sizeof(dst24));
    os_dos_blit_xrgb_to_bgr24(dst24, 16, src, 4, 0, 0, 4, 2);
    /* Red: B=0, G=0, R=255 */
    CHECK(dst24[0] == 0x00u && dst24[1] == 0x00u && dst24[2] == 0xFFu);
    /* Green: B=0, G=255, R=0 */
    CHECK(dst24[3] == 0x00u && dst24[4] == 0xFFu && dst24[5] == 0x00u);
    /* Blue: B=255, G=0, R=0 */
    CHECK(dst24[6] == 0xFFu && dst24[7] == 0x00u && dst24[8] == 0x00u);
    /* 0x123456: B=0x56, G=0x34, R=0x12 */
    CHECK(dst24[9] == 0x56u && dst24[10] == 0x34u && dst24[11] == 0x12u);
    /* Pitch padding untouched */
    CHECK(dst24[12] == 0x55u && dst24[15] == 0x55u);
    /* Row 1 col 0 white */
    CHECK(dst24[16] == 0xFFu && dst24[17] == 0xFFu && dst24[18] == 0xFFu);

    /* 16bpp RGB565 conversion accuracy */
    CHECK(os_dos_xrgb_to_rgb565_px(0x00FFFFFFu) == 0xFFFFu);
    CHECK(os_dos_xrgb_to_rgb565_px(0x00000000u) == 0x0000u);
    CHECK(os_dos_xrgb_to_rgb565_px(0x00FF0000u) == 0xF800u);
    CHECK(os_dos_xrgb_to_rgb565_px(0x0000FF00u) == 0x07E0u);
    CHECK(os_dos_xrgb_to_rgb565_px(0x000000FFu) == 0x001Fu);

    u8 dst16[2 * 12];
    mem_set(dst16, 0xCCu, sizeof(dst16));
    os_dos_blit_xrgb_to_rgb565(dst16, 12, src, 4, 0, 0, 4, 2);
    u16 p0 = (u16)dst16[0] | ((u16)dst16[1] << 8);
    u16 p1 = (u16)dst16[2] | ((u16)dst16[3] << 8);
    u16 p2 = (u16)dst16[4] | ((u16)dst16[5] << 8);
    u16 p4 = (u16)dst16[12] | ((u16)dst16[13] << 8);
    u16 p5 = (u16)dst16[14] | ((u16)dst16[15] << 8);
    CHECK(p0 == 0xF800u);
    CHECK(p1 == 0x07E0u);
    CHECK(p2 == 0x001Fu);
    CHECK(p4 == 0xFFFFu);
    CHECK(p5 == 0x0000u);
    CHECK(dst16[8] == 0xCCu);

    /* Bounds & null safety (must not crash or write) */
    os_dos_blit_xrgb_to_bgr24(0, 16, src, 4, 0, 0, 4, 2);
    os_dos_blit_xrgb_to_rgb565(dst16, 12, src, 4, -1, 0, 2, 1);
    os_dos_blit_xrgb_to_xrgb32(dst32, 20, src, 4, 0, 0, 0, 2);
}

static void test_w35_dos_cursor_compositor(void) {
    static const OS_Cursor kCursors[] = {
        OS_CURSOR_ARROW, OS_CURSOR_IBEAM, OS_CURSOR_HAND,
        OS_CURSOR_NS, OS_CURSOR_EW, OS_CURSOR_SCROLL_UP, OS_CURSOR_SCROLL_DOWN,
    };
    const u32 bg = 0xFF336699u;
    u32 fb[32 * 32];

    for (isize ci = 0; ci < countof(kCursors); ++ci) {
        for (i32 i = 0; i < 32 * 32; ++i) fb[i] = bg;
        os_dos_draw_cursor(fb, 32, 32, 16, 16, kCursors[ci]);
        i32 black_cnt = 0;
        i32 white_cnt = 0;
        i32 bg_cnt = 0;
        for (i32 i = 0; i < 32 * 32; ++i) {
            if (fb[i] == DOS_COLOR_BLACK) black_cnt++;
            else if (fb[i] == DOS_COLOR_WHITE) white_cnt++;
            else if (fb[i] == bg) bg_cnt++;
        }
        CHECK(black_cnt > 8);
        CHECK(white_cnt > 4);
        CHECK(bg_cnt > 800);
    }

    /* Edge clipping safety at all four corners & out-of-bounds */
    u32 guarded[16 * 16 + 2];
    guarded[0] = 0xDEADBEEFu;
    guarded[16 * 16 + 1] = 0xCAFEBABEu;
    for (i32 i = 1; i <= 16 * 16; ++i) guarded[i] = bg;
    os_dos_draw_cursor(guarded + 1, 16, 16, 0, 0, OS_CURSOR_ARROW);
    os_dos_draw_cursor(guarded + 1, 16, 16, 15, 0, OS_CURSOR_HAND);
    os_dos_draw_cursor(guarded + 1, 16, 16, 0, 15, OS_CURSOR_IBEAM);
    os_dos_draw_cursor(guarded + 1, 16, 16, 15, 15, OS_CURSOR_EW);
    os_dos_draw_cursor(guarded + 1, 16, 16, -40, -40, OS_CURSOR_ARROW);
    os_dos_draw_cursor(guarded + 1, 16, 16, 100, 100, OS_CURSOR_NS);
    CHECK(guarded[0] == 0xDEADBEEFu);
    CHECK(guarded[16 * 16 + 1] == 0xCAFEBABEu);
    CHECK(guarded[1] == DOS_COLOR_BLACK);
}

static void test_w35_dos_bios_keyboard_and_mouse(void) {
    OS_Input inp;

    /* Printable letters & symbols */
    mem_zero(&inp, sizeof(inp));
    os_dos_map_bios_key((u8)'a', DOS_SC_A, 0u, &inp);
    CHECK(inp.key_count == 1 && inp.keys[0].key == OS_KEY_A && inp.keys[0].mods == 0u);
    CHECK(inp.text_len == 1 && inp.text_utf8[0] == (u8)'a');

    mem_zero(&inp, sizeof(inp));
    os_dos_map_bios_key((u8)'Z', DOS_SC_Z, DOS_BIOS_FLAG_LSHIFT, &inp);
    CHECK(inp.key_count == 1 && inp.keys[0].key == OS_KEY_Z && inp.keys[0].mods == OS_MOD_SHIFT);
    CHECK(inp.text_len == 1 && inp.text_utf8[0] == (u8)'Z');

    /* Ctrl+S (save shortcut: must NOT emit text) */
    mem_zero(&inp, sizeof(inp));
    os_dos_map_bios_key(0x13u, DOS_SC_S, DOS_BIOS_FLAG_CTRL, &inp);
    CHECK(inp.key_count == 1 && inp.keys[0].key == OS_KEY_S);
    CHECK((inp.keys[0].mods & OS_MOD_CTRL) != 0u);
    CHECK(inp.text_len == 0);

    /* Shift+Tab (BIOS scan=0x0F, ascii=0x00) */
    mem_zero(&inp, sizeof(inp));
    os_dos_map_bios_key(0x00u, DOS_SC_TAB, DOS_BIOS_FLAG_LSHIFT, &inp);
    CHECK(inp.key_count == 1 && inp.keys[0].key == OS_KEY_TAB);
    CHECK((inp.keys[0].mods & OS_MOD_SHIFT) != 0u);
    CHECK(inp.text_len == 0);

    /* Navigation arrows, Home/End, PgUp/PgDn, Delete */
    static const struct { u8 sc; OS_Key expected; } kNav[] = {
        { DOS_SC_LEFT,  OS_KEY_LEFT },
        { DOS_SC_RIGHT, OS_KEY_RIGHT },
        { DOS_SC_UP,    OS_KEY_UP },
        { DOS_SC_DOWN,  OS_KEY_DOWN },
        { DOS_SC_HOME,  OS_KEY_HOME },
        { DOS_SC_END,   OS_KEY_END },
        { DOS_SC_PGUP,  OS_KEY_PAGE_UP },
        { DOS_SC_PGDN,  OS_KEY_PAGE_DOWN },
        { DOS_SC_DEL,   OS_KEY_DELETE },
    };
    for (isize i = 0; i < countof(kNav); ++i) {
        mem_zero(&inp, sizeof(inp));
        os_dos_map_bios_key(DOS_ASCII_EXT_E0, kNav[i].sc, 0u, &inp);
        CHECK(inp.key_count == 1 && inp.keys[0].key == kNav[i].expected);
        CHECK(inp.text_len == 0);
    }

    /* Function keys F1..F12 + Ctrl+Left + Alt+F */
    static const struct { u8 sc; OS_Key expected; u32 req_mod; } kFn[] = {
        { DOS_SC_F1,    OS_KEY_F1,   0u },
        { DOS_SC_F2,    OS_KEY_F2,   0u },
        { DOS_SC_F3,    OS_KEY_F3,   0u },
        { DOS_SC_F5,    OS_KEY_F5,   0u },
        { DOS_SC_F7,    OS_KEY_F7,   0u },
        { DOS_SC_F10,   OS_KEY_F10,  0u },
        { DOS_SC_F11,   OS_KEY_F11,  0u },
        { DOS_SC_F12,   OS_KEY_F12,  0u },
        { DOS_SC_SF3,   OS_KEY_F3,   OS_MOD_SHIFT },
        { DOS_SC_CF5,   OS_KEY_F5,   OS_MOD_CTRL },
        { DOS_SC_AF7,   OS_KEY_F7,   OS_MOD_ALT },
        { DOS_SC_CLEFT, OS_KEY_LEFT, OS_MOD_CTRL },
        { DOS_SC_F,     OS_KEY_F,    OS_MOD_ALT },
    };
    for (isize i = 0; i < countof(kFn); ++i) {
        mem_zero(&inp, sizeof(inp));
        os_dos_map_bios_key(0x00u, kFn[i].sc, 0u, &inp);
        CHECK(inp.key_count == 1 && inp.keys[0].key == kFn[i].expected);
        if (kFn[i].req_mod) CHECK((inp.keys[0].mods & kFn[i].req_mod) != 0u);
        CHECK(inp.text_len == 0);
    }

    /* Esc, Enter, Backspace, Tab */
    mem_zero(&inp, sizeof(inp));
    os_dos_map_bios_key(DOS_ASCII_ESC, DOS_SC_ESC, 0u, &inp);
    os_dos_map_bios_key(DOS_ASCII_CR, DOS_SC_ENTER, 0u, &inp);
    os_dos_map_bios_key(DOS_ASCII_BS, DOS_SC_BS, 0u, &inp);
    os_dos_map_bios_key(DOS_ASCII_TAB, DOS_SC_TAB, 0u, &inp);
    CHECK(inp.key_count == 4);
    CHECK(inp.keys[0].key == OS_KEY_ESCAPE);
    CHECK(inp.keys[1].key == OS_KEY_RETURN);
    CHECK(inp.keys[2].key == OS_KEY_BACKSPACE);
    CHECK(inp.keys[3].key == OS_KEY_TAB);

    /* Mouse driver state transitions, clamping & wheel */
    DosMouseState ms;
    mem_zero(&ms, sizeof(ms));
    ms.max_w = 800;
    ms.max_h = 600;
    mem_zero(&inp, sizeof(inp));
    os_dos_mouse_update(&ms, 950, -10, DOS_MOUSE_BTN_LEFT, 2, &inp);
    CHECK(inp.mouse_x == 799 && inp.mouse_y == 0);
    CHECK(inp.btn_down[OS_MBTN_LEFT] == 1 && inp.btn_pressed[OS_MBTN_LEFT] == 1 && inp.btn_released[OS_MBTN_LEFT] == 0);
    CHECK(inp.scroll_y > 1.5f);

    mem_zero(&inp, sizeof(inp));
    os_dos_mouse_update(&ms, 120, 240, DOS_MOUSE_BTN_RIGHT, -1, &inp);
    CHECK(inp.mouse_x == 120 && inp.mouse_y == 240);
    CHECK(inp.btn_down[OS_MBTN_LEFT] == 0 && inp.btn_released[OS_MBTN_LEFT] == 1);
    CHECK(inp.btn_down[OS_MBTN_RIGHT] == 1 && inp.btn_pressed[OS_MBTN_RIGHT] == 1);
    CHECK(inp.scroll_y < -0.5f);
}

static void test_w35_dos_bitmap_font_8x16(void) {
    u8 buf[DTF_PX_MAX * DTF_PX_MAX];
    DosRasterGlyph rg;

    /* Native 16px: A, g, @, 0, M, ~ must have crisp non-zero coverage; space must be blank */
    static const u32 kChars[] = { 'A', 'g', '@', '0', 'M', '~' };
    for (isize i = 0; i < countof(kChars); ++i) {
        CHECK(dos_bm8x16_rasterize(kChars[i], 16, buf, (isize)sizeof(buf), &rg) == 1);
        CHECK(rg.w == 8 && rg.h == 16 && rg.adv_26_6 == (8 << OS_FONT_ADV_SHIFT));
        i32 lit = 0;
        for (i32 p = 0; p < rg.w * rg.h; ++p) {
            if (rg.alpha[p] > 0u) lit++;
        }
        CHECK(lit >= 10);
        if (kChars[i] != '~') CHECK(lit > 20);
    }

    CHECK(dos_bm8x16_rasterize(' ', 16, buf, (isize)sizeof(buf), &rg) == 1);
    CHECK(rg.w == 0 && rg.h == 0 && rg.alpha == 0 && rg.adv_26_6 > 0);

    /* Scaled 24px must scale metrics & produce smooth anti-aliased intermediate alpha */
    CHECK(dos_bm8x16_rasterize('A', 24, buf, (isize)sizeof(buf), &rg) == 1);
    CHECK(rg.w == 12 && rg.h == 24 && rg.adv_26_6 == (12 << OS_FONT_ADV_SHIFT));
    i32 lit24 = 0;
    i32 mid24 = 0;
    for (i32 p = 0; p < rg.w * rg.h; ++p) {
        if (rg.alpha[p] > 0u) lit24++;
        if (rg.alpha[p] > 0u && rg.alpha[p] < 255u) mid24++;
    }
    CHECK(lit24 > 30);
    CHECK(mid24 > 0);

    /* Unmapped non-ASCII renders hollow box fallback */
    CHECK(dos_bm8x16_rasterize(0x2603u, 16, buf, (isize)sizeof(buf), &rg) == 1);
    i32 box_lit = 0;
    for (i32 p = 0; p < rg.w * rg.h; ++p) {
        if (rg.alpha[p] > 0u) box_lit++;
    }
    CHECK(box_lit > 12);
}

/* Builds a minimal valid TrueType font in memory with:
 *   gid 0 = .notdef, gid 1 = 'A' (curved quadratic Bezier dome),
 *   gid 2 = 'B' (compound glyph composing two offset 'A' components),
 *   gid 3 = ' ' (empty glyph with valid advance), plus cmap4 + kern0. */
static isize w35_build_synthetic_ttf(u8 *out, isize cap) {
    if (cap < 1024) return 0;
    mem_zero(out, (usize)cap);

    /* Offsets of 8 SFNT tables: cmap, glyf, head, hhea, hmtx, kern, loca, maxp */
    const isize hdr_len = 12 + 8 * 16; /* 140 */
    isize cur = hdr_len;

    /* 1. head (54 bytes, padded to 56) */
    isize head_off = cur;
    w35_put_be32(out + cur + 0, 0x00010000u);
    w35_put_be32(out + cur + 12, 0x5F0F3CF5u);
    w35_put_be16(out + cur + 18, 1000u); /* unitsPerEm = 1000 */
    w35_put_be16(out + cur + 50, 1u);    /* indexToLocFormat = 1 (long u32) */
    cur += 56;

    /* 2. hhea (36 bytes) */
    isize hhea_off = cur;
    w35_put_be32(out + cur + 0, 0x00010000u);
    w35_put_be16(out + cur + 4, 800u);   /* ascent = 800 */
    w35_put_be16(out + cur + 6, (u16)(i16)-200); /* descent = -200 */
    w35_put_be16(out + cur + 34, 4u);    /* numberOfHMetrics = 4 */
    cur += 36;

    /* 3. maxp (6 bytes, padded to 8) */
    isize maxp_off = cur;
    w35_put_be32(out + cur + 0, 0x00005000u);
    w35_put_be16(out + cur + 4, 4u);     /* numGlyphs = 4 */
    cur += 8;

    /* 4. hmtx (4 glyphs * 4 bytes = 16 bytes) */
    isize hmtx_off = cur;
    w35_put_be16(out + cur + 0, 600u);
    w35_put_be16(out + cur + 4, 650u);   /* 'A' advance */
    w35_put_be16(out + cur + 8, 900u);   /* 'B' compound advance */
    w35_put_be16(out + cur + 12, 300u);  /* ' ' advance */
    cur += 16;

    /* 5. cmap (format 4 mapping ' '->3, 'A'->1, 'B'->2) */
    isize cmap_off = cur;
    w35_put_be16(out + cur + 0, 0u);
    w35_put_be16(out + cur + 2, 1u);     /* numTables = 1 */
    w35_put_be16(out + cur + 4, 3u);     /* platform = Windows */
    w35_put_be16(out + cur + 6, 1u);     /* encoding = BMP */
    w35_put_be32(out + cur + 8, 12u);    /* subtable offset */
    u8 *c4 = out + cur + 12;
    /* 3 segments: [' ',' '], ['A','B'], [0xFFFF,0xFFFF] -> segCountX2 = 6 */
    w35_put_be16(c4 + 0, 4u);
    w35_put_be16(c4 + 2, 40u);
    w35_put_be16(c4 + 6, 6u);
    /* endCount */
    w35_put_be16(c4 + 14, (u16)' ');
    w35_put_be16(c4 + 16, (u16)'B');
    w35_put_be16(c4 + 18, 0xFFFFu);
    /* startCount */
    w35_put_be16(c4 + 22, (u16)' ');
    w35_put_be16(c4 + 24, (u16)'A');
    w35_put_be16(c4 + 26, 0xFFFFu);
    /* idDelta: ' '(32)+(-29)=3, 'A'(65)+(-64)=1, 'B'(66)+(-64)=2 */
    w35_put_be16(c4 + 28, (u16)(i16)(3 - (i32)' '));
    w35_put_be16(c4 + 30, (u16)(i16)(1 - (i32)'A'));
    w35_put_be16(c4 + 32, 1u);
    isize cmap_len = 12 + 40;
    cur += 56;

    /* 6. kern (format 0 with 1 pair: ('A', 'B') -> -50 funits) */
    isize kern_off = cur;
    w35_put_be16(out + cur + 0, 0u);
    w35_put_be16(out + cur + 2, 1u);
    w35_put_be16(out + cur + 4, 0u);
    w35_put_be16(out + cur + 6, 20u);
    w35_put_be16(out + cur + 8, 1u);     /* format 0, horizontal */
    w35_put_be16(out + cur + 10, 1u);    /* nPairs = 1 */
    w35_put_be16(out + cur + 18, 1u);    /* left gid = 1 ('A') */
    w35_put_be16(out + cur + 20, 2u);    /* right gid = 2 ('B') */
    w35_put_be16(out + cur + 22, (u16)(i16)-50);
    isize kern_len = 24;
    cur += 24;

    /* 7. glyf:
     *   gid 0: empty
     *   gid 1 ('A'): 1 contour, 4 points: (50,0) on, (50,600) on, (300,900) OFF-curve, (550,600) on, (550,0) on -> 5 pts!
     *   gid 2 ('B'): compound glyph with 2 components of gid 1 at (0,0) and (250,0)
     *   gid 3 (' '): empty */
    isize glyf_off = cur;
    u32 g1_rel = 0u;
    u8 *g1 = out + cur;
    w35_put_be16(g1 + 0, 1u);            /* numberOfContours = 1 */
    w35_put_be16(g1 + 2, 50u);           /* xMin */
    w35_put_be16(g1 + 4, 0u);            /* yMin */
    w35_put_be16(g1 + 6, 550u);          /* xMax */
    w35_put_be16(g1 + 8, 900u);          /* yMax */
    w35_put_be16(g1 + 10, 4u);           /* endPtsOfContours[0] = 4 (5 points) */
    w35_put_be16(g1 + 12, 0u);           /* instructionLength = 0 */
    /* Flags (5 bytes): on, on, off, on, on; all 16-bit signed deltas */
    g1[14] = DTF_FLG_ON;
    g1[15] = DTF_FLG_ON;
    g1[16] = 0u;
    g1[17] = DTF_FLG_ON;
    g1[18] = DTF_FLG_ON;
    /* dx (5 * i16): +50, 0, +250, +250, 0 */
    w35_put_be16(g1 + 19, 50u);
    w35_put_be16(g1 + 21, 0u);
    w35_put_be16(g1 + 23, 250u);
    w35_put_be16(g1 + 25, 250u);
    w35_put_be16(g1 + 27, 0u);
    /* dy (5 * i16): 0, +600, +300, -300, -600 */
    w35_put_be16(g1 + 29, 0u);
    w35_put_be16(g1 + 31, 600u);
    w35_put_be16(g1 + 33, 300u);
    w35_put_be16(g1 + 35, (u16)(i16)-300);
    w35_put_be16(g1 + 37, (u16)(i16)-600);
    u32 g2_rel = 40u;

    u8 *g2 = out + cur + (isize)g2_rel;
    w35_put_be16(g2 + 0, (u16)(i16)-1);  /* numberOfContours = -1 (compound) */
    w35_put_be16(g2 + 2, 50u);           /* xMin */
    w35_put_be16(g2 + 4, 0u);            /* yMin */
    w35_put_be16(g2 + 6, 800u);          /* xMax */
    w35_put_be16(g2 + 8, 900u);          /* yMax */
    /* Component 0: gid 1, offset (0, 0), MORE */
    w35_put_be16(g2 + 10, (u16)(DTF_CMP_WORDS | DTF_CMP_XY | DTF_CMP_MORE));
    w35_put_be16(g2 + 12, 1u);
    w35_put_be16(g2 + 14, 0u);
    w35_put_be16(g2 + 16, 0u);
    /* Component 1: gid 1, offset (250, 0) */
    w35_put_be16(g2 + 18, (u16)(DTF_CMP_WORDS | DTF_CMP_XY));
    w35_put_be16(g2 + 20, 1u);
    w35_put_be16(g2 + 22, 250u);
    w35_put_be16(g2 + 24, 0u);
    u32 g_end = g2_rel + 28u;
    isize glyf_len = (isize)g_end;
    cur += glyf_len;

    /* 8. loca (5 long u32 entries = 20 bytes) */
    isize loca_off = cur;
    w35_put_be32(out + cur + 0, g1_rel);
    w35_put_be32(out + cur + 4, g1_rel);
    w35_put_be32(out + cur + 8, g2_rel);
    w35_put_be32(out + cur + 12, g_end);
    w35_put_be32(out + cur + 16, g_end);
    isize loca_len = 20;
    cur += loca_len;

    /* Write SFNT offset table & 8 table directory records */
    w35_put_be32(out + 0, DTF_MAGIC_TT);
    w35_put_be16(out + 4, 8u);
    struct { u32 tag; isize off; isize len; } tbls[8] = {
        { dtf_tag('c', 'm', 'a', 'p'), cmap_off, cmap_len },
        { dtf_tag('g', 'l', 'y', 'f'), glyf_off, glyf_len },
        { dtf_tag('h', 'e', 'a', 'd'), head_off, 54 },
        { dtf_tag('h', 'h', 'e', 'a'), hhea_off, 36 },
        { dtf_tag('h', 'm', 't', 'x'), hmtx_off, 16 },
        { dtf_tag('k', 'e', 'r', 'n'), kern_off, kern_len },
        { dtf_tag('l', 'o', 'c', 'a'), loca_off, loca_len },
        { dtf_tag('m', 'a', 'x', 'p'), maxp_off, 6 },
    };
    for (i32 i = 0; i < 8; ++i) {
        u8 *r = out + 12 + i * 16;
        w35_put_be32(r + 0, tbls[i].tag);
        w35_put_be32(r + 8, (u32)tbls[i].off);
        w35_put_be32(r + 12, (u32)tbls[i].len);
    }
    return cur;
}

static void test_w35_dos_truetype_rasterizer(void) {
    ArenaTemp sc = scratch_begin(0, 0);
    u8 *ttf = arena_push(sc.arena, u8, 1024);
    isize ttf_len = w35_build_synthetic_ttf(ttf, 1024);
    CHECK(ttf_len > 200);

    DosTtfFace face;
    CHECK(dos_ttf_init(&face, ttf, ttf_len) == 1);
    CHECK(face.units_per_em == 1000);
    CHECK(face.ascent == 800 && face.descent == -200);
    CHECK(face.num_glyphs == 4);

    u16 gid_a = dos_ttf_find_glyph(&face, 'A');
    u16 gid_b = dos_ttf_find_glyph(&face, 'B');
    u16 gid_sp = dos_ttf_find_glyph(&face, ' ');
    u16 gid_z = dos_ttf_find_glyph(&face, 'Z');
    CHECK(gid_a == 1u);
    CHECK(gid_b == 2u);
    CHECK(gid_sp == 3u);
    CHECK(gid_z == 0u);
    CHECK(dos_ttf_kern_funits(&face, gid_a, gid_b) == -50);

    u8 *alpha = arena_push_raw(sc.arena, u8, DTF_GLYPH_MAX * DTF_GLYPH_MAX);
    DosRasterGlyph ga;
    DosRasterGlyph gb;
    DosRasterGlyph gsp;

    /* Simple Bezier glyph 'A' at 24px across all 4 subpixel phases */
    for (i32 ph = 0; ph < OS_FONT_SUBPX_PHASES; ++ph) {
        CHECK(dos_ttf_rasterize_gid(&face, gid_a, 24, ph, sc.arena, alpha, DTF_GLYPH_MAX * DTF_GLYPH_MAX, &ga) == 1);
        CHECK(ga.w >= 10 && ga.h >= 18);
        CHECK(ga.adv_26_6 > 0);
        i32 solid = 0;
        i32 aa = 0;
        for (i32 i = 0; i < ga.w * ga.h; ++i) {
            if (ga.alpha[i] >= 240u) solid++;
            else if (ga.alpha[i] > 0u) aa++;
        }
        CHECK(solid > 80);
        CHECK(aa > 4);
    }

    /* Compound glyph 'B' must be wider and cover more area than single 'A' */
    CHECK(dos_ttf_rasterize_gid(&face, gid_b, 24, 0, sc.arena, alpha, DTF_GLYPH_MAX * DTF_GLYPH_MAX, &gb) == 1);
    CHECK(gb.w > ga.w);
    CHECK(gb.adv_26_6 > ga.adv_26_6);
    i32 b_lit = 0;
    for (i32 i = 0; i < gb.w * gb.h; ++i) {
        if (gb.alpha[i] > 0u) b_lit++;
    }
    CHECK(b_lit > 140);

    /* Space glyph has positive advance and empty bitmap */
    CHECK(dos_ttf_rasterize_gid(&face, gid_sp, 24, 0, sc.arena, alpha, DTF_GLYPH_MAX * DTF_GLYPH_MAX, &gsp) == 1);
    CHECK(gsp.w == 0 && gsp.h == 0 && gsp.adv_26_6 > 0);

    /* Corrupt/truncated buffer safely rejected */
    DosTtfFace bad;
    CHECK(dos_ttf_init(&bad, ttf, 16) == 0);
    scratch_end(sc);
}

static void test_w35_dos_png_roundtrip(void) {
    u32 src[8 * 6];
    for (i32 y = 0; y < 6; ++y) {
        for (i32 x = 0; x < 8; ++x) {
            u32 r = (u32)(x * 32);
            u32 g = (u32)(y * 40);
            u32 b = (u32)((x + y) * 18);
            src[y * 8 + x] = 0xFF000000u | (r << 16) | (g << 8) | b;
        }
    }
    u8 *png = 0;
    isize png_len = 0;
    CHECK(dos_encode_png_mem(src, 8, 6, &png, &png_len) == 1);
    CHECK(png != 0 && png_len > 40);

    OS_DecodedImage dec;
    mem_zero(&dec, sizeof(dec));
    CHECK(dos_decode_png_mem(png, png_len, 0, 0, &dec) == 1);
    CHECK(dec.w == 8 && dec.h == 6 && dec.frame_count == 1 && dec.pixels != 0);
    for (i32 i = 0; i < 8 * 6; ++i) {
        CHECK(dec.pixels[i] == src[i]);
    }
    os_mem_free(dec.pixels);
    os_mem_free(png);
}

static void run_w35_dos_tests(void) {
    test_w35_dos_vbe_blitters();
    test_w35_dos_cursor_compositor();
    test_w35_dos_bios_keyboard_and_mouse();
    test_w35_dos_bitmap_font_8x16();
    test_w35_dos_truetype_rasterizer();
    test_w35_dos_png_roundtrip();
}
