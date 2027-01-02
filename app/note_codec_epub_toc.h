#pragma once

/*
 * app/note_codec_epub_toc.h — EPUB3 Navigation, EPUB2 NCX TOC & Anchor Indexing (Pure C11).
 *
 * Included by app/note_codec_epub.h after EpubPackage and path/entity helpers.
 * Parses EPUB3 nav documents (properties="nav") and EPUB2 NCX (<navMap>/<navPoint>),
 * tracks spine chapter start lines and element id/name anchors, emits clickable
 * Markdown Table of Contents links, and stores structured TOC TSV in NoteAssetStore.
 * Zero libc/POSIX headers, zero recursion, Win64 -Wstack-usage=4096 safe.
 */

enum {
    EPUB_TOC_MAX_ENTRIES  = 512,
    EPUB_TOC_MAX_ANCHORS  = 16384,
    EPUB_TOC_CH_RESERVE   = 256,
    EPUB_TOC_MAX_HEADINGS = 512,
    EPUB_TOC_MAX_LEVEL    = 4,
    EPUB_TOC_MIN_BLOCK_N  = 2,
    EPUB_TOC_INDENT_SP    = 2,
    EPUB_TOC_H2_LVL       = 2,
    EPUB_TOC_SLUG_CAP     = 128,
    EPUB_TOC_LINE_CAP     = 64,
    EPUB_TOC_SYNTH_CAP    = 32,
    EPUB_URI_ENC_MUL      = 3,
    EPUB_URI_HEX_MASK     = 0x0Fu,
};

typedef struct {
    Str title;
    Str href_path;
    Str href_frag;
    u8  level;
    i64 target_line;
} EpubTocEntry;

typedef struct {
    EpubTocEntry *entries;
    i32           count;
    i32           cap;
} EpubTocList;

typedef struct {
    Str zip_path;
    Str id;
    i64 line;
} EpubAnchor;

typedef struct {
    EpubAnchor *items;
    i32         count;
    i32         cap;
} EpubAnchorTable;

typedef struct {
    i64 line;
    u8  level;
    Str title;
} EpubHeadingRec;

typedef struct {
    EpubHeadingRec *items;
    i32             count;
    i32             cap;
} EpubHeadingList;

static b32 epub_toc_has_token_nocase(Str list, Str tok) {
    if (list.len <= 0 || tok.len <= 0) return 0;
    isize i = 0;
    while (i < list.len) {
        while (i < list.len && ascii_is_space(list.data[i])) i++;
        isize s = i;
        while (i < list.len && !ascii_is_space(list.data[i])) i++;
        if (i > s && str_eq_nocase(str_slice(list, s, i), tok)) return 1;
    }
    return 0;
}

static Str epub_toc_clean_title(Arena *a, Str raw) {
    if (!a || raw.len <= 0 || !raw.data) return STR_EMPTY;
    u8 *dst = arena_push_raw(a, u8, raw.len + 1);
    isize out = 0;
    b32 pending_sp = 0;
    for (isize i = 0; i < raw.len; ++i) {
        u8 c = raw.data[i];
        if (ascii_is_space(c)) {
            if (out > 0) pending_sp = 1;
            continue;
        }
        if (pending_sp) {
            dst[out++] = ' ';
            pending_sp = 0;
        }
        dst[out++] = c;
    }
    dst[out] = 0u;
    return str_make(dst, out);
}

static void epub_toc_split_href(Arena *a, Str base_dir, Str raw_href, Str *out_path, Str *out_frag) {
    if (out_path) *out_path = STR_EMPTY;
    if (out_frag) *out_frag = STR_EMPTY;
    Str s = str_trim(raw_href);
    if (s.len <= 0 || epub_is_remote_uri(s)) return;
    isize hash = IDX_NONE;
    for (isize i = 0; i < s.len; ++i) {
        if (s.data[i] == '#') {
            hash = i;
            break;
        }
    }
    Str path_part = (hash >= 0) ? str_slice(s, 0, hash) : s;
    Str frag_part = (hash >= 0 && hash + 1 < s.len) ? str_slice(s, hash + 1, s.len) : STR_EMPTY;
    if (out_path && path_part.len > 0) {
        *out_path = epub_resolve_path(a, base_dir, path_part);
    }
    if (out_frag && frag_part.len > 0) {
        *out_frag = str_trim(epub_percent_decode(a, frag_part));
    }
}

static void epub_toc_push(EpubTocList *toc, Arena *a, Str title, Str href_path, Str href_frag, i32 level) {
    if (!toc || !toc->entries || toc->count >= toc->cap) return;
    Str clean = epub_toc_clean_title(a, title);
    if (clean.len <= 0) return;
    i32 lvl = i32_clamp(1, level, EPUB_TOC_MAX_LEVEL);
    EpubTocEntry *e = &toc->entries[toc->count++];
    e->title       = clean;
    e->href_path   = href_path;
    e->href_frag   = href_frag;
    e->level       = (u8)lvl;
    e->target_line = IDX_NONE;
}

static void epub_anchor_push(EpubAnchorTable *at, Arena *a, Str zip_path, Str id, i64 line) {
    if (!at || !at->items || zip_path.len <= 0) return;
    Str clean_id = str_trim(id);
    i32 limit = (clean_id.len > 0 && at->cap > EPUB_TOC_CH_RESERVE)
                ? (at->cap - EPUB_TOC_CH_RESERVE) : at->cap;
    if (at->count >= limit) return;
    for (i32 i = at->count - 1; i >= 0 && str_eq(at->items[i].zip_path, zip_path); --i) {
        if (str_eq(at->items[i].id, clean_id)) return;
    }
    EpubAnchor *an = &at->items[at->count++];
    an->zip_path = zip_path;
    an->id       = (clean_id.len > 0) ? str_clone(a, clean_id) : STR_EMPTY;
    an->line     = line;
}

static void epub_heading_push(EpubHeadingList *hl, Arena *a, i64 line, i32 level, Str title) {
    if (!hl || !hl->items || hl->count >= hl->cap) return;
    Str clean = epub_toc_clean_title(a, title);
    if (clean.len <= 0) return;
    EpubHeadingRec *rec = &hl->items[hl->count++];
    rec->line  = line;
    rec->level = (u8)i32_clamp(1, level, EPUB_TOC_MAX_LEVEL);
    rec->title = clean;
}

static void epub_parse_nav_toc(Arena *persist, Arena *tmp, Str nav_xml, Str nav_dir,
                               b32 require_toc_type, EpubTocList *toc) {
    XmlReader r = xml_reader_from_str(nav_xml);
    XmlTok tok;
    XmlBuf lbl;
    mem_zero(&lbl, sizeof(lbl));

    i32 nav_depth = 0;
    i32 toc_nav_depth = 0;
    i32 ol_depth = 0;
    b32 pending_nav = 0;
    b32 nav_is_toc = 0;
    b32 pending_a = 0;
    b32 in_a = 0;
    Str a_href = STR_EMPTY;

    while (xml_next(&r, &tok)) {
        if (tok.kind != XML_ATTR) {
            if (pending_nav) {
                pending_nav = 0;
                if (toc_nav_depth == 0 && (nav_is_toc || !require_toc_type)) {
                    toc_nav_depth = nav_depth;
                    ol_depth = 0;
                }
            }
            if (pending_a) {
                pending_a = 0;
                if (toc_nav_depth > 0 && a_href.len > 0) {
                    in_a = 1;
                    lbl.len = 0;
                }
            }
        }

        if (tok.kind == XML_OPEN_TAG || tok.kind == XML_SELF_CLOSE_TAG) {
            b32 open = (tok.kind == XML_OPEN_TAG) ? 1 : 0;
            if (str_eq_nocase(tok.name, STR("nav")) && open) {
                nav_depth++;
                if (toc_nav_depth == 0) {
                    pending_nav = 1;
                    nav_is_toc = 0;
                }
            } else if (toc_nav_depth > 0 && open) {
                if (str_eq_nocase(tok.name, STR("ol")) || str_eq_nocase(tok.name, STR("ul"))) {
                    ol_depth++;
                } else if (str_eq_nocase(tok.name, STR("a"))) {
                    pending_a = 1;
                    a_href = STR_EMPTY;
                }
            }
        } else if (tok.kind == XML_ATTR) {
            if (pending_nav) {
                if (str_eq_nocase(tok.name, STR("type")) &&
                    epub_toc_has_token_nocase(tok.value, STR("toc"))) {
                    nav_is_toc = 1;
                } else if (str_eq_nocase(tok.name, STR("role")) &&
                           epub_toc_has_token_nocase(tok.value, STR("doc-toc"))) {
                    nav_is_toc = 1;
                }
            } else if (pending_a && str_eq_nocase(tok.name, STR("href"))) {
                a_href = epub_unescape_text(tmp, tok.value);
            }
        } else if (tok.kind == XML_CLOSE_TAG) {
            if (str_eq_nocase(tok.name, STR("a")) && in_a) {
                in_a = 0;
                if (lbl.len > 0 && a_href.len > 0) {
                    Str hp = STR_EMPTY;
                    Str hf = STR_EMPTY;
                    epub_toc_split_href(persist, nav_dir, a_href, &hp, &hf);
                    if (hp.len > 0 || hf.len > 0) {
                        i32 lvl = (ol_depth > 0) ? ol_depth : 1;
                        epub_toc_push(toc, persist, str_make(lbl.data, lbl.len), hp, hf, lvl);
                    }
                }
                lbl.len = 0;
                a_href = STR_EMPTY;
            } else if (toc_nav_depth > 0 &&
                       (str_eq_nocase(tok.name, STR("ol")) || str_eq_nocase(tok.name, STR("ul")))) {
                if (ol_depth > 0) ol_depth--;
            } else if (str_eq_nocase(tok.name, STR("nav"))) {
                if (toc_nav_depth > 0 && nav_depth == toc_nav_depth) break;
                if (nav_depth > 0) nav_depth--;
            }
        } else if ((tok.kind == XML_TEXT || tok.kind == XML_CDATA) && in_a) {
            Str dec = (tok.kind == XML_TEXT) ? epub_unescape_text(tmp, tok.value) : tok.value;
            (void)xml_buf_append_raw(&lbl, dec);
        }
    }
    xml_buf_free(&lbl);
}

static void epub_ncx_flush_cur(Arena *persist, Str ncx_dir, XmlBuf *lbl, Str *io_src,
                               i32 lvl, b32 *io_flushed, EpubTocList *toc) {
    if (*io_flushed) return;
    *io_flushed = 1;
    if (lbl->len > 0 && io_src->len > 0) {
        Str hp = STR_EMPTY;
        Str hf = STR_EMPTY;
        epub_toc_split_href(persist, ncx_dir, *io_src, &hp, &hf);
        if (hp.len > 0 || hf.len > 0) {
            epub_toc_push(toc, persist, str_make(lbl->data, lbl->len), hp, hf, (lvl > 0) ? lvl : 1);
        }
    }
    lbl->len = 0;
    *io_src = STR_EMPTY;
}

static void epub_parse_ncx_toc(Arena *persist, Arena *tmp, Str ncx_xml, Str ncx_dir, EpubTocList *toc) {
    XmlReader r = xml_reader_from_str(ncx_xml);
    XmlTok tok;
    XmlBuf lbl;
    mem_zero(&lbl, sizeof(lbl));

    b32 in_map = 0;
    i32 nav_depth = 0;
    b32 in_label = 0;
    b32 in_text = 0;
    b32 cur_content = 0;
    b32 cur_flushed = 1;
    i32 cur_lvl = 0;
    Str cur_src = STR_EMPTY;

    while (xml_next(&r, &tok)) {
        if (tok.kind != XML_ATTR) cur_content = 0;

        if (tok.kind == XML_OPEN_TAG || tok.kind == XML_SELF_CLOSE_TAG) {
            b32 open = (tok.kind == XML_OPEN_TAG) ? 1 : 0;
            if (str_eq_nocase(tok.name, STR("navMap")) && open) {
                in_map = 1;
            } else if (in_map && str_eq_nocase(tok.name, STR("navPoint")) && open) {
                epub_ncx_flush_cur(persist, ncx_dir, &lbl, &cur_src, cur_lvl, &cur_flushed, toc);
                nav_depth++;
                cur_lvl = nav_depth;
                cur_flushed = 0;
                lbl.len = 0;
                cur_src = STR_EMPTY;
            } else if (nav_depth > 0 && str_eq_nocase(tok.name, STR("navLabel")) && open) {
                in_label = 1;
            } else if (in_label && str_eq_nocase(tok.name, STR("text")) && open) {
                in_text = 1;
            } else if (nav_depth > 0 && str_eq_nocase(tok.name, STR("content"))) {
                cur_content = 1;
            }
        } else if (tok.kind == XML_ATTR) {
            if (cur_content && str_eq_nocase(tok.name, STR("src"))) {
                cur_src = epub_unescape_text(tmp, tok.value);
            }
        } else if (tok.kind == XML_CLOSE_TAG) {
            if (str_eq_nocase(tok.name, STR("text"))) {
                in_text = 0;
            } else if (str_eq_nocase(tok.name, STR("navLabel"))) {
                in_label = 0;
                in_text = 0;
            } else if (str_eq_nocase(tok.name, STR("navPoint"))) {
                epub_ncx_flush_cur(persist, ncx_dir, &lbl, &cur_src, cur_lvl, &cur_flushed, toc);
                if (nav_depth > 0) nav_depth--;
            } else if (str_eq_nocase(tok.name, STR("navMap"))) {
                in_map = 0;
            }
        } else if ((tok.kind == XML_TEXT || tok.kind == XML_CDATA) && in_text) {
            Str dec = (tok.kind == XML_TEXT) ? epub_unescape_text(tmp, tok.value) : tok.value;
            (void)xml_buf_append_raw(&lbl, dec);
        }
    }
    epub_ncx_flush_cur(persist, ncx_dir, &lbl, &cur_src, cur_lvl, &cur_flushed, toc);
    xml_buf_free(&lbl);
}

static void epub_load_toc(const ZipArchive *z, const EpubPackage *pkg,
                          Arena *persist, Arena *tmp, Str opf_dir, EpubTocList *toc) {
    /* 1) EPUB3 Navigation Document: manifest item with properties="nav" */
    for (i32 i = 0; i < pkg->count && toc->count == 0; ++i) {
        if (!epub_toc_has_token_nocase(pkg->items[i].properties, STR("nav"))) continue;
        ArenaTemp at = arena_temp_begin(tmp);
        Str nav_path = epub_resolve_path(tmp, opf_dir, pkg->items[i].href);
        const ZipEntry *ze = (nav_path.len > 0) ? zip_find(z, nav_path) : 0;
        Str nav_xml = STR_EMPTY;
        if (ze && zip_extract(z, ze, tmp, tmp, EPUB_MAX_XML_BYTES, &nav_xml)) {
            Str nav_dir = epub_dir_of(nav_path);
            epub_parse_nav_toc(persist, tmp, nav_xml, nav_dir, 1, toc);
            if (toc->count == 0) epub_parse_nav_toc(persist, tmp, nav_xml, nav_dir, 0, toc);
        }
        arena_temp_end(at);
        break;
    }
    if (toc->count > 0) return;

    /* 2) EPUB2 NCX TOC: <spine toc="id"> or media-type="application/x-dtbncx+xml" */
    const EpubManifestItem *ncx = (pkg->spine_toc_id.len > 0)
                                  ? epub_find_manifest(pkg, pkg->spine_toc_id) : 0;
    if (!ncx) {
        for (i32 i = 0; i < pkg->count; ++i) {
            if (str_eq_nocase(pkg->items[i].media_type, STR("application/x-dtbncx+xml"))) {
                ncx = &pkg->items[i];
                break;
            }
        }
    }
    if (!ncx) {
        for (i32 i = 0; i < pkg->count; ++i) {
            if (str_ends_with_nocase(pkg->items[i].href, STR(".ncx"))) {
                ncx = &pkg->items[i];
                break;
            }
        }
    }
    if (!ncx || ncx->href.len <= 0) return;

    ArenaTemp at = arena_temp_begin(tmp);
    Str ncx_path = epub_resolve_path(tmp, opf_dir, ncx->href);
    const ZipEntry *ze = (ncx_path.len > 0) ? zip_find(z, ncx_path) : 0;
    Str ncx_xml = STR_EMPTY;
    if (ze && zip_extract(z, ze, tmp, tmp, EPUB_MAX_XML_BYTES, &ncx_xml)) {
        epub_parse_ncx_toc(persist, tmp, ncx_xml, epub_dir_of(ncx_path), toc);
    }
    arena_temp_end(at);
}

static Str epub_toc_title_for_chapter(const EpubTocList *toc, Str ch_path) {
    if (!toc || ch_path.len <= 0) return STR_EMPTY;
    for (i32 i = 0; i < toc->count; ++i) {
        if (toc->entries[i].href_frag.len == 0 && toc->entries[i].title.len > 0 &&
            str_eq_nocase(toc->entries[i].href_path, ch_path)) {
            return toc->entries[i].title;
        }
    }
    for (i32 i = 0; i < toc->count; ++i) {
        if (toc->entries[i].title.len > 0 && str_eq_nocase(toc->entries[i].href_path, ch_path)) {
            return toc->entries[i].title;
        }
    }
    return STR_EMPTY;
}

static b32 epub_xhtml_has_heading(Str xhtml) {
    XmlReader r = xml_reader_from_str(xhtml);
    XmlTok tok;
    i32 skip_d = 0;
    i32 head_d = 0;
    while (xml_next(&r, &tok)) {
        if (tok.kind == XML_OPEN_TAG) {
            if (str_eq_nocase(tok.name, STR("head")) || str_eq_nocase(tok.name, STR("style")) ||
                str_eq_nocase(tok.name, STR("script"))) {
                skip_d++;
            } else if (skip_d == 0 && tok.name.len == EPUB_TAIL_TWO &&
                       ascii_lower(tok.name.data[0]) == 'h' &&
                       tok.name.data[1] >= '1' && tok.name.data[1] <= (u8)('0' + EPUB_MAX_HEADING)) {
                head_d++;
            }
        } else if (tok.kind == XML_CLOSE_TAG) {
            if (str_eq_nocase(tok.name, STR("head")) || str_eq_nocase(tok.name, STR("style")) ||
                str_eq_nocase(tok.name, STR("script"))) {
                if (skip_d > 0) skip_d--;
            } else if (skip_d == 0 && head_d > 0 && tok.name.len == EPUB_TAIL_TWO &&
                       ascii_lower(tok.name.data[0]) == 'h' &&
                       tok.name.data[1] >= '1' && tok.name.data[1] <= (u8)('0' + EPUB_MAX_HEADING)) {
                head_d--;
            }
        } else if ((tok.kind == XML_TEXT || tok.kind == XML_CDATA) && skip_d == 0 && head_d > 0) {
            if (str_trim(tok.value).len > 0) return 1;
        }
    }
    return 0;
}

static b32 epub_anchor_find(const EpubAnchorTable *at, Str zip_path, Str id, i64 *out_line) {
    if (!at || !at->items) return 0;
    for (i32 pass = 0; pass < EPUB_TAIL_TWO; ++pass) {
        for (i32 i = 0; i < at->count; ++i) {
            const EpubAnchor *an = &at->items[i];
            b32 path_ok = (zip_path.len == 0) ? 1
                          : (pass == 0 ? str_eq(an->zip_path, zip_path) : str_eq_nocase(an->zip_path, zip_path));
            b32 id_ok   = (pass == 0) ? str_eq(an->id, id) : str_eq_nocase(an->id, id);
            if (path_ok && id_ok) {
                if (out_line) *out_line = an->line;
                return 1;
            }
        }
    }
    return 0;
}

static void epub_toc_resolve_or_synthesize(EpubTocList *toc, Arena *persist,
                                           const EpubAnchorTable *anchors,
                                           const EpubHeadingList *headings) {
    if (!toc) return;
    if (toc->count > 0) {
        for (i32 i = 0; i < toc->count; ++i) {
            EpubTocEntry *e = &toc->entries[i];
            i64 ln = IDX_NONE;
            if (e->href_frag.len > 0 && e->href_path.len > 0) {
                (void)epub_anchor_find(anchors, e->href_path, e->href_frag, &ln);
            }
            if (ln < 0 && e->href_path.len > 0) {
                (void)epub_anchor_find(anchors, e->href_path, STR_EMPTY, &ln);
            }
            if (ln < 0 && e->href_frag.len > 0) {
                (void)epub_anchor_find(anchors, STR_EMPTY, e->href_frag, &ln);
            }
            e->target_line = (ln >= 0) ? ln : 0;
        }
        return;
    }

    if (headings && headings->count > 0) {
        for (i32 i = 0; i < headings->count && toc->count < toc->cap; ++i) {
            epub_toc_push(toc, persist, headings->items[i].title, STR_EMPTY, STR_EMPTY,
                          (i32)headings->items[i].level);
            if (toc->count > 0) toc->entries[toc->count - 1].target_line = headings->items[i].line;
        }
        return;
    }

    if (anchors && anchors->count > 0) {
        i32 ch_num = 0;
        for (i32 i = 0; i < anchors->count && toc->count < toc->cap; ++i) {
            if (anchors->items[i].id.len != 0) continue;
            ch_num++;
            char tbuf[EPUB_TOC_SYNTH_CAP];
            cstr_fmt(tbuf, (isize)sizeof(tbuf), "Chapter %d", ch_num);
            epub_toc_push(toc, persist, str_from_cstr(tbuf), anchors->items[i].zip_path, STR_EMPTY, 1);
            if (toc->count > 0) toc->entries[toc->count - 1].target_line = anchors->items[i].line;
        }
    }
}

static Str epub_slugify_into(Str text, char *out, isize cap) {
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

static Str epub_heading_at_line(const EpubHeadingList *hl, i64 body_line) {
    if (!hl || !hl->items) return STR_EMPTY;
    for (i32 i = 0; i < hl->count; ++i) {
        if (hl->items[i].line == body_line) return hl->items[i].title;
    }
    for (i32 i = 0; i < hl->count; ++i) {
        if (hl->items[i].line == body_line + 1) return hl->items[i].title;
    }
    return STR_EMPTY;
}

static i64 epub_count_newlines(Str s) {
    i64 n = 0;
    for (isize i = 0; i < s.len; ++i) {
        if (s.data[i] == '\n') n++;
    }
    return n;
}

static b32 epub_build_toc_markdown(const EpubTocList *toc, const EpubHeadingList *headings,
                                   XmlBuf *out, i64 *out_lines) {
    if (out_lines) *out_lines = 0;
    if (!toc || !out || toc->count < EPUB_TOC_MIN_BLOCK_N) return 1;
    if (!xml_buf_append_raw(out, STR("## Table of Contents\n\n"))) return 0;

    char slug_buf[EPUB_TOC_SLUG_CAP];
    for (i32 i = 0; i < toc->count; ++i) {
        const EpubTocEntry *e = &toc->entries[i];
        i32 ind = i32_clamp(0, (i32)e->level - 1, EPUB_TOC_MAX_LEVEL - 1) * EPUB_TOC_INDENT_SP;
        for (i32 sp = 0; sp < ind; ++sp) {
            if (!xml_buf_append_raw(out, STR(" "))) return 0;
        }
        if (!xml_buf_append_raw(out, STR("- ["))) return 0;
        for (isize k = 0; k < e->title.len; ++k) {
            u8 c = e->title.data[k];
            if (c == '[' || c == ']' || c == '\n' || c == '\r') c = ' ';
            if (!xml_buf_append_raw(out, str_make(&c, 1))) return 0;
        }
        Str htxt = epub_heading_at_line(headings, e->target_line);
        Str slug = epub_slugify_into((htxt.len > 0) ? htxt : e->title, slug_buf, (isize)sizeof(slug_buf));
        if (slug.len <= 0) slug = STR("section");
        if (!xml_buf_append_raw(out, STR("](#"))) return 0;
        if (!xml_buf_append_raw(out, slug)) return 0;
        if (!xml_buf_append_raw(out, STR(")\n"))) return 0;
    }
    if (!xml_buf_append_raw(out, STR("\n"))) return 0;
    if (out_lines) *out_lines = epub_count_newlines(str_make(out->data, out->len));
    return 1;
}

static void epub_store_toc_asset(NoteAssetStore **assets, const EpubTocList *toc,
                                 i64 line_offset, i64 max_line) {
    if (!assets || !toc || toc->count <= 0) return;
    XmlBuf tsv;
    mem_zero(&tsv, sizeof(tsv));
    char pfx[EPUB_TOC_LINE_CAP];
    for (i32 i = 0; i < toc->count; ++i) {
        const EpubTocEntry *e = &toc->entries[i];
        i64 ln = i64_clamp(0, e->target_line + line_offset, max_line);
        cstr_fmt(pfx, (isize)sizeof(pfx), "%u\t%lld\t", (u32)e->level, ln);
        if (!xml_buf_append_raw(&tsv, str_from_cstr(pfx))) break;
        for (isize k = 0; k < e->title.len; ++k) {
            u8 c = e->title.data[k];
            if (c == '\t' || c == '\r' || c == '\n') c = ' ';
            if (!xml_buf_append_raw(&tsv, str_make(&c, 1))) break;
        }
        if (!xml_buf_append_raw(&tsv, STR("\n"))) break;
    }
    if (tsv.len > 0) {
        (void)note_asset_store_add(assets, STR("__notedesk_toc__.tsv"),
                                   STR("text/tab-separated-values"), tsv.data, tsv.len);
    }
    xml_buf_free(&tsv);
}

static Str epub_clean_link_label(Arena *a, Str raw) {
    if (!a || raw.len <= 0 || !raw.data) return STR_EMPTY;
    u8 *dst = arena_push_raw(a, u8, raw.len + 1);
    isize out = 0;
    b32 pending_sp = 0;
    for (isize i = 0; i < raw.len; ++i) {
        u8 c = raw.data[i];
        if (c == '[' || c == ']' || ascii_is_space(c)) {
            if (out > 0) pending_sp = 1;
            continue;
        }
        if (pending_sp) {
            dst[out++] = ' ';
            pending_sp = 0;
        }
        dst[out++] = c;
    }
    dst[out] = 0u;
    return str_make(dst, out);
}

static Str epub_uri_encode_part(Arena *a, Str s) {
    if (!a || s.len <= 0 || !s.data) return STR_EMPTY;
    static const char kHex[] = "0123456789ABCDEF";
    u8 *dst = arena_push_raw(a, u8, s.len * EPUB_URI_ENC_MUL + 1);
    isize n = 0;
    for (isize i = 0; i < s.len; ++i) {
        u8 ch = s.data[i];
        if (ch <= (u8)ASCII_SPACE || ch == '(' || ch == ')' || ch == '<' || ch == '>' || ch == '#') {
            dst[n++] = '%';
            dst[n++] = (u8)kHex[(ch >> EPUB_PCT_SHIFT) & (u8)EPUB_URI_HEX_MASK];
            dst[n++] = (u8)kHex[ch & (u8)EPUB_URI_HEX_MASK];
        } else {
            dst[n++] = ch;
        }
    }
    dst[n] = 0u;
    return str_make(dst, n);
}

static Str epub_rewrite_link_href(Arena *a, Str ch_path, Str ch_dir, Str raw_href) {
    Str s = str_trim(raw_href);
    if (s.len <= 0 || epub_is_remote_uri(s) || str_starts_with_nocase(s, STR("tel:")) ||
        str_starts_with_nocase(s, STR("urn:")) || str_starts_with_nocase(s, STR("ftp:")) ||
        str_starts_with_nocase(s, STR("javascript:"))) {
        return s;
    }
    Str tpath = STR_EMPTY;
    Str tfrag = STR_EMPTY;
    epub_toc_split_href(a, ch_dir, s, &tpath, &tfrag);
    if (tpath.len <= 0) {
        if (tfrag.len <= 0) return s;
        tpath = ch_path;
    }
    if (tpath.len <= 0) return s;
    Str ep = epub_uri_encode_part(a, tpath);
    if (tfrag.len > 0) {
        Str ef = epub_uri_encode_part(a, tfrag);
        return str_fmt(a, "epub://%.*s#%.*s", (i32)ep.len, ep.cdata, (i32)ef.len, ef.cdata);
    }
    return str_fmt(a, "epub://%.*s", (i32)ep.len, ep.cdata);
}

static void epub_tsv_append_clean(XmlBuf *tsv, Str s) {
    for (isize k = 0; k < s.len; ++k) {
        u8 c = s.data[k];
        if (c == '\t' || c == '\r' || c == '\n') c = ' ';
        if (!xml_buf_append_raw(tsv, str_make(&c, 1))) break;
    }
}

static void epub_store_anchors_asset(NoteAssetStore **assets, const EpubAnchorTable *anchors,
                                     i64 line_offset, i64 max_line) {
    if (!assets || !anchors || anchors->count <= 0) return;
    XmlBuf tsv;
    mem_zero(&tsv, sizeof(tsv));
    char pfx[EPUB_TOC_LINE_CAP];
    for (i32 i = 0; i < anchors->count; ++i) {
        const EpubAnchor *an = &anchors->items[i];
        i64 ln = i64_clamp(0, an->line + line_offset, max_line);
        cstr_fmt(pfx, (isize)sizeof(pfx), "%lld\t", ln);
        if (!xml_buf_append_raw(&tsv, str_from_cstr(pfx))) break;
        epub_tsv_append_clean(&tsv, an->zip_path);
        if (!xml_buf_append_raw(&tsv, STR("\t"))) break;
        epub_tsv_append_clean(&tsv, an->id);
        if (!xml_buf_append_raw(&tsv, STR("\n"))) break;
    }
    if (tsv.len > 0) {
        (void)note_asset_store_add(assets, STR("__notedesk_anchors__.tsv"),
                                   STR("text/tab-separated-values"), tsv.data, tsv.len);
    }
    xml_buf_free(&tsv);
}
