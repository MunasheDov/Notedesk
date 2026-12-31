/*
 * Single-Source-of-Truth Settings Metadata Codegen (Pure C11, built on base/nob.h).
 * Reads app/settings.def and emits gen/settings_meta.h with NoteSettingWidgetKind,
 * NoteSettingId, NoteSettingMeta, kNoteSettingsMeta[], and lookup helpers.
 *
 * Usage: build/tools/gen_settings app/settings.def gen/settings_meta.h
 */

#include "base/nob.h"

enum {
    GSET_MAX_ROWS   = 128,
    GSET_OUT_CAP    = 131072,
    GSET_COLS       = 9,
    GSET_ID_CAP     = 48,
    GSET_SEC_CAP    = 32,
    GSET_KEY_CAP    = 48,
    GSET_STR_CAP    = 64,
    GSET_LBL_CAP    = 80,
    GSET_HELP_CAP   = 256,
};

typedef u32 GenWidgetKind;
enum {
    GW_TOGGLE   = 0,
    GW_SLIDER   = 1,
    GW_DROPDOWN = 2,
    GW_INT      = 3,
    GW_FONT     = 4,
    GW_THEME    = 5,
    GW_COLOR    = 6,
};

typedef struct {
    char          id[GSET_ID_CAP];
    char          section[GSET_SEC_CAP];
    char          key[GSET_KEY_CAP];
    char          label[GSET_LBL_CAP];
    char          help[GSET_HELP_CAP];
    char          def_str[GSET_STR_CAP];
    GenWidgetKind widget;
    i32           def_i32;
    f64           def_f64;
    f64           min_f64;
    f64           max_f64;
} SettingRow;

static b32 parse_widget_kind(Str tok, GenWidgetKind *out) {
    static const char *const kToks[] = {
        "TOGGLE", "SLIDER", "DROPDOWN", "INT", "FONT", "THEME", "COLOR",
    };
    for (isize i = 0; i < countof(kToks); ++i) {
        if (str_eq_nocase(tok, str_from_cstr(kToks[i]))) {
            *out = (GenWidgetKind)i;
            return 1;
        }
    }
    return 0;
}

static const char *widget_enum_name(GenWidgetKind w) {
    static const char *const kNames[] = {
        "SETTING_W_TOGGLE",
        "SETTING_W_SLIDER",
        "SETTING_W_DROPDOWN",
        "SETTING_W_INT",
        "SETTING_W_FONT",
        "SETTING_W_THEME",
        "SETTING_W_COLOR",
    };
    return (w < countof(kNames)) ? kNames[w] : "SETTING_W_TOGGLE";
}

static void sb_c_escaped(StrBuf *sb, const char *s) {
    sb_char(sb, '"');
    for (const char *p = s; p && *p; ++p) {
        if (*p == '\\' || *p == '"') sb_char(sb, '\\');
        sb_char(sb, *p);
    }
    sb_char(sb, '"');
}

static b32 split_pipe_cols(Str line, Str *cols, i32 want) {
    Str rem = line;
    for (i32 i = 0; i < want - 1; ++i) {
        Cut c = str_cut(rem, '|');
        if (!c.ok) return 0;
        cols[i] = str_trim(c.head);
        rem = c.tail;
    }
    cols[want - 1] = str_trim(rem);
    return 1;
}

static void parse_default_field(Str raw, SettingRow *r) {
    Cut pair = str_cut(raw, ':');
    if (pair.ok) {
        f64 fv = 0.0;
        if (str_parse_f64(str_trim(pair.head), &fv)) {
            r->def_f64 = fv;
            r->def_i32 = (i32)(fv + (fv >= 0.0 ? 0.5 : -0.5));
        }
        cstr_copy(r->def_str, (isize)sizeof(r->def_str), str_trim(pair.tail));
        return;
    }
    cstr_copy(r->def_str, (isize)sizeof(r->def_str), raw);
    f64 fv = 0.0;
    if (str_parse_f64(raw, &fv)) {
        r->def_f64 = fv;
        r->def_i32 = (i32)(fv + (fv >= 0.0 ? 0.5 : -0.5));
    }
}

static b32 parse_settings_def(const char *path, Str src, SettingRow *rows, i32 *out_count) {
    Str rem = src;
    i32 line_no = 0;
    i32 count = 0;
    while (rem.len > 0) {
        line_no++;
        Cut lc = str_cut(rem, '\n');
        Str line = str_trim(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
        if (line.len == 0 || line.data[0] == '#') continue;

        Str cols[GSET_COLS];
        if (!split_pipe_cols(line, cols, GSET_COLS)) {
            nob_err("gen_settings: %s:%d: expected %d pipe-separated columns\n", path, line_no, GSET_COLS);
            return 0;
        }
        if (count >= GSET_MAX_ROWS) {
            nob_err("gen_settings: %s:%d: exceeded max settings (%d)\n", path, line_no, GSET_MAX_ROWS);
            return 0;
        }
        GenWidgetKind wk = GW_TOGGLE;
        if (!parse_widget_kind(cols[3], &wk)) {
            nob_err("gen_settings: %s:%d: unknown widget '%.*s'\n", path, line_no, (int)cols[3].len, cols[3].cdata);
            return 0;
        }
        f64 mnv = 0.0;
        f64 mxv = 0.0;
        if (!str_parse_f64(cols[5], &mnv) || !str_parse_f64(cols[6], &mxv)) {
            nob_err("gen_settings: %s:%d: invalid min/max bounds\n", path, line_no);
            return 0;
        }

        SettingRow *r = &rows[count++];
        mem_zero(r, sizeof(*r));
        cstr_copy(r->id, (isize)sizeof(r->id), cols[0]);
        cstr_copy(r->section, (isize)sizeof(r->section), cols[1]);
        cstr_copy(r->key, (isize)sizeof(r->key), cols[2]);
        r->widget = wk;
        parse_default_field(cols[4], r);
        r->min_f64 = mnv;
        r->max_f64 = mxv;
        cstr_copy(r->label, (isize)sizeof(r->label), cols[7]);
        cstr_copy(r->help, (isize)sizeof(r->help), cols[8]);
    }
    *out_count = count;
    return 1;
}

static void emit_settings_header(StrBuf *sb, const char *in_path, const SettingRow *rows, i32 count) {
    sb_fmt(sb, "#pragma once\n\n");
    sb_fmt(sb, "/* AUTO-GENERATED by tools/gen_settings.c from %s — DO NOT EDIT BY HAND. */\n\n", in_path);
    sb_fmt(sb, "#include \"base/base_str.h\"\n\n");

    sb_fmt(sb, "typedef u32 NoteSettingWidgetKind;\n");
    sb_fmt(sb, "enum {\n");
    sb_fmt(sb, "    SETTING_W_TOGGLE   = 0,\n");
    sb_fmt(sb, "    SETTING_W_SLIDER   = 1,\n");
    sb_fmt(sb, "    SETTING_W_DROPDOWN = 2,\n");
    sb_fmt(sb, "    SETTING_W_INT      = 3,\n");
    sb_fmt(sb, "    SETTING_W_FONT     = 4,\n");
    sb_fmt(sb, "    SETTING_W_THEME    = 5,\n");
    sb_fmt(sb, "    SETTING_W_COLOR    = 6,\n");
    sb_fmt(sb, "};\n\n");

    sb_fmt(sb, "typedef u32 NoteSettingId;\n");
    sb_fmt(sb, "enum {\n");
    for (i32 i = 0; i < count; ++i) {
        sb_fmt(sb, "    %s = %d,\n", rows[i].id, i);
    }
    sb_fmt(sb, "    NOTE_SETTINGS_META_COUNT = %d,\n", count);
    sb_fmt(sb, "};\n\n");

    sb_fmt(sb, "typedef struct {\n");
    sb_fmt(sb, "    const char           *id;\n");
    sb_fmt(sb, "    const char           *section;\n");
    sb_fmt(sb, "    const char           *key;\n");
    sb_fmt(sb, "    const char           *label;\n");
    sb_fmt(sb, "    const char           *help;\n");
    sb_fmt(sb, "    NoteSettingWidgetKind widget_kind;\n");
    sb_fmt(sb, "    i32                   def_i32;\n");
    sb_fmt(sb, "    f32                   def_f32;\n");
    sb_fmt(sb, "    f32                   min_f32;\n");
    sb_fmt(sb, "    f32                   max_f32;\n");
    sb_fmt(sb, "    const char           *def_str;\n");
    sb_fmt(sb, "} NoteSettingMeta;\n\n");

    sb_fmt(sb, "static const NoteSettingMeta kNoteSettingsMeta[NOTE_SETTINGS_META_COUNT] = {\n");
    for (i32 i = 0; i < count; ++i) {
        const SettingRow *r = &rows[i];
        sb_cstr(sb, "    { ");
        sb_c_escaped(sb, r->id);
        sb_cstr(sb, ", ");
        sb_c_escaped(sb, r->section);
        sb_cstr(sb, ", ");
        sb_c_escaped(sb, r->key);
        sb_cstr(sb, ", ");
        sb_c_escaped(sb, r->label);
        sb_cstr(sb, ", ");
        sb_c_escaped(sb, r->help);
        sb_fmt(sb, ", %s, %d, %.4ff, %.4ff, %.4ff, ",
               widget_enum_name(r->widget), r->def_i32, r->def_f64, r->min_f64, r->max_f64);
        sb_c_escaped(sb, r->def_str);
        sb_cstr(sb, " },\n");
    }
    sb_fmt(sb, "};\n\n");

    sb_fmt(sb, "static inline const NoteSettingMeta *note_setting_meta(NoteSettingId id) {\n");
    sb_fmt(sb, "    return (id < (NoteSettingId)NOTE_SETTINGS_META_COUNT) ? &kNoteSettingsMeta[id] : 0;\n");
    sb_fmt(sb, "}\n\n");

    sb_fmt(sb, "static inline const NoteSettingMeta *note_setting_meta_by_key(Str key) {\n");
    sb_fmt(sb, "    for (i32 i = 0; i < NOTE_SETTINGS_META_COUNT; ++i) {\n");
    sb_fmt(sb, "        if (str_eq_nocase(key, str_from_cstr(kNoteSettingsMeta[i].key))) {\n");
    sb_fmt(sb, "            return &kNoteSettingsMeta[i];\n");
    sb_fmt(sb, "        }\n");
    sb_fmt(sb, "    }\n");
    sb_fmt(sb, "    return 0;\n");
    sb_fmt(sb, "}\n");
}

int main(int argc, char **argv) {
    if (argc < 3) {
        nob_err("Usage: %s <input.def> <output.h>\n", argv[0]);
        return 1;
    }
    isize src_len = 0;
    char *src_buf = nob_read_file(argv[1], &src_len);
    if (!src_buf) {
        nob_err("gen_settings: failed to read %s\n", argv[1]);
        return 1;
    }

    SettingRow *rows = (SettingRow *)os_mem_calloc(GSET_MAX_ROWS, sizeof(SettingRow));
    if (!rows) {
        os_mem_free(src_buf);
        return 1;
    }
    i32 row_count = 0;
    b32 parsed = parse_settings_def(argv[1], str_make(src_buf, src_len), rows, &row_count);
    os_mem_free(src_buf);
    if (!parsed) {
        os_mem_free(rows);
        return 1;
    }

    char *out_buf = (char *)os_mem_alloc(GSET_OUT_CAP);
    if (!out_buf) {
        os_mem_free(rows);
        return 1;
    }
    StrBuf sb = sb_from_buf(out_buf, GSET_OUT_CAP);
    emit_settings_header(&sb, argv[1], rows, row_count);
    os_mem_free(rows);

    b32 ok = nob_write_file(argv[2], out_buf, sb.len);
    os_mem_free(out_buf);
    if (!ok) {
        nob_err("gen_settings: failed to write %s\n", argv[2]);
        return 1;
    }
    nob_print("[GEN] %s (%d settings)\n", argv[2], row_count);
    return 0;
}
