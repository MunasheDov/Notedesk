#pragma once

/* app/test_waves_ext.h — Aggregated test suites for Wave 29+ (keeps test_core.c < 1000 LOC). */

#include "app/test_w29_handles.h"
#include "app/test_w30_safety.h"
#include "app/test_w30_chrome.h"
#include "app/test_w30_status.h"
#include "app/test_w30_find.h"
#include "app/test_w31_mc.h"
#include "app/test_w31_enc.h"
#include "app/test_w31_ergo.h"
#include "app/test_w31_nav.h"
#include "app/test_w32_sidebar.h"
#include "app/test_w32_split.h"
#include "app/test_w32_modes_find.h"
#include "app/test_w33_md.h"
#include "app/test_w33_sheet.h"
#include "app/test_w33_vis.h"
#include "app/test_w34_syntax.h"
#include "app/test_w34_console.h"
#include "app/test_w34_unity.h"
#include "app/test_w35_dos.h"
#include "app/test_w36_ux.h"
#include "app/test_w36_chrome.h"
#include "app/test_w36_sheet.h"
#include "app/test_w36_ipc_ram.h"
#include "app/test_w36_views.h"
#include "app/test_w37_split_zoom.h"
#include "app/test_w37_xform_fold.h"
#include "app/test_w37_fs_hex.h"
#include "app/test_w37_ipc.h"
#include "app/test_w38_vis_word.h"
#include "app/test_w38_log_minimap.h"
#include "app/test_w38_ui_popovers.h"
#include "app/test_w38_search_ipc.h"
#include "app/test_w39_plat_codecs.h"
#include "app/test_w39_core.h"
#include "app/test_w39_rich.h"
#include "app/test_w39_sheets.h"
#include "app/test_w39_tabs_split.h"
#include "app/test_w39_pop_ipc.h"
#include "app/test_w40_base_plat.h"
#include "app/test_w40_codecs_word.h"
#include "app/test_w40_vis_3d.h"
#include "app/test_w40_spell_json_nav.h"
#include "app/test_w40_fmt_persist.h"
#include "app/test_w40_editor_ime.h"

static void run_wave_ext_tests(void) {
    run_w29_handle_tests();
    run_w30_safety_tests();
    run_w30_chrome_tests();
    run_w30_status_tests();
    run_w30_find_tests();
    run_w31_mc_tests();
    run_w31_enc_tests();
    run_w31_ergo_tests();
    run_w31_nav_tests();
    run_w32_sidebar_tests();
    run_w32_split_tests();
    run_w32_modes_find_tests();
    run_w33_md_tests();
    run_w33_sheet_tests();
    run_w33_vis_tests();
    run_w34_syntax_tests(0);
    run_w34_console_tests(0);
    run_w34_unity_tests(0);
    run_w35_dos_tests();
    run_w36_ux_tests(0);
    run_w36_chrome_tests();
    run_w36_sheet_tests();
    run_w36_ipc_ram_tests();
    run_w36_views_tests();
    run_w37_split_zoom_tests();
    run_w37_xform_fold_tests();
    run_w37_fs_hex_tests();
    run_w37_ipc_tests();
    run_w38_vis_word_tests();
    run_w38_log_minimap_tests();
    run_w38_ui_popovers_tests();
    run_w38_search_ipc_tests();
    run_w39_plat_codecs_tests();
    run_w39_core_tests();
    run_w39_rich_tests();
    run_w39_sheets_tests();
    run_w39_tabs_split_tests();
    run_w39_pop_ipc_tests();
    run_w40_base_plat_tests();
    run_w40_codecs_word_tests();
    run_w40_vis_3d_tests();
    run_w40_spell_json_nav_tests();
    run_w40_fmt_persist_tests();
    run_w40_editor_ime_tests();
}
