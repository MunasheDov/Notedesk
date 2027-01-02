#pragma once

/*
 * app/note_codec_epub.h — Pure-C11 EPUB E-Book Reader (ZIP + OPF + XHTML -> Markdown).
 *
 * Opens EPUB containers via base/base_zip.h, discovers the OPF package from
 * META-INF/container.xml (with .opf scan fallback), parses <dc:title>, <manifest>,
 * and <spine> reading order via base/base_xml.h, converts each spine XHTML/HTML
 * chapter to clean Markdown with embedded images stored in NoteAssetStore as
 * asset://<name>, and separates chapters with <!-- pagebreak -->.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_zip.h"
#include "base/base_xml.h"
#include "app/note_codec.h"

enum {
    EPUB_SIG_LEN          = 4,
    EPUB_MAX_IMPORT_BYTES = 64 * 1024 * 1024,
    EPUB_MAX_XML_BYTES    = 8 * 1024 * 1024,
    EPUB_MAX_IMG_BYTES    = 16 * 1024 * 1024,
    EPUB_MAX_OUT_BYTES    = 32 * 1024 * 1024,
    EPUB_PREVIEW_READ_CAP = 8 * 1024 * 1024,
    EPUB_PREVIEW_OUT_CAP  = 4096,
    EPUB_MAX_MANIFEST     = 1024,
    EPUB_MAX_SPINE        = 256,
    EPUB_MAX_PATH_SEGS    = 64,
    EPUB_MAX_HEADING      = 6,
    EPUB_PCT_STEP         = 2,
    EPUB_PCT_SHIFT        = 4,
    EPUB_TAIL_TWO         = 2,
    EPUB_ASSET_SAFE_MAX   = 112,
    EPUB_ENT_MAX_SCAN     = 16,
    EPUB_MD_PARTS         = 3,
};

static const u8 kEpubZipLocalSig[EPUB_SIG_LEN] = { 'P', 'K', 0x03u, 0x04u };
static const u8 kEpubZipEmptySig[EPUB_SIG_LEN] = { 'P', 'K', 0x05u, 0x06u };

typedef struct {
    const char *name;
    u32         cp;
} EpubEntityMap;

static const EpubEntityMap kEpubEntities[] = {
    { "nbsp",   ' '     }, { "mdash",  0x2014u }, { "ndash",  0x2013u },
    { "hellip", 0x2026u }, { "lsquo",  0x2018u }, { "rsquo",  0x2019u },
    { "ldquo",  0x201Cu }, { "rdquo",  0x201Du }, { "copy",   0x00A9u },
    { "reg",    0x00AEu }, { "trade",  0x2122u }, { "bull",   0x2022u },
};

typedef struct {
    Str id;
    Str href;
    Str media_type;
    Str properties;
} EpubManifestItem;

typedef struct {
    EpubManifestItem *items;
    i32               count;
    Str              *spine_ids;
    i32               spine_count;
    Str               title;
    Str               spine_toc_id;
} EpubPackage;

typedef u32 EpubPendingTag;
enum {
    EPUB_TAG_NONE = 0,
    EPUB_TAG_A    = 1,
    EPUB_TAG_IMG  = 2,
};

/* ---- Path, Percent-Decoding & HTML Entity Helpers ---- */

static inline Str epub_dir_of(Str path) {
    isize last = IDX_NONE;
    for (isize i = 0; i < path.len; ++i) {
        if (path.data[i] == '/' || path.data[i] == '\\') last = i;
    }
    return (last < 0) ? STR_EMPTY : str_slice(path, 0, last + 1);
}

static inline Str epub_strip_frag_query(Str s) {
    s = str_trim(s);
    for (isize i = 0; i < s.len; ++i) {
        if (s.data[i] == '#' || s.data[i] == '?') return str_slice(s, 0, i);
    }
    return s;
}

static inline b32 epub_is_remote_uri(Str s) {
    return str_starts_with_nocase(s, STR("http:")) || str_starts_with_nocase(s, STR("https:")) ||
           str_starts_with_nocase(s, STR("data:")) || str_starts_with_nocase(s, STR("mailto:"));
}

static Str epub_percent_decode(Arena *a, Str s) {
    if (!a || s.len <= 0 || !s.data) return STR_EMPTY;
    u8 *dst = arena_push_raw(a, u8, s.len + 1);
    isize out = 0;
    for (isize i = 0; i < s.len; ++i) {
        if (s.data[i] == '%' && i + EPUB_PCT_STEP < s.len) {
            i32 hi = str_hex_val(s.data[i + 1]);
            i32 lo = str_hex_val(s.data[i + EPUB_PCT_STEP]);
            if (hi >= 0 && lo >= 0) {
                dst[out++] = (u8)((hi << EPUB_PCT_SHIFT) | lo);
                i += EPUB_PCT_STEP;
                continue;
            }
        }
        dst[out++] = (s.data[i] == '\\') ? (u8)'/' : s.data[i];
    }
    dst[out] = 0u;
    return str_make(dst, out);
}

static Str epub_resolve_path(Arena *a, Str base_dir, Str rel) {
    Str clean = epub_strip_frag_query(rel);
    if (clean.len <= 0 || epub_is_remote_uri(clean)) return STR_EMPTY;
    Str dec = epub_percent_decode(a, clean);
    if (dec.len <= 0) return STR_EMPTY;

    b32 abs_in_zip = (dec.data[0] == '/');
    isize comb_len = (abs_in_zip ? 0 : base_dir.len) + dec.len;
    u8 *comb = arena_push_raw(a, u8, comb_len + 1);
    isize pos = 0;
    if (!abs_in_zip && base_dir.len > 0) {
        mem_copy(comb, base_dir.data, (usize)base_dir.len);
        pos += base_dir.len;
    }
    mem_copy(comb + pos, dec.data, (usize)dec.len);
    comb[comb_len] = 0u;

    Str *segs = arena_push(a, Str, EPUB_MAX_PATH_SEGS);
    i32 n_segs = 0;
    isize start = 0;
    for (isize i = 0; i <= comb_len; ++i) {
        if (i == comb_len || comb[i] == '/' || comb[i] == '\\') {
            Str seg = str_make(comb + start, i - start);
            start = i + 1;
            if (seg.len == 0 || (seg.len == 1 && seg.data[0] == '.')) continue;
            if (seg.len == EPUB_TAIL_TWO && seg.data[0] == '.' && seg.data[1] == '.') {
                if (n_segs > 0) n_segs--;
                continue;
            }
            if (n_segs < EPUB_MAX_PATH_SEGS) segs[n_segs++] = seg;
        }
    }
    if (n_segs <= 0) return STR_EMPTY;

    isize total = n_segs - 1;
    for (i32 i = 0; i < n_segs; ++i) total += segs[i].len;
    u8 *out = arena_push_raw(a, u8, total + 1);
    isize wp = 0;
    for (i32 i = 0; i < n_segs; ++i) {
        if (i > 0) out[wp++] = '/';
        mem_copy(out + wp, segs[i].data, (usize)segs[i].len);
        wp += segs[i].len;
    }
    out[wp] = 0u;
    return str_make(out, wp);
}

static inline b32 epub_decode_html_entity(Str ent, u32 *out_cp) {
    if (xml_decode_entity(ent, out_cp)) return 1;
    for (isize i = 0; i < countof(kEpubEntities); ++i) {
        if (str_eq_cstr(ent, kEpubEntities[i].name)) {
            *out_cp = kEpubEntities[i].cp;
            return 1;
        }
    }
    return 0;
}

static Str epub_unescape_text(Arena *a, Str raw) {
    if (!a || raw.len <= 0 || !raw.data) return STR_EMPTY;
    if (str_find(raw, STR("&")) < 0) return raw;
    u8 *dst = arena_push_raw(a, u8, raw.len + 1);
    isize out_len = 0;
    for (isize i = 0; i < raw.len; ++i) {
        if (raw.data[i] == '&') {
            isize lim = isize_min(raw.len, i + EPUB_ENT_MAX_SCAN);
            isize semi = IDX_NONE;
            for (isize j = i + 1; j < lim; ++j) {
                if (raw.data[j] == ';') {
                    semi = j;
                    break;
                }
            }
            u32 cp = 0u;
            if (semi > i + 1 && epub_decode_html_entity(str_make(raw.data + i + 1, semi - i - 1), &cp)) {
                u8 enc[UTF8_LEN_4];
                isize elen = utf8_encode(cp, enc);
                mem_copy(dst + out_len, enc, (usize)elen);
                out_len += elen;
                i = semi;
                continue;
            }
        }
        dst[out_len++] = raw.data[i];
    }
    dst[out_len] = 0u;
    return str_make(dst, out_len);
}

static Str epub_mime_from_path(Str path) {
    if (str_ends_with_nocase(path, STR(".png")))  return STR("image/png");
    if (str_ends_with_nocase(path, STR(".jpg")) || str_ends_with_nocase(path, STR(".jpeg"))) {
        return STR("image/jpeg");
    }
    if (str_ends_with_nocase(path, STR(".gif")))  return STR("image/gif");
    if (str_ends_with_nocase(path, STR(".webp"))) return STR("image/webp");
    if (str_ends_with_nocase(path, STR(".svg")))  return STR("image/svg+xml");
    return STR("application/octet-stream");
}

static Str epub_sanitize_asset_name(Arena *a, Str zip_path) {
    isize start = (zip_path.len > EPUB_ASSET_SAFE_MAX) ? (zip_path.len - EPUB_ASSET_SAFE_MAX) : 0;
    Str tail = str_slice(zip_path, start, zip_path.len);
    u8 *dst = arena_push_raw(a, u8, tail.len + 1);
    isize n = 0;
    for (isize i = 0; i < tail.len; ++i) {
        u8 c = tail.data[i];
        dst[n++] = (ascii_is_alnum(c) || c == '.' || c == '-' || c == '_') ? c : (u8)'_';
    }
    while (n > 0 && dst[0] == '.') {
        mem_move(dst, dst + 1, (usize)(n - 1));
        n--;
    }
    dst[n] = 0u;
    return (n > 0) ? str_make(dst, n) : STR("epub_img.bin");
}

/* ---- Container & OPF Package Parsing ---- */

static Str epub_find_opf_path(const ZipArchive *z, Arena *a) {
    const ZipEntry *ce = zip_find(z, STR("META-INF/container.xml"));
    Str cxml = STR_EMPTY;
    if (ce && zip_extract(z, ce, a, a, EPUB_MAX_XML_BYTES, &cxml)) {
        XmlReader r = xml_reader_from_str(cxml);
        XmlTok tok;
        b32 in_rf = 0;
        while (xml_next(&r, &tok)) {
            if (tok.kind == XML_OPEN_TAG || tok.kind == XML_SELF_CLOSE_TAG) {
                in_rf = str_eq_nocase(tok.name, STR("rootfile"));
            } else if (tok.kind == XML_ATTR && in_rf && str_eq_nocase(tok.name, STR("full-path"))) {
                Str fp = str_trim(xml_unescape(a, tok.value));
                if (fp.len > 0) return fp;
            } else {
                in_rf = 0;
            }
        }
    }
    for (i32 i = 0; i < z->count; ++i) {
        if (str_ends_with_nocase(z->entries[i].name, STR(".opf"))) return z->entries[i].name;
    }
    return STR_EMPTY;
}

static void epub_parse_opf(Arena *a, Str opf_xml, EpubPackage *pkg) {
    mem_zero(pkg, sizeof(*pkg));
    pkg->items     = arena_push(a, EpubManifestItem, EPUB_MAX_MANIFEST);
    pkg->spine_ids = arena_push(a, Str, EPUB_MAX_SPINE);

    XmlReader r = xml_reader_from_str(opf_xml);
    XmlTok tok;
    b32 in_meta = 0;
    b32 in_title = 0;
    b32 in_man = 0;
    b32 in_spine = 0;
    b32 cur_spine = 0;
    b32 cur_item = 0;
    b32 cur_ref = 0;
    Str i_id = STR_EMPTY;
    Str i_href = STR_EMPTY;
    Str i_mime = STR_EMPTY;
    Str i_props = STR_EMPTY;
    Str r_idref = STR_EMPTY;
    XmlBuf tbuf;
    mem_zero(&tbuf, sizeof(tbuf));

    while (xml_next(&r, &tok)) {
        if (tok.kind != XML_ATTR) {
            if (cur_item && i_id.len > 0 && i_href.len > 0 && pkg->count < EPUB_MAX_MANIFEST) {
                pkg->items[pkg->count++] = (EpubManifestItem){ i_id, i_href, i_mime, i_props };
            }
            if (cur_ref && r_idref.len > 0 && pkg->spine_count < EPUB_MAX_SPINE) {
                pkg->spine_ids[pkg->spine_count++] = r_idref;
            }
            cur_spine = 0;
            cur_item  = 0;
            cur_ref   = 0;
        }
        if (tok.kind == XML_OPEN_TAG || tok.kind == XML_SELF_CLOSE_TAG) {
            b32 open = (tok.kind == XML_OPEN_TAG);
            if (str_eq_nocase(tok.name, STR("metadata")) && open) in_meta = 1;
            else if (str_eq_nocase(tok.name, STR("manifest")) && open) in_man = 1;
            else if (str_eq_nocase(tok.name, STR("spine")) && open) {
                in_spine = 1;
                cur_spine = 1;
            } else if (in_meta && str_eq_nocase(tok.name, STR("title")) && open && pkg->title.len == 0) {
                in_title = 1;
            } else if (in_man && str_eq_nocase(tok.name, STR("item"))) {
                cur_item = 1;
                i_id = STR_EMPTY;
                i_href = STR_EMPTY;
                i_mime = STR_EMPTY;
                i_props = STR_EMPTY;
            } else if (in_spine && str_eq_nocase(tok.name, STR("itemref"))) {
                cur_ref = 1;
                r_idref = STR_EMPTY;
            }
        } else if (tok.kind == XML_ATTR) {
            if (cur_spine && str_eq_nocase(tok.name, STR("toc"))) pkg->spine_toc_id = xml_unescape(a, tok.value);
            else if (cur_item && str_eq_nocase(tok.name, STR("id"))) i_id = xml_unescape(a, tok.value);
            else if (cur_item && str_eq_nocase(tok.name, STR("href"))) i_href = xml_unescape(a, tok.value);
            else if (cur_item && str_eq_nocase(tok.name, STR("media-type"))) i_mime = xml_unescape(a, tok.value);
            else if (cur_item && str_eq_nocase(tok.name, STR("properties"))) i_props = xml_unescape(a, tok.value);
            else if (cur_ref && str_eq_nocase(tok.name, STR("idref"))) r_idref = xml_unescape(a, tok.value);
        } else if (tok.kind == XML_CLOSE_TAG) {
            if (str_eq_nocase(tok.name, STR("metadata"))) {
                in_meta  = 0;
                in_title = 0;
            } else if (str_eq_nocase(tok.name, STR("title")) && in_title) {
                in_title = 0;
                if (tbuf.len > 0 && pkg->title.len == 0) {
                    pkg->title = str_clone(a, str_trim(str_make(tbuf.data, tbuf.len)));
                }
            } else if (str_eq_nocase(tok.name, STR("manifest"))) {
                in_man = 0;
            } else if (str_eq_nocase(tok.name, STR("spine"))) {
                in_spine = 0;
            }
        } else if ((tok.kind == XML_TEXT || tok.kind == XML_CDATA) && in_title) {
            Str t = (tok.kind == XML_TEXT) ? epub_unescape_text(a, tok.value) : tok.value;
            (void)xml_buf_append_raw(&tbuf, t);
        }
    }
    if (cur_item && i_id.len > 0 && i_href.len > 0 && pkg->count < EPUB_MAX_MANIFEST) {
        pkg->items[pkg->count++] = (EpubManifestItem){ i_id, i_href, i_mime, i_props };
    }
    if (cur_ref && r_idref.len > 0 && pkg->spine_count < EPUB_MAX_SPINE) {
        pkg->spine_ids[pkg->spine_count++] = r_idref;
    }
    if (tbuf.len > 0 && pkg->title.len == 0) {
        pkg->title = str_clone(a, str_trim(str_make(tbuf.data, tbuf.len)));
    }
    xml_buf_free(&tbuf);
}

static const EpubManifestItem *epub_find_manifest(const EpubPackage *pkg, Str id) {
    for (i32 i = 0; i < pkg->count; ++i) {
        if (str_eq(pkg->items[i].id, id)) return &pkg->items[i];
    }
    return 0;
}

static Str epub_find_mime_by_path(const EpubPackage *pkg, Arena *a, Str opf_dir, Str target) {
    for (i32 i = 0; i < pkg->count; ++i) {
        if (pkg->items[i].media_type.len <= 0) continue;
        ArenaTemp tmp = arena_temp_begin(a);
        b32 eq = str_eq_nocase(epub_resolve_path(a, opf_dir, pkg->items[i].href), target);
        arena_temp_end(tmp);
        if (eq) return pkg->items[i].media_type;
    }
    return epub_mime_from_path(target);
}

#include "app/note_codec_epub_toc.h"

/* ---- Streaming XHTML-to-Markdown Converter ---- */

typedef struct {
    i32            skip_depth;
    i32            pre_depth;
    i32            code_depth;
    i32            quote_depth;
    i32            bold_depth;
    i32            ital_depth;
    i32            in_heading_lvl;
    i64            heading_line;
    b32            at_line_start;
    b32            pending_space;
    b32            emitted_any;
    b32            in_link;
    Str            link_href;
    EpubPendingTag pending_tag;
    Str            attr_href;
    Str            attr_src;
    Str            attr_alt;
} EpubChState;

typedef struct {
    const ZipArchive  *zip;
    const EpubPackage *pkg;
    NoteAssetStore   **assets;
    Arena             *scratch;
    Arena             *persist;
    Str                opf_dir;
    Str                ch_dir;
    Str                ch_path;
    XmlBuf            *out;
    XmlBuf             link_text;
    XmlBuf             heading_text;
    EpubAnchorTable   *anchors;
    EpubHeadingList   *headings;
    i64                cur_line;
    isize              max_out_bytes;
    b32                capped;
    b32                oom;
    EpubChState        ch;
} EpubXhtmlCtx;

static inline void epub_out_raw(EpubXhtmlCtx *st, Str s) {
    if (st->capped || st->oom || s.len <= 0) return;
    if (st->max_out_bytes > 0 && st->out->len + s.len > st->max_out_bytes) {
        st->capped = 1;
        return;
    }
    if (!xml_buf_append_raw(st->out, s)) {
        st->oom = 1;
        return;
    }
    for (isize i = 0; i < s.len; ++i) {
        if (s.data[i] == '\n') st->cur_line++;
    }
}

static inline void epub_out_cstr(EpubXhtmlCtx *st, const char *s) {
    epub_out_raw(st, str_from_cstr(s));
}

static inline void epub_out_char(EpubXhtmlCtx *st, char c) {
    u8 ch = (u8)c;
    epub_out_raw(st, str_make(&ch, 1));
}

static void epub_ensure_nl(EpubXhtmlCtx *st, b32 blank) {
    if (st->out->len > 0) {
        b32 end1 = (st->out->data[st->out->len - 1] == '\n');
        b32 end2 = (st->out->len >= EPUB_TAIL_TWO && end1 &&
                    st->out->data[st->out->len - EPUB_TAIL_TWO] == '\n');
        if (blank && !end2) epub_out_cstr(st, end1 ? "\n" : "\n\n");
        else if (!blank && !end1) epub_out_char(st, '\n');
    }
    st->ch.at_line_start = 1;
    st->ch.pending_space = 0;
}

static void epub_begin_line(EpubXhtmlCtx *st) {
    if (!st->ch.at_line_start) return;
    for (i32 i = 0; i < st->ch.quote_depth; ++i) epub_out_cstr(st, "> ");
    st->ch.at_line_start = 0;
}

static void epub_emit_inline(EpubXhtmlCtx *st, Str s) {
    if (st->capped || st->oom || s.len <= 0) return;
    if (st->ch.in_link) {
        if (!xml_buf_append_raw(&st->link_text, s)) st->oom = 1;
        return;
    }
    epub_begin_line(st);
    epub_out_raw(st, s);
    st->ch.emitted_any = 1;
}

static void epub_flush_space(EpubXhtmlCtx *st) {
    if (!st->ch.pending_space) return;
    st->ch.pending_space = 0;
    if (st->ch.in_link) {
        if (st->link_text.len > 0 && st->link_text.data[st->link_text.len - 1] != ' ') {
            if (!xml_buf_append_raw(&st->link_text, STR(" "))) st->oom = 1;
        }
    } else if (!st->ch.at_line_start && st->out->len > 0 &&
               st->out->data[st->out->len - 1] != '\n' &&
               st->out->data[st->out->len - 1] != ' ') {
        epub_out_char(st, ' ');
    }
}

static void epub_emit_text(EpubXhtmlCtx *st, Str text) {
    if (st->capped || st->oom || text.len <= 0) return;
    if (st->ch.pre_depth > 0) {
        epub_out_raw(st, text);
        st->ch.at_line_start = (text.data[text.len - 1] == '\n');
        st->ch.emitted_any   = 1;
        return;
    }
    isize i = 0;
    while (i < text.len && !st->capped && !st->oom) {
        if (ascii_is_space(text.data[i])) {
            while (i < text.len && ascii_is_space(text.data[i])) i++;
            st->ch.pending_space = 1;
            continue;
        }
        isize start = i;
        while (i < text.len && !ascii_is_space(text.data[i])) i++;
        Str word = str_make(text.data + start, i - start);
        if (st->ch.in_heading_lvl > 0) {
            if (st->heading_text.len > 0) (void)xml_buf_append_raw(&st->heading_text, STR(" "));
            (void)xml_buf_append_raw(&st->heading_text, word);
        }
        epub_flush_space(st);
        epub_emit_inline(st, word);
    }
}

static void epub_emit_image(EpubXhtmlCtx *st, Str src_attr, Str alt_attr) {
    if (st->capped || st->oom || src_attr.len <= 0) return;
    ArenaTemp tmp = arena_temp_begin(st->scratch);
    Str img_path = epub_resolve_path(st->scratch, st->ch_dir, src_attr);
    const ZipEntry *ze = (img_path.len > 0) ? zip_find(st->zip, img_path) : 0;
    if (!ze) {
        arena_temp_end(tmp);
        return;
    }

    Str asset_name = epub_sanitize_asset_name(st->scratch, img_path);
    if (st->assets) {
        Str img_bytes = STR_EMPTY;
        if (zip_extract(st->zip, ze, st->scratch, st->scratch, EPUB_MAX_IMG_BYTES, &img_bytes)) {
            Str mime = epub_find_mime_by_path(st->pkg, st->scratch, st->opf_dir, img_path);
            (void)note_asset_store_add(st->assets, asset_name, mime, img_bytes.data, img_bytes.len);
        }
    }

    epub_flush_space(st);
    epub_emit_inline(st, STR("!["));
    Str alt = str_trim(alt_attr);
    for (isize i = 0; i < alt.len; ++i) {
        u8 c = alt.data[i];
        if (c == '[' || c == ']' || c == '\n' || c == '\r') c = ' ';
        epub_emit_inline(st, str_make(&c, 1));
    }
    epub_emit_inline(st, STR("](asset://"));
    epub_emit_inline(st, asset_name);
    epub_emit_inline(st, STR(")"));
    arena_temp_end(tmp);
}

static void epub_flush_pending(EpubXhtmlCtx *st) {
    if (st->ch.pending_tag == EPUB_TAG_A && !st->ch.in_link && st->ch.attr_href.len > 0) {
        epub_flush_space(st);
        st->ch.in_link    = 1;
        st->ch.link_href  = epub_rewrite_link_href(st->scratch, st->ch_path, st->ch_dir, st->ch.attr_href);
        st->link_text.len = 0;
    } else if (st->ch.pending_tag == EPUB_TAG_IMG) {
        epub_emit_image(st, st->ch.attr_src, st->ch.attr_alt);
    }
    st->ch.pending_tag = EPUB_TAG_NONE;
    st->ch.attr_href   = STR_EMPTY;
    st->ch.attr_src    = STR_EMPTY;
    st->ch.attr_alt    = STR_EMPTY;
}

static inline i32 epub_heading_level(Str name) {
    if (name.len != EPUB_TAIL_TWO || ascii_lower(name.data[0]) != 'h') return 0;
    u8 d = name.data[1];
    return (d >= '1' && d <= (u8)('0' + EPUB_MAX_HEADING)) ? (i32)(d - '0') : 0;
}

static inline b32 epub_is_skip_tag(Str name) {
    return str_eq_nocase(name, STR("head")) || str_eq_nocase(name, STR("style")) ||
           str_eq_nocase(name, STR("script"));
}

static void epub_on_open_tag(EpubXhtmlCtx *st, Str name, b32 self_close) {
    if (epub_is_skip_tag(name)) {
        if (!self_close) st->ch.skip_depth++;
        return;
    }
    if (st->ch.skip_depth > 0) return;

    i32 h = epub_heading_level(name);
    if (h > 0 && !self_close) {
        epub_ensure_nl(st, 1);
        st->ch.heading_line   = st->cur_line;
        st->ch.in_heading_lvl = h;
        st->heading_text.len  = 0;
        epub_begin_line(st);
        for (i32 i = 0; i < h; ++i) epub_out_char(st, '#');
        epub_out_char(st, ' ');
        return;
    }
    if (str_eq_nocase(name, STR("br"))) {
        epub_out_char(st, '\n');
        st->ch.at_line_start = 1;
        st->ch.pending_space = 0;
        return;
    }
    if (str_eq_nocase(name, STR("hr"))) {
        epub_ensure_nl(st, 1);
        epub_out_cstr(st, "---\n\n");
        st->ch.at_line_start = 1;
        st->ch.emitted_any   = 1;
        return;
    }
    if (str_eq_nocase(name, STR("img")) || str_eq_nocase(name, STR("image"))) {
        st->ch.pending_tag = EPUB_TAG_IMG;
        return;
    }
    if (self_close) return;

    if (str_eq_nocase(name, STR("p")) || str_eq_nocase(name, STR("div")) ||
        str_eq_nocase(name, STR("section")) || str_eq_nocase(name, STR("article")) ||
        str_eq_nocase(name, STR("ul")) || str_eq_nocase(name, STR("ol"))) {
        epub_ensure_nl(st, 1);
    } else if (str_eq_nocase(name, STR("blockquote"))) {
        epub_ensure_nl(st, 1);
        st->ch.quote_depth++;
    } else if (str_eq_nocase(name, STR("li"))) {
        epub_ensure_nl(st, 0);
        epub_begin_line(st);
        epub_out_cstr(st, "- ");
    } else if (str_eq_nocase(name, STR("pre"))) {
        if (st->ch.pre_depth == 0) {
            epub_ensure_nl(st, 1);
            epub_out_cstr(st, "```\n");
            st->ch.at_line_start = 1;
        }
        st->ch.pre_depth++;
    } else if (str_eq_nocase(name, STR("b")) || str_eq_nocase(name, STR("strong"))) {
        if (st->ch.bold_depth == 0) {
            epub_flush_space(st);
            epub_emit_inline(st, STR("**"));
        }
        st->ch.bold_depth++;
    } else if (str_eq_nocase(name, STR("i")) || str_eq_nocase(name, STR("em"))) {
        if (st->ch.ital_depth == 0) {
            epub_flush_space(st);
            epub_emit_inline(st, STR("*"));
        }
        st->ch.ital_depth++;
    } else if (str_eq_nocase(name, STR("code"))) {
        if (st->ch.pre_depth == 0 && st->ch.code_depth == 0) {
            epub_flush_space(st);
            epub_emit_inline(st, STR("`"));
        }
        st->ch.code_depth++;
    } else if (str_eq_nocase(name, STR("a"))) {
        st->ch.pending_tag = EPUB_TAG_A;
    }
}

static void epub_on_close_tag(EpubXhtmlCtx *st, Str name) {
    if (epub_is_skip_tag(name)) {
        if (st->ch.skip_depth > 0) st->ch.skip_depth--;
        return;
    }
    if (st->ch.skip_depth > 0) return;

    if (epub_heading_level(name) > 0) {
        if (st->ch.in_heading_lvl > 0 && st->heading_text.len > 0 && st->headings && st->persist) {
            epub_heading_push(st->headings, st->persist, st->ch.heading_line, st->ch.in_heading_lvl,
                              str_make(st->heading_text.data, st->heading_text.len));
        }
        st->ch.in_heading_lvl = 0;
        st->heading_text.len  = 0;
        epub_ensure_nl(st, 1);
    } else if (str_eq_nocase(name, STR("p")) || str_eq_nocase(name, STR("div")) ||
               str_eq_nocase(name, STR("section")) || str_eq_nocase(name, STR("article")) ||
               str_eq_nocase(name, STR("ul")) || str_eq_nocase(name, STR("ol"))) {
        epub_ensure_nl(st, 1);
    } else if (str_eq_nocase(name, STR("blockquote"))) {
        if (st->ch.quote_depth > 0) st->ch.quote_depth--;
        epub_ensure_nl(st, 1);
    } else if (str_eq_nocase(name, STR("li"))) {
        epub_ensure_nl(st, 0);
    } else if (str_eq_nocase(name, STR("pre")) && st->ch.pre_depth > 0) {
        st->ch.pre_depth--;
        if (st->ch.pre_depth == 0) {
            epub_ensure_nl(st, 0);
            epub_out_cstr(st, "```\n\n");
            st->ch.at_line_start = 1;
        }
    } else if ((str_eq_nocase(name, STR("b")) || str_eq_nocase(name, STR("strong"))) &&
               st->ch.bold_depth > 0) {
        st->ch.bold_depth--;
        if (st->ch.bold_depth == 0) epub_emit_inline(st, STR("**"));
    } else if ((str_eq_nocase(name, STR("i")) || str_eq_nocase(name, STR("em"))) &&
               st->ch.ital_depth > 0) {
        st->ch.ital_depth--;
        if (st->ch.ital_depth == 0) epub_emit_inline(st, STR("*"));
    } else if (str_eq_nocase(name, STR("code")) && st->ch.code_depth > 0) {
        st->ch.code_depth--;
        if (st->ch.pre_depth == 0 && st->ch.code_depth == 0) epub_emit_inline(st, STR("`"));
    } else if (str_eq_nocase(name, STR("a")) && st->ch.in_link) {
        st->ch.in_link = 0;
        Str lt = (st->link_text.len > 0)
                 ? epub_clean_link_label(st->scratch, str_make(st->link_text.data, st->link_text.len)) : STR_EMPTY;
        if (lt.len > 0) {
            epub_begin_line(st);
            epub_out_char(st, '[');
            epub_out_raw(st, lt);
            epub_out_cstr(st, "](");
            epub_out_raw(st, st->ch.link_href);
            epub_out_char(st, ')');
            st->ch.emitted_any = 1;
        }
        st->link_text.len = 0;
        st->ch.link_href  = STR_EMPTY;
    }
}

static void epub_convert_chapter(EpubXhtmlCtx *st, Str xhtml) {
    mem_zero(&st->ch, sizeof(st->ch));
    st->ch.at_line_start = 1;
    st->link_text.len    = 0;

    XmlReader r = xml_reader_from_str(xhtml);
    XmlTok tok;
    while (!st->capped && !st->oom && xml_next(&r, &tok)) {
        if (tok.kind != XML_ATTR && st->ch.pending_tag != EPUB_TAG_NONE) epub_flush_pending(st);

        if (tok.kind == XML_OPEN_TAG || tok.kind == XML_SELF_CLOSE_TAG) {
            epub_on_open_tag(st, tok.name, tok.kind == XML_SELF_CLOSE_TAG);
        } else if (tok.kind == XML_CLOSE_TAG) {
            epub_on_close_tag(st, tok.name);
        } else if (tok.kind == XML_ATTR) {
            if (st->ch.skip_depth == 0 && st->anchors && st->persist &&
                (str_eq_nocase(tok.name, STR("id")) || str_eq_nocase(tok.name, STR("name")))) {
                Str idv = epub_unescape_text(st->scratch, tok.value);
                if (idv.len > 0) {
                    epub_anchor_push(st->anchors, st->persist, st->ch_path, idv, st->cur_line);
                }
            }
            if (st->ch.pending_tag == EPUB_TAG_A && str_eq_nocase(tok.name, STR("href"))) {
                st->ch.attr_href = epub_unescape_text(st->scratch, tok.value);
            } else if (st->ch.pending_tag == EPUB_TAG_IMG) {
                if (str_eq_nocase(tok.name, STR("src")) || str_eq_nocase(tok.name, STR("href"))) {
                    st->ch.attr_src = epub_unescape_text(st->scratch, tok.value);
                } else if (str_eq_nocase(tok.name, STR("alt"))) {
                    st->ch.attr_alt = epub_unescape_text(st->scratch, tok.value);
                }
            }
        } else if ((tok.kind == XML_TEXT || tok.kind == XML_CDATA) && st->ch.skip_depth == 0) {
            Str dec = (tok.kind == XML_TEXT) ? epub_unescape_text(st->scratch, tok.value) : tok.value;
            epub_emit_text(st, dec);
        }
    }
    if (st->ch.pending_tag != EPUB_TAG_NONE) epub_flush_pending(st);
    if (st->ch.pre_depth > 0) {
        epub_ensure_nl(st, 0);
        epub_out_cstr(st, "```\n\n");
    }
}

/* ---- Top-Level EPUB Extractor & Codec Registration ---- */

static void epub_set_err(char *err, isize err_cap, const char *msg) {
    if (err && err_cap > 0 && msg) cstr_copy_cstr(err, err_cap, msg);
}

static b32 epub_extract_markdown(Arena *scratch, Str raw, NoteAssetStore **assets,
                                 isize max_out_bytes, Str *out_md, b32 *out_capped,
                                 char *err, isize err_cap) {
    if (out_md) *out_md = STR_EMPTY;
    if (out_capped) *out_capped = 0;
    if (!scratch || !raw.data || raw.len < ZIP_EOCD_MIN_LEN || !out_md) {
        epub_set_err(err, err_cap, "Invalid EPUB file");
        return 0;
    }

    ZipArchive z;
    if (!zip_open(raw.data, raw.len, scratch, &z)) {
        epub_set_err(err, err_cap, "Invalid EPUB ZIP container");
        return 0;
    }

    Str opf_path = epub_find_opf_path(&z, scratch);
    const ZipEntry *opf_ent = (opf_path.len > 0) ? zip_find(&z, opf_path) : 0;
    Str opf_xml = STR_EMPTY;
    if (!opf_ent || !zip_extract(&z, opf_ent, scratch, scratch, EPUB_MAX_XML_BYTES, &opf_xml)) {
        epub_set_err(err, err_cap, "Missing or unreadable EPUB OPF manifest");
        return 0;
    }

    EpubPackage pkg;
    epub_parse_opf(scratch, opf_xml, &pkg);
    Str opf_dir = epub_dir_of(opf_path);

    EpubTocList toc = {
        arena_push(scratch, EpubTocEntry, EPUB_TOC_MAX_ENTRIES), 0, EPUB_TOC_MAX_ENTRIES,
    };
    EpubAnchorTable anchors = {
        arena_push(scratch, EpubAnchor, EPUB_TOC_MAX_ANCHORS), 0, EPUB_TOC_MAX_ANCHORS,
    };
    EpubHeadingList headings = {
        arena_push(scratch, EpubHeadingRec, EPUB_TOC_MAX_HEADINGS), 0, EPUB_TOC_MAX_HEADINGS,
    };
    ArenaTemp toc_tmp = scratch_begin(&scratch, 1);
    epub_load_toc(&z, &pkg, scratch, toc_tmp.arena, opf_dir, &toc);
    scratch_end(toc_tmp);

    XmlBuf head_buf;
    XmlBuf toc_buf;
    XmlBuf body_buf;
    mem_zero(&head_buf, sizeof(head_buf));
    mem_zero(&toc_buf, sizeof(toc_buf));
    mem_zero(&body_buf, sizeof(body_buf));
    if (pkg.title.len > 0) {
        (void)xml_buf_append_raw(&head_buf, STR("# "));
        (void)xml_buf_append_raw(&head_buf, pkg.title);
        (void)xml_buf_append_raw(&head_buf, STR("\n\n"));
    }

    EpubXhtmlCtx xctx;
    mem_zero(&xctx, sizeof(xctx));
    xctx.zip           = &z;
    xctx.pkg           = &pkg;
    xctx.assets        = assets;
    xctx.persist       = scratch;
    xctx.opf_dir       = opf_dir;
    xctx.out           = &body_buf;
    xctx.anchors       = &anchors;
    xctx.headings      = &headings;
    xctx.max_out_bytes = (max_out_bytes > 0) ? max_out_bytes : EPUB_MAX_OUT_BYTES;

    i32 emitted_chapters = 0;
    for (i32 i = 0; i < pkg.spine_count && !xctx.capped && !xctx.oom; ++i) {
        const EpubManifestItem *it = epub_find_manifest(&pkg, pkg.spine_ids[i]);
        if (!it || it->href.len <= 0) continue;

        Str ch_path = epub_resolve_path(scratch, opf_dir, it->href);
        const ZipEntry *ch_ent = (ch_path.len > 0) ? zip_find(&z, ch_path) : 0;
        ArenaTemp ch_tmp = scratch_begin(&scratch, 1);
        Str ch_xml = STR_EMPTY;
        if (ch_ent && zip_extract(&z, ch_ent, ch_tmp.arena, ch_tmp.arena, EPUB_MAX_XML_BYTES, &ch_xml)) {
            if (emitted_chapters > 0) {
                epub_ensure_nl(&xctx, 1);
                epub_out_cstr(&xctx, "<!-- pagebreak -->\n\n");
            }
            i64 ch_start_line = xctx.cur_line;
            epub_anchor_push(&anchors, scratch, ch_path, STR_EMPTY, ch_start_line);

            b32 synth_head = 0;
            Str toc_title = epub_toc_title_for_chapter(&toc, ch_path);
            if (toc_title.len > 0 && !epub_xhtml_has_heading(ch_xml)) {
                epub_out_cstr(&xctx, "## ");
                epub_out_raw(&xctx, toc_title);
                epub_out_cstr(&xctx, "\n\n");
                epub_heading_push(&headings, scratch, ch_start_line, EPUB_TOC_H2_LVL, toc_title);
                synth_head = 1;
            }
            xctx.scratch = ch_tmp.arena;
            xctx.ch_dir  = epub_dir_of(ch_path);
            xctx.ch_path = ch_path;
            epub_convert_chapter(&xctx, ch_xml);
            if (xctx.ch.emitted_any || synth_head) emitted_chapters++;
        }
        scratch_end(ch_tmp);
    }

    xml_buf_free(&xctx.link_text);
    xml_buf_free(&xctx.heading_text);
    if (xctx.oom) {
        xml_buf_free(&head_buf);
        xml_buf_free(&toc_buf);
        xml_buf_free(&body_buf);
        epub_set_err(err, err_cap, "Out of memory decoding EPUB");
        return 0;
    }

    epub_toc_resolve_or_synthesize(&toc, scratch, &anchors, &headings);
    i64 head_lines = epub_count_newlines(str_make(head_buf.data, head_buf.len));
    i64 toc_lines = 0;
    if (xctx.max_out_bytes > EPUB_PREVIEW_OUT_CAP && toc.count >= EPUB_TOC_MIN_BLOCK_N) {
        (void)epub_build_toc_markdown(&toc, &headings, &toc_buf, &toc_lines);
    }

    XmlBuf md_buf;
    mem_zero(&md_buf, sizeof(md_buf));
    isize cap_bytes = xctx.max_out_bytes;
    Str parts[EPUB_MD_PARTS] = {
        str_make(head_buf.data, head_buf.len),
        str_make(toc_buf.data, toc_buf.len),
        str_make(body_buf.data, body_buf.len),
    };
    for (i32 pi = 0; pi < (i32)countof(parts); ++pi) {
        if (parts[pi].len <= 0) continue;
        isize take = parts[pi].len;
        if (cap_bytes > 0 && md_buf.len + take > cap_bytes) {
            take = isize_max(0, cap_bytes - md_buf.len);
            xctx.capped = 1;
        }
        if (take > 0 && !xml_buf_append_raw(&md_buf, str_make(parts[pi].data, take))) {
            xctx.oom = 1;
            break;
        }
    }
    xml_buf_free(&head_buf);
    xml_buf_free(&toc_buf);
    xml_buf_free(&body_buf);
    if (xctx.oom) {
        xml_buf_free(&md_buf);
        epub_set_err(err, err_cap, "Out of memory decoding EPUB");
        return 0;
    }

    while (md_buf.len > 0 && ascii_is_space(md_buf.data[md_buf.len - 1])) {
        md_buf.len--;
        md_buf.data[md_buf.len] = 0u;
    }

    if (assets && (toc.count > 0 || anchors.count > 0)) {
        i64 total_ln = epub_count_newlines(str_make(md_buf.data, md_buf.len)) + 1;
        i64 max_ln = i64_max(0, total_ln - 1);
        if (toc.count > 0) epub_store_toc_asset(assets, &toc, head_lines + toc_lines, max_ln);
        if (anchors.count > 0) epub_store_anchors_asset(assets, &anchors, head_lines + toc_lines, max_ln);
    }

    Str cloned = (md_buf.len > 0) ? str_clone(scratch, str_make(md_buf.data, md_buf.len)) : STR_EMPTY;
    xml_buf_free(&md_buf);
    *out_md = cloned;
    if (out_capped) *out_capped = xctx.capped;
    return 1;
}

static b32 codec_epub_probe(const char *path, Str head_bytes) {
    (void)path;
    if (head_bytes.len < EPUB_SIG_LEN) return 0;
    return mem_eq(head_bytes.data, kEpubZipLocalSig, EPUB_SIG_LEN) ||
           mem_eq(head_bytes.data, kEpubZipEmptySig, EPUB_SIG_LEN);
}

static b32 codec_epub_probe_meta(const char *path, Str head_bytes, NoteCodecMeta *out_meta) {
    (void)head_bytes;
    if (!path || !out_meta) return 0;

    NoteCodecFileView fv = {0};
    if (!note_codec_read_bounded_preview_file(path, EPUB_MAX_IMPORT_BYTES, EPUB_PREVIEW_READ_CAP, &fv)) {
        return 0;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    Str md = STR_EMPTY;
    b32 capped = 0;
    b32 ok = (fv.bytes.len >= ZIP_EOCD_MIN_LEN)
             ? epub_extract_markdown(scratch.arena, fv.bytes, 0,
                                     EPUB_PREVIEW_OUT_CAP, &md, &capped, 0, 0)
             : 0;
    if (ok) note_codec_format_preview_from_str(STR("EPUB"), md, out_meta, capped);
    scratch_end(scratch);
    note_codec_close_preview_file(&fv);
    return ok;
}

static b32 codec_epub_import(NoteCodecImportCtx *ctx) {
    if (!ctx || !ctx->scratch || !ctx->doc) return 0;
    Str md = STR_EMPTY;
    if (!epub_extract_markdown(ctx->scratch, ctx->raw_bytes, ctx->assets,
                               EPUB_MAX_OUT_BYTES, &md, 0, ctx->err, ctx->err_cap)) {
        return 0;
    }
    doc_set_text_mem(ctx->doc, md);
    ctx->out_lang        = SYN_LANG_MARKDOWN;
    ctx->out_view        = VIEW_MD_HYBRID;
    ctx->out_paper_a4    = 0;
    ctx->out_margin_l_in = 1.0f;
    ctx->out_margin_r_in = 1.0f;
    return 1;
}

static b32 epub_write_tab(const NoteCodecExportCtx *ctx);

static void note_codec_epub_register(void) {
    NoteFormatCodec c;
    mem_zero(&c, sizeof(c));
    c.id               = CODEC_ID_EPUB;
    c.name             = "EPUB E-Book";
    c.short_name       = "EPUB";
    c.default_ext      = ".epub";
    c.exts             = ".epub";
    c.magic            = kEpubZipLocalSig;
    c.magic_len        = EPUB_SIG_LEN;
    c.flags            = CODEC_F_READ | CODEC_F_WRITE | CODEC_F_EXPORT | CODEC_F_CONTAINER | CODEC_F_OPEN_WITH;
    c.default_view     = VIEW_MD_HYBRID;
    c.max_import_bytes = EPUB_MAX_IMPORT_BYTES;
    c.probe            = codec_epub_probe;
    c.probe_meta       = codec_epub_probe_meta;
    c.import_doc       = codec_epub_import;
    c.export_doc       = epub_write_tab;
    note_codec_register(&c);
}

#include "app/note_codec_v3.h"
