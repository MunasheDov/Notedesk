#pragma once

/*
 * app/test_mocks.h — In-Memory VFS, Deterministic Font Metrics & OS Stubs for app/test_core.c.
 * Zero libc/POSIX headers so bin/test_core compiles on Linux ASan/UBSan and CRT-free Win64.
 */

static Arena g_test_scratch[BASE_SCRATCH_COUNT];
Arena *os_scratch_pool(void) { return g_test_scratch; }
void os_scratch_release(void) {
    for (isize i = 0; i < BASE_SCRATCH_COUNT; ++i) arena_destroy(&g_test_scratch[i]);
}

/* ---- Clocks & Environment ---- */

static f64 g_mock_now_sec             = 100.0;
static i64 g_mock_unix_time           = 1767000000;
static b32 g_mock_open_with_registered = 0;
f64  os_now_sec(void) { return g_mock_now_sec; }
i64  os_unix_time_sec(void) { return g_mock_unix_time; }
i32  os_utc_offset_sec(void) { return 0; }
static f32 g_mock_os_scroll_mult        = 1.0f;
f32  os_detect_dpi_scale(void) { return 1.0f; }
f32  os_detect_scroll_multiplier(void) { return g_mock_os_scroll_mult; }
b32  os_self_replace_and_restart(const char *staged_path) { return 1; }
b32  os_get_exe_path(char *out, isize cap) {
    if (!out || cap <= 1) return 0;
    cstr_copy_cstr(out, cap, "/mock/bin/notedesk");
    return 1;
}
b32  os_register_open_with(const char *a, const char *e, const char *const *x, isize xc, const u8 *i, isize il) {
    (void)a;
    (void)e;
    (void)x;
    (void)xc;
    (void)i;
    (void)il;
    g_mock_open_with_registered = 1;
    return 1;
}
b32  os_register_default_apps(const char *a, const char *e, const char *const *x, isize xc, b32 cm, const u8 *i, isize il) {
    (void)cm;
    return os_register_open_with(a, e, x, xc, i, il);
}
void os_open_default_apps_ui(void) {}
void os_sync_shell_icons(const char *a, b32 f) {
    (void)a;
    (void)f;
}
enum { MOCK_TB_MAX = 16, MOCK_TB_STR_CAP = 128 };
static i32  g_mock_tb_calls = 0;
static i32  g_mock_tb_count = 0;
static char g_mock_tb_labels[MOCK_TB_MAX][MOCK_TB_STR_CAP];
static char g_mock_tb_args[MOCK_TB_MAX][MOCK_TB_STR_CAP];
b32 os_set_taskbar_actions(const char *a, const char *e, const char *c, const OS_TaskbarAction *act, isize n) {
    (void)a;
    (void)e;
    (void)c;
    g_mock_tb_calls++;
    g_mock_tb_count = (act && n > 0) ? (i32)isize_min(n, (isize)MOCK_TB_MAX) : 0;
    for (i32 i = 0; i < g_mock_tb_count; ++i) {
        cstr_copy_cstr(g_mock_tb_labels[i], MOCK_TB_STR_CAP, act[i].label ? act[i].label : "");
        cstr_copy_cstr(g_mock_tb_args[i], MOCK_TB_STR_CAP, act[i].args ? act[i].args : "");
    }
    return 1;
}
b32  os_print_document(const char *title, const char *file_path, const char *pdf_path) {
    (void)title;
    (void)file_path;
    (void)pdf_path;
    return 1;
}
void os_attach_parent_console(void) {}
static u32 g_mock_alive_pid = 0u;
u32  os_get_pid(void) { return 4242u; }
b32  os_pid_alive(u32 pid) { return (pid == 4242u || (g_mock_alive_pid != 0u && pid == g_mock_alive_pid)) ? 1 : 0; }
b32  os_fs_abs_path(const char *path, char *out, isize cap) {
    if (!path || !path[0] || !out || cap <= 1) return 0;
    cstr_copy_cstr(out, cap, path);
    return 1;
}
void os_allow_focus_handoff(void) {}
b32  os_spawn_detached(const char *exe_path, const char *const *argv, isize argc) {
    (void)exe_path;
    (void)argv;
    (void)argc;
    return 1;
}
b32  os_detect_ui_locale(char *out_code, isize out_cap) {
    if (!out_code || out_cap <= 1) return 0;
    cstr_copy_cstr(out_code, out_cap, "en");
    return 1;
}
b32  os_a11y_is_active(void) { return 0; }
void os_a11y_publish(const void *ax_tree) { (void)ax_tree; }
void os_a11y_announce(Str text, b32 polite) {
    (void)text;
    (void)polite;
}
void os_clipboard_set_media(u8 *png, isize png_len, u8 *bmp, isize bmp_len,
                            u8 *orig, isize orig_len, OS_MediaMime orig_mime) {
    (void)png_len;
    (void)bmp_len;
    (void)orig_len;
    (void)orig_mime;
    if (png) os_mem_free(png);
    if (bmp && bmp != png) os_mem_free(bmp);
    if (orig && orig != png && orig != bmp) os_mem_free(orig);
}
OS_Mutex  os_mutex_create(void) { return (OS_Mutex){0}; }
void      os_mutex_destroy(OS_Mutex m) { (void)m; }
void      os_mutex_lock(OS_Mutex m) { (void)m; }
void      os_mutex_unlock(OS_Mutex m) { (void)m; }
OS_Cond   os_cond_create(void) { return (OS_Cond){0}; }
void      os_cond_destroy(OS_Cond c) { (void)c; }
void      os_cond_wait(OS_Cond c, OS_Mutex m) {
    (void)c;
    (void)m;
}
void      os_cond_signal(OS_Cond c) { (void)c; }
void      os_cond_broadcast(OS_Cond c) { (void)c; }
OS_Thread os_thread_spawn(OS_ThreadFn fn, void *arg) {
    (void)fn;
    (void)arg;
    return (OS_Thread){0};
}
void      os_thread_join(OS_Thread t) { (void)t; }
void      os_wake_event_loop(void) {}
b32  os_unregister_open_with(const char *app_name, const char *const *exts, isize ext_count) {
    (void)app_name;
    (void)exts;
    (void)ext_count;
    g_mock_open_with_registered = 0;
    g_mock_tb_calls = 0;
    g_mock_tb_count = 0;
    return 1;
}
void os_get_app_dir(OS_DirKind kind, const char *app_name, char *out, isize cap) {
    if (!out || cap <= 0) return;
    if (kind == OS_DIR_CONFIG) cstr_copy_cstr(out, cap, "/mock/config");
    else if (kind == OS_DIR_CACHE) cstr_copy_cstr(out, cap, "/mock/cache");
    else if (kind == OS_DIR_DOWNLOADS) cstr_copy_cstr(out, cap, "/mock/downloads");
    else cstr_copy_cstr(out, cap, "/mock/bin");
}

/* ---- In-Memory Virtual Filesystem (VFS) ---- */

enum {
    MOCK_VFS_MAX_FILES   = 64,
    MOCK_WRITER_INIT_CAP = 4096,
};

typedef struct {
    b32   used;
    char  path[PATH_CAP];
    u8   *data;
    isize len;
    i64   mtime_sec;
    i32   mtime_nsec;
    i64   fake_size;
    u64   file_id;
    b32   is_readonly;
} MockVfsFile;

typedef struct {
    u8   *data;
    isize len;
    isize cap;
} MockVfsWriterBuf;

static MockVfsFile g_mock_vfs[MOCK_VFS_MAX_FILES];
static i32         g_mock_prefetch_calls    = 0;
static i64         g_mock_prefetch_bytes    = 0;
static i32         g_mock_open_maps         = 0;
static b32         g_mock_fail_writes       = 0;
static i64         g_mock_fail_write_after  = 0;
static i32         g_mock_glyph_calls       = 0;
static i32         g_mock_glyph_bad_cp_cnt  = 0;
static i32         g_mock_ime_x             = 0;
static i32         g_mock_ime_y             = 0;
static i32         g_mock_ime_w             = 0;
static i32         g_mock_ime_h             = 0;
static i32         g_mock_ime_commits       = 0;
static b32         g_mock_frame_dark        = 0;
static u32         g_mock_frame_border_rgb  = 0;
static u32         g_mock_bg_rgb            = 0;

static void mock_vfs_reset(void) {
    for (isize i = 0; i < MOCK_VFS_MAX_FILES; ++i) {
        if (g_mock_vfs[i].used && g_mock_vfs[i].data) os_mem_free(g_mock_vfs[i].data);
    }
    mem_zero(g_mock_vfs, sizeof(g_mock_vfs));
    g_mock_prefetch_calls = 0;
    g_mock_prefetch_bytes = 0;
    g_mock_open_maps = 0;
    g_mock_fail_writes = 0;
    g_mock_fail_write_after = 0;
    g_mock_glyph_calls = 0;
    g_mock_glyph_bad_cp_cnt = 0;
    g_mock_open_with_registered = 0;
    g_mock_tb_calls = 0;
    g_mock_tb_count = 0;
    g_mock_ime_x = 0;
    g_mock_ime_y = 0;
    g_mock_ime_w = 0;
    g_mock_ime_h = 0;
    g_mock_ime_commits = 0;
    g_mock_frame_dark = 0;
    g_mock_frame_border_rgb = 0;
    g_mock_bg_rgb = 0;
    g_mock_os_scroll_mult = 1.0f;
}

static MockVfsFile *mock_vfs_find(const char *path) {
    if (!path || !path[0]) return 0;
    for (isize i = 0; i < MOCK_VFS_MAX_FILES; ++i) {
        if (g_mock_vfs[i].used && cstr_eq(g_mock_vfs[i].path, path)) return &g_mock_vfs[i];
    }
    return 0;
}

static u64         g_mock_next_file_id      = 100;
static OS_FsErr    g_mock_fs_err            = OS_FS_OK;
static b32         g_mock_font_ready        = 1;
static i32         g_mock_fatal_dlg_count   = 0;

static b32 mock_vfs_put_ex(const char *path, const u8 *data, isize len, i64 mtime_sec, i64 fake_size) {
    if (!path || !path[0] || len < 0) return 0;
    MockVfsFile *slot = mock_vfs_find(path);
    b32 is_new = (slot == 0) ? 1 : 0;
    if (!slot) {
        for (isize i = 0; i < MOCK_VFS_MAX_FILES; ++i) {
            if (!g_mock_vfs[i].used) {
                slot = &g_mock_vfs[i];
                break;
            }
        }
    }
    if (!slot) return 0;
    u8 *copy = 0;
    if (len > 0) {
        copy = (u8 *)os_mem_alloc((usize)len);
        if (!copy) return 0;
        if (data) mem_copy(copy, data, (usize)len);
        else mem_zero(copy, (usize)len);
    }
    if (slot->used && slot->data) os_mem_free(slot->data);
    slot->used = 1;
    cstr_copy_cstr(slot->path, (isize)sizeof(slot->path), path);
    slot->data = copy;
    slot->len = len;
    slot->mtime_sec = mtime_sec > 0 ? mtime_sec : g_mock_unix_time;
    slot->fake_size = fake_size;
    if (is_new || slot->file_id == 0) slot->file_id = ++g_mock_next_file_id;
    return 1;
}

static b32 mock_vfs_put(const char *path, const u8 *data, isize len) {
    return mock_vfs_put_ex(path, data, len, g_mock_unix_time, 0);
}
static b32 mock_vfs_exists(const char *path) { return mock_vfs_find(path) != 0; }

void os_fs_mkdir_p(const char *path) {}
b32 os_fs_write_file_atomic(const char *path, const u8 *data, isize len) {
    if (g_mock_fail_writes) return 0;
    return mock_vfs_put_ex(path, data, len, g_mock_unix_time, 0);
}
b32 os_fs_write_file_atomic_fast(const char *path, const u8 *data, isize len) {
    return os_fs_write_file_atomic(path, data, len);
}

b32 os_fs_read_file(const char *path, isize max_bytes, u8 **out_data, isize *out_len) {
    if (out_data) *out_data = 0;
    if (out_len) *out_len = 0;
    MockVfsFile *f = mock_vfs_find(path);
    if (!f || f->len > max_bytes) return 0;
    u8 *buf = (u8 *)os_mem_alloc((usize)(f->len + 1));
    if (!buf) return 0;
    if (f->len > 0 && f->data) mem_copy(buf, f->data, (usize)f->len);
    buf[f->len] = 0;
    if (out_data) *out_data = buf;
    else os_mem_free(buf);
    if (out_len) *out_len = f->len;
    return 1;
}

b32 os_fs_mmap_ro(const char *path, OS_FileMap *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    MockVfsFile *f = mock_vfs_find(path);
    if (!f) return 0;
    if (f->len > 0) {
        u8 *copy = (u8 *)os_mem_alloc((usize)f->len);
        if (!copy) return 0;
        mem_copy(copy, f->data, (usize)f->len);
        out->data = copy;
        out->h1 = copy;
    }
    out->size = (i64)f->len;
    out->mapped = 1;
    g_mock_open_maps++;
    return 1;
}

void os_fs_munmap(OS_FileMap *m) {
    if (!m || !m->mapped) return;
    if (m->h1) os_mem_free(m->h1);
    mem_zero(m, sizeof(*m));
    g_mock_open_maps--;
}

void os_fs_mmap_prefetch(const OS_FileMap *m, i64 offset, i64 len) {
    g_mock_prefetch_calls++;
    if (len > 0) g_mock_prefetch_bytes += len;
}

b32 os_fs_writer_open(OS_FileWriter *w, const char *dst_path) {
    if (!w || !dst_path || !dst_path[0] || g_mock_fail_writes) return 0;
    mem_zero(w, sizeof(*w));
    MockVfsWriterBuf *wb = (MockVfsWriterBuf *)os_mem_calloc(1, sizeof(MockVfsWriterBuf));
    if (!wb) return 0;
    w->h = wb;
    cstr_copy_cstr(w->dst_path, (isize)sizeof(w->dst_path), dst_path);
    w->open = 1;
    return 1;
}

b32 os_fs_writer_write(OS_FileWriter *w, const u8 *data, isize len) {
    if (!w || !w->open || !w->h || w->failed) return 0;
    if (len <= 0) return 1;
    if (g_mock_fail_write_after > 0) {
        g_mock_fail_write_after--;
        if (g_mock_fail_write_after == 0) {
            w->failed = 1;
            return 0;
        }
    }
    MockVfsWriterBuf *wb = (MockVfsWriterBuf *)w->h;
    isize need = wb->len + len;
    if (need > wb->cap) {
        isize cap = wb->cap > 0 ? wb->cap : MOCK_WRITER_INIT_CAP;
        while (cap < need) cap *= 2;
        u8 *nb = (u8 *)os_mem_realloc(wb->data, (usize)cap);
        if (!nb) {
            w->failed = 1;
            return 0;
        }
        wb->data = nb;
        wb->cap = cap;
    }
    mem_copy(wb->data + wb->len, data, (usize)len);
    wb->len += len;
    return 1;
}

b32 os_fs_writer_commit(OS_FileWriter *w) {
    if (!w || !w->open || !w->h) return 0;
    MockVfsWriterBuf *wb = (MockVfsWriterBuf *)w->h;
    b32 ok = !w->failed && mock_vfs_put_ex(w->dst_path, wb->data, wb->len, g_mock_unix_time, 0);
    os_mem_free(wb->data);
    os_mem_free(wb);
    w->h = 0;
    w->open = 0;
    return ok;
}

void os_fs_writer_abort(OS_FileWriter *w) {
    if (!w || !w->h) return;
    MockVfsWriterBuf *wb = (MockVfsWriterBuf *)w->h;
    os_mem_free(wb->data);
    os_mem_free(wb);
    w->h = 0;
    w->open = 0;
    w->failed = 1;
}

b32 os_fs_remove(const char *path) {
    MockVfsFile *f = mock_vfs_find(path);
    if (!f) return 0;
    os_mem_free(f->data);
    mem_zero(f, sizeof(*f));
    return 1;
}

b32 os_fs_rename(const char *old_path, const char *new_path) {
    if (!old_path || !old_path[0] || !new_path || !new_path[0]) return 0;
    MockVfsFile *src = mock_vfs_find(old_path);
    if (!src) return 0;
    MockVfsFile *dst = mock_vfs_find(new_path);
    if (dst && dst != src) {
        os_mem_free(dst->data);
        mem_zero(dst, sizeof(*dst));
    }
    cstr_copy_cstr(src->path, PATH_CAP, new_path);
    return 1;
}

b32 os_fs_touch(const char *path) {
    MockVfsFile *f = mock_vfs_find(path);
    if (!f) return 0;
    f->mtime_sec = g_mock_unix_time;
    return 1;
}

i64 os_fs_mtime_sec(const char *path) {
    MockVfsFile *f = mock_vfs_find(path);
    return f ? f->mtime_sec : 0;
}

b32 os_fs_stat(const char *path, i64 *out_size, i64 *out_mtime, b32 *out_is_dir) {
    if (out_size) *out_size = 0;
    if (out_mtime) *out_mtime = 0;
    if (out_is_dir) *out_is_dir = 0;
    if (!path || !path[0]) return 0;
    MockVfsFile *f = mock_vfs_find(path);
    if (f) {
        if (out_size) *out_size = f->fake_size > 0 ? f->fake_size : (i64)f->len;
        if (out_mtime) *out_mtime = f->mtime_sec;
        return 1;
    }
    isize dlen = cstr_len(path);
    while (dlen > 1 && (path[dlen - 1] == '/' || path[dlen - 1] == '\\')) dlen--;
    for (isize i = 0; i < MOCK_VFS_MAX_FILES; ++i) {
        const MockVfsFile *e = &g_mock_vfs[i];
        if (!e->used) continue;
        isize plen = cstr_len(e->path);
        if (plen > dlen + 1 && mem_eq(e->path, path, (usize)dlen) &&
            (e->path[dlen] == '/' || e->path[dlen] == '\\')) {
            if (out_is_dir) *out_is_dir = 1;
            if (out_mtime) *out_mtime = e->mtime_sec;
            return 1;
        }
    }
    return 0;
}

isize os_fs_list_dir(const char *dir, OS_DirEntry *out_entries, isize max_entries) {
    if (!dir || !dir[0] || !out_entries || max_entries <= 0) return 0;
    isize dlen = cstr_len(dir);
    while (dlen > 1 && (dir[dlen - 1] == '/' || dir[dlen - 1] == '\\')) dlen--;
    isize cnt = 0;
    for (isize i = 0; i < MOCK_VFS_MAX_FILES && cnt < max_entries; ++i) {
        const MockVfsFile *f = &g_mock_vfs[i];
        if (!f->used) continue;
        isize plen = cstr_len(f->path);
        if (plen <= dlen + 1 || !mem_eq(f->path, dir, (usize)dlen)) continue;
        if (f->path[dlen] != '/' && f->path[dlen] != '\\') continue;
        const char *name = f->path + dlen + 1;
        if (cstr_find_last_char(name, '/') || cstr_find_last_char(name, '\\')) continue;
        OS_DirEntry *e = &out_entries[cnt++];
        mem_zero(e, sizeof(*e));
        cstr_copy_cstr(e->name, (isize)sizeof(e->name), name);
        e->size = f->fake_size > 0 ? f->fake_size : (i64)f->len;
        e->mtime_sec = f->mtime_sec;
        e->is_dir = 0;
    }
    return cnt;
}

/* ---- Dialogs, Clipboard & Window Stubs ---- */

static char g_mock_dialog_open_path[PATH_CAP];
static char g_mock_dialog_save_path[PATH_CAP];
static char g_mock_clipboard[4096];
static char g_mock_window_title[256];
static b32  g_mock_quit_requested = 0;
static b32  g_mock_fullscreen     = 0;
static b32  g_mock_maximized      = 0;

b32 os_dialog_open_file(const char *title, const char *initial_dir, char *out_path, isize out_cap) {
    if (!g_mock_dialog_open_path[0] || !out_path || out_cap <= 0) return 0;
    cstr_copy_cstr(out_path, out_cap, g_mock_dialog_open_path);
    return 1;
}
b32 os_dialog_save_file(const char *title, const char *initial_dir, const char *default_name,
                        char *out_path, isize out_cap) {
    if (!g_mock_dialog_save_path[0] || !out_path || out_cap <= 0) return 0;
    cstr_copy_cstr(out_path, out_cap, g_mock_dialog_save_path);
    return 1;
}
void os_clipboard_set(Str text) { cstr_copy(g_mock_clipboard, (isize)sizeof(g_mock_clipboard), text); }
Str os_clipboard_get(Arena *scratch) {
    return (g_mock_clipboard[0] && scratch) ? str_clone(scratch, str_from_cstr(g_mock_clipboard)) : STR_EMPTY;
}
void os_set_window_title(const char *title) {
    cstr_copy_cstr(g_mock_window_title, (isize)sizeof(g_mock_window_title), title ? title : "");
}
void os_set_cursor(OS_Cursor cursor) {}
static b32  g_mock_custom_chrome = 0;
static Rect g_mock_caption_rect = {0};
b32  os_window_has_custom_chrome(void) { return g_mock_custom_chrome; }
b32  os_window_get_placement(OS_WindowPlacement *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    return 0;
}
void os_window_set_caption_rect(i32 x, i32 y, i32 w, i32 h) {
    g_mock_caption_rect = rect_make(x, y, w, h);
}
void os_window_set_ime_spot(i32 x, i32 y, i32 w, i32 h) {
    g_mock_ime_x = x;
    g_mock_ime_y = y;
    g_mock_ime_w = w;
    g_mock_ime_h = h;
}
void os_window_ime_commit(void) { g_mock_ime_commits++; }
void os_window_set_frame_theme(b32 is_dark, u32 border_rgb) {
    g_mock_frame_dark = is_dark ? 1 : 0;
    g_mock_frame_border_rgb = border_rgb;
}
void os_window_set_bg_color(u32 bg_rgb) { g_mock_bg_rgb = bg_rgb; }
void os_window_set_resize_cb(void (*cb)(void *ctx), void *ctx) {
    (void)cb;
    (void)ctx;
}
void os_window_minimize(void) {}
void os_window_toggle_maximize(void) { g_mock_maximized = !g_mock_maximized; }
b32  os_window_is_maximized(void) { return g_mock_maximized; }
void os_window_request_quit(void) { g_mock_quit_requested = 1; }
void os_window_toggle_fullscreen(void) { g_mock_fullscreen = !g_mock_fullscreen; }
b32  os_window_is_fullscreen(void) { return g_mock_fullscreen; }
void os_window_set_start_hidden(b32 hidden) { (void)hidden; }
static i32 g_mock_focus_calls = 0;
static i32 g_mock_cursor_sx = 0;
static i32 g_mock_cursor_sy = 0;
static i32 g_mock_win_x = 100;
static i32 g_mock_win_y = 100;
static u32 g_mock_other_pid_at_cursor = 0;
static b32 g_mock_drag_preview_visible = 0;
void os_window_show(void) {}
void os_window_hide(void) {}
void os_window_focus(void) { g_mock_focus_calls++; }
void os_window_set_pos(i32 screen_x, i32 screen_y) {
    g_mock_win_x = screen_x;
    g_mock_win_y = screen_y;
}
b32  os_window_get_screen_rect(i32 *out_x, i32 *out_y, i32 *out_w, i32 *out_h) {
    if (out_x) *out_x = g_mock_win_x;
    if (out_y) *out_y = g_mock_win_y;
    if (out_w) *out_w = 1280;
    if (out_h) *out_h = 720;
    return 1;
}
b32  os_cursor_screen_pos(i32 *out_x, i32 *out_y) {
    if (out_x) *out_x = g_mock_cursor_sx;
    if (out_y) *out_y = g_mock_cursor_sy;
    return 1;
}
u32  os_window_other_pid_at_screen_pos(i32 screen_x, i32 screen_y) {
    (void)screen_x;
    (void)screen_y;
    return g_mock_other_pid_at_cursor;
}
b32  os_drag_preview_show(i32 screen_x, i32 screen_y, i32 w, i32 h, const u32 *bgra_pixels) {
    (void)screen_x;
    (void)screen_y;
    (void)w;
    (void)h;
    (void)bgra_pixels;
    g_mock_drag_preview_visible = 1;
    return 1;
}
void os_drag_preview_move(i32 screen_x, i32 screen_y) {
    (void)screen_x;
    (void)screen_y;
}
void os_drag_preview_hide(void) { g_mock_drag_preview_visible = 0; }
void os_window_set_extra_wait_fd(i32 fd) {
    (void)fd;
}
void os_window_set_extra_wait_fd_ex(i32 fd, b32 want_write) {
    (void)fd;
    (void)want_write;
}
void os_window_set_extra_wait_handle(void *handle) { (void)handle; }
void *os_ipc_wait_handle(const OS_IpcServer *srv) {
    (void)srv;
    return 0;
}
void os_window_prewarm(void) {}
static b32 g_mock_fb_preserved = 0;
b32  os_window_fb_preserved(void) { return g_mock_fb_preserved; }
void os_window_present_rects(const OS_Rect *rects, isize count) {
    (void)rects;
    (void)count;
}
isize os_window_take_dropped_files(Arena *a, Str *out_paths, isize max_paths) {
    (void)a;
    (void)out_paths;
    (void)max_paths;
    return 0;
}
static char g_mock_opened_url[URL_CAP];
static char g_mock_opened_path[PATH_CAP];
static char g_mock_opened_folder[PATH_CAP];

void os_open_url(const char *url) {
    cstr_copy_cstr(g_mock_opened_url, (isize)sizeof(g_mock_opened_url), url ? url : "");
}
void os_open_folder(const char *dir_path) {
    cstr_copy_cstr(g_mock_opened_folder, (isize)sizeof(g_mock_opened_folder), dir_path ? dir_path : "");
}
void os_open_path(const char *path) {
    cstr_copy_cstr(g_mock_opened_path, (isize)sizeof(g_mock_opened_path), path ? path : "");
}
b32 os_query_default_app_name(const char *target, char *out_name, isize out_cap) {
    if (!out_name || out_cap <= 1) return 0;
    out_name[0] = 0;
    if (!target || !target[0]) return 0;
    Str s = str_from_cstr(target);
    if (str_starts_with_nocase(s, STR("https://")) || str_starts_with_nocase(s, STR("http://"))) {
        cstr_copy_cstr(out_name, out_cap, "Web Browser");
        return 1;
    }
    if (str_starts_with_nocase(s, STR("mailto:"))) {
        cstr_copy_cstr(out_name, out_cap, "Mail Client");
        return 1;
    }
    if (str_ends_with_nocase(s, STR(".png")) || str_ends_with_nocase(s, STR(".jpg")) ||
        str_ends_with_nocase(s, STR(".jpeg")) || str_ends_with_nocase(s, STR(".webp")) ||
        str_ends_with_nocase(s, STR(".gif")) || str_ends_with_nocase(s, STR(".bmp")) ||
        str_ends_with_nocase(s, STR(".svg"))) {
        cstr_copy_cstr(out_name, out_cap, "Image Viewer");
        return 1;
    }
    if (str_ends_with_nocase(s, STR(".pdf"))) {
        cstr_copy_cstr(out_name, out_cap, "Document Viewer");
        return 1;
    }
    return 0;
}
b32 os_get_home_dir(char *out, isize cap) {
    if (!out || cap <= 1) return 0;
    cstr_copy_cstr(out, cap, "/mock/home");
    return 1;
}
void os_fast_exit(i32 code) { (void)code; }

/* ---- Deterministic Fixed-Width Font Metrics (ASCII 8px, CJK 16px, line_height 18px) ---- */

static char              g_mock_mono_font[OS_FONT_NAME_CAP] = NOTE_DEFAULT_EDITOR_FONT;
static OS_FontRenderMode g_mock_font_render = OS_FONT_RENDER_AUTO;
static i32               g_mock_glyph_style_calls[OS_FONT_COUNT];

b32  os_font_set_family(const char *family_name) { return 1; }
void os_font_set_embedded_cjk(const u8 *data, usize len) {
    (void)data;
    (void)len;
}
void os_font_set_render_mode(OS_FontRenderMode mode) { g_mock_font_render = mode; }
OS_FontRenderMode os_font_get_render_mode(void) { return g_mock_font_render; }
OS_FontRenderMode os_font_effective_render_mode(void) {
    return (g_mock_font_render == OS_FONT_RENDER_AUTO) ? OS_FONT_RENDER_RGB : g_mock_font_render;
}
OS_ScreenFontInfo os_font_screen_info(void) {
    return (OS_ScreenFontInfo){ OS_FONT_RENDER_RGB, OS_SCREEN_REASON_DEFAULT, 96, 0, 0 };
}
i32 os_font_kerning_26_6(OS_FontStyle style, i32 px, u32 prev_cp, u32 next_cp) { return 0; }
const OS_FontPage *os_font_page(OS_FontStyle style, i32 px) { return 0; }
OS_FontMetrics os_font_metrics(OS_FontStyle style, i32 px) { return (OS_FontMetrics){ 14, 4, 18 }; }
OS_Glyph os_font_glyph(OS_FontStyle style, i32 px, u32 cp) {
    g_mock_glyph_calls++;
    if (style < OS_FONT_COUNT) g_mock_glyph_style_calls[style]++;
    if (cp < 0x20u || cp == 0x7Fu || (cp >= 0xD800u && cp <= 0xDFFFu) || cp > 0x10FFFFu) {
        g_mock_glyph_bad_cp_cnt++;
    }
    i32 adv = note_cp_is_cjk(cp) ? 16 : 8;
    return (OS_Glyph){ 0, 0, 0, 0, 0, adv, adv << OS_FONT_ADV_SHIFT, OS_GLYPH_GRAY };
}
OS_Glyph os_font_glyph_subpx(OS_FontStyle style, i32 px, u32 cp, i32 phase) {
    return os_font_glyph(style, px, cp);
}
b32 os_font_set_mono_family(const char *family_name) {
    const char *f = (family_name && family_name[0]) ? family_name : NOTE_DEFAULT_EDITOR_FONT;
    cstr_copy_cstr(g_mock_mono_font, (isize)sizeof(g_mock_mono_font), f);
    return 1;
}
static char g_mock_code_font[OS_FONT_NAME_CAP] = NOTE_DEFAULT_EDITOR_FONT;
b32 os_font_set_code_family(const char *family_name) {
    const char *f = (family_name && family_name[0]) ? family_name : NOTE_DEFAULT_EDITOR_FONT;
    cstr_copy_cstr(g_mock_code_font, (isize)sizeof(g_mock_code_font), f);
    return 1;
}
b32 os_decode_image(const u8 *data, isize len, i32 max_w, i32 max_h, OS_DecodedImage *out) {
    if (!data || len < 8 || !out) return 0;
    mem_zero(out, sizeof(*out));
    if (data[0] == 0x89u && data[1] == 'P' && data[2] == 'N' && data[3] == 'G') {
        i32 w = i32_min(max_w > 0 ? max_w : 64, 64);
        i32 h = i32_min(max_h > 0 ? max_h : 48, 48);
        u32 *px = (u32 *)os_mem_calloc((usize)w * (usize)h, sizeof(u32));
        if (!px) return 0;
        for (i32 i = 0; i < w * h; ++i) px[i] = 0xFF336699u;
        out->pixels = px;
        out->w = w;
        out->h = h;
        return 1;
    }
    return 0;
}
void os_decoded_image_free(OS_DecodedImage *img) {
    if (!img) return;
    if (img->pixels) os_mem_free(img->pixels);
    mem_zero(img, sizeof(*img));
}
isize os_stdio_read(u8 *dst, isize max_len) { return 0; }
b32   os_stdio_write(const u8 *src, isize len) { return 1; }
b32   os_ipc_listen(OS_IpcServer *srv, const char *endpoint) { return 0; }
void  os_ipc_close(OS_IpcServer *srv) { if (srv) mem_zero(srv, sizeof(*srv)); }
isize os_ipc_poll_req(OS_IpcServer *srv, u8 *out_buf, isize cap) { return 0; }
b32   os_ipc_poll_req_view(OS_IpcServer *srv, const u8 **out_data, isize *out_len) { return 0; }
b32   os_ipc_reply(OS_IpcServer *srv, const u8 *data, isize len) { return 0; }
void  os_ipc_abort_client(OS_IpcServer *srv, const u8 *data, isize len) { }
b32   os_ipc_is_alive(const OS_IpcServer *srv) { return 0; }
i32   os_ipc_wait_fd(const OS_IpcServer *srv) {
    (void)srv;
    return IDX_NONE;
}
b32   os_ipc_want_write(const OS_IpcServer *srv) {
    (void)srv;
    return 0;
}
b32   os_ipc_tick_tx(OS_IpcServer *srv, f64 now_sec) {
    (void)srv;
    (void)now_sec;
    return 0;
}
static i32 g_mock_ipc_connect_calls = 0;
b32   os_ipc_connect_send(const char *endpoint, const u8 *req, isize req_len,
                          u8 **out_resp, isize *out_resp_len) {
    (void)endpoint;
    (void)req;
    (void)req_len;
    g_mock_ipc_connect_calls++;
    if (out_resp) *out_resp = 0;
    if (out_resp_len) *out_resp_len = 0;
    return 0;
}
Str   os_window_take_dropped_text(Arena *a) { return STR_EMPTY; }
b32   os_window_begin_drag_text(Str utf8_text) { return utf8_text.len > 0 ? 1 : 0; }
b32   os_window_begin_drag_file(const char *abs_path) { return (abs_path && abs_path[0]) ? 1 : 0; }
b32   os_encode_png(const u32 *pixels, i32 w, i32 h, u8 **out_data, isize *out_len) {
    if (!pixels || w <= 0 || h <= 0 || !out_data || !out_len) return 0;
    Str sig = STR("\x89PNG\r\n\x1A\n");
    u8 *p = (u8 *)os_mem_alloc((usize)sig.len);
    if (!p) return 0;
    mem_copy(p, sig.data, (usize)sig.len);
    *out_data = p;
    *out_len = sig.len;
    return 1;
}
isize os_font_list_families(OS_FontFamily *out_families, isize max_families) {
    static const char *const kFonts[] = { "JetBrains Mono", "DejaVu Sans Mono", "Consolas" };
    isize n = isize_min((isize)countof(kFonts), max_families);
    for (isize i = 0; i < n; ++i) cstr_copy_cstr(out_families[i].name, OS_FONT_NAME_CAP, kFonts[i]);
    return n;
}
i32 os_text_width(OS_FontStyle style, i32 px, Str text) {
    i32 w = 0;
    const u8 *p = text.data;
    const u8 *end = text.data + text.len;
    while (p < end) w += note_cp_is_cjk(utf8_next(&p, end)) ? 16 : 8;
    return w;
}

/* ---- Background Updater Job Stubs (note_jobs.c not linked into test_core) ---- */

void note_jobs_init(void) {}
void note_jobs_shutdown(void) {}
b32  note_jobs_take_wakeup(void) { return 0; }
void note_updater_set_check_opts(const char *fallback_url, const char *pubkey, const char *cache_dir) {}
void note_updater_get_check_opts(char *out_fallback, isize fb_cap, char *out_pubkey, isize pk_cap,
                                 char *out_cache_dir, isize cd_cap) {
    if (out_fallback && fb_cap > 0) out_fallback[0] = 0;
    if (out_pubkey && pk_cap > 0) out_pubkey[0] = 0;
    if (out_cache_dir && cd_cap > 0) out_cache_dir[0] = 0;
}
static i32 g_mock_upd_check_calls = 0;
void note_updater_check_async(const char *manifest_url) {
    (void)manifest_url;
    g_mock_upd_check_calls++;
}
void note_updater_download_async(const char *asset_url, const char *expected_sha256,
                                 i64 expected_size, const char *cache_dir) {}
b32  note_updater_poll(UpdaterInfo *out_info) { return 0; }
b32  note_jobs_open_dialog_async(const char *initial_dir) { return 0; }
b32  note_jobs_save_dialog_async(i32 tab_idx, const char *initial_dir, const char *default_name) { return 0; }
b32  note_jobs_poll_dialog(b32 *out_is_save, i32 *out_tab_idx, b32 *out_accepted, char *out_path, isize out_cap) { return 0; }
void note_jobs_list_fonts_async(void) {}
b32  note_jobs_poll_fonts(OS_FontFamily *out_families, isize cap, isize *out_count) { return 0; }
void note_jobs_prune_undo_async(const char *cache_dir) {}
b32  note_jobs_save_undo_async(const NoteDoc *d, const char *path) {
    (void)d;
    (void)path;
    return 0;
}
b32  note_jobs_undo_save_busy(void) { return 0; }
void note_jobs_wait_undo_save(void) {}
b32  note_jobs_write_file_async(const char *path, const u8 *data, isize len, b32 fast_atomic) {
    (void)fast_atomic;
    return os_fs_write_file_atomic(path, data, len);
}
void note_jobs_prune_scratches_async(const char *scratch_dir, const char *const *keep_paths,
                                     isize keep_count) {
    (void)scratch_dir;
    (void)keep_paths;
    (void)keep_count;
}
b32  note_jobs_decode_img_async(const char *path, i32 max_w, i32 max_h, u64 req_id) {
    (void)path;
    (void)max_w;
    (void)max_h;
    (void)req_id;
    return 0;
}
b32  note_jobs_poll_img(u64 *out_req_id, b32 *out_ok, OS_DecodedImage *out_img,
                        i64 *out_mtime, i64 *out_fsize) {
    (void)out_req_id;
    (void)out_ok;
    (void)out_img;
    (void)out_mtime;
    (void)out_fsize;
    return 0;
}
void note_jobs_flush_io(void) {}

typedef struct {
    char path[PATH_CAP];
    i32  ref_count;
} MockInstSlot;

static MockInstSlot g_mock_inst_locks[8];

b32 os_instance_acquire(const char *lock_path, OS_InstanceLock *out_lock) {
    if (out_lock) mem_zero(out_lock, sizeof(*out_lock));
    if (!lock_path || !lock_path[0]) return 1;
    i32 slot = IDX_NONE;
    for (i32 i = 0; i < (i32)countof(g_mock_inst_locks); ++i) {
        if (g_mock_inst_locks[i].ref_count > 0 && cstr_eq(g_mock_inst_locks[i].path, lock_path)) {
            slot = i;
            break;
        }
        if (slot < 0 && g_mock_inst_locks[i].ref_count == 0) slot = i;
    }
    if (slot < 0) return 1;
    b32 is_primary = (g_mock_inst_locks[slot].ref_count == 0) ? 1 : 0;
    if (is_primary) cstr_copy_cstr(g_mock_inst_locks[slot].path, PATH_CAP, lock_path);
    g_mock_inst_locks[slot].ref_count++;
    if (out_lock) {
        out_lock->h = &g_mock_inst_locks[slot];
        out_lock->held = 1;
    } else {
        g_mock_inst_locks[slot].ref_count--;
    }
    return is_primary;
}

void os_instance_release(OS_InstanceLock *lock) {
    if (!lock) return;
    if (lock->held && lock->h) {
        MockInstSlot *s = (MockInstSlot *)lock->h;
        if (s->ref_count > 0) s->ref_count--;
        if (s->ref_count == 0) s->path[0] = 0;
    }
    mem_zero(lock, sizeof(*lock));
}

/* ---- Subprocess Stubs ---- */

b32 os_subproc_spawn_ex(const char *exe_path, const char *const *argv,
                        const char *cwd, OS_Subproc *out) {
    (void)exe_path;
    (void)argv;
    (void)cwd;
    if (out) mem_zero(out, sizeof(*out));
    return 0;
}

b32 os_subproc_spawn(const char *exe_path, const char *const *argv, OS_Subproc *out) {
    return os_subproc_spawn_ex(exe_path, argv, 0, out);
}

b32 os_subproc_write_all(OS_Subproc *p, const u8 *data, isize len, i32 timeout_ms) {
    (void)p;
    (void)data;
    (void)len;
    (void)timeout_ms;
    return 0;
}

isize os_subproc_read_exact(OS_Subproc *p, u8 *dst, isize len, i32 timeout_ms) {
    (void)p;
    (void)dst;
    (void)len;
    (void)timeout_ms;
    return IDX_NONE;
}

isize os_subproc_read_avail(OS_Subproc *p, u8 *dst, isize cap, i32 timeout_ms) {
    (void)p;
    (void)dst;
    (void)cap;
    (void)timeout_ms;
    return IDX_NONE;
}

void os_subproc_close_stdin(OS_Subproc *p) {
    if (p) p->h_in = 0;
}

b32 os_subproc_is_alive(OS_Subproc *p, i32 *out_exit_code) {
    if (out_exit_code) *out_exit_code = IDX_NONE;
    if (p) p->alive = 0;
    return 0;
}

void os_subproc_kill(OS_Subproc *p) {
    if (p) mem_zero(p, sizeof(*p));
}

OS_FsErr os_fs_last_error(void) { return g_mock_fs_err; }

b32 os_fs_stat_ex(const char *path, OS_FileInfo *out) {
    if (out) mem_zero(out, sizeof(*out));
    MockVfsFile *f = mock_vfs_find(path);
    if (!f || !out) {
        g_mock_fs_err = OS_FS_NOT_FOUND;
        return 0;
    }
    out->size = (f->fake_size > 0) ? f->fake_size : (i64)f->len;
    out->mtime_sec = f->mtime_sec;
    out->mtime_nsec = f->mtime_nsec;
    out->dev_id = 1;
    out->file_id = f->file_id;
    out->is_regular = 1;
    out->is_readonly = f->is_readonly;
    g_mock_fs_err = OS_FS_OK;
    return 1;
}

b32 os_fs_find_by_id(const char *dir_path, u64 dev_id, u64 file_id, char *out_path, isize out_cap) {
    (void)dev_id;
    if (!dir_path || !dir_path[0] || file_id == 0 || !out_path || out_cap <= 1) return 0;
    out_path[0] = 0;
    Str d = str_from_cstr(dir_path);
    while (d.len > 1 && (d.data[d.len - 1] == '/' || d.data[d.len - 1] == '\\')) d.len--;
    for (isize i = 0; i < MOCK_VFS_MAX_FILES; ++i) {
        if (!g_mock_vfs[i].used || g_mock_vfs[i].file_id != file_id) continue;
        Str p = str_from_cstr(g_mock_vfs[i].path);
        if (str_starts_with(p, d)) {
            cstr_copy_cstr(out_path, out_cap, g_mock_vfs[i].path);
            return 1;
        }
    }
    return 0;
}

b32  os_font_is_ready(void) { return g_mock_font_ready; }
void os_crash_init(const char *app_name, const char *version, const char *crash_dir) {
    (void)app_name;
    (void)version;
    (void)crash_dir;
}
void os_crash_set_context(const char *context_utf8) { (void)context_utf8; }
b32  os_crash_maybe_run_viewer(int argc, char **argv) {
    (void)argc;
    (void)argv;
    return 0;
}
void os_show_fatal_dialog(const char *title, const char *summary, const char *details, const char *log_path) {
    (void)title;
    (void)summary;
    (void)details;
    (void)log_path;
    g_mock_fatal_dlg_count++;
}
void os_reveal_in_file_manager(const char *file_path) { (void)file_path; }
u64  os_window_fb_bytes(i32 *out_buf_count, i32 *out_w, i32 *out_h) {
    if (out_buf_count) *out_buf_count = 0;
    if (out_w) *out_w = 0;
    if (out_h) *out_h = 0;
    return 0;
}
b32  os_mem_info(OS_MemInfo *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    out->rss_bytes = MB(16);
    out->private_bytes = MB(12);
    out->shared_bytes = MB(4);
    out->peak_rss_bytes = MB(16);
    out->has_split = 1;
    return 1;
}
f64  os_rss_mb(void) { return 16.0; }
void os_mem_trim(void) {}
isize os_font_atlas_stats(OS_FontAtlasStat *out, isize cap) {
    (void)out;
    (void)cap;
    return 0;
}
