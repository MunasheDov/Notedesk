#pragma once

/* app/note_autopair.h — Auto-closing brackets/quotes, skip-over & paired backspace (Pure C11). */

static inline b32 note_v3_auto_close_pairs(const NoteApp *app) {
    const NoteAppV3State *v3 = note_app_v3_get(app);
    return v3 ? v3->auto_close_pairs : 1;
}

static inline u8 note_autopair_closer_for(u8 ch) {
    if (ch == '(') return ')';
    if (ch == '[') return ']';
    if (ch == '{') return '}';
    if (ch == '"') return '"';
    if (ch == '\'') return '\'';
    if (ch == '`') return '`';
    return 0;
}

static inline b32 note_autopair_is_closer(u8 ch) {
    return ch == ')' || ch == ']' || ch == '}' || ch == '"' || ch == '\'' || ch == '`';
}

static inline b32 note_autopair_is_quote(u8 ch) {
    return ch == '"' || ch == '\'' || ch == '`';
}

static inline b32 note_autopair_is_alnum_u(u8 ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
           (ch >= '0' && ch <= '9') || ch == '_';
}

static inline b32 note_autopair_allow_after(u8 ch, b32 is_eof) {
    if (is_eof) return 1;
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' ||
           ch == ')' || ch == ']' || ch == '}' || ch == ',' || ch == ';' || ch == ':';
}

static inline b32 note_autopair_read_byte(const NoteDoc *d, i64 off, u8 *out_ch) {
    if (!d || off < 0 || off >= d->total_bytes) return 0;
    return doc_read_bytes(d, off, out_ch, 1) == 1;
}

static inline b32 note_autopair_handle_text(NoteApp *app, NoteTab *tab, Str typed,
                                            f64 now_sec, b32 *out_moved) {
    if (!app || !tab || tab->doc.is_binary || !note_v3_auto_close_pairs(app)) return 0;
    if (typed.len != 1 || note_mc_count(tab) > 1 || doc_sel_range(&tab->doc, 0, 0)) return 0;
    u8 ch = typed.data[0];
    i64 cur = tab->doc.cursor;
    u8 next_b = 0;
    b32 has_next = note_autopair_read_byte(&tab->doc, cur, &next_b);
    u8 prev_b = 0;
    b32 has_prev = note_autopair_read_byte(&tab->doc, cur - 1, &prev_b);

    /* Skip-over matching closer already at cursor. */
    if (note_autopair_is_closer(ch) && has_next && next_b == ch) {
        if (!note_autopair_is_quote(ch) || !has_prev || prev_b != '\\') {
            doc_move_cursor(&tab->doc, cur + 1, 0);
            if (out_moved) *out_moved = 1;
            return 1;
        }
    }

    u8 closer = note_autopair_closer_for(ch);
    if (!closer) return 0;
    if (!note_autopair_allow_after(next_b, !has_next)) return 0;
    if (note_autopair_is_quote(ch) && has_prev && note_autopair_is_alnum_u(prev_b)) return 0;

    u8 pair[2] = { ch, closer };
    if (!doc_insert_text(&tab->doc, str_make(pair, 2), now_sec, 0)) return 0;
    doc_move_cursor(&tab->doc, cur + 1, 0);
    return 1;
}

static inline b32 note_autopair_handle_backspace(NoteApp *app, NoteTab *tab, u32 mods, f64 now_sec) {
    if (!app || !tab || tab->doc.is_binary || !note_v3_auto_close_pairs(app)) return 0;
    if (mods != 0 || note_mc_count(tab) > 1 || doc_sel_range(&tab->doc, 0, 0)) return 0;
    i64 cur = tab->doc.cursor;
    u8 prev_b = 0;
    u8 next_b = 0;
    if (!note_autopair_read_byte(&tab->doc, cur - 1, &prev_b)) return 0;
    if (!note_autopair_read_byte(&tab->doc, cur, &next_b)) return 0;
    u8 closer = note_autopair_closer_for(prev_b);
    if (!closer || next_b != closer) return 0;
    return doc_replace_range(&tab->doc, cur - 1, cur + 1, STR_EMPTY, cur - 1, cur - 1, 0, now_sec);
}
