#pragma once

/*
 * app/note_jobs.h — Background Updater Worker Pool (Pure C11, zero libc/OS headers).
 */

#include "app/note_types.h"

void note_jobs_init(void);
void note_jobs_shutdown(void);
b32  note_jobs_take_wakeup(void);

void note_updater_set_check_opts(const char *fallback_url, const char *pubkey, const char *cache_dir);
void note_updater_get_check_opts(char *out_fallback, isize fb_cap, char *out_pubkey, isize pk_cap,
                                 char *out_cache_dir, isize cd_cap);
void note_updater_check_async(const char *manifest_url);
void note_updater_download_async(const char *asset_url, const char *expected_sha256,
                                 i64 expected_size, const char *cache_dir);
b32  note_updater_poll(UpdaterInfo *out_info);

static inline void note_jobs_start_update_check(const NoteApp *app) {
    if (!app) return;
    const char *ref = app->update_url[0] ? app->update_url : NOTE_DEFAULT_UPDATE_URL;
    note_updater_set_check_opts(app->update_fallback_url, app->update_pubkey, app->cache_dir);
    note_updater_check_async(ref);
}

static inline void note_jobs_start_update_download(const NoteApp *app) {
    if (!app) return;
    note_updater_download_async(app->updater.download_url, app->updater.expected_sha256,
                                app->updater.expected_size, app->cache_dir);
}

/* Non-blocking background dialogs & system font enumeration */
b32  note_jobs_open_dialog_async(const char *initial_dir);
b32  note_jobs_save_dialog_async(i32 tab_idx, const char *initial_dir, const char *default_name);
b32  note_jobs_poll_dialog(b32 *out_is_save, i32 *out_tab_idx, b32 *out_accepted,
                           char *out_path, isize out_cap);
void note_jobs_list_fonts_async(void);
b32  note_jobs_poll_fonts(OS_FontFamily *out_families, isize cap, isize *out_count);
void note_jobs_prune_undo_async(const char *cache_dir);
b32  note_jobs_save_undo_async(const NoteDoc *d, const char *path);
b32  note_jobs_undo_save_busy(void);
void note_jobs_wait_undo_save(void);
b32  note_jobs_write_file_async(const char *path, const u8 *data, isize len, b32 fast_atomic);
void note_jobs_prune_scratches_async(const char *scratch_dir, const char *const *keep_paths,
                                     isize keep_count);
b32  note_jobs_decode_img_async(const char *path, i32 max_w, i32 max_h, u64 req_id);
b32  note_jobs_poll_img(u64 *out_req_id, b32 *out_ok, OS_DecodedImage *out_img,
                        i64 *out_mtime, i64 *out_fsize);
void note_jobs_flush_io(void);
