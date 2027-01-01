#pragma once

/*
 * app/test_codecs.h — Wave 7A Comprehensive Container, Codec, Defaults & Scaling Tests.
 *
 * Included by app/test_core.c. Zero libc/POSIX headers, kit scalar types only,
 * Win64 -Wstack-usage=4096 safe, zero leaks under ASan/UBSan/LSan.
 *
 * Groups:
 *  1. base_zip / base_xml / base_ole2 unit tests + deterministic fuzzing
 *  2. DOCX & ODT full round-trip (rich prose, tables, assets, comments, page setup, corrupt)
 *  3. XLSX / ODS multi-sheet round-trip + synthetic DOC / EPUB + RTF round-trip
 *  4. --defaults (no_config), 1,500-row CSV column UX & extra markup tokenizers
 */

#include "base/base_zip.h"
#include "base/base_xml.h"
#include "base/base_ole2.h"
#include "app/note_table.h"

/* ---- Shared Deterministic PRNG & Binary/Doc Helpers ---- */

static u64 tc_rng(u64 *state) {
    u64 x = *state;
    x ^= x << 13u;
    x ^= x >> 7u;
    x ^= x << 17u;
    *state = x;
    return x;
}

static void tc_wr16(u8 *p, u16 v) {
    p[0] = (u8)(v & 0xFFu);
    p[1] = (u8)((v >> 8u) & 0xFFu);
}

static void tc_wr32(u8 *p, u32 v) {
    p[0] = (u8)(v & 0xFFu);
    p[1] = (u8)((v >> 8u) & 0xFFu);
    p[2] = (u8)((v >> 16u) & 0xFFu);
    p[3] = (u8)((v >> 24u) & 0xFFu);
}

static Str tc_doc_to_str(Arena *a, const NoteDoc *d) {
    if (!a || !d || d->total_bytes <= 0) return STR_EMPTY;
    isize n = (isize)d->total_bytes;
    u8 *buf = arena_push_raw(a, u8, n + 1);
    i64 got = doc_read_bytes(d, 0, buf, (i64)n);
    if (got < 0) got = 0;
    buf[got] = 0u;
    return str_make(buf, (isize)got);
}

static b32 tc_doc_contains(const NoteDoc *d, Str needle) {
    ArenaTemp tmp = scratch_begin(0, 0);
    Str all = tc_doc_to_str(tmp.arena, d);
    b32 found = (str_find(all, needle) >= 0) ? 1 : 0;
    scratch_end(tmp);
    return found;
}

static b32 tc_sheet_book_add(NoteSheetBook **io_book, Str name, Str csv) {
    if (!io_book) return 0;
    if (!*io_book) {
        *io_book = (NoteSheetBook *)os_mem_calloc(1, sizeof(NoteSheetBook));
        if (!*io_book) return 0;
        (*io_book)->active_sheet = sheet_h_from_idx0(0);
    }
    NoteSheetBook *b = *io_book;
    NoteSheetEntry *ns = (NoteSheetEntry *)os_mem_realloc(
        b->sheets, (usize)(b->count + 1) * sizeof(NoteSheetEntry));
    if (!ns) return 0;
    b->sheets = ns;
    u8 *copy = 0;
    if (csv.data && csv.len > 0) {
        copy = (u8 *)os_mem_alloc((usize)csv.len);
        if (!copy) return 0;
        mem_copy(copy, csv.data, (usize)csv.len);
    }
    NoteSheetEntry *se = &b->sheets[b->count++];
    mem_zero(se, sizeof(*se));
    cstr_copy(se->name, NOTE_SHEET_NAME_CAP, name);
    se->csv_bytes = copy;
    se->csv_len = copy ? csv.len : 0;
    return 1;
}

static b32 tc_has_overlay(const NoteApp *app, i32 tab_idx, Str author, Str text) {
    if (!app || !app->overlays) return 0;
    for (i32 i = 0; i < app->overlay_count; ++i) {
        const NoteOverlay *o = &app->overlays[i];
        if (tab_h_to_idx0(o->tab) != tab_idx) continue;
        if (str_eq_cstr(author, o->author) && str_eq_cstr(text, o->label)) return 1;
    }
    return 0;
}

static void tc_mutate_buf(u64 *rng, const u8 *base, isize base_len, u8 *dst, isize *out_len) {
    isize len = base_len;
    u64 r = tc_rng(rng);
    if ((r & 3u) == 0u && len > 4) {
        len = (isize)(1u + (tc_rng(rng) % (u64)len));
    }
    mem_copy(dst, base, (usize)len);
    i32 flips = 1 + (i32)(tc_rng(rng) % 8u);
    for (i32 k = 0; k < flips && len > 0; ++k) {
        isize pos = (isize)(tc_rng(rng) % (u64)len);
        u8 mode = (u8)(tc_rng(rng) & 3u);
        if (mode == 0u) dst[pos] ^= (u8)(1u << (tc_rng(rng) & 7u));
        else if (mode == 1u) dst[pos] = (u8)(tc_rng(rng) & 0xFFu);
        else if (mode == 2u) dst[pos] = 0xFFu;
        else dst[pos] = 0x00u;
    }
    *out_len = len;
}

/* ---- Minimal Valid v3 OLE2 Compound File Builder (Regular FAT + Mini-FAT) ---- */

typedef struct {
    const char *name;
    const u8   *data;
    isize       len;
} TcOleStreamSpec;

static void tc_ole2_write_dir_entry(u8 *de, const char *name, u8 obj_type,
                                    u32 start_sec, u32 size, i32 child) {
    mem_zero(de, OLE2_DIR_ENTRY_SIZE);
    isize nlen = cstr_len(name);
    if (nlen > 31) nlen = 31;
    for (isize i = 0; i < nlen; ++i) {
        tc_wr16(de + i * 2, (u16)(u8)name[i]);
    }
    tc_wr16(de + nlen * 2, 0u);
    tc_wr16(de + OLE2_DIR_NAME_LEN_OFF, (u16)((nlen + 1) * 2));
    de[OLE2_DIR_OBJ_TYPE_OFF] = obj_type;
    tc_wr32(de + OLE2_DIR_LEFT_SIB_OFF, OLE2_FREESECT);
    tc_wr32(de + OLE2_DIR_RIGHT_SIB_OFF, OLE2_FREESECT);
    tc_wr32(de + OLE2_DIR_CHILD_OFF, (child >= 0) ? (u32)child : OLE2_FREESECT);
    tc_wr32(de + OLE2_DIR_START_SEC_OFF, start_sec);
    tc_wr32(de + OLE2_DIR_SIZE_OFF, size);
}

static u8 *tc_build_ole2_v3(const TcOleStreamSpec *streams, i32 n_streams,
                            isize *out_len, u32 *out_first_reg_sec) {
    static const u8 kSig[OLE2_SIG_LEN] = {
        0xD0u, 0xCFu, 0x11u, 0xE0u, 0xA1u, 0xB1u, 0x1Au, 0xE1u,
    };
    const u32 sec_sz = 512u;
    const u32 mini_sz = 64u;
    const u32 cutoff = 4096u;
    if (out_first_reg_sec) *out_first_reg_sec = OLE2_ENDOFCHAIN;
    if (!streams || n_streams <= 0 || n_streams > 3 || !out_len) return 0;

    u32 mini_count = 0u;
    u32 reg_secs = 0u;
    for (i32 i = 0; i < n_streams; ++i) {
        if ((u32)streams[i].len < cutoff) {
            u32 m = ((u32)streams[i].len + mini_sz - 1u) / mini_sz;
            if (m == 0u) m = 1u;
            mini_count += m;
        } else {
            u32 s = ((u32)streams[i].len + sec_sz - 1u) / sec_sz;
            reg_secs += s;
        }
    }
    u32 mini_stream_bytes = mini_count * mini_sz;
    u32 mini_stream_secs = (mini_stream_bytes > 0u)
                           ? ((mini_stream_bytes + sec_sz - 1u) / sec_sz) : 0u;
    /* Sector layout: 0=FAT, 1=Dir, 2=MiniFAT, 3..3+ms-1=RootMiniStream, rest=RegularStreams */
    u32 total_secs = 3u + mini_stream_secs + reg_secs;
    if (total_secs > 128u) return 0;
    isize file_len = (isize)(total_secs + 1u) * (isize)sec_sz;
    u8 *buf = (u8 *)os_mem_calloc(1, (usize)file_len);
    if (!buf) return 0;

    mem_copy(buf, kSig, OLE2_SIG_LEN);
    tc_wr16(buf + OLE2_HDR_MAJ_VER_OFF, (u16)OLE2_VER_3);
    tc_wr16(buf + OLE2_HDR_BYTE_ORD_OFF, (u16)OLE2_BYTE_ORDER_LE);
    tc_wr16(buf + OLE2_HDR_SEC_SHIFT_OFF, (u16)OLE2_V3_SEC_SHIFT);
    tc_wr16(buf + OLE2_HDR_MINI_SHIFT_OFF, 6u);
    tc_wr32(buf + OLE2_HDR_NUM_FAT_OFF, 1u);
    tc_wr32(buf + OLE2_HDR_FIRST_DIR_OFF, 1u);
    tc_wr32(buf + OLE2_HDR_MINI_CUT_OFF, cutoff);
    tc_wr32(buf + OLE2_HDR_FIRST_MFAT_OFF, mini_count > 0u ? 2u : OLE2_ENDOFCHAIN);
    tc_wr32(buf + OLE2_HDR_NUM_MFAT_OFF, mini_count > 0u ? 1u : 0u);
    tc_wr32(buf + OLE2_HDR_FIRST_DIF_OFF, OLE2_ENDOFCHAIN);
    tc_wr32(buf + OLE2_HDR_NUM_DIF_OFF, 0u);
    for (i32 i = 0; i < OLE2_HDR_DIFAT_COUNT; ++i) {
        tc_wr32(buf + OLE2_HDR_DIFAT_OFF + (isize)i * 4, (i == 0) ? 0u : OLE2_FREESECT);
    }

    u8 *fat_sec  = buf + (isize)sec_sz;
    u8 *dir_sec  = buf + (isize)(2u * sec_sz);
    u8 *mfat_sec = buf + (isize)(3u * sec_sz);
    for (u32 i = 0u; i < 128u; ++i) {
        tc_wr32(fat_sec + (isize)i * 4, OLE2_FREESECT);
        tc_wr32(mfat_sec + (isize)i * 4, OLE2_FREESECT);
    }
    tc_wr32(fat_sec + 0, 0xFFFFFFFDu);
    tc_wr32(fat_sec + 4, OLE2_ENDOFCHAIN);
    tc_wr32(fat_sec + 8, OLE2_ENDOFCHAIN);

    for (u32 i = 0u; i < mini_stream_secs; ++i) {
        u32 s = 3u + i;
        u32 nxt = (i + 1u < mini_stream_secs) ? (s + 1u) : OLE2_ENDOFCHAIN;
        tc_wr32(fat_sec + (isize)s * 4, nxt);
    }

    tc_ole2_write_dir_entry(dir_sec, "Root Entry", (u8)OLE2_OBJ_ROOT,
                            mini_stream_secs > 0u ? 3u : OLE2_ENDOFCHAIN,
                            mini_stream_bytes, 1);

    u32 cur_mini = 0u;
    u32 cur_reg = 3u + mini_stream_secs;
    u8 *mini_base = buf + (isize)(4u * sec_sz);
    for (i32 i = 0; i < n_streams; ++i) {
        const TcOleStreamSpec *sp = &streams[i];
        u32 start_s = OLE2_ENDOFCHAIN;
        if ((u32)sp->len < cutoff) {
            start_s = cur_mini;
            u32 m = ((u32)sp->len + mini_sz - 1u) / mini_sz;
            if (m == 0u) m = 1u;
            if (sp->len > 0 && sp->data) {
                mem_copy(mini_base + (isize)cur_mini * (isize)mini_sz, sp->data, (usize)sp->len);
            }
            for (u32 k = 0u; k < m; ++k) {
                u32 ms = cur_mini + k;
                u32 nxt = (k + 1u < m) ? (ms + 1u) : OLE2_ENDOFCHAIN;
                tc_wr32(mfat_sec + (isize)ms * 4, nxt);
            }
            cur_mini += m;
        } else {
            start_s = cur_reg;
            if (out_first_reg_sec && *out_first_reg_sec == OLE2_ENDOFCHAIN) {
                *out_first_reg_sec = cur_reg;
            }
            u32 s = ((u32)sp->len + sec_sz - 1u) / sec_sz;
            if (sp->len > 0 && sp->data) {
                mem_copy(buf + (isize)(cur_reg + 1u) * (isize)sec_sz, sp->data, (usize)sp->len);
            }
            for (u32 k = 0u; k < s; ++k) {
                u32 rs = cur_reg + k;
                u32 nxt = (k + 1u < s) ? (rs + 1u) : OLE2_ENDOFCHAIN;
                tc_wr32(fat_sec + (isize)rs * 4, nxt);
            }
            cur_reg += s;
        }
        tc_ole2_write_dir_entry(dir_sec + (isize)(i + 1) * OLE2_DIR_ENTRY_SIZE,
                                sp->name, (u8)OLE2_OBJ_STREAM, start_s, (u32)sp->len, IDX_NONE);
    }

    *out_len = file_len;
    return buf;
}

/* ---- 1. Base ZIP / XML / OLE2 Unit Tests + Deterministic Fuzzing ---- */

static void test_base_zip_unit_and_fuzz(u64 *rng) {
    Arena work = arena_create(KB(256));
    ZipWriter zw;
    zip_writer_init(&zw);

    Str store_payload = STR("application/x-notedesk-test");
    u8 *rep_buf = (u8 *)os_mem_alloc(512);
    CHECK(rep_buf != 0);
    for (isize i = 0; i < 512; ++i) {
        rep_buf[i] = (u8)('A' + (i % 16));
    }
    Str defl_payload = str_make(rep_buf, 512);

    CHECK(zip_writer_add(&zw, STR("mimetype"), store_payload, 0));
    CHECK(zip_writer_add(&zw, STR("dir/a.x"), defl_payload, 1));
    u8 *zbytes = 0;
    isize zlen = 0;
    CHECK(zip_writer_finish(&zw, &zbytes, &zlen));
    zip_writer_free(&zw);
    CHECK(zbytes != 0 && zlen > ZIP_EOCD_MIN_LEN);

    ZipArchive za;
    CHECK(zip_open(zbytes, zlen, &work, &za));
    CHECK(za.count == 2);
    CHECK(str_eq(za.entries[0].name, STR("mimetype")));
    CHECK(za.entries[0].method == (u16)ZIP_METHOD_STORE);
    CHECK(za.entries[1].method == (u16)ZIP_METHOD_DEFLATE);

    const ZipEntry *e0 = zip_find(&za, STR("mimetype"));
    const ZipEntry *e1 = zip_find(&za, STR("dir/a.x"));
    CHECK(e0 != 0 && e1 != 0);
    Str out0 = STR_EMPTY;
    Str out1 = STR_EMPTY;
    CHECK(zip_extract(&za, e0, &work, &work, 1024, &out0));
    CHECK(str_eq(out0, store_payload));
    CHECK(e0->crc32 == base_crc32(store_payload.data, (usize)store_payload.len));
    CHECK(zip_extract(&za, e1, &work, &work, 1024, &out1));
    CHECK(str_eq(out1, defl_payload));
    CHECK(e1->crc32 == base_crc32(defl_payload.data, (usize)defl_payload.len));

    /* Zip-bomb max_uncomp cap rejection */
    Str bomb_out = STR_EMPTY;
    CHECK(!zip_extract(&za, e1, &work, &work, 64, &bomb_out));

    /* Bit-flip CRC rejection on stored payload */
    u8 *corrupt = (u8 *)os_mem_alloc((usize)zlen);
    CHECK(corrupt != 0);
    mem_copy(corrupt, zbytes, (usize)zlen);
    isize pay0_off = ZIP_LOCAL_MIN_LEN + store_payload.len;
    corrupt[pay0_off - 1] ^= 0x01u;
    ZipArchive za_crc;
    CHECK(zip_open(corrupt, zlen, &work, &za_crc));
    CHECK(!zip_extract(&za_crc, &za_crc.entries[0], &work, &work, 1024, &out0));

    /* Path traversal rejection: API, writer, and patched CD in reader */
    CHECK(!zip_path_is_safe(STR("../evil")));
    CHECK(!zip_path_is_safe(STR("/etc/passwd")));
    CHECK(!zip_path_is_safe(STR("sub/../evil")));
    CHECK(!zip_path_is_safe(STR("C:\\win.ini")));
    ZipWriter zw_bad;
    zip_writer_init(&zw_bad);
    CHECK(!zip_writer_add(&zw_bad, STR("../evil"), STR("x"), 0));
    zip_writer_free(&zw_bad);
    zip_writer_init(&zw_bad);
    CHECK(!zip_writer_add(&zw_bad, STR("/etc/passwd"), STR("x"), 0));
    zip_writer_free(&zw_bad);

    mem_copy(corrupt, zbytes, (usize)zlen);
    isize name_off = str_find(str_make(corrupt, zlen), STR("dir/a.x"));
    isize cd_name_off = IDX_NONE;
    if (name_off >= 0 && name_off + 7 < zlen) {
        isize tail = str_find(str_make(corrupt + name_off + 7, zlen - (name_off + 7)), STR("dir/a.x"));
        if (tail >= 0) cd_name_off = name_off + 7 + tail;
    }
    CHECK(cd_name_off > 0);
    if (cd_name_off > 0) {
        mem_copy(corrupt + cd_name_off, "../evil", 7);
        CHECK(!zip_open(corrupt, zlen, &work, &za_crc));
        mem_copy(corrupt + cd_name_off, "/etc/pw", 7);
        CHECK(!zip_open(corrupt, zlen, &work, &za_crc));
    }

    /* 200 deterministic mutated / truncated ZIP inputs */
    for (i32 tc = 0; tc < 200; ++tc) {
        arena_reset(&work);
        isize mlen = 0;
        tc_mutate_buf(rng, zbytes, zlen, corrupt, &mlen);
        ZipArchive fz;
        if (zip_open(corrupt, mlen, &work, &fz)) {
            i32 lim = i32_min(fz.count, 4);
            for (i32 i = 0; i < lim; ++i) {
                Str ex = STR_EMPTY;
                (void)zip_extract(&fz, &fz.entries[i], &work, &work, 4096, &ex);
            }
        }
    }

    os_mem_free(corrupt);
    os_mem_free(zbytes);
    os_mem_free(rep_buf);
    arena_destroy(&work);
}

static void test_base_xml_unit_and_fuzz(u64 *rng) {
    Arena work = arena_create(KB(128));
    static const char kXmlDoc[] =
        "\xEF\xBB\xBF"
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<!-- hdr comment -->"
        "<w:p w:id=\"42\">"
        "<w:br/>"
        "<w:sz w:val=\"24\"/>"
        "&lt;&gt;&amp;&quot;&apos;&#65;&#x20AC;"
        "<![CDATA[<raw & cdata>]]>"
        "</w:p>";
    XmlReader r = xml_reader_from_str(STR(kXmlDoc));
    XmlTok tok;

    CHECK(xml_next(&r, &tok) && tok.kind == XML_PI && str_eq(tok.name, STR("xml")));
    CHECK(xml_next(&r, &tok) && tok.kind == XML_COMMENT && str_eq(tok.value, STR(" hdr comment ")));
    CHECK(xml_next(&r, &tok) && tok.kind == XML_OPEN_TAG &&
          str_eq(tok.ns, STR("w")) && str_eq(tok.name, STR("p")));
    CHECK(xml_next(&r, &tok) && tok.kind == XML_ATTR &&
          str_eq(tok.ns, STR("w")) && str_eq(tok.name, STR("id")) && str_eq(tok.value, STR("42")));
    CHECK(xml_next(&r, &tok) && tok.kind == XML_SELF_CLOSE_TAG &&
          str_eq(tok.ns, STR("w")) && str_eq(tok.name, STR("br")));
    CHECK(xml_next(&r, &tok) && tok.kind == XML_SELF_CLOSE_TAG &&
          str_eq(tok.ns, STR("w")) && str_eq(tok.name, STR("sz")));
    CHECK(xml_next(&r, &tok) && tok.kind == XML_ATTR &&
          str_eq(tok.ns, STR("w")) && str_eq(tok.name, STR("val")) && str_eq(tok.value, STR("24")));
    CHECK(xml_next(&r, &tok) && tok.kind == XML_TEXT);
    Str unesc = xml_unescape(&work, tok.value);
    CHECK(str_eq(unesc, STR("<>&\"'A\xE2\x82\xAC")));
    CHECK(xml_next(&r, &tok) && tok.kind == XML_CDATA && str_eq(tok.value, STR("<raw & cdata>")));
    CHECK(xml_next(&r, &tok) && tok.kind == XML_CLOSE_TAG &&
          str_eq(tok.ns, STR("w")) && str_eq(tok.name, STR("p")));
    CHECK(!xml_next(&r, &tok) && tok.kind == XML_EOF);

    /* Escape -> unescape round-trip */
    XmlBuf xb = {0};
    Str tricky = STR("a < b & c > \"d\" 'e'");
    CHECK(xml_buf_append_escaped(&xb, tricky));
    CHECK(str_eq(xml_unescape(&work, str_make(xb.data, xb.len)), tricky));
    xml_buf_free(&xb);

    /* 200 deterministic mutated XML inputs */
    isize base_len = (isize)sizeof(kXmlDoc) - 1;
    u8 *mut = (u8 *)os_mem_alloc((usize)base_len + 16);
    CHECK(mut != 0);
    for (i32 tc = 0; tc < 200; ++tc) {
        arena_reset(&work);
        isize mlen = 0;
        tc_mutate_buf(rng, (const u8 *)kXmlDoc, base_len, mut, &mlen);
        XmlReader fr = xml_reader_from_str(str_make(mut, mlen));
        XmlTok ft;
        i32 steps = 0;
        while (xml_next(&fr, &ft) && steps < 512) {
            if (ft.kind == XML_TEXT || ft.kind == XML_ATTR) {
                (void)xml_unescape(&work, ft.value);
            }
            steps++;
        }
        CHECK(steps < 512);
    }

    os_mem_free(mut);
    arena_destroy(&work);
}

static void test_base_ole2_unit_and_fuzz(u64 *rng) {
    Arena work = arena_create(KB(256));
    u8 *big_data = (u8 *)os_mem_alloc(4200);
    u8 *mini_data = (u8 *)os_mem_alloc(150);
    CHECK(big_data != 0 && mini_data != 0);
    for (isize i = 0; i < 4200; ++i) big_data[i] = (u8)((i * 7 + 3) & 0xFF);
    for (isize i = 0; i < 150; ++i) mini_data[i] = (u8)((i * 13 + 5) & 0xFF);

    TcOleStreamSpec specs[2] = {
        { "BigStream",  big_data,  4200 },
        { "MiniStream", mini_data, 150  },
    };
    isize ole_len = 0;
    u32 first_reg_sec = OLE2_ENDOFCHAIN;
    u8 *ole_buf = tc_build_ole2_v3(specs, 2, &ole_len, &first_reg_sec);
    CHECK(ole_buf != 0 && ole_len >= OLE2_HDR_SIZE && first_reg_sec != OLE2_ENDOFCHAIN);

    Ole2File f;
    CHECK(ole2_open(ole_buf, ole_len, &work, &f));
    i32 big_idx = IDX_NONE;
    i32 mini_idx = IDX_NONE;
    CHECK(ole2_find(&f, STR("BigStream"), &big_idx));
    CHECK(ole2_find(&f, STR("ministream"), &mini_idx));
    Str got_big = STR_EMPTY;
    Str got_mini = STR_EMPTY;
    CHECK(ole2_read_stream(&f, big_idx, &work, 8192, &got_big));
    CHECK(got_big.len == 4200 && mem_eq(got_big.data, big_data, 4200));
    CHECK(ole2_read_stream(&f, mini_idx, &work, 8192, &got_mini));
    CHECK(got_mini.len == 150 && mem_eq(got_mini.data, mini_data, 150));

    /* FAT self-loop cycle detection on regular stream & directory chain */
    u8 *cyc = (u8 *)os_mem_alloc((usize)ole_len);
    CHECK(cyc != 0);
    mem_copy(cyc, ole_buf, (usize)ole_len);
    tc_wr32(cyc + 512 + (isize)first_reg_sec * 4, first_reg_sec);
    Ole2File fc;
    CHECK(ole2_open(cyc, ole_len, &work, &fc));
    i32 cb_idx = IDX_NONE;
    CHECK(ole2_find(&fc, STR("BigStream"), &cb_idx));
    CHECK(!ole2_read_stream(&fc, cb_idx, &work, 8192, &got_big));

    mem_copy(cyc, ole_buf, (usize)ole_len);
    tc_wr32(cyc + 512 + 4, 1u);
    CHECK(!ole2_open(cyc, ole_len, &work, &fc));

    /* 150 deterministic mutated OLE2 inputs */
    for (i32 tc = 0; tc < 150; ++tc) {
        arena_reset(&work);
        isize mlen = 0;
        tc_mutate_buf(rng, ole_buf, ole_len, cyc, &mlen);
        Ole2File fm;
        if (ole2_open(cyc, mlen, &work, &fm)) {
            i32 lim = i32_min(fm.entry_count, 4);
            for (i32 i = 0; i < lim; ++i) {
                Str st = STR_EMPTY;
                (void)ole2_read_stream(&fm, i, &work, 16384, &st);
            }
        }
    }

    os_mem_free(cyc);
    os_mem_free(ole_buf);
    os_mem_free(mini_data);
    os_mem_free(big_data);
    arena_destroy(&work);
}

static void test_base_zip_xml_ole2_and_fuzz(void) {
    u64 rng = 0xC0DEC7A123456789u;
    test_base_zip_unit_and_fuzz(&rng);
    test_base_xml_unit_and_fuzz(&rng);
    test_base_ole2_unit_and_fuzz(&rng);
}

/* ---- 2. DOCX & ODT Full Round-Trip + Corrupt ZIP Rejection ---- */

static void tc_verify_probe_and_mimetype(const char *path, Str want_badge,
                                         Str want_sub, b32 check_mimetype) {
    ArenaTemp scratch = scratch_begin(0, 0);
    char *prev = arena_push(scratch.arena, char, NOTE_PREVIEW_BUF_CAP);
    i64 plines = 0;
    b32 papprox = 0;
    b32 pbin = 1;
    CHECK(note_codec_probe_preview(path, &plines, &papprox, &pbin, prev, NOTE_PREVIEW_BUF_CAP));
    CHECK(pbin == 0);
    CHECK(str_starts_with(str_from_cstr(prev), want_badge));
    if (want_sub.len > 0) {
        CHECK(str_find(str_from_cstr(prev), want_sub) >= 0);
    }
    if (check_mimetype) {
        u8 *raw = 0;
        isize rlen = 0;
        CHECK(os_fs_read_file(path, 4 * 1024 * 1024, &raw, &rlen));
        ZipArchive za;
        CHECK(zip_open(raw, rlen, scratch.arena, &za));
        CHECK(za.count > 0);
        CHECK(str_eq(za.entries[0].name, STR("mimetype")));
        CHECK(za.entries[0].method == (u16)ZIP_METHOD_STORE);
        os_mem_free(raw);
    }
    scratch_end(scratch);
}

static void tc_verify_word_roundtrip(NoteApp *app, const char *path, NoteCodecId want_codec,
                                     Str want_badge, b32 check_odt_mimetype,
                                     const u8 *png_bytes, isize png_len) {
    NoteTab *src = &app->tabs[0];
    char err[ERR_CAP];
    CHECK(note_codec_save_tab(app, src, path, err, ERR_CAP));
    tc_verify_probe_and_mimetype(path, want_badge, STR_EMPTY, check_odt_mimetype);

    i32 t_idx = note_app_new_scratch_tab(app, 1);
    CHECK(t_idx > 0);
    NoteTab *dst = &app->tabs[t_idx];
    CHECK(note_codec_open_into_tab(app, dst, path, err, ERR_CAP));
    CHECK(dst->codec_id == want_codec);
    CHECK(dst->view_id == VIEW_WORD);
    CHECK(tc_doc_contains(&dst->doc, STR("Quarterly Report")));
    CHECK(tc_doc_contains(&dst->doc, STR("**bold**")));
    CHECK(tc_doc_contains(&dst->doc, STR("*italic*")));
    CHECK(tc_doc_contains(&dst->doc, STR("<u>under</u>")));
    CHECK(tc_doc_contains(&dst->doc, STR("https://example.com")));
    CHECK(tc_doc_contains(&dst->doc, STR("Apples")));
    CHECK(tc_doc_contains(&dst->doc, STR("asset://pic.png")));

    const NoteAsset *a = note_asset_store_find(dst->assets, STR("pic.png"));
    CHECK(a != 0 && a->len == png_len && mem_eq(a->bytes, png_bytes, (usize)png_len));
    CHECK(tc_has_overlay(app, t_idx, STR("Ada"), STR("Check numbers")));
    CHECK(dst->word_paper_a4 == 1);
    CHECK(f32_abs(dst->word_margin_l_in - 1.25f) < 0.05f);
}

static void test_docx_and_odt_roundtrip(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);

    static const u8 kTinyPng[16] = {
        0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au,
        0x00u, 0x00u, 0x00u, 0x0Du, 'I', 'H', 'D', 'R',
    };
    static const char kRichMd[] =
        "# Quarterly Report\n"
        "\n"
        "Intro **bold** and *italic* and <u>under</u> and [link](https://example.com).\n"
        "\n"
        "| Item | Qty |\n"
        "| --- | --- |\n"
        "| Apples | 12 |\n"
        "\n"
        "![img](asset://pic.png)\n";

    NoteTab *t0 = &app->tabs[0];
    doc_set_text_mem(&t0->doc, STR(kRichMd));
    t0->lang = SYN_LANG_MARKDOWN;
    t0->word_paper_a4 = 1;
    t0->word_margin_l_in = 1.25f;
    t0->word_margin_r_in = 1.0f;
    CHECK(note_asset_store_add(&t0->assets, STR("pic.png"), STR("image/png"),
                               kTinyPng, (isize)sizeof(kTinyPng)));

    NoteOverlay *ov = &app->overlays[app->overlay_count++];
    mem_zero(ov, sizeof(*ov));
    ov->tab = tab_h_from_idx0(0);
    ov->line = 2;
    ov->col_start = 0;
    ov->col_end = 10;
    ov->kind = OVL_INFO;
    cstr_copy_cstr(ov->author, NOTE_OVL_AUTHOR_CAP, "Ada");
    cstr_copy_cstr(ov->label, NOTE_OVL_LABEL_CAP, "Check numbers");

    tc_verify_word_roundtrip(app, "/docs/test.docx", CODEC_ID_DOCX, STR("[DOCX]"),
                             0, kTinyPng, (isize)sizeof(kTinyPng));
    tc_verify_word_roundtrip(app, "/docs/test.odt", CODEC_ID_ODT, STR("[ODT]"),
                             1, kTinyPng, (isize)sizeof(kTinyPng));

    /* Corrupt ZIP .docx and .odt must fail cleanly */
    static const u8 kBadZip[] = { 'P', 'K', 0x03u, 0x04u, 'b', 'a', 'd', '_', 'z', 'i', 'p', '!' };
    CHECK(mock_vfs_put("/docs/bad.docx", kBadZip, (isize)sizeof(kBadZip)));
    CHECK(mock_vfs_put("/docs/bad.odt", kBadZip, (isize)sizeof(kBadZip)));
    i32 bad_idx = note_app_new_scratch_tab(app, 1);
    char err[ERR_CAP];
    CHECK(!note_codec_open_into_tab(app, &app->tabs[bad_idx], "/docs/bad.docx", err, ERR_CAP));
    CHECK(!note_codec_open_into_tab(app, &app->tabs[bad_idx], "/docs/bad.odt", err, ERR_CAP));

    note_app_shutdown(app);
    os_mem_free(app);
}

/* ---- 3. XLSX / ODS / Synthetic DOC / Synthetic EPUB / RTF Round-Trip ---- */

static void tc_verify_sheet_roundtrip(NoteApp *app, const char *path, NoteCodecId want_codec,
                                      Str want_badge, b32 check_ods_mimetype) {
    char err[ERR_CAP];
    CHECK(note_codec_save_tab(app, &app->tabs[0], path, err, ERR_CAP));
    tc_verify_probe_and_mimetype(path, want_badge, STR("Sales"), check_ods_mimetype);

    i32 t_idx = note_app_new_scratch_tab(app, 1);
    CHECK(t_idx > 0);
    NoteTab *dst = &app->tabs[t_idx];
    CHECK(note_codec_open_into_tab(app, dst, path, err, ERR_CAP));
    CHECK(dst->codec_id == want_codec);
    CHECK(dst->view_id == VIEW_TABLE);
    CHECK(dst->sheets != 0 && dst->sheets->count == 2);
    if (dst->sheets && dst->sheets->count >= 2) {
        CHECK(cstr_eq(dst->sheets->sheets[0].name, "Sales"));
        CHECK(cstr_eq(dst->sheets->sheets[1].name, "Summary"));
    }
    CHECK(tc_doc_contains(&dst->doc, STR("\"Apples, Red\"")));
    CHECK(tc_doc_contains(&dst->doc, STR("=SUM(A1:A2)")));
    CHECK(tc_doc_contains(&dst->doc, STR("25")));

    /* Edit Sheet 0, switch to Sheet 1, edit Sheet 1, switch back and verify both preserved */
    doc_move_cursor(&dst->doc, dst->doc.total_bytes, 0);
    CHECK(doc_insert_text(&dst->doc, STR("Extra0,99\n"), 1.0, 0));
    CHECK(note_sheet_book_switch(app, dst, 1));
    if (dst->sheets && dst->sheets->count >= 2) {
        CHECK(sheet_h_to_idx0(dst->sheets->active_sheet) == 1);
        CHECK(tc_doc_contains(&dst->doc, STR("Metric,Value")));
        CHECK(tc_doc_contains(&dst->doc, STR("Count,2")));
        doc_move_cursor(&dst->doc, dst->doc.total_bytes, 0);
        CHECK(doc_insert_text(&dst->doc, STR("Note1,77\n"), 2.0, 0));
        CHECK(note_sheet_book_switch(app, dst, 0));
        CHECK(tc_doc_contains(&dst->doc, STR("Extra0,99")));
        CHECK(note_sheet_book_switch(app, dst, 1));
        CHECK(tc_doc_contains(&dst->doc, STR("Note1,77")));
    }
}

static u8 *tc_build_synthetic_doc(b32 encrypted, isize *out_len) {
    u8 *wd = (u8 *)os_mem_calloc(1, 600);
    u8 *tbl = (u8 *)os_mem_calloc(1, 64);
    if (!wd || !tbl) {
        os_mem_free(wd);
        os_mem_free(tbl);
        return 0;
    }

    /* Piece 0 (CP1252) at 0x01C0: "Price \x80 99\r" (11 chars) */
    const u32 off0 = 0x01C0u;
    static const u8 kP0[11] = { 'P', 'r', 'i', 'c', 'e', ' ', 0x80u, ' ', '9', '9', 0x0Du };
    mem_copy(wd + off0, kP0, sizeof(kP0));

    /* Piece 1 (UTF-16LE) at 0x0200: "Caf\xE9 \x65E5" (6 UTF-16 units) */
    const u32 off1 = 0x0200u;
    static const u16 kP1[6] = { 'C', 'a', 'f', 0x00E9u, ' ', 0x65E5u };
    for (isize i = 0; i < 6; ++i) tc_wr16(wd + off1 + i * 2, kP1[i]);

    /* 1Table Clx: 0x02 + lcb(28) + 3 CPs (0, 11, 17) + 2 PCDs (8 bytes each) = 33 bytes */
    const u32 lcb_pcdt = 28u;
    const u32 clx_len = 5u + lcb_pcdt;
    tbl[0] = 0x02u;
    tc_wr32(tbl + 1, lcb_pcdt);
    tc_wr32(tbl + 5, 0u);
    tc_wr32(tbl + 9, 11u);
    tc_wr32(tbl + 13, 17u);
    tc_wr32(tbl + 17 + 2, 0x40000000u | (off0 << 1u));
    tc_wr32(tbl + 25 + 2, off1);

    /* FIB header */
    tc_wr16(wd + 0x0000, 0xA5ECu);
    tc_wr16(wd + 0x000A, encrypted ? 0x0300u : 0x0200u);
    tc_wr32(wd + 0x004C, 17u);
    tc_wr32(wd + 0x01A2, 0u);
    tc_wr32(wd + 0x01A6, clx_len);

    TcOleStreamSpec specs[2] = {
        { "WordDocument", wd,  600     },
        { "1Table",       tbl, (isize)clx_len },
    };
    u8 *ole = tc_build_ole2_v3(specs, 2, out_len, 0);
    os_mem_free(wd);
    os_mem_free(tbl);
    return ole;
}

static void test_xlsx_ods_doc_epub_rtf_roundtrip(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);

    /* 1) XLSX & ODS 2-sheet round-trip */
    Str s0_csv = STR("Item,Amount,Formula\n\"Apples, Red\",10,=SUM(A1:A2)\n\"Bob \"\"B\"\"\",25,35\n");
    Str s1_csv = STR("Metric,Value\nCount,2\n");
    NoteTab *t0 = &app->tabs[0];
    doc_set_text_mem(&t0->doc, s0_csv);
    t0->lang = SYN_LANG_CSV;
    CHECK(tc_sheet_book_add(&t0->sheets, STR("Sales"), s0_csv));
    CHECK(tc_sheet_book_add(&t0->sheets, STR("Summary"), s1_csv));
    t0->sheets->active_sheet = sheet_h_from_idx0(0);

    tc_verify_sheet_roundtrip(app, "/docs/book.xlsx", CODEC_ID_XLSX, STR("[XLSX]"), 0);
    tc_verify_sheet_roundtrip(app, "/docs/book.ods", CODEC_ID_ODS, STR("[ODS]"), 1);

    /* 2) Synthetic .doc (CP1252 + UTF-16LE) & encrypted .doc rejection */
    isize doc_len = 0;
    u8 *doc_bytes = tc_build_synthetic_doc(0, &doc_len);
    CHECK(doc_bytes != 0 && doc_len >= OLE2_HDR_SIZE);
    CHECK(mock_vfs_put("/docs/legacy.doc", doc_bytes, doc_len));
    os_mem_free(doc_bytes);

    i32 doc_idx = note_app_new_scratch_tab(app, 1);
    char err[ERR_CAP];
    CHECK(note_codec_open_into_tab(app, &app->tabs[doc_idx], "/docs/legacy.doc", err, ERR_CAP));
    CHECK(app->tabs[doc_idx].codec_id == CODEC_ID_DOC);
    CHECK(app->tabs[doc_idx].view_id == VIEW_WORD);
    CHECK(tc_doc_contains(&app->tabs[doc_idx].doc, STR("Price \xE2\x82\xAC 99")));
    CHECK(tc_doc_contains(&app->tabs[doc_idx].doc, STR("Caf\xC3\xA9 \xE6\x97\xA5")));

    isize enc_len = 0;
    u8 *enc_bytes = tc_build_synthetic_doc(1, &enc_len);
    CHECK(enc_bytes != 0 && mock_vfs_put("/docs/enc.doc", enc_bytes, enc_len));
    os_mem_free(enc_bytes);
    err[0] = 0;
    CHECK(!note_codec_open_into_tab(app, &app->tabs[doc_idx], "/docs/enc.doc", err, ERR_CAP));
    CHECK(str_find(str_from_cstr(err), STR("Encrypted")) >= 0);

    /* 3) Synthetic .epub (container.xml + content.opf + ch1.xhtml + img.png) */
    static const u8 kEpubPng[16] = {
        0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au,
        0x00u, 0x00u, 0x00u, 0x0Du, 'I', 'H', 'D', 'R',
    };
    ZipWriter ezw;
    zip_writer_init(&ezw);
    CHECK(zip_writer_add(&ezw, STR("mimetype"), STR("application/epub+zip"), 0));
    CHECK(zip_writer_add(&ezw, STR("META-INF/container.xml"), STR(
        "<?xml version=\"1.0\"?>"
        "<container version=\"1.0\" xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\">"
        "<rootfiles><rootfile full-path=\"OEBPS/content.opf\" media-type=\"application/oebps-package+xml\"/>"
        "</rootfiles></container>"), 1));
    CHECK(zip_writer_add(&ezw, STR("OEBPS/content.opf"), STR(
        "<?xml version=\"1.0\"?>"
        "<package xmlns=\"http://www.idpf.org/2007/opf\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
        "<metadata><dc:title>Book Title</dc:title></metadata>"
        "<manifest>"
        "<item id=\"ch1\" href=\"ch1.xhtml\" media-type=\"application/xhtml+xml\"/>"
        "<item id=\"img1\" href=\"../img.png\" media-type=\"image/png\"/>"
        "</manifest>"
        "<spine><itemref idref=\"ch1\"/></spine></package>"), 1));
    CHECK(zip_writer_add(&ezw, STR("OEBPS/ch1.xhtml"), STR(
        "<html><body><h1>Chapter One</h1>"
        "<p>Hello <b>EPUB</b> world.</p>"
        "<img src=\"../img.png\" alt=\"Cover\"/></body></html>"), 1));
    CHECK(zip_writer_add(&ezw, STR("img.png"), str_make(kEpubPng, (isize)sizeof(kEpubPng)), 0));
    u8 *epub_bytes = 0;
    isize epub_len = 0;
    CHECK(zip_writer_finish(&ezw, &epub_bytes, &epub_len));
    zip_writer_free(&ezw);
    CHECK(mock_vfs_put("/docs/book.epub", epub_bytes, epub_len));
    os_mem_free(epub_bytes);

    i32 epub_idx = note_app_new_scratch_tab(app, 1);
    NoteTab *etab = &app->tabs[epub_idx];
    CHECK(note_codec_open_into_tab(app, etab, "/docs/book.epub", err, ERR_CAP));
    CHECK(etab->codec_id == CODEC_ID_EPUB);
    CHECK(etab->view_id == VIEW_MD_HYBRID);
    CHECK(tc_doc_contains(&etab->doc, STR("Book Title")));
    CHECK(tc_doc_contains(&etab->doc, STR("Chapter One")));
    CHECK(tc_doc_contains(&etab->doc, STR("**EPUB**")));
    CHECK(tc_doc_contains(&etab->doc, STR("asset://img.png")));
    const NoteAsset *eimg = note_asset_store_find(etab->assets, STR("img.png"));
    CHECK(eimg != 0 && eimg->len == (isize)sizeof(kEpubPng) &&
          mem_eq(eimg->bytes, kEpubPng, sizeof(kEpubPng)));

    /* 4) RTF round-trip */
    i32 rtf_s = note_app_new_scratch_tab(app, 1);
    doc_set_text_mem(&app->tabs[rtf_s].doc, STR("# RTF Heading\n\nSome **bold** and *italic* prose.\n"));
    CHECK(note_codec_save_tab(app, &app->tabs[rtf_s], "/docs/sample.rtf", err, ERR_CAP));
    i32 rtf_d = note_app_new_scratch_tab(app, 1);
    CHECK(note_codec_open_into_tab(app, &app->tabs[rtf_d], "/docs/sample.rtf", err, ERR_CAP));
    CHECK(app->tabs[rtf_d].codec_id == CODEC_ID_RTF);
    CHECK(app->tabs[rtf_d].view_id == VIEW_WORD);
    CHECK(tc_doc_contains(&app->tabs[rtf_d].doc, STR("RTF Heading")));
    CHECK(tc_doc_contains(&app->tabs[rtf_d].doc, STR("bold")));
    CHECK(tc_doc_contains(&app->tabs[rtf_d].doc, STR("italic")));

    note_app_shutdown(app);
    os_mem_free(app);
}

/* ---- 4. --defaults (no_config), Huge-CSV Scaling & Extra Markup Tokenizers ---- */

static void test_defaults_huge_csv_and_markup(void) {
    mock_vfs_reset();
    static const char kCustomIni[] = "[settings]\ntheme = light\nwide_margin = wide\n";
    CHECK(mock_vfs_put("/mock/config/config.ini", (const u8 *)kCustomIni,
                       (isize)sizeof(kCustomIni) - 1));

    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);
    CHECK(app->no_config == 1);
    CHECK(app->wide_margin == NOTE_MARGIN_AUTO);
    CHECK(app->theme_id == THEME_DARK);

    /* save_config must NOT write to disk when no_config == 1 */
    CHECK(os_fs_remove("/mock/config/config.ini"));
    app->theme_id = THEME_LIGHT;
    CHECK(note_app_save_config(app));
    CHECK(!mock_vfs_exists("/mock/config/config.ini"));

    /* Huge-CSV: 1,500 data rows + 1 header = 1,501 lines, 50 groups x 30 rows each */
    XmlBuf csv = {0};
    CHECK(xml_buf_append_cstr(&csv, "name,price,rate,group\n"));
    char row_line[96];
    for (i32 i = 0; i < 1500; ++i) {
        i32 grp = i / 30;
        b32 first_in_grp = ((i % 30) == 0) ? 1 : 0;
        isize rlen = 0;
        if (first_in_grp) {
            rlen = cstr_fmt(row_line, (isize)sizeof(row_line),
                            "  item_%d  ,%d.5,0.25,Grp%d\n", i, i + 10, grp);
        } else {
            rlen = cstr_fmt(row_line, (isize)sizeof(row_line),
                            "  item_%d  ,%d.5,0.25,\n", i, i + 10);
        }
        CHECK(xml_buf_append_raw(&csv, str_make(row_line, rlen)));
    }

    NoteTab *tab = &app->tabs[0];
    doc_set_text_mem(&tab->doc, str_make(csv.data, csv.len - 1));
    xml_buf_free(&csv);
    tab->lang = SYN_LANG_CSV;
    NoteTableState *ts = note_tab_ensure_table_state(tab);
    CHECK(ts != 0);
    ts->has_header = 1;
    CHECK(doc_total_lines(&tab->doc) == 1501);

    /* Currency & Percent column formatting */
    CHECK(note_tbl_apply_col_fmt(app, tab, 1, COL_FMT_CURRENCY, 1.0));
    CHECK(note_tbl_apply_col_fmt(app, tab, 2, COL_FMT_PERCENT, 2.0));
    /* Trim col 0 & Fill Down col 3 */
    CHECK(note_tbl_apply_col_rule(app, tab, 0, TBL_COL_RULE_TRIM, 3.0));
    CHECK(note_tbl_apply_col_rule(app, tab, 3, TBL_COL_RULE_FILL_DOWN, 4.0));

    ArenaTemp scratch = scratch_begin(0, 0);
    Str r1 = note_tbl_read_line_arena(scratch.arena, &tab->doc, 1, 0, 0);
    Str r2 = note_tbl_read_line_arena(scratch.arena, &tab->doc, 2, 0, 0);
    Str r1500 = note_tbl_read_line_arena(scratch.arena, &tab->doc, 1500, 0, 0);
    CHECK(str_eq(r1, STR("item_0,$10.50,25.0%,Grp0")));
    CHECK(str_eq(r2, STR("item_1,$11.50,25.0%,Grp0")));
    CHECK(str_eq(r1500, STR("item_1499,\"$1,509.50\",25.0%,Grp49")));
    scratch_end(scratch);

    /* Clear 10 cells in col 0 (rows 10..19), then Drop Empty -> 1,491 rows */
    CHECK(note_tbl_clear_range(&tab->doc, ',', 10, 0, 19, 0, 5.0));
    CHECK(note_tbl_apply_col_rule(app, tab, 0, TBL_COL_RULE_DROP_EMPTY, 6.0));
    CHECK(doc_total_lines(&tab->doc) == 1491);

    /* Dedupe on col 3 (50 distinct groups) -> 1 header + 50 rows = 51 lines */
    CHECK(note_tbl_apply_col_rule(app, tab, 3, TBL_COL_RULE_DEDUPE_ROW, 7.0));
    CHECK(doc_total_lines(&tab->doc) == 51);

    /* Extra markup language detection & valid non-empty tokenization */
    CHECK(syn_detect_lang_by_path(STR("/notes/tasks.org"), STR_EMPTY) == SYN_LANG_ORG);
    CHECK(syn_detect_lang_by_path(STR("/notes/manual.adoc"), STR_EMPTY) == SYN_LANG_ASCIIDOC);
    CHECK(syn_detect_lang_by_path(STR("/notes/spec.rst"), STR_EMPTY) == SYN_LANG_RST);
    CHECK(syn_detect_lang_by_path(STR("/notes/thesis.tex"), STR_EMPTY) == SYN_LANG_LATEX);

    static const SynLang kExtraLangs[4] = {
        SYN_LANG_ORG, SYN_LANG_ASCIIDOC, SYN_LANG_RST, SYN_LANG_LATEX,
    };
    static const char *const kExtraSrcs[4] = {
        "* TODO Ship release\n#+BEGIN_SRC c\nint x = 1;\n#+END_SRC\n[[https://example.com][link]]\n",
        "= Document Title\n:author: Ada\n// comment\n*bold* and `code`\n",
        "Heading\n=======\n.. note:: Read ``inline`` text.\n",
        "\\section{Intro} % comment\n\\textbf{bold} $x^2 + 1$\n",
    };
    SynSpan *spans = (SynSpan *)os_mem_alloc(256 * sizeof(SynSpan));
    CHECK(spans != 0);
    for (i32 i = 0; i < 4; ++i) {
        Str src = str_from_cstr(kExtraSrcs[i]);
        i32 n = syn_tokenize(src, kExtraLangs[i], spans, 256);
        CHECK(n > 0);
        CHECK(test_tbl_check_spans_valid(src, spans, n));
    }
    os_mem_free(spans);

    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_codec_tests(void) {
    test_base_zip_xml_ole2_and_fuzz();
    test_docx_and_odt_roundtrip();
    test_xlsx_ods_doc_epub_rtf_roundtrip();
    test_defaults_huge_csv_and_markup();
}
