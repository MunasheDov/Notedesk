/*
 * Windows High-Quality Font & Glyph Atlas Engine:
 * DirectWrite (dwrite.dll, DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC + ClearType 3x1
 * supersampled grayscale) with automatic GDI GGO_GRAY8_BITMAP fallback,
 * Private Bundled Roboto/JetBrainsMono TTFs via AddFontMemResourceEx,
 * System Unicode Fallback & Gamma 0.78 LUT.
 *
 * Pure C11 (-DCOBJMACROS), 100% CRT-free, zero app-domain types.
 */

#include "os_win32_internal.h"
#include "os_font_atlas.h"
#include "os_font_gpos.h"
#include "os_win32_screen.h"
#include "base/base_inflate.h"

static const GUID kIID_IDWriteFactory = {
    0xb859ee5a, 0xd838, 0x4b5b, { 0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48 }
};

typedef HRESULT (WINAPI *DWriteCreateFactoryFn)(DWRITE_FACTORY_TYPE, REFIID, IUnknown **);

enum {
    WIN_FALLBACK_MAX = 10, WIN_PRIV_FONT_MAX = 9, WIN_FONT_FILE_MAX_MB = 16, WIN_CJK_INIT_MB = 8,
    WIN_PRIV_FONT_FILES = 5, WIN_PRIV_IDX_ARIMO_B = 1, WIN_PRIV_IDX_ROBO_R = 2,
    WIN_PRIV_IDX_ROBO_B = 3, WIN_PRIV_IDX_JBMONO = 4, WIN_FONT_CAND_MAX = 3,
    WIN_FONT_PX_MIN = 8, WIN_FONT_PX_MAX = 72, WIN_FONT_PX_RANGE = WIN_FONT_PX_MAX - WIN_FONT_PX_MIN + 1,
    WIN_FACE_REF_PX = 16, WIN_ASCENT_NUM = 4, WIN_METRIC_DEN = 5, WIN_FALLBACK_LEADING = 3,
    WIN_BMP_CP_MAX = 0xFFFFu, WIN_GID_MISSING = 0xFFFFu, WIN_GLYPH_DIM_MAX = 512,
    WIN_STRIDE_ALIGN = 3, WIN_GRAY8_MAX = 64u, WIN_GRAY8_HALF = 32u,
    WIN_DW_SUBPX_CH = 3, WIN_DW_SCRATCH_SZ = 2048, WIN_OPENTYPE_GPOS_TAG = 0x534F5047u,
};

typedef struct {
    OS_FontStyle      style;
    i32               px;
    HFONT             primary;
    HFONT             fallbacks[WIN_FALLBACK_MAX];
    u8                fb_tried[WIN_FALLBACK_MAX];
    HFONT             cjk_fallback;
    OS_FontAtlas      atlas;
} WinFontBucket;

static HDC                 g_font_dc = 0;
static HMODULE             g_dw_dll = 0;
static IDWriteFactory     *g_dw_factory = 0;
static IDWriteGdiInterop  *g_dw_interop = 0;
static WinFontBucket      *g_font_table[OS_FONT_COUNT][WIN_FONT_PX_RANGE] = {0};
static IDWriteFontFace    *g_dw_primary[OS_FONT_COUNT] = {0};
static IDWriteFontFace    *g_dw_fallbacks[OS_FONT_COUNT][WIN_FALLBACK_MAX] = {0};
static u8                  g_dw_fb_tried[OS_FONT_COUNT][WIN_FALLBACK_MAX] = {0};
static DWRITE_FONT_METRICS g_dw_metrics[OS_FONT_COUNT] = {0};
static b32                 g_dw_style_tried[OS_FONT_COUNT] = {0};
static OS_FaceAsciiMetrics g_face_metrics[OS_FONT_COUNT] = {0};
static b32                 g_loaded_arimo = 0;
static b32                 g_loaded_roboto = 0;
static b32                 g_loaded_jbmono = 0;
static HANDLE              g_priv_font_handles[WIN_PRIV_FONT_MAX] = {0};
static int                 g_priv_font_count = 0;
static wchar_t             g_font_family_w[OS_FONT_NAME_CAP] = L"Arimo";
static char                g_font_family_utf8[OS_FONT_NAME_CAP] = "Arimo";
static wchar_t             g_mono_family_w[OS_FONT_NAME_CAP] = L"JetBrains Mono";
static char                g_mono_family_utf8[OS_FONT_NAME_CAP] = "JetBrains Mono";
static wchar_t             g_code_family_w[OS_FONT_NAME_CAP] = L"JetBrains Mono";
static char                g_code_family_utf8[OS_FONT_NAME_CAP] = "JetBrains Mono";
static OS_FontRenderMode   g_render_mode = OS_FONT_RENDER_AUTO;
static OS_ScreenFontInfo   g_screen_info = { OS_FONT_RENDER_GRAYSCALE, OS_SCREEN_REASON_DEFAULT, 0, 0, 0 };
static const u8           *g_embedded_cjk_data = 0;
static usize               g_embedded_cjk_len = 0;
static b32                 g_embedded_cjk_loaded = 0;
static b32                 g_embedded_cjk_ok = 0;
static wchar_t             g_exe_dir_w[WIN32_PATH_CAP] = {0};
static IDWriteFontFace    *g_dw_embedded_cjk = 0;

void os_font_set_embedded_cjk(const u8 *data, usize len) {
    g_embedded_cjk_data = data;
    g_embedded_cjk_len = len;
}

static const wchar_t *const kWinFallbackFamilies[WIN_FALLBACK_MAX] = {
    L"Segoe UI",
    L"Segoe UI Symbol",
    L"Noto Sans CJK JP",
    L"Noto Sans CJK SC",
    L"Yu Gothic UI",
    L"Meiryo",
    L"Microsoft YaHei UI",
    L"Microsoft JhengHei UI",
    L"Malgun Gothic",
    L"MS Gothic",
};

static u8 *win_read_file_w(const wchar_t *path, DWORD *out_len) {
    HANDLE hf = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (hf == INVALID_HANDLE_VALUE) return 0;
    LARGE_INTEGER fsz = {0};
    if (!GetFileSizeEx(hf, &fsz) || fsz.QuadPart <= 0 || fsz.QuadPart > (LONGLONG)MB(WIN_FONT_FILE_MAX_MB)) {
        CloseHandle(hf);
        return 0;
    }
    DWORD len = (DWORD)fsz.QuadPart;
    u8 *buf = (u8 *)os_mem_alloc((usize)len);
    if (!buf) {
        CloseHandle(hf);
        return 0;
    }
    DWORD total = 0;
    while (total < len) {
        DWORD got = 0;
        if (!ReadFile(hf, buf + total, len - total, &got, 0) || got == 0) break;
        total += got;
    }
    CloseHandle(hf);
    if (total != len) {
        os_mem_free(buf);
        return 0;
    }
    if (out_len) *out_len = len;
    return buf;
}

static u8 *win_read_bundled_font(const wchar_t *fname, DWORD *out_len) {
    ArenaTemp sc = scratch_begin(0, 0);
    wchar_t *cand = arena_push(sc.arena, wchar_t, WIN32_PATH_CAP);
    wstr_copy(cand, WIN32_PATH_CAP, L"assets\\fonts\\");
    wstr_append(cand, WIN32_PATH_CAP, fname);
    u8 *buf = win_read_file_w(cand, out_len);
    if (!buf && g_exe_dir_w[0]) {
        wstr_copy(cand, WIN32_PATH_CAP, g_exe_dir_w);
        wstr_append(cand, WIN32_PATH_CAP, L"\\..\\assets\\fonts\\");
        wstr_append(cand, WIN32_PATH_CAP, fname);
        buf = win_read_file_w(cand, out_len);
    }
    if (!buf && g_exe_dir_w[0]) {
        wstr_copy(cand, WIN32_PATH_CAP, g_exe_dir_w);
        wstr_append(cand, WIN32_PATH_CAP, L"\\assets\\fonts\\");
        wstr_append(cand, WIN32_PATH_CAP, fname);
        buf = win_read_file_w(cand, out_len);
    }
    scratch_end(sc);
    return buf;
}

static b32 try_add_private_font_bundled(const wchar_t *fname) {
    DWORD len = 0;
    u8 *buf = win_read_bundled_font(fname, &len);
    if (!buf) return 0;
    b32 ok = 0;
    DWORD installed = 0;
    HANDLE fh = AddFontMemResourceEx(buf, len, 0, &installed);
    if (fh && installed > 0 && g_priv_font_count < WIN_PRIV_FONT_MAX) {
        g_priv_font_handles[g_priv_font_count++] = fh;
        ok = 1;
    } else if (fh) {
        RemoveFontMemResourceEx(fh);
    }
    os_mem_free(buf);
    return ok;
}

static void dw_ensure_init(void) {
    if (g_dw_factory || g_dw_dll) return;
    g_dw_dll = LoadLibraryA("dwrite.dll");
    if (!g_dw_dll) return;
    DWriteCreateFactoryFn create_fn = (DWriteCreateFactoryFn)(void *)GetProcAddress(g_dw_dll, "DWriteCreateFactory");
    if (!create_fn) return;
    IUnknown *unk = 0;
    if (SUCCEEDED(create_fn(DWRITE_FACTORY_TYPE_SHARED, &kIID_IDWriteFactory, &unk)) && unk) {
        g_dw_factory = (IDWriteFactory *)unk;
        if (FAILED(IDWriteFactory_GetGdiInterop(g_dw_factory, &g_dw_interop))) {
            g_dw_interop = 0;
        }
    }
}

static IDWriteFontFace *dw_face_from_hfont(HFONT hf) {
    if (!g_dw_interop || !g_font_dc || !hf) return 0;
    HGDIOBJ old = SelectObject(g_font_dc, hf);
    IDWriteFontFace *face = 0;
    if (FAILED(IDWriteGdiInterop_CreateFontFaceFromHdc(g_dw_interop, g_font_dc, &face))) {
        face = 0;
    }
    SelectObject(g_font_dc, old);
    return face;
}

void os_font_init(const char *exe_dir) {
    if (!g_font_dc) g_font_dc = CreateCompatibleDC(0);
    dw_ensure_init();
    g_exe_dir_w[0] = 0;
    if (exe_dir && exe_dir[0]) {
        win32_utf8_to_wide(exe_dir, cstr_len(exe_dir), g_exe_dir_w, WIN32_PATH_CAP);
    }
    static const wchar_t *const kFiles[WIN_PRIV_FONT_FILES] = {
        L"Arimo-Regular.ttf", L"Arimo-Bold.ttf", L"Roboto-Regular.ttf",
        L"Roboto-Bold.ttf", L"JetBrainsMono-Regular.ttf",
    };
    for (i32 i = 0; i < WIN_PRIV_FONT_FILES; ++i) {
        if (try_add_private_font_bundled(kFiles[i])) {
            if (i == 0 || i == WIN_PRIV_IDX_ARIMO_B) g_loaded_arimo = 1;
            if (i == WIN_PRIV_IDX_ROBO_R || i == WIN_PRIV_IDX_ROBO_B) g_loaded_roboto = 1;
            if (i == WIN_PRIV_IDX_JBMONO) g_loaded_jbmono = 1;
        }
    }
    g_font_family_utf8[0] = 0;
    g_mono_family_utf8[0] = 0;
    g_code_family_utf8[0] = 0;
    g_mono_family_w[0] = 0;
    g_code_family_w[0] = 0;
    (void)os_font_set_family(g_loaded_arimo ? "Arimo" : "Arial");
    const char *mdef = g_loaded_jbmono ? "JetBrains Mono" : "Consolas";
    (void)os_font_set_mono_family(mdef);
    (void)os_font_set_code_family(mdef);
}

static void win_style_release_dw(OS_FontStyle style) {
    if (g_dw_primary[style]) {
        IDWriteFontFace_Release(g_dw_primary[style]);
        g_dw_primary[style] = 0;
    }
    for (i32 fi = 0; fi < WIN_FALLBACK_MAX; ++fi) {
        if (g_dw_fallbacks[style][fi]) {
            IDWriteFontFace_Release(g_dw_fallbacks[style][fi]);
            g_dw_fallbacks[style][fi] = 0;
        }
        g_dw_fb_tried[style][fi] = 0;
    }
    mem_zero(&g_dw_metrics[style], sizeof(g_dw_metrics[style]));
    g_dw_style_tried[style] = 0;
    g_face_metrics[style].ready = 0;
    g_face_metrics[style].kern_count = 0;
    g_face_metrics[style].units_per_em = 0;
}
static void win_bucket_release_handles(WinFontBucket *b) {
    if (b->primary) {
        DeleteObject(b->primary);
        b->primary = 0;
    }
    for (i32 fi = 0; fi < WIN_FALLBACK_MAX; ++fi) {
        if (b->fallbacks[fi]) {
            DeleteObject(b->fallbacks[fi]);
            b->fallbacks[fi] = 0;
        }
    }
    if (b->cjk_fallback) {
        DeleteObject(b->cjk_fallback);
        b->cjk_fallback = 0;
    }
}
static void win_free_bucket(WinFontBucket *b) {
    if (!b) return;
    win_bucket_release_handles(b);
    os_font_atlas_free(&b->atlas);
    os_mem_free(b);
}
static void win_style_clear_buckets(OS_FontStyle style) {
    win_style_release_dw(style);
    for (i32 i = 0; i < WIN_FONT_PX_RANGE; ++i) {
        if (g_font_table[style][i]) {
            win_free_bucket(g_font_table[style][i]);
            g_font_table[style][i] = 0;
        }
    }
}

static void win_reset_all_atlases(void) {
    for (i32 s = 0; s < OS_FONT_COUNT; ++s) {
        for (i32 i = 0; i < WIN_FONT_PX_RANGE; ++i) {
            WinFontBucket *b = g_font_table[s][i];
            if (!b) continue;
            os_font_atlas_reset(&b->atlas);
            if (g_face_metrics[s].ready) os_font_atlas_apply_face_metrics(&b->atlas, &g_face_metrics[s], b->px);
        }
    }
}
OS_FontRenderMode os_font_effective_render_mode(void) {
    return (g_render_mode == OS_FONT_RENDER_AUTO) ? g_screen_info.detected_mode : g_render_mode;
}
void os_font_set_render_mode(OS_FontRenderMode mode) {
    if (mode >= OS_FONT_RENDER_COUNT) mode = OS_FONT_RENDER_AUTO;
    OS_FontRenderMode prev_eff = os_font_effective_render_mode();
    g_render_mode = mode;
    if (os_font_effective_render_mode() != prev_eff) win_reset_all_atlases();
}
OS_FontRenderMode os_font_get_render_mode(void) { return g_render_mode; }
OS_ScreenFontInfo os_font_screen_info(void) { return g_screen_info; }
void os_font_refresh_screen_info(void) {
    OS_FontRenderMode prev_eff = os_font_effective_render_mode();
    g_screen_info = win_detect_screen_info(g_dw_factory);
    if (os_font_effective_render_mode() != prev_eff) win_reset_all_atlases();
}
b32 os_font_set_family(const char *family_name) {
    const char *def_fam = g_loaded_arimo ? "Arimo" : "Arial";
    const char *target = (family_name && family_name[0]) ? family_name : def_fam;
    if (g_font_family_utf8[0] && str_eq_nocase(str_from_cstr(g_font_family_utf8), str_from_cstr(target))) return 1;
    wchar_t wtmp[OS_FONT_NAME_CAP];
    mem_zero(wtmp, sizeof(wtmp));
    win32_utf8_to_wide(target, cstr_len(target), wtmp, OS_FONT_NAME_CAP);
    if (!wtmp[0]) return 0;
    wstr_copy(g_font_family_w, (isize)OS_FONT_NAME_CAP, wtmp);
    cstr_copy_cstr(g_font_family_utf8, (isize)sizeof(g_font_family_utf8), target);
    for (i32 s = 0; s < OS_FONT_COUNT; ++s) {
        if (s != OS_FONT_MONO && s != OS_FONT_CODE) win_style_clear_buckets((OS_FontStyle)s);
    }
    return 1;
}

static int CALLBACK win_family_exists_cb(const LOGFONTW *lf, const TEXTMETRICW *tm, DWORD ft, LPARAM lp) {
    (void)lf;
    (void)tm;
    (void)ft;
    *(b32 *)lp = 1;
    return 0;
}

static b32 win_family_exists_w(const char *u8_name, const wchar_t *wname) {
    if (!wname || !wname[0]) return 0;
    Str s = str_from_cstr(u8_name);
    if ((g_loaded_jbmono && str_eq_nocase(s, STR("JetBrains Mono"))) ||
        (g_loaded_arimo && str_eq_nocase(s, STR("Arimo"))) ||
        (g_loaded_roboto && str_eq_nocase(s, STR("Roboto")))) return 1;
    HDC dc = g_font_dc ? g_font_dc : CreateCompatibleDC(0);
    if (!dc) return 0;
    LOGFONTW lf = {0};
    lf.lfCharSet = DEFAULT_CHARSET;
    wstr_copy(lf.lfFaceName, LF_FACESIZE, wname);
    b32 found = 0;
    EnumFontFamiliesExW(dc, &lf, win_family_exists_cb, (LPARAM)&found, 0);
    if (dc != g_font_dc) DeleteDC(dc);
    return found;
}

static b32 win_set_single_style_family(OS_FontStyle style, wchar_t *fam_w, char *fam_u8,
                                       isize cap, const char *family_name) {
    const char *def_fam = g_loaded_jbmono ? "JetBrains Mono" : "Consolas";
    const char *target = (family_name && family_name[0]) ? family_name : def_fam;
    if (fam_u8[0] && str_eq_nocase(str_from_cstr(fam_u8), str_from_cstr(target))) return 1;
    wchar_t wtmp[OS_FONT_NAME_CAP];
    mem_zero(wtmp, sizeof(wtmp));
    win32_utf8_to_wide(target, cstr_len(target), wtmp, OS_FONT_NAME_CAP);
    if (!wtmp[0]) return 0;
    if (!win_family_exists_w(target, wtmp)) {
        if (fam_u8[0]) return 0;
        if (!str_eq_nocase(str_from_cstr(target), STR("Consolas"))) {
            target = "Consolas";
            win32_utf8_to_wide(target, cstr_len(target), wtmp, OS_FONT_NAME_CAP);
        }
    }
    wstr_copy(fam_w, (isize)OS_FONT_NAME_CAP, wtmp);
    cstr_copy_cstr(fam_u8, cap, target);
    win_style_clear_buckets(style);
    return 1;
}

b32 os_font_set_mono_family(const char *family_name) {
    return win_set_single_style_family(OS_FONT_MONO, g_mono_family_w, g_mono_family_utf8,
                                       (isize)sizeof(g_mono_family_utf8), family_name);
}

b32 os_font_set_code_family(const char *family_name) {
    return win_set_single_style_family(OS_FONT_CODE, g_code_family_w, g_code_family_utf8,
                                       (isize)sizeof(g_code_family_utf8), family_name);
}

typedef struct {
    OS_FontFamily *out;
    isize          count;
    isize          max_count;
} WinEnumFontCtx;

static int CALLBACK win_enum_font_cb(const LOGFONTW *lf, const TEXTMETRICW *tm, DWORD font_type, LPARAM lparam) {
    (void)tm;
    (void)font_type;
    WinEnumFontCtx *ctx = (WinEnumFontCtx *)lparam;
    if (!ctx || ctx->count >= ctx->max_count) return 0;
    if (!lf || !lf->lfFaceName[0] || lf->lfFaceName[0] == L'@') return 1;
    char utf8[OS_FONT_NAME_CAP];
    win32_wide_to_utf8(lf->lfFaceName, -1, utf8, OS_FONT_NAME_CAP);
    if (utf8[0]) {
        os_font_family_push_unique(ctx->out, &ctx->count, ctx->max_count, utf8);
    }
    return ctx->count < ctx->max_count ? 1 : 0;
}

isize os_font_list_families(OS_FontFamily *out_families, isize max_families) {
    if (!out_families || max_families <= 0) return 0;
    WinEnumFontCtx ctx = { out_families, 0, max_families };
    if (g_loaded_jbmono) os_font_family_push_unique(ctx.out, &ctx.count, ctx.max_count, "JetBrains Mono");
    if (g_loaded_arimo)  os_font_family_push_unique(ctx.out, &ctx.count, ctx.max_count, "Arimo");
    if (g_loaded_roboto) os_font_family_push_unique(ctx.out, &ctx.count, ctx.max_count, "Roboto");
    isize pinned = ctx.count;
    HDC dc = CreateCompatibleDC(0);
    if (dc) {
        LOGFONTW lf = {0};
        lf.lfCharSet = DEFAULT_CHARSET;
        EnumFontFamiliesExW(dc, &lf, win_enum_font_cb, (LPARAM)&ctx, 0);
        DeleteDC(dc);
    }
    os_font_family_sort_range(out_families, pinned, ctx.count);
    return ctx.count;
}

void os_font_shutdown(void) {
    for (i32 s = 0; s < OS_FONT_COUNT; ++s) {
        win_style_clear_buckets((OS_FontStyle)s);
    }
    if (g_dw_embedded_cjk) {
        IDWriteFontFace_Release(g_dw_embedded_cjk);
        g_dw_embedded_cjk = 0;
    }
    if (g_dw_interop) {
        IDWriteGdiInterop_Release(g_dw_interop);
        g_dw_interop = 0;
    }
    if (g_dw_factory) {
        IDWriteFactory_Release(g_dw_factory);
        g_dw_factory = 0;
    }
    if (g_dw_dll) {
        FreeLibrary(g_dw_dll);
        g_dw_dll = 0;
    }
    if (g_font_dc) {
        DeleteDC(g_font_dc);
        g_font_dc = 0;
    }
    for (int i = 0; i < g_priv_font_count; ++i) {
        if (g_priv_font_handles[i]) {
            RemoveFontMemResourceEx(g_priv_font_handles[i]);
            g_priv_font_handles[i] = 0;
        }
    }
    g_priv_font_count = 0;
    g_embedded_cjk_loaded = 0;
    g_loaded_arimo = 0;
    g_loaded_roboto = 0;
    g_loaded_jbmono = 0;
    g_font_family_utf8[0] = 0;
    g_mono_family_utf8[0] = 0;
    g_code_family_utf8[0] = 0;
}

static b32 win_style_is_bold(OS_FontStyle s) { return (s == OS_FONT_BOLD || s == OS_FONT_BOLD_ITALIC) ? 1 : 0; }
static b32 win_style_is_italic(OS_FontStyle s) { return (s == OS_FONT_ITALIC || s == OS_FONT_BOLD_ITALIC) ? 1 : 0; }

static HFONT create_font_w(const wchar_t *family, i32 px, b32 bold, b32 italic) {
    LOGFONTW lf = {0};
    lf.lfHeight = -px; // exact character height in pixels
    lf.lfWeight = bold ? FW_BOLD : FW_NORMAL;
    lf.lfItalic = italic ? TRUE : FALSE;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfOutPrecision = OUT_TT_PRECIS;
    lf.lfClipPrecision = CLIP_DEFAULT_PRECIS;
    lf.lfQuality = ANTIALIASED_QUALITY;
    lf.lfPitchAndFamily = DEFAULT_PITCH | FF_DONTCARE;
    wstr_copy(lf.lfFaceName, LF_FACESIZE, family);
    return CreateFontIndirectW(&lf);
}

static void win_ensure_embedded_cjk(void) {
    if (g_embedded_cjk_loaded) return;
    g_embedded_cjk_loaded = 1;
    const u8 *src = g_embedded_cjk_data;
    usize slen = g_embedded_cjk_len;
    u8 *disk = 0;
    if (!src || slen == 0) {
        DWORD dlen = 0;
        disk = win_read_bundled_font(L"DroidSansFallbackFull.ttf.z", &dlen);
        if (disk && dlen > 0) {
            src = disk;
            slen = (usize)dlen;
        }
    }
    if (!src || slen == 0) return;
    const u8 *fp = src;
    usize fl = slen;
    u8 *raw = 0;
    if (zlib_is_header(src, (isize)slen)) {
        ArenaTemp sc = scratch_begin(0, 0);
        isize dec = IDX_NONE;
        for (isize cap = MB(WIN_CJK_INIT_MB); cap <= MB(WIN_FONT_FILE_MAX_MB) && dec <= 0; cap *= 2) {
            raw = (u8 *)os_mem_alloc((usize)cap);
            if (!raw) break;
            dec = zlib_decompress(src, (isize)slen, raw, cap, sc.arena);
            if (dec <= 0) {
                os_mem_free(raw);
                raw = 0;
            }
        }
        scratch_end(sc);
        os_mem_free(disk);
        disk = 0;
        if (!raw || dec <= 0) return;
        fp = raw;
        fl = (usize)dec;
    }
    DWORD installed = 0;
    HANDLE fh = AddFontMemResourceEx((void *)fp, (DWORD)fl, 0, &installed);
    os_mem_free(raw);
    os_mem_free(disk);
    if (!fh || installed == 0 || g_priv_font_count >= WIN_PRIV_FONT_MAX) {
        if (fh) RemoveFontMemResourceEx(fh);
        return;
    }
    g_priv_font_handles[g_priv_font_count++] = fh;
    g_embedded_cjk_ok = 1;
    HFONT hf = create_font_w(L"Droid Sans Fallback", WIN_FACE_REF_PX, 0, 0);
    if (hf) {
        g_dw_embedded_cjk = dw_face_from_hfont(hf);
        DeleteObject(hf);
    }
}

static const wchar_t *win_primary_family_name(OS_FontStyle style) {
    if (style == OS_FONT_MONO) return g_mono_family_w[0] ? g_mono_family_w : (g_loaded_jbmono ? L"JetBrains Mono" : L"Consolas");
    if (style == OS_FONT_CODE) return g_code_family_w[0] ? g_code_family_w : (g_loaded_jbmono ? L"JetBrains Mono" : L"Consolas");
    return g_font_family_w[0] ? g_font_family_w : (g_loaded_arimo ? L"Arimo" : L"Arial");
}

static void dw_populate_face_metrics(OS_FontStyle style) {
    IDWriteFontFace *face = g_dw_primary[style];
    if (!face) return;
    OS_FaceAsciiMetrics *fm = &g_face_metrics[style];
    mem_zero(fm, sizeof(*fm));

    DWRITE_FONT_METRICS dfm = g_dw_metrics[style];
    fm->units_per_em = (i32)dfm.designUnitsPerEm;
    if (fm->units_per_em <= 0) return;

    UINT32 cps[OS_ASCII_GLYPH_CAP];
    UINT16 gids[OS_ASCII_GLYPH_CAP];
    for (i32 i = 0; i < OS_ASCII_GLYPH_CAP; ++i) {
        cps[i]  = (UINT32)(ASCII_SPACE + i);
        gids[i] = 0;
    }
    if (SUCCEEDED(IDWriteFontFace_GetGlyphIndices(face, cps, OS_ASCII_GLYPH_CAP, gids))) {
        for (i32 i = 0; i < OS_ASCII_GLYPH_CAP; ++i) {
            DWRITE_GLYPH_METRICS dgm = {0};
            if (gids[i] != 0 &&
                SUCCEEDED(IDWriteFontFace_GetDesignGlyphMetrics(face, &gids[i], 1, &dgm, FALSE))) {
                fm->adv_funits[i] = (u16)dgm.advanceWidth;
            }
        }
        const void *table_data = 0;
        UINT32 table_size = 0;
        void *table_ctx = 0;
        BOOL exists = FALSE;
        if (style != OS_FONT_MONO && style != OS_FONT_CODE && SUCCEEDED(IDWriteFontFace_TryGetFontTable(
                face, WIN_OPENTYPE_GPOS_TAG, &table_data, &table_size, &table_ctx, &exists)) &&
            exists && table_data && table_size > 0) {
            os_gpos_extract_ascii_kern_pairs(
                (const u8 *)table_data, (isize)table_size, gids,
                fm->kern_left, fm->kern_right, fm->kern_funits,
                OS_FONT_KERN_PAIR_CAP, &fm->kern_count);
            IDWriteFontFace_ReleaseFontTable(face, table_ctx);
        }
    }
    fm->ready = 1;
}

static void dw_ensure_style_faces(OS_FontStyle style) {
    if (g_dw_style_tried[style]) return;
    g_dw_style_tried[style] = 1;
    if (!g_dw_interop || !g_font_dc) return;

    b32 bold = win_style_is_bold(style);
    b32 italic = win_style_is_italic(style);
    HFONT hf = create_font_w(win_primary_family_name(style), WIN_FACE_REF_PX, bold, italic);
    if (hf) {
        g_dw_primary[style] = dw_face_from_hfont(hf);
        DeleteObject(hf);
    }
    if (!g_dw_primary[style]) return;

    IDWriteFontFace_GetMetrics(g_dw_primary[style], &g_dw_metrics[style]);
    dw_populate_face_metrics(style);
}

static IDWriteFontFace *dw_get_fallback(OS_FontStyle style, i32 fi) {
    if (fi < 0 || fi >= WIN_FALLBACK_MAX) return 0;
    if (!g_dw_fb_tried[style][fi]) {
        g_dw_fb_tried[style][fi] = 1;
        HFONT fhf = create_font_w(kWinFallbackFamilies[fi], WIN_FACE_REF_PX,
                                  win_style_is_bold(style), win_style_is_italic(style));
        if (fhf) {
            g_dw_fallbacks[style][fi] = dw_face_from_hfont(fhf);
            DeleteObject(fhf);
        }
    }
    return g_dw_fallbacks[style][fi];
}

static WinFontBucket *win_font_get_bucket(OS_FontStyle style, i32 px) {
    if (!g_font_dc) {
        g_font_dc = CreateCompatibleDC(0);
    }
    if (style >= OS_FONT_COUNT) style = OS_FONT_REGULAR;
    px = i32_clamp(WIN_FONT_PX_MIN, px, WIN_FONT_PX_MAX);
    i32 idx = px - WIN_FONT_PX_MIN;
    WinFontBucket *b = g_font_table[style][idx];
    if (b) return b;

    b = (WinFontBucket *)os_mem_calloc(1, sizeof(WinFontBucket));
    if (!b) return 0;
    b->style = style;
    b->px    = px;
    g_font_table[style][idx] = b;

    dw_ensure_style_faces(style);
    if (g_dw_primary[style]) {
        DWRITE_FONT_METRICS dfm = g_dw_metrics[style];
        f32 scale = (dfm.designUnitsPerEm > 0) ? ((f32)px / (f32)dfm.designUnitsPerEm) : 0.0f;
        i32 asc  = (i32)((f32)dfm.ascent * scale + 0.5f);
        i32 desc = (i32)((f32)dfm.descent * scale + 0.5f);
        i32 lh   = (i32)((f32)(dfm.ascent + dfm.descent + dfm.lineGap) * scale + 0.5f);
        if (asc <= 0) asc = (px * WIN_ASCENT_NUM) / WIN_METRIC_DEN;
        if (desc <= 0) desc = i32_max(2, px / WIN_METRIC_DEN);
        if (lh < asc + desc) lh = asc + desc + 1;
        b->atlas.page.metrics.ascent      = asc;
        b->atlas.page.metrics.descent     = desc;
        b->atlas.page.metrics.line_height = lh;
        os_font_atlas_apply_face_metrics(&b->atlas, &g_face_metrics[style], px);
        return b;
    }

    b->primary = create_font_w(win_primary_family_name(style), px,
                               win_style_is_bold(style), win_style_is_italic(style));
    b->atlas.page.metrics.ascent      = (px * WIN_ASCENT_NUM) / WIN_METRIC_DEN;
    b->atlas.page.metrics.descent     = px / WIN_METRIC_DEN;
    b->atlas.page.metrics.line_height = px + WIN_FALLBACK_LEADING;

    if (g_font_dc && b->primary) {
        HGDIOBJ old = SelectObject(g_font_dc, b->primary);
        TEXTMETRICW tm = {0};
        if (GetTextMetricsW(g_font_dc, &tm)) {
            i32 asc  = (i32)tm.tmAscent;
            i32 desc = (i32)tm.tmDescent;
            i32 lh   = (i32)(tm.tmHeight + tm.tmExternalLeading);
            if (asc <= 0) asc = (px * WIN_ASCENT_NUM) / WIN_METRIC_DEN;
            if (desc <= 0) desc = i32_max(2, px / WIN_METRIC_DEN);
            if (lh < asc + desc) lh = asc + desc + 1;
            b->atlas.page.metrics.ascent      = asc;
            b->atlas.page.metrics.descent     = desc;
            b->atlas.page.metrics.line_height = lh;
        }
        SelectObject(g_font_dc, old);
    }
    return b;
}

static b32 font_has_codepoint(HFONT hf, u32 cp, WORD *out_gid) {
    if (!hf || !g_font_dc || cp > WIN_BMP_CP_MAX) return 0;
    HGDIOBJ old = SelectObject(g_font_dc, hf);
    WCHAR wc = (WCHAR)cp;
    WORD gid = WIN_GID_MISSING;
    b32 ok = (GetGlyphIndicesW(g_font_dc, &wc, 1, &gid, GGI_MARK_NONEXISTING_GLYPHS) == 1 && gid != WIN_GID_MISSING);
    SelectObject(g_font_dc, old);
    if (ok) {
        *out_gid = gid;
        return 1;
    }
    return 0;
}

OS_FontMetrics os_font_metrics(OS_FontStyle style, i32 px) {
    WinFontBucket *b = win_font_get_bucket(style, px);
    if (!b) {
        OS_FontMetrics m = { (px * WIN_ASCENT_NUM) / WIN_METRIC_DEN, px / WIN_METRIC_DEN, px + WIN_FALLBACK_LEADING };
        return m;
    }
    return b->atlas.page.metrics;
}

static b32 dw_rasterize_glyph(WinFontBucket *b, u32 cp, i32 phase, OS_GlyphSlot *s) {
    IDWriteFontFace *primary = g_dw_primary[b->style];
    if (!g_dw_factory || !primary) return 0;

    IDWriteFontFace *face = primary;
    UINT32 ucp = (UINT32)cp;
    UINT16 gid = 0;
    if (FAILED(IDWriteFontFace_GetGlyphIndices(face, &ucp, 1, &gid)) || gid == 0) {
        for (i32 fi = 0; fi < WIN_FALLBACK_MAX; ++fi) {
            IDWriteFontFace *fb = dw_get_fallback(b->style, fi);
            if (!fb) continue;
            UINT16 fgid = 0;
            if (SUCCEEDED(IDWriteFontFace_GetGlyphIndices(fb, &ucp, 1, &fgid)) && fgid != 0) {
                face = fb;
                gid = fgid;
                break;
            }
        }
        if (gid == 0) {
            win_ensure_embedded_cjk();
            if (g_dw_embedded_cjk) {
                UINT16 fgid = 0;
                if (SUCCEEDED(IDWriteFontFace_GetGlyphIndices(g_dw_embedded_cjk, &ucp, 1, &fgid)) && fgid != 0) {
                    face = g_dw_embedded_cjk;
                    gid = fgid;
                }
            }
        }
        if (gid == 0 && cp != '?') {
            UINT32 qcp = '?';
            IDWriteFontFace_GetGlyphIndices(primary, &qcp, 1, &gid);
            face = primary;
        }
    }

    DWRITE_FONT_METRICS dfm = {0};
    IDWriteFontFace_GetMetrics(face, &dfm);
    DWRITE_GLYPH_METRICS dgm = {0};
    f32 adv_f = (f32)(b->px / 2);
    if (dfm.designUnitsPerEm > 0 && SUCCEEDED(IDWriteFontFace_GetDesignGlyphMetrics(face, &gid, 1, &dgm, FALSE))) {
        adv_f = (f32)dgm.advanceWidth * (f32)b->px / (f32)dfm.designUnitsPerEm;
    }
    i32 adv_26_6 = (i32)(adv_f * (f32)OS_FONT_ADV_UNIT + 0.5f);
    if (adv_26_6 < 1) adv_26_6 = 1;
    i32 adv = (adv_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
    if (adv < 1) adv = 1;
    s->adv_26_6 = (i16)adv_26_6;
    s->advance  = (i16)adv;

    DWRITE_GLYPH_OFFSET off = { 0.0f, 0.0f };
    DWRITE_GLYPH_RUN run = {0};
    run.fontFace = face;
    run.fontEmSize = (FLOAT)b->px;
    run.glyphCount = 1;
    run.glyphIndices = &gid;
    run.glyphAdvances = &adv_f;
    run.glyphOffsets = &off;

    static const FLOAT kSubpxPhaseStep = 0.25f;
    FLOAT origin_x = (FLOAT)(phase & OS_FONT_PHASE_MASK) * kSubpxPhaseStep;
    IDWriteGlyphRunAnalysis *gra = 0;
    if (FAILED(IDWriteFactory_CreateGlyphRunAnalysis(
            g_dw_factory, &run, 1.0f, 0,
            DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC, DWRITE_MEASURING_MODE_NATURAL,
            origin_x, 0.0f, &gra)) || !gra) {
        return 1;
    }

    RECT r = {0};
    if (SUCCEEDED(IDWriteGlyphRunAnalysis_GetAlphaTextureBounds(gra, DWRITE_TEXTURE_CLEARTYPE_3x1, &r))) {
        i32 bw = (i32)(r.right - r.left);
        i32 bh = (i32)(r.bottom - r.top);
        if (bw > 0 && bh > 0 && bw <= WIN_GLYPH_DIM_MAX && bh <= WIN_GLYPH_DIM_MAX) {
            u32 px_cnt = (u32)(bw * bh);
            u32 raw_sz = px_cnt * WIN_DW_SUBPX_CH;
            OS_FontRenderMode eff = os_font_effective_render_mode();
            b32 use_subpx = (eff == OS_FONT_RENDER_RGB || eff == OS_FONT_RENDER_BGR);
            if (use_subpx) {
                u8 *dst = os_font_atlas_alloc_glyph(&b->atlas, raw_sz);
                if (dst && SUCCEEDED(IDWriteGlyphRunAnalysis_CreateAlphaTexture(
                        gra, DWRITE_TEXTURE_CLEARTYPE_3x1, &r, dst, raw_sz))) {
                    s->alpha  = dst;
                    s->w      = (i16)bw;
                    s->h      = (i16)bh;
                    s->left   = (i16)r.left;
                    s->top    = (i16)(-r.top);
                    s->format = (eff == OS_FONT_RENDER_BGR) ? OS_GLYPH_SUBPX_BGR : OS_GLYPH_SUBPX_RGB;
                }
            } else {
                u8 stack_buf[WIN_DW_SCRATCH_SZ];
                u8 *tmp = (raw_sz <= (u32)sizeof(stack_buf)) ? stack_buf : (u8 *)os_mem_alloc(raw_sz);
                if (tmp) {
                    if (SUCCEEDED(IDWriteGlyphRunAnalysis_CreateAlphaTexture(
                            gra, DWRITE_TEXTURE_CLEARTYPE_3x1, &r, tmp, raw_sz))) {
                        u8 *dst = os_font_atlas_alloc_glyph(&b->atlas, px_cnt);
                        if (dst) {
                            for (u32 i = 0; i < px_cnt; ++i) {
                                u32 base = i * WIN_DW_SUBPX_CH;
                                u32 sum = (u32)tmp[base] + (u32)tmp[base + 1u] + (u32)tmp[base + 2u];
                                dst[i] = (u8)((sum + 1u) / WIN_DW_SUBPX_CH);
                            }
                            s->alpha  = dst;
                            s->w      = (i16)bw;
                            s->h      = (i16)bh;
                            s->left   = (i16)r.left;
                            s->top    = (i16)(-r.top);
                            s->format = OS_GLYPH_GRAY;
                        }
                    }
                    if (tmp != stack_buf) os_mem_free(tmp);
                }
            }
        }
    }
    IDWriteGlyphRunAnalysis_Release(gra);
    return 1;
}

static void win_rasterize_glyph(WinFontBucket *b, u32 cp, i32 phase, OS_GlyphSlot *s) {
    s->codepoint = cp;
    s->phase     = (u8)(phase & OS_FONT_PHASE_MASK);
    s->valid     = 1;
    s->alpha     = 0;
    s->w         = 0;
    s->h         = 0;
    s->left      = 0;
    s->top       = 0;
    s->advance   = (i16)(b->px / 2);
    s->adv_26_6  = (i16)((b->px / 2) << OS_FONT_ADV_SHIFT);
    s->format    = OS_GLYPH_GRAY;

    if (dw_rasterize_glyph(b, cp, phase, s)) {
        return;
    }

    if (g_font_dc && b->primary) {
        HFONT chosen = b->primary;
        WORD gid = 0;
        b32 found = font_has_codepoint(b->primary, cp, &gid);
        if (!found) {
            b32 bold = win_style_is_bold(b->style);
            b32 italic = win_style_is_italic(b->style);
            for (i32 fi = 0; fi < WIN_FALLBACK_MAX; ++fi) {
                if (!b->fb_tried[fi]) {
                    b->fb_tried[fi] = 1;
                    b->fallbacks[fi] = create_font_w(kWinFallbackFamilies[fi], b->px, bold, italic);
                }
                if (font_has_codepoint(b->fallbacks[fi], cp, &gid)) {
                    chosen = b->fallbacks[fi];
                    found = 1;
                    break;
                }
            }
        }
        if (!found) {
            win_ensure_embedded_cjk();
            if (!b->cjk_fallback && g_embedded_cjk_ok) {
                b->cjk_fallback = create_font_w(L"Droid Sans Fallback", b->px, 0, 0);
            }
            if (b->cjk_fallback && font_has_codepoint(b->cjk_fallback, cp, &gid)) {
                chosen = b->cjk_fallback;
                found = 1;
            }
        }
        if (!found) {
            chosen = b->primary;
            font_has_codepoint(b->primary, '?', &gid);
        }

        HGDIOBJ old = SelectObject(g_font_dc, chosen);
        MAT2 mat = {0};
        mat.eM11.value = 1;
        mat.eM22.value = 1;
        GLYPHMETRICS gm = {0};
        DWORD sz = GetGlyphOutlineW(g_font_dc, gid, GGO_GRAY8_BITMAP | GGO_GLYPH_INDEX,
                                    &gm, 0, 0, &mat);
        if (sz != GDI_ERROR) {
            i32 adv = (i32)gm.gmCellIncX;
            if (adv <= 0 && gm.gmBlackBoxX > 0) adv = (i32)gm.gmBlackBoxX + 1;
            s->advance  = (i16)adv;
            s->adv_26_6 = (i16)(adv << OS_FONT_ADV_SHIFT);
            s->left     = (i16)gm.gmptGlyphOrigin.x;
            s->top      = (i16)gm.gmptGlyphOrigin.y;
            i32 bw = (i32)gm.gmBlackBoxX;
            i32 bh = (i32)gm.gmBlackBoxY;
            if (sz > 0 && bw > 0 && bh > 0 && bw <= WIN_GLYPH_DIM_MAX && bh <= WIN_GLYPH_DIM_MAX) {
                u32 need = (u32)(bw * bh);
                u8 *tmp = (u8 *)os_mem_alloc(sz);
                if (tmp) {
                    if (GetGlyphOutlineW(g_font_dc, gid, GGO_GRAY8_BITMAP | GGO_GLYPH_INDEX,
                                         &gm, sz, tmp, &mat) != GDI_ERROR) {
                        i32 stride = (bw + WIN_STRIDE_ALIGN) & ~WIN_STRIDE_ALIGN;
                        if ((u64)bh * (u64)stride <= (u64)sz) {
                            u8 *dst = os_font_atlas_alloc_glyph(&b->atlas, need);
                            if (dst) {
                                for (i32 r = 0; r < bh; ++r) {
                                    const u8 *src = tmp + (usize)r * (usize)stride;
                                    for (i32 c = 0; c < bw; ++c) {
                                        /* GGO_GRAY8_BITMAP outputs 0..64 -> scale linearly to 0..255 */
                                        u32 v = src[c];
                                        dst[r * bw + c] = (v >= WIN_GRAY8_MAX)
                                            ? RGBA_MAX
                                            : (u8)((v * RGBA_MAX + WIN_GRAY8_HALF) / WIN_GRAY8_MAX);
                                    }
                                }
                                s->alpha  = dst;
                                s->w      = (i16)bw;
                                s->h      = (i16)bh;
                                s->format = OS_GLYPH_GRAY;
                            }
                        }
                    }
                    os_mem_free(tmp);
                }
            }
        } else {
            /* Whitespace / empty glyph: query advance via GetCharABCWidthsI */
            ABC abc = {0};
            if (GetCharABCWidthsI(g_font_dc, gid, 1, 0, &abc)) {
                i32 adv = i32_max(1, abc.abcA + (i32)abc.abcB + abc.abcC);
                s->advance  = (i16)adv;
                s->adv_26_6 = (i16)(adv << OS_FONT_ADV_SHIFT);
            }
        }
        SelectObject(g_font_dc, old);
    }
}

OS_Glyph os_font_glyph_subpx(OS_FontStyle style, i32 px, u32 cp, i32 phase) {
    WinFontBucket *b = win_font_get_bucket(style, px);
    if (!b) {
        OS_Glyph fallback = { 0, 0, 0, 0, 0, px / 2, (px / 2) << OS_FONT_ADV_SHIFT, OS_GLYPH_GRAY };
        return fallback;
    }
    u8 ph = (u8)(phase & OS_FONT_PHASE_MASK);
    if (cp >= ASCII_SPACE && cp <= OS_FONT_ASCII_LAST) {
        u32 idx = cp - ASCII_SPACE;
        if (b->atlas.page.ascii_subpx_ready[ph][idx]) {
            return b->atlas.page.ascii_subpx[ph][idx];
        }
        OS_GlyphSlot slot = {0};
        win_rasterize_glyph(b, cp, (i32)ph, &slot);
        OS_Glyph g = os_font_slot_to_glyph(&slot);
        os_font_atlas_store_ascii_glyph(&b->atlas, cp, ph, g);
        return g;
    }
    b32 hit = 0;
    OS_GlyphSlot *s = os_font_atlas_lookup(&b->atlas, cp, ph, &hit);
    if (!s) {
        OS_Glyph fallback = { 0, 0, 0, 0, 0, px / 2, (px / 2) << OS_FONT_ADV_SHIFT, OS_GLYPH_GRAY };
        return fallback;
    }
    if (!hit) win_rasterize_glyph(b, cp, (i32)ph, s);
    return os_font_slot_to_glyph(s);
}

OS_Glyph os_font_glyph(OS_FontStyle style, i32 px, u32 cp) { return os_font_glyph_subpx(style, px, cp, 0); }

static void win_ensure_kern_table(WinFontBucket *b) {
    if (!b || b->atlas.kern_ready) return;
    if (g_face_metrics[b->style].ready) {
        os_font_atlas_apply_face_metrics(&b->atlas, &g_face_metrics[b->style], b->px);
        return;
    }
    b->atlas.kern_ready = 1;
    mem_zero(b->atlas.page.ascii_kern_26_6, sizeof(b->atlas.page.ascii_kern_26_6));

    if (g_font_dc && b->primary) {
        HGDIOBJ old = SelectObject(g_font_dc, b->primary);
        DWORD n_pairs = GetKerningPairsW(g_font_dc, 0, 0);
        if (n_pairs > 0) {
            KERNINGPAIR *pairs = (KERNINGPAIR *)os_mem_alloc((usize)n_pairs * sizeof(KERNINGPAIR));
            if (pairs) {
                DWORD got = GetKerningPairsW(g_font_dc, n_pairs, pairs);
                for (DWORD i = 0; i < got; ++i) {
                    u32 c1 = (u32)pairs[i].wFirst;
                    u32 c2 = (u32)pairs[i].wSecond;
                    if (c1 >= ASCII_SPACE && c1 <= OS_FONT_ASCII_LAST &&
                        c2 >= ASCII_SPACE && c2 <= OS_FONT_ASCII_LAST) {
                        b->atlas.page.ascii_kern_26_6[c1 - ASCII_SPACE][c2 - ASCII_SPACE] =
                            (i16)(pairs[i].iKernAmount << OS_FONT_ADV_SHIFT);
                    }
                }
                os_mem_free(pairs);
            }
        }
        SelectObject(g_font_dc, old);
    }
}

i32 os_font_kerning_26_6(OS_FontStyle style, i32 px, u32 prev_cp, u32 next_cp) {
    if (prev_cp < ASCII_SPACE || prev_cp > OS_FONT_ASCII_LAST ||
        next_cp < ASCII_SPACE || next_cp > OS_FONT_ASCII_LAST) return 0;
    WinFontBucket *b = win_font_get_bucket(style, px);
    if (!b) return 0;
    win_ensure_kern_table(b);
    return (i32)b->atlas.page.ascii_kern_26_6[prev_cp - ASCII_SPACE][next_cp - ASCII_SPACE];
}

const OS_FontPage *os_font_page(OS_FontStyle style, i32 px) {
    WinFontBucket *b = win_font_get_bucket(style, px);
    return b ? &b->atlas.page : 0;
}
b32 os_font_prewarm_step(OS_FontStyle style, i32 px, i32 max_glyphs) {
    WinFontBucket *b = win_font_get_bucket(style, px);
    return b ? os_font_atlas_prewarm_step(&b->atlas, style, px, max_glyphs) : 0;
}
isize os_font_atlas_stats(OS_FontAtlasStat *out, isize cap) {
    isize count = 0;
    for (u32 s = 0; s < OS_FONT_COUNT; ++s) {
        for (i32 i = 0; i < WIN_FONT_PX_RANGE; ++i) {
            WinFontBucket *b = g_font_table[s][i];
            if (!b) continue;
            if (out && count < cap) {
                u64 bcap = 0, bused = 0;
                os_font_atlas_mem_stats(&b->atlas, (u64)sizeof(*b), &bcap, &bused);
                out[count] = (OS_FontAtlasStat){ b->style, b->px, bcap, bused };
            }
            count++;
        }
    }
    return count;
}
b32 os_font_is_ready(void) { return (g_font_dc != 0) ? 1 : 0; }
i32 os_text_width(OS_FontStyle style, i32 px, Str text) { return os_font_atlas_text_width(style, px, text); }
