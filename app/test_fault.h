#pragma once

/*
 * app/test_fault.h — SQLite-Style Anomaly, OOM Sweep & Fault Injection Suite (Pure C11).
 *
 * Included by app/test_core.c. Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 * - Nth-allocation sticky OOM sweep across core APIs with exact 0-leak verification.
 * - .ndundo v2 byte-boundary truncation & header bit-flip corruption matrix (0 leaks).
 * - Mid-stream atomic save failure verifying original VFS bytes & orig_map preservation.
 */

#include "base/base_lz.h"
#include "base/base_patch.h"
#include "base/base_regex.h"
#include "app/note_diff.h"

static void fault_reset_hooks(void) {
    g_mock_oom_countdown = 0;
    g_mock_oom_sticky = 0;
    g_mock_fail_write_after = 0;
}

static void fault_prewarm_scratch(void) {
    fault_reset_hooks();
    os_scratch_release();
    Arena *pool = os_scratch_pool();
    for (isize i = 0; i < BASE_SCRATCH_COUNT; ++i) {
        pool[i] = arena_create(KB(256));
    }
}

static b32 fault_doc_invariants_ok(const NoteDoc *d) {
    if (!d || d->total_bytes < 0 || d->piece_count < 0) return 0;
    i64 sum = 0;
    for (i32 i = 0; i < d->piece_count; ++i) {
        if (d->pieces[i].len <= 0 || d->pieces[i].off < 0) return 0;
        sum += d->pieces[i].len;
    }
    return sum == d->total_bytes;
}

static void fault_diff_free_all(NoteDiffView *dv) {
    if (!dv) return;
    os_mem_free(dv->left.buf);
    os_mem_free(dv->left.line_offs);
    os_mem_free(dv->left.line_lens);
    os_mem_free(dv->left.line_hashes);
    os_mem_free(dv->right.buf);
    os_mem_free(dv->right.line_offs);
    os_mem_free(dv->right.line_lens);
    os_mem_free(dv->right.line_hashes);
    os_mem_free(dv->rows);
    os_mem_free(dv->hunks);
    os_mem_free(dv->vis);
    os_mem_free(dv->fold_expanded);
    os_mem_free(dv);
}

/* ---- 1. Nth-Allocation Sticky OOM Sweep ---- */

static void test_fault_oom_sweep(void) {
    fault_prewarm_scratch();
    mock_vfs_reset();

    char err[ERR_CAP];
    const char *sample = "alpha foo beta\nfoo gamma delta\nline3 foo end\n";
    CHECK(mock_vfs_put("/fault/src.txt", (const u8 *)sample, cstr_len(sample)));

    /* Prepare a real .ndundo v2 file for note_undo_load_disk OOM sweep */
    NoteDoc *prep = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
    CHECK(prep != 0);
    doc_init(prep);
    CHECK(doc_open_file(prep, "/fault/src.txt", err, ERR_CAP));
    for (i32 i = 0; i < 20; ++i) {
        doc_move_cursor(prep, prep->total_bytes, 0);
        CHECK(doc_insert_text(prep, STR("repeat_undo_line\n"), 10.0 + (f64)i * 2.0, 0));
    }
    CHECK(doc_save_file(prep, "/fault/undo_doc.txt", err, ERR_CAP));
    CHECK(note_undo_save_disk(prep, "/mock/cache/undo/fault_oom.ndundo"));
    doc_free(prep);
    os_mem_free(prep);

    /* Prepare valid NDPT v1 patch & LZ input buffers */
    const u8 psrc[16] = "Hello old world!";
    const u8 pdst[17] = "Hello NEW world!!";
    u8 pbuf[160];
    mem_zero(pbuf, sizeof(pbuf));
    {
        u8 ops[18];
        isize on = 0;
        ops[on++] = (u8)NDPATCH_OP_COPY;
        ops[on++] = 0u;
        ops[on++] = 6u;
        ops[on++] = (u8)NDPATCH_OP_LIT;
        ops[on++] = 3u;
        ops[on++] = 'N';
        ops[on++] = 'E';
        ops[on++] = 'W';
        ops[on++] = (u8)NDPATCH_OP_COPY;
        ops[on++] = 6u;
        ops[on++] = 7u;
        ops[on++] = (u8)NDPATCH_OP_LIT;
        ops[on++] = 1u;
        ops[on++] = '!';
        u32 mg = NDPATCH_MAGIC;
        u32 vr = NDPATCH_VERSION;
        u64 ssz = 16u;
        u64 dsz = 17u;
        u64 rlen = (u64)on;
        u8 sha[UPD_SHA256_BYTES];
        mem_copy(pbuf + NDPATCH_OFF_MAGIC, &mg, 4);
        mem_copy(pbuf + NDPATCH_OFF_VERSION, &vr, 4);
        mem_copy(pbuf + NDPATCH_OFF_SRC_SIZE, &ssz, 8);
        upd_sha256_bytes(psrc, 16, sha);
        mem_copy(pbuf + NDPATCH_OFF_SRC_SHA256, sha, UPD_SHA256_BYTES);
        mem_copy(pbuf + NDPATCH_OFF_DST_SIZE, &dsz, 8);
        upd_sha256_bytes(pdst, 17, sha);
        mem_copy(pbuf + NDPATCH_OFF_DST_SHA256, sha, UPD_SHA256_BYTES);
        mem_copy(pbuf + NDPATCH_OFF_RAW_OPS, &rlen, 8);
        mem_copy(pbuf + NDPATCH_HDR_SIZE, ops, (usize)on);
    }

    u8 *lz_in = (u8 *)os_mem_alloc(512);
    u8 *lz_out = (u8 *)os_mem_alloc(1024);
    u8 *pd_out = (u8 *)os_mem_alloc(64);
    CHECK(lz_in != 0 && lz_out != 0 && pd_out != 0);
    for (isize i = 0; i < 512; ++i) lz_in[i] = (u8)('A' + (i % 16));

    const i64 base_live = g_mock_alloc_live;
    b32 all_ok = 1;

    /* Sweep 1: doc_open_file */
    for (i64 n = 1; n <= 32 && all_ok; ++n) {
        NoteDoc *d = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
        doc_init(d);
        g_mock_oom_countdown = n;
        g_mock_oom_sticky = 1;
        (void)doc_open_file(d, "/fault/src.txt", err, ERR_CAP);
        b32 reached_end = (g_mock_oom_countdown > 0);
        fault_reset_hooks();
        if (!fault_doc_invariants_ok(d)) all_ok = 0;
        doc_free(d);
        os_mem_free(d);
        if (g_mock_alloc_live != base_live || g_mock_open_maps != 0) all_ok = 0;
        if (reached_end) break;
    }

    /* Sweep 2: doc_insert_text (triggering add_buf + piece + undo growth) */
    for (i64 n = 1; n <= 32 && all_ok; ++n) {
        NoteDoc *d = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
        doc_init(d);
        g_mock_oom_countdown = n;
        g_mock_oom_sticky = 1;
        (void)doc_insert_text(d, STR("inserted payload text for oom test\n"), 5.0, 0);
        b32 reached_end = (g_mock_oom_countdown > 0);
        fault_reset_hooks();
        if (!fault_doc_invariants_ok(d)) all_ok = 0;
        doc_free(d);
        os_mem_free(d);
        if (g_mock_alloc_live != base_live) all_ok = 0;
        if (reached_end) break;
    }

    /* Sweep 3: doc_replace_all */
    for (i64 n = 1; n <= 32 && all_ok; ++n) {
        NoteDoc *d = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
        doc_init(d);
        doc_set_text_mem(d, str_from_cstr(sample));
        g_mock_oom_countdown = n;
        g_mock_oom_sticky = 1;
        (void)doc_replace_all(d, STR("foo"), STR("REPLACEMENT_STR"), 1, 6.0);
        b32 reached_end = (g_mock_oom_countdown > 0);
        fault_reset_hooks();
        if (!fault_doc_invariants_ok(d)) all_ok = 0;
        doc_free(d);
        os_mem_free(d);
        if (g_mock_alloc_live != base_live) all_ok = 0;
        if (reached_end) break;
    }

    /* Sweep 4: doc_save_file */
    for (i64 n = 1; n <= 32 && all_ok; ++n) {
        NoteDoc *d = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
        doc_init(d);
        doc_set_text_mem(d, str_from_cstr(sample));
        g_mock_oom_countdown = n;
        g_mock_oom_sticky = 1;
        (void)doc_save_file(d, "/fault/save_oom.txt", err, ERR_CAP);
        b32 reached_end = (g_mock_oom_countdown > 0);
        fault_reset_hooks();
        if (!fault_doc_invariants_ok(d)) all_ok = 0;
        doc_free(d);
        os_mem_free(d);
        (void)os_fs_remove("/fault/save_oom.txt");
        if (g_mock_alloc_live != base_live || g_mock_open_maps != 0) all_ok = 0;
        if (reached_end) break;
    }

    /* Sweep 5: note_undo_pack_snapshot & note_undo_load_disk */
    for (i64 n = 1; n <= 32 && all_ok; ++n) {
        NoteDoc *d = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
        doc_init(d);
        (void)doc_open_file(d, "/fault/undo_doc.txt", err, ERR_CAP);
        g_mock_oom_countdown = n;
        g_mock_oom_sticky = 1;
        b32 loaded = note_undo_load_disk(d, "/mock/cache/undo/fault_oom.ndundo");
        b32 reached_end = (g_mock_oom_countdown > 0);
        fault_reset_hooks();
        if (loaded) {
            NoteUndoSnapshot snap = {0};
            g_mock_oom_countdown = n;
            g_mock_oom_sticky = 1;
            b32 packed = note_undo_pack_snapshot(d, &snap);
            fault_reset_hooks();
            if (packed) note_undo_free_snapshot(&snap);
        }
        doc_free(d);
        os_mem_free(d);
        if (g_mock_alloc_live != base_live || g_mock_open_maps != 0) all_ok = 0;
        if (reached_end) break;
    }

    /* Sweep 6: note_diff_compute_buffers */
    for (i64 n = 1; n <= 48 && all_ok; ++n) {
        NoteDiffView *dv = (NoteDiffView *)os_mem_calloc(1, sizeof(NoteDiffView));
        const char *la = "a\nb\nc\nd\ne\nf\ng\nh\n";
        const char *rb = "a\nx\nc\ny\ne\nz\ng\nh\n";
        dv->left.len = cstr_len(la);
        dv->left.buf = (u8 *)os_mem_alloc((usize)dv->left.len);
        mem_copy(dv->left.buf, la, (usize)dv->left.len);
        dv->right.len = cstr_len(rb);
        dv->right.buf = (u8 *)os_mem_alloc((usize)dv->right.len);
        mem_copy(dv->right.buf, rb, (usize)dv->right.len);
        g_mock_oom_countdown = n;
        g_mock_oom_sticky = 1;
        (void)note_diff_compute_buffers(dv);
        b32 reached_end = (g_mock_oom_countdown > 0);
        fault_reset_hooks();
        fault_diff_free_all(dv);
        if (g_mock_alloc_live != base_live) all_ok = 0;
        if (reached_end) break;
    }

    /* Sweep 7: lz_compress, ndpatch_apply_into & base_regex_compile */
    ArenaTemp scr = scratch_begin(0, 0);
    for (i64 n = 1; n <= 32 && all_ok; ++n) {
        g_mock_oom_countdown = n;
        g_mock_oom_sticky = 1;
        (void)lz_compress(lz_in, 512, lz_out, 1024, scr.arena);
        (void)ndpatch_apply_into(psrc, 16, pbuf, NDPATCH_HDR_SIZE + 14,
                                 pd_out, 64, 0, 0, scr.arena, err, ERR_CAP);
        BaseRegex re = {0};
        b32 re_ok = base_regex_compile(&re, STR("([a-z]+|[0-9]+)\\s+[^x-z]*?end$"), 0, err, ERR_CAP);
        b32 reached_end = (g_mock_oom_countdown > 0);
        fault_reset_hooks();
        if (re_ok) base_regex_free(&re);
        if (g_mock_alloc_live != base_live) all_ok = 0;
        if (reached_end) break;
    }
    scratch_end(scr);

    CHECK(all_ok);
    fault_reset_hooks();
    os_mem_free(lz_in);
    os_mem_free(lz_out);
    os_mem_free(pd_out);
    mock_vfs_reset();
}

/* ---- 2. .ndundo Byte-Boundary Truncation & Header Bit-Flip Matrix ---- */

static void test_fault_ndundo_truncation_and_bitflips(void) {
    fault_reset_hooks();
    mock_vfs_reset();
    char err[ERR_CAP];

    NoteDoc *d = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
    CHECK(d != 0);
    doc_init(d);
    doc_set_text_mem(d, STR("seed\n"));
    for (i32 i = 0; i < 40; ++i) {
        doc_move_cursor(d, d->total_bytes, 0);
        CHECK(doc_insert_text(d, STR("repeated_history_entry_0123456789\n"),
                              10.0 + (f64)i * 2.0, 0));
    }
    CHECK(doc_save_file(d, "/fault/hist.txt", err, ERR_CAP));
    const char *cpath = "/mock/cache/undo/fault_matrix.ndundo";
    CHECK(note_undo_save_disk(d, cpath));

    u8 *orig = 0;
    isize orig_len = 0;
    CHECK(os_fs_read_file(cpath, UNDO_CACHE_MAX_BYTES, &orig, &orig_len));
    CHECK(orig != 0 && orig_len > 64);
    /* Verify it is genuine LZ-compressed v2 */
    u32 flags = 0u;
    if (orig && orig_len >= 12) mem_copy(&flags, orig + 8, 4);
    CHECK((flags & 1u) != 0u);

    NoteDoc *d2 = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
    u8 *mut = (u8 *)os_mem_alloc((usize)orig_len);
    CHECK(d2 != 0 && mut != 0);
    doc_init(d2);
    CHECK(doc_open_file(d2, "/fault/hist.txt", err, ERR_CAP));

    b32 matrix_ok = 1;
    /* Truncate to every prefix k = 0 .. N-1 (step 1 across header + compact step on body) */
    isize step = (orig_len <= 1024) ? 1 : isize_max(1, (orig_len - 128) / 256);
    for (isize k = 0; k < orig_len && matrix_ok; ) {
        (void)mock_vfs_put(cpath, orig, k);
        i64 live_before = g_mock_alloc_live;
        if (note_undo_load_disk(d2, cpath)) matrix_ok = 0;
        if (g_mock_alloc_live != live_before) matrix_ok = 0;
        k += (k < 128 || k + 4 >= orig_len) ? 1 : step;
    }

    /* Flip 1 bit in every header byte 0..63 */
    for (isize b = 0; b < 64 && b < orig_len && matrix_ok; ++b) {
        mem_copy(mut, orig, (usize)orig_len);
        mut[b] ^= 0x01u;
        (void)mock_vfs_put(cpath, mut, orig_len);
        i64 live_before = g_mock_alloc_live;
        if (note_undo_load_disk(d2, cpath)) matrix_ok = 0;
        if (g_mock_alloc_live != live_before) matrix_ok = 0;
    }

    /* Restoring intact blob still loads cleanly */
    (void)mock_vfs_put(cpath, orig, orig_len);
    CHECK(matrix_ok);
    CHECK(note_undo_load_disk(d2, cpath));

    doc_free(d2);
    doc_free(d);
    os_mem_free(d2);
    os_mem_free(d);
    os_mem_free(mut);
    os_mem_free(orig);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
    fault_reset_hooks();
}

/* ---- 3. Mid-Stream Atomic Save Failure ---- */

static void test_fault_mid_stream_atomic_save(void) {
    fault_reset_hooks();
    mock_vfs_reset();
    char err[ERR_CAP];

    /* >128 KiB file (192 KiB -> 3 x 64 KiB write chunks) */
    const isize big_len = 192 * 1024;
    u8 *orig_bytes = (u8 *)os_mem_alloc((usize)big_len);
    CHECK(orig_bytes != 0);
    for (isize i = 0; i < big_len; ++i) {
        orig_bytes[i] = ((i % 64) == 63) ? (u8)'\n' : (u8)('a' + (i % 26));
    }
    const char *path = "/fault/atomic_big.txt";
    CHECK(mock_vfs_put(path, orig_bytes, big_len));

    NoteDoc *d = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
    CHECK(d != 0);
    doc_init(d);
    CHECK(doc_open_file(d, path, err, ERR_CAP));

    /* Modify head and tail */
    doc_move_cursor(d, 0, 0);
    CHECK(doc_insert_text(d, STR("ATOMIC_HEAD\n"), 10.0, 0));
    doc_move_cursor(d, d->total_bytes, 0);
    CHECK(doc_insert_text(d, STR("ATOMIC_TAIL\n"), 12.0, 0));
    CHECK(d->dirty == 1);

    const i64 expected_mod_len = (i64)big_len + 24;
    CHECK(d->total_bytes == expected_mod_len);

    /* Inject write failure on 2nd chunk write */
    g_mock_fail_write_after = 2;
    b32 save_ok = doc_save_file(d, path, err, ERR_CAP);
    fault_reset_hooks();

    CHECK(save_ok == 0);
    CHECK(d->dirty == 1);
    CHECK(d->orig_map.mapped == 1 && d->orig_map.data != 0);

    /* Original VFS file bytes must be 100% untouched */
    MockVfsFile *vf = mock_vfs_find(path);
    CHECK(vf != 0 && vf->len == big_len && mem_eq(vf->data, orig_bytes, (usize)big_len));

    /* Live doc (backed by orig_map + add_buf) must remain readable & intact */
    u8 *readback = (u8 *)os_mem_alloc((usize)expected_mod_len);
    CHECK(readback != 0);
    CHECK(doc_read_bytes(d, 0, readback, expected_mod_len) == expected_mod_len);
    CHECK(mem_eq(readback, "ATOMIC_HEAD\n", 12));
    CHECK(mem_eq(readback + 12, orig_bytes, (usize)big_len));
    CHECK(mem_eq(readback + 12 + big_len, "ATOMIC_TAIL\n", 12));

    /* Clearing fault and retrying save succeeds atomically */
    CHECK(doc_save_file(d, path, err, ERR_CAP));
    CHECK(d->dirty == 0);
    vf = mock_vfs_find(path);
    CHECK(vf != 0 && vf->len == expected_mod_len &&
          mem_eq(vf->data, readback, (usize)expected_mod_len));

    os_mem_free(readback);
    os_mem_free(orig_bytes);
    doc_free(d);
    os_mem_free(d);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
    fault_reset_hooks();
}

static void run_fault_tests(void) {
    test_fault_oom_sweep();
    test_fault_ndundo_truncation_and_bitflips();
    test_fault_mid_stream_atomic_save();
    fault_reset_hooks();
}
