#pragma once

/*
 * app/note_doc_xform.h — Classic Text Power Transforms (Pure C11).
 * Included by app/note_doc.c (after app/note_doc_ops.h / app/note_doc_batch.h).
 */

enum {
    DOC_DEDUPE_INIT_HT_CAP = 16,
    DOC_DEFAULT_WRAP_COLS  = 80,
    DOC_MAX_WRAP_COLS      = 1000,
    DOC_REFLOW_MAX_LINES   = 4096,
    DOC_NUM_PFX_CAP        = 32,
};

static b32 doc_xform_split_body(DocBatchSpan *b, isize min_lines, i64 *out_trail,
                                Str **out_lines, isize *out_n) {
    i64 trail = doc_trailing_eol_len(b->src, b->span);
    i64 body = b->span - trail;
    Str *lines = 0;
    isize n = 0;
    if (body <= 0 || !doc_split_buf_lines(b->src, body, (i64)DOC_SORT_MAX_LINES, &lines, &n) ||
        n < min_lines) {
        os_mem_free(lines);
        doc_batch_end(b);
        return 0;
    }
    *out_trail = trail;
    *out_lines = lines;
    *out_n = n;
    return 1;
}

static b32 doc_xform_commit_sel(NoteDoc *d, DocBatchSpan *b, b32 changed, f64 now_sec) {
    i64 cur = b->had_sel ? (b->r_start + b->out.len) : b->r_start;
    return doc_batch_commit(d, b, changed, cur, b->r_start, b->had_sel && b->out.len > 0, now_sec);
}

b32 doc_dedupe_lines(NoteDoc *d, f64 now_sec) {
    if (!d || d->total_bytes <= 0) return 0;
    DocBatchSpan b;
    if (!doc_batch_begin(d, DOC_SCOPE_SEL_OR_ALL, (i64)DOC_BATCH_MAX_BYTES, 1, &b)) return 0;
    i64 trail = 0;
    Str *lines = 0;
    isize n = 0;
    if (!doc_xform_split_body(&b, 2, &trail, &lines, &n)) return 0;

    isize ht_cap = DOC_DEDUPE_INIT_HT_CAP;
    while (ht_cap < n * 2) ht_cap *= 2;
    i32 *ht = (i32 *)os_mem_calloc((usize)ht_cap, sizeof(i32));
    if (!ht) {
        os_mem_free(lines);
        doc_batch_end(&b);
        return 0;
    }

    u64 mask = (u64)(ht_cap - 1);
    isize keep = 0;
    for (isize i = 0; i < n; ++i) {
        u64 slot = hash64_str(lines[i]) & mask;
        b32 dup = 0;
        while (ht[slot] != 0) {
            if (str_eq(lines[ht[slot] - 1], lines[i])) {
                dup = 1;
                break;
            }
            slot = (slot + 1u) & mask;
        }
        if (!dup) {
            ht[slot] = (i32)(keep + 1);
            lines[keep++] = lines[i];
        }
    }
    os_mem_free(ht);

    if (keep < n) {
        doc_gb_append_lines_joined(&b.out, lines, keep, d->eol);
        if (trail > 0) doc_gb_append(&b.out, b.src + (b.span - trail), trail);
    }
    os_mem_free(lines);
    return doc_xform_commit_sel(d, &b, keep < n, now_sec);
}

b32 doc_remove_blank_lines(NoteDoc *d, f64 now_sec) {
    if (!d || d->total_bytes <= 0) return 0;
    DocBatchSpan b;
    if (!doc_batch_begin(d, DOC_SCOPE_SEL_OR_ALL, (i64)DOC_BATCH_MAX_BYTES, 1, &b)) return 0;
    if (b.span <= 0) {
        doc_batch_end(&b);
        return 0;
    }

    i64 trail = doc_trailing_eol_len(b.src, b.span);
    i64 body = b.span - trail;
    u8 eol_b[DOC_EOL_MAX_LEN];
    i64 eol_n = doc_eol_bytes(d->eol, eol_b);
    b32 emitted = 0;
    b32 removed = 0;
    i64 p = 0;
    while (!b.out.failed) {
        i64 ls = p;
        i64 le = 0;
        i64 eol_len = 0;
        p = doc_buf_next_line(b.src, body, p, &le, &eol_len);
        if (!doc_line_is_blank(b.src + ls, le - ls)) {
            if (emitted) doc_gb_append(&b.out, eol_b, eol_n);
            doc_gb_append(&b.out, b.src + ls, le - ls);
            emitted = 1;
        } else {
            removed = 1;
        }
        if (eol_len == 0) break;
    }
    if (emitted && trail > 0) doc_gb_append(&b.out, b.src + body, trail);
    return doc_xform_commit_sel(d, &b, removed, now_sec);
}

b32 doc_join_lines(NoteDoc *d, f64 now_sec) {
    if (!d || d->total_bytes <= 0) return 0;
    DocBatchSpan b;
    if (!doc_batch_begin(d, DOC_SCOPE_SEL_OR_PAIR, (i64)DOC_BATCH_MAX_BYTES, 1, &b)) return 0;
    if (b.last <= b.first) {
        doc_batch_end(&b);
        return 0;
    }

    i64 join_cur = b.r_start;
    b32 first_line = 1;
    i64 p = 0;
    while (!b.out.failed) {
        i64 ls = p;
        i64 le = 0;
        i64 eol_len = 0;
        p = doc_buf_next_line(b.src, b.span, p, &le, &eol_len);
        i64 s = ls;
        i64 e = le;
        if (!first_line) {
            while (s < e && (b.src[s] == ' ' || b.src[s] == '\t')) s++;
        }
        if (eol_len > 0) {
            while (e > s && (b.src[e - 1] == ' ' || b.src[e - 1] == '\t')) e--;
        }
        if (first_line) {
            if (e > s) doc_gb_append(&b.out, b.src + s, e - s);
            join_cur = b.r_start + b.out.len;
            first_line = 0;
        } else if (e > s) {
            if (b.out.len > 0) {
                u8 sp = ' ';
                doc_gb_append(&b.out, &sp, 1);
            }
            doc_gb_append(&b.out, b.src + s, e - s);
        }
        if (eol_len == 0) break;
    }

    i64 cur = b.had_sel ? (b.r_start + b.out.len) : join_cur;
    i64 anc = b.had_sel ? b.r_start : join_cur;
    return doc_batch_commit(d, &b, 1, cur, anc, b.had_sel && b.out.len > 0, now_sec);
}

static i64 doc_utf8_cols(const u8 *s, i64 len) {
    i64 cols = 0;
    for (i64 i = 0; i < len; ++i) {
        if ((s[i] & (u8)UTF8_CONT_MASK) != (u8)UTF8_CONT_TAG) cols++;
    }
    return cols;
}

static void doc_line_prefix_info(const u8 *s, i64 len, i64 *out_pfx_end, b32 *out_has_marker) {
    i64 p = 0;
    while (p < len && (s[p] == ' ' || s[p] == '\t')) p++;
    i64 ws_end = p;
    b32 has_m = 0;
    if (p < len && s[p] == '>') {
        has_m = 1;
        while (p < len && s[p] == '>') {
            p++;
            if (p < len && s[p] == ' ') p++;
        }
    } else if (p + 1 < len && s[p] == '/' && s[p + 1] == '/') {
        has_m = 1;
        while (p < len && s[p] == '/') p++;
        if (p < len && s[p] == ' ') p++;
    } else if (p + 1 < len && s[p] == '-' && s[p + 1] == '-') {
        has_m = 1;
        p += 2;
        if (p < len && s[p] == ' ') p++;
    } else if (p < len && (s[p] == '#' || s[p] == ';' || s[p] == '*') &&
               (p + 1 == len || s[p + 1] == ' ')) {
        has_m = 1;
        p++;
        if (p < len && s[p] == ' ') p++;
    }
    *out_pfx_end = has_m ? p : ws_end;
    *out_has_marker = has_m;
}

static Str doc_prefix_key(const u8 *s, i64 pfx_end) {
    while (pfx_end > 0 && s[pfx_end - 1] == ' ') pfx_end--;
    return str_make(s, (isize)pfx_end);
}

static b32 doc_reflow_same_para_line(const u8 *s, i64 len, b32 base_m, Str base_key) {
    i64 pe = 0;
    b32 hm = 0;
    doc_line_prefix_info(s, len, &pe, &hm);
    if (doc_line_is_blank(s + pe, len - pe)) return 0;
    if (hm != base_m) return 0;
    return !base_m || str_eq(doc_prefix_key(s, pe), base_key);
}

static void doc_reflow_emit_para(DocGrowBuf *out, const u8 *pfx, i64 pfx_len,
                                 const Str *bodies, isize count, i32 wrap_cols,
                                 const u8 *eol_b, i64 eol_n) {
    i64 pfx_cols = doc_utf8_cols(pfx, pfx_len);
    i64 cur_cols = 0;
    b32 have_word = 0;
    for (isize i = 0; i < count && !out->failed; ++i) {
        const u8 *s = bodies[i].data;
        i64 len = (i64)bodies[i].len;
        i64 k = 0;
        while (k < len && !out->failed) {
            while (k < len && (s[k] == ' ' || s[k] == '\t')) k++;
            i64 ws = k;
            while (k < len && s[k] != ' ' && s[k] != '\t') k++;
            i64 wlen = k - ws;
            if (wlen <= 0) break;
            i64 wcols = doc_utf8_cols(s + ws, wlen);
            if (!have_word) {
                doc_gb_append(out, pfx, pfx_len);
                doc_gb_append(out, s + ws, wlen);
                cur_cols = pfx_cols + wcols;
                have_word = 1;
            } else if (cur_cols + 1 + wcols <= (i64)wrap_cols) {
                u8 sp = ' ';
                doc_gb_append(out, &sp, 1);
                doc_gb_append(out, s + ws, wlen);
                cur_cols += 1 + wcols;
            } else {
                doc_gb_append(out, eol_b, eol_n);
                doc_gb_append(out, pfx, pfx_len);
                doc_gb_append(out, s + ws, wlen);
                cur_cols = pfx_cols + wcols;
            }
        }
    }
}

b32 doc_reflow_paragraph(NoteDoc *d, i32 wrap_cols, f64 now_sec) {
    if (!d || d->total_bytes <= 0) return 0;
    wrap_cols = (wrap_cols <= 0) ? DOC_DEFAULT_WRAP_COLS : i32_clamp(1, wrap_cols, DOC_MAX_WRAP_COLS);

    i64 first = 0;
    i64 last = 0;
    if (doc_sel_range(d, 0, 0)) {
        doc_ensure_indexed_through_off(d, i64_max(d->cursor, d->sel_anchor));
        doc_selected_line_range(d, &first, &last);
    } else {
        doc_ensure_indexed_through_off(d, d->cursor);
        i64 cur_ln = doc_line_from_offset(d, d->cursor);
        i64 total = doc_total_lines(d);
        ArenaTemp scratch = scratch_begin(0, 0);
        u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
        u8 *base_buf = arena_push_raw(scratch.arena, u8, DOC_MAX_AUTO_INDENT);
        i64 clen = lbuf ? doc_read_line(d, cur_ln, lbuf, NOTE_LINE_READ_CAP, 0, 0) : 0;
        i64 cpe = 0;
        b32 cm = 0;
        doc_line_prefix_info(lbuf, clen, &cpe, &cm);
        if (!lbuf || !base_buf || doc_line_is_blank(lbuf + cpe, clen - cpe)) {
            scratch_end(scratch);
            return 0;
        }
        Str bkey_raw = doc_prefix_key(lbuf, cpe);
        isize bkey_n = isize_min(bkey_raw.len, (isize)DOC_MAX_AUTO_INDENT);
        if (bkey_n > 0) mem_copy(base_buf, bkey_raw.data, (usize)bkey_n);
        Str bkey = str_make(base_buf, bkey_n);

        first = cur_ln;
        last = cur_ln;
        while (first > 0 && (last - first + 1) < DOC_REFLOW_MAX_LINES) {
            i64 nlen = doc_read_line(d, first - 1, lbuf, NOTE_LINE_READ_CAP, 0, 0);
            if (!doc_reflow_same_para_line(lbuf, nlen, cm, bkey)) break;
            first--;
        }
        while (last + 1 < total && (last - first + 1) < DOC_REFLOW_MAX_LINES) {
            i64 nlen = doc_read_line(d, last + 1, lbuf, NOTE_LINE_READ_CAP, 0, 0);
            if (!doc_reflow_same_para_line(lbuf, nlen, cm, bkey)) break;
            last++;
        }
        scratch_end(scratch);
    }

    DocBatchSpan b;
    if (!doc_batch_begin_lines(d, first, last, (i64)DOC_BATCH_MAX_BYTES, 1, &b)) return 0;
    i64 trail = 0;
    Str *lines = 0;
    isize n = 0;
    if (!doc_xform_split_body(&b, 1, &trail, &lines, &n)) return 0;

    u8 eol_b[DOC_EOL_MAX_LEN];
    i64 eol_n = doc_eol_bytes(d->eol, eol_b);
    u8 pfx_buf[DOC_MAX_AUTO_INDENT + 2];
    b32 emitted = 0;
    isize i = 0;
    while (i < n && !b.out.failed) {
        i64 pe = 0;
        b32 hm = 0;
        doc_line_prefix_info(lines[i].data, (i64)lines[i].len, &pe, &hm);
        if (doc_line_is_blank(lines[i].data + pe, (i64)lines[i].len - pe)) {
            if (emitted) doc_gb_append(&b.out, eol_b, eol_n);
            if (lines[i].len > 0) doc_gb_append(&b.out, lines[i].data, (i64)lines[i].len);
            emitted = 1;
            i++;
            continue;
        }
        Str bkey = doc_prefix_key(lines[i].data, pe);
        i64 pfx_len = i64_min(pe, (i64)DOC_MAX_AUTO_INDENT);
        if (pfx_len > 0) mem_copy(pfx_buf, lines[i].data, (usize)pfx_len);
        if (hm && pfx_len > 0 && pfx_buf[pfx_len - 1] != ' ') pfx_buf[pfx_len++] = ' ';
        lines[i] = str_slice(lines[i], (isize)pe, lines[i].len);

        isize j = i + 1;
        while (j < n) {
            i64 jpe = 0;
            b32 jhm = 0;
            doc_line_prefix_info(lines[j].data, (i64)lines[j].len, &jpe, &jhm);
            if (doc_line_is_blank(lines[j].data + jpe, (i64)lines[j].len - jpe) ||
                jhm != hm || (hm && !str_eq(doc_prefix_key(lines[j].data, jpe), bkey))) {
                break;
            }
            lines[j] = str_slice(lines[j], (isize)jpe, lines[j].len);
            j++;
        }
        if (emitted) doc_gb_append(&b.out, eol_b, eol_n);
        doc_reflow_emit_para(&b.out, pfx_buf, pfx_len, lines + i, j - i, wrap_cols, eol_b, eol_n);
        emitted = 1;
        i = j;
    }
    if (trail > 0) doc_gb_append(&b.out, b.src + (b.span - trail), trail);
    os_mem_free(lines);
    return doc_xform_commit_sel(d, &b, 1, now_sec);
}

b32 doc_reverse_lines(NoteDoc *d, f64 now_sec) {
    if (!d || d->total_bytes <= 0) return 0;
    DocBatchSpan b;
    if (!doc_batch_begin(d, DOC_SCOPE_SEL_OR_ALL, (i64)DOC_BATCH_MAX_BYTES, 1, &b)) return 0;
    i64 trail = 0;
    Str *lines = 0;
    isize n = 0;
    if (!doc_xform_split_body(&b, 2, &trail, &lines, &n)) return 0;

    for (isize i = 0; i < n / 2; ++i) {
        Str t = lines[i];
        lines[i] = lines[n - 1 - i];
        lines[n - 1 - i] = t;
    }
    doc_gb_append_lines_joined(&b.out, lines, n, d->eol);
    if (trail > 0) doc_gb_append(&b.out, b.src + (b.span - trail), trail);
    os_mem_free(lines);
    return doc_xform_commit_sel(d, &b, 1, now_sec);
}

b32 doc_number_lines(NoteDoc *d, f64 now_sec) {
    if (!d || d->total_bytes <= 0) return 0;
    DocBatchSpan b;
    if (!doc_batch_begin(d, DOC_SCOPE_SEL_OR_ALL, (i64)DOC_BATCH_MAX_BYTES, 1, &b)) return 0;
    if (b.span <= 0) {
        doc_batch_end(&b);
        return 0;
    }

    i64 trail = doc_trailing_eol_len(b.src, b.span);
    i64 body = b.span - trail;
    char num_buf[DOC_NUM_PFX_CAP];
    i64 line_num = 1;
    i64 p = 0;
    while (!b.out.failed) {
        i64 ls = p;
        i64 le = 0;
        i64 eol_len = 0;
        p = doc_buf_next_line(b.src, body, p, &le, &eol_len);
        isize nlen = cstr_fmt(num_buf, DOC_NUM_PFX_CAP, "%lld. ", line_num);
        doc_track_pos_ins(b.orig_cur, &b.new_cur, b.r_start + ls, (i64)nlen);
        doc_track_pos_ins(b.orig_anc, &b.new_anc, b.r_start + ls, (i64)nlen);
        doc_gb_append(&b.out, (const u8 *)num_buf, (i64)nlen);
        if (le > ls) doc_gb_append(&b.out, b.src + ls, le - ls);
        if (eol_len > 0) doc_gb_append(&b.out, b.src + le, eol_len);
        else break;
        line_num++;
    }
    if (trail > 0) doc_gb_append(&b.out, b.src + body, trail);
    return doc_batch_commit(d, &b, 1, b.new_cur, b.new_anc, b.had_sel, now_sec);
}

b32 doc_ensure_final_newline(NoteDoc *d, f64 now_sec) {
    if (!d || d->is_binary || d->total_bytes <= 0) return 0;
    u8 last_b = 0;
    if (doc_read_bytes(d, d->total_bytes - 1, &last_b, 1) != 1) return 0;
    if (last_b == '\n' || last_b == '\r') return 0;
    u8 eol_b[DOC_EOL_MAX_LEN];
    i64 eol_n = doc_eol_bytes(d->eol, eol_b);
    if (eol_n <= 0) return 0;
    i64 saved_cur = d->cursor;
    i64 saved_anc = d->sel_anchor;
    b32 saved_sel = d->has_sel;
    doc_move_cursor(d, d->total_bytes, 0);
    b32 ok = doc_insert_text(d, str_make(eol_b, (isize)eol_n), now_sec, 0);
    d->cursor = saved_cur;
    d->sel_anchor = saved_anc;
    d->has_sel = saved_sel;
    return ok;
}

static b32 doc_parse_lead_f64(Str s, f64 *out_v) {
    isize p = 0;
    while (p < s.len && (s.data[p] == ' ' || s.data[p] == '\t')) p++;
    if (p >= s.len) return 0;
    isize start = p;
    if (s.data[p] == '+' || s.data[p] == '-') p++;
    b32 any = 0;
    while (p < s.len && ascii_is_digit(s.data[p])) {
        p++;
        any = 1;
    }
    if (p < s.len && s.data[p] == '.') {
        p++;
        while (p < s.len && ascii_is_digit(s.data[p])) {
            p++;
            any = 1;
        }
    }
    if (!any) return 0;
    return str_parse_f64(str_slice(s, start, p), out_v);
}

static i32 doc_str_cmp_ex(Str a, Str b, b32 ignore_case, b32 numeric) {
    if (numeric) {
        f64 va = 0.0;
        f64 vb = 0.0;
        if (doc_parse_lead_f64(a, &va) && doc_parse_lead_f64(b, &vb)) {
            if (va < vb) return -1;
            if (va > vb) return 1;
        }
    }
    b32 nocase = (ignore_case || numeric) ? 1 : 0;
    isize i = 0;
    isize j = 0;
    while (i < a.len && j < b.len) {
        u8 ca = a.data[i];
        u8 cb = b.data[j];
        if (numeric && ca >= '0' && ca <= '9' && cb >= '0' && cb <= '9') {
            isize ai0 = i;
            isize bj0 = j;
            while (i < a.len && a.data[i] == '0') i++;
            while (j < b.len && b.data[j] == '0') j++;
            isize ai1 = i;
            isize bj1 = j;
            while (i < a.len && a.data[i] >= '0' && a.data[i] <= '9') i++;
            while (j < b.len && b.data[j] >= '0' && b.data[j] <= '9') j++;
            isize la = i - ai1;
            isize lb = j - bj1;
            if (la != lb) return (la < lb) ? -1 : 1;
            for (isize k = 0; k < la; ++k) {
                if (a.data[ai1 + k] != b.data[bj1 + k]) {
                    return (a.data[ai1 + k] < b.data[bj1 + k]) ? -1 : 1;
                }
            }
            if ((i - ai0) != (j - bj0)) return ((i - ai0) < (j - bj0)) ? -1 : 1;
            continue;
        }
        if (nocase) {
            if (ca >= 'A' && ca <= 'Z') ca = (u8)(ca + ('a' - 'A'));
            if (cb >= 'A' && cb <= 'Z') cb = (u8)(cb + ('a' - 'A'));
        }
        if (ca != cb) return (ca < cb) ? -1 : 1;
        i++;
        j++;
    }
    if (i < a.len) return 1;
    if (j < b.len) return -1;
    return 0;
}

static void doc_merge_sort_lines_ex(Str *arr, Str *tmp, isize count,
                                    b32 desc, b32 ignore_case, b32 numeric) {
    for (isize w = 1; w < count; w *= 2) {
        for (isize i = 0; i < count; i += w * 2) {
            isize mid = isize_min(i + w, count);
            isize right = isize_min(i + w * 2, count);
            isize a = i;
            isize b = mid;
            isize k = i;
            while (a < mid && b < right) {
                i32 c = doc_str_cmp_ex(arr[a], arr[b], ignore_case, numeric);
                if (desc) c = -c;
                tmp[k++] = (c <= 0) ? arr[a++] : arr[b++];
            }
            while (a < mid) tmp[k++] = arr[a++];
            while (b < right) tmp[k++] = arr[b++];
        }
        mem_copy(arr, tmp, (usize)count * sizeof(Str));
    }
}

b32 doc_sort_lines_ex(NoteDoc *d, b32 desc, b32 ignore_case, b32 numeric, f64 now_sec) {
    if (!d || d->total_bytes <= 0) return 0;
    DocBatchSpan b;
    if (!doc_batch_begin(d, DOC_SCOPE_MULTISEL_ALL, (i64)DOC_BATCH_MAX_BYTES, 1, &b)) return 0;
    if (b.span <= 0 || b.last - b.first + 1 <= 1 || b.last - b.first + 1 > DOC_SORT_MAX_LINES) {
        doc_batch_end(&b);
        return 0;
    }
    Str *lines = 0;
    isize li = 0;
    if (!doc_split_buf_lines(b.src, b.span, (i64)DOC_SORT_MAX_LINES, &lines, &li) || li <= 1) {
        os_mem_free(lines);
        doc_batch_end(&b);
        return 0;
    }
    Str *tmp = (Str *)os_mem_alloc((usize)li * sizeof(Str));
    if (!tmp) {
        os_mem_free(lines);
        doc_batch_end(&b);
        return 0;
    }
    doc_merge_sort_lines_ex(lines, tmp, li, desc, ignore_case, numeric);
    doc_gb_append_lines_joined(&b.out, lines, li, d->eol);
    os_mem_free(lines);
    os_mem_free(tmp);
    return doc_batch_commit(d, &b, 1, b.r_start, b.r_start, 0, now_sec);
}

static inline b32 doc_ident_is_word_ch(u8 c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_' || c == '-';
}

static inline u8 doc_ascii_lower_b(u8 c) {
    return (c >= 'A' && c <= 'Z') ? (u8)(c + ('a' - 'A')) : c;
}

static inline u8 doc_ascii_upper_b(u8 c) {
    return (c >= 'a' && c <= 'z') ? (u8)(c - ('a' - 'A')) : c;
}

/* mode: 0 = camelCase, 1 = snake_case, 2 = kebab-case */
b32 doc_transform_ident_case(NoteDoc *d, i32 mode, f64 now_sec) {
    if (!d || d->total_bytes <= 0 || mode < 0 || mode > 2) return 0;
    i64 lo = 0;
    i64 hi = 0;
    b32 had_sel = doc_sel_range(d, &lo, &hi);
    if (!had_sel) {
        lo = d->cursor;
        hi = d->cursor;
        u8 ch = 0;
        while (lo > 0 && doc_read_bytes(d, lo - 1, &ch, 1) == 1 && doc_ident_is_word_ch(ch)) lo--;
        while (hi < d->total_bytes && doc_read_bytes(d, hi, &ch, 1) == 1 && doc_ident_is_word_ch(ch)) hi++;
    }
    i64 span = hi - lo;
    if (span <= 0 || span > (i64)DOC_BATCH_MAX_BYTES) return 0;

    u8 *src = (u8 *)os_mem_alloc((usize)span);
    u8 *dst = (u8 *)os_mem_alloc((usize)span * 2 + 1);
    if (!src || !dst) {
        os_mem_free(src);
        os_mem_free(dst);
        return 0;
    }
    if (doc_read_bytes(d, lo, src, span) != span) {
        os_mem_free(src);
        os_mem_free(dst);
        return 0;
    }

    i64 out_n = 0;
    b32 cap_next = 0;
    b32 need_sep = 0;
    u8 sep = (mode == 1) ? '_' : '-';
    for (i64 i = 0; i < span; ++i) {
        u8 c = src[i];
        if (c == '_' || c == '-') {
            if (out_n > 0) {
                if (mode == 0) cap_next = 1;
                else need_sep = 1;
            }
            continue;
        }
        b32 is_up = (c >= 'A' && c <= 'Z');
        if (mode == 0) {
            if (out_n == 0) dst[out_n++] = doc_ascii_lower_b(c);
            else if (cap_next) {
                dst[out_n++] = doc_ascii_upper_b(c);
                cap_next = 0;
            } else {
                dst[out_n++] = c;
            }
        } else {
            if (is_up && out_n > 0 && !need_sep) {
                u8 prev = src[i - 1];
                b32 prev_lo = (prev >= 'a' && prev <= 'z') || (prev >= '0' && prev <= '9');
                b32 prev_up = (prev >= 'A' && prev <= 'Z');
                b32 next_lo = (i + 1 < span && src[i + 1] >= 'a' && src[i + 1] <= 'z');
                if (prev_lo || (prev_up && next_lo)) need_sep = 1;
            }
            if (need_sep && out_n > 0 && dst[out_n - 1] != sep) {
                dst[out_n++] = sep;
            }
            need_sep = 0;
            dst[out_n++] = doc_ascii_lower_b(c);
        }
    }

    b32 changed = (out_n != span) || (mem_cmp(src, dst, (usize)span) != 0);
    os_mem_free(src);
    if (!changed) {
        os_mem_free(dst);
        return 0;
    }
    b32 ok = doc_replace_range(d, lo, hi, str_make(dst, (isize)out_n), lo + out_n, lo, had_sel, now_sec);
    os_mem_free(dst);
    return ok;
}
