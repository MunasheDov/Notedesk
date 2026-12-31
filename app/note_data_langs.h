#pragma once

/*
 * app/note_data_langs.h — Live-Reloading Data-Driven Syntax Grammars (Pure C11).
 *
 * Loads up to 32 custom grammar definitions from `<config_dir>/langs` (.ini files) via
 * `os_fs_list_dir`, polls for live add/modify/remove changes, and provides a
 * single-pass bounded O(line_len) syntax tokenizer plus outline heading prefixes.
 *
 * Included once by app/note_views.c (via app/note_views_dock.h).
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_ui.h"

#ifdef _WIN32
#define NDL_PATH_SEP "\\"
#else
#define NDL_PATH_SEP "/"
#endif

enum {
    NDL_MAX_LANGS       = 32,
    NDL_MAX_EXTS        = 16,
    NDL_MAX_KEYWORDS    = 128,
    NDL_MAX_TYPES       = 64,
    NDL_NAME_CAP        = 48,
    NDL_EXT_CAP         = 24,
    NDL_TOK_CAP         = 16,
    NDL_QUOTES_CAP      = 8,
    NDL_POOL_CAP        = 4096,
    NDL_MAX_INI_BYTES   = 64 * 1024,
    NDL_MAX_DIR_ENTRIES = 128,
    NDL_MAX_IDENT_LEN   = 64,
    NDL_MAX_INPUT_BYTES = SYN_MAX_INPUT_BYTES,
    NDL_MAX_SPANS       = SYN_MAX_SPANS,
    NDL_BOM_LEN         = 3,
    NDL_INI_EXT_LEN     = 4,
    NDL_BOM_B0          = 0xEFu,
    NDL_BOM_B1          = 0xBBu,
    NDL_BOM_B2          = 0xBFu,
};

static const f64 NDL_DEFAULT_POLL_SEC = 1.0;

typedef struct {
    u16 off;
    u16 len;
} NdlWordRef;

typedef struct {
    char       name[NDL_NAME_CAP];
    char       exts[NDL_MAX_EXTS][NDL_EXT_CAP];
    i32        ext_count;
    char       line_comment[NDL_TOK_CAP];
    char       block_start[NDL_TOK_CAP];
    char       block_end[NDL_TOK_CAP];
    char       preproc_prefix[NDL_TOK_CAP];
    char       heading_prefix[NDL_TOK_CAP];
    char       string_quotes[NDL_QUOTES_CAP];
    b32        case_insensitive;
    NdlWordRef keywords[NDL_MAX_KEYWORDS];
    i32        keyword_count;
    NdlWordRef types[NDL_MAX_TYPES];
    i32        type_count;
    char       pool[NDL_POOL_CAP];
    i32        pool_used;
    u64        content_hash;
} NoteDataLangSpec;

typedef struct {
    NoteDataLangSpec langs[NDL_MAX_LANGS];
    i32              count;
    u64              gen;
    u64              dir_sig;
    u64              content_sig;
    f64              next_poll_sec;
} NoteDataLangStore;

static u64 note_data_langs_gen(const NoteApp *app) {
    if (!app || !app->data_langs) return 0u;
    const NoteDataLangStore *st = (const NoteDataLangStore *)app->data_langs;
    return st->gen;
}

static const NoteDataLangSpec *ndl_spec_get(const NoteApp *app, i32 custom_id) {
    if (!app || !app->data_langs || custom_id <= 0) return 0;
    const NoteDataLangStore *st = (const NoteDataLangStore *)app->data_langs;
    if (custom_id > st->count) return 0;
    return &st->langs[custom_id - 1];
}

static i32 ndl_cmp_bytes(const u8 *a, isize alen, const u8 *b, isize blen, b32 nocase) {
    isize n = isize_min(alen, blen);
    for (isize i = 0; i < n; ++i) {
        u8 ca = nocase ? ascii_lower(a[i]) : a[i];
        u8 cb = nocase ? ascii_lower(b[i]) : b[i];
        if (ca != cb) return (i32)ca - (i32)cb;
    }
    if (alen != blen) return (alen < blen) ? -1 : 1;
    return 0;
}

static void ndl_sort_words(const char *pool, NdlWordRef *arr, i32 count, b32 nocase) {
    for (i32 i = 1; i < count; ++i) {
        NdlWordRef key = arr[i];
        const u8 *kd = (const u8 *)(pool + key.off);
        i32 j = i - 1;
        while (j >= 0 && ndl_cmp_bytes((const u8 *)(pool + arr[j].off), (isize)arr[j].len,
                                       kd, (isize)key.len, nocase) > 0) {
            arr[j + 1] = arr[j];
            j--;
        }
        arr[j + 1] = key;
    }
}

static b32 ndl_find_word(const NoteDataLangSpec *spec, const NdlWordRef *arr, i32 count, Str w) {
    if (!spec || !arr || count <= 0 || w.len <= 0 || w.len > NDL_MAX_IDENT_LEN) return 0;
    i32 lo = 0;
    i32 hi = count;
    for (i32 step = 0; step < SYN_MAX_KW_STEPS && lo < hi; ++step) {
        i32 mid = lo + (hi - lo) / 2;
        i32 cmp = ndl_cmp_bytes(w.data, w.len, (const u8 *)(spec->pool + arr[mid].off),
                                (isize)arr[mid].len, spec->case_insensitive);
        if (cmp == 0) return 1;
        if (cmp < 0) hi = mid;
        else lo = mid + 1;
    }
    return 0;
}

static void ndl_add_word_list(NoteDataLangSpec *spec, NdlWordRef *dst, i32 *io_count,
                              i32 max_count, Str list) {
    Str rem = list;
    while (rem.len > 0 && *io_count < max_count) {
        Cut c = str_cut(rem, ',');
        Str item = str_trim(c.head);
        rem = c.ok ? c.tail : STR_EMPTY;
        if (item.len <= 0 || item.len > NDL_MAX_IDENT_LEN) continue;
        if (spec->pool_used + (i32)item.len + 1 > NDL_POOL_CAP) break;
        u16 off = (u16)spec->pool_used;
        mem_copy(spec->pool + off, item.data, (usize)item.len);
        spec->pool[off + item.len] = 0;
        spec->pool_used += (i32)item.len + 1;
        dst[*io_count].off = off;
        dst[*io_count].len = (u16)item.len;
        (*io_count)++;
    }
}

static void ndl_add_ext_list(NoteDataLangSpec *spec, Str list) {
    Str rem = list;
    while (rem.len > 0 && spec->ext_count < NDL_MAX_EXTS) {
        Cut c = str_cut(rem, ',');
        Str item = str_trim(c.head);
        rem = c.ok ? c.tail : STR_EMPTY;
        if (item.len > 0 && item.data[0] == '.') {
            item = str_slice(item, 1, item.len);
        }
        if (item.len <= 0 || item.len >= NDL_EXT_CAP) continue;
        char *dst = spec->exts[spec->ext_count];
        for (isize i = 0; i < item.len; ++i) {
            dst[i] = (char)ascii_lower(item.data[i]);
        }
        dst[item.len] = 0;
        spec->ext_count++;
    }
}

static b32 ndl_parse_bool(Str val) {
    Str t = str_trim(val);
    if (str_eq_cstr(t, "1") || str_eq_nocase(t, STR("true")) ||
        str_eq_nocase(t, STR("yes")) || str_eq_nocase(t, STR("on"))) {
        return 1;
    }
    return 0;
}

static void ndl_parse_ini(NoteDataLangSpec *spec, Str text, Str fallback_name) {
    mem_zero(spec, sizeof(*spec));
    cstr_copy(spec->string_quotes, (isize)sizeof(spec->string_quotes), STR("\"'"));
    spec->content_hash = hash64_str(text);

    if (text.len >= NDL_BOM_LEN && text.data[0] == NDL_BOM_B0 &&
        text.data[1] == NDL_BOM_B1 && text.data[2] == NDL_BOM_B2) {
        text = str_slice(text, NDL_BOM_LEN, text.len);
    }

    Str rem = text;
    while (rem.len > 0) {
        Cut lc = str_cut(rem, '\n');
        Str line = str_trim(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
        if (line.len <= 0) continue;
        if (line.data[0] == '#' || line.data[0] == ';' || line.data[0] == '[') continue;

        Cut kv = str_cut(line, '=');
        if (!kv.ok) continue;
        Str key = str_trim(kv.head);
        Str val = str_trim(kv.tail);
        if (key.len <= 0) continue;

        if (str_eq_nocase(key, STR("name"))) {
            cstr_copy(spec->name, (isize)sizeof(spec->name), val);
        } else if (str_eq_nocase(key, STR("ext")) || str_eq_nocase(key, STR("extensions"))) {
            ndl_add_ext_list(spec, val);
        } else if (str_eq_nocase(key, STR("line_comment"))) {
            cstr_copy(spec->line_comment, (isize)sizeof(spec->line_comment), val);
        } else if (str_eq_nocase(key, STR("block_comment_start"))) {
            cstr_copy(spec->block_start, (isize)sizeof(spec->block_start), val);
        } else if (str_eq_nocase(key, STR("block_comment_end"))) {
            cstr_copy(spec->block_end, (isize)sizeof(spec->block_end), val);
        } else if (str_eq_nocase(key, STR("keywords"))) {
            ndl_add_word_list(spec, spec->keywords, &spec->keyword_count, NDL_MAX_KEYWORDS, val);
        } else if (str_eq_nocase(key, STR("types"))) {
            ndl_add_word_list(spec, spec->types, &spec->type_count, NDL_MAX_TYPES, val);
        } else if (str_eq_nocase(key, STR("preproc_prefix"))) {
            cstr_copy(spec->preproc_prefix, (isize)sizeof(spec->preproc_prefix), val);
        } else if (str_eq_nocase(key, STR("heading_prefix"))) {
            cstr_copy(spec->heading_prefix, (isize)sizeof(spec->heading_prefix), val);
        } else if (str_eq_nocase(key, STR("string_quotes"))) {
            cstr_copy(spec->string_quotes, (isize)sizeof(spec->string_quotes), val);
        } else if (str_eq_nocase(key, STR("case_insensitive"))) {
            spec->case_insensitive = ndl_parse_bool(val);
        }
    }

    if (!spec->name[0] && fallback_name.len > 0) {
        cstr_copy(spec->name, (isize)sizeof(spec->name), fallback_name);
    }
    ndl_sort_words(spec->pool, spec->keywords, spec->keyword_count, spec->case_insensitive);
    ndl_sort_words(spec->pool, spec->types, spec->type_count, spec->case_insensitive);
}

static b32 ndl_make_langs_dir(const NoteApp *app, char *out, isize cap) {
    if (!app || !app->config_dir[0] || !out || cap <= 0) return 0;
    isize n = cstr_fmt(out, cap, "%s" NDL_PATH_SEP "langs", app->config_dir);
    return (n > 0 && n < cap) ? 1 : 0;
}

static void ndl_sort_dir_indices(const OS_DirEntry *entries, i32 *idx, i32 count) {
    for (i32 i = 1; i < count; ++i) {
        i32 key = idx[i];
        i32 j = i - 1;
        while (j >= 0 && cstr_cmp(entries[idx[j]].name, entries[key].name) > 0) {
            idx[j + 1] = idx[j];
            j--;
        }
        idx[j + 1] = key;
    }
}

static void ndl_invalidate_tabs_on_reload(NoteApp *app) {
    if (!app) return;
    app->fast_paint.valid = 0;
    i32 total = note_data_lang_count(app);
    if (app->tabs) {
        for (i32 i = 0; i < app->tab_count; ++i) {
            NoteTab *tab = &app->tabs[i];
            note_tab_free_syn_cache(tab);
            if (!tab->lang_manual && tab->path[0]) {
                tab->custom_lang_id = note_data_lang_find_by_path(app, tab->path);
            } else if (tab->custom_lang_id > total) {
                tab->custom_lang_id = 0;
            }
        }
    }
    note_app_set_status(app, "Reloaded language grammars");
}

static b32 ndl_scan_and_load(NoteApp *app, NoteDataLangStore *st, b32 is_reload) {
    if (!app || !st) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    char *dir_path = arena_push_raw(scratch.arena, char, PATH_CAP);
    if (!ndl_make_langs_dir(app, dir_path, PATH_CAP)) {
        scratch_end(scratch);
        return 0;
    }

    b32 is_dir = 0;
    i64 dir_mtime = 0;
    if (!os_fs_stat(dir_path, 0, &dir_mtime, &is_dir) || !is_dir) {
        b32 had_any = (st->count > 0 || st->dir_sig != 0u || st->content_sig != 0u) ? 1 : 0;
        st->count = 0;
        st->dir_sig = 0u;
        st->content_sig = 0u;
        if (is_reload && had_any) {
            st->gen++;
            ndl_invalidate_tabs_on_reload(app);
            scratch_end(scratch);
            return 1;
        }
        scratch_end(scratch);
        return 0;
    }

    OS_DirEntry *entries = arena_push_raw(scratch.arena, OS_DirEntry, NDL_MAX_DIR_ENTRIES);
    i32 *order = arena_push_raw(scratch.arena, i32, NDL_MAX_DIR_ENTRIES);
    char *fpath = arena_push_raw(scratch.arena, char, PATH_CAP);
    isize raw_n = os_fs_list_dir(dir_path, entries, NDL_MAX_DIR_ENTRIES);
    i32 ini_n = 0;
    for (isize i = 0; i < raw_n; ++i) {
        if (entries[i].is_dir) continue;
        Str nm = str_from_cstr(entries[i].name);
        if (!str_ends_with_nocase(nm, STR(".ini"))) continue;
        order[ini_n++] = (i32)i;
    }
    ndl_sort_dir_indices(entries, order, ini_n);
    if (ini_n > NDL_MAX_LANGS) ini_n = NDL_MAX_LANGS;

    u64 new_dir_sig = hash64_bytes_seed(&ini_n, (isize)sizeof(ini_n), FNV1A_64_OFFSET);
    u64 new_content_sig = FNV1A_64_OFFSET;
    u8 **bufs = arena_push_raw(scratch.arena, u8 *, (usize)i32_max(1, ini_n));
    isize *lens = arena_push_raw(scratch.arena, isize, (usize)i32_max(1, ini_n));
    for (i32 i = 0; i < ini_n; ++i) {
        const OS_DirEntry *e = &entries[order[i]];
        bufs[i] = 0;
        lens[i] = 0;
        new_dir_sig = hash64_bytes_seed(e->name, cstr_len(e->name), new_dir_sig);
        new_dir_sig = hash64_bytes_seed(&e->size, (isize)sizeof(e->size), new_dir_sig);
        new_dir_sig = hash64_bytes_seed(&e->mtime_sec, (isize)sizeof(e->mtime_sec), new_dir_sig);

        isize pn = cstr_fmt(fpath, PATH_CAP, "%s" NDL_PATH_SEP "%s", dir_path, e->name);
        if (pn <= 0 || pn >= PATH_CAP) continue;
        u8 *data = 0;
        isize len = 0;
        if (os_fs_read_file(fpath, NDL_MAX_INI_BYTES, &data, &len) && data) {
            bufs[i] = data;
            lens[i] = len;
            new_content_sig = hash64_bytes_seed(e->name, cstr_len(e->name), new_content_sig);
            new_content_sig = hash64_bytes_seed(data, len, new_content_sig);
        }
    }

    b32 changed = (!is_reload || new_dir_sig != st->dir_sig || new_content_sig != st->content_sig) ? 1 : 0;
    if (changed) {
        i32 loaded = 0;
        for (i32 i = 0; i < ini_n && loaded < NDL_MAX_LANGS; ++i) {
            if (!bufs[i] || lens[i] <= 0) continue;
            Str fname = str_from_cstr(entries[order[i]].name);
            Str stem = (fname.len > NDL_INI_EXT_LEN) ? str_slice(fname, 0, fname.len - NDL_INI_EXT_LEN) : fname;
            ndl_parse_ini(&st->langs[loaded], str_make(bufs[i], lens[i]), stem);
            loaded++;
        }
        st->count = loaded;
        st->dir_sig = new_dir_sig;
        st->content_sig = new_content_sig;
        st->gen++;
    }

    for (i32 i = 0; i < ini_n; ++i) {
        if (bufs[i]) os_mem_free(bufs[i]);
    }
    scratch_end(scratch);

    if (is_reload && changed) {
        ndl_invalidate_tabs_on_reload(app);
        return 1;
    }
    return 0;
}

void note_data_langs_init(NoteApp *app) {
    if (!app || app->no_config) return;
    NoteDataLangStore *st = (NoteDataLangStore *)app->data_langs;
    if (!st) {
        st = (NoteDataLangStore *)os_mem_calloc(1, sizeof(NoteDataLangStore));
        if (!st) return;
        app->data_langs = st;
    }
    st->next_poll_sec = 0.0;
    (void)ndl_scan_and_load(app, st, 0);
}

void note_data_langs_free(NoteApp *app) {
    if (!app || !app->data_langs) return;
    os_mem_free(app->data_langs);
    app->data_langs = 0;
}

b32 note_data_langs_poll_reload(NoteApp *app, f64 now_sec) {
    if (!app || app->no_config) return 0;
    NoteDataLangStore *st = (NoteDataLangStore *)app->data_langs;
    if (!st) {
        st = (NoteDataLangStore *)os_mem_calloc(1, sizeof(NoteDataLangStore));
        if (!st) return 0;
        app->data_langs = st;
    }
    if (now_sec > 0.0 && st->next_poll_sec > 0.0 && now_sec < st->next_poll_sec) {
        return 0;
    }
    f64 interval = (app->tw.config_reload_sec > 0.0) ? app->tw.config_reload_sec : NDL_DEFAULT_POLL_SEC;
    st->next_poll_sec = (now_sec > 0.0) ? (now_sec + interval) : 0.0;
    return ndl_scan_and_load(app, st, 1);
}

i32 note_data_lang_count(const NoteApp *app) {
    if (!app || !app->data_langs) return 0;
    const NoteDataLangStore *st = (const NoteDataLangStore *)app->data_langs;
    return st->count;
}

i32 note_data_lang_find_by_path(const NoteApp *app, const char *path) {
    if (!app || !app->data_langs || !path || !path[0]) return 0;
    const NoteDataLangStore *st = (const NoteDataLangStore *)app->data_langs;
    if (st->count <= 0) return 0;

    const char *base = path;
    for (const char *p = path; *p; ++p) {
        if (*p == '/' || *p == '\\') base = p + 1;
    }
    const char *dot = cstr_find_last_char(base, '.');
    if (!dot || dot[1] == 0) return 0;
    Str ext = str_from_cstr(dot + 1);

    for (i32 i = 0; i < st->count; ++i) {
        const NoteDataLangSpec *sp = &st->langs[i];
        for (i32 j = 0; j < sp->ext_count; ++j) {
            if (str_eq_nocase(ext, str_from_cstr(sp->exts[j]))) {
                return i + 1;
            }
        }
    }
    return 0;
}

Str note_data_lang_label(const NoteApp *app, i32 custom_id) {
    const NoteDataLangSpec *sp = ndl_spec_get(app, custom_id);
    return (sp && sp->name[0]) ? str_from_cstr(sp->name) : STR_EMPTY;
}

Str note_data_lang_comment_prefix(const NoteApp *app, i32 custom_id) {
    const NoteDataLangSpec *sp = ndl_spec_get(app, custom_id);
    return (sp && sp->line_comment[0]) ? str_from_cstr(sp->line_comment) : STR_EMPTY;
}

Str note_data_lang_heading_prefix(const NoteApp *app, i32 custom_id) {
    const NoteDataLangSpec *sp = ndl_spec_get(app, custom_id);
    return (sp && sp->heading_prefix[0]) ? str_from_cstr(sp->heading_prefix) : STR_EMPTY;
}

/* ---- Single-Pass Bounded O(line_len) Data-Driven Syntax Tokenizer ---- */

static inline b32 ndl_is_ident_start(u8 c) {
    return ascii_is_alpha(c) || c == '_';
}

static inline b32 ndl_is_ident_char(u8 c) {
    return ascii_is_alnum(c) || c == '_';
}

static inline b32 ndl_is_quote(const char *quotes, i32 qlen, u8 c) {
    for (i32 i = 0; i < qlen; ++i) {
        if ((u8)quotes[i] == c) return 1;
    }
    return 0;
}

static inline b32 ndl_is_punct(u8 c) {
    return (c >= '!' && c <= '/') || (c >= ':' && c <= '@') ||
           (c >= '[' && c <= '^') || c == '`' || (c >= '{' && c <= '~');
}

static inline b32 ndl_match_at(const u8 *d, i32 len, i32 pos, const char *tok, i32 tlen) {
    if (tlen <= 0 || pos + tlen > len) return 0;
    return mem_eq(d + pos, tok, (usize)tlen);
}

static void ndl_push_span(SynSpan *out, i32 *io_n, i32 cap, i32 s, i32 e, SynTokKind kind, i32 len) {
    if (!out || !io_n || *io_n >= cap || kind == SYN_PLAIN) return;
    if (s < 0 || e <= s || e > len) return;
    if (*io_n > 0 && s < out[*io_n - 1].end) return;
    SynSpan sp = { .start = s, .end = e, .kind = kind };
    out[(*io_n)++] = sp;
}

static i32 ndl_scan_number(const u8 *d, i32 len, i32 start) {
    i32 p = start;
    if (d[p] == '0' && p + 1 < len) {
        u8 nx = ascii_lower(d[p + 1]);
        if (nx == 'x' || nx == 'b' || nx == 'o') p += 2;
    }
    for (i32 s = 0; s < len && p < len; ++s) {
        u8 c = d[p];
        if (ascii_is_xdigit(c) || c == '_') {
            p++;
        } else if (c == '.' && p + 1 < len && d[p + 1] != '.' && ascii_is_digit(d[p + 1])) {
            p++;
        } else if ((c == 'e' || c == 'E' || c == 'p' || c == 'P') && p > start) {
            p++;
            if (p < len && (d[p] == '+' || d[p] == '-')) p++;
        } else if (c == 'u' || c == 'U' || c == 'l' || c == 'L' ||
                   c == 'f' || c == 'F' || c == 'i') {
            p++;
        } else {
            break;
        }
    }
    return p;
}

i32 note_data_lang_tokenize(const NoteApp *app, i32 custom_id, Str line,
                            SynSpan *out_spans, i32 max_spans) {
    const NoteDataLangSpec *sp = ndl_spec_get(app, custom_id);
    if (!sp || !line.data || line.len <= 0 || !out_spans || max_spans <= 0) return 0;

    i32 len = (line.len > NDL_MAX_INPUT_BYTES) ? NDL_MAX_INPUT_BYTES : (i32)line.len;
    i32 cap = i32_min(max_spans, NDL_MAX_SPANS);
    const u8 *d = line.data;
    i32 lc_len = (i32)cstr_len(sp->line_comment);
    i32 bs_len = (i32)cstr_len(sp->block_start);
    i32 be_len = (i32)cstr_len(sp->block_end);
    i32 pp_len = (i32)cstr_len(sp->preproc_prefix);
    i32 sq_len = (i32)cstr_len(sp->string_quotes);
    b32 pp_eq_lc = (pp_len > 0 && pp_len == lc_len && mem_eq(sp->preproc_prefix, sp->line_comment, (usize)pp_len)) ? 1 : 0;

    i32 out_n = 0;
    i32 i = 0;
    b32 at_line_start = 1;
    for (i32 iter = 0; iter < len && i < len && out_n < cap; ++iter) {
        i32 prev_i = i;
        u8 c = d[i];

        if (c == '\n') {
            at_line_start = 1;
            i++;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r') {
            i++;
            continue;
        }

        if (bs_len > 0 && be_len > 0 && ndl_match_at(d, len, i, sp->block_start, bs_len)) {
            i32 p = i + bs_len;
            for (i32 s = 0; s < len && p < len; ++s) {
                if (ndl_match_at(d, len, p, sp->block_end, be_len)) {
                    p += be_len;
                    break;
                }
                p++;
            }
            ndl_push_span(out_spans, &out_n, cap, i, p, SYN_COMMENT, len);
            i = p;
            at_line_start = 0;
        } else if (pp_len > 0 && ndl_match_at(d, len, i, sp->preproc_prefix, pp_len) &&
                   (!pp_eq_lc || (at_line_start && i + pp_len < len && ndl_is_ident_start(d[i + pp_len]))) &&
                   (at_line_start || (i + pp_len < len && ndl_is_ident_start(d[i + pp_len])))) {
            i32 p = i + pp_len;
            if (at_line_start) {
                while (p < len && d[p] != '\n') p++;
            } else {
                while (p < len && ndl_is_ident_char(d[p])) p++;
            }
            ndl_push_span(out_spans, &out_n, cap, i, p, SYN_PREPROC, len);
            i = p;
            at_line_start = 0;
        } else if (lc_len > 0 && ndl_match_at(d, len, i, sp->line_comment, lc_len)) {
            i32 p = i + lc_len;
            while (p < len && d[p] != '\n') p++;
            ndl_push_span(out_spans, &out_n, cap, i, p, SYN_COMMENT, len);
            i = p;
            at_line_start = 0;
        } else if (sq_len > 0 && ndl_is_quote(sp->string_quotes, sq_len, c)) {
            i32 p = i + 1;
            for (i32 s = 0; s < len && p < len && d[p] != '\n'; ++s) {
                if (d[p] == '\\' && p + 1 < len && d[p + 1] != '\n') {
                    p += 2;
                    continue;
                }
                if (d[p] == c) {
                    p++;
                    break;
                }
                p++;
            }
            ndl_push_span(out_spans, &out_n, cap, i, p, SYN_STRING, len);
            i = p;
            at_line_start = 0;
        } else if (ascii_is_digit(c)) {
            i32 p = ndl_scan_number(d, len, i);
            ndl_push_span(out_spans, &out_n, cap, i, p, SYN_NUMBER, len);
            i = p;
            at_line_start = 0;
        } else if (ndl_is_ident_start(c)) {
            i32 w0 = i;
            for (i32 s = 0; s < len && i < len && ndl_is_ident_char(d[i]); ++s) i++;
            Str word = str_make(d + w0, (isize)(i - w0));
            SynTokKind kind = SYN_PLAIN;
            if (ndl_find_word(sp, sp->keywords, sp->keyword_count, word)) {
                kind = SYN_KEYWORD;
            } else if (ndl_find_word(sp, sp->types, sp->type_count, word)) {
                kind = SYN_TYPE;
            } else {
                i32 p = i;
                while (p < len && (d[p] == ' ' || d[p] == '\t')) p++;
                if (p < len && d[p] == '(') kind = SYN_FUNC;
            }
            ndl_push_span(out_spans, &out_n, cap, w0, i, kind, len);
            at_line_start = 0;
        } else if (ndl_is_punct(c)) {
            ndl_push_span(out_spans, &out_n, cap, i, i + 1, SYN_PUNCT, len);
            i++;
            at_line_start = 0;
        } else {
            i++;
            at_line_start = 0;
        }

        if (i <= prev_i) i = prev_i + 1;
    }
    return out_n;
}
