#pragma once

/*
 * platform/os_linux_taskbar.h — Linux FreeDesktop Taskbar / Dock Right-Click Actions (Pure C11).
 *
 * Included by platform/os_linux_fs_ext.h.
 * Updates ~/.local/share/applications/<slug>.desktop with FreeDesktop [Desktop Action tb-<id>]
 * entries so GNOME Shell, KDE Plasma, Cinnamon, XFCE Docklike, and Plank display pinned actions
 * in the right-click context menu of the taskbar/dock icon. Preserves existing [Desktop Entry]
 * fields and non-managed [Desktop Action ...] groups (such as "edit"). Zero app-domain refs.
 */

enum {
    LINUX_TB_MAX_ACTIONS  = 16,
    LINUX_TB_ID_CAP       = 64,
    LINUX_TB_LABEL_CAP    = 160,
    LINUX_TB_ARGS_CAP     = 512,
    LINUX_TB_OUT_CAP      = 65536,
    LINUX_TB_READ_MAX     = 65536,
    LINUX_TB_HDR_PFX_LEN  = 16,
    LINUX_TB_ACT_PFX_LEN  = 8,
    LINUX_TB_PRESERVE_MAX = 16,
    LINUX_TB_PFX_LEN      = 3,
    LINUX_TB_ESC3_LEN     = 3,
};

typedef struct {
    char id[LINUX_TB_ID_CAP];
    char lbl[LINUX_TB_LABEL_CAP];
    char args[LINUX_TB_ARGS_CAP];
} LinuxTbItem;

static void linux_tb_sanitize_id(const char *src, i32 fallback_idx, char *out, isize cap) {
    if (!out || cap <= 1) return;
    isize n = 0;
    if (cap > LINUX_TB_PFX_LEN) {
        out[n++] = 't';
        out[n++] = 'b';
        out[n++] = '-';
    }
    isize start = n;
    for (const char *p = src ? src : ""; *p && n + 1 < cap; ++p) {
        u8 c = (u8)*p;
        if (ascii_is_alnum(c) || c == '-') {
            out[n++] = (char)ascii_lower(c);
        } else if (c == '_') {
            out[n++] = '-';
        }
    }
    if (n == start) {
        (void)cstr_fmt(out, cap, "tb-act-%d", fallback_idx);
        return;
    }
    out[n] = 0;
}

static void linux_tb_clean_label(const char *src, char *out, isize cap) {
    if (!out || cap <= 1) return;
    isize n = 0;
    for (const char *p = src ? src : ""; *p && n + 1 < cap; ++p) {
        u8 c = (u8)*p;
        if (c == '\r' || c == '\n' || c < ' ') continue;
        out[n++] = (char)c;
    }
    out[n] = 0;
}

static void linux_tb_escape_args(const char *src, char *out, isize cap) {
    if (!out || cap <= 1) return;
    isize n = 0;
    for (const char *p = src ? src : ""; *p && n + 1 < cap; ++p) {
        u8 c = (u8)*p;
        if (c == '\r' || c == '\n' || c < ' ') continue;
        if (c == '%' || c == '\\') {
            if (n + 2 >= cap) break;
            out[n++] = (char)c;
            out[n++] = (char)c;
            continue;
        }
        if (c == '$' || c == '`') {
            if (n + LINUX_TB_ESC3_LEN >= cap) break;
            out[n++] = '\\';
            out[n++] = '\\';
            out[n++] = (char)c;
            continue;
        }
        out[n++] = (char)c;
    }
    out[n] = 0;
}

static b32 linux_tb_is_managed_action_id(Str id) {
    return (str_starts_with(id, STR("tb-")) || str_starts_with(id, STR("tb_"))) ? 1 : 0;
}

static void linux_tb_trim_trailing_blanks(StrBuf *sb) {
    if (!sb) return;
    while (sb->len >= 2 && sb->buf[sb->len - 1] == '\n' && sb->buf[sb->len - 2] == '\n') {
        sb->len--;
        sb->buf[sb->len] = 0;
    }
}

static void linux_tb_append_actions_line(StrBuf *sb, Str *preserved_ids, i32 preserved_cnt,
                                         const LinuxTbItem *items, i32 new_cnt) {
    if (preserved_cnt <= 0 && new_cnt <= 0) return;
    sb_cstr(sb, "Actions=");
    for (i32 i = 0; i < preserved_cnt; ++i) {
        sb_str(sb, preserved_ids[i]);
        sb_char(sb, ';');
    }
    for (i32 i = 0; i < new_cnt; ++i) {
        sb_cstr(sb, items[i].id);
        sb_char(sb, ';');
    }
    sb_char(sb, '\n');
}

b32 os_set_taskbar_actions(const char *app_name, const char *exe_path,
                           const char *category_title,
                           const OS_TaskbarAction *actions, isize action_count) {
    (void)category_title;
#if defined(OS_HEADLESS_NO_DESKTOP) && OS_HEADLESS_NO_DESKTOP
    (void)app_name;
    (void)exe_path;
    (void)actions;
    (void)action_count;
    return 1;
#endif
    if (!app_name || !app_name[0]) return 0;

    ArenaTemp sc = scratch_begin(0, 0);
    char *data_home = arena_push(sc.arena, char, LINUX_FS_PATH_CAP);
    char *exe_buf = arena_push(sc.arena, char, LINUX_FS_PATH_CAP);
    char *slug = arena_push(sc.arena, char, LINUX_ASSOC_SLUG_CAP);
    char *apps_dir = arena_push(sc.arena, char, LINUX_FS_PATH_CAP);
    char *file_path = arena_push(sc.arena, char, LINUX_FS_PATH_CAP);
    char *exec_esc = arena_push(sc.arena, char, LINUX_ASSOC_EXEC_CAP);

    if (!linux_assoc_data_home(data_home, LINUX_FS_PATH_CAP)) {
        scratch_end(sc);
        return 0;
    }
    const char *exe = (exe_path && exe_path[0]) ? exe_path : 0;
    if (!exe && (!os_get_exe_path(exe_buf, LINUX_FS_PATH_CAP) || !exe_buf[0])) {
        scratch_end(sc);
        return 0;
    }
    if (!exe) exe = exe_buf;

    linux_assoc_build_slug(app_name, slug, LINUX_ASSOC_SLUG_CAP);
    linux_assoc_escape_exec(exe, exec_esc, LINUX_ASSOC_EXEC_CAP);
    cstr_fmt(apps_dir, LINUX_FS_PATH_CAP, "%s/applications", data_home);
    cstr_fmt(file_path, LINUX_FS_PATH_CAP, "%s/%s.desktop", apps_dir, slug);

    i32 n_act = 0;
    if (actions && action_count > 0) {
        n_act = (i32)isize_min(action_count, (isize)LINUX_TB_MAX_ACTIONS);
    }

    u8 *existing = 0;
    isize existing_len = 0;
    b32 has_existing = os_fs_read_file(file_path, LINUX_TB_READ_MAX, &existing, &existing_len) &&
                       existing && existing_len > 0;
    if (!has_existing && n_act <= 0) {
        os_mem_free(existing);
        scratch_end(sc);
        return 1;
    }

    LinuxTbItem *items = arena_push(sc.arena, LinuxTbItem, LINUX_TB_MAX_ACTIONS);
    i32 valid_cnt = 0;
    for (i32 i = 0; i < n_act; ++i) {
        if (!actions[i].label || !actions[i].label[0]) continue;
        linux_tb_sanitize_id(actions[i].id, valid_cnt, items[valid_cnt].id, LINUX_TB_ID_CAP);
        linux_tb_clean_label(actions[i].label, items[valid_cnt].lbl, LINUX_TB_LABEL_CAP);
        linux_tb_escape_args(actions[i].args, items[valid_cnt].args, LINUX_TB_ARGS_CAP);
        if (items[valid_cnt].lbl[0]) valid_cnt++;
    }

    char *out_buf = arena_push_raw(sc.arena, char, LINUX_TB_OUT_CAP);
    StrBuf sb = sb_from_buf(out_buf, LINUX_TB_OUT_CAP);

    if (has_existing) {
        Str preserved_ids[LINUX_TB_PRESERVE_MAX];
        i32 preserved_cnt = 0;
        Str rest = str_make(existing, existing_len);
        b32 in_entry = 0;
        while (rest.len > 0) {
            Cut lc = str_cut(rest, '\n');
            rest = lc.ok ? lc.tail : STR_EMPTY;
            Str ln = str_trim(lc.head);
            if (ln.len > 0 && ln.data[0] == '[') {
                in_entry = str_eq(ln, STR("[Desktop Entry]")) ? 1 : 0;
                continue;
            }
            if (in_entry && str_starts_with(ln, STR("Actions="))) {
                Str vals = str_slice(ln, LINUX_TB_ACT_PFX_LEN, ln.len);
                while (vals.len > 0 && preserved_cnt < LINUX_TB_PRESERVE_MAX) {
                    Cut sc_cut = str_cut(vals, ';');
                    Str tok = str_trim(sc_cut.head);
                    vals = sc_cut.ok ? sc_cut.tail : STR_EMPTY;
                    if (tok.len > 0 && !linux_tb_is_managed_action_id(tok)) {
                        preserved_ids[preserved_cnt++] = tok;
                    }
                }
            }
        }

        rest = str_make(existing, existing_len);
        b32 cur_in_entry = 0;
        b32 skip_section = 0;
        b32 wrote_actions = 0;
        b32 pending_blank = 0;
        while (rest.len > 0) {
            Cut lc = str_cut(rest, '\n');
            rest = lc.ok ? lc.tail : STR_EMPTY;
            Str raw_ln = lc.head;
            if (raw_ln.len > 0 && raw_ln.data[raw_ln.len - 1] == '\r') raw_ln.len--;
            Str tr = str_trim(raw_ln);

            if (tr.len > 0 && tr.data[0] == '[') {
                if (cur_in_entry && !wrote_actions) {
                    linux_tb_append_actions_line(&sb, preserved_ids, preserved_cnt, items, valid_cnt);
                    wrote_actions = 1;
                }
                cur_in_entry = str_eq(tr, STR("[Desktop Entry]")) ? 1 : 0;
                skip_section = 0;
                pending_blank = 0;
                if (str_starts_with(tr, STR("[Desktop Action ")) &&
                    tr.len > (isize)LINUX_TB_HDR_PFX_LEN + 1 && tr.data[tr.len - 1] == ']') {
                    Str aid = str_trim(str_slice(tr, LINUX_TB_HDR_PFX_LEN, tr.len - 1));
                    if (linux_tb_is_managed_action_id(aid)) skip_section = 1;
                }
                if (!skip_section) {
                    if (sb.len > 0) {
                        linux_tb_trim_trailing_blanks(&sb);
                        if (sb.buf[sb.len - 1] != '\n') sb_char(&sb, '\n');
                        sb_char(&sb, '\n');
                    }
                    sb_str(&sb, raw_ln);
                    sb_char(&sb, '\n');
                }
                continue;
            }
            if (skip_section) continue;
            if (cur_in_entry && str_starts_with(tr, STR("Actions="))) continue;
            if (tr.len == 0) {
                if (!cur_in_entry) pending_blank = 1;
                continue;
            }
            if (pending_blank) {
                sb_char(&sb, '\n');
                pending_blank = 0;
            }
            sb_str(&sb, raw_ln);
            sb_char(&sb, '\n');
        }
        if (cur_in_entry && !wrote_actions) {
            linux_tb_append_actions_line(&sb, preserved_ids, preserved_cnt, items, valid_cnt);
        }
    } else {
        sb_fmt(&sb,
               "[Desktop Entry]\n"
               "Type=Application\n"
               "Name=%s\n"
               "Exec=\"%s\" %%F\n"
               "Icon=%s\n"
               "StartupWMClass=%s\n"
               "Terminal=false\n"
               "Categories=Utility;TextEditor;Development;\n"
               "StartupNotify=true\n",
               app_name, exec_esc, slug, app_name);
        linux_tb_append_actions_line(&sb, 0, 0, items, valid_cnt);
    }

    linux_tb_trim_trailing_blanks(&sb);
    if (sb.len > 0 && sb.buf[sb.len - 1] != '\n') sb_char(&sb, '\n');

    for (i32 i = 0; i < valid_cnt; ++i) {
        sb_fmt(&sb,
               "\n[Desktop Action %s]\n"
               "Name=%s\n"
               "Icon=%s\n"
               "Exec=\"%s\" %s\n",
               items[i].id, items[i].lbl, slug, exec_esc, items[i].args);
    }

    os_fs_mkdir_p(apps_dir);
    b32 ok = (sb.len > 0 && sb.len + 1 < sb.cap &&
              os_fs_write_file_atomic(file_path, (const u8 *)sb.buf, sb.len));
    if (ok) {
        chmod(file_path, LINUX_ASSOC_FILE_MODE);
        linux_update_desktop_db_async(apps_dir);
    }

    os_mem_free(existing);
    scratch_end(sc);
    return ok ? 1 : 0;
}
