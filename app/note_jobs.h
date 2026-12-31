#pragma once

/*
 * app/note_jobs.h — Background Updater Worker Pool (Pure C11, zero libc/OS headers).
 */

#include "app/note_types.h"

void note_jobs_init(void);
void note_jobs_shutdown(void);
b32  note_jobs_take_wakeup(void);

void note_updater_check_async(const char *manifest_url);
void note_updater_download_async(const char *asset_url, const char *expected_sha256,
                                 i64 expected_size, const char *cache_dir);
b32  note_updater_poll(UpdaterInfo *out_info);

/* Non-blocking background dialogs & system font enumeration */
b32  note_jobs_open_dialog_async(const char *initial_dir);
b32  note_jobs_save_dialog_async(i32 tab_idx, const char *initial_dir, const char *default_name);
b32  note_jobs_poll_dialog(b32 *out_is_save, i32 *out_tab_idx, b32 *out_accepted,
                           char *out_path, isize out_cap);
void note_jobs_list_fonts_async(void);
b32  note_jobs_poll_fonts(OS_FontFamily *out_families, isize cap, isize *out_count);
void note_jobs_prune_undo_async(const char *cache_dir);
