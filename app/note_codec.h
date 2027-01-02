#ifndef NOTE_CODEC_H
#ifndef NOTE_EXPORT_COMMON_READY
#include "app/note_export.h"
#else
#define NOTE_CODEC_H

/*
 * app/note_codec.h — Extensible Compile-Time Format Codec Registry, Asset Store & Sheet Book (Pure C11).
 *
 * Provides:
 *  - NoteAssetStore (FNV-1a hashed embedded media sidecar for asset:// images & package meta)
 *  - NoteSheetBook (multi-sheet CSV workbook sidecar with per-sheet scroll/cursor preservation)
 *  - NoteFormatCodec vtable + static slot table g_note_codecs[CODEC_ID_MAX] (pre-populated
 *    with RAW_TEXT, RTF, HTML, PDF + note_codec_register() for Wave 6 DOCX/ODT/XLSX/ODS/DOC/EPUB)
 *  - note_codec_open_into_tab(), note_codec_save_tab(), note_codec_probe_preview(), note_codec_short_name()
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_zip.h"
#include "base/base_xml.h"
#include "app/note_codec_types.h"

/* ---- Shared ZIP & XmlBuf Codec Helpers ---- */

enum {
    CODEC_ZIP_SIG_LEN = 4,
};

static inline b32 note_codec_probe_zip(Str head_bytes) {
    if (!head_bytes.data || head_bytes.len < CODEC_ZIP_SIG_LEN) return 0;
    u32 sig = zip_rd32(head_bytes.data);
    return (sig == ZIP_SIG_LOCAL || sig == ZIP_SIG_EOCD) ? 1 : 0;
}

static inline b32 note_codec_zip_extract(const ZipArchive *za, Str name, Arena *a, isize cap, Str *out) {
    const ZipEntry *ent = zip_find(za, name);
    return ent ? zip_extract(za, ent, a, a, cap, out) : 0;
}

static inline Str note_codec_xml_buf_str(const XmlBuf *b) {
    return (b && b->data && b->len > 0) ? str_make(b->data, b->len) : STR_EMPTY;
}

static inline void note_codec_xml_buf_clear(XmlBuf *b) {
    if (b && b->data) b->data[0] = 0u;
    if (b) b->len = 0;
}

static inline b32 note_codec_xml_buf_char(XmlBuf *b, u8 ch) {
    return xml_buf_append_raw(b, str_make(&ch, 1));
}

static b32 note_codec_xml_buf_fmt(XmlBuf *b, const char *fmt, ...) BASE_PRINTF(2, 3);
static b32 note_codec_xml_buf_fmt(XmlBuf *b, const char *fmt, ...) {
    char tmp[NOTE_EXP_FMT_TMP_CAP];
    va_list ap;
    va_start(ap, fmt);
    StrBuf sb = sb_from_buf(tmp, (isize)sizeof(tmp));
    sb_vfmt(&sb, fmt, ap);
    va_end(ap);
    return xml_buf_append_raw(b, str_make(tmp, sb.len));
}

/* ---- Embedded Media Asset Store ---- */

static Str codec_strip_asset_scheme(Str name) {
    Str s = str_trim(name);
    if (str_starts_with_nocase(s, STR("asset://"))) {
        s = str_slice(s, (isize)sizeof("asset://") - 1, s.len);
    }
    return s;
}

void note_asset_store_free(NoteAssetStore **io_store) {
    if (!io_store || !*io_store) return;
    NoteAssetStore *s = *io_store;
    if (s->items) {
        for (i32 i = 0; i < s->count; ++i) {
            if (s->items[i].bytes) os_mem_free(s->items[i].bytes);
        }
        os_mem_free(s->items);
    }
    if (s->orig_pkg_meta) {
        if (s->free_pkg_meta) s->free_pkg_meta(s->orig_pkg_meta);
        else os_mem_free(s->orig_pkg_meta);
    }
    os_mem_free(s);
    *io_store = 0;
}

b32 note_asset_store_add(NoteAssetStore **io_store, Str name, Str mime, const u8 *bytes, isize len) {
    if (!io_store || !bytes || len <= 0 || len > (isize)CODEC_ASSET_MAX_ITEM_BYTES) return 0;
    Str norm = codec_strip_asset_scheme(name);
    if (norm.len <= 0) return 0;

    if (!*io_store) {
        *io_store = (NoteAssetStore *)os_mem_calloc(1, sizeof(NoteAssetStore));
        if (!*io_store) return 0;
    }
    NoteAssetStore *s = *io_store;
    char key[NOTE_ASSET_NAME_CAP];
    cstr_copy(key, (isize)sizeof(key), norm);
    if (!key[0]) return 0;

    i32 existing = IDX_NONE;
    for (i32 i = 0; i < s->count; ++i) {
        if (cstr_eq(s->items[i].name, key)) {
            existing = i;
            break;
        }
    }

    usize prev_sz = (existing >= 0) ? (usize)s->items[existing].len : 0u;
    usize base_total = (s->total_bytes >= prev_sz) ? (s->total_bytes - prev_sz) : 0u;
    if (base_total + (usize)len > (usize)CODEC_ASSET_MAX_TOTAL) return 0;
    if (existing < 0 && s->count >= CODEC_ASSET_MAX_COUNT) return 0;

    u8 *copy = (u8 *)os_mem_alloc((usize)len);
    if (!copy) return 0;
    mem_copy(copy, bytes, (usize)len);
    u64 h = hash64_bytes(bytes, len);

    if (existing >= 0) {
        NoteAsset *a = &s->items[existing];
        if (a->bytes) os_mem_free(a->bytes);
        a->bytes = copy;
        a->len = len;
        a->content_hash = h;
        if (mime.len > 0) cstr_copy(a->mime, NOTE_ASSET_MIME_CAP, mime);
        s->total_bytes = base_total + (usize)len;
        return 1;
    }

    if (s->count >= s->cap) {
        i32 ncap = s->cap > 0 ? s->cap * 2 : CODEC_ASSET_INIT_CAP;
        if (ncap > CODEC_ASSET_MAX_COUNT) ncap = CODEC_ASSET_MAX_COUNT;
        NoteAsset *np = (NoteAsset *)os_mem_realloc(s->items, (usize)ncap * sizeof(NoteAsset));
        if (!np) {
            os_mem_free(copy);
            return 0;
        }
        s->items = np;
        s->cap = ncap;
    }

    NoteAsset *a = &s->items[s->count++];
    mem_zero(a, sizeof(*a));
    cstr_copy_cstr(a->name, NOTE_ASSET_NAME_CAP, key);
    if (mime.len > 0) cstr_copy(a->mime, NOTE_ASSET_MIME_CAP, mime);
    a->bytes = copy;
    a->len = len;
    a->content_hash = h;
    s->total_bytes = base_total + (usize)len;
    return 1;
}

const NoteAsset *note_asset_store_find(const NoteAssetStore *store, Str name) {
    if (!store || !store->items || store->count <= 0) return 0;
    Str norm = codec_strip_asset_scheme(name);
    if (norm.len <= 0) return 0;
    for (i32 i = 0; i < store->count; ++i) {
        if (str_eq_cstr(norm, store->items[i].name)) return &store->items[i];
    }
    for (i32 i = 0; i < store->count; ++i) {
        if (str_eq_nocase(norm, str_from_cstr(store->items[i].name))) return &store->items[i];
    }
    return 0;
}

/* ---- Multi-Sheet Workbook Sidecar ---- */

void note_sheet_book_free(NoteSheetBook **io_book) {
    if (!io_book || !*io_book) return;
    NoteSheetBook *b = *io_book;
    if (b->sheets) {
        for (i32 i = 0; i < b->count; ++i) {
            if (b->sheets[i].csv_bytes) os_mem_free(b->sheets[i].csv_bytes);
            if (b->sheets[i].styles && b->sheets[i].free_styles) {
                b->sheets[i].free_styles(b->sheets[i].styles);
            }
        }
        os_mem_free(b->sheets);
    }
    os_mem_free(b);
    *io_book = 0;
}

static inline b32 note_sheet_book_add(NoteSheetBook **io_book, Str name, const u8 *csv_bytes, isize csv_len) {
    if (!io_book || csv_len < 0) return 0;
    if (!*io_book) {
        *io_book = (NoteSheetBook *)os_mem_calloc(1, sizeof(NoteSheetBook));
        if (!*io_book) return 0;
        (*io_book)->active_sheet = sheet_h_from_idx0(0);
    }
    NoteSheetBook *b = *io_book;
    if (b->count >= NOTE_SHEET_MAX_COUNT) return 0;
    NoteSheetEntry *ns = (NoteSheetEntry *)os_mem_realloc(
        b->sheets, (usize)(b->count + 1) * sizeof(NoteSheetEntry));
    if (!ns) return 0;
    b->sheets = ns;

    u8 *copy = 0;
    if (csv_bytes && csv_len > 0) {
        copy = (u8 *)os_mem_alloc((usize)csv_len);
        if (!copy) return 0;
        mem_copy(copy, csv_bytes, (usize)csv_len);
    }
    NoteSheetEntry *se = &b->sheets[b->count++];
    mem_zero(se, sizeof(*se));
    if (name.len > 0) {
        cstr_copy(se->name, NOTE_SHEET_NAME_CAP, name);
    } else {
        cstr_fmt(se->name, NOTE_SHEET_NAME_CAP, "Sheet%d", b->count);
    }
    se->csv_bytes = copy;
    se->csv_len = (copy != 0) ? csv_len : 0;
    return 1;
}

static b32 note_sheet_book_sync_active(NoteTab *tab) {
    if (!tab || !tab->sheets || tab->sheets->count <= 0) return 1;
    i32 cur = sheet_h_to_idx0(tab->sheets->active_sheet);
    if (cur < 0 || cur >= tab->sheets->count) return 0;
    NoteSheetEntry *se = &tab->sheets->sheets[cur];

    i64 total = tab->doc.total_bytes;
    u8 *buf = 0;
    if (total > 0) {
        buf = (u8 *)os_mem_alloc((usize)total);
        if (!buf) return 0;
        i64 got = doc_read_bytes(&tab->doc, 0, buf, total);
        if (got != total) {
            os_mem_free(buf);
            return 0;
        }
    }
    if (se->csv_bytes) os_mem_free(se->csv_bytes);
    se->csv_bytes = buf;
    se->csv_len = (isize)total;
    se->cursor = tab->doc.cursor;
    if (tab->table) {
        se->scroll_row = tab->table->scroll_row;
        se->scroll_x = tab->table->scroll_x;
    } else {
        se->scroll_row = tab->top_line;
        se->scroll_x = tab->scroll_x;
    }
    return 1;
}

b32 note_sheet_book_switch(NoteApp *app, NoteTab *tab, i32 next_idx) {
    if (!tab || !tab->sheets || next_idx < 0 || next_idx >= tab->sheets->count) return 0;
    if (next_idx == sheet_h_to_idx0(tab->sheets->active_sheet)) return 1;
    b32 was_dirty = tab->doc.dirty;
    if (!note_sheet_book_sync_active(tab)) return 0;

    NoteSheetEntry *nxt = &tab->sheets->sheets[next_idx];
    Str next_csv = (nxt->csv_bytes && nxt->csv_len > 0)
                   ? str_make(nxt->csv_bytes, nxt->csv_len) : STR_EMPTY;
    doc_set_text_mem(&tab->doc, next_csv);
    if (was_dirty) tab->doc.dirty = 1;
    tab->doc.cursor = i64_clamp(0, nxt->cursor, tab->doc.total_bytes);
    tab->top_line = nxt->scroll_row;
    tab->top_subrow = 0;
    tab->scroll_px_off = 0.0f;
    tab->scroll_x = nxt->scroll_x;
    tab->max_scroll_valid = 0;
    if (tab->table) {
        tab->table->layout_gen = 0;
        tab->table->editing = 0;
        tab->table->scroll_row = nxt->scroll_row;
        tab->table->scroll_x = nxt->scroll_x;
        tab->table->cur_row = 0;
        tab->table->cur_col = 0;
    }
    tab->sheets->active_sheet = sheet_h_from_idx0(next_idx);
    if (app) {
        app->fast_paint.valid = 0;
        app->immediate_redraw = 1;
    }
    return 1;
}

/* ---- Codec Helper Utilities & Built-In RTF / HTML / PDF Implementations ---- */

static inline b32 note_codec_ctx_add_comment(NoteCodecImportCtx *ctx, i64 line, i32 col_start, i32 col_end,
                                             Str author, Str text) {
    if (!ctx || !ctx->comments || ctx->comment_count >= ctx->comment_cap || text.len <= 0) return 0;
    NoteCodecComment *cm = &ctx->comments[ctx->comment_count++];
    mem_zero(cm, sizeof(*cm));
    cm->line = (line > 0) ? line : 0;
    cm->col_start = (col_start > 0) ? col_start : 0;
    cm->col_end = (col_end > cm->col_start) ? col_end : cm->col_start;
    if (author.len > 0) cstr_copy(cm->author, NOTE_OVL_AUTHOR_CAP, author);
    cstr_copy(cm->text, NOTE_OVL_LABEL_CAP, text);
    return 1;
}

static b32 codec_path_matches_exts(const char *path, const char *exts) {
    if (!path || !path[0] || !exts || !exts[0]) return 0;
    Str p = str_from_cstr(path);
    Str all = str_from_cstr(exts);
    isize s = 0;
    while (s < all.len) {
        isize e = s;
        while (e < all.len && all.data[e] != '|') e++;
        Str ext = str_slice(all, s, e);
        if (ext.len > 0 && str_ends_with_nocase(p, ext)) return 1;
        s = e + 1;
    }
    return 0;
}

static void codec_format_preview_text(Str badge, Str md_text, char *dst, isize cap, i64 *out_lines) {
    if (!dst || cap <= 1) return;
    dst[0] = 0;
    StrBuf sb = sb_from_buf(dst, cap);
    if (badge.len > 0) sb_fmt(&sb, "[%.*s]", (i32)badge.len, badge.cdata);

    i64 total_ln = 0;
    i32 emitted = 0;
    isize pos = 0;
    while (pos < md_text.len) {
        isize ls = pos;
        while (pos < md_text.len && md_text.data[pos] != '\n') pos++;
        isize le = (pos > ls && md_text.data[pos - 1] == '\r') ? (pos - 1) : pos;
        if (pos < md_text.len && md_text.data[pos] == '\n') pos++;
        total_ln++;

        Str ln = str_trim(str_slice(md_text, ls, le));
        if (ln.len == 0 || prose_is_pagebreak(ln)) continue;
        Str rest = STR_EMPTY;
        if (prose_parse_align(ln, 0, &rest)) ln = rest;
        if (ln.len == 0) continue;

        if (emitted < CODEC_PREVIEW_MAX_LINES && sb.len + 2 < cap) {
            if (sb.len > 0) sb_char(&sb, '\n');
            isize n = isize_min(ln.len, (isize)CODEC_PREVIEW_LINE_BYTES);
            for (isize k = 0; k < n && sb.len + 1 < cap; ++k) {
                u8 ch = ln.data[k];
                sb_char(&sb, (ch >= (u8)ASCII_SPACE && ch != (u8)ASCII_DEL) ? (char)ch : ' ');
            }
            emitted++;
        }
    }
    if (emitted == 0 && badge.len > 0 && sb.len + 1 < cap) {
        sb_cstr(&sb, " Empty document");
    }
    if (out_lines) *out_lines = (total_ln > 0) ? total_ln : 1;
}

void note_codec_format_preview_from_str(Str badge, Str md,
                                        NoteCodecMeta *out_meta, b32 approx) {
    if (!out_meta) return;
    mem_zero(out_meta, sizeof(*out_meta));
    cstr_copy(out_meta->badge, CODEC_BADGE_CAP, badge);
    i64 lines = 0;
    codec_format_preview_text(badge, md, out_meta->preview, NOTE_PREVIEW_BUF_CAP, &lines);
    out_meta->line_count = lines;
    out_meta->line_approx = approx;
    out_meta->is_binary = 0;
}

static b32 codec_rtf_probe(const char *path, Str head_bytes) {
    (void)path;
    return str_starts_with(str_trim(head_bytes), STR("{\\rtf"));
}

static b32 codec_rtf_probe_meta(const char *path, Str head_bytes, NoteCodecMeta *out_meta) {
    (void)head_bytes;
    if (!path || !out_meta) return 0;
    mem_zero(out_meta, sizeof(*out_meta));
    cstr_copy_cstr(out_meta->badge, CODEC_BADGE_CAP, "RTF");

    OS_FileMap fm = {0};
    u8 *heap_buf = 0;
    const u8 *data = 0;
    isize len = 0;
    b32 truncated = 0;
    if (os_fs_mmap_ro(path, &fm)) {
        data = fm.data;
        if (fm.size > (i64)CODEC_PREVIEW_MAX_READ) {
            len = CODEC_PREVIEW_MAX_READ;
            truncated = 1;
        } else {
            len = (isize)fm.size;
        }
    } else if (os_fs_read_file(path, CODEC_PREVIEW_MAX_READ, &heap_buf, &len)) {
        data = heap_buf;
    } else {
        return 0;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    Str md = STR_EMPTY;
    b32 ok = (data && len > 0) ? note_rtf_to_markdown(scratch.arena, str_make(data, len), &md) : 0;
    if (ok) {
        i64 lines = 0;
        codec_format_preview_text(STR("RTF"), md, out_meta->preview, NOTE_PREVIEW_BUF_CAP, &lines);
        out_meta->line_count = lines;
        out_meta->line_approx = truncated;
        out_meta->is_binary = 0;
    }
    scratch_end(scratch);
    if (fm.mapped || fm.data) os_fs_munmap(&fm);
    if (heap_buf) os_mem_free(heap_buf);
    return ok;
}

static b32 codec_rtf_import(NoteCodecImportCtx *ctx) {
    if (!ctx || !ctx->scratch || !ctx->doc) return 0;
    Str md = STR_EMPTY;
    if (!note_rtf_to_markdown(ctx->scratch, ctx->raw_bytes, &md)) {
        if (ctx->err && ctx->err_cap > 0) cstr_copy_cstr(ctx->err, ctx->err_cap, "Invalid RTF document");
        return 0;
    }
    doc_set_text_mem(ctx->doc, md);
    ctx->out_lang = SYN_LANG_MARKDOWN;
    ctx->out_view = VIEW_WORD;
    ctx->out_paper_a4 = 0;
    ctx->out_margin_l_in = 1.0f;
    ctx->out_margin_r_in = 1.0f;
    return 1;
}

static b32 codec_rtf_export(const NoteCodecExportCtx *ctx) {
    if (!ctx || !ctx->doc || !ctx->out_bytes || !ctx->out_len) return 0;
    return note_export_write_rtf(ctx->doc, ctx->paper_a4, ctx->margin_l_in, ctx->margin_r_in,
                                 ctx->out_bytes, ctx->out_len);
}

static b32 codec_html_export(const NoteCodecExportCtx *ctx) {
    if (!ctx || !ctx->doc || !ctx->out_bytes || !ctx->out_len) return 0;
    return note_export_write_html(ctx->doc, ctx->title, ctx->paper_a4, ctx->assets,
                                  ctx->out_bytes, ctx->out_len);
}

static b32 codec_pdf_export(const NoteCodecExportCtx *ctx) {
    if (!ctx || !ctx->doc || !ctx->out_bytes || !ctx->out_len) return 0;
    return note_export_write_pdf(ctx->doc, ctx->paper_a4, ctx->margin_l_in, ctx->margin_r_in,
                                 ctx->out_bytes, ctx->out_len);
}

/* ---- Static Codec Slot Table & Registration ---- */

static const u8 kCodecRtfMagic[CODEC_RTF_MAGIC_LEN] = { '{', '\\', 'r', 't', 'f' };

static NoteFormatCodec g_note_codecs[CODEC_ID_MAX] = {
    [CODEC_ID_RAW_TEXT] = {
        .id               = CODEC_ID_RAW_TEXT,
        .name             = "Plain Text",
        .short_name       = "",
        .default_ext      = ".txt",
        .exts             = "",
        .magic            = 0,
        .magic_len        = 0,
        .flags            = CODEC_F_READ | CODEC_F_WRITE | CODEC_F_STREAM_MMAP,
        .default_view     = VIEW_RAW,
        .max_import_bytes = 0,
    },
    [CODEC_ID_RTF] = {
        .id               = CODEC_ID_RTF,
        .name             = "Rich Text Format",
        .short_name       = "RTF",
        .default_ext      = ".rtf",
        .exts             = ".rtf",
        .magic            = kCodecRtfMagic,
        .magic_len        = CODEC_RTF_MAGIC_LEN,
        .flags            = CODEC_F_READ | CODEC_F_WRITE | CODEC_F_EXPORT | CODEC_F_OPEN_WITH,
        .default_view     = VIEW_WORD,
        .max_import_bytes = CODEC_RTF_MAX_IMPORT_BYTES,
        .probe            = codec_rtf_probe,
        .probe_meta       = codec_rtf_probe_meta,
        .import_doc       = codec_rtf_import,
        .export_doc       = codec_rtf_export,
    },
    [CODEC_ID_HTML] = {
        .id               = CODEC_ID_HTML,
        .name             = "HTML Document",
        .short_name       = "HTML",
        .default_ext      = ".html",
        .exts             = ".html|.htm",
        .flags            = CODEC_F_EXPORT,
        .default_view     = VIEW_RAW,
        .export_doc       = codec_html_export,
    },
    [CODEC_ID_PDF] = {
        .id               = CODEC_ID_PDF,
        .name             = "PDF Document",
        .short_name       = "PDF",
        .default_ext      = ".pdf",
        .exts             = ".pdf",
        .flags            = CODEC_F_EXPORT,
        .default_view     = VIEW_RAW,
        .export_doc       = codec_pdf_export,
    },
};

static void note_codecs_register_extra(void);
static void note_codec_adopt_stream_bin(NoteTab *tab, const NoteFormatCodec *cand, const char *path);
static b32 g_note_codecs_extra_ready = 0;

static inline void note_codecs_ensure_init(void) {
    if (!g_note_codecs_extra_ready) {
        g_note_codecs_extra_ready = 1;
        note_codecs_register_extra();
        note_codecs_v3_register();
    }
}

b32 note_codec_register(const NoteFormatCodec *c) {
    if (!c || c->id >= CODEC_ID_MAX || !c->name) return 0;
    g_note_codecs[c->id] = *c;
    return 1;
}

static const NoteFormatCodec *note_codec_get(NoteCodecId id) {
    note_codecs_ensure_init();
    if (id >= CODEC_ID_MAX || !g_note_codecs[id].name) return 0;
    return &g_note_codecs[id];
}

static const NoteFormatCodec *note_codec_find_by_ext(const char *path, u32 req_any_flags) {
    note_codecs_ensure_init();
    if (!path || !path[0]) return 0;
    for (i32 i = 1; i < CODEC_ID_MAX; ++i) {
        const NoteFormatCodec *c = &g_note_codecs[i];
        if (!c->name || !c->exts || !c->exts[0]) continue;
        if (req_any_flags != 0u && (c->flags & req_any_flags) == 0u) continue;
        if (codec_path_matches_exts(path, c->exts)) return c;
    }
    return 0;
}

NoteCodecId note_codec_import_id_for_ext(const char *path) {
    const NoteFormatCodec *c = note_codec_find_by_ext(path, CODEC_F_READ);
    return (c && (c->flags & CODEC_F_STREAM_MMAP) == 0u) ? c->id : CODEC_ID_RAW_TEXT;
}

b32 note_codec_has_readable_ext(const char *path) {
    return note_codec_find_by_ext(path, CODEC_F_READ) != 0 ? 1 : 0;
}

static b32 codec_check_magic(const NoteFormatCodec *c, const char *path, Str head) {
    if (c->probe) return c->probe(path, head);
    if (c->magic && c->magic_len > 0) {
        return head.len >= (isize)c->magic_len &&
               mem_eq(head.data, c->magic, (usize)c->magic_len);
    }
    return 1;
}

static void codec_import_comments_to_overlays(NoteApp *app, NoteTab *tab,
                                              const NoteCodecComment *comments, i32 count) {
    if (!app || !tab || !comments || count <= 0) return;
    if (!app->overlays && app->perm.cur) {
        app->overlays = arena_push(&app->perm, NoteOverlay, NOTE_MAX_OVERLAYS);
    }
    if (!app->overlays) return;

    i32 tab_idx = IDX_NONE;
    if (app->tabs && tab >= app->tabs && tab < app->tabs + NOTE_MAX_TABS) {
        tab_idx = (i32)(tab - app->tabs);
    }
    i64 total_ln = doc_total_lines(&tab->doc);
    for (i32 i = 0; i < count && app->overlay_count < NOTE_MAX_OVERLAYS; ++i) {
        const NoteCodecComment *cm = &comments[i];
        NoteOverlay *o = &app->overlays[app->overlay_count++];
        mem_zero(o, sizeof(*o));
        o->tab = tab_h_from_idx0(tab_idx);
        o->line = i64_clamp(0, cm->line, (total_ln > 0) ? (total_ln - 1) : 0);
        o->col_start = i32_max(0, cm->col_start);
        o->col_end = i32_max(o->col_start, cm->col_end);
        o->kind = OVL_INFO;
        cstr_copy_cstr(o->label, NOTE_OVL_LABEL_CAP, cm->text);
        cstr_copy_cstr(o->author, NOTE_OVL_AUTHOR_CAP, cm->author);
        i64 ls = 0;
        i64 le = 0;
        doc_line_bounds(&tab->doc, o->line, &ls, &le, 0);
        i64 ll = i64_max(0, le - ls);
        o->start_off = ls + i64_min((i64)o->col_start, ll);
        o->end_off = (o->col_end > o->col_start)
                     ? (ls + i64_min((i64)o->col_end, ll)) : o->start_off;
        o->anchored = 1;
    }
}

static void codec_apply_tab_view(NoteTab *tab, NoteViewId vid) {
    tab->view_id = vid;
    if (vid == VIEW_WORD) {
        tab->word_mode = 1;
        tab->md_wysiwyg = 1;
        tab->hex_mode = 0;
    } else if (vid == VIEW_TABLE || vid == VIEW_MD_HYBRID) {
        tab->word_mode = 0;
        tab->md_wysiwyg = 1;
        tab->hex_mode = 0;
    } else if (vid == VIEW_HEX) {
        tab->word_mode = 0;
        tab->md_wysiwyg = 0;
        tab->hex_mode = 1;
    } else {
        tab->word_mode = 0;
        tab->md_wysiwyg = 0;
        tab->hex_mode = 0;
    }
}

/* ---- Public Codec API Declared in app/note_ui.h ---- */

const char *note_codec_short_name(NoteCodecId id) {
    if (id < CODEC_ID_MAX && g_note_codecs[id].name && g_note_codecs[id].short_name) {
        return g_note_codecs[id].short_name;
    }
    if (id == CODEC_ID_RTF) return "RTF";
    if (id == CODEC_ID_DOCX) return "DOCX";
    if (id == CODEC_ID_ODT) return "ODT";
    if (id == CODEC_ID_DOC) return "DOC";
    if (id == CODEC_ID_XLSX) return "XLSX";
    if (id == CODEC_ID_ODS) return "ODS";
    if (id == CODEC_ID_EPUB) return "EPUB";
    if (id == CODEC_ID_HTML) return "HTML";
    if (id == CODEC_ID_PDF) return "PDF";
    if (id == CODEC_ID_MOBI) return "MOBI";
    if (id == CODEC_ID_DJVU) return "DjVu";
    if (id == CODEC_ID_BIN) return "Binary";
    return "";
}

static b32 codec_is_rich_container_or_bin(NoteCodecId id) {
    return (id == CODEC_ID_EPUB || id == CODEC_ID_DOCX || id == CODEC_ID_ODT ||
            id == CODEC_ID_XLSX || id == CODEC_ID_ODS || id == CODEC_ID_PDF ||
            id == CODEC_ID_MOBI || id == CODEC_ID_DJVU) ? 1 : 0;
}

b32 note_codec_open_into_tab(NoteApp *app, NoteTab *tab, const char *path,
                             char *err, isize err_cap) {
    if (err && err_cap > 0) err[0] = 0;
    if (!tab || !path || !path[0]) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Invalid file path");
        return 0;
    }
    if (!tab->doc.undo) doc_init(&tab->doc);

    /* Fast O(1) extension check: plain text/code/huge logs bypass mmap double-open entirely. */
    const NoteFormatCodec *cand = note_codec_find_by_ext(path, CODEC_F_READ);
    if (!cand || (cand->flags & CODEC_F_STREAM_MMAP) != 0u || !cand->import_doc) {
        note_asset_store_free(&tab->assets);
        note_sheet_book_free(&tab->sheets);
        tab->codec_id = CODEC_ID_RAW_TEXT;
        tab->codec_lossy_confirmed = 0;
        if (!doc_open_file(&tab->doc, path, err, err_cap)) return 0;
        note_codec_adopt_stream_bin(tab, cand, path);
        return 1;
    }

    OS_FileMap fm = {0};
    u8 *heap_buf = 0;
    const u8 *raw_data = 0;
    i64 raw_size = 0;
    if (os_fs_mmap_ro(path, &fm)) {
        raw_data = fm.data;
        raw_size = fm.size;
    } else {
        isize rlen = 0;
        isize cap_lim = (cand->max_import_bytes > 0)
                        ? (isize)cand->max_import_bytes : (isize)CODEC_RTF_MAX_IMPORT_BYTES;
        if (!os_fs_read_file(path, cap_lim, &heap_buf, &rlen)) {
            return doc_open_file(&tab->doc, path, err, err_cap);
        }
        raw_data = heap_buf;
        raw_size = (i64)rlen;
    }

    Str head = (raw_data && raw_size > 0)
               ? str_make(raw_data, (isize)i64_min(raw_size, (i64)CODEC_PROBE_HEAD_BYTES))
               : STR_EMPTY;
    if (raw_size <= 0 || !codec_check_magic(cand, path, head)) {
        if (fm.mapped || fm.data) os_fs_munmap(&fm);
        if (heap_buf) os_mem_free(heap_buf);
        note_asset_store_free(&tab->assets);
        note_sheet_book_free(&tab->sheets);
        tab->codec_id = CODEC_ID_RAW_TEXT;
        tab->codec_lossy_confirmed = 0;
        b32 ok_raw = doc_open_file(&tab->doc, path, err, err_cap);
        if (ok_raw && (codec_is_rich_container_or_bin(cand->id) || tab->doc.is_binary)) {
            const char *sn = (cand->short_name && cand->short_name[0]) ? cand->short_name : "document";
            if (err && err_cap > 0) {
                if ((cand->flags & CODEC_F_CONTAINER) != 0u) {
                    cstr_fmt(err, err_cap, "Could not open %s (invalid or corrupted archive)", sn);
                } else {
                    cstr_fmt(err, err_cap, "Could not decode %s (invalid or corrupted file)", sn);
                }
            }
            if (tab->doc.is_binary) {
                codec_apply_tab_view(tab, VIEW_BIN_INFO);
                tab->doc_mode = NOTE_MODE_BINARY;
            }
        }
        return ok_raw;
    }

    if (cand->max_import_bytes > 0 && raw_size > cand->max_import_bytes) {
        if (fm.mapped || fm.data) os_fs_munmap(&fm);
        if (heap_buf) os_mem_free(heap_buf);
        if (err && err_cap > 0) {
            cstr_fmt(err, err_cap, "%s file exceeds size limit", cand->short_name ? cand->short_name : "Document");
        }
        return 0;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    NoteAssetStore *new_assets = 0;
    NoteSheetBook *new_sheets = 0;
    NoteCodecComment *comments = arena_push(scratch.arena, NoteCodecComment, CODEC_MAX_IMPORT_COMMENTS);

    NoteCodecImportCtx ctx;
    mem_zero(&ctx, sizeof(ctx));
    ctx.scratch = scratch.arena;
    ctx.path = path;
    ctx.raw_bytes = str_make(raw_data, (isize)raw_size);
    ctx.doc = &tab->doc;
    ctx.assets = &new_assets;
    ctx.sheets = &new_sheets;
    ctx.comments = comments;
    ctx.comment_cap = CODEC_MAX_IMPORT_COMMENTS;
    ctx.out_lang = SYN_LANG_MARKDOWN;
    ctx.out_view = cand->default_view;
    ctx.out_margin_l_in = 1.0f;
    ctx.out_margin_r_in = 1.0f;
    ctx.err = err;
    ctx.err_cap = err_cap;

    b32 ok = cand->import_doc(&ctx);
    if (fm.mapped || fm.data) os_fs_munmap(&fm);
    if (heap_buf) os_mem_free(heap_buf);

    if (!ok) {
        note_asset_store_free(&new_assets);
        note_sheet_book_free(&new_sheets);
        if (err && err_cap > 0 && !err[0]) {
            cstr_fmt(err, err_cap, "Failed to decode %s document",
                     cand->short_name ? cand->short_name : "foreign");
        }
        scratch_end(scratch);
        return 0;
    }

    note_asset_store_free(&tab->assets);
    note_sheet_book_free(&tab->sheets);
    tab->assets = new_assets;
    tab->sheets = new_sheets;
    tab->codec_id = cand->id;
    tab->codec_lossy_confirmed = 0;
    tab->word_paper_a4 = ctx.out_paper_a4;
    tab->word_margin_l_in = (ctx.out_margin_l_in > 0.0f) ? ctx.out_margin_l_in : 1.0f;
    tab->word_margin_r_in = (ctx.out_margin_r_in > 0.0f) ? ctx.out_margin_r_in : 1.0f;
    tab->lang = ctx.out_lang;
    tab->lang_manual = 1;
    codec_apply_tab_view(tab, ctx.out_view);
    doc_mark_clean(&tab->doc);
    if (ctx.comment_count > 0) {
        codec_import_comments_to_overlays(app, tab, ctx.comments, ctx.comment_count);
    }
    scratch_end(scratch);
    return 1;
}

b32 note_codec_open_with_fallback(NoteApp *app, NoteTab *tab, const char *path,
                                  char *warn, isize warn_cap, char *err, isize err_cap) {
    if (warn && warn_cap > 0) warn[0] = 0;
    if (err && err_cap > 0) err[0] = 0;
    b32 opened = note_codec_open_into_tab(app, tab, path, err, err_cap);
    if (opened) {
        if (err && err[0] && warn && warn_cap > 0) cstr_copy_cstr(warn, warn_cap, err);
        return 1;
    }
    NoteCodecId cid = note_codec_import_id_for_ext(path);
    if (cid == CODEC_ID_RAW_TEXT) return 0;
    note_asset_store_free(&tab->assets);
    note_sheet_book_free(&tab->sheets);
    doc_free(&tab->doc);
    doc_init(&tab->doc);
    tab->codec_id = CODEC_ID_RAW_TEXT;
    tab->codec_lossy_confirmed = 0;
    ArenaTemp sc = scratch_begin(0, 0);
    char *raw_err = arena_push(sc.arena, char, ERR_CAP);
    b32 ok_raw = doc_open_file(&tab->doc, path, raw_err, ERR_CAP);
    scratch_end(sc);
    if (!ok_raw) return 0;
    if (warn && warn_cap > 0) {
        const char *sn = note_codec_short_name(cid);
        const char *fmt_s = (sn && sn[0]) ? sn : "document";
        if (err && err[0]) cstr_fmt(warn, warn_cap, "Could not open %s (%s)", fmt_s, err);
        else cstr_fmt(warn, warn_cap, "Could not decode %s (invalid or corrupted file)", fmt_s);
    }
    if (tab->doc.is_binary) {
        codec_apply_tab_view(tab, VIEW_BIN_INFO);
        tab->doc_mode = NOTE_MODE_BINARY;
    }
    return 1;
}

static b32 note_codec_export_tab_bytes(const NoteApp *app, const NoteFormatCodec *codec,
                                       const NoteTab *tab, Arena *scratch,
                                       u8 **out_bytes, isize *out_len,
                                       char *err, isize err_cap) {
    if (!codec || !codec->export_doc || !tab || !out_bytes || !out_len) return 0;
    *out_bytes = 0;
    *out_len = 0;
    NoteCodecExportCtx ctx;
    mem_zero(&ctx, sizeof(ctx));
    ctx.scratch = scratch;
    ctx.doc = &tab->doc;
    ctx.assets = tab->assets;
    ctx.sheets = tab->sheets;
    if (app && app->overlays && app->overlay_count > 0 && app->tabs && scratch) {
        i32 tab_idx = IDX_NONE;
        if (tab >= app->tabs && tab < app->tabs + NOTE_MAX_TABS) tab_idx = (i32)(tab - app->tabs);
        NoteCodecComment *cm_arr = arena_push(scratch, NoteCodecComment, CODEC_MAX_IMPORT_COMMENTS);
        i32 cm_n = 0;
        for (i32 i = 0; i < app->overlay_count && cm_n < CODEC_MAX_IMPORT_COMMENTS; ++i) {
            const NoteOverlay *o = &app->overlays[i];
            if (tab_h_is_valid(o->tab) && tab_h_to_idx0(o->tab) != tab_idx) continue;
            if (!o->label[0]) continue;
            NoteCodecComment *dst = &cm_arr[cm_n++];
            mem_zero(dst, sizeof(*dst));
            dst->line = o->line;
            dst->col_start = o->col_start;
            dst->col_end = o->col_end;
            cstr_copy_cstr(dst->author, NOTE_OVL_AUTHOR_CAP, o->author);
            cstr_copy_cstr(dst->text, NOTE_OVL_LABEL_CAP, o->label);
        }
        ctx.comments = cm_arr;
        ctx.comment_count = cm_n;
    }
    ctx.title = tab->display_title[0] ? str_from_cstr(tab->display_title) : STR("Untitled");
    ctx.paper_a4 = tab->word_paper_a4;
    ctx.margin_l_in = (tab->word_margin_l_in > 0.0f) ? tab->word_margin_l_in : 1.0f;
    ctx.margin_r_in = (tab->word_margin_r_in > 0.0f) ? tab->word_margin_r_in : 1.0f;
    ctx.out_bytes = out_bytes;
    ctx.out_len = out_len;
    ctx.err = err;
    ctx.err_cap = err_cap;
    return codec->export_doc(&ctx);
}

b32 note_codec_save_tab(NoteApp *app, NoteTab *tab, const char *path,
                        char *err, isize err_cap) {
    if (err && err_cap > 0) err[0] = 0;
    if (!tab || !path || !path[0]) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Invalid save path");
        return 0;
    }

    const NoteFormatCodec *codec = note_codec_find_by_ext(path, CODEC_F_READ | CODEC_F_WRITE);
    b32 same_path_foreign = (!codec && tab->codec_id != CODEC_ID_RAW_TEXT && cstr_eq(path, tab->path));
    if (same_path_foreign) {
        codec = note_codec_get(tab->codec_id);
        if (!codec) {
            if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Read-only format: use Save As");
            return 0;
        }
    }

    if (!codec || (codec->flags & CODEC_F_STREAM_MMAP) != 0u || codec->id == CODEC_ID_RAW_TEXT) {
        b32 ok = doc_save_file(&tab->doc, path, err, err_cap);
        if (ok) {
            tab->codec_id = CODEC_ID_RAW_TEXT;
            tab->disk_mtime_sec = tab->is_scratch ? 0 : os_fs_mtime_sec(path);
        }
        return ok;
    }

    if ((codec->flags & CODEC_F_WRITE) == 0u || !codec->export_doc) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Read-only format: use Save As");
        return 0;
    }

    if (tab->sheets && !note_sheet_book_sync_active(tab)) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Out of memory syncing workbook sheet");
        return 0;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *bytes = 0;
    isize len = 0;
    b32 built = note_codec_export_tab_bytes(app, codec, tab, scratch.arena, &bytes, &len, err, err_cap);
    scratch_end(scratch);
    if (!built || !bytes || len <= 0) {
        os_mem_free(bytes);
        if (err && err_cap > 0 && !err[0]) {
            cstr_fmt(err, err_cap, "Failed to encode %s document",
                     codec->short_name ? codec->short_name : "document");
        }
        return 0;
    }

    b32 wrote = os_fs_write_file_atomic(path, bytes, len);
    os_mem_free(bytes);
    if (!wrote) {
        if (err && err_cap > 0) cstr_fmt(err, err_cap, "Failed to write %s", path);
        return 0;
    }

    tab->codec_id = codec->id;
    tab->disk_mtime_sec = os_fs_mtime_sec(path);
    doc_mark_clean(&tab->doc);
    if (app) app->fast_paint.valid = 0;
    return 1;
}

b32 note_codec_probe_preview(const char *path, i64 *out_lines, b32 *out_approx,
                             b32 *out_binary, char *out_preview, isize prev_cap) {
    if (!path || !path[0]) return 0;
    const NoteFormatCodec *cand = note_codec_find_by_ext(path, CODEC_F_READ);
    if (!cand || ((cand->flags & CODEC_F_STREAM_MMAP) != 0u && !cand->probe_meta)) return 0;

    OS_FileMap fm = {0};
    u8 *heap_buf = 0;
    Str head = STR_EMPTY;
    if (os_fs_mmap_ro(path, &fm)) {
        head = (fm.data && fm.size > 0)
               ? str_make(fm.data, (isize)i64_min(fm.size, (i64)CODEC_PROBE_HEAD_BYTES))
               : STR_EMPTY;
    } else {
        isize rlen = 0;
        if (os_fs_read_file(path, CODEC_PROBE_HEAD_BYTES, &heap_buf, &rlen) && heap_buf && rlen > 0) {
            head = str_make(heap_buf, rlen);
        }
    }
    b32 matched = (head.len > 0) ? codec_check_magic(cand, path, head) : 0;
    if (!matched) {
        if (fm.mapped || fm.data) os_fs_munmap(&fm);
        if (heap_buf) os_mem_free(heap_buf);
        return 0;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    NoteCodecMeta *meta = arena_new(scratch.arena, NoteCodecMeta);
    b32 got = 0;
    if (cand->probe_meta) {
        got = cand->probe_meta(path, head, meta);
    }
    if (fm.mapped || fm.data) os_fs_munmap(&fm);
    if (heap_buf) os_mem_free(heap_buf);
    if (!got) {
        const char *sn = note_codec_short_name(cand->id);
        cstr_copy_cstr(meta->badge, CODEC_BADGE_CAP, sn[0] ? sn : "DOC");
        cstr_fmt(meta->preview, NOTE_PREVIEW_BUF_CAP, "[%s Document]", meta->badge);
        meta->line_count = 1;
        meta->line_approx = 1;
        meta->is_binary = 0;
    }
    if (out_lines) *out_lines = meta->line_count;
    if (out_approx) *out_approx = meta->line_approx;
    if (out_binary) *out_binary = meta->is_binary;
    if (out_preview && prev_cap > 0) {
        cstr_copy_cstr(out_preview, prev_cap, meta->preview);
    }
    scratch_end(scratch);
    return 1;
}

#endif
#endif
