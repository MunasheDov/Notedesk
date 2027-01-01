#pragma once

/*
 * app/test_w19_w21.h — Headless Core Unit Tests for Waves 19-21 (Pure C11).
 *
 * Covers:
 *  1. 8-Language Compressed i18n Catalog, Context Disambiguation, CLDR Plurals,
 *     Positional {0}/{1} Reordering & config.ini Round-Trip
 *  2. Zero-Overhead Double-Buffered Screen Reader Accessibility Tree (base_a11y.h)
 *  3. Inline Image Right-Click Copy to Clipboard (local VFS + asset://, zero leaks)
 *  4. Upgraded 3D Mesh Parsers (.obj+.mtl, ASCII/Binary .stl, ASCII/Binary .ply, .glb)
 *     plus Hostile/Truncated/Malformed Fuzz Inputs
 *  5. EPUB Editability Check (note_codec_is_readonly(CODEC_ID_EPUB) == 0)
 *
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_a11y.h"
#include "app/note_i18n.h"
#include "app/note_img_clip.h"
#include "app/note_3d_parse.h"

/* ---- Shared Helpers ---- */

static void w19_put_u16_le(u8 *dst, u16 v) {
    dst[0] = (u8)(v & 0xFFu);
    dst[1] = (u8)((v >> 8) & 0xFFu);
}

static void w19_put_u32_le(u8 *dst, u32 v) {
    dst[0] = (u8)(v & 0xFFu);
    dst[1] = (u8)((v >> 8) & 0xFFu);
    dst[2] = (u8)((v >> 16) & 0xFFu);
    dst[3] = (u8)((v >> 24) & 0xFFu);
}

static void w19_put_f32_le(u8 *dst, f32 v) {
    u32 bits = 0;
    mem_copy(&bits, &v, sizeof(bits));
    w19_put_u32_le(dst, bits);
}

static b32 w19_ax_has_event(const BaseAxEvent *evs, i32 cnt, BaseAxEventKind kind, u32 node_id) {
    for (i32 i = 0; i < cnt; ++i) {
        if (evs[i].kind == kind && (node_id == 0u || evs[i].node_id == node_id)) return 1;
    }
    return 0;
}

static u8 *w21_build_minimal_glb(Arena *a, isize *out_len) {
    static const char kJsonRaw[] =
        "{\"asset\":{\"version\":\"2.0\"},"
        "\"scene\":0,\"scenes\":[{\"nodes\":[0]}],"
        "\"nodes\":[{\"mesh\":0,\"translation\":[10,20,30],\"scale\":[2,2,2]}],"
        "\"materials\":[{\"name\":\"Coral\",\"pbrMetallicRoughness\":{"
        "\"baseColorFactor\":[0.8,0.2,0.1,1.0],\"metallicFactor\":0.5,\"roughnessFactor\":0.3}}],"
        "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1,\"material\":0}]}],"
        "\"buffers\":[{\"byteLength\":44}],"
        "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36},"
        "{\"buffer\":0,\"byteOffset\":36,\"byteLength\":6}],"
        "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
        "{\"bufferView\":1,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"}]}";

    isize jraw_len = (isize)sizeof(kJsonRaw) - 1;
    isize jpad_len = (jraw_len + 3) & ~((isize)3);
    isize bin_len = 44;
    isize total = 12 + 8 + jpad_len + 8 + bin_len;

    u8 *buf = arena_push(a, u8, total);
    w19_put_u32_le(buf + 0, (u32)N3D_GLB_MAGIC);
    w19_put_u32_le(buf + 4, (u32)N3D_GLB_VERSION);
    w19_put_u32_le(buf + 8, (u32)total);

    /* JSON chunk */
    isize off = 12;
    w19_put_u32_le(buf + off, (u32)jpad_len);
    w19_put_u32_le(buf + off + 4, (u32)N3D_GLB_CHUNK_JSON);
    off += 8;
    mem_copy(buf + off, kJsonRaw, (usize)jraw_len);
    for (isize i = jraw_len; i < jpad_len; ++i) buf[off + i] = ' ';
    off += jpad_len;

    /* BIN chunk: 3 VEC3 float32 positions + 3 uint16 indices */
    w19_put_u32_le(buf + off, (u32)bin_len);
    w19_put_u32_le(buf + off + 4, (u32)N3D_GLB_CHUNK_BIN);
    off += 8;
    static const f32 kPos[9] = { 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f };
    for (i32 i = 0; i < 9; ++i) w19_put_f32_le(buf + off + (isize)i * 4, kPos[i]);
    w19_put_u16_le(buf + off + 36, 0u);
    w19_put_u16_le(buf + off + 38, 1u);
    w19_put_u16_le(buf + off + 40, 2u);

    *out_len = total;
    return buf;
}

/* ---- 1. i18n Engine, Compressed Catalog, Plurals & Config Persistence ---- */

static void test_w19_i18n_catalog_and_plurals(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;

    note_app_init(app);
    note_i18n_free(app);
    note_i18n_init(app);

    const NoteExtUiState *ext = note_ext_ui_const(app);
    CHECK(ext != 0 && ext->cat_ready == 1);
    if (!ext || !ext->cat_ready) {
        note_app_shutdown(app);
        os_mem_free(app);
        return;
    }

    CHECK(base_i18n_locale_count(&ext->cat) == 8);
    CHECK(base_i18n_key_count(&ext->cat) >= 530);
    CHECK(base_i18n_key_count(&ext->cat) == I18N_KEY_COUNT);

    static const char *const kWantCodes[8] = { "en", "ja", "zh", "ko", "de", "es", "ru", "fr" };
    for (i32 i = 0; i < 8; ++i) {
        CHECK(str_eq_cstr(base_i18n_locale_code(&ext->cat, i), kWantCodes[i]));
        CHECK(base_i18n_locale_name_en(&ext->cat, i).len > 0);
        CHECK(base_i18n_locale_name_native(&ext->cat, i).len > 0);
    }

    /* OS locale matching (POSIX & BCP-47) */
    i32 idx_en = base_i18n_match_locale(&ext->cat, STR("C"));
    i32 idx_ja = base_i18n_match_locale(&ext->cat, STR("ja_JP.UTF-8"));
    i32 idx_zh = base_i18n_match_locale(&ext->cat, STR("zh-CN"));
    i32 idx_es = base_i18n_match_locale(&ext->cat, STR("es_ES"));
    i32 idx_fr = base_i18n_match_locale(&ext->cat, STR("fr_FR.UTF-8"));
    i32 idx_ru = base_i18n_match_locale(&ext->cat, STR("ru_RU.UTF-8"));
    CHECK(str_eq(base_i18n_locale_code(&ext->cat, idx_en), STR("en")));
    CHECK(str_eq(base_i18n_locale_code(&ext->cat, idx_ja), STR("ja")));
    CHECK(str_eq(base_i18n_locale_code(&ext->cat, idx_zh), STR("zh")));
    CHECK(str_eq(base_i18n_locale_code(&ext->cat, idx_es), STR("es")));
    CHECK(str_eq(base_i18n_locale_code(&ext->cat, idx_fr), STR("fr")));
    CHECK(str_eq(base_i18n_locale_code(&ext->cat, idx_ru), STR("ru")));

    /* Japanese natural lookups, context disambiguation & English fallback */
    app->ui_lang_idx = idx_ja;
    CHECK(str_eq(note_tr_ctx(app, STR("menu"), STR("File")),
                 STR("\xE3\x83\x95\xE3\x82\xA1\xE3\x82\xA4\xE3\x83\xAB")));
    CHECK(str_eq(note_tr_cat(app, STR("File")),
                 STR("\xE3\x83\x95\xE3\x82\xA1\xE3\x82\xA4\xE3\x83\xAB")));
    CHECK(str_eq(note_tr(app, STR("Save As\xE2\x80\xA6")),
                 STR("\xE5\x90\x8D\xE5\x89\x8D\xE3\x82\x92\xE4\xBB\x98\xE3\x81\x91\xE3\x81\xA6"
                     "\xE4\xBF\x9D\xE5\xAD\x98\xE2\x80\xA6")));
    /* Context disambiguation: menu vs non-menu, find vs menu, and plural_few vs plural_many */
    u32 kid = 0u;
    CHECK(base_i18n_find_key(&ext->cat, STR("menu"), STR("File"), &kid) && kid == I18N_KEY_MENU_FILE);
    CHECK(!base_i18n_find_key(&ext->cat, STR("dialog"), STR("File"), &kid));
    CHECK(str_eq(note_tr_ctx(app, STR("dialog"), STR("File")), STR("File")));
    CHECK(!base_i18n_find_key(&ext->cat, STR("menu"), STR("Save As\xE2\x80\xA6"), &kid));
    CHECK(str_eq(note_tr_ctx(app, STR("menu"), STR("Save As\xE2\x80\xA6")), STR("Save As\xE2\x80\xA6")));
    CHECK(str_eq(note_tr_ctx(app, STR("find"), STR("Word")),
                 STR("\xE5\x8D\x98\xE8\xAA\x9E\xE5\x8D\x98\xE4\xBD\x8D")));
    CHECK(str_eq(note_tr_ctx(app, STR("menu"), STR("Word")), STR("Word")));
    CHECK(str_eq(base_i18n_tr_ctx(&ext->cat, idx_ru, STR("plural_few"), STR("{0} lines")),
                 STR("{0} \xD1\x81\xD1\x82\xD1\x80\xD0\xBE\xD0\xBA\xD0\xB8")));
    CHECK(str_eq(base_i18n_tr_ctx(&ext->cat, idx_ru, STR("plural_many"), STR("{0} lines")),
                 STR("{0} \xD1\x81\xD1\x82\xD1\x80\xD0\xBE\xD0\xBA")));
    /* Unknown key falls back cleanly to English source string */
    CHECK(str_eq(note_tr(app, STR("Unregistered UI Label")), STR("Unregistered UI Label")));
    CHECK(str_eq(note_tr_ctx(app, STR("menu"), STR("UnknownMenu")), STR("UnknownMenu")));

    /* CLDR plural rules: English (1/2), French (0/1/2), Japanese (1-form) */
    CHECK(base_i18n_plural_form(STR("en"), 1) == BASE_I18N_PLURAL_ONE);
    CHECK(base_i18n_plural_form(STR("en"), 2) == BASE_I18N_PLURAL_FEW);
    app->ui_lang_idx = idx_en;
    CHECK(str_eq(note_tr_plural(app, I18N_KEY_N_LINE_ONE, I18N_KEY_N_LINE_FEW, I18N_KEY_N_LINE_MANY, 1),
                 STR("1 line")));
    CHECK(str_eq(note_tr_plural(app, I18N_KEY_N_LINE_ONE, I18N_KEY_N_LINE_FEW, I18N_KEY_N_LINE_MANY, 2),
                 STR("2 lines")));

    CHECK(base_i18n_plural_form(STR("fr"), 0) == BASE_I18N_PLURAL_ONE);
    CHECK(base_i18n_plural_form(STR("fr"), 1) == BASE_I18N_PLURAL_ONE);
    CHECK(base_i18n_plural_form(STR("fr"), 2) == BASE_I18N_PLURAL_FEW);
    app->ui_lang_idx = idx_fr;
    CHECK(str_eq(note_tr_plural(app, I18N_KEY_N_LINE_ONE, I18N_KEY_N_LINE_FEW, I18N_KEY_N_LINE_MANY, 0),
                 STR("0 ligne")));
    CHECK(str_eq(note_tr_plural(app, I18N_KEY_N_LINE_ONE, I18N_KEY_N_LINE_FEW, I18N_KEY_N_LINE_MANY, 1),
                 STR("1 ligne")));
    CHECK(str_eq(note_tr_plural(app, I18N_KEY_N_LINE_ONE, I18N_KEY_N_LINE_FEW, I18N_KEY_N_LINE_MANY, 2),
                 STR("2 lignes")));

    CHECK(base_i18n_plural_form(STR("ja"), 0) == BASE_I18N_PLURAL_ONE);
    CHECK(base_i18n_plural_form(STR("ja"), 1) == BASE_I18N_PLURAL_ONE);
    CHECK(base_i18n_plural_form(STR("ja"), 5) == BASE_I18N_PLURAL_ONE);
    app->ui_lang_idx = idx_ja;
    CHECK(str_eq(note_tr_plural(app, I18N_KEY_N_LINE_ONE, I18N_KEY_N_LINE_FEW, I18N_KEY_N_LINE_MANY, 1),
                 STR("1 \xE8\xA1\x8C")));
    CHECK(str_eq(note_tr_plural(app, I18N_KEY_N_LINE_ONE, I18N_KEY_N_LINE_FEW, I18N_KEY_N_LINE_MANY, 5),
                 STR("5 \xE8\xA1\x8C")));

    /* Russian 3-form Slavic rules: 1, 2, 5, 11, 21, 22, 25 */
    static const struct { i64 n; i32 form; const char *want; } kRuPlurals[] = {
        { 1,  BASE_I18N_PLURAL_ONE,  "1 \xD1\x81\xD1\x82\xD1\x80\xD0\xBE\xD0\xBA\xD0\xB0" },
        { 2,  BASE_I18N_PLURAL_FEW,  "2 \xD1\x81\xD1\x82\xD1\x80\xD0\xBE\xD0\xBA\xD0\xB8" },
        { 5,  BASE_I18N_PLURAL_MANY, "5 \xD1\x81\xD1\x82\xD1\x80\xD0\xBE\xD0\xBA" },
        { 11, BASE_I18N_PLURAL_MANY, "11 \xD1\x81\xD1\x82\xD1\x80\xD0\xBE\xD0\xBA" },
        { 21, BASE_I18N_PLURAL_ONE,  "21 \xD1\x81\xD1\x82\xD1\x80\xD0\xBE\xD0\xBA\xD0\xB0" },
        { 22, BASE_I18N_PLURAL_FEW,  "22 \xD1\x81\xD1\x82\xD1\x80\xD0\xBE\xD0\xBA\xD0\xB8" },
        { 25, BASE_I18N_PLURAL_MANY, "25 \xD1\x81\xD1\x82\xD1\x80\xD0\xBE\xD0\xBA" },
    };
    app->ui_lang_idx = idx_ru;
    for (isize i = 0; i < countof(kRuPlurals); ++i) {
        CHECK(base_i18n_plural_form(STR("ru"), kRuPlurals[i].n) == kRuPlurals[i].form);
        Str got = note_tr_plural(app, I18N_KEY_N_LINE_ONE, I18N_KEY_N_LINE_FEW,
                                 I18N_KEY_N_LINE_MANY, kRuPlurals[i].n);
        CHECK(str_eq_cstr(got, kRuPlurals[i].want));
    }

    /* Positional {0}/{1} interpolation + SOV reordering */
    app->ui_lang_idx = idx_ja;
    CHECK(str_eq(note_tr_fmt2(app, I18N_KEY_STATUS_LN_COL, STR("42"), STR("7")),
                 STR("42 \xE8\xA1\x8C\xE3\x80\x81" "7 \xE5\x88\x97")));
    Str sov_args[2] = { STR("notes.md"), STR("Disk") };
    Str sov_out = base_i18n_fmt(&app->frame,
                                STR("{1} \xE3\x81\xAB {0} \xE3\x82\x92\xE4\xBF\x9D\xE5\xAD\x98"),
                                sov_args, 2);
    CHECK(str_eq(sov_out, STR("Disk \xE3\x81\xAB notes.md \xE3\x82\x92\xE4\xBF\x9D\xE5\xAD\x98")));

    /* config.ini `language = ja` round-trip persistence */
    note_i18n_load_pref(app, STR("ja"));
    CHECK(cstr_eq(app->ui_lang_pref, "ja") && app->ui_lang_idx == idx_ja);
    note_app_save_config(app);
    u8 *cfg_data = 0;
    isize cfg_len = 0;
    CHECK(os_fs_read_file("/mock/config/config.ini", KB(64), &cfg_data, &cfg_len));
    CHECK(cfg_data != 0 && str_find(str_make(cfg_data, cfg_len), STR("language = ja")) >= 0);
    os_mem_free(cfg_data);

    note_app_shutdown(app);
    os_mem_free(app);

    NoteApp *app2 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app2 != 0);
    if (app2) {
        note_app_init(app2);
        CHECK(cstr_eq(app2->ui_lang_pref, "ja"));
        CHECK(app2->ui_lang_idx == idx_ja);
        CHECK(str_eq(note_tr_ctx(app2, STR("menu"), STR("File")),
                     STR("\xE3\x83\x95\xE3\x82\xA1\xE3\x82\xA4\xE3\x83\xAB")));
        note_app_shutdown(app2);
        os_mem_free(app2);
    }
    mock_vfs_reset();
}

/* ---- 2. Zero-Overhead Double-Buffered Screen Reader Accessibility Tree ---- */

static void test_w20_a11y_tree_and_diffs(void) {
    BaseAxTree tree;
    mem_zero(&tree, sizeof(tree));
    Rect win_r = rect_make(0, 0, 1280, 720);

    /* Inactive AT: 0 bytes allocated and base_ax_begin_if_active returns 0 */
    i64 live_before = g_mock_alloc_live;
    CHECK(base_ax_begin_if_active(&tree, STR("NoteDesk"), win_r) == 0);
    CHECK(tree.bufs[0] == 0 && tree.bufs[1] == 0);
    CHECK(g_mock_alloc_live == live_before);
    CHECK(base_ax_node_count(&tree) == 0);
    CHECK(base_ax_hit_test(&tree, 100, 100) == IDX_NONE);

    /* Frame 1: build semantic tree + document info + publish */
    CHECK(base_ax_begin(&tree, STR("NoteDesk - notes.md"), win_r) == 1);
    i32 mbar = base_ax_push(&tree, 0, 10u, AX_ROLE_MENUBAR, 0u,
                            rect_make(0, 0, 1280, 28), STR("Menu Bar"), STR_EMPTY, STR_EMPTY);
    i32 btn = base_ax_push(&tree, mbar, 11u, AX_ROLE_BUTTON, 0u,
                           rect_make(10, 4, 64, 22), STR("Save"), STR_EMPTY, STR("Save file"));
    i32 find = base_ax_push(&tree, 0, 20u, AX_ROLE_TEXTFIELD, AX_ST_FOCUSED,
                            rect_make(100, 36, 220, 26), STR("Find"), STR("alpha"), STR_EMPTY);
    i32 doc = base_ax_push(&tree, 0, BASE_AX_DOC_ID, AX_ROLE_DOCUMENT, 0u,
                           rect_make(0, 70, 1280, 620), STR("notes.md"), STR_EMPTY, STR_EMPTY);
    CHECK(mbar > 0 && btn > 0 && find > 0 && doc > 0);

    BaseAxDocInfo di1 = {
        .title = STR("notes.md"),
        .cur_line = STR("hello alpha world"),
        .line_num = 1,
        .col_num = 6,
        .total_lines = 12,
        .sel_text = STR_EMPTY,
        .has_sel = 0,
        .is_readonly = 0,
    };
    base_ax_set_doc(&tree, &di1);

    i32 ev1_cnt = base_ax_publish(&tree);
    CHECK(ev1_cnt >= 2);
    CHECK(tree.revision == 1u);
    CHECK(base_ax_node_count(&tree) == 5);
    i32 out_cnt = 0;
    const BaseAxEvent *evs1 = base_ax_events(&tree, &out_cnt);
    CHECK(out_cnt == ev1_cnt);
    CHECK(w19_ax_has_event(evs1, out_cnt, AX_EV_FOCUS, 20u));
    CHECK(w19_ax_has_event(evs1, out_cnt, AX_EV_DOC_CARET, BASE_AX_DOC_ID));

    /* Verify stored node metadata, doc snapshot & hit-testing */
    const BaseAxBuf *act = base_ax_active(&tree);
    CHECK(act != 0 && act->has_doc == 1);
    i32 fi = base_ax_find_by_id(&tree, 20u);
    CHECK(fi >= 0 && act->nodes[fi].role == AX_ROLE_TEXTFIELD);
    CHECK(fi >= 0 && (act->nodes[fi].state & AX_ST_FOCUSED) != 0u);
    CHECK(fi >= 0 && str_eq(act->nodes[fi].name, STR("Find")));
    CHECK(fi >= 0 && str_eq(act->nodes[fi].value, STR("alpha")));
    CHECK(fi >= 0 && act->nodes[fi].rect.x == 100 && act->nodes[fi].rect.w == 220);
    CHECK(act && act->doc.line_num == 1 && act->doc.col_num == 6 && act->doc.total_lines == 12);
    CHECK(act && str_eq(act->doc.cur_line, STR("hello alpha world")));

    i32 hit_btn = base_ax_hit_test(&tree, 24, 12);
    i32 hit_find = base_ax_hit_test(&tree, 150, 48);
    i32 hit_doc = base_ax_hit_test(&tree, 640, 320);
    CHECK(hit_btn >= 0 && act->nodes[hit_btn].id == 11u);
    CHECK(hit_find >= 0 && act->nodes[hit_find].id == 20u);
    CHECK(hit_doc >= 0 && act->nodes[hit_doc].id == BASE_AX_DOC_ID);
    CHECK(base_ax_hit_test(&tree, -10, -10) == IDX_NONE);

    /* Frame 2: change focus, value, name, state, caret & selection -> verify diff events */
    CHECK(base_ax_begin(&tree, STR("NoteDesk - notes.md"), win_r) == 1);
    mbar = base_ax_push(&tree, 0, 10u, AX_ROLE_MENUBAR, 0u,
                        rect_make(0, 0, 1280, 28), STR("Menu Bar"), STR_EMPTY, STR_EMPTY);
    (void)base_ax_push(&tree, mbar, 11u, AX_ROLE_BUTTON, AX_ST_DISABLED,
                       rect_make(10, 4, 64, 22), STR("Saving"), STR_EMPTY, STR("Save file"));
    (void)base_ax_push(&tree, 0, 20u, AX_ROLE_TEXTFIELD, 0u,
                       rect_make(100, 36, 220, 26), STR("Find"), STR("alpha_beta"), STR_EMPTY);
    (void)base_ax_push(&tree, 0, BASE_AX_DOC_ID, AX_ROLE_DOCUMENT, AX_ST_FOCUSED,
                       rect_make(0, 70, 1280, 620), STR("notes.md"), STR_EMPTY, STR_EMPTY);
    BaseAxDocInfo di2 = {
        .title = STR("notes.md"),
        .cur_line = STR("second line here"),
        .line_num = 2,
        .col_num = 10,
        .total_lines = 12,
        .sel_text = STR("line"),
        .has_sel = 1,
        .is_readonly = 0,
    };
    base_ax_set_doc(&tree, &di2);

    i32 ev2_cnt = base_ax_publish(&tree);
    const BaseAxEvent *evs2 = base_ax_events(&tree, &out_cnt);
    CHECK(ev2_cnt == out_cnt);
    CHECK(w19_ax_has_event(evs2, out_cnt, AX_EV_FOCUS, BASE_AX_DOC_ID));
    CHECK(w19_ax_has_event(evs2, out_cnt, AX_EV_VALUE, 20u));
    CHECK(w19_ax_has_event(evs2, out_cnt, AX_EV_NAME, 11u));
    CHECK(w19_ax_has_event(evs2, out_cnt, AX_EV_STATE, 11u));
    CHECK(w19_ax_has_event(evs2, out_cnt, AX_EV_DOC_CARET, BASE_AX_DOC_ID));
    CHECK(w19_ax_has_event(evs2, out_cnt, AX_EV_DOC_SEL, BASE_AX_DOC_ID));

    /* Frame 3: identical snapshot -> 0 diff events */
    CHECK(base_ax_begin(&tree, STR("NoteDesk - notes.md"), win_r) == 1);
    mbar = base_ax_push(&tree, 0, 10u, AX_ROLE_MENUBAR, 0u,
                        rect_make(0, 0, 1280, 28), STR("Menu Bar"), STR_EMPTY, STR_EMPTY);
    (void)base_ax_push(&tree, mbar, 11u, AX_ROLE_BUTTON, AX_ST_DISABLED,
                       rect_make(10, 4, 64, 22), STR("Saving"), STR_EMPTY, STR("Save file"));
    (void)base_ax_push(&tree, 0, 20u, AX_ROLE_TEXTFIELD, 0u,
                       rect_make(100, 36, 220, 26), STR("Find"), STR("alpha_beta"), STR_EMPTY);
    (void)base_ax_push(&tree, 0, BASE_AX_DOC_ID, AX_ROLE_DOCUMENT, AX_ST_FOCUSED,
                       rect_make(0, 70, 1280, 620), STR("notes.md"), STR_EMPTY, STR_EMPTY);
    base_ax_set_doc(&tree, &di2);
    CHECK(base_ax_publish(&tree) == 0);

    base_ax_destroy(&tree);
    CHECK(g_mock_alloc_live == live_before);
}

/* ---- 3. Inline Image Right-Click Copy (Local VFS & asset://, Zero Leaks) ---- */

static void test_w20_inline_image_clipboard(void) {
    mock_vfs_reset();
    static const u8 kStubPng[16] = {
        0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au,
        0x00u, 0x00u, 0x00u, 0x0Du, 'I', 'H', 'D', 'R',
    };
    CHECK(mock_vfs_put("/docs/shot.png", kStubPng, (isize)sizeof(kStubPng)));

    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init(app);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (tab) {
        tab->is_scratch = 0;
        cstr_copy_cstr(tab->path, PATH_CAP, "/docs/readme.md");
        CHECK(note_asset_store_add(&tab->assets, STR("embed_pic.png"), STR("image/png"),
                                   kStubPng, (isize)sizeof(kStubPng)));

        /* Local VFS PNG image copy */
        i64 live_before = g_mock_alloc_live;
        app->status_msg[0] = 0;
        CHECK(note_copy_image_to_clipboard(app, tab, STR("shot.png")) == 1);
        CHECK(cstr_eq(app->status_msg, "Copied image to clipboard"));
        CHECK(g_mock_alloc_live == live_before);

        /* Embedded asset:// PNG image copy */
        app->status_msg[0] = 0;
        CHECK(note_copy_image_to_clipboard(app, tab, STR("asset://embed_pic.png")) == 1);
        CHECK(cstr_eq(app->status_msg, "Copied image to clipboard"));
        CHECK(g_mock_alloc_live == live_before);

        /* Reject remote/missing images cleanly with zero leaks */
        CHECK(note_copy_image_to_clipboard(app, tab, STR("https://example.invalid/pic.png")) == 0);
        CHECK(note_copy_image_to_clipboard(app, tab, STR("asset://missing.png")) == 0);
        CHECK(note_copy_image_to_clipboard(app, tab, STR("missing_local.png")) == 0);
        CHECK(g_mock_alloc_live == live_before);
    }

    note_app_shutdown(app);
    os_mem_free(app);
    mock_vfs_reset();
}

/* ---- 4. Upgraded 3D Mesh Parsers (Valid + Hostile Inputs) ---- */

static void test_w21_3d_parsers_valid_and_hostile(void) {
    mock_vfs_reset();
    ArenaTemp sc = scratch_begin(0, 0);

    /* 4A. Valid OBJ + linked MTL */
    static const char kMtl[] =
        "newmtl Gold\nKd 0.90 0.70 0.20\nKs 0.80 0.80 0.80\nNs 96.0\n";
    static const char kObj[] =
        "mtllib box.mtl\n"
        "v 0 0 0\nv 2 0 0\nv 2 2 0\nv 0 2 0\n"
        "usemtl Gold\n"
        "f 1 2 3 4\n";
    CHECK(mock_vfs_put("/mesh/box.mtl", (const u8 *)kMtl, (isize)sizeof(kMtl) - 1));
    Note3dMesh *m = note_3d_parse(STR(kObj), "/mesh/box.obj");
    CHECK(m != 0);
    if (m) {
        CHECK(cstr_eq(m->fmt_label, "OBJ"));
        CHECK(m->vert_count == 4 && m->tri_count == 2);
        CHECK(m->mat_count == 1 && cstr_eq(m->mats[1].name, "Gold"));
        CHECK(f32_abs(m->mats[1].kd[0] - 0.90f) < 0.01f);
        CHECK(n3d_mat_h_raw(m->tris[0].mat_h) == 1 && m->has_normals == 1 && m->radius > 1.0f);
        note_3d_mesh_free(m);
    }

    /* 4B. Valid ASCII STL (2 tris sharing an edge -> 4 welded verts) */
    static const char kAsciiStl[] =
        "solid quad\n"
        "  facet normal 0 0 1\n    outer loop\n"
        "      vertex 0 0 0\n      vertex 1 0 0\n      vertex 1 1 0\n"
        "    endloop\n  endfacet\n"
        "  facet normal 0 0 1\n    outer loop\n"
        "      vertex 0 0 0\n      vertex 1 1 0\n      vertex 0 1 0\n"
        "    endloop\n  endfacet\n"
        "endsolid quad\n";
    m = note_3d_parse(STR(kAsciiStl), "/mesh/quad.stl");
    CHECK(m != 0);
    if (m) {
        CHECK(cstr_eq(m->fmt_label, "STL"));
        CHECK(m->tri_count == 2 && m->vert_count == 4 && m->has_normals == 1);
        note_3d_mesh_free(m);
    }

    /* 4C. Valid Binary STL with welded shared vertices */
    isize bstl_len = 84 + 2 * 50;
    u8 *bstl = arena_push(sc.arena, u8, bstl_len);
    mem_copy(bstl, "NoteDesk Binary STL", 19u);
    w19_put_u32_le(bstl + 80, 2u);
    static const f32 kStlRecs[2][9] = {
        { 0.0f, 0.0f, 0.0f,  1.0f, 0.0f, 0.0f,  1.0f, 1.0f, 0.0f },
        { 0.0f, 0.0f, 0.0f,  1.0f, 1.0f, 0.0f,  0.0f, 1.0f, 0.0f },
    };
    for (i32 ti = 0; ti < 2; ++ti) {
        u8 *rec = bstl + 84 + (isize)ti * 50;
        w19_put_f32_le(rec + 8, 1.0f);
        for (i32 k = 0; k < 9; ++k) w19_put_f32_le(rec + 12 + (isize)k * 4, kStlRecs[ti][k]);
    }
    m = note_3d_parse(str_make(bstl, bstl_len), "/mesh/welded.stl");
    CHECK(m != 0);
    if (m) {
        CHECK(cstr_eq(m->fmt_label, "STL"));
        CHECK(m->tri_count == 2 && m->vert_count == 4 && m->has_normals == 1);
        note_3d_mesh_free(m);
    }

    /* 4D. Valid ASCII PLY with vertex colors */
    static const char kAsciiPly[] =
        "ply\nformat ascii 1.0\n"
        "element vertex 4\n"
        "property float x\nproperty float y\nproperty float z\n"
        "property uchar red\nproperty uchar green\nproperty uchar blue\n"
        "element face 1\nproperty list uchar int vertex_indices\nend_header\n"
        "0 0 0 255 0 0\n1 0 0 0 255 0\n1 1 0 0 0 255\n0 1 0 255 255 0\n"
        "4 0 1 2 3\n";
    m = note_3d_parse(STR(kAsciiPly), "/mesh/quad.ply");
    CHECK(m != 0);
    if (m) {
        CHECK(cstr_eq(m->fmt_label, "PLY"));
        CHECK(m->vert_count == 4 && m->tri_count == 2 && m->has_vcolors == 1);
        note_3d_mesh_free(m);
    }

    /* 4E. Valid Binary Little-Endian PLY */
    static const char kBinPlyHdr[] =
        "ply\nformat binary_little_endian 1.0\n"
        "element vertex 3\nproperty float x\nproperty float y\nproperty float z\n"
        "element face 1\nproperty list uchar int vertex_indices\nend_header\n";
    isize hlen = (isize)sizeof(kBinPlyHdr) - 1;
    isize bply_len = hlen + 3 * 12 + 1 + 3 * 4;
    u8 *bply = arena_push(sc.arena, u8, bply_len);
    mem_copy(bply, kBinPlyHdr, (usize)hlen);
    u8 *bp = bply + hlen;
    static const f32 kPlyV[9] = { 0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f };
    for (i32 i = 0; i < 9; ++i) w19_put_f32_le(bp + (isize)i * 4, kPlyV[i]);
    bp += 36;
    bp[0] = 3u;
    w19_put_u32_le(bp + 1, 0u);
    w19_put_u32_le(bp + 5, 1u);
    w19_put_u32_le(bp + 9, 2u);
    m = note_3d_parse(str_make(bply, bply_len), "/mesh/tri_bin.ply");
    CHECK(m != 0);
    if (m) {
        CHECK(cstr_eq(m->fmt_label, "PLY"));
        CHECK(m->vert_count == 3 && m->tri_count == 1);
        note_3d_mesh_free(m);
    }

    /* 4F. Valid Minimal Binary GLB (JSON+BIN chunks, node TRS transform, PBR baseColorFactor) */
    isize glb_len = 0;
    u8 *glb = w21_build_minimal_glb(sc.arena, &glb_len);
    m = note_3d_parse(str_make(glb, glb_len), "/mesh/coral.glb");
    CHECK(m != 0);
    if (m) {
        CHECK(cstr_eq(m->fmt_label, "GLB"));
        CHECK(m->vert_count == 3 && m->tri_count == 1);
        CHECK(m->mat_count == 1 && cstr_eq(m->mats[1].name, "Coral"));
        CHECK(f32_abs(m->mats[1].kd[0] - 0.8f) < 0.01f);
        CHECK(f32_abs(m->mats[1].kd[1] - 0.2f) < 0.01f);
        CHECK(f32_abs(m->mats[1].kd[2] - 0.1f) < 0.01f);
        CHECK(f32_abs(m->mats[1].metallic - 0.5f) < 0.01f);
        CHECK(f32_abs(m->mats[1].roughness - 0.3f) < 0.01f);
        /* Verify node TRS: pos * 2 + (10, 20, 30) */
        CHECK(f32_abs(m->verts[1].pos[0] - 10.0f) < 0.01f &&
              f32_abs(m->verts[1].pos[1] - 20.0f) < 0.01f &&
              f32_abs(m->verts[1].pos[2] - 30.0f) < 0.01f);
        CHECK(f32_abs(m->verts[2].pos[0] - 12.0f) < 0.01f);
        CHECK(f32_abs(m->verts[3].pos[1] - 22.0f) < 0.01f);
        note_3d_mesh_free(m);
    }

    /* 4G. Hostile / Truncated / Malformed Inputs -> zero crash, bounded failure, zero leaks */
    i64 live_before = g_mock_alloc_live;

    /* Hostile GLB: truncated header, bogus chunk length, hostile OOB JSON accessors */
    u8 bad_glb_hdr[8] = { 'g', 'l', 'T', 'F', 2, 0, 0, 0 };
    m = note_3d_parse(str_make(bad_glb_hdr, 8), "/bad/trunc.glb");
    CHECK(m != 0 && m->vert_count == 0 && m->tri_count == 0);
    note_3d_mesh_free(m);

    u8 bad_glb_chunk[24];
    mem_zero(bad_glb_chunk, sizeof(bad_glb_chunk));
    w19_put_u32_le(bad_glb_chunk + 0, (u32)N3D_GLB_MAGIC);
    w19_put_u32_le(bad_glb_chunk + 4, (u32)N3D_GLB_VERSION);
    w19_put_u32_le(bad_glb_chunk + 8, 24u);
    w19_put_u32_le(bad_glb_chunk + 12, 0xFFFFFF00u);
    w19_put_u32_le(bad_glb_chunk + 16, (u32)N3D_GLB_CHUNK_JSON);
    m = note_3d_parse(str_make(bad_glb_chunk, 24), "/bad/huge_chunk.glb");
    CHECK(m != 0 && m->vert_count == 0 && m->tri_count == 0);
    note_3d_mesh_free(m);

    static const char kBadGltf[] =
        "{\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1}]}],"
        "\"buffers\":[{\"uri\":\"data:application/octet-stream;base64,AAAA\"}],"
        "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":999999,\"byteLength\":999999}],"
        "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":9999999,\"type\":\"VEC3\"},"
        "{\"bufferView\":99,\"componentType\":5123,\"count\":9999999,\"type\":\"SCALAR\"}]}";
    m = note_3d_parse(STR(kBadGltf), "/bad/oob.gltf");
    CHECK(m != 0 && m->tri_count == 0);
    note_3d_mesh_free(m);

    /* Hostile STL: huge declared triangle count (0xFFFFFFFF) in 84-byte buffer */
    u8 bad_stl[84];
    mem_zero(bad_stl, sizeof(bad_stl));
    w19_put_u32_le(bad_stl + 80, 0xFFFFFFFFu);
    m = note_3d_parse(str_make(bad_stl, 84), "/bad/huge.stl");
    CHECK(m != 0 && m->tri_count == 0);
    note_3d_mesh_free(m);

    /* Hostile PLY: missing end_header + huge binary counts on truncated payload */
    static const char kBadPly1[] = "ply\nformat binary_little_endian 1.0\nelement vertex 999999999\n";
    m = note_3d_parse(STR(kBadPly1), "/bad/noend.ply");
    CHECK(m != 0 && m->vert_count == 0 && m->tri_count == 0);
    note_3d_mesh_free(m);

    static const char kBadPly2[] =
        "ply\nformat binary_little_endian 1.0\nelement vertex 999999\n"
        "property float x\nproperty float y\nproperty float z\n"
        "element face 999999\nproperty list uchar int vertex_indices\nend_header\n\x01\x02";
    m = note_3d_parse(STR(kBadPly2), "/bad/trunc_bin.ply");
    CHECK(m != 0 && m->vert_count == 0 && m->tri_count == 0);
    note_3d_mesh_free(m);

    /* Hostile OBJ: out-of-range/zero/negative face indices & NaN/Inf coords */
    static const char kBadObj[] =
        "v nan inf -inf\nv 1 2 3\nf 9999 -9999 0/0/0\nf 1//9999 2//-999 1\n";
    m = note_3d_parse(STR(kBadObj), "/bad/malformed.obj");
    CHECK(m != 0 && m->vert_count <= N3D_MAX_VERTS && m->tri_count <= N3D_MAX_TRIS);
    note_3d_mesh_free(m);

    CHECK(g_mock_alloc_live == live_before);
    scratch_end(sc);
    mock_vfs_reset();
}

/* ---- 5. EPUB Editability Check (note_codec_is_readonly(CODEC_ID_EPUB) == 0) ---- */

static void test_w21_epub_edit_not_readonly(void) {
    mock_vfs_reset();
    g_mock_dialog_save_path[0] = 0;

    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init(app);
    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0);
    if (t) {
        /* In-place Ctrl+S on EPUB succeeds without forcing Save As (is_readonly == 0) */
        t->is_scratch = 0;
        t->codec_id = CODEC_ID_EPUB;
        cstr_copy_cstr(t->path, PATH_CAP, "/books/editable.epub");
        cstr_copy_cstr(t->display_title, (isize)sizeof(t->display_title), "editable.epub");
        doc_set_text_mem(&t->doc, STR("# Chapter 1\n\nEditable EPUB body.\n"));
        t->doc.dirty = 1;
        CHECK(note_app_save_tab(app, app->active_tab, 0) == 1);
        CHECK(mock_vfs_exists("/books/editable.epub"));
        CHECK(t->doc.dirty == 0);
        CHECK(!str_contains_nocase(str_from_cstr(app->status_msg), STR("read-only")));

        /* Contrast: read-only codec (PDF) triggers read-only Save As guard */
        t->codec_id = CODEC_ID_PDF;
        cstr_copy_cstr(t->path, PATH_CAP, "/books/locked.pdf");
        t->doc.dirty = 1;
        CHECK(note_app_save_tab(app, app->active_tab, 0) == 0);
        CHECK(str_contains_nocase(str_from_cstr(app->status_msg), STR("read-only")));
    }

    note_app_shutdown(app);
    os_mem_free(app);
    mock_vfs_reset();
}

/* ---- Master Runner ---- */

static void run_w19_w21_tests(void) {
    test_w19_i18n_catalog_and_plurals();
    test_w20_a11y_tree_and_diffs();
    test_w20_inline_image_clipboard();
    test_w21_3d_parsers_valid_and_hostile();
    test_w21_epub_edit_not_readonly();
}
