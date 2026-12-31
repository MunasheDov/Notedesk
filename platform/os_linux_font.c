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
} g_fc;

enum {
    FT_FALLBACK_MAX      = 18,
    FONT_PATH_CAP        = 512,
    FONT_CANDIDATE_MAX   = 3,
    FONT_PX_MIN          = 8,
    FONT_PX_MAX          = 72,
    FONT_PX_RANGE        = FONT_PX_MAX - FONT_PX_MIN + 1,
    FT_FIXED_HALF        = 32,
    FT_FIXED_SHIFT       = 6,
    FONT_ASC_NUM         = 4,
    FONT_ASC_DEN         = 5,
    FONT_FALLBACK_LH_ADD = 3,
    GLYPH_MAX_DIM        = 512,
    FC_WEIGHT_REGULAR_V  = 80,
    FC_WEIGHT_BOLD_V     = 200,
    FT_LCD_FILTER_DEF    = 1,
    FT_LIN_ADV_HALF      = 512,
    FT_LIN_ADV_SHIFT     = 10,
    FT_SUBPX_BGR_R_OFF   = 2,
    FT_SUBPX_BGR_G_OFF   = 1,
    FT_SUBPX_BGR_B_OFF   = 0,
    FT_CJK_INIT_MB       = 8,
    FT_CJK_MAX_MB        = 16,
};

typedef struct {
    OS_FontStyle style;
    i32          px;
    OS_FontAtlas atlas;
} FontSizeBucket;

static FT_Library          g_ft_lib = 0;
static FT_Face             g_ft_faces[OS_FONT_COUNT] = {0};
static OS_FaceAsciiMetrics g_face_metrics[OS_FONT_COUNT] = {0};
static u16                 g_face_ascii_gids[OS_FONT_COUNT][OS_ASCII_GLYPH_CAP] = {0};
static FT_Face             g_ft_fallbacks[FT_FALLBACK_MAX] = {0};
static i32                 g_ft_fallback_count = 0;
static i32                 g_ft_fallback_probed = 0;
static b32                 g_fc_tried = 0;
static pthread_mutex_t     g_fc_mu = PTHREAD_MUTEX_INITIALIZER;
static FontSizeBucket     *g_font_table[OS_FONT_COUNT][FONT_PX_RANGE] = {0};
static char                g_exe_dir[FONT_PATH_CAP] = {0};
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

static FT_Face ft_ensure_embedded_cjk(void) {
    if (g_ft_embedded_cjk_tried) return g_ft_embedded_cjk;
    g_ft_embedded_cjk_tried = 1;
    if (!g_ft.ok || !g_ft_lib || !g_ft.new_memory_face ||
        !g_embedded_cjk_data || g_embedded_cjk_len == 0) {
        return 0;
    }
    const u8 *font_ptr = g_embedded_cjk_data;
    usize font_len = g_embedded_cjk_len;
    if (zlib_is_header(g_embedded_cjk_data, (isize)g_embedded_cjk_len)) {
        ArenaTemp sc = scratch_begin(0, 0);
        u8 *raw = 0;
        isize dec = IDX_NONE;
        for (isize cap = MB(FT_CJK_INIT_MB); cap <= MB(FT_CJK_MAX_MB) && dec <= 0; cap *= 2) {
            raw = (u8 *)os_mem_alloc((usize)cap);
            if (!raw) break;
            dec = zlib_decompress(g_embedded_cjk_data, (isize)g_embedded_cjk_len, raw, cap, sc.arena);
            if (dec <= 0) {
                os_mem_free(raw);
                raw = 0;
            }
        }
        scratch_end(sc);
        if (!raw || dec <= 0) return 0;
        u8 *shrunk = (u8 *)os_mem_realloc(raw, (usize)dec);
        if (shrunk) raw = shrunk;
        g_ft_embedded_cjk_buf = raw;
        font_ptr = raw;
        font_len = (usize)dec;
    }
    if (g_ft.new_memory_face(g_ft_lib, (const FT_Byte *)font_ptr,
                             (FT_Long)font_len, 0, &g_ft_embedded_cjk) != 0) {
        g_ft_embedded_cjk = 0;
        if (g_ft_embedded_cjk_buf) {
            os_mem_free(g_ft_embedded_cjk_buf);
            g_ft_embedded_cjk_buf = 0;
        }
    }
    return g_ft_embedded_cjk;
}

static b32 fc_ensure_loaded_locked(void) {
    if (g_fc_tried) return g_fc.ok;
    g_fc_tried = 1;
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
        };
        if (dl_load_syms(g_fc.lib, kFcSyms, countof(kFcSyms))) {
            g_fc.init();
            g_fc.ok = 1;
        } else {
            dlclose(g_fc.lib);
            g_fc.lib = 0;
        }
    }
    return g_fc.ok;
}

static b32 fc_ensure_loaded(void) {
    pthread_mutex_lock(&g_fc_mu);
    b32 ok = fc_ensure_loaded_locked();
    pthread_mutex_unlock(&g_fc_mu);
    return ok;
}

static b32 fc_find_font_weight(const char *family, i32 weight, char *out_path, isize out_cap) {
    pthread_mutex_lock(&g_fc_mu);
    if (!fc_ensure_loaded_locked()) {
        pthread_mutex_unlock(&g_fc_mu);
        return 0;
    }
    void *pat = g_fc.pattern_create();
    if (!pat) {
        pthread_mutex_unlock(&g_fc_mu);
        return 0;
    }
    g_fc.pattern_add_string(pat, "family", (const unsigned char *)family);
    if (weight > 0) {
        g_fc.pattern_add_int(pat, "weight", (int)weight);
    }
    g_fc.config_substitute(0, pat, 0);
    g_fc.default_substitute(pat);
    int res = 0;
    void *match = g_fc.font_match(0, pat, &res);
    g_fc.pattern_destroy(pat);
    if (!match) {
        pthread_mutex_unlock(&g_fc_mu);
        return 0;
    }
    unsigned char *file = 0;
    b32 found = 0;
    if (g_fc.pattern_get_string(match, "file", 0, &file) == 0 && file && file[0]) {
        cstr_fmt(out_path, out_cap, "%s", (const char *)file);
        found = 1;
    }
    g_fc.pattern_destroy(match);
    pthread_mutex_unlock(&g_fc_mu);
    return found;
}

static b32 fc_find_font(const char *family, char *out_path, isize out_cap) {
    return fc_find_font_weight(family, 0, out_path, out_cap);
}

static b32 ft_open_bundled_face(const char *filename, FT_Face *out_face) {
    if (!g_ft.ok || !g_ft_lib || !filename || !filename[0] || !out_face) return 0;
    const char *candidates[FONT_CANDIDATE_MAX];
    i32 nc = 0;
    char c0[FONT_PATH_CAP];
    char c1[FONT_PATH_CAP];
    char c2[FONT_PATH_CAP];
    cstr_fmt(c0, (isize)sizeof(c0), "assets/fonts/%s", filename);
    candidates[nc++] = c0;
    if (g_exe_dir[0]) {
        cstr_fmt(c1, (isize)sizeof(c1), "%s/../assets/fonts/%s", g_exe_dir, filename);
        candidates[nc++] = c1;
        cstr_fmt(c2, (isize)sizeof(c2), "%s/assets/fonts/%s", g_exe_dir, filename);
        candidates[nc++] = c2;
    }
    for (i32 ci = 0; ci < nc; ++ci) {
        if (g_ft.new_face(g_ft_lib, candidates[ci], 0, out_face) == 0) {
            return 1;
        }
    }
    return 0;
}

static b32 ft_open_fc_face(const char *family, i32 weight, FT_Face *out_face) {
    if (!g_ft.ok || !g_ft_lib || !family || !family[0] || !out_face) return 0;
    char fp[FONT_PATH_CAP];
    if (fc_find_font_weight(family, weight, fp, (isize)sizeof(fp))) {
        if (g_ft.new_face(g_ft_lib, fp, 0, out_face) == 0) {
            return 1;
        }
    }
    return 0;
}

static b32 font_probe_next_fallback(void) {
    static const char *const kFbFamilies[] = {
        "DejaVu Sans",
        "Noto Sans Symbols2",
        "Noto Sans Symbols",
        "Symbola",
        "Noto Sans CJK JP",
        "Noto Sans CJK SC",
        "Noto Sans CJK TC",
        "Noto Sans CJK KR",
        "Noto Serif CJK JP",
        "WenQuanYi Micro Hei",
        "WenQuanYi Zen Hei",
        "Droid Sans Fallback",
        "Source Han Sans",
        "VL Gothic",
        "IPAGothic",
        "UnDotum",
        "Liberation Sans",
        "FreeSans",
    };
    if (g_ft_fallback_probed >= (i32)countof(kFbFamilies) || g_ft_fallback_count >= FT_FALLBACK_MAX) {
        return 0;
    }
    if (!g_ft.ok || !g_ft_lib || !fc_ensure_loaded()) {
        g_ft_fallback_probed = (i32)countof(kFbFamilies);
        return 0;
    }
    PROF_BEGIN("ft_load_fallback_one");
    const char *fam = kFbFamilies[g_ft_fallback_probed++];
    char fp[FONT_PATH_CAP];
    if (fc_find_font(fam, fp, (isize)sizeof(fp))) {
        FT_Face face = 0;
        if (g_ft.new_face(g_ft_lib, fp, 0, &face) == 0) {
            g_ft_fallbacks[g_ft_fallback_count++] = face;
        }
    }
    PROF_END();
    return 1;
}

static OS_OsSubpxPref fc_query_subpx_pref(void) {
    pthread_mutex_lock(&g_fc_mu);
    if (!fc_ensure_loaded_locked() || !g_fc.pattern_get_int) {
        pthread_mutex_unlock(&g_fc_mu);
        return OS_SUBPX_PREF_UNKNOWN;
    }
    void *pat = g_fc.pattern_create();
    if (!pat) {
        pthread_mutex_unlock(&g_fc_mu);
        return OS_SUBPX_PREF_UNKNOWN;
    }
    g_fc.config_substitute(0, pat, 0);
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
    pthread_mutex_unlock(&g_fc_mu);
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
    for (u32 s = 0; s < OS_FONT_COUNT; ++s) {
        font_free_style_buckets(s);
    }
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
    if (g_render_mode == OS_FONT_RENDER_AUTO) {
        return g_screen_info.detected_mode;
    }
    return g_render_mode;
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
        if (fcp != OS_SUBPX_PREF_UNKNOWN) {
            si = os_linux_detect_screen_info(dpi, fcp);
        }
    }
    g_screen_info = si;
    if (os_font_effective_render_mode() != prev) {
        font_invalidate_all_buckets();
    }
}

void os_font_set_render_mode(OS_FontRenderMode mode) {
    if (mode >= OS_FONT_RENDER_COUNT) mode = OS_FONT_RENDER_AUTO;
    OS_FontRenderMode prev = os_font_effective_render_mode();
    g_render_mode = mode;
    if (os_font_effective_render_mode() != prev) {
        font_invalidate_all_buckets();
    }
}

void os_font_init(const char *exe_dir) {
    if (!g_ft.lib) {
        static const char *const kFtNames[] = {
            "libfreetype.so.6",
            "libfreetype.so",
        };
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
            if (dl_load_syms(g_ft.lib, kFtSyms, countof(kFtSyms))) {
                g_ft.ok = 1;
            }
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

    if (exe_dir && exe_dir[0]) {
        cstr_copy_cstr(g_exe_dir, (isize)sizeof(g_exe_dir), exe_dir);
    } else {
        g_exe_dir[0] = 0;
    }
    g_cur_family[0] = 0;
    g_cur_mono_family[0] = 0;
    g_cur_code_family[0] = 0;

    (void)os_font_set_mono_family("JetBrains Mono");
    (void)os_font_set_family("Arimo");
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
    Str tstr = str_from_cstr(target);
    if (str_eq_nocase(tstr, STR("JetBrains Mono"))) {
        if (!ft_open_bundled_face("JetBrainsMono-Regular.ttf", &new_face)) {
            if (!ft_open_fc_face("JetBrains Mono", FC_WEIGHT_REGULAR_V, &new_face)) {
                ft_open_fc_face("DejaVu Sans Mono", FC_WEIGHT_REGULAR_V, &new_face);
            }
        }
    } else if (str_eq_nocase(tstr, STR("Arimo"))) {
        if (!ft_open_bundled_face("Arimo-Regular.ttf", &new_face)) {
            ft_open_fc_face("Arimo", FC_WEIGHT_REGULAR_V, &new_face);
        }
    } else if (str_eq_nocase(tstr, STR("Roboto"))) {
        if (!ft_open_bundled_face("Roboto-Regular.ttf", &new_face)) {
            ft_open_fc_face("Roboto", FC_WEIGHT_REGULAR_V, &new_face);
        }
    } else {
        ft_open_fc_face(target, FC_WEIGHT_REGULAR_V, &new_face);
    }
    if (!new_face) return 0;

    if (g_ft.done_face && g_ft_faces[style]) {
        g_ft.done_face(g_ft_faces[style]);
    }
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
    Str tstr = str_from_cstr(target);
    if (str_eq_nocase(tstr, STR("Arimo"))) {
        if (!ft_open_bundled_face("Arimo-Regular.ttf", &new_reg)) {
            if (!ft_open_fc_face("Arimo", FC_WEIGHT_REGULAR_V, &new_reg)) {
                ft_open_fc_face("DejaVu Sans", FC_WEIGHT_REGULAR_V, &new_reg);
            }
        }
        if (!ft_open_bundled_face("Arimo-Bold.ttf", &new_bold)) {
            if (!ft_open_fc_face("Arimo", FC_WEIGHT_BOLD_V, &new_bold)) {
                ft_open_fc_face("DejaVu Sans", FC_WEIGHT_BOLD_V, &new_bold);
            }
        }
    } else if (str_eq_nocase(tstr, STR("Roboto"))) {
        if (!ft_open_bundled_face("Roboto-Regular.ttf", &new_reg)) {
            ft_open_fc_face("Roboto", FC_WEIGHT_REGULAR_V, &new_reg);
        }
        if (!ft_open_bundled_face("Roboto-Bold.ttf", &new_bold)) {
            ft_open_fc_face("Roboto", FC_WEIGHT_BOLD_V, &new_bold);
        }
    } else {
        ft_open_fc_face(target, FC_WEIGHT_REGULAR_V, &new_reg);
        ft_open_fc_face(target, FC_WEIGHT_BOLD_V, &new_bold);
    }

    if (!new_reg && new_bold) {
        new_reg = new_bold;
        new_bold = 0;
    }
    if (!new_reg) return 0;

    if (g_ft.done_face) {
        if (g_ft_faces[OS_FONT_BOLD] && g_ft_faces[OS_FONT_BOLD] != g_ft_faces[OS_FONT_REGULAR]) {
            g_ft.done_face(g_ft_faces[OS_FONT_BOLD]);
        }
        if (g_ft_faces[OS_FONT_REGULAR]) {
            g_ft.done_face(g_ft_faces[OS_FONT_REGULAR]);
        }
    }
    g_ft_faces[OS_FONT_REGULAR] = new_reg;
    g_ft_faces[OS_FONT_BOLD] = new_bold ? new_bold : new_reg;
    cstr_copy_cstr(g_cur_family, (isize)sizeof(g_cur_family), target);
    g_face_metrics[OS_FONT_REGULAR].ready = 0;
    g_face_metrics[OS_FONT_BOLD].ready    = 0;
    font_free_style_buckets(OS_FONT_REGULAR);
    font_free_style_buckets(OS_FONT_BOLD);
    return 1;
}

isize os_font_list_families(OS_FontFamily *out_families, isize max_families) {
    if (!out_families || max_families <= 0) return 0;
    isize count = 0;
    os_font_family_push_unique(out_families, &count, max_families, "JetBrains Mono");
    os_font_family_push_unique(out_families, &count, max_families, "Arimo");
    os_font_family_push_unique(out_families, &count, max_families, "Roboto");
    isize pinned = count;

    pthread_mutex_lock(&g_fc_mu);
    if (fc_ensure_loaded_locked()) {
        void *pat = g_fc.pattern_create();
        void *os  = g_fc.object_set_create();
        if (pat && os) {
            g_fc.object_set_add(os, "family");
            LinuxFcFontSet *fs = g_fc.font_list(0, pat, os);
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
    }
    pthread_mutex_unlock(&g_fc_mu);
    os_font_family_sort_range(out_families, pinned, count);
    return count;
}

void os_font_shutdown(void) {
    font_invalidate_all_buckets();
    mem_zero(g_face_metrics, sizeof(g_face_metrics));
    mem_zero(g_face_ascii_gids, sizeof(g_face_ascii_gids));
    if (g_ft.ok && g_ft.done_face) {
        if (g_ft_faces[OS_FONT_BOLD] && g_ft_faces[OS_FONT_BOLD] != g_ft_faces[OS_FONT_REGULAR]) {
            g_ft.done_face(g_ft_faces[OS_FONT_BOLD]);
        }
        if (g_ft_faces[OS_FONT_REGULAR]) {
            g_ft.done_face(g_ft_faces[OS_FONT_REGULAR]);
        }
        if (g_ft_faces[OS_FONT_MONO]) {
            g_ft.done_face(g_ft_faces[OS_FONT_MONO]);
        }
        if (g_ft_faces[OS_FONT_CODE]) {
            g_ft.done_face(g_ft_faces[OS_FONT_CODE]);
        }
        for (u32 s = 0; s < OS_FONT_COUNT; ++s) g_ft_faces[s] = 0;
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
    if (style >= OS_FONT_COUNT) {
        style = OS_FONT_REGULAR;
    }
    if (style == OS_FONT_CODE && !g_ft_faces[OS_FONT_CODE]) {
        (void)os_font_set_code_family(g_cur_code_family[0] ? g_cur_code_family : "JetBrains Mono");
    }
    px = i32_clamp(FONT_PX_MIN, px, FONT_PX_MAX);
    FontSizeBucket *b = g_font_table[style][px - FONT_PX_MIN];
    if (b) {
        return b;
    }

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
    if (!b) {
        return (OS_FontMetrics){ (px * FONT_ASC_NUM) / FONT_ASC_DEN, px / FONT_ASC_DEN, px + FONT_FALLBACK_LH_ADD };
    }
    return b->atlas.page.metrics;
}

i32 os_font_kerning_26_6(OS_FontStyle style, i32 px, u32 prev_cp, u32 next_cp) {
    FontSizeBucket *b = font_get_bucket(style, px);
    if (!b) return 0;
    if (prev_cp >= ASCII_SPACE && prev_cp <= OS_FONT_ASCII_LAST &&
        next_cp >= ASCII_SPACE && next_cp <= OS_FONT_ASCII_LAST) {
        return (i32)b->atlas.page.ascii_kern_26_6[prev_cp - ASCII_SPACE][next_cp - ASCII_SPACE];
    }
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

    if (g_ft.set_transform && phase != 0) {
        FT_Vector delta = { (FT_Pos)(phase << OS_FONT_PHASE_SHIFT), 0 };
        g_ft.set_transform(face, 0, &delta);
    }
    FT_Error err = g_ft.load_glyph(face, gid, load_flags);
    if (g_ft.set_transform && phase != 0) {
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
            if (bmp->pixel_mode == FT_PIXEL_MODE_LCD && bmp->width >= OS_FONT_SUBPX_CH) {
                usize row_bytes = (usize)bw * OS_FONT_SUBPX_CH;
                if (pitch >= row_bytes) {
                    u32 need = (u32)(bw * bh * OS_FONT_SUBPX_CH);
                    u8 *dst = os_font_atlas_alloc_glyph(&b->atlas, need);
                    if (dst) {
                        for (i32 r = 0; r < bh; ++r) {
                            i32 src_r = (bmp->pitch >= 0) ? r : (bh - 1 - r);
                            mem_copy(dst + (usize)r * row_bytes,
                                     bmp->buffer + (usize)src_r * pitch, row_bytes);
                        }
                        out.alpha  = dst;
                        out.w      = bw;
                        out.h      = bh;
                        out.format = (eff == OS_FONT_RENDER_BGR) ? OS_GLYPH_SUBPX_BGR : OS_GLYPH_SUBPX_RGB;
                    }
                }
            } else if (bmp->pixel_mode == FT_PIXEL_MODE_GRAY && pitch >= (usize)bw) {
                u32 need = (u32)(bw * bh);
                u8 *dst = os_font_atlas_alloc_glyph(&b->atlas, need);
                if (dst) {
                    for (i32 r = 0; r < bh; ++r) {
                        i32 src_r = (bmp->pitch >= 0) ? r : (bh - 1 - r);
                        mem_copy(dst + (usize)r * (usize)bw,
                                 bmp->buffer + (usize)src_r * pitch, (usize)bw);
                    }
                    out.alpha  = dst;
                    out.w      = bw;
                    out.h      = bh;
                    out.format = OS_GLYPH_GRAY;
                }
            }
        }
    }
    PROF_END();
    return out;
}

OS_Glyph os_font_glyph_subpx(OS_FontStyle style, i32 px, u32 codepoint, i32 phase) {
    phase = phase & OS_FONT_PHASE_MASK;
    FontSizeBucket *b = font_get_bucket(style, px);
    if (!b) {
        i32 fallback_adv = px / 2;
        return (OS_Glyph){ 0, 0, 0, 0, 0, fallback_adv, fallback_adv << OS_FONT_ADV_SHIFT, OS_GLYPH_GRAY };
    }
    if (codepoint >= ASCII_SPACE && codepoint <= OS_FONT_ASCII_LAST) {
        u32 idx = codepoint - ASCII_SPACE;
        if (b->atlas.page.ascii_subpx_ready[phase][idx]) {
            return b->atlas.page.ascii_subpx[phase][idx];
        }
        OS_Glyph g = font_rasterize_into_atlas(b, codepoint, phase);
        os_font_atlas_store_ascii_glyph(&b->atlas, codepoint, (u8)phase, g);
        return g;
    }

    b32 hit = 0;
    OS_GlyphSlot *s = os_font_atlas_lookup(&b->atlas, codepoint, (u8)phase, &hit);
    if (!s) {
        i32 fallback_adv = px / 2;
        return (OS_Glyph){ 0, 0, 0, 0, 0, fallback_adv, fallback_adv << OS_FONT_ADV_SHIFT, OS_GLYPH_GRAY };
    }
    if (hit) {
        return os_font_slot_to_glyph(s);
    }

    OS_Glyph g = font_rasterize_into_atlas(b, codepoint, phase);
    s->codepoint = codepoint;
    s->phase     = (u8)phase;
    s->valid     = 1;
    s->alpha     = (u8 *)g.alpha;
    s->w         = (i16)g.w;
    s->h         = (i16)g.h;
    s->left      = (i16)g.left;
    s->top       = (i16)g.top;
    s->advance   = (i16)g.advance;
    s->adv_26_6  = (i16)g.adv_26_6;
    s->format    = g.format;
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
    if (font_probe_next_fallback()) {
        return 1;
    }
    FontSizeBucket *b = font_get_bucket(style, px);
    if (!b) return 0;
    return os_font_atlas_prewarm_step(&b->atlas, style, px, max_glyphs);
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

i32 os_text_width(OS_FontStyle style, i32 px, Str text) {
    return os_font_atlas_text_width(style, px, text);
}
