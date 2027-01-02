#pragma once

/*
 * app/bench_gate_ram.h — Headless + Live Non-Headless X11 RAM Usage Sweep & Attribution Profiler.
 * Included by app/bench_gate.c. Monitors OS RSS / Private / Peak RSS / RssAnon / RssShmem
 * alongside exact per-subsystem accounting (Core, DocBuf, Edit, Undo, Fonts, FB, Table, Views, Unaccounted)
 * across realistic workloads + post-close leak/retention verification.
 */

#include <errno.h>
#include <poll.h>
#include <signal.h>

enum {
    BGR_MAX_ROWS        = 24,
    BGR_NAME_CAP        = 32,
    BGR_CTL_OUT_CAP     = 16384,
    BGR_PROC_BUF_CAP    = 8192,
    BGR_JSON_ITEMS      = 2000,
    BGR_OBJ_RINGS       = 50,
    BGR_OBJ_SEGS        = 50,
    BGR_DIFF_LINES      = 4000,
    BGR_SHEET_ROWS      = 400,
    BGR_MD_SECTIONS     = 90,
    BGR_LIVE_WAIT_MS    = 4000,
    BGR_LIVE_STEP_MS    = 50,
    BGR_CTL_TIMEOUT_MS  = 10000,
    BGR_SMAPS_MAX_ENTS  = 128,
    BGR_SMAPS_TOP_K     = 8,
};

typedef struct {
    char            name[BGR_NAME_CAP];
    NoteMemSnapshot snap;
    u64             proc_anon_bytes;
    u64             proc_file_bytes;
    u64             proc_shmem_bytes;
    u64             proc_hwm_bytes;
    f64             limit_priv_mb;
    b32             passed;
} RamSweepRow;

typedef struct {
    char path_5mb[256];
    char path_md[256];
    char path_csv[256];
    char path_json[256];
    char path_obj[256];
    char path_diff_a[256];
    char path_diff_b[256];
} RamFixtures;

static f64 bgr_mb(u64 bytes) {
    return (f64)bytes / (1024.0 * 1024.0);
}

static b32 bgr_write_fixtures(const char *file_dir, const char *path_5mb, RamFixtures *fx) {
    mem_zero(fx, sizeof(*fx));
    cstr_copy_cstr(fx->path_5mb, (isize)sizeof(fx->path_5mb), path_5mb);
    cstr_fmt(fx->path_md, (isize)sizeof(fx->path_md), "%s/ram_md.md", file_dir);
    cstr_fmt(fx->path_csv, (isize)sizeof(fx->path_csv), "%s/ram_sheet.csv", file_dir);
    cstr_fmt(fx->path_json, (isize)sizeof(fx->path_json), "%s/ram_data.json", file_dir);
    cstr_fmt(fx->path_obj, (isize)sizeof(fx->path_obj), "%s/ram_mesh.obj", file_dir);
    cstr_fmt(fx->path_diff_a, (isize)sizeof(fx->path_diff_a), "%s/ram_diff_a.txt", file_dir);
    cstr_fmt(fx->path_diff_b, (isize)sizeof(fx->path_diff_b), "%s/ram_diff_b.txt", file_dir);

    /* 1. Large Markdown document (~200 KB) */
    {
        FILE *fp = fopen(fx->path_md, "wb");
        if (!fp) return 0;
        fprintf(fp, "# NoteDesk RAM Profiling Document\n\n");
        for (i32 s = 0; s < BGR_MD_SECTIONS; ++s) {
            fprintf(fp, "## Section %d — Architecture & Benchmarks\n\n", s + 1);
            fprintf(fp, "Paragraph with **bold text**, *italic emphasis*, `inline_code_%d()`, "
                        "and a [reference link](https://example.com/sec/%d).\n\n", s, s);
            fprintf(fp, "| Metric | Baseline | Current | Status |\n"
                        "| --- | ---: | ---: | --- |\n"
                        "| Frame P50 | 1.20 ms | 0.45 ms | PASS |\n"
                        "| Memory RSS | 18.4 MB | 14.1 MB | PASS |\n\n");
            fprintf(fp, "```c\nstatic int compute_%d(int x) {\n    return (x * 31) ^ %d;\n}\n```\n\n", s, s);
        }
        fclose(fp);
    }

    /* 2. 400-row formula CSV */
    {
        FILE *fp = fopen(fx->path_csv, "wb");
        if (!fp) return 0;
        fprintf(fp, "Item,Qty,Price,Subtotal,Tax,Total,Note\n");
        for (i32 r = 2; r <= BGR_SHEET_ROWS + 1; ++r) {
            fprintf(fp, "Widget_%03d,%d,%.2f,=B%d*C%d,=D%d*0.08,=D%d+E%d,=IF(F%d>500,\"High\",\"Normal\")\n",
                    r - 1, (r % 25) + 1, 12.5 + (f64)(r % 40) * 1.25, r, r, r, r, r, r);
        }
        fprintf(fp, "SUMMARY,=SUM(B2:B%d),=AVERAGE(C2:C%d),=SUM(D2:D%d),=SUM(E2:E%d),=SUM(F2:F%d),Done\n",
                BGR_SHEET_ROWS + 1, BGR_SHEET_ROWS + 1, BGR_SHEET_ROWS + 1,
                BGR_SHEET_ROWS + 1, BGR_SHEET_ROWS + 1);
        fclose(fp);
    }

    /* 3. ~10,000-node nested JSON document */
    {
        FILE *fp = fopen(fx->path_json, "wb");
        if (!fp) return 0;
        fprintf(fp, "{\"meta\":{\"suite\":\"ram_sweep\",\"version\":1},\"items\":[\n");
        for (i32 i = 0; i < BGR_JSON_ITEMS; ++i) {
            fprintf(fp, "  {\"id\":%d,\"name\":\"item_%04d\",\"active\":%s,\"score\":%.2f,\"tags\":[\"a%d\",\"b%d\"]}%s\n",
                    i, i, (i & 1) ? "true" : "false", (f64)i * 0.37, i % 10, i % 7,
                    (i + 1 < BGR_JSON_ITEMS) ? "," : "");
        }
        fprintf(fp, "]}\n");
        fclose(fp);
    }

    /* 4. ~5,000-triangle 3D OBJ sphere mesh */
    {
        FILE *fp = fopen(fx->path_obj, "wb");
        if (!fp) return 0;
        fprintf(fp, "o RamSphere\n");
        for (i32 r = 0; r <= BGR_OBJ_RINGS; ++r) {
            f64 phi = 3.14159265358979 * (f64)r / (f64)BGR_OBJ_RINGS;
            f64 sp = 0.0;
            f64 cp = 0.0;
            /* Simple polynomial approx or angle table not needed; use deterministic torus/grid */
            (void)phi;
            (void)sp;
            (void)cp;
            f64 y = -1.0 + 2.0 * (f64)r / (f64)BGR_OBJ_RINGS;
            f64 rad = 0.25 + 0.75 * (1.0 - y * y);
            for (i32 s = 0; s < BGR_OBJ_SEGS; ++s) {
                f64 t = (f64)s / (f64)BGR_OBJ_SEGS;
                f64 x = rad * (t < 0.5 ? (1.0 - 4.0 * t) : (-3.0 + 4.0 * t));
                f64 z = rad * (t < 0.25 ? (4.0 * t) : (t < 0.75 ? (2.0 - 4.0 * t) : (-4.0 + 4.0 * t)));
                fprintf(fp, "v %.4f %.4f %.4f\n", x, y, z);
            }
        }
        for (i32 r = 0; r < BGR_OBJ_RINGS; ++r) {
            for (i32 s = 0; s < BGR_OBJ_SEGS; ++s) {
                i32 sn = (s + 1) % BGR_OBJ_SEGS;
                i32 v0 = r * BGR_OBJ_SEGS + s + 1;
                i32 v1 = r * BGR_OBJ_SEGS + sn + 1;
                i32 v2 = (r + 1) * BGR_OBJ_SEGS + sn + 1;
                i32 v3 = (r + 1) * BGR_OBJ_SEGS + s + 1;
                fprintf(fp, "f %d %d %d\nf %d %d %d\n", v0, v1, v2, v0, v2, v3);
            }
        }
        fclose(fp);
    }

    /* 5. 4,000-line Diff pair */
    {
        FILE *fa = fopen(fx->path_diff_a, "wb");
        FILE *fb = fopen(fx->path_diff_b, "wb");
        if (!fa || !fb) {
            if (fa) fclose(fa);
            if (fb) fclose(fb);
            return 0;
        }
        for (i32 i = 0; i < BGR_DIFF_LINES; ++i) {
            fprintf(fa, "line_%04d: static int value_%d = %d; /* shared context */\n", i, i, i * 3);
            if ((i % 20) == 7) {
                fprintf(fb, "line_%04d: static int value_%d = %d; /* MODIFIED in B */\n", i, i, i * 7 + 1);
            } else {
                fprintf(fb, "line_%04d: static int value_%d = %d; /* shared context */\n", i, i, i * 3);
            }
        }
        fclose(fa);
        fclose(fb);
    }
    return 1;
}

static void bgr_record_row(RamSweepRow *rows, i32 *io_n, const char *name,
                           const NoteApp *app, f64 limit_priv_mb) {
    if (*io_n >= BGR_MAX_ROWS) return;
    os_mem_trim();
    RamSweepRow *r = &rows[(*io_n)++];
    mem_zero(r, sizeof(*r));
    cstr_copy_cstr(r->name, (isize)sizeof(r->name), name);
    note_mem_snapshot(app, &r->snap);
    r->limit_priv_mb = limit_priv_mb;
    f64 priv_mb = bgr_mb(r->snap.os_has_split ? r->snap.os_private_bytes : r->snap.os_rss_bytes);
    r->passed = (limit_priv_mb <= 0.0 || priv_mb <= limit_priv_mb) ? 1 : 0;
}

static void bgr_render_step(NoteApp *app, SwCanvas *cv, f64 t) {
    OS_Input inp = bg_base_input(BG_WIN_W, BG_WIN_H);
    bg_render_present(app, &inp, cv, t);
}

static void bgr_close_all_to_empty_scratch(NoteApp *app, SwCanvas *cv, f64 t) {
    if (!app) return;
    note_app_close_popover(app, 0);
    while (app->tab_count > 0) {
        note_app_close_tab(app, app->tab_count - 1, 1);
    }
    (void)note_app_new_scratch_tab(app, 1);
    bgr_render_step(app, cv, t);
}

static void bgr_print_table(const char *title, const RamSweepRow *rows, i32 n, b32 has_proc_split) {
    printf("\n=== %s ===\n", title);
    printf("%-20s | %6s | %6s | %6s | %5s | %5s | %5s | %5s | %5s | %5s | %5s | %6s | %s\n",
           "scenario", "RSS MB", "PrivMB", "PeakMB", "Core", "DocB", "Edit", "Undo",
           "Fonts", "Table", "Views", "Other", "status");
    printf("---------------------+--------+--------+--------+-------+-------+-------+-------+-------+-------+-------+--------+-------\n");
    for (i32 i = 0; i < n; ++i) {
        const RamSweepRow *r = &rows[i];
        const NoteMemSnapshot *s = &r->snap;
        u64 doc_b = s->doc_orig_heap_bytes + s->doc_orig_mmap_bytes;
        printf("%-20s | %6.2f | %6.2f | %6.2f | %5.2f | %5.2f | %5.2f | %5.2f | %5.2f | %5.2f | %5.2f | %6.2f | %s\n",
               r->name,
               bgr_mb(s->os_rss_bytes),
               bgr_mb(s->os_has_split ? s->os_private_bytes : s->os_rss_bytes),
               bgr_mb(s->os_peak_rss_bytes),
               bgr_mb(s->core_bytes),
               bgr_mb(doc_b),
               bgr_mb(s->doc_edit_bytes),
               bgr_mb(s->undo_bytes),
               bgr_mb(s->font_atlas_bytes),
               bgr_mb(s->table_bytes),
               bgr_mb(s->views_bytes),
               bgr_mb(s->unaccounted_bytes),
               r->passed ? "PASS" : "FAIL");
    }
    if (has_proc_split && n > 0) {
        printf("\n  [Live /proc/<pid>/status Breakdown (MB)]\n");
        printf("  %-20s | %7s | %7s | %7s | %7s | %7s\n",
               "scenario", "RssAnon", "RssFile", "RssShm", "FB MB", "VmHWM");
        printf("  ---------------------+---------+---------+---------+---------+--------\n");
        for (i32 i = 0; i < n; ++i) {
            const RamSweepRow *r = &rows[i];
            printf("  %-20s | %7.2f | %7.2f | %7.2f | %7.2f | %7.2f\n",
                   r->name,
                   bgr_mb(r->proc_anon_bytes),
                   bgr_mb(r->proc_file_bytes),
                   bgr_mb(r->proc_shmem_bytes),
                   bgr_mb(r->snap.fb_bytes),
                   bgr_mb(r->proc_hwm_bytes));
        }
    }
}

static i32 bg_run_ram_sweep_headless(const RamFixtures *fx, RamSweepRow *rows, i32 *out_n) {
    i32 n = 0;
    i32 fails = 0;
    SwCanvas cv;
    NoteApp *app = bg_new_app(&cv, BG_WIN_W, BG_WIN_H);
    if (!app) return 1;
    f64 t = 1.0;

    /* 1. Idle startup */
    bgr_render_step(app, &cv, t);
    bgr_record_row(rows, &n, "idle_startup", app, 128.0);
    u64 idle_acct = rows[0].snap.accounted_bytes;

    /* 2. Open 5 MB C file */
    t += 1.0;
    (void)note_app_open_path_ex(app, fx->path_5mb, 0, 1);
    bgr_render_step(app, &cv, t);
    bgr_record_row(rows, &n, "open_5mb_c", app, 160.0);

    /* 3. 500 distinct edits (undo + piece-table growth) */
    NoteTab *tab = note_app_active_tab(app);
    for (i32 e = 0; tab && e < 500; ++e) {
        t += 2.0;
        note_undo_break_coalesce(&tab->doc);
        (void)doc_insert_text(&tab->doc, STR("/* edit */\n"), t, 0);
    }
    bgr_render_step(app, &cv, t);
    bgr_record_row(rows, &n, "edit_undo_500", app, 175.0);

    /* 4. Markdown WYSIWYG heavy */
    bgr_close_all_to_empty_scratch(app, &cv, t += 1.0);
    (void)note_app_open_path_ex(app, fx->path_md, 0, 1);
    tab = note_app_active_tab(app);
    if (tab) {
        tab->lang = SYN_LANG_MARKDOWN;
        tab->md_wysiwyg = 1;
    }
    bgr_render_step(app, &cv, t += 1.0);
    bgr_record_row(rows, &n, "md_wysiwyg_heavy", app, 160.0);

    /* 5. 400-row Spreadsheet with formulas */
    bgr_close_all_to_empty_scratch(app, &cv, t += 1.0);
    (void)note_app_open_path_ex(app, fx->path_csv, 0, 1);
    tab = note_app_active_tab(app);
    if (tab) tab->md_wysiwyg = 1;
    bgr_render_step(app, &cv, t += 1.0);
    bgr_record_row(rows, &n, "sheet_formulas_400", app, 160.0);

    /* 6. 10k-node JSON Tree */
    bgr_close_all_to_empty_scratch(app, &cv, t += 1.0);
    (void)note_app_open_path_ex(app, fx->path_json, 0, 1);
    tab = note_app_active_tab(app);
    if (tab) (void)note_tab_set_view(app, tab, VIEW_JSON_TREE);
    bgr_render_step(app, &cv, t += 1.0);
    bgr_record_row(rows, &n, "json_tree_10k", app, 175.0);

    /* 7. 5k-triangle 3D OBJ Preview (Direct-to-Backbuffer) + Back-to-Code check */
    bgr_close_all_to_empty_scratch(app, &cv, t += 1.0);
    (void)note_app_open_path_ex(app, fx->path_obj, 0, 1);
    tab = note_app_active_tab(app);
    if (tab) (void)note_tab_set_view(app, tab, VIEW_VISUAL_PREVIEW);
    bgr_render_step(app, &cv, t += 1.0);
    bgr_record_row(rows, &n, "vis_3d_obj_5k", app, 175.0);
    if (tab) (void)note_tab_set_view(app, tab, VIEW_RAW);
    bgr_render_step(app, &cv, t += 1.0);
    bgr_record_row(rows, &n, "vis_3d_to_code", app, 175.0);

    /* 8. 4k-line Side-by-Side Diff */
    bgr_close_all_to_empty_scratch(app, &cv, t += 1.0);
    (void)note_diff_open_files(app, fx->path_diff_a, fx->path_diff_b);
    bgr_render_step(app, &cv, t += 1.0);
    bgr_record_row(rows, &n, "diff_4k_lines", app, 175.0);

    /* 9. Multi-tab mixed workload (6 diverse tabs simultaneously) */
    bgr_close_all_to_empty_scratch(app, &cv, t += 1.0);
    (void)note_app_open_path_ex(app, fx->path_5mb, 0, 1);
    (void)note_app_open_path_ex(app, fx->path_md, 0, 0);
    (void)note_app_open_path_ex(app, fx->path_csv, 0, 0);
    (void)note_app_open_path_ex(app, fx->path_json, 0, 0);
    (void)note_app_open_path_ex(app, fx->path_obj, 0, 0);
    (void)note_help_open_uri(app, STR("help://index"), 1);
    bgr_render_step(app, &cv, t += 1.0);
    bgr_record_row(rows, &n, "multi_tab_6_mixed", app, 200.0);

    /* 10. Tab open/close churn stress (24 diverse tabs opened & closed) */
    const char *churn_paths[6] = {
        fx->path_5mb, fx->path_md, fx->path_csv, fx->path_json, fx->path_obj, fx->path_diff_a
    };
    for (i32 ci = 0; ci < 24; ++ci) {
        (void)note_app_open_path_ex(app, churn_paths[ci % 6], 0, 0);
        if ((ci & 3) == 3) {
            bgr_render_step(app, &cv, t += 0.5);
            bgr_close_all_to_empty_scratch(app, &cv, t += 0.5);
        }
    }
    bgr_record_row(rows, &n, "tab_churn_24", app, 160.0);

    /* 11. Output Console 4k ANSI lines stress */
    {
        char *abuf = (char *)os_mem_alloc(256 * 1024);
        if (abuf) {
            StrBuf ab = sb_from_buf(abuf, 256 * 1024);
            for (i32 li = 0; li < 4000; ++li) {
                sb_fmt(&ab, "\x1b[32m[INFO]\x1b[0m \x1b[1;33mstep_%04d\x1b[0m: processed %d bytes\n", li, li * 64);
            }
            note_console_record_run(app, STR("stress_log"), STR("."), str_make(ab.buf, ab.len),
                                    0, 0, 42, 0, 1, t += 1.0);
            os_mem_free(abuf);
        }
        bgr_render_step(app, &cv, t += 1.0);
        bgr_record_row(rows, &n, "console_4k_ansi", app, 160.0);
        note_console_free(app);
    }

    /* 12. Post-close retention & leak check */
    bgr_close_all_to_empty_scratch(app, &cv, t += 1.0);
    bgr_record_row(rows, &n, "after_close_all", app, 150.0);
    RamSweepRow *end_r = &rows[n - 1];
    b32 leak_ok = (end_r->snap.doc_orig_heap_bytes == 0 &&
                   end_r->snap.table_bytes == 0 &&
                   end_r->snap.views_bytes <= (u64)KB(32) &&
                   end_r->snap.undo_bytes <= (u64)KB(64) &&
                   end_r->snap.accounted_bytes <= idle_acct + (u64)MB(4)) ? 1 : 0;
    if (!leak_ok) end_r->passed = 0;

    for (i32 i = 0; i < n; ++i) {
        if (!rows[i].passed) fails++;
    }
    bgr_print_table("Layer C: Headless RAM Usage Sweep (1920x1080)", rows, n, 0);
    printf("  [Retention Gate] doc_orig=%.2f MB  undo=%.2f KB  table=%.2f KB  views=%.2f KB  "
           "acct_delta=%+.2f MB  %s\n",
           bgr_mb(end_r->snap.doc_orig_heap_bytes),
           (f64)end_r->snap.undo_bytes / 1024.0,
           (f64)end_r->snap.table_bytes / 1024.0,
           (f64)end_r->snap.views_bytes / 1024.0,
           (f64)((i64)end_r->snap.accounted_bytes - (i64)idle_acct) / (1024.0 * 1024.0),
           leak_ok ? "PASS" : "FAIL");

    bg_free_app(app);
    *out_n = n;
    return fails;
}

/* ---- Live Non-Headless X11 RAM Sweep (Drives Real ./bin/notedesk via --ctl) ---- */

static void bgr_sleep_ms(i32 ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    nanosleep(&ts, 0);
}

static b32 bgr_read_proc_status_kb(pid_t pid, const char *key, u64 *out_bytes) {
    char path[64];
    cstr_fmt(path, (isize)sizeof(path), "/proc/%d/status", (i32)pid);
    FILE *fp = fopen(path, "rb");
    if (!fp) return 0;
    char line[256];
    isize klen = cstr_len(key);
    b32 found = 0;
    while (fgets(line, (int)sizeof(line), fp)) {
        if (str_starts_with(str_from_cstr(line), str_make(key, klen))) {
            Str rem = str_trim(str_from_cstr(line + klen));
            Cut c = str_cut(rem, ' ');
            i64 kb = 0;
            if (str_parse_i64(str_trim(c.head), &kb) && kb >= 0) {
                *out_bytes = (u64)kb * 1024ull;
                found = 1;
            }
            break;
        }
    }
    fclose(fp);
    return found;
}

typedef struct {
    char name[96];
    u64  rss_kb;
    u64  priv_kb;
} BgrSmapEnt;

static void bgr_dump_smaps_top(pid_t pid) {
    char path[64];
    cstr_fmt(path, (isize)sizeof(path), "/proc/%d/smaps", (i32)pid);
    FILE *fp = fopen(path, "rb");
    if (!fp) return;
    BgrSmapEnt *ents = (BgrSmapEnt *)os_mem_calloc(BGR_SMAPS_MAX_ENTS, sizeof(BgrSmapEnt));
    if (!ents) {
        fclose(fp);
        return;
    }
    i32 n = 0, cur_i = IDX_NONE;
    char line[384];
    while (fgets(line, (int)sizeof(line), fp)) {
        if ((line[0] >= '0' && line[0] <= '9') || (line[0] >= 'a' && line[0] <= 'f')) {
            const char *p = line;
            i32 sp = 0;
            while (*p && sp < 5) {
                while (*p && *p != ' ' && *p != '\t') p++;
                while (*p == ' ' || *p == '\t') p++;
                sp++;
            }
            const char *lbl = (*p && *p != '\n') ? p : "[anon]";
            char clean[96];
            isize ci = 0;
            while (lbl[ci] && lbl[ci] != '\n' && ci < (isize)sizeof(clean) - 1) {
                clean[ci] = lbl[ci];
                ci++;
            }
            clean[ci] = 0;
            const char *sl = cstr_find_last_char(clean, '/');
            if (sl && sl[1]) cstr_copy_cstr(clean, (isize)sizeof(clean), sl + 1);
            cur_i = IDX_NONE;
            for (i32 i = 0; i < n; ++i) {
                if (cstr_eq(ents[i].name, clean)) {
                    cur_i = i;
                    break;
                }
            }
            if (cur_i < 0 && n < BGR_SMAPS_MAX_ENTS) {
                cur_i = n++;
                cstr_copy_cstr(ents[cur_i].name, (isize)sizeof(ents[cur_i].name), clean);
            }
        } else if (cur_i >= 0) {
            i64 kb = 0;
            if (str_starts_with(str_from_cstr(line), STR("Rss:"))) {
                Cut c = str_cut(str_trim(str_from_cstr(line + 4)), ' ');
                if (str_parse_i64(str_trim(c.head), &kb) && kb > 0) ents[cur_i].rss_kb += (u64)kb;
            } else if (str_starts_with(str_from_cstr(line), STR("Private_Dirty:")) ||
                       str_starts_with(str_from_cstr(line), STR("Private_Clean:"))) {
                Cut c = str_cut(str_trim(str_from_cstr(line + 14)), ' ');
                if (str_parse_i64(str_trim(c.head), &kb) && kb > 0) ents[cur_i].priv_kb += (u64)kb;
            }
        }
    }
    fclose(fp);
    for (i32 i = 0; i < n; ++i) {
        for (i32 j = i + 1; j < n; ++j) {
            if (ents[j].rss_kb > ents[i].rss_kb) {
                BgrSmapEnt tmp = ents[i];
                ents[i] = ents[j];
                ents[j] = tmp;
            }
        }
    }
    printf("  [Live /proc/%d/smaps Top %d Mappings (MB)]\n", (i32)pid, BGR_SMAPS_TOP_K);
    for (i32 i = 0; i < n && i < BGR_SMAPS_TOP_K; ++i) {
        if (ents[i].rss_kb < 32) break;
        printf("    %-32s RSS=%6.2f MB  Priv=%6.2f MB\n",
               ents[i].name, (f64)ents[i].rss_kb / 1024.0, (f64)ents[i].priv_kb / 1024.0);
    }
    os_mem_free(ents);
}

static b32 bgr_ctl_exec(const char *sock, const char *cmd_str, char *out_buf, isize out_cap) {
    if (out_buf && out_cap > 0) out_buf[0] = 0;
    int pfd[2];
    if (pipe(pfd) != 0) return 0;
    pid_t pid = fork();
    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        dup2(pfd[1], STDERR_FILENO);
        close(pfd[1]);
        char ctl_arg[320];
        cstr_fmt(ctl_arg, (isize)sizeof(ctl_arg), "--ctl=%s", sock);
        char *argv_c[4] = { "./bin/notedesk", ctl_arg, (char *)cmd_str, 0 };
        execv("./bin/notedesk", argv_c);
        _exit(127);
    }
    close(pfd[1]);
    if (pid < 0) {
        close(pfd[0]);
        return 0;
    }
    isize tot = 0;
    b32 timed_out = 0;
    while (out_buf && tot + 1 < out_cap) {
        struct pollfd p;
        p.fd = pfd[0];
        p.events = POLLIN | POLLHUP | POLLERR;
        p.revents = 0;
        int pr = poll(&p, 1, BGR_CTL_TIMEOUT_MS);
        if (pr <= 0) {
            if (pr < 0 && errno == EINTR) continue;
            timed_out = 1;
            break;
        }
        isize n = (isize)read(pfd[0], out_buf + tot, (usize)(out_cap - 1 - tot));
        if (n <= 0) break;
        tot += n;
    }
    if (out_buf && out_cap > 0) out_buf[tot] = 0;
    close(pfd[0]);
    if (timed_out) {
        kill(pid, SIGKILL);
    }
    int st = 0;
    (void)waitpid(pid, &st, 0);
    return (!timed_out && WIFEXITED(st) && WEXITSTATUS(st) == 0) ? 1 : 0;
}

static u64 bgr_parse_kv_u64(Str text, const char *key) {
    isize klen = cstr_len(key);
    Str rem = text;
    while (rem.len > 0) {
        Cut ln = str_cut(rem, '\n');
        rem = ln.ok ? ln.tail : STR_EMPTY;
        Str line = str_trim(ln.head);
        if (line.len > klen + 1 && str_starts_with(line, str_make(key, klen)) && line.data[klen] == '=') {
            i64 v = 0;
            if (str_parse_i64(str_slice(line, klen + 1, line.len), &v) && v >= 0) return (u64)v;
        }
    }
    return 0;
}

static b32 bgr_live_sample(const char *sock, pid_t child_pid, const char *name,
                           RamSweepRow *rows, i32 *io_n, f64 limit_priv_mb) {
    if (*io_n >= BGR_MAX_ROWS) return 0;
    char *resp = (char *)os_mem_alloc(BGR_CTL_OUT_CAP);
    if (!resp) return 0;
    (void)bgr_ctl_exec(sock, "MEM_TRIM", resp, BGR_CTL_OUT_CAP);
    bgr_sleep_ms(BGR_LIVE_STEP_MS);
    b32 ok = bgr_ctl_exec(sock, "GET_MEM", resp, BGR_CTL_OUT_CAP);
    if (!ok) {
        os_mem_free(resp);
        return 0;
    }
    RamSweepRow *r = &rows[(*io_n)++];
    mem_zero(r, sizeof(*r));
    cstr_copy_cstr(r->name, (isize)sizeof(r->name), name);
    Str txt = str_from_cstr(resp);
    r->snap.os_rss_bytes = bgr_parse_kv_u64(txt, "rss_bytes");
    r->snap.os_private_bytes = bgr_parse_kv_u64(txt, "private_bytes");
    r->snap.os_shared_bytes = bgr_parse_kv_u64(txt, "shared_bytes");
    r->snap.os_peak_rss_bytes = bgr_parse_kv_u64(txt, "peak_rss_bytes");
    r->snap.os_has_split = (r->snap.os_private_bytes > 0) ? 1 : 0;
    r->snap.fb_bytes = bgr_parse_kv_u64(txt, "fb_bytes");
    r->snap.font_atlas_bytes = bgr_parse_kv_u64(txt, "font_bytes");
    r->snap.font_atlas_used_bytes = bgr_parse_kv_u64(txt, "font_used_bytes");
    r->snap.font_atlas_buckets = (i32)bgr_parse_kv_u64(txt, "font_buckets");
    r->snap.core_bytes = bgr_parse_kv_u64(txt, "core_bytes");
    r->snap.doc_orig_heap_bytes = bgr_parse_kv_u64(txt, "doc_orig_heap_bytes");
    r->snap.doc_orig_mmap_bytes = bgr_parse_kv_u64(txt, "doc_orig_mmap_bytes");
    r->snap.doc_edit_bytes = bgr_parse_kv_u64(txt, "doc_edit_bytes");
    r->snap.undo_bytes = bgr_parse_kv_u64(txt, "undo_bytes");
    r->snap.table_bytes = bgr_parse_kv_u64(txt, "table_bytes");
    r->snap.views_bytes = bgr_parse_kv_u64(txt, "views_bytes");
    r->snap.accounted_bytes = bgr_parse_kv_u64(txt, "accounted_bytes");
    r->snap.unaccounted_bytes = bgr_parse_kv_u64(txt, "unaccounted_bytes");
    r->snap.tab_count = (i32)bgr_parse_kv_u64(txt, "tabs");
    r->snap.total_doc_bytes = (i64)bgr_parse_kv_u64(txt, "total_doc_bytes");
    (void)bgr_read_proc_status_kb(child_pid, "RssAnon:", &r->proc_anon_bytes);
    (void)bgr_read_proc_status_kb(child_pid, "RssFile:", &r->proc_file_bytes);
    (void)bgr_read_proc_status_kb(child_pid, "RssShmem:", &r->proc_shmem_bytes);
    (void)bgr_read_proc_status_kb(child_pid, "VmHWM:", &r->proc_hwm_bytes);
    r->limit_priv_mb = limit_priv_mb;
    f64 priv_mb = bgr_mb(r->snap.os_has_split ? r->snap.os_private_bytes : r->snap.os_rss_bytes);
    r->passed = (limit_priv_mb <= 0.0 || priv_mb <= limit_priv_mb) ? 1 : 0;
    os_mem_free(resp);
    return 1;
}

static void bgr_live_cmd(const char *sock, const char *cmd_str) {
    char tmp[1024];
    (void)bgr_ctl_exec(sock, cmd_str, tmp, (isize)sizeof(tmp));
    bgr_sleep_ms(BGR_LIVE_STEP_MS);
}

static void bgr_live_reset_to_scratch(const char *sock) {
    char tmp[2048];
    bgr_live_cmd(sock, "NEW");
    if (!bgr_ctl_exec(sock, "TABS", tmp, (isize)sizeof(tmp))) return;
    Str txt = str_from_cstr(tmp);
    isize p = str_find(txt, STR("OK TABS count="));
    if (p < 0) return;
    Str rem = str_slice(txt, p + 14, txt.len);
    Cut ln = str_cut(rem, '\n');
    i64 cnt = 1;
    if (!str_parse_i64(str_trim(ln.head), &cnt) || cnt <= 1) return;
    for (i64 i = 0; i < cnt - 1; ++i) {
        (void)bgr_ctl_exec(sock, "CLOSE 0", tmp, (isize)sizeof(tmp));
    }
    bgr_sleep_ms(BGR_LIVE_STEP_MS);
}

static i32 bg_run_ram_sweep_live(const char *tmp_root, const RamFixtures *fx,
                                 RamSweepRow *rows, i32 *out_n) {
    *out_n = 0;
    const char *disp = getenv("DISPLAY");
    if (!disp || !disp[0]) {
        printf("\n[LIVE-RAM] DISPLAY is unset; skipping live non-headless X11 RAM sweep.\n");
        return 0;
    }
    if (access("./bin/notedesk", X_OK) != 0) {
        printf("\n[LIVE-RAM] ./bin/notedesk not found; build release first (./nob).\n");
        return 1;
    }

    char sock[256];
    char ipc_arg[300];
    cstr_fmt(sock, (isize)sizeof(sock), "%s/live_ram.sock", tmp_root);
    cstr_fmt(ipc_arg, (isize)sizeof(ipc_arg), "--agent-ipc=%s", sock);
    (void)unlink(sock);

    pid_t child = fork();
    if (child == 0) {
        char *argv_g[5] = { "./bin/notedesk", "--defaults", "--size=1280x720", ipc_arg, 0 };
        execv("./bin/notedesk", argv_g);
        _exit(127);
    }
    if (child < 0) return 1;

    char probe[512];
    b32 ready = 0;
    for (i32 w = 0; w < BGR_LIVE_WAIT_MS; w += 50) {
        if (bgr_ctl_exec(sock, "GET_STATE", probe, (isize)sizeof(probe))) {
            ready = 1;
            break;
        }
        bgr_sleep_ms(50);
    }
    if (!ready) {
        printf("[LIVE-RAM] FAIL: timed out waiting for live GUI IPC socket %s\n", sock);
        kill(child, SIGTERM);
        (void)waitpid(child, 0, 0);
        return 1;
    }

    i32 n = 0;
    i32 fails = 0;
    char cmd[640];

    /* 1. Fresh live X11 GUI idle */
    bgr_sleep_ms(120);
    if (!bgr_live_sample(sock, child, "live_idle", rows, &n, 96.0)) fails++;
    u64 idle_acct = (n > 0) ? rows[0].snap.accounted_bytes : 0;

    /* 2. Open 5 MB C file + scroll */
    cstr_fmt(cmd, (isize)sizeof(cmd), "OPEN \"%s\"", fx->path_5mb);
    bgr_live_cmd(sock, cmd);
    bgr_live_cmd(sock, "GOTO 5000");
    if (!bgr_live_sample(sock, child, "live_open_5mb_c", rows, &n, 128.0)) fails++;

    /* 3. 120 live edits (batched via newline to grow real undo + piece table) */
    for (i32 k = 0; k < 20; ++k) {
        bgr_live_cmd(sock, "INSERT \"/* live edit 1 */\\n\"\nINSERT \"/* live edit 2 */\\n\"\n"
                           "INSERT \"/* live edit 3 */\\n\"\nINSERT \"/* live edit 4 */\\n\"\n"
                           "INSERT \"/* live edit 5 */\\n\"\nINSERT \"/* live edit 6 */\\n\"");
    }
    if (!bgr_live_sample(sock, child, "live_edit_120", rows, &n, 140.0)) fails++;

    /* 4. Markdown WYSIWYG */
    bgr_live_reset_to_scratch(sock);
    cstr_fmt(cmd, (isize)sizeof(cmd), "OPEN \"%s\"", fx->path_md);
    bgr_live_cmd(sock, cmd);
    bgr_live_cmd(sock, "SET md_wysiwyg 1");
    if (!bgr_live_sample(sock, child, "live_md_wysiwyg", rows, &n, 140.0)) fails++;

    /* 5. 400-row Formula Spreadsheet */
    bgr_live_reset_to_scratch(sock);
    cstr_fmt(cmd, (isize)sizeof(cmd), "OPEN \"%s\"", fx->path_csv);
    bgr_live_cmd(sock, cmd);
    bgr_live_cmd(sock, "SET md_wysiwyg 1");
    if (!bgr_live_sample(sock, child, "live_sheet_400", rows, &n, 140.0)) fails++;

    /* 6. 10k-node JSON Tree */
    bgr_live_reset_to_scratch(sock);
    cstr_fmt(cmd, (isize)sizeof(cmd), "OPEN \"%s\"", fx->path_json);
    bgr_live_cmd(sock, cmd);
    bgr_live_cmd(sock, "CMD \"Toggle JSON Tree View\"");
    if (!bgr_live_sample(sock, child, "live_json_10k", rows, &n, 150.0)) fails++;

    /* 7. 5k-triangle 3D OBJ Preview (Direct-to-Backbuffer) + Back-to-Code */
    bgr_live_reset_to_scratch(sock);
    cstr_fmt(cmd, (isize)sizeof(cmd), "OPEN \"%s\"", fx->path_obj);
    bgr_live_cmd(sock, cmd);
    bgr_sleep_ms(100);
    if (!bgr_live_sample(sock, child, "live_3d_obj_5k", rows, &n, 160.0)) fails++;
    bgr_live_cmd(sock, "CMD \"Visual / 3D Preview\"");
    if (!bgr_live_sample(sock, child, "live_3d_to_code", rows, &n, 160.0)) fails++;

    /* 8. 4k-line Side-by-Side Diff */
    bgr_live_reset_to_scratch(sock);
    cstr_fmt(cmd, (isize)sizeof(cmd), "DIFF_OPEN \"%s\" \"%s\"", fx->path_diff_a, fx->path_diff_b);
    bgr_live_cmd(sock, cmd);
    if (!bgr_live_sample(sock, child, "live_diff_4k", rows, &n, 160.0)) fails++;

    /* 9. Built-in Help Docs + Settings + Theme Studio Popovers */
    bgr_live_reset_to_scratch(sock);
    bgr_live_cmd(sock, "CMD \"Documentation\xE2\x80\xA6\"");
    bgr_live_cmd(sock, "CMD \"Open Settings\"");
    if (!bgr_live_sample(sock, child, "live_help_settings", rows, &n, 160.0)) fails++;
    bgr_live_cmd(sock, "CMD \"Theme Studio\xE2\x80\xA6\"");
    bgr_live_cmd(sock, "INPUT_MOVE 520 260");
    if (!bgr_live_sample(sock, child, "live_theme_studio", rows, &n, 160.0)) fails++;
    bgr_live_cmd(sock, "INPUT_KEY ESCAPE");

    /* 10. Live 16-tab open/close churn stress */
    const char *lpaths[4] = { fx->path_md, fx->path_csv, fx->path_json, fx->path_obj };
    for (i32 ci = 0; ci < 16; ++ci) {
        cstr_fmt(cmd, (isize)sizeof(cmd), "OPEN_NEW \"%s\"", lpaths[ci & 3]);
        bgr_live_cmd(sock, cmd);
        if ((ci & 3) == 3) bgr_live_reset_to_scratch(sock);
    }
    if (!bgr_live_sample(sock, child, "live_tab_churn_16", rows, &n, 140.0)) fails++;

    /* 11. Close all tabs back to 1 empty scratch + MEM_TRIM + /proc/smaps dump */
    bgr_live_reset_to_scratch(sock);
    if (!bgr_live_sample(sock, child, "live_after_close", rows, &n, 128.0)) fails++;
    if (n > 0) {
        RamSweepRow *end_r = &rows[n - 1];
        b32 live_leak_ok = (end_r->snap.doc_orig_heap_bytes == 0 &&
                            end_r->snap.table_bytes == 0 &&
                            end_r->snap.views_bytes <= (u64)KB(32) &&
                            end_r->snap.accounted_bytes <= idle_acct + (u64)MB(4)) ? 1 : 0;
        if (!live_leak_ok) end_r->passed = 0;
    }
    bgr_dump_smaps_top(child);

    /* Graceful quit */
    bgr_live_cmd(sock, "QUIT");
    b32 exited = 0;
    for (i32 w = 0; w < 2000; w += 50) {
        if (waitpid(child, 0, WNOHANG) > 0) {
            exited = 1;
            break;
        }
        bgr_sleep_ms(50);
    }
    if (!exited) {
        kill(child, SIGTERM);
        (void)waitpid(child, 0, 0);
    }
    (void)unlink(sock);

    for (i32 i = 0; i < n; ++i) {
        if (!rows[i].passed) fails++;
    }
    bgr_print_table("Layer D: Live Non-Headless X11 RAM Sweep (./bin/notedesk 1280x720)", rows, n, 1);
    if (n > 0) {
        const RamSweepRow *last = &rows[n - 1];
        const RamSweepRow *peak_r = &rows[0];
        for (i32 i = 1; i < n; ++i) {
            if (rows[i].snap.os_private_bytes > peak_r->snap.os_private_bytes) peak_r = &rows[i];
        }
        printf("  [Live Summary] peak_scenario=%s (RSS=%.2f MB, Priv=%.2f MB, HWM=%.2f MB) | "
               "post_close_acct_delta=%+.2f MB (doc_orig=%.2f MB, views=%.2f KB)\n",
               peak_r->name,
               bgr_mb(peak_r->snap.os_rss_bytes),
               bgr_mb(peak_r->snap.os_private_bytes),
               bgr_mb(last->snap.os_peak_rss_bytes),
               (f64)((i64)last->snap.accounted_bytes - (i64)idle_acct) / (1024.0 * 1024.0),
               bgr_mb(last->snap.doc_orig_heap_bytes),
               (f64)last->snap.views_bytes / 1024.0);
    }
    *out_n = n;
    return fails;
}

static b32 bgr_save_baseline(const char *path, const RamSweepRow *h_rows, i32 h_n,
                             const RamSweepRow *l_rows, i32 l_n) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return 0;
    fprintf(fp, "# NoteDesk RAM sweep baseline (MB)\n");
    for (i32 i = 0; i < h_n; ++i) {
        const RamSweepRow *r = &h_rows[i];
        fprintf(fp, "%s rss=%.3f priv=%.3f peak=%.3f acct=%.3f\n",
                r->name, bgr_mb(r->snap.os_rss_bytes), bgr_mb(r->snap.os_private_bytes),
                bgr_mb(r->snap.os_peak_rss_bytes), bgr_mb(r->snap.accounted_bytes));
    }
    for (i32 i = 0; i < l_n; ++i) {
        const RamSweepRow *r = &l_rows[i];
        fprintf(fp, "%s rss=%.3f priv=%.3f peak=%.3f acct=%.3f\n",
                r->name, bgr_mb(r->snap.os_rss_bytes), bgr_mb(r->snap.os_private_bytes),
                bgr_mb(r->snap.os_peak_rss_bytes), bgr_mb(r->snap.accounted_bytes));
    }
    fclose(fp);
    printf("[RAM] Saved RAM baseline to %s\n", path);
    return 1;
}

static i32 bgr_compare_baseline(const char *path, const RamSweepRow *h_rows, i32 h_n,
                                const RamSweepRow *l_rows, i32 l_n) {
    u8 *data = 0;
    isize len = 0;
    if (!os_fs_read_file(path, 65536, &data, &len) || !data) {
        fprintf(stderr, "ERR could not read RAM baseline '%s'\n", path);
        return 1;
    }
    printf("\n=== RAM Comparison vs %s ===\n", path);
    i32 regressions = 0;
    Str rem = str_make(data, len);
    while (rem.len > 0) {
        Cut ln = str_cut(rem, '\n');
        rem = ln.ok ? ln.tail : STR_EMPTY;
        Str line = str_trim(ln.head);
        if (line.len == 0 || line.data[0] == '#') continue;
        Cut c0 = str_cut(line, ' ');
        if (!c0.ok) continue;
        Str name = c0.head;
        isize ppos = str_find(c0.tail, STR("priv="));
        if (ppos < 0) continue;
        Cut pv = str_cut(str_slice(c0.tail, ppos + 5, c0.tail.len), ' ');
        f64 base_priv = 0.0;
        if (!str_parse_f64(pv.head, &base_priv) || base_priv <= 0.0) continue;
        const RamSweepRow *match = 0;
        for (i32 i = 0; i < h_n && !match; ++i) {
            if (str_eq(name, str_from_cstr(h_rows[i].name))) match = &h_rows[i];
        }
        for (i32 i = 0; i < l_n && !match; ++i) {
            if (str_eq(name, str_from_cstr(l_rows[i].name))) match = &l_rows[i];
        }
        if (!match) continue;
        f64 cur_priv = bgr_mb(match->snap.os_has_split ? match->snap.os_private_bytes : match->snap.os_rss_bytes);
        f64 delta = cur_priv - base_priv;
        b32 reg = (delta > 8.0 && cur_priv > base_priv * 1.25) ? 1 : 0;
        printf("  %-20s base=%.2f MB  cur=%.2f MB  delta=%+.2f MB  %s\n",
               match->name, base_priv, cur_priv, delta, reg ? "REGRESSION" : "OK");
        if (reg) regressions++;
    }
    os_mem_free(data);
    return regressions;
}

typedef struct {
    const char *save_path;
    const char *cmp_path;
    const char *save_ram;
    const char *cmp_ram;
    b32         run_live;
    b32         run_ram;
    b32         ram_only;
    b32         show_help;
} BenchCliArgs;

static b32 bgr_parse_cli(int argc, char **argv, BenchCliArgs *o) {
    mem_zero(o, sizeof(*o));
    for (i32 i = 1; i < argc; ++i) {
        if (cstr_eq(argv[i], "-h") || cstr_eq(argv[i], "--help")) {
            o->show_help = 1;
            return 1;
        } else if (cstr_eq(argv[i], "--save-baseline") && i + 1 < argc) {
            o->save_path = argv[++i];
        } else if (cstr_eq(argv[i], "--compare") && i + 1 < argc) {
            o->cmp_path = argv[++i];
        } else if (cstr_eq(argv[i], "--save-ram") && i + 1 < argc) {
            o->save_ram = argv[++i];
            o->run_ram = 1;
        } else if (cstr_eq(argv[i], "--compare-ram") && i + 1 < argc) {
            o->cmp_ram = argv[++i];
            o->run_ram = 1;
        } else if (cstr_eq(argv[i], "--live")) {
            o->run_live = 1;
        } else if (cstr_eq(argv[i], "--ram")) {
            o->run_ram = 1;
        } else if (cstr_eq(argv[i], "--ram-only")) {
            o->run_ram = 1;
            o->ram_only = 1;
        } else {
            fprintf(stderr, "ERR unknown option '%s'\n", argv[i]);
            return 0;
        }
    }
    return 1;
}

static i32 bg_run_ram_sweeps(const char *tmp_root, const char *file_dir, const char *path_5mb,
                             b32 run_live, const char *save_ram, const char *cmp_ram) {
    RamFixtures fx;
    if (!bgr_write_fixtures(file_dir, path_5mb, &fx)) {
        fprintf(stderr, "ERR failed to create RAM sweep fixtures\n");
        return 1;
    }
    RamSweepRow h_rows[BGR_MAX_ROWS];
    RamSweepRow l_rows[BGR_MAX_ROWS];
    i32 h_n = 0;
    i32 l_n = 0;
    i32 fails = bg_run_ram_sweep_headless(&fx, h_rows, &h_n);
    if (run_live) fails += bg_run_ram_sweep_live(tmp_root, &fx, l_rows, &l_n);
    if (save_ram && !bgr_save_baseline(save_ram, h_rows, h_n, l_rows, l_n)) fails++;
    if (cmp_ram) fails += bgr_compare_baseline(cmp_ram, h_rows, h_n, l_rows, l_n);
    return fails;
}
