/*
 * Linux High-Quality FreeType2 + Fontconfig Font Engine (Pure C11, 100% dlopen).
 */

#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include "platform/os_linux_internal.h"
#include "platform/os_font_atlas.h"
#include "platform/os_font_gpos.h"
#include "platform/os_linux_screen.h"
#include "base/base_dl.h"
#include "base/base_prof.h"
#include "base/base_inflate.h"

#include <pthread.h>
#include <ft2build.h>
#include FT_FREETYPE_H

static struct {
    void *lib;
    b32   ok;
    FT_Error (*init_freetype)(FT_Library *);
    FT_Error (*done_freetype)(FT_Library);
    FT_Error (*new_face)(FT_Library, const char *, FT_Long, FT_Face *);
    FT_Error (*new_memory_face)(FT_Library, const FT_Byte *, FT_Long, FT_Long, FT_Face *);
    FT_Error (*done_face)(FT_Face);
    FT_Error (*set_pixel_sizes)(FT_Face, FT_UInt, FT_UInt);
    FT_UInt  (*get_char_index)(FT_Face, FT_ULong);
    FT_Error (*load_glyph)(FT_Face, FT_UInt, FT_Int32);
    void     (*set_transform)(FT_Face, FT_Matrix *, FT_Vector *);
    FT_Error (*get_kerning)(FT_Face, FT_UInt, FT_UInt, FT_UInt, FT_Vector *);
    FT_Error (*load_sfnt_table)(FT_Face, FT_ULong, FT_Long, FT_Byte *, FT_ULong *);
    FT_Error (*set_lcd_filter)(FT_Library, int);
} g_ft;

typedef struct {
    int    nfont;
    int    sfont;
    void **fonts;
} LinuxFcFontSet;

static struct {
    void *lib;
    b32   ok;
    int   (*init)(void);
    void *(*pattern_create)(void);
    void  (*pattern_destroy)(void *);
    int   (*pattern_add_string)(void *, const char *, const unsigned char *);
    int   (*pattern_add_int)(void *, const char *, int);
    int   (*config_substitute)(void *, void *, int);
    void  (*default_substitute)(void *);
    void *(*font_match)(void *, void *, int *);
    int   (*pattern_get_string)(const void *, const char *, int, unsigned char **);
    int   (*pattern_get_int)(const void *, const char *, int, int *);
    void *(*object_set_create)(void);
    int   (*object_set_add)(void *, const char *);
    void  (*object_set_destroy)(void *);
    LinuxFcFontSet *(*font_list)(void *, void *, void *);
    void  (*font_set_destroy)(LinuxFcFontSet *);
    void *(*config_reference)(void *);
    void  (*config_destroy)(void *);
} g_fc;

enum {
    FT_FALLBACK_MAX = 18, FONT_PATH_CAP = 512, FONT_CANDIDATE_MAX = 3,
    FONT_PX_MIN = 8, FONT_PX_MAX = 72, FONT_PX_RANGE = FONT_PX_MAX - FONT_PX_MIN + 1,
    FT_FIXED_HALF = 32, FT_FIXED_SHIFT = 6, FONT_ASC_NUM = 4, FONT_ASC_DEN = 5,
    FONT_FALLBACK_LH_ADD = 3, GLYPH_MAX_DIM = 512,
    FC_WEIGHT_REGULAR_V = 80, FC_WEIGHT_BOLD_V = 200, FC_SLANT_ROMAN_V = 0, FC_SLANT_ITALIC_V = 100,
    FT_LCD_FILTER_DEF = 1, FT_LIN_ADV_HALF = 512, FT_LIN_ADV_SHIFT = 10,
    FT_CJK_INIT_MB = 8, FT_CJK_MAX_MB = 16, FT_OBLIQUE_ONE = 0x10000L, FT_OBLIQUE_SHEAR = 0x0366AL,
};

typedef struct {
    OS_FontStyle style;
    i32          px;
    OS_FontAtlas atlas;
} FontSizeBucket;

static FT_Library          g_ft_lib = 0;
static FT_Face             g_ft_faces[OS_FONT_COUNT] = {0};
static b32                 g_face_synth_oblique[OS_FONT_COUNT] = {0};
static OS_FaceAsciiMetrics g_face_metrics[OS_FONT_COUNT] = {0};
static u16                 g_face_ascii_gids[OS_FONT_COUNT][OS_ASCII_GLYPH_CAP] = {0};
static FT_Face             g_ft_fallbacks[FT_FALLBACK_MAX] = {0};
static i32                 g_ft_fallback_count = 0;
static i32                 g_ft_fallback_probed = 0;
static b32                 g_fc_tried = 0;
static pthread_mutex_t     g_fc_mu = PTHREAD_MUTEX_INITIALIZER;
static FontSizeBucket     *g_font_table[OS_FONT_COUNT][FONT_PX_RANGE] = {0};
static char                g_exe_dir[FONT_PATH_CAP] = {0};
static char                g_reg_path[FONT_PATH_CAP] = {0};
static char                g_bold_path[FONT_PATH_CAP] = {0};
static char                g_cur_family[OS_FONT_NAME_CAP] = {0};
static char                g_cur_mono_family[OS_FONT_NAME_CAP] = {0};
static char                g_cur_code_family[OS_FONT_NAME_CAP] = {0};
static OS_FontRenderMode   g_render_mode = OS_FONT_RENDER_AUTO;
static OS_ScreenFontInfo   g_screen_info = { OS_FONT_RENDER_RGB, OS_SCREEN_REASON_DEFAULT, 0, 0, 0 };
static const u8           *g_embedded_cjk_data = 0;
static usize               g_embedded_cjk_len = 0;
static u8                 *g_ft_embedded_cjk_buf = 0;
static FT_Face             g_ft_embedded_cjk = 0;
static b32                 g_ft_embedded_cjk_tried = 0;

void os_font_set_embedded_cjk(const u8 *data, usize len) {
    g_embedded_cjk_data = data;
    g_embedded_cjk_len = len;
}

static i32 ft_build_bundled_paths(const char *filename, char out[FONT_CANDIDATE_MAX][FONT_PATH_CAP]) {
    i32 nc = 0;
    cstr_fmt(out[nc++], FONT_PATH_CAP, "assets/fonts/%s", filename);
    if (g_exe_dir[0]) {
        cstr_fmt(out[nc++], FONT_PATH_CAP, "%s/../assets/fonts/%s", g_exe_dir, filename);
        cstr_fmt(out[nc++], FONT_PATH_CAP, "%s/assets/fonts/%s", g_exe_dir, filename);
    }
    return nc;
}

static FT_Face ft_ensure_embedded_cjk(void) {
    if (g_ft_embedded_cjk_tried) return g_ft_embedded_cjk;
    g_ft_embedded_cjk_tried = 1;
    if (!g_ft.ok || !g_ft_lib || !g_ft.new_memory_face) return 0;
    const u8 *src_ptr = g_embedded_cjk_data;
    usize src_len = g_embedded_cjk_len;
    u8 *disk_buf = 0;
    if (!src_ptr || src_len == 0) {
        char cands[FONT_CANDIDATE_MAX][FONT_PATH_CAP];
        i32 nc = ft_build_bundled_paths("DroidSansFallbackFull.ttf.z", cands);
        for (i32 ci = 0; ci < nc && !disk_buf; ++ci) {
            isize dlen = 0;
            if (os_fs_read_file(cands[ci], MB(FT_CJK_MAX_MB), &disk_buf, &dlen) && disk_buf && dlen > 0) {
                src_ptr = disk_buf;
                src_len = (usize)dlen;
            }
        }
    }
    if (!src_ptr || src_len == 0) return 0;
    const u8 *font_ptr = src_ptr;
    usize font_len = src_len;
    if (zlib_is_header(src_ptr, (isize)src_len)) {
        ArenaTemp sc = scratch_begin(0, 0);
        u8 *raw = 0;
        isize dec = IDX_NONE;
        for (isize cap = MB(FT_CJK_INIT_MB); cap <= MB(FT_CJK_MAX_MB) && dec <= 0; cap *= 2) {
            raw = (u8 *)os_mem_alloc((usize)cap);
            if (!raw) break;
            dec = zlib_decompress(src_ptr, (isize)src_len, raw, cap, sc.arena);
            if (dec <= 0) {
                os_mem_free(raw);
                raw = 0;
            }
        }
        scratch_end(sc);
        os_mem_free(disk_buf);
        disk_buf = 0;
        if (!raw || dec <= 0) return 0;
        u8 *shrunk = (u8 *)os_mem_realloc(raw, (usize)dec);
        if (shrunk) raw = shrunk;
        g_ft_embedded_cjk_buf = raw;
        font_ptr = raw;
        font_len = (usize)dec;
    } else if (disk_buf) {
        g_ft_embedded_cjk_buf = disk_buf;
    }
    if (g_ft.new_memory_face(g_ft_lib, (const FT_Byte *)font_ptr,
                             (FT_Long)font_len, 0, &g_ft_embedded_cjk) != 0) {
        g_ft_embedded_cjk = 0;
        os_mem_free(g_ft_embedded_cjk_buf);
        g_ft_embedded_cjk_buf = 0;
    }
    return g_ft_embedded_cjk;
}

static b32 fc_ensure_loaded(void) {
    if (__atomic_load_n(&g_fc_tried, __ATOMIC_ACQUIRE)) return g_fc.ok;
    pthread_mutex_lock(&g_fc_mu);
    if (!g_fc_tried) {
        static const char *const kFcNames[] = { "libfontconfig.so.1" };
        g_fc.lib = dl_open_any(kFcNames, countof(kFcNames));
        if (g_fc.lib) {
            const DlSym kFcSyms[] = {
                DL_REQ_ENTRY(g_fc.init,               "FcInit"),
                DL_REQ_ENTRY(g_fc.pattern_create,     "FcPatternCreate"),
                DL_REQ_ENTRY(g_fc.pattern_destroy,    "FcPatternDestroy"),
                DL_REQ_ENTRY(g_fc.pattern_add_string, "FcPatternAddString"),
                DL_REQ_ENTRY(g_fc.pattern_add_int,    "FcPatternAddInteger"),
                DL_REQ_ENTRY(g_fc.config_substitute,  "FcConfigSubstitute"),
                DL_REQ_ENTRY(g_fc.default_substitute, "FcDefaultSubstitute"),
                DL_REQ_ENTRY(g_fc.font_match,         "FcFontMatch"),
                DL_REQ_ENTRY(g_fc.pattern_get_string, "FcPatternGetString"),
                DL_OPT_ENTRY(g_fc.pattern_get_int,    "FcPatternGetInteger"),
                DL_REQ_ENTRY(g_fc.object_set_create,  "FcObjectSetCreate"),
                DL_REQ_ENTRY(g_fc.object_set_add,     "FcObjectSetAdd"),
                DL_REQ_ENTRY(g_fc.object_set_destroy, "FcObjectSetDestroy"),
                DL_REQ_ENTRY(g_fc.font_list,          "FcFontList"),
                DL_REQ_ENTRY(g_fc.font_set_destroy,   "FcFontSetDestroy"),
                DL_OPT_ENTRY(g_fc.config_reference,   "FcConfigReference"),
                DL_OPT_ENTRY(g_fc.config_destroy,     "FcConfigDestroy"),
            };
            if (dl_load_syms(g_fc.lib, kFcSyms, countof(kFcSyms))) {
                g_fc.init();
                g_fc.ok = 1;
            } else {
                dlclose(g_fc.lib);
                g_fc.lib = 0;
            }
        }
        __atomic_store_n(&g_fc_tried, 1, __ATOMIC_RELEASE);
    }
    b32 ok = g_fc.ok;
    pthread_mutex_unlock(&g_fc_mu);
    return ok;
}

static b32 fc_acquire_config(void **out_cfg, b32 *out_locked) {
    *out_cfg = 0;
    *out_locked = 0;
    if (!fc_ensure_loaded()) return 0;
    if (g_fc.config_reference && g_fc.config_destroy) {
        *out_cfg = g_fc.config_reference(0);
        return 1;
    }
    pthread_mutex_lock(&g_fc_mu);
    *out_locked = 1;
    return 1;
}

static void fc_release_config(void *cfg, b32 locked) {
    if (cfg && g_fc.config_destroy) g_fc.config_destroy(cfg);
    if (locked) pthread_mutex_unlock(&g_fc_mu);
}

static b32 fc_find_font_style(const char *family, i32 weight, i32 slant,
                              char *out_path, isize out_cap) {
    void *cfg = 0;
    b32 locked = 0;
    if (!fc_acquire_config(&cfg, &locked)) return 0;
    void *pat = g_fc.pattern_create();
    if (!pat) {
        fc_release_config(cfg, locked);
        return 0;
    }
    g_fc.pattern_add_string(pat, "family", (const unsigned char *)family);
    if (weight > 0) g_fc.pattern_add_int(pat, "weight", (int)weight);
    if (slant > 0)  g_fc.pattern_add_int(pat, "slant", (int)slant);
    g_fc.config_substitute(cfg, pat, 0);
    g_fc.default_substitute(pat);
    int res = 0;
    void *match = g_fc.font_match(cfg, pat, &res);
    g_fc.pattern_destroy(pat);
    b32 found = 0;
    if (match) {
        unsigned char *file = 0;
        if (g_fc.pattern_get_string(match, "file", 0, &file) == 0 && file && file[0]) {
            cstr_fmt(out_path, out_cap, "%s", (const char *)file);
            found = 1;
        }
        g_fc.pattern_destroy(match);
    }
    fc_release_config(cfg, locked);
    return found;
}

static b32 fc_find_font(const char *family, char *out_path, isize out_cap) {
    return fc_find_font_style(family, 0, FC_SLANT_ROMAN_V, out_path, out_cap);
}

static b32 ft_open_bundled_face(const char *filename, FT_Face *out_face,
                                char *out_path, isize path_cap) {
    if (!g_ft.ok || !g_ft_lib || !filename || !filename[0] || !out_face) return 0;
    char cands[FONT_CANDIDATE_MAX][FONT_PATH_CAP];
    i32 nc = ft_build_bundled_paths(filename, cands);
    for (i32 ci = 0; ci < nc; ++ci) {
        if (g_ft.new_face(g_ft_lib, cands[ci], 0, out_face) == 0) {
            if (out_path && path_cap > 0) cstr_copy_cstr(out_path, path_cap, cands[ci]);
            return 1;
        }
    }
    return 0;
}

static b32 ft_open_fc_face(const char *family, i32 weight, i32 slant, FT_Face *out_face,
                           char *out_path, isize path_cap) {
    if (!g_ft.ok || !g_ft_lib || !family || !family[0] || !out_face) return 0;
    char fp[FONT_PATH_CAP];
    if (fc_find_font_style(family, weight, slant, fp, (isize)sizeof(fp))) {
        if (g_ft.new_face(g_ft_lib, fp, 0, out_face) == 0) {
            if (out_path && path_cap > 0) cstr_copy_cstr(out_path, path_cap, fp);
            return 1;
        }
    }
    return 0;
}

static b32 font_probe_next_fallback(void) {
    static const char *const kFbFamilies[] = {
        "DejaVu Sans", "Noto Sans Symbols2", "Noto Sans Symbols",
        "Symbola", "Noto Sans CJK JP", "Noto Sans CJK SC",
        "Noto Sans CJK TC", "Noto Sans CJK KR", "Noto Serif CJK JP",
        "WenQuanYi Micro Hei", "WenQuanYi Zen Hei", "Droid Sans Fallback",
        "Source Han Sans", "VL Gothic", "IPAGothic",
        "UnDotum", "Liberation Sans", "FreeSans",
    };
    if (g_ft_fallback_probed >= (i32)countof(kFbFamilies) || g_ft_fallback_count >= FT_FALLBACK_MAX) return 0;
    if (!g_ft.ok || !g_ft_lib || !fc_ensure_loaded()) {
        g_ft_fallback_probed = (i32)countof(kFbFamilies);
        return 0;
    }
    static u64 s_fb_hashes[FT_FALLBACK_MAX];
    PROF_BEGIN("ft_load_fallback_one");
    const char *fam = kFbFamilies[g_ft_fallback_probed++];
    char fp[FONT_PATH_CAP];
    FT_Face face = 0;
    if (fc_find_font(fam, fp, (isize)sizeof(fp))) {
        u64 h = hash64_str(str_from_cstr(fp));
        b32 dup = 0;
        for (i32 i = 0; i < g_ft_fallback_count; ++i) {
            if (s_fb_hashes[i] == h) {
                dup = 1;
                break;
            }
        }
        if (!dup && g_ft.new_face(g_ft_lib, fp, 0, &face) == 0) {
            s_fb_hashes[g_ft_fallback_count] = h;
            g_ft_fallbacks[g_ft_fallback_count++] = face;
        }
    }
    PROF_END();
    return 1;
}

static OS_OsSubpxPref fc_query_subpx_pref(void) {
    void *cfg = 0;
    b32 locked = 0;
    if (!fc_acquire_config(&cfg, &locked)) return OS_SUBPX_PREF_UNKNOWN;
    if (!g_fc.pattern_get_int) {
        fc_release_config(cfg, locked);
        return OS_SUBPX_PREF_UNKNOWN;
    }
    void *pat = g_fc.pattern_create();
    if (!pat) {
        fc_release_config(cfg, locked);
        return OS_SUBPX_PREF_UNKNOWN;
    }
    g_fc.config_substitute(cfg, pat, 0);
    g_fc.default_substitute(pat);
    int rgba = 0;
    OS_OsSubpxPref pref = OS_SUBPX_PREF_UNKNOWN;
    if (g_fc.pattern_get_int(pat, "rgba", 0, &rgba) == 0) {
        switch (rgba) {
        case LIN_FC_SUBPX_RGB:  pref = OS_SUBPX_PREF_RGB;      break;
        case LIN_FC_SUBPX_BGR:  pref = OS_SUBPX_PREF_BGR;      break;
        case LIN_FC_SUBPX_VRGB:
        case LIN_FC_SUBPX_VBGR: pref = OS_SUBPX_PREF_VERTICAL; break;
        case LIN_FC_SUBPX_NONE: pref = OS_SUBPX_PREF_NONE;     break;
        default:                pref = OS_SUBPX_PREF_UNKNOWN;  break;
        }
    }
    g_fc.pattern_destroy(pat);
    fc_release_config(cfg, locked);
    return pref;
}

static void font_free_style_buckets(OS_FontStyle style) {
    for (i32 i = 0; i < FONT_PX_RANGE; ++i) {
        FontSizeBucket *b = g_font_table[style][i];
        if (b) {
            os_font_atlas_free(&b->atlas);
            os_mem_free(b);
            g_font_table[style][i] = 0;
        }
    }
}

static void font_invalidate_all_buckets(void) {
    for (u32 s = 0; s < OS_FONT_COUNT; ++s) font_free_style_buckets(s);
}

static void font_ensure_face_metrics(OS_FontStyle style) {
    if (style >= OS_FONT_COUNT) return;
    OS_FaceAsciiMetrics *fm = &g_face_metrics[style];
    if (fm->ready) return;
    PROF_BEGIN("ft_face_metrics");
    mem_zero(fm, sizeof(*fm));
    mem_zero(g_face_ascii_gids[style], sizeof(g_face_ascii_gids[style]));
    fm->ready = 1;
    if (!g_ft.ok || !g_ft_faces[style]) {
        PROF_END();
        return;
    }
    FT_Face face = g_ft_faces[style];
    fm->units_per_em = (i32)face->units_per_EM;
    u16 *gids = g_face_ascii_gids[style];
    for (u32 cp = ASCII_SPACE; cp <= OS_FONT_ASCII_LAST; ++cp) {
        u32 idx = cp - ASCII_SPACE;
        FT_UInt gid = g_ft.get_char_index(face, cp);
        gids[idx] = (u16)gid;
        if (gid && g_ft.load_glyph(face, gid, FT_LOAD_NO_SCALE | FT_LOAD_NO_BITMAP) == 0) {
            fm->adv_funits[idx] = (u16)i32_max(0, (i32)face->glyph->metrics.horiAdvance);
        }
    }

    b32 got_gpos = 0;
    if (style != OS_FONT_MONO && style != OS_FONT_CODE && g_ft.load_sfnt_table) {
        FT_ULong len = 0;
        FT_ULong tag = FT_MAKE_TAG('G', 'P', 'O', 'S');
        if (g_ft.load_sfnt_table(face, tag, 0, 0, &len) == 0 && len > 0) {
            u8 *buf = (u8 *)os_mem_alloc((isize)len);
            if (buf) {
                if (g_ft.load_sfnt_table(face, tag, 0, buf, &len) == 0) {
                    got_gpos = os_gpos_extract_ascii_kern_pairs(
                        buf, (isize)len, gids,
                        fm->kern_left, fm->kern_right, fm->kern_funits,
                        OS_FONT_KERN_PAIR_CAP, &fm->kern_count);
                }
                os_mem_free(buf);
            }
        }
    }
    if (style != OS_FONT_MONO && style != OS_FONT_CODE && !got_gpos && g_ft.get_kerning && FT_HAS_KERNING(face)) {
        i32 cnt = 0;
        for (i32 i = 0; i < OS_ASCII_GLYPH_CAP; ++i) {
            if (!gids[i]) continue;
            for (i32 j = 0; j < OS_ASCII_GLYPH_CAP; ++j) {
                if (!gids[j]) continue;
                FT_Vector delta = {0, 0};
                if (g_ft.get_kerning(face, gids[i], gids[j], FT_KERNING_UNSCALED, &delta) == 0 &&
                    delta.x != 0 && cnt < OS_FONT_KERN_PAIR_CAP) {
                    fm->kern_left[cnt]   = (u8)i;
                    fm->kern_right[cnt]  = (u8)j;
                    fm->kern_funits[cnt] = (i16)delta.x;
                    cnt++;
                }
            }
        }
        fm->kern_count = cnt;
    }
    PROF_END();
}

OS_FontRenderMode os_font_effective_render_mode(void) {
    return (g_render_mode == OS_FONT_RENDER_AUTO) ? g_screen_info.detected_mode : g_render_mode;
}

OS_FontRenderMode os_font_get_render_mode(void) {
    return g_render_mode;
}

OS_ScreenFontInfo os_font_screen_info(void) {
    return g_screen_info;
}

void os_font_refresh_screen_info(void) {
    OS_FontRenderMode prev = os_font_effective_render_mode();
    f32 dpi = os_detect_dpi_scale();
    OS_ScreenFontInfo si = os_linux_detect_screen_info(dpi, OS_SUBPX_PREF_UNKNOWN);
    if (si.reason == OS_SCREEN_REASON_DEFAULT) {
        OS_OsSubpxPref fcp = fc_query_subpx_pref();
        if (fcp != OS_SUBPX_PREF_UNKNOWN) si = os_linux_detect_screen_info(dpi, fcp);
    }
    g_screen_info = si;
    if (os_font_effective_render_mode() != prev) font_invalidate_all_buckets();
}

void os_font_set_render_mode(OS_FontRenderMode mode) {
    if (mode >= OS_FONT_RENDER_COUNT) mode = OS_FONT_RENDER_AUTO;
    OS_FontRenderMode prev = os_font_effective_render_mode();
    g_render_mode = mode;
    if (os_font_effective_render_mode() != prev) font_invalidate_all_buckets();
}

void os_font_init(const char *exe_dir) {
    if (!g_ft.lib) {
        static const char *const kFtNames[] = { "libfreetype.so.6", "libfreetype.so" };
        g_ft.lib = dl_open_any(kFtNames, countof(kFtNames));
        if (g_ft.lib) {
            const DlSym kFtSyms[] = {
                DL_REQ_ENTRY(g_ft.init_freetype,   "FT_Init_FreeType"),
                DL_REQ_ENTRY(g_ft.done_freetype,   "FT_Done_FreeType"),
                DL_REQ_ENTRY(g_ft.new_face,        "FT_New_Face"),
                DL_REQ_ENTRY(g_ft.new_memory_face, "FT_New_Memory_Face"),
                DL_REQ_ENTRY(g_ft.done_face,       "FT_Done_Face"),
                DL_REQ_ENTRY(g_ft.set_pixel_sizes, "FT_Set_Pixel_Sizes"),
                DL_REQ_ENTRY(g_ft.get_char_index,  "FT_Get_Char_Index"),
                DL_REQ_ENTRY(g_ft.load_glyph,      "FT_Load_Glyph"),
                DL_OPT_ENTRY(g_ft.set_transform,   "FT_Set_Transform"),
                DL_OPT_ENTRY(g_ft.get_kerning,     "FT_Get_Kerning"),
                DL_OPT_ENTRY(g_ft.load_sfnt_table, "FT_Load_Sfnt_Table"),
                DL_OPT_ENTRY(g_ft.set_lcd_filter,  "FT_Library_SetLcdFilter"),
            };
            if (dl_load_syms(g_ft.lib, kFtSyms, countof(kFtSyms))) g_ft.ok = 1;
        }
    }
    if (g_ft.ok && !g_ft_lib) {
        if (g_ft.init_freetype(&g_ft_lib) != 0) {
            g_ft.ok = 0;
            g_ft_lib = 0;
        } else if (g_ft.set_lcd_filter) {
            g_ft.set_lcd_filter(g_ft_lib, FT_LCD_FILTER_DEF);
        }
    }

    if (exe_dir && exe_dir[0]) cstr_copy_cstr(g_exe_dir, (isize)sizeof(g_exe_dir), exe_dir);
    else g_exe_dir[0] = 0;
    g_cur_family[0] = 0;
    g_cur_mono_family[0] = 0;
    g_cur_code_family[0] = 0;

    (void)os_font_set_mono_family("JetBrains Mono");
    (void)os_font_set_family("Arimo");
}

static void ft_release_face_slot(OS_FontStyle style) {
    FT_Face f = g_ft_faces[style];
    if (!f) return;
    g_ft_faces[style] = 0;
    g_face_synth_oblique[style] = 0;
    if (!g_ft.done_face) return;
    for (u32 s = 0; s < OS_FONT_COUNT; ++s) {
        if (g_ft_faces[s] == f) return;
    }
    g_ft.done_face(f);
}

static const char *ft_bundled_filename(Str fam, b32 bold, b32 italic) {
    if (str_eq_nocase(fam, STR("JetBrains Mono")) && !bold && !italic) return "JetBrainsMono-Regular.ttf";
    if (str_eq_nocase(fam, STR("Arimo"))) {
        if (bold && italic) return "Arimo-BoldItalic.ttf";
        if (italic) return "Arimo-Italic.ttf";
        return bold ? "Arimo-Bold.ttf" : "Arimo-Regular.ttf";
    }
    if (str_eq_nocase(fam, STR("Roboto"))) {
        if (bold && italic) return "Roboto-BoldItalic.ttf";
        if (italic) return "Roboto-Italic.ttf";
        return bold ? "Roboto-Bold.ttf" : "Roboto-Regular.ttf";
    }
    return 0;
}

static b32 ft_open_named_face(const char *target, b32 bold, b32 italic,
                              FT_Face *out_face, char *out_path, isize path_cap) {
    i32 weight = bold ? FC_WEIGHT_BOLD_V : FC_WEIGHT_REGULAR_V;
    i32 slant = italic ? FC_SLANT_ITALIC_V : FC_SLANT_ROMAN_V;
    Str tstr = str_from_cstr(target);
    const char *bf = ft_bundled_filename(tstr, bold, italic);
    if (bf && ft_open_bundled_face(bf, out_face, out_path, path_cap)) return 1;
    if (ft_open_fc_face(target, weight, slant, out_face, out_path, path_cap)) return 1;
    if (str_eq_nocase(tstr, STR("JetBrains Mono"))) {
        return ft_open_fc_face("DejaVu Sans Mono", weight, slant, out_face, out_path, path_cap);
    }
    if (str_eq_nocase(tstr, STR("Arimo"))) {
        return ft_open_fc_face("DejaVu Sans", weight, slant, out_face, out_path, path_cap);
    }
    return 0;
}

static b32 ft_set_single_style_family(OS_FontStyle style, char *cur_name, isize cur_cap,
                                      const char *family_name) {
    const char *target = (family_name && family_name[0]) ? family_name : "JetBrains Mono";
    if (cur_name[0] && g_ft_faces[style] &&
        str_eq_nocase(str_from_cstr(cur_name), str_from_cstr(target))) {
        return 1;
    }
    if (!g_ft.ok || !g_ft_lib) {
        cstr_copy_cstr(cur_name, cur_cap, target);
        return 0;
    }
    FT_Face new_face = 0;
    if (!ft_open_named_face(target, 0, 0, &new_face, 0, 0) || !new_face) return 0;
    ft_release_face_slot(style);
    g_ft_faces[style] = new_face;
    cstr_copy_cstr(cur_name, cur_cap, target);
    g_face_metrics[style].ready = 0;
    font_free_style_buckets(style);
    return 1;
}

b32 os_font_set_mono_family(const char *family_name) {
    return ft_set_single_style_family(OS_FONT_MONO, g_cur_mono_family,
                                      (isize)sizeof(g_cur_mono_family), family_name);
}

b32 os_font_set_code_family(const char *family_name) {
    return ft_set_single_style_family(OS_FONT_CODE, g_cur_code_family,
                                      (isize)sizeof(g_cur_code_family), family_name);
}

static void ft_ensure_italic_face(OS_FontStyle style) {
    if ((style != OS_FONT_ITALIC && style != OS_FONT_BOLD_ITALIC) || g_ft_faces[style]) return;
    if (!g_ft.ok || !g_ft_lib) return;
    b32 is_bold = (style == OS_FONT_BOLD_ITALIC);
    i32 weight = is_bold ? FC_WEIGHT_BOLD_V : FC_WEIGHT_REGULAR_V;
    const char *target = g_cur_family[0] ? g_cur_family : "Arimo";
    const char *base_path = is_bold ? g_bold_path : g_reg_path;
    FT_Face base_face = is_bold ? g_ft_faces[OS_FONT_BOLD] : g_ft_faces[OS_FONT_REGULAR];
    if (!base_face) base_face = g_ft_faces[OS_FONT_REGULAR];

    FT_Face face = 0;
    b32 synth = 0;
    char fp[FONT_PATH_CAP];
    fp[0] = 0;
    const char *bf = ft_bundled_filename(str_from_cstr(target), is_bold, 1);
    if (!bf || !ft_open_bundled_face(bf, &face, fp, (isize)sizeof(fp))) {
        if (fc_find_font_style(target, weight, FC_SLANT_ITALIC_V, fp, (isize)sizeof(fp))) {
            if (base_path[0] && cstr_eq(fp, base_path) && base_face) {
                face = base_face;
                synth = 1;
            } else if (g_ft.new_face(g_ft_lib, fp, 0, &face) != 0) {
                face = 0;
            }
        }
    }
    if (!face) {
        face = base_face;
        synth = 1;
    } else if (!(face->style_flags & FT_STYLE_FLAG_ITALIC)) {
        synth = 1;
    }
    g_ft_faces[style] = face;
    g_face_synth_oblique[style] = synth;
}

b32 os_font_set_family(const char *family_name) {
    const char *target = (family_name && family_name[0]) ? family_name : "Arimo";
    if (g_cur_family[0] && g_ft_faces[OS_FONT_REGULAR] &&
        str_eq_nocase(str_from_cstr(g_cur_family), str_from_cstr(target))) {
        return 1;
    }
    if (!g_ft.ok || !g_ft_lib) {
        cstr_copy_cstr(g_cur_family, (isize)sizeof(g_cur_family), target);
        return 0;
    }

    FT_Face new_reg = 0;
    FT_Face new_bold = 0;
    char rp[FONT_PATH_CAP];
    char bp[FONT_PATH_CAP];
    rp[0] = 0;
    bp[0] = 0;
    (void)ft_open_named_face(target, 0, 0, &new_reg, rp, (isize)sizeof(rp));
    (void)ft_open_named_face(target, 1, 0, &new_bold, bp, (isize)sizeof(bp));
    if (!new_reg && new_bold) {
        new_reg = new_bold;
        new_bold = 0;
        cstr_copy_cstr(rp, (isize)sizeof(rp), bp);
    }
    if (!new_reg) return 0;

    ft_release_face_slot(OS_FONT_ITALIC);
    ft_release_face_slot(OS_FONT_BOLD_ITALIC);
    ft_release_face_slot(OS_FONT_BOLD);
    ft_release_face_slot(OS_FONT_REGULAR);
    g_ft_faces[OS_FONT_REGULAR] = new_reg;
    g_ft_faces[OS_FONT_BOLD] = new_bold ? new_bold : new_reg;
    cstr_copy_cstr(g_reg_path, (isize)sizeof(g_reg_path), rp);
    cstr_copy_cstr(g_bold_path, (isize)sizeof(g_bold_path), new_bold ? bp : rp);
    cstr_copy_cstr(g_cur_family, (isize)sizeof(g_cur_family), target);
    static const OS_FontStyle kFamStyles[] = {
        OS_FONT_REGULAR, OS_FONT_BOLD, OS_FONT_ITALIC, OS_FONT_BOLD_ITALIC,
    };
    for (isize i = 0; i < countof(kFamStyles); ++i) {
        g_face_metrics[kFamStyles[i]].ready = 0;
        font_free_style_buckets(kFamStyles[i]);
    }
    return 1;
}

isize os_font_list_families(OS_FontFamily *out_families, isize max_families) {
    if (!out_families || max_families <= 0) return 0;
    isize count = 0;
    os_font_family_push_unique(out_families, &count, max_families, "JetBrains Mono");
    os_font_family_push_unique(out_families, &count, max_families, "Arimo");
    os_font_family_push_unique(out_families, &count, max_families, "Roboto");
    isize pinned = count;

    void *cfg = 0;
    b32 locked = 0;
    if (fc_acquire_config(&cfg, &locked)) {
        void *pat = g_fc.pattern_create();
        void *os  = g_fc.object_set_create();
        if (pat && os) {
            g_fc.object_set_add(os, "family");
            LinuxFcFontSet *fs = g_fc.font_list(cfg, pat, os);
            if (fs) {
                for (i32 i = 0; i < (i32)fs->nfont && count < max_families; ++i) {
                    unsigned char *fam = 0;
                    if (g_fc.pattern_get_string(fs->fonts[i], "family", 0, &fam) == 0 && fam && fam[0]) {
                        os_font_family_push_unique(out_families, &count, max_families, (const char *)fam);
                    }
                }
                g_fc.font_set_destroy(fs);
            }
        }
        if (os)  g_fc.object_set_destroy(os);
        if (pat) g_fc.pattern_destroy(pat);
        fc_release_config(cfg, locked);
    }
    os_font_family_sort_range(out_families, pinned, count);
    return count;
}

void os_font_shutdown(void) {
    font_invalidate_all_buckets();
    mem_zero(g_face_metrics, sizeof(g_face_metrics));
    mem_zero(g_face_ascii_gids, sizeof(g_face_ascii_gids));
    g_reg_path[0] = 0;
    g_bold_path[0] = 0;
    if (g_ft.ok && g_ft.done_face) {
        for (u32 s = 0; s < OS_FONT_COUNT; ++s) ft_release_face_slot(s);
        for (i32 i = 0; i < g_ft_fallback_count; ++i) {
            if (g_ft_fallbacks[i]) {
                g_ft.done_face(g_ft_fallbacks[i]);
                g_ft_fallbacks[i] = 0;
            }
        }
        if (g_ft_embedded_cjk) {
            g_ft.done_face(g_ft_embedded_cjk);
            g_ft_embedded_cjk = 0;
        }
    }
    if (g_ft_embedded_cjk_buf) {
        os_mem_free(g_ft_embedded_cjk_buf);
        g_ft_embedded_cjk_buf = 0;
    }
    g_ft_fallback_count = 0;
    g_ft_fallback_probed = 0;
    g_ft_embedded_cjk_tried = 0;
    if (g_ft.ok && g_ft_lib && g_ft.done_freetype) {
        g_ft.done_freetype(g_ft_lib);
        g_ft_lib = 0;
    }
}

static b32 ft_ensure_pixel_size(FT_Face face, i32 px) {
    if (!face || px <= 0) return 0;
    if (face->size && face->size->metrics.y_ppem == (FT_UShort)px) return 1;
    if (g_ft.set_pixel_sizes(face, 0, (FT_UInt)px) != 0) return 0;
    return face->size != 0;
}

static FontSizeBucket *font_get_bucket(OS_FontStyle style, i32 px) {
    if (style >= OS_FONT_COUNT) style = OS_FONT_REGULAR;
    if (style == OS_FONT_CODE && !g_ft_faces[OS_FONT_CODE]) {
        (void)os_font_set_code_family(g_cur_code_family[0] ? g_cur_code_family : "JetBrains Mono");
    }
    if ((style == OS_FONT_ITALIC || style == OS_FONT_BOLD_ITALIC) && !g_ft_faces[style]) {
        ft_ensure_italic_face(style);
    }
    px = i32_clamp(FONT_PX_MIN, px, FONT_PX_MAX);
    FontSizeBucket *b = g_font_table[style][px - FONT_PX_MIN];
    if (b) return b;

    PROF_BEGIN("ft_bucket_miss");
    font_ensure_face_metrics(style);
    b = (FontSizeBucket *)os_mem_calloc(1, sizeof(FontSizeBucket));
    if (!b) {
        PROF_END();
        return 0;
    }
    b->style = style;
    b->px    = px;

    if (g_ft.ok && g_ft_faces[style] && ft_ensure_pixel_size(g_ft_faces[style], px)) {
        FT_Face face = g_ft_faces[style];
        i32 asc = (i32)((face->size->metrics.ascender + FT_FIXED_HALF) >> FT_FIXED_SHIFT);
        i32 desc = (i32)((-face->size->metrics.descender + FT_FIXED_HALF) >> FT_FIXED_SHIFT);
        i32 lh = (i32)((face->size->metrics.height + FT_FIXED_HALF) >> FT_FIXED_SHIFT);
        if (asc <= 0) asc = (px * FONT_ASC_NUM) / FONT_ASC_DEN;
        if (desc <= 0) desc = i32_max(2, px / FONT_ASC_DEN);
        if (lh < asc + desc) lh = asc + desc + 1;
        b->atlas.page.metrics = (OS_FontMetrics){ asc, desc, lh };
    } else {
        b->atlas.page.metrics = (OS_FontMetrics){ (px * FONT_ASC_NUM) / FONT_ASC_DEN, px / FONT_ASC_DEN, px + FONT_FALLBACK_LH_ADD };
    }
    os_font_atlas_apply_face_metrics(&b->atlas, &g_face_metrics[style], px);
    g_font_table[style][px - FONT_PX_MIN] = b;
    PROF_END();
    return b;
}

OS_FontMetrics os_font_metrics(OS_FontStyle style, i32 px) {
    FontSizeBucket *b = font_get_bucket(style, px);
    if (!b) return (OS_FontMetrics){ (px * FONT_ASC_NUM) / FONT_ASC_DEN, px / FONT_ASC_DEN, px + FONT_FALLBACK_LH_ADD };
    return b->atlas.page.metrics;
}

i32 os_font_kerning_26_6(OS_FontStyle style, i32 px, u32 prev_cp, u32 next_cp) {
    enum { FT_KERN_CJK_CUT = 0x2E80u };
    if (style == OS_FONT_MONO || style == OS_FONT_CODE) return 0;
    FontSizeBucket *b = font_get_bucket(style, px);
    if (!b) return 0;
    if (prev_cp >= ASCII_SPACE && prev_cp <= OS_FONT_ASCII_LAST &&
        next_cp >= ASCII_SPACE && next_cp <= OS_FONT_ASCII_LAST) {
        return (i32)b->atlas.page.ascii_kern_26_6[prev_cp - ASCII_SPACE][next_cp - ASCII_SPACE];
    }
    if (prev_cp >= FT_KERN_CJK_CUT || next_cp >= FT_KERN_CJK_CUT) return 0;
    if (g_ft.ok && g_ft_faces[b->style] && g_ft.get_kerning && FT_HAS_KERNING(g_ft_faces[b->style])) {
        FT_Face face = g_ft_faces[b->style];
        FT_UInt g1 = g_ft.get_char_index(face, prev_cp);
        FT_UInt g2 = g_ft.get_char_index(face, next_cp);
        if (g1 && g2 && ft_ensure_pixel_size(face, b->px)) {
            FT_Vector delta = {0, 0};
            if (g_ft.get_kerning(face, g1, g2, FT_KERNING_UNFITTED, &delta) == 0) {
                return (i32)delta.x;
            }
        }
    }
    return 0;
}

static OS_Glyph font_rasterize_into_atlas(FontSizeBucket *b, u32 codepoint, i32 phase) {
    i32 half_px = b->px / 2;
    OS_Glyph out = { 0, 0, 0, 0, 0, half_px, half_px << OS_FONT_ADV_SHIFT, OS_GLYPH_GRAY };
    if (!g_ft.ok || !g_ft_faces[b->style]) return out;

    PROF_BEGIN("ft_glyph_raster");
    FT_Face face = g_ft_faces[b->style];
    FT_UInt gid = (codepoint >= ASCII_SPACE && codepoint <= OS_FONT_ASCII_LAST)
        ? (FT_UInt)g_face_ascii_gids[b->style][codepoint - ASCII_SPACE]
        : g_ft.get_char_index(face, codepoint);
    if (!gid) {
        for (i32 fi = 0; fi < g_ft_fallback_count; ++fi) {
            FT_UInt fgid = g_ft.get_char_index(g_ft_fallbacks[fi], codepoint);
            if (fgid) {
                face = g_ft_fallbacks[fi];
                gid = fgid;
                break;
            }
        }
        while (!gid) {
            i32 prev_cnt = g_ft_fallback_count;
            if (!font_probe_next_fallback()) break;
            if (g_ft_fallback_count > prev_cnt) {
                FT_Face nf = g_ft_fallbacks[g_ft_fallback_count - 1];
                FT_UInt fgid = g_ft.get_char_index(nf, codepoint);
                if (fgid) {
                    face = nf;
                    gid = fgid;
                    break;
                }
            }
        }
        if (!gid) {
            FT_Face cjk = ft_ensure_embedded_cjk();
            if (cjk) {
                FT_UInt fgid = g_ft.get_char_index(cjk, codepoint);
                if (fgid) {
                    face = cjk;
                    gid = fgid;
                }
            }
        }
    }
    if (!gid && codepoint != '?') {
        gid = g_ft.get_char_index(face, '?');
    }
    if (!ft_ensure_pixel_size(face, b->px)) {
        PROF_END();
        return out;
    }

    OS_FontRenderMode eff = os_font_effective_render_mode();
    b32 want_lcd = (eff == OS_FONT_RENDER_RGB || eff == OS_FONT_RENDER_BGR);
    FT_Int32 load_flags = FT_LOAD_RENDER | (want_lcd ? FT_LOAD_TARGET_LCD : FT_LOAD_TARGET_LIGHT);

    b32 is_italic_style = (b->style == OS_FONT_ITALIC || b->style == OS_FONT_BOLD_ITALIC);
    b32 need_oblique = (face == g_ft_faces[b->style])
        ? g_face_synth_oblique[b->style]
        : (is_italic_style && !(face->style_flags & FT_STYLE_FLAG_ITALIC));
    FT_Matrix oblique_m = { FT_OBLIQUE_ONE, FT_OBLIQUE_SHEAR, 0, FT_OBLIQUE_ONE };
    if (g_ft.set_transform && (need_oblique || phase != 0)) {
        FT_Vector delta = { (FT_Pos)(phase << OS_FONT_PHASE_SHIFT), 0 };
        g_ft.set_transform(face, need_oblique ? &oblique_m : 0, phase != 0 ? &delta : 0);
    }
    FT_Error err = g_ft.load_glyph(face, gid, load_flags);
    if (g_ft.set_transform && (need_oblique || phase != 0)) {
        g_ft.set_transform(face, 0, 0);
    }

    if (err == 0) {
        FT_GlyphSlot gs = face->glyph;
        FT_Bitmap *bmp = &gs->bitmap;
        i32 adv_26_6 = (gs->linearHoriAdvance > 0)
            ? (i32)((gs->linearHoriAdvance + FT_LIN_ADV_HALF) >> FT_LIN_ADV_SHIFT)
            : (i32)gs->advance.x;
        i32 adv = (adv_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
        i32 bw = (bmp->pixel_mode == FT_PIXEL_MODE_LCD)
            ? ((i32)bmp->width / OS_FONT_SUBPX_CH)
            : (i32)bmp->width;
        i32 bh = (i32)bmp->rows;
        if (adv <= 0 && bw > 0) {
            adv = bw + 1;
            adv_26_6 = adv << OS_FONT_ADV_SHIFT;
        }
        out.advance  = adv;
        out.adv_26_6 = adv_26_6;
        out.left     = (i32)gs->bitmap_left;
        out.top      = (i32)gs->bitmap_top;
        if (bmp->buffer && bw > 0 && bh > 0 && bw <= GLYPH_MAX_DIM && bh <= GLYPH_MAX_DIM) {
            usize pitch = (usize)(bmp->pitch >= 0 ? bmp->pitch : -bmp->pitch);
            b32 is_lcd = (bmp->pixel_mode == FT_PIXEL_MODE_LCD && bmp->width >= OS_FONT_SUBPX_CH);
            b32 is_gray = (bmp->pixel_mode == FT_PIXEL_MODE_GRAY);
            if (is_lcd || is_gray) {
                usize row_bytes = (usize)bw * (is_lcd ? (usize)OS_FONT_SUBPX_CH : 1u);
                if (pitch >= row_bytes) {
                    u8 *dst = os_font_atlas_alloc_glyph(&b->atlas, (u32)(row_bytes * (usize)bh));
                    if (dst) {
                        for (i32 r = 0; r < bh; ++r) {
                            i32 src_r = (bmp->pitch >= 0) ? r : (bh - 1 - r);
                            mem_copy(dst + (usize)r * row_bytes,
                                     bmp->buffer + (usize)src_r * pitch, row_bytes);
                        }
                        out.alpha  = dst;
                        out.w      = bw;
                        out.h      = bh;
                        out.format = is_lcd
                            ? ((eff == OS_FONT_RENDER_BGR) ? OS_GLYPH_SUBPX_BGR : OS_GLYPH_SUBPX_RGB)
                            : OS_GLYPH_GRAY;
                    }
                }
            }
        }
    }
    PROF_END();
    return out;
}

OS_Glyph os_font_glyph_subpx(OS_FontStyle style, i32 px, u32 codepoint, i32 phase) {
    phase = phase & OS_FONT_PHASE_MASK;
    i32 fallback_adv = px / 2;
    OS_Glyph empty = { 0, 0, 0, 0, 0, fallback_adv, fallback_adv << OS_FONT_ADV_SHIFT, OS_GLYPH_GRAY };
    FontSizeBucket *b = font_get_bucket(style, px);
    if (!b) return empty;
    if (codepoint >= ASCII_SPACE && codepoint <= OS_FONT_ASCII_LAST) {
        u32 idx = codepoint - ASCII_SPACE;
        if (b->atlas.page.ascii_subpx_ready[phase][idx]) return b->atlas.page.ascii_subpx[phase][idx];
        OS_Glyph g = font_rasterize_into_atlas(b, codepoint, phase);
        os_font_atlas_store_ascii_glyph(&b->atlas, codepoint, (u8)phase, g);
        return g;
    }

    b32 hit = 0;
    OS_GlyphSlot *s = os_font_atlas_lookup(&b->atlas, codepoint, (u8)phase, &hit);
    if (!s) return empty;
    if (hit) return os_font_slot_to_glyph(s);

    OS_Glyph g = font_rasterize_into_atlas(b, codepoint, phase);
    *s = (OS_GlyphSlot){
        .codepoint = codepoint, .phase = (u8)phase, .valid = 1, .format = g.format,
        .alpha = (u8 *)g.alpha, .w = (i16)g.w, .h = (i16)g.h,
        .left = (i16)g.left, .top = (i16)g.top, .advance = (i16)g.advance, .adv_26_6 = (i16)g.adv_26_6,
    };
    return g;
}

OS_Glyph os_font_glyph(OS_FontStyle style, i32 px, u32 codepoint) {
    return os_font_glyph_subpx(style, px, codepoint, 0);
}

const OS_FontPage *os_font_page(OS_FontStyle style, i32 px) {
    FontSizeBucket *b = font_get_bucket(style, px);
    return b ? &b->atlas.page : 0;
}

b32 os_font_prewarm_step(OS_FontStyle style, i32 px, i32 max_glyphs) {
    if (font_probe_next_fallback()) return 1;
    FontSizeBucket *b = font_get_bucket(style, px);
    return b ? os_font_atlas_prewarm_step(&b->atlas, style, px, max_glyphs) : 0;
}

isize os_font_atlas_stats(OS_FontAtlasStat *out, isize cap) {
    isize count = 0;
    for (u32 s = 0; s < OS_FONT_COUNT; ++s) {
        for (i32 i = 0; i < FONT_PX_RANGE; ++i) {
            FontSizeBucket *b = g_font_table[s][i];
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

b32 os_font_is_ready(void) {
    return (g_ft.ok && (g_ft_faces[OS_FONT_REGULAR] != 0 || g_ft_faces[OS_FONT_MONO] != 0)) ? 1 : 0;
}

i32 os_text_width(OS_FontStyle style, i32 px, Str text) {
    return os_font_atlas_text_width(style, px, text);
}
