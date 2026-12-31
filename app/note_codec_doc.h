#pragma once

/*
 * app/note_codec_doc.h — Pure-C11 Legacy Word 97-2003 (.doc) OLE2 Binary Reader.
 *
 * Parses MS-CFB containers via base/base_ole2.h, validates the Word FIB header
 * (wIdent == 0xA5EC), rejects encrypted documents cleanly, walks the Clx/Pcdt/PlcPcd
 * piece table in 0Table/1Table (decoding compressed CP1252 and UTF-16LE + surrogate
 * pairs to UTF-8), tracks nested Word field codes (0x13/0x14/0x15), cleans Word
 * control markers into Markdown prose, and falls back to Word 6.0/95 fcMin..fcMac
 * when lcbClx == 0.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_ole2.h"
#include "app/note_codec.h"

enum {
    DOC_SIG_LEN              = 8,
    DOC_MAX_IMPORT_BYTES     = 64 * 1024 * 1024,
    DOC_MAX_STREAM_BYTES     = 32 * 1024 * 1024,
    DOC_MAX_OUT_BYTES        = 32 * 1024 * 1024,
    DOC_PREVIEW_READ_CAP     = 8 * 1024 * 1024,
    DOC_PREVIEW_OUT_CAP      = 4096,
    DOC_BUF_INIT_CAP         = 4096,
    DOC_BUF_GROW_MUL         = 2,
    DOC_FIB_MIN_LEN          = 0x0020,
    DOC_FIB_CCP_MIN_LEN      = 0x0050,
    DOC_FIB_CLX_MIN_LEN      = 0x01AA,
    DOC_FIB_WIDENT           = 0xA5ECu,
    DOC_FIB_WIDENT_OFF       = 0x0000,
    DOC_FIB_FLAGS_OFF        = 0x000A,
    DOC_FIB_FLAG_ENCRYPTED   = 0x0100u,
    DOC_FIB_FLAG_WHICH_TBL   = 0x0200u,
    DOC_FIB_FCMIN_OFF        = 0x0018,
    DOC_FIB_FCMAC_OFF        = 0x001C,
    DOC_FIB_CCPTEXT_OFF      = 0x004C,
    DOC_FIB_FCCLX_OFF        = 0x01A2,
    DOC_FIB_LCBCLX_OFF       = 0x01A6,
    DOC_CLX_PRC              = 0x01u,
    DOC_CLX_PCDT             = 0x02u,
    DOC_PRC_HDR_LEN          = 3,
    DOC_PCDT_HDR_LEN         = 5,
    DOC_CP_BYTES             = 4,
    DOC_PCD_BYTES            = 8,
    DOC_PCD_FC_OFF           = 2,
    DOC_PLCPCD_UNIT          = 12,
    DOC_UTF16_BYTES          = 2,
    DOC_UTF16_HI_LO          = 0xD800u,
    DOC_UTF16_HI_HI          = 0xDBFFu,
    DOC_UTF16_LO_LO          = 0xDC00u,
    DOC_UTF16_LO_HI          = 0xDFFFu,
    DOC_UTF16_SURR_SHIFT     = 10,
    DOC_UTF16_SURR_BASE      = 0x10000u,
    DOC_UTF16_SURR_MASK      = 0x3FFu,
    DOC_CP1252_LO            = 0x80u,
    DOC_CP1252_HI            = 0x9Fu,
    DOC_CP1252_COUNT         = 32,
    DOC_FIELD_MAX_DEPTH      = 32,
    DOC_CH_EMBED_OBJ         = 0x01u,
    DOC_CH_FOOTNOTE          = 0x02u,
    DOC_CH_CELL_MARK         = 0x07u,
    DOC_CH_DRAWN_OBJ         = 0x08u,
    DOC_CH_TAB               = 0x09u,
    DOC_CH_LF                = 0x0Au,
    DOC_CH_SOFT_BR           = 0x0Bu,
    DOC_CH_PAGE_BR           = 0x0Cu,
    DOC_CH_PARA_BR           = 0x0Du,
    DOC_CH_COL_BR            = 0x0Eu,
    DOC_CH_FIELD_BEG         = 0x13u,
    DOC_CH_FIELD_SEP         = 0x14u,
    DOC_CH_FIELD_END         = 0x15u,
    DOC_CH_NB_HYPHEN         = 0x1Eu,
    DOC_CH_OPT_HYPHEN        = 0x1Fu,
    DOC_CH_NBSP              = 0xA0u,
};

static const u32 DOC_FC_COMPRESSED_BIT  = 0x40000000u;
static const u32 DOC_FC_COMPRESSED_MASK = 0x3FFFFFFFu;

static const u8 kDocOle2Sig[DOC_SIG_LEN] = {
    0xD0u, 0xCFu, 0x11u, 0xE0u, 0xA1u, 0xB1u, 0x1Au, 0xE1u,
};

static const u16 kDocCp1252Table[DOC_CP1252_COUNT] = {
    0x20ACu, 0xFFFDu, 0x201Au, 0x0192u, 0x201Eu, 0x2026u, 0x2020u, 0x2021u,
    0x02C6u, 0x2030u, 0x0160u, 0x2039u, 0x0152u, 0xFFFDu, 0x017Du, 0xFFFDu,
    0xFFFDu, 0x2018u, 0x2019u, 0x201Cu, 0x201Du, 0x2022u, 0x2013u, 0x2014u,
    0x02DCu, 0x2122u, 0x0161u, 0x203Au, 0x0153u, 0xFFFDu, 0x017Eu, 0x0178u,
};

/* ---- Bounded Heap Output Buffer & Word Text Emitter ---- */

typedef struct {
    u8   *data;
    isize len;
    isize cap;
    isize max_bytes;
    b32   capped;
    b32   oom;
} DocTextBuf;

typedef struct {
    DocTextBuf buf;
    u8         field_in_instr[DOC_FIELD_MAX_DEPTH];
    i32        field_depth;
    i32        instr_active;
    b32        prev_was_cell;
    b32        prev_was_cr;
} DocEmitState;

static inline b32 doc_buf_reserve(DocTextBuf *b, isize extra) {
    if (!b || b->oom || extra < 0) return 0;
    if (b->len > ISIZE_MAX - extra - 1) {
        b->oom = 1;
        return 0;
    }
    isize need = b->len + extra + 1;
    if (need <= b->cap) return 1;
    isize next = (b->cap > 0) ? b->cap : DOC_BUF_INIT_CAP;
    while (next < need) {
        if (next > ISIZE_MAX / DOC_BUF_GROW_MUL) {
            next = need;
            break;
        }
        next *= DOC_BUF_GROW_MUL;
    }
    u8 *nd = (u8 *)os_mem_realloc(b->data, (usize)next);
    if (!nd) {
        b->oom = 1;
        return 0;
    }
    b->data = nd;
    b->cap  = next;
    return 1;
}

static inline void doc_buf_put(DocTextBuf *b, const void *src, isize n) {
    if (!b || b->capped || b->oom || !src || n <= 0) return;
    if (b->max_bytes > 0 && b->len + n > b->max_bytes) {
        b->capped = 1;
        return;
    }
    if (!doc_buf_reserve(b, n)) return;
    mem_copy(b->data + b->len, src, (usize)n);
    b->len += n;
    b->data[b->len] = 0u;
}

static inline void doc_buf_char(DocTextBuf *b, u8 c) {
    doc_buf_put(b, &c, 1);
}

static inline void doc_buf_cstr(DocTextBuf *b, const char *s) {
    if (s) doc_buf_put(b, s, cstr_len(s));
}

static inline void doc_buf_free(DocTextBuf *b) {
    if (!b) return;
    os_mem_free(b->data);
    mem_zero(b, sizeof(*b));
}

static inline u32 doc_cp1252_to_unicode(u8 b) {
    if (b >= (u8)DOC_CP1252_LO && b <= (u8)DOC_CP1252_HI) {
        return (u32)kDocCp1252Table[b - (u8)DOC_CP1252_LO];
    }
    return (u32)b;
}

static inline void doc_emit_codepoint(DocEmitState *st, u32 cp) {
    if (st->buf.capped || st->buf.oom) return;

    if (cp == (u32)DOC_CH_FIELD_BEG) {
        if (st->field_depth < DOC_FIELD_MAX_DEPTH) {
            st->field_in_instr[st->field_depth] = 1u;
            st->instr_active++;
        }
        st->field_depth++;
        return;
    }
    if (cp == (u32)DOC_CH_FIELD_SEP) {
        if (st->field_depth > 0 && st->field_depth <= DOC_FIELD_MAX_DEPTH) {
            i32 top = st->field_depth - 1;
            if (st->field_in_instr[top]) {
                st->field_in_instr[top] = 0u;
                if (st->instr_active > 0) st->instr_active--;
            }
        }
        return;
    }
    if (cp == (u32)DOC_CH_FIELD_END) {
        if (st->field_depth > 0) {
            st->field_depth--;
            if (st->field_depth < DOC_FIELD_MAX_DEPTH && st->field_in_instr[st->field_depth]) {
                st->field_in_instr[st->field_depth] = 0u;
                if (st->instr_active > 0) st->instr_active--;
            }
        }
        return;
    }

    if (st->instr_active > 0) return;

    if (cp == (u32)DOC_CH_CELL_MARK) {
        st->prev_was_cr = 0;
        if (st->prev_was_cell) {
            if (st->buf.len > 0 && st->buf.data[st->buf.len - 1] == (u8)DOC_CH_TAB) {
                st->buf.len--;
                st->buf.data[st->buf.len] = 0u;
            }
            doc_buf_char(&st->buf, '\n');
            st->prev_was_cell = 0;
        } else {
            doc_buf_char(&st->buf, '\t');
            st->prev_was_cell = 1;
        }
        return;
    }

    st->prev_was_cell = 0;

    if (cp == (u32)DOC_CH_PARA_BR) {
        st->prev_was_cr = 1;
        if (st->buf.len > 0) {
            if (st->buf.len >= DOC_UTF16_BYTES &&
                st->buf.data[st->buf.len - 1] == '\n' &&
                st->buf.data[st->buf.len - DOC_UTF16_BYTES] == '\n') {
                return;
            }
            if (st->buf.data[st->buf.len - 1] == '\n') {
                doc_buf_char(&st->buf, '\n');
            } else {
                doc_buf_cstr(&st->buf, "\n\n");
            }
        }
        return;
    }

    if (cp == (u32)DOC_CH_LF) {
        if (st->prev_was_cr) {
            st->prev_was_cr = 0;
            return;
        }
        doc_buf_char(&st->buf, '\n');
        return;
    }

    st->prev_was_cr = 0;

    if (cp == (u32)DOC_CH_SOFT_BR) {
        doc_buf_char(&st->buf, '\n');
        return;
    }
    if (cp == (u32)DOC_CH_PAGE_BR || cp == (u32)DOC_CH_COL_BR) {
        if (st->buf.len > 0 && st->buf.data[st->buf.len - 1] != '\n') {
            doc_buf_char(&st->buf, '\n');
        }
        doc_buf_cstr(&st->buf, "<!-- pagebreak -->\n");
        return;
    }
    if (cp == (u32)DOC_CH_TAB) {
        doc_buf_char(&st->buf, '\t');
        return;
    }
    if (cp == (u32)DOC_CH_NB_HYPHEN) {
        doc_buf_char(&st->buf, '-');
        return;
    }
    if (cp == (u32)DOC_CH_NBSP) {
        doc_buf_char(&st->buf, ' ');
        return;
    }
    if (cp == (u32)DOC_CH_EMBED_OBJ || cp == (u32)DOC_CH_FOOTNOTE ||
        cp == (u32)DOC_CH_DRAWN_OBJ || cp == (u32)DOC_CH_OPT_HYPHEN ||
        cp < (u32)ASCII_SPACE || cp == (u32)ASCII_DEL) {
        return;
    }

    u8 enc[UTF8_LEN_4];
    isize elen = utf8_encode(cp, enc);
    doc_buf_put(&st->buf, enc, elen);
}

static void doc_decode_cp1252_span(DocEmitState *st, const u8 *src, isize count) {
    for (isize i = 0; i < count && !st->buf.capped && !st->buf.oom; ++i) {
        u32 cp = doc_cp1252_to_unicode(src[i]);
        doc_emit_codepoint(st, cp);
    }
}

static void doc_decode_utf16le_span(DocEmitState *st, const u8 *src, isize unit_count) {
    for (isize i = 0; i < unit_count && !st->buf.capped && !st->buf.oom; ++i) {
        u32 u = (u32)ole2_rd16(src + i * DOC_UTF16_BYTES);
        if (u >= (u32)DOC_UTF16_HI_LO && u <= (u32)DOC_UTF16_HI_HI && i + 1 < unit_count) {
            u32 lo = (u32)ole2_rd16(src + (i + 1) * DOC_UTF16_BYTES);
            if (lo >= (u32)DOC_UTF16_LO_LO && lo <= (u32)DOC_UTF16_LO_HI) {
                u = (u32)DOC_UTF16_SURR_BASE +
                    (((u & (u32)DOC_UTF16_SURR_MASK) << DOC_UTF16_SURR_SHIFT) |
                     (lo & (u32)DOC_UTF16_SURR_MASK));
                i++;
            }
        }
        doc_emit_codepoint(st, u);
    }
}

/* ---- Clx / PlcPcd Piece-Table Walker ---- */

static b32 doc_walk_clx(DocEmitState *st, Str wd, Str tbl, u32 fc_clx, u32 lcb_clx, u32 ccp_text) {
    if ((u64)fc_clx > (u64)tbl.len || (u64)lcb_clx > (u64)tbl.len - (u64)fc_clx) return 0;
    isize pos = (isize)fc_clx;
    isize end = pos + (isize)lcb_clx;

    while (pos < end) {
        u8 clxt = tbl.data[pos];
        if (clxt == (u8)DOC_CLX_PRC) {
            if (end - pos < DOC_PRC_HDR_LEN) return 0;
            u16 cb = ole2_rd16(tbl.data + pos + 1);
            isize step = DOC_PRC_HDR_LEN + (isize)cb;
            if (step > end - pos) return 0;
            pos += step;
            continue;
        }
        if (clxt != (u8)DOC_CLX_PCDT) return 0;
        if (end - pos < DOC_PCDT_HDR_LEN) return 0;

        u32 lcb = ole2_rd32(tbl.data + pos + 1);
        pos += DOC_PCDT_HDR_LEN;
        if ((u64)lcb > (u64)(end - pos) || lcb < (u32)DOC_CP_BYTES) return 0;

        u32 n_pieces = (lcb - (u32)DOC_CP_BYTES) / (u32)DOC_PLCPCD_UNIT;
        const u8 *cps  = tbl.data + pos;
        const u8 *pcds = cps + (isize)(n_pieces + 1u) * DOC_CP_BYTES;

        for (u32 i = 0u; i < n_pieces && !st->buf.capped && !st->buf.oom; ++i) {
            u32 cp_s = ole2_rd32(cps + (isize)i * DOC_CP_BYTES);
            u32 cp_e = ole2_rd32(cps + (isize)(i + 1u) * DOC_CP_BYTES);
            if (cp_e <= cp_s) continue;
            if (ccp_text > 0u && cp_s >= ccp_text) break;
            u32 eff_e = (ccp_text > 0u && cp_e > ccp_text) ? ccp_text : cp_e;
            u32 char_cnt = eff_e - cp_s;
            u32 fc_raw = ole2_rd32(pcds + (isize)i * DOC_PCD_BYTES + DOC_PCD_FC_OFF);

            if ((fc_raw & DOC_FC_COMPRESSED_BIT) != 0u) {
                u64 byte_off = (u64)(fc_raw & DOC_FC_COMPRESSED_MASK) >> 1;
                if (byte_off < (u64)wd.len) {
                    u64 take = u64_min((u64)char_cnt, (u64)wd.len - byte_off);
                    doc_decode_cp1252_span(st, wd.data + (isize)byte_off, (isize)take);
                }
            } else {
                u64 byte_off = (u64)fc_raw;
                if (byte_off < (u64)wd.len) {
                    u64 avail_units = ((u64)wd.len - byte_off) / (u64)DOC_UTF16_BYTES;
                    u64 take = u64_min((u64)char_cnt, avail_units);
                    doc_decode_utf16le_span(st, wd.data + (isize)byte_off, (isize)take);
                }
            }
        }
        return 1;
    }
    return 0;
}

static void doc_set_err(char *err, isize err_cap, const char *msg) {
    if (err && err_cap > 0 && msg) cstr_copy_cstr(err, err_cap, msg);
}

static b32 doc_extract_markdown(Arena *scratch, Str raw, isize max_out_bytes,
                                Str *out_md, b32 *out_capped, char *err, isize err_cap) {
    if (out_md) *out_md = STR_EMPTY;
    if (out_capped) *out_capped = 0;
    if (!scratch || !raw.data || raw.len < OLE2_HDR_SIZE || !out_md) {
        doc_set_err(err, err_cap, "Invalid .doc file");
        return 0;
    }

    Ole2File ole;
    if (!ole2_open(raw.data, raw.len, scratch, &ole)) {
        doc_set_err(err, err_cap, "Invalid OLE2 .doc container");
        return 0;
    }

    i32 wd_idx = IDX_NONE;
    if (!ole2_find(&ole, STR("WordDocument"), &wd_idx)) {
        doc_set_err(err, err_cap, "Missing WordDocument stream in .doc file");
        return 0;
    }

    Str wd = STR_EMPTY;
    if (!ole2_read_stream(&ole, wd_idx, scratch, DOC_MAX_STREAM_BYTES, &wd) ||
        wd.len < DOC_FIB_MIN_LEN) {
        doc_set_err(err, err_cap, "Corrupt WordDocument stream");
        return 0;
    }

    u16 w_ident = ole2_rd16(wd.data + DOC_FIB_WIDENT_OFF);
    if (w_ident != (u16)DOC_FIB_WIDENT) {
        doc_set_err(err, err_cap, "Unsupported Word binary format");
        return 0;
    }

    u16 flags = ole2_rd16(wd.data + DOC_FIB_FLAGS_OFF);
    if ((flags & (u16)DOC_FIB_FLAG_ENCRYPTED) != 0u) {
        doc_set_err(err, err_cap, "Encrypted .doc files are not supported");
        return 0;
    }

    b32 use_1table = (flags & (u16)DOC_FIB_FLAG_WHICH_TBL) != 0u;
    u32 ccp_text = (wd.len >= DOC_FIB_CCP_MIN_LEN) ? ole2_rd32(wd.data + DOC_FIB_CCPTEXT_OFF) : 0u;
    u32 fc_clx   = 0u;
    u32 lcb_clx  = 0u;
    if (wd.len >= DOC_FIB_CLX_MIN_LEN) {
        fc_clx  = ole2_rd32(wd.data + DOC_FIB_FCCLX_OFF);
        lcb_clx = ole2_rd32(wd.data + DOC_FIB_LCBCLX_OFF);
    }

    DocEmitState st;
    mem_zero(&st, sizeof(st));
    st.buf.max_bytes = (max_out_bytes > 0) ? max_out_bytes : DOC_MAX_OUT_BYTES;

    b32 extracted = 0;
    if (lcb_clx > 0u) {
        Str primary_tbl  = use_1table ? STR("1Table") : STR("0Table");
        Str fallback_tbl = use_1table ? STR("0Table") : STR("1Table");
        i32 tbl_idx = IDX_NONE;
        if (!ole2_find(&ole, primary_tbl, &tbl_idx)) {
            (void)ole2_find(&ole, fallback_tbl, &tbl_idx);
        }
        if (tbl_idx >= 0) {
            Str tbl = STR_EMPTY;
            if (ole2_read_stream(&ole, tbl_idx, scratch, DOC_MAX_STREAM_BYTES, &tbl)) {
                extracted = doc_walk_clx(&st, wd, tbl, fc_clx, lcb_clx, ccp_text);
            }
        }
    }

    if (!extracted) {
        u32 fc_min = ole2_rd32(wd.data + DOC_FIB_FCMIN_OFF);
        u32 fc_mac = ole2_rd32(wd.data + DOC_FIB_FCMAC_OFF);
        if (fc_mac > fc_min && (u64)fc_mac <= (u64)wd.len) {
            u64 span = (u64)fc_mac - (u64)fc_min;
            if (ccp_text > 0u && (u64)ccp_text < span) span = (u64)ccp_text;
            doc_decode_cp1252_span(&st, wd.data + (isize)fc_min, (isize)span);
            extracted = 1;
        }
    }

    if (!extracted || st.buf.oom) {
        doc_buf_free(&st.buf);
        doc_set_err(err, err_cap, st.buf.oom ? "Out of memory decoding .doc" : "Failed to decode .doc text");
        return 0;
    }

    while (st.buf.len > 0 &&
           (st.buf.data[st.buf.len - 1] == '\n' || st.buf.data[st.buf.len - 1] == ' ' ||
            st.buf.data[st.buf.len - 1] == '\t')) {
        st.buf.len--;
        st.buf.data[st.buf.len] = 0u;
    }

    Str cloned = (st.buf.len > 0) ? str_clone(scratch, str_make(st.buf.data, st.buf.len)) : STR_EMPTY;
    b32 was_capped = st.buf.capped;
    doc_buf_free(&st.buf);

    *out_md = cloned;
    if (out_capped) *out_capped = was_capped;
    return 1;
}

/* ---- Codec Callbacks & Registration ---- */

static b32 codec_doc_probe(const char *path, Str head_bytes) {
    (void)path;
    return head_bytes.len >= DOC_SIG_LEN && mem_eq(head_bytes.data, kDocOle2Sig, DOC_SIG_LEN);
}

static b32 codec_doc_probe_meta(const char *path, Str head_bytes, NoteCodecMeta *out_meta) {
    (void)head_bytes;
    if (!path || !out_meta) return 0;

    OS_FileMap fm = {0};
    u8 *heap_buf = 0;
    const u8 *data = 0;
    isize len = 0;
    if (os_fs_mmap_ro(path, &fm)) {
        if (fm.size <= 0 || fm.size > (i64)DOC_MAX_IMPORT_BYTES) {
            os_fs_munmap(&fm);
            return 0;
        }
        data = fm.data;
        len  = (isize)fm.size;
    } else if (os_fs_read_file(path, DOC_PREVIEW_READ_CAP, &heap_buf, &len)) {
        data = heap_buf;
    } else {
        return 0;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    Str md = STR_EMPTY;
    b32 capped = 0;
    b32 ok = (data && len >= OLE2_HDR_SIZE)
             ? doc_extract_markdown(scratch.arena, str_make(data, len),
                                    DOC_PREVIEW_OUT_CAP, &md, &capped, 0, 0)
             : 0;
    if (ok) {
        note_codec_format_preview_from_str(STR("DOC"), md, out_meta, capped);
    }
    scratch_end(scratch);
    if (fm.mapped || fm.data) os_fs_munmap(&fm);
    if (heap_buf) os_mem_free(heap_buf);
    return ok;
}

static b32 codec_doc_import(NoteCodecImportCtx *ctx) {
    if (!ctx || !ctx->scratch || !ctx->doc) return 0;
    Str md = STR_EMPTY;
    if (!doc_extract_markdown(ctx->scratch, ctx->raw_bytes, DOC_MAX_OUT_BYTES,
                              &md, 0, ctx->err, ctx->err_cap)) {
        return 0;
    }
    doc_set_text_mem(ctx->doc, md);
    ctx->out_lang        = SYN_LANG_MARKDOWN;
    ctx->out_view        = VIEW_WORD;
    ctx->out_paper_a4    = 0;
    ctx->out_margin_l_in = 1.0f;
    ctx->out_margin_r_in = 1.0f;
    return 1;
}

static void note_codec_doc_register(void) {
    NoteFormatCodec c;
    mem_zero(&c, sizeof(c));
    c.id               = CODEC_ID_DOC;
    c.name             = "Word 97-2003 Document";
    c.short_name       = "DOC";
    c.default_ext      = ".doc";
    c.exts             = ".doc";
    c.magic            = kDocOle2Sig;
    c.magic_len        = DOC_SIG_LEN;
    c.flags            = CODEC_F_READ | CODEC_F_CONTAINER | CODEC_F_OPEN_WITH;
    c.default_view     = VIEW_WORD;
    c.max_import_bytes = DOC_MAX_IMPORT_BYTES;
    c.probe            = codec_doc_probe;
    c.probe_meta       = codec_doc_probe_meta;
    c.import_doc       = codec_doc_import;
    note_codec_register(&c);
}
