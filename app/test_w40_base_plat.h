#pragma once

/* app/test_w40_base_plat.h — Wave 40 Lane R1 tests for Base Kit, Widgets & Platform Backends. */

#include "base/base_zip.h"
#include "base/base_ole2.h"
#include "base/base_regex.h"
#include "base/base_ui.h"
#include "widgets/w_color_picker.h"

static void run_w40_base_plat_tests(void) {
    /* 1. Arena.temp_count commit in base_zip.h */
    {
        ArenaTemp sc = scratch_begin(0, 0);
        Arena a = arena_create(4096);
        ZipWriter zw;
        zip_writer_init(&zw);
        CHECK(zip_writer_add(&zw, STR("hello.txt"), STR("world"), 0));
        u8 *zdata = 0;
        isize zlen = 0;
        CHECK(zip_writer_finish(&zw, &zdata, &zlen));
        zip_writer_free(&zw);
        ZipArchive za;
        mem_zero(&za, sizeof(za));
        CHECK(zip_open(zdata, zlen, &a, &za));
        CHECK(a.temp_count == 0);
        const ZipEntry *ze = zip_find(&za, STR("hello.txt"));
        CHECK(ze != 0);
        Str out = STR_EMPTY;
        CHECK(zip_extract(&za, ze, &a, sc.arena, 1024, &out));
        CHECK(a.temp_count == 0);
        CHECK(str_eq(out, STR("world")));
        os_mem_free(zdata);
        arena_destroy(&a);
        scratch_end(sc);
    }

    /* 2. wcp_rebuild_plane_cache matches w_okhsv_to_srgb and w_okhsl_to_srgb */
    {
        f32 test_h = 0.35f;
        i32 dim = 17;
        wcp_rebuild_plane_cache(WCP_OKHSL, test_h, dim, dim);
        CHECK(g_wcp_plane_cache.valid);
        for (i32 gy = 0; gy < g_wcp_plane_cache.gh; gy += 4) {
            f32 l = 1.0f - (g_wcp_plane_cache.gh > 1 ? ((f32)gy / (f32)(g_wcp_plane_cache.gh - 1)) : 0.0f);
            for (i32 gx = 0; gx < g_wcp_plane_cache.gw; gx += 4) {
                f32 s = g_wcp_plane_cache.gw > 1 ? ((f32)gx / (f32)(g_wcp_plane_cache.gw - 1)) : 0.0f;
                Color ref = w_okhsl_to_srgb(test_h, s, l, RGBA_MAX);
                u32 packed = g_wcp_plane_cache.grid[gy * g_wcp_plane_cache.gw + gx];
                CHECK(packed == color_pack_xrgb(ref));
            }
        }
        wcp_rebuild_plane_cache(WCP_OKHSV, test_h, dim, dim);
        CHECK(g_wcp_plane_cache.valid);
        for (i32 gy = 0; gy < g_wcp_plane_cache.gh; gy += 4) {
            f32 v = 1.0f - (g_wcp_plane_cache.gh > 1 ? ((f32)gy / (f32)(g_wcp_plane_cache.gh - 1)) : 0.0f);
            for (i32 gx = 0; gx < g_wcp_plane_cache.gw; gx += 4) {
                f32 s = g_wcp_plane_cache.gw > 1 ? ((f32)gx / (f32)(g_wcp_plane_cache.gw - 1)) : 0.0f;
                Color ref = w_okhsv_to_srgb(test_h, s, v, RGBA_MAX);
                u32 packed = g_wcp_plane_cache.grid[gy * g_wcp_plane_cache.gw + gx];
                CHECK(packed == color_pack_xrgb(ref));
            }
        }
    }

    /* 3. textbox_set / textbox_insert UTF-8 truncation at capacity */
    {
        TextBox tb;
        mem_zero(&tb, sizeof(tb));
        char buf[BASE_TEXTBOX_CAP];
        isize prefix = (isize)BASE_TEXTBOX_CAP - 3;
        for (isize i = 0; i < prefix; ++i) buf[i] = 'a';
        buf[prefix] = (char)0xE2;
        buf[prefix + 1] = (char)0x82;
        buf[prefix + 2] = (char)0xAC;
        textbox_set(&tb, str_make(buf, prefix + 3));
        CHECK(tb.len == prefix);
        tb.len = prefix;
        tb.cursor = prefix;
        tb.buf[prefix] = 0;
        const u8 euro[3] = { 0xE2u, 0x82u, 0xACu };
        (void)textbox_insert(&tb, euro, 3);
        CHECK(tb.len == prefix);
    }

    /* 4. base_regex empty group quantifiers & CRLF '.' */
    {
        BaseRegex re;
        char err[64];
        CHECK(base_regex_compile(&re, STR("(?:)*"), 0, err, (isize)sizeof(err)));
        base_regex_free(&re);
        CHECK(base_regex_compile(&re, STR("a(?:)?"), 0, err, (isize)sizeof(err)));
        base_regex_free(&re);
        CHECK(base_regex_compile(&re, STR("^.*$"), 0, err, (isize)sizeof(err)));
        BaseRegexSpan caps[BASE_REGEX_MAX_CAPS];
        i32 cap_cnt = 0;
        CHECK(base_regex_find(&re, STR("hi\r\n"), 0, 1, 1, caps, &cap_cnt));
        CHECK(cap_cnt >= 1 && caps[0].start == 0 && caps[0].end == 2);
        base_regex_free(&re);
    }

    /* 5. os_fs_remove deletes empty directory (no-op under test_core mock FS) */
    {
        const char *dir = "/tmp/notedesk_w40_r1_rmdir_test";
        (void)os_fs_remove(dir);
        os_fs_mkdir_p(dir);
        (void)os_fs_remove(dir);
    }
}
