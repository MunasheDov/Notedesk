#pragma once

/*
 * app/note_help_docs.h — Built-In MSDN-Style Hyperlinked Help System (Pure C11).
 * Serves auto-generated and authored Markdown help pages via help://<slug>[#<anchor>]
 * in virtual Markdown WYSIWYG tabs with Back/Forward history navigation.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_ui.h"
#include "base/base_inflate.h"
#include "gen/help_docs.h"

static Str note_help_doc_body(const NoteHelpDoc *hd) {
    static u8 *s_help_raw = 0;
    static b32 s_help_init = 0;
    if (!hd || hd->len == 0u) return STR_EMPTY;
    if (!s_help_init) {
        s_help_init = 1;
        isize rlen = (isize)NOTE_HELP_DOCS_RAW_LEN;
        if (rlen > 0) {
            u8 *raw = (u8 *)os_mem_alloc((usize)rlen + 1u);
            if (raw) {
                ArenaTemp sc = scratch_begin(0, 0);
                isize got = zlib_decompress(kNoteHelpDocsZlib, (isize)NOTE_HELP_DOCS_ZLIB_LEN,
                                            raw, rlen, sc.arena);
                scratch_end(sc);
                if (got == rlen) {
                    raw[rlen] = 0;
                    s_help_raw = raw;
                } else {
                    os_mem_free(raw);
                }
            }
        }
    }
    if (!s_help_raw || (isize)hd->off + (isize)hd->len > (isize)NOTE_HELP_DOCS_RAW_LEN) return STR_EMPTY;
    return str_make(s_help_raw + hd->off, (isize)hd->len);
}

enum {
    NHELP_SCHEME_LEN    = 7,
    NHELP_SETTINGS_LEN  = 9,
    NHELP_HEAD_MAX_LVL  = 6,
    NHELP_MD_MAX_INDENT = 3,
    NHELP_FENCE_MIN_LEN = 3,
    NHELP_SLUG_CAP      = 256,
    NHELP_SCAN_MAX_LN   = 8192,
};

static const NoteHelpDoc *note_help_find_doc(Str slug) {
    for (i32 i = 0; i < NOTE_HELP_DOC_COUNT; ++i) {
        if (str_eq_nocase(slug, str_from_cstr(kNoteHelpDocs[i].slug))) {
            return &kNoteHelpDocs[i];
        }
    }
    return 0;
}

b32 note_help_lookup_uri(Str uri, Str *out_title, Str *out_body) {
    if (!str_starts_with_nocase(uri, STR("help://"))) return 0;
    Str rest = str_slice(uri, NHELP_SCHEME_LEN, uri.len);
    Cut hc = str_cut(rest, '#');
    Str slug = str_trim(hc.ok ? hc.head : rest);
    if (slug.len <= 0) slug = STR("index");
    const NoteHelpDoc *hd = note_help_find_doc(slug);
    if (!hd) return 0;
    if (out_title) *out_title = str_from_cstr(hd->title);
    if (out_body) *out_body = note_help_doc_body(hd);
    return 1;
}

static Str note_help_slugify(Str text, char *out, isize cap) {
    StrBuf sb = sb_from_buf(out, cap);
    for (isize i = 0; i < text.len; ++i) {
        u8 ch = text.data[i];
        if (ch == ' ' || ch == '\t' || ch == '-') {
            if (sb.len > 0 && sb.buf[sb.len - 1] != '-') sb_char(&sb, '-');
        } else if (ascii_is_alnum(ch) || ch == '_' || ch >= (u8)UTF8_ASCII_LIMIT) {
            sb_char(&sb, (char)ascii_lower(ch));
        }
    }
    while (sb.len > 0 && sb.buf[sb.len - 1] == '-') {
        sb.len--;
        sb.buf[sb.len] = 0;
    }
    return str_make(sb.buf, sb.len);
}

static Str note_help_extract_md_heading(Str line) {
    isize p = 0;
    while (p < line.len && p < NHELP_MD_MAX_INDENT && line.data[p] == ' ') p++;
    if (p >= line.len || line.data[p] != '#') return STR_EMPTY;
    isize hp = p;
    while (hp < line.len && line.data[hp] == '#' && hp - p < NHELP_HEAD_MAX_LVL) hp++;
    if (hp <= p || hp >= line.len || (line.data[hp] != ' ' && line.data[hp] != '\t')) {
        return STR_EMPTY;
    }
    Str body = str_trim(str_slice(line, hp + 1, line.len));
    isize e = body.len;
    while (e > 0 && body.data[e - 1] == '#') e--;
    if (e < body.len && e > 0 && (body.data[e - 1] == ' ' || body.data[e - 1] == '\t')) {
        body = str_trim(str_slice(body, 0, e));
    }
    return body;
}

static b32 note_help_fence_step(Str line, b32 *io_in_fence, u8 *io_ch, i32 *io_len) {
    isize p = 0;
    while (p < line.len && p < NHELP_MD_MAX_INDENT && line.data[p] == ' ') p++;
    if (p >= line.len || (line.data[p] != '`' && line.data[p] != '~')) return 0;
    u8 ch = line.data[p];
    isize s = p;
    while (p < line.len && line.data[p] == ch) p++;
    i32 n = (i32)(p - s);
    if (n < NHELP_FENCE_MIN_LEN) return 0;
    if (!*io_in_fence) {
        *io_in_fence = 1;
        *io_ch = ch;
        *io_len = n;
        return 1;
    }
    if (ch == *io_ch && n >= *io_len) {
        *io_in_fence = 0;
        *io_ch = 0;
        *io_len = 0;
        return 1;
    }
    return 0;
}

static i64 note_help_find_anchor_line(const NoteDoc *doc, Str anchor) {
    if (!doc || anchor.len <= 0) return IDX_NONE;
    ArenaTemp sc = scratch_begin(0, 0);
    char *want_buf = arena_push_raw(sc.arena, char, NHELP_SLUG_CAP);
    char *got_buf = arena_push_raw(sc.arena, char, NHELP_SLUG_CAP);
    u8 *lbuf = arena_push_raw(sc.arena, u8, NOTE_LINE_READ_CAP);

    Str want = note_help_slugify(anchor, want_buf, NHELP_SLUG_CAP);
    if (want.len <= 0) {
        scratch_end(sc);
        return IDX_NONE;
    }

    i64 total = i64_min(doc_total_lines(doc), (i64)NHELP_SCAN_MAX_LN);
    b32 in_fence = 0;
    u8 fch = 0;
    i32 flen = 0;
    i64 found = IDX_NONE;
    for (i64 li = 0; li < total; ++li) {
        i64 lread = doc_read_line(doc, li, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        Str line = str_make(lbuf, (isize)lread);
        if (note_help_fence_step(line, &in_fence, &fch, &flen) || in_fence) continue;
        Str title = note_help_extract_md_heading(line);
        if (title.len <= 0) continue;
        Str got = note_help_slugify(title, got_buf, NHELP_SLUG_CAP);
        if (str_eq(got, want)) {
            found = li;
            break;
        }
    }
    scratch_end(sc);
    return found;
}

static void note_help_reset_tab_caches(NoteTab *tab) {
    note_tab_free_md_caches(tab);
    note_tab_free_md_tbl_edit(tab);
    note_tab_free_syn_cache(tab);
    note_tab_free_json_tree(tab);
    note_tab_free_table_state(tab);
    note_bookmarks_free(tab);
    note_asset_store_free(&tab->assets);
    note_sheet_book_free(&tab->sheets);
}

static b32 note_help_open_settings_uri(NoteApp *app, Str uri) {
    Str s = str_trim(uri);
    if (!app || !str_starts_with_nocase(s, STR("settings:"))) return 0;
    Str body = str_trim(str_slice(s, NHELP_SETTINGS_LEN, s.len));
    while (body.len > 0 && body.data[0] == '/') body = str_slice(body, 1, body.len);

    Str sec = body;
    Str key = STR_EMPTY;
    Cut frag = str_cut(body, '#');
    if (frag.ok) {
        sec = str_trim(frag.head);
        key = str_trim(frag.tail);
    }

    if (app->popover != POP_SETTINGS) note_app_toggle_popover(app, POP_SETTINGS);
    if (str_eq_nocase(sec, STR("diagnostics")) || str_eq_nocase(key, STR("diagnostics"))) {
        app->settings_show_diag = 1;
        app->settings_jump_key[0] = 0;
        note_app_set_status(app, "Opened Settings diagnostics");
    } else {
        app->settings_show_diag = 0;
        if (key.len > 0) {
            cstr_copy(app->settings_jump_key, (isize)sizeof(app->settings_jump_key), key);
        } else if (sec.len > 0 &&
                   !str_eq_nocase(sec, STR("Appearance")) && !str_eq_nocase(sec, STR("Editor")) &&
                   !str_eq_nocase(sec, STR("View")) && !str_eq_nocase(sec, STR("Updates"))) {
            cstr_copy(app->settings_jump_key, (isize)sizeof(app->settings_jump_key), sec);
        } else {
            app->settings_jump_key[0] = 0;
        }
        note_app_set_status(app, "Opened Settings");
    }
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
    return 1;
}

b32 note_help_is_uri(Str s) {
    Str t = str_trim(s);
    return (str_starts_with_nocase(t, STR("help://")) ||
            str_starts_with_nocase(t, STR("settings:"))) ? 1 : 0;
}

b32 note_help_open_uri(NoteApp *app, Str uri, b32 new_tab) {
    if (!app) return 0;
    Str s = str_trim(uri);
    if (str_starts_with_nocase(s, STR("settings:"))) return note_help_open_settings_uri(app, s);
    if (str_starts_with_nocase(s, STR("help://"))) {
        s = str_slice(s, NHELP_SCHEME_LEN, s.len);
    }

    Str slug = s;
    Str anchor = STR_EMPTY;
    Cut frag = str_cut(s, '#');
    if (frag.ok) {
        slug = str_trim(frag.head);
        anchor = str_trim(frag.tail);
    }
    while (slug.len > 0 && slug.data[0] == '/') slug = str_slice(slug, 1, slug.len);
    while (slug.len > 0 && slug.data[slug.len - 1] == '/') slug = str_slice(slug, 0, slug.len - 1);
    if (slug.len == 0) slug = STR("index");

    const NoteHelpDoc *hd = note_help_find_doc(slug);
    if (!hd) {
        note_app_set_status_fmt(app, "Help topic not found: %.*s",
                                (i32)slug.len, slug.cdata ? slug.cdata : "");
        return 0;
    }

    NoteTab *tab = 0;
    NoteTab *cur = note_app_active_tab(app);
    b32 can_reuse = (!new_tab && cur && !cur->is_diff &&
                     ((cur->is_virtual_doc && note_help_is_uri(str_from_cstr(cur->virtual_uri))) ||
                      (cur->is_scratch && !cur->doc.dirty && cur->doc.total_bytes == 0))) ? 1 : 0;
    if (can_reuse) {
        tab = cur;
        if (tab->is_virtual_doc && tab->virtual_uri[0]) {
            note_tab_hist_push(tab, tab->virtual_uri, tab->doc.cursor, tab->top_line);
        }
    } else {
        i32 ti = note_app_new_scratch_tab(app, 1);
        if (ti < 0 || ti >= app->tab_count) return 0;
        tab = &app->tabs[ti];
    }

    note_help_reset_tab_caches(tab);
    Str md_body = note_help_doc_body(hd);
    doc_set_text_mem(&tab->doc, md_body);
    tab->is_virtual_doc = 1;
    tab->is_scratch = 0;
    tab->scratch_has_file = 0;
    tab->scratch_dirty_since = 0.0;
    tab->path[0] = 0;
    cstr_fmt(tab->virtual_uri, (isize)sizeof(tab->virtual_uri), "help://%s", hd->slug);
    cstr_fmt(tab->display_title, (isize)sizeof(tab->display_title), "Help: %s", hd->title);
    tab->lang = SYN_LANG_MARKDOWN;
    tab->lang_manual = 1;
    tab->custom_lang_id = 0;
    tab->md_wysiwyg = 1;
    tab->word_mode = 0;
    tab->hex_mode = 0;
    tab->doc_mode = NOTE_MODE_MARKDOWN;
    tab->doc_mode_manual = 0;
    tab->doc.dirty = 0;
    tab->doc.cursor = 0;
    tab->doc.sel_anchor = 0;
    tab->doc.has_sel = 0;
    tab->top_line = 0;
    tab->top_subrow = 0;
    tab->scroll_px_off = 0.0f;
    tab->scroll_rem_px = 0.0f;
    tab->scroll_vel_px = 0.0f;
    tab->scroll_x = 0;
    tab->max_scroll_valid = 0;
    note_tab_sync_view_id(tab);

    if (anchor.len > 0) {
        i64 target_ln = note_help_find_anchor_line(&tab->doc, anchor);
        if (target_ln >= 0) {
            i64 off = doc_offset_from_line(&tab->doc, target_ln);
            tab->doc.cursor = off;
            tab->doc.sel_anchor = off;
            tab->doc.has_sel = 0;
            tab->top_line = target_ln;
            note_app_center_cursor(app, tab);
        }
    }

    note_tab_hist_push(tab, tab->virtual_uri, tab->doc.cursor, tab->top_line);
    if (app->popover != POP_NONE) note_app_close_popover(app, 0);
    note_app_sync_window_title(app);
    app->focus = FOCUS_EDITOR;
    app->fast_paint.valid = 0;
    note_app_set_status_fmt(app, "Help: %s (%s)", hd->title, tab->virtual_uri);
    return 1;
}
