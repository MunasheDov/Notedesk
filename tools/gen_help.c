/*
 * tools/gen_help.c — Build-Time Auto-Generated MSDN-Style In-Exe Help Codegen (Pure C11).
 * Reads docs/help/{index,modes,formats,plugins,plan9}.md, auto-generates help://settings
 * from app/settings.def and help://shortcuts from app/note_commands.h, and emits gen/help_docs.h.
 */

#include "base/nob.h"

enum {
    GHELP_STATIC_COUNT = 5,     GHELP_TOTAL_COUNT = 7,   GHELP_MD_CAP   = 131072,
    GHELP_OUT_CAP      = 2 * 1024 * 1024,                GHELP_MAX_CMDS = 256,
    GHELP_MAX_CATS     = 32,    GHELP_CAT_CAP     = 32,  GHELP_LBL_CAP  = 96,
    GHELP_SC_CAP       = 40,    GHELP_SET_COLS    = 9,
};

typedef struct {
    const char *slug;
    const char *title;
    const char *path;
} HelpStaticSpec;

typedef struct {
    const char *slug;
    const char *title;
    char       *md;
    isize       len;
} HelpPage;

typedef struct {
    char category[GHELP_CAT_CAP];
    char label[GHELP_LBL_CAP];
    char shortcut[GHELP_SC_CAP];
} HelpCmdRow;

static i32 ghelp_hex_val(u8 ch) {
    if (ch >= '0' && ch <= '9') return (i32)(ch - '0');
    if (ch >= 'a' && ch <= 'f') return (i32)(ch - 'a' + 10);
    if (ch >= 'A' && ch <= 'F') return (i32)(ch - 'A' + 10);
    return -1;
}

static void ghelp_sb_md_cell(StrBuf *sb, Str s) {
    for (isize i = 0; i < s.len; ++i) {
        u8 ch = s.data[i];
        if (ch == '|') sb_cstr(sb, "\\|");
        else if (ch == '\r' || ch == '\n') sb_char(sb, ' ');
        else sb_char(sb, (char)ch);
    }
}

static const char *ghelp_widget_label(Str raw) {
    if (str_eq_nocase(raw, STR("TOGGLE"))) return "Toggle";
    if (str_eq_nocase(raw, STR("SLIDER"))) return "Slider";
    if (str_eq_nocase(raw, STR("DROPDOWN"))) return "Dropdown";
    if (str_eq_nocase(raw, STR("INT"))) return "Integer";
    if (str_eq_nocase(raw, STR("FONT"))) return "Font";
    if (str_eq_nocase(raw, STR("THEME"))) return "Theme";
    if (str_eq_nocase(raw, STR("COLOR"))) return "Color";
    return "Value";
}

static b32 ghelp_split_pipes(Str line, Str *cols, i32 want) {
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

static b32 ghelp_build_settings_md(const char *def_path, HelpPage *out_page) {
    isize raw_len = 0;
    char *raw = nob_read_file(def_path, &raw_len);
    if (!raw || raw_len <= 0) {
        nob_err("gen_help: failed to read %s\n", def_path);
        os_mem_free(raw);
        return 0;
    }
    char *md = (char *)os_mem_alloc(GHELP_MD_CAP);
    if (!md) {
        os_mem_free(raw);
        return 0;
    }
    StrBuf sb = sb_from_buf(md, GHELP_MD_CAP);
    sb_cstr(&sb, "# Settings Reference\n\n");
    sb_cstr(&sb, "Back to [Documentation Index](help://index)\n\n");
    sb_cstr(&sb, "Auto-generated from `app/settings.def`. All settings live in `config.ini` and reload automatically on save.\n");

    char cur_sec[GHELP_CAT_CAP] = {0};
    Str rem = str_make(raw, raw_len);
    while (rem.len > 0) {
        Cut lc = str_cut(rem, '\n');
        Str line = str_trim(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
        if (line.len == 0 || line.data[0] == '#') continue;

        Str cols[GHELP_SET_COLS];
        if (!ghelp_split_pipes(line, cols, GHELP_SET_COLS)) continue;

        if (!str_eq(cols[1], str_from_cstr(cur_sec))) {
            cstr_copy(cur_sec, (isize)sizeof(cur_sec), cols[1]);
            sb_fmt(&sb, "\n## %s\n\n", cur_sec);
            sb_cstr(&sb, "| Setting | Key | Widget | Default | Description |\n");
            sb_cstr(&sb, "| --- | --- | --- | --- | --- |\n");
        }

        Str def_s = cols[4];
        Cut pair = str_cut(def_s, ':');
        if (pair.ok) def_s = str_trim(pair.tail);
        if (str_eq_nocase(cols[3], STR("TOGGLE"))) {
            def_s = str_eq(def_s, STR("1")) ? STR("On") : STR("Off");
        }

        sb_cstr(&sb, "| ");
        ghelp_sb_md_cell(&sb, cols[7]);
        sb_cstr(&sb, " | `");
        ghelp_sb_md_cell(&sb, cols[2]);
        sb_fmt(&sb, "` | %s | `", ghelp_widget_label(cols[3]));
        ghelp_sb_md_cell(&sb, def_s);
        sb_cstr(&sb, "` | ");
        ghelp_sb_md_cell(&sb, cols[8]);
        sb_cstr(&sb, " |\n");
    }

    sb_cstr(&sb, "\nSee also: [Keyboard Shortcuts](help://shortcuts) | [Plugins & FFI](help://plugins)\n");
    os_mem_free(raw);
    out_page->slug = "settings";
    out_page->title = "Settings Reference";
    out_page->md = md;
    out_page->len = sb.len;
    return 1;
}

static b32 ghelp_parse_cstr(const char *src, isize len, isize *io_pos, char *out, isize cap) {
    isize p = *io_pos;
    while (p < len && src[p] != '"') {
        if (src[p] == '}') return 0;
        p++;
    }
    if (p >= len || src[p] != '"') return 0;
    p++;
    isize n = 0;
    while (p < len && src[p] != '"') {
        u8 ch = (u8)src[p++];
        if (ch == '\\' && p < len) {
            u8 esc = (u8)src[p++];
            if (esc == 'x' && p + 1 < len) {
                i32 hi = ghelp_hex_val((u8)src[p]);
                i32 lo = ghelp_hex_val((u8)src[p + 1]);
                if (hi >= 0 && lo >= 0) {
                    ch = (u8)((hi << 4) | lo);
                    p += 2;
                } else {
                    ch = esc;
                }
            } else if (esc == 'n') ch = '\n';
            else if (esc == 'r') ch = '\r';
            else if (esc == 't') ch = '\t';
            else ch = esc;
        }
        if (n + 1 < cap) out[n++] = (char)ch;
    }
    if (p < len && src[p] == '"') p++;
    out[n] = 0;
    *io_pos = p;
    return 1;
}

static b32 ghelp_build_shortcuts_md(const char *cmd_path, HelpPage *out_page) {
    isize raw_len = 0;
    char *raw = nob_read_file(cmd_path, &raw_len);
    if (!raw || raw_len <= 0) {
        nob_err("gen_help: failed to read %s\n", cmd_path);
        os_mem_free(raw);
        return 0;
    }

    Str src = str_make(raw, raw_len);
    isize start = str_find(src, STR("kNoteCommands[]"));
    if (start < 0) {
        nob_err("gen_help: kNoteCommands[] not found in %s\n", cmd_path);
        os_mem_free(raw);
        return 0;
    }
    isize brace = start;
    while (brace < raw_len && raw[brace] != '{') brace++;
    isize p = brace + 1;

    HelpCmdRow *rows = (HelpCmdRow *)os_mem_calloc(GHELP_MAX_CMDS, sizeof(HelpCmdRow));
    char *md = (char *)os_mem_alloc(GHELP_MD_CAP);
    if (!rows || !md) {
        os_mem_free(rows);
        os_mem_free(md);
        os_mem_free(raw);
        return 0;
    }

    i32 row_count = 0;
    char cats[GHELP_MAX_CATS][GHELP_CAT_CAP];
    i32 cat_count = 0;
    mem_zero(cats, sizeof(cats));

    while (p < raw_len) {
        if (raw[p] == '/' && p + 1 < raw_len && raw[p + 1] == '*') {
            p += 2;
            while (p + 1 < raw_len && !(raw[p] == '*' && raw[p + 1] == '/')) p++;
            if (p + 1 < raw_len) p += 2;
            continue;
        }
        if (raw[p] == '}' && p + 1 < raw_len && raw[p + 1] == ';') break;
        if (raw[p] == '{') {
            p++;
            HelpCmdRow r;
            mem_zero(&r, sizeof(r));
            if (ghelp_parse_cstr(raw, raw_len, &p, r.category, (isize)sizeof(r.category)) &&
                ghelp_parse_cstr(raw, raw_len, &p, r.label, (isize)sizeof(r.label)) &&
                ghelp_parse_cstr(raw, raw_len, &p, r.shortcut, (isize)sizeof(r.shortcut))) {
                if (row_count < GHELP_MAX_CMDS && r.category[0] && r.label[0]) {
                    rows[row_count++] = r;
                    b32 seen = 0;
                    for (i32 ci = 0; ci < cat_count; ++ci) {
                        if (cstr_eq(cats[ci], r.category)) seen = 1;
                    }
                    if (!seen && cat_count < GHELP_MAX_CATS) cstr_copy_cstr(cats[cat_count++], GHELP_CAT_CAP, r.category);
                }
            }
            while (p < raw_len && raw[p] != '}') p++;
            if (p < raw_len) p++;
            continue;
        }
        p++;
    }

    StrBuf sb = sb_from_buf(md, GHELP_MD_CAP);
    sb_cstr(&sb, "# Keyboard Shortcuts\n\n");
    sb_cstr(&sb, "Back to [Documentation Index](help://index)\n\n");
    sb_cstr(&sb, "Auto-generated from `kNoteCommands[]` in `app/note_commands.h`. Press `F1` for the quick card, or right-click any menu item to assign a custom hotkey.\n");

    for (i32 ci = 0; ci < cat_count; ++ci) {
        sb_fmt(&sb, "\n## %s\n\n", cats[ci]);
        sb_cstr(&sb, "| Command | Default Shortcut |\n");
        sb_cstr(&sb, "| --- | --- |\n");
        for (i32 ri = 0; ri < row_count; ++ri) {
            if (!cstr_eq(rows[ri].category, cats[ci])) continue;
            sb_cstr(&sb, "| ");
            ghelp_sb_md_cell(&sb, str_from_cstr(rows[ri].label));
            if (rows[ri].shortcut[0]) {
                sb_cstr(&sb, " | `");
                ghelp_sb_md_cell(&sb, str_from_cstr(rows[ri].shortcut));
                sb_cstr(&sb, "` |\n");
            } else {
                sb_cstr(&sb, " | \xE2\x80\x94 |\n");
            }
        }
    }

    sb_cstr(&sb, "\nSee also: [Settings Reference](help://settings) | [Document Modes](help://modes)\n");
    os_mem_free(rows);
    os_mem_free(raw);
    out_page->slug = "shortcuts";
    out_page->title = "Keyboard Shortcuts";
    out_page->md = md;
    out_page->len = sb.len;
    return 1;
}

static void ghelp_emit_bytes(StrBuf *sb, const char *slug, const char *md, isize len) {
    sb_fmt(sb, "static const u8 kHelpDocBytes_%s[%lld] = {\n", slug, (i64)len + 1);
    for (isize i = 0; i < len; ++i) {
        if ((i & 15) == 0) sb_cstr(sb, "    ");
        sb_fmt(sb, "0x%02Xu,", (u32)(u8)md[i]);
        sb_cstr(sb, ((i & 15) == 15) ? "\n" : " ");
    }
    sb_cstr(sb, ((len & 15) == 0) ? "    0x00u\n};\n\n" : " 0x00u\n};\n\n");
}

int main(int argc, char **argv) {
    const char *out_path = "gen/help_docs.h";
    if (argc >= 3) out_path = argv[2];
    else if (argc == 2 && str_ends_with(str_from_cstr(argv[1]), STR(".h"))) out_path = argv[1];

    static const HelpStaticSpec kStatic[GHELP_STATIC_COUNT] = {
        { "index",   "Documentation Index", "docs/help/index.md" },
        { "modes",   "Document Modes",      "docs/help/modes.md" },
        { "formats", "Supported Formats",   "docs/help/formats.md" },
        { "plugins", "Plugins & FFI",       "docs/help/plugins.md" },
        { "plan9",   "Plan 9 Features",     "docs/help/plan9.md" },
    };

    HelpPage pages[GHELP_TOTAL_COUNT];
    mem_zero(pages, sizeof(pages));
    b32 ok = 1;

    for (i32 i = 0; i < GHELP_STATIC_COUNT && ok; ++i) {
        isize len = 0;
        char *buf = nob_read_file(kStatic[i].path, &len);
        if (!buf || len <= 0) {
            nob_err("gen_help: failed to read %s\n", kStatic[i].path);
            os_mem_free(buf);
            ok = 0;
            break;
        }
        pages[i].slug = kStatic[i].slug;
        pages[i].title = kStatic[i].title;
        pages[i].md = buf;
        pages[i].len = len;
    }

    if (ok) ok = ghelp_build_settings_md("app/settings.def", &pages[GHELP_STATIC_COUNT]);
    if (ok) ok = ghelp_build_shortcuts_md("app/note_commands.h", &pages[GHELP_STATIC_COUNT + 1]);

    char *out = ok ? (char *)os_mem_alloc(GHELP_OUT_CAP) : 0;
    if (ok && out) {
        StrBuf sb = sb_from_buf(out, GHELP_OUT_CAP);
        sb_cstr(&sb, "#pragma once\n\n/* AUTO-GENERATED by tools/gen_help.c — DO NOT EDIT. */\n\n");
        sb_cstr(&sb, "#include \"base/base.h\"\n\n");
        sb_cstr(&sb, "typedef struct {\n    const char *slug;\n    const char *title;\n    const char *md;\n    isize       len;\n} NoteHelpDoc;\n\n");
        for (i32 i = 0; i < GHELP_TOTAL_COUNT; ++i) {
            ghelp_emit_bytes(&sb, pages[i].slug, pages[i].md, pages[i].len);
        }
        sb_fmt(&sb, "enum { NOTE_HELP_DOC_COUNT = %d };\n\n", GHELP_TOTAL_COUNT);
        sb_cstr(&sb, "static const NoteHelpDoc kNoteHelpDocs[NOTE_HELP_DOC_COUNT] = {\n");
        for (i32 i = 0; i < GHELP_TOTAL_COUNT; ++i) {
            sb_fmt(&sb, "    { \"%s\", \"%s\", (const char *)kHelpDocBytes_%s, %lld },\n",
                   pages[i].slug, pages[i].title, pages[i].slug, (i64)pages[i].len);
        }
        sb_cstr(&sb, "};\n");
        ok = (sb.len > 0 && sb.len < GHELP_OUT_CAP - 1) && nob_write_file(out_path, out, sb.len);
        if (!ok) nob_err("gen_help: failed to write %s\n", out_path);
        else nob_print("[GEN] %s (%d pages)\n", out_path, GHELP_TOTAL_COUNT);
    } else {
        ok = 0;
    }

    os_mem_free(out);
    for (i32 i = 0; i < GHELP_TOTAL_COUNT; ++i) os_mem_free(pages[i].md);
    return ok ? 0 : 1;
}
