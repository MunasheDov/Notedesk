#pragma once

/*
 * app/note_data_menus.h — Shared Data-File Helpers & Menu Overrides (<config_dir>/menus.ini) (Pure C11).
 * Included by app/note_config.c right before app/note_data_themes.h.
 * Zero libc, zero POSIX, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NDATA_MENU_FILE      = 0,
    NDATA_MENU_EDIT      = 1,
    NDATA_MENU_VIEW      = 2,
    NDATA_MENU_TOOLS     = 3,
    NDATA_MENU_HELP      = 4,
    NDATA_MENU_COUNT     = 5,
    NDATA_MENU_MAX_HIDE  = 32,
    NDATA_MENU_MAX_ITEMS = 32,
    NDATA_MENU_LABEL_CAP = 96,
    NDATA_MENU_PLUG_CAP  = 128,
    NDATA_MENU_MAX_BYTES = 64 * 1024,
    NDATA_CMD_PFX_LEN    = 4,
    NDATA_PLUG_PFX_LEN   = 7,
    NDATA_SAME_SEC_WIN   = 1,
};

typedef struct {
    i64 mtime_sec;
    i64 size;
    u64 content_hash;
    b32 loaded;
} NoteDataFileStamp;

typedef struct {
    char label[NDATA_MENU_LABEL_CAP];
    u32  cmd_id;
    b32  is_sep;
    char plugin_op[NDATA_MENU_PLUG_CAP];
} NoteDataMenuItem;

typedef struct {
    u32              hidden_cmds[NDATA_MENU_MAX_HIDE];
    i32              hidden_count;
    NoteDataMenuItem items[NDATA_MENU_MAX_ITEMS];
    i32              item_count;
} NoteDataMenuSection;

typedef struct {
    NoteDataMenuSection sections[NDATA_MENU_COUNT];
    NoteDataFileStamp   stamp;
} NoteDataMenus;

static b32 note_data_ini_next_kv(Str *io_rem, Str *out_key, Str *out_val) {
    while (io_rem->len > 0) {
        Cut lc = str_cut(*io_rem, '\n');
        Str line = str_trim(lc.head);
        *io_rem = lc.ok ? lc.tail : STR_EMPTY;
        if (line.len == 0 || line.data[0] == '#' || line.data[0] == ';' || line.data[0] == '[') continue;
        Cut kv = str_cut(line, '=');
        if (!kv.ok) continue;
        *out_key = str_trim(kv.head);
        *out_val = str_trim(kv.tail);
        return 1;
    }
    return 0;
}

static b32 note_data_read_file_if_changed(const char *dir, const char *rel_name, isize max_bytes,
                                          NoteDataFileStamp *st, b32 force,
                                          u8 **out_data, isize *out_len, b32 *out_deleted) {
    if (out_data) *out_data = 0;
    if (out_len) *out_len = 0;
    if (out_deleted) *out_deleted = 0;
    if (!dir || !dir[0] || !rel_name || !rel_name[0] || !st) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    char *path = arena_push(scratch.arena, char, PATH_CAP);
    isize plen = cstr_fmt(path, PATH_CAP, "%s" NOTE_PATH_SEP "%s", dir, rel_name);
    if (plen <= 0 || plen >= PATH_CAP) {
        scratch_end(scratch);
        return 0;
    }

    i64 fsz = 0;
    i64 mt = 0;
    b32 is_dir = 0;
    if (!os_fs_stat(path, &fsz, &mt, &is_dir) || is_dir) {
        scratch_end(scratch);
        if (!st->loaded) return 0;
        mem_zero(st, sizeof(*st));
        if (out_deleted) *out_deleted = 1;
        return 1;
    }

    i64 now_u = os_unix_time_sec();
    if (!force && st->loaded && mt == st->mtime_sec && fsz == st->size &&
        now_u > mt + NDATA_SAME_SEC_WIN) {
        scratch_end(scratch);
        return 0;
    }

    u8 *data = 0;
    isize len = 0;
    b32 ok = os_fs_read_file(path, max_bytes, &data, &len);
    scratch_end(scratch);
    if (!ok) {
        os_mem_free(data);
        return 0;
    }

    u64 h = (data && len > 0) ? hash64_bytes(data, len) : 0;
    st->mtime_sec = mt;
    st->size = fsz;
    if (!force && st->loaded && h == st->content_hash) {
        os_mem_free(data);
        return 0;
    }
    st->content_hash = h;
    st->loaded = 1;
    if (out_data) *out_data = data;
    else os_mem_free(data);
    if (out_len) *out_len = len;
    return 1;
}

static i32 note_data_menu_kind_idx(NotePopoverKind menu_kind) {
    if (menu_kind == POP_MENU_FILE) return NDATA_MENU_FILE;
    if (menu_kind == POP_MENU_EDIT) return NDATA_MENU_EDIT;
    if (menu_kind == POP_MENU_VIEW) return NDATA_MENU_VIEW;
    if (menu_kind == POP_TOOLS)     return NDATA_MENU_TOOLS;
    if (menu_kind == POP_MENU_HELP) return NDATA_MENU_HELP;
    return IDX_NONE;
}

static i32 note_data_menu_section_idx(Str name) {
    if (str_eq_nocase(name, STR("file")))  return NDATA_MENU_FILE;
    if (str_eq_nocase(name, STR("edit")))  return NDATA_MENU_EDIT;
    if (str_eq_nocase(name, STR("view")))  return NDATA_MENU_VIEW;
    if (str_eq_nocase(name, STR("tools"))) return NDATA_MENU_TOOLS;
    if (str_eq_nocase(name, STR("help")))  return NDATA_MENU_HELP;
    return IDX_NONE;
}

static u32 note_data_menu_resolve_cmd(Str name) {
    Str s = str_trim(name);
    if (s.len <= 0) return CMD_NONE;
    if (str_starts_with_nocase(s, STR("cmd_"))) s = str_slice(s, NDATA_CMD_PFX_LEN, s.len);
    u32 cid = note_cmd_id_from_name(s);
    if (cid != CMD_NONE) return cid;
    if (str_eq_nocase(s, STR("export_docx")))      return CMD_EXPORT_DOCX;
    if (str_eq_nocase(s, STR("export_odt")))       return CMD_EXPORT_ODT;
    if (str_eq_nocase(s, STR("toggle_json_tree"))) return CMD_TOGGLE_JSON_TREE;
    return CMD_NONE;
}

static void note_data_menu_parse_hide(NoteDataMenuSection *sec, Str val) {
    Str rem = val;
    while (rem.len > 0) {
        Cut c = str_cut(rem, ',');
        Str tok = str_trim(c.head);
        rem = c.ok ? c.tail : STR_EMPTY;
        u32 cid = note_data_menu_resolve_cmd(tok);
        if (cid == CMD_NONE || sec->hidden_count >= NDATA_MENU_MAX_HIDE) continue;
        b32 dup = 0;
        for (i32 i = 0; i < sec->hidden_count; ++i) {
            if (sec->hidden_cmds[i] == cid) dup = 1;
        }
        if (!dup) sec->hidden_cmds[sec->hidden_count++] = cid;
    }
}

static b32 note_data_menu_is_truthy(Str val) {
    Str v = str_trim(val);
    if (v.len <= 0) return 0;
    if (str_eq_nocase(v, STR("true")) || str_eq_nocase(v, STR("yes"))) return 1;
    i64 iv = 0;
    return (str_parse_i64(v, &iv) && iv != 0) ? 1 : 0;
}

static void note_data_menu_parse_item(NoteDataMenuSection *sec, Str val) {
    if (!sec || sec->item_count >= NDATA_MENU_MAX_ITEMS) return;
    Cut c = str_cut(val, '|');
    if (!c.ok) return;
    Str lbl = str_trim(c.head);
    Str tgt = str_trim(c.tail);
    if (lbl.len <= 0 || tgt.len <= 0) return;

    NoteDataMenuItem *it = &sec->items[sec->item_count];
    mem_zero(it, sizeof(*it));
    if (str_starts_with_nocase(tgt, STR("plugin:"))) {
        if (tgt.len <= NDATA_PLUG_PFX_LEN) return;
        cstr_copy(it->label, (isize)sizeof(it->label), lbl);
        cstr_copy(it->plugin_op, (isize)sizeof(it->plugin_op), tgt);
        it->cmd_id = CMD_NONE;
        sec->item_count++;
        return;
    }
    u32 cid = note_data_menu_resolve_cmd(tgt);
    if (cid == CMD_NONE) return;
    cstr_copy(it->label, (isize)sizeof(it->label), lbl);
    it->cmd_id = cid;
    sec->item_count++;
}

static void note_data_menus_parse(NoteDataMenus *dst, Str raw) {
    mem_zero(dst->sections, sizeof(dst->sections));
    i32 sec_idx = IDX_NONE;
    Str rem = raw;
    while (rem.len > 0) {
        Cut lc = str_cut(rem, '\n');
        Str line = str_trim(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
        if (line.len == 0 || line.data[0] == '#' || line.data[0] == ';') continue;
        if (line.data[0] == '[' && line.data[line.len - 1] == ']') {
            sec_idx = note_data_menu_section_idx(str_trim(str_slice(line, 1, line.len - 1)));
            continue;
        }
        if (sec_idx < 0 || sec_idx >= NDATA_MENU_COUNT) continue;
        Cut kv = str_cut(line, '=');
        if (!kv.ok) continue;
        Str key = str_trim(kv.head);
        Str val = str_trim(kv.tail);
        NoteDataMenuSection *sec = &dst->sections[sec_idx];
        if (str_eq_nocase(key, STR("hide"))) {
            note_data_menu_parse_hide(sec, val);
        } else if (str_eq_nocase(key, STR("sep"))) {
            if (note_data_menu_is_truthy(val) && sec->item_count < NDATA_MENU_MAX_ITEMS) {
                NoteDataMenuItem *it = &sec->items[sec->item_count++];
                mem_zero(it, sizeof(*it));
                it->is_sep = 1;
            }
        } else if (str_eq_nocase(key, STR("item"))) {
            note_data_menu_parse_item(sec, val);
        }
    }
}

static b32 note_data_menus_reload(const NoteApp *app, NoteDataMenus *menus, b32 force) {
    if (!app || !menus) return 0;
    u8 *data = 0;
    isize len = 0;
    b32 deleted = 0;
    if (!note_data_read_file_if_changed(app->config_dir, "menus.ini", NDATA_MENU_MAX_BYTES,
                                        &menus->stamp, force, &data, &len, &deleted)) {
        return 0;
    }
    if (deleted) {
        mem_zero(menus->sections, sizeof(menus->sections));
    } else {
        note_data_menus_parse(menus, (data && len > 0) ? str_make(data, len) : STR_EMPTY);
    }
    os_mem_free(data);
    return 1;
}

static const NoteDataMenus *note_data_menus_get(const NoteApp *app);

static const NoteDataMenuSection *note_data_menu_sec_get(const NoteApp *app, NotePopoverKind kind) {
    const NoteDataMenus *m = note_data_menus_get(app);
    if (!m || !m->stamp.loaded) return 0;
    i32 si = note_data_menu_kind_idx(kind);
    return (si >= 0 && si < NDATA_MENU_COUNT) ? &m->sections[si] : 0;
}

b32 note_data_menu_is_hidden(const NoteApp *app, NotePopoverKind menu_kind, u32 cmd_id) {
    if (cmd_id == CMD_NONE) return 0;
    const NoteDataMenuSection *sec = note_data_menu_sec_get(app, menu_kind);
    if (!sec) return 0;
    for (i32 i = 0; i < sec->hidden_count; ++i) {
        if (sec->hidden_cmds[i] == cmd_id) return 1;
    }
    return 0;
}

i32 note_data_menu_custom_count(const NoteApp *app, NotePopoverKind menu_kind) {
    const NoteDataMenuSection *sec = note_data_menu_sec_get(app, menu_kind);
    return sec ? sec->item_count : 0;
}

b32 note_data_menu_custom_get(const NoteApp *app, NotePopoverKind menu_kind, i32 idx,
                              Str *out_label, u32 *out_cmd_id, b32 *out_is_sep, Str *out_plugin_op) {
    const NoteDataMenuSection *sec = note_data_menu_sec_get(app, menu_kind);
    if (!sec || idx < 0 || idx >= sec->item_count) return 0;
    const NoteDataMenuItem *it = &sec->items[idx];
    if (out_label)     *out_label     = it->label[0] ? str_from_cstr(it->label) : STR_EMPTY;
    if (out_cmd_id)    *out_cmd_id    = it->cmd_id;
    if (out_is_sep)    *out_is_sep    = it->is_sep;
    if (out_plugin_op) *out_plugin_op = it->plugin_op[0] ? str_from_cstr(it->plugin_op) : STR_EMPTY;
    return 1;
}
