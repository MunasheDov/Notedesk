#pragma once

/*
 * app/test_w34_unity.h — Wave 34 Full Maximalist Unity Game Development Unit Tests.
 *
 * Tests YAML/UnityYAML & ShaderLab/HLSL lexers, Unity extension/basename routing,
 * sorted keyword tables, ClassID catalog, lazy .meta GUID scanner & lookup,
 * Unity YAML ref & Editor.log stacktrace hover tooltips + Ctrl+Click jump/open,
 * Scene/Prefab Hierarchy + .mat Material parser & headless visual preview render,
 * RAM accounting & zero-leak cleanup, and code folding for Unity languages.
 */

#define NOTE_UNITY_META_NO_IMPL
#include "app/note_unity_parse.h"
#undef NOTE_UNITY_META_NO_IMPL

static b32 w34u_has_span(Str src, const SynSpan *sp, i32 n, Str tok, SynTokKind kind) {
    for (i32 i = 0; i < n; ++i) {
        if (sp[i].kind != kind) continue;
        if (sp[i].start < 0 || sp[i].end > src.len || sp[i].end <= sp[i].start) continue;
        if (str_eq(str_slice(src, sp[i].start, sp[i].end), tok)) return 1;
    }
    return 0;
}

static void test_w34_unity_ext_and_tables(void) {
    CHECK(syn_verify_tables_sorted() == 1);

    /* YAML */
    CHECK(syn_detect_lang_by_path(STR("config.yaml"), STR_EMPTY) == SYN_LANG_YAML);
    CHECK(syn_detect_lang_by_path(STR("ci/build.yml"), STR_EMPTY) == SYN_LANG_YAML);
    CHECK(syn_lang_from_tag(STR("yaml")) == SYN_LANG_YAML);
    CHECK(syn_lang_from_tag(STR("yml")) == SYN_LANG_YAML);
    CHECK(str_eq(syn_lang_label(SYN_LANG_YAML), STR("YAML")));
    CHECK(str_eq(syn_line_comment_prefix(SYN_LANG_YAML), STR("# ")));

    /* UnityYAML */
    CHECK(syn_detect_lang_by_path(STR("Assets/Scenes/Main.unity"), STR_EMPTY) == SYN_LANG_UNITY_YAML);
    CHECK(syn_detect_lang_by_path(STR("Assets/Prefabs/Hero.prefab"), STR_EMPTY) == SYN_LANG_UNITY_YAML);
    CHECK(syn_detect_lang_by_path(STR("Assets/Mats/Wood.mat"), STR_EMPTY) == SYN_LANG_UNITY_YAML);
    CHECK(syn_detect_lang_by_path(STR("Assets/Data/Config.asset"), STR_EMPTY) == SYN_LANG_UNITY_YAML);
    CHECK(syn_detect_lang_by_path(STR("Assets/Anim/Run.anim"), STR_EMPTY) == SYN_LANG_UNITY_YAML);
    CHECK(syn_detect_lang_by_path(STR("Assets/Anim/Hero.controller"), STR_EMPTY) == SYN_LANG_UNITY_YAML);
    CHECK(syn_detect_lang_by_path(STR("Assets/Scripts/Player.cs.meta"), STR_EMPTY) == SYN_LANG_UNITY_YAML);
    CHECK(syn_detect_lang_by_path(STR("Assets/Presets/Default.preset"), STR_EMPTY) == SYN_LANG_UNITY_YAML);
    CHECK(syn_detect_lang_by_path(STR("Assets/Lighting/Main.lighting"), STR_EMPTY) == SYN_LANG_UNITY_YAML);
    CHECK(syn_detect_lang_by_path(STR("Assets/Atlas/UI.spriteatlas"), STR_EMPTY) == SYN_LANG_UNITY_YAML);
    CHECK(syn_lang_from_tag(STR("unityyaml")) == SYN_LANG_UNITY_YAML);
    CHECK(syn_lang_from_tag(STR("unity-yaml")) == SYN_LANG_UNITY_YAML);
    CHECK(str_eq(syn_lang_label(SYN_LANG_UNITY_YAML), STR("UnityYAML")));
    CHECK(str_eq(syn_line_comment_prefix(SYN_LANG_UNITY_YAML), STR("# ")));
    CHECK(syn_lang_has_visual_preview(SYN_LANG_UNITY_YAML) == 1);

    /* Unity Shaders */
    CHECK(syn_detect_lang_by_path(STR("Assets/Shaders/Lit.shader"), STR_EMPTY) == SYN_LANG_SHADER);
    CHECK(syn_detect_lang_by_path(STR("Assets/Shaders/Common.hlsl"), STR_EMPTY) == SYN_LANG_SHADER);
    CHECK(syn_detect_lang_by_path(STR("Assets/Shaders/Common.hlsli"), STR_EMPTY) == SYN_LANG_SHADER);
    CHECK(syn_detect_lang_by_path(STR("Assets/Shaders/UnityCG.cginc"), STR_EMPTY) == SYN_LANG_SHADER);
    CHECK(syn_detect_lang_by_path(STR("Assets/Shaders/Particles.compute"), STR_EMPTY) == SYN_LANG_SHADER);
    CHECK(syn_detect_lang_by_path(STR("Assets/Shaders/Ray.raytrace"), STR_EMPTY) == SYN_LANG_SHADER);
    CHECK(syn_lang_from_tag(STR("shaderlab")) == SYN_LANG_SHADER);
    CHECK(syn_lang_from_tag(STR("hlsl")) == SYN_LANG_SHADER);
    CHECK(syn_lang_from_tag(STR("compute")) == SYN_LANG_SHADER);
    CHECK(str_eq(syn_lang_label(SYN_LANG_SHADER), STR("ShaderLab / HLSL")));
    CHECK(str_eq(syn_line_comment_prefix(SYN_LANG_SHADER), STR("// ")));

    /* Unity JSON, UI Toolkit & Logs */
    CHECK(syn_detect_lang_by_path(STR("Assets/Scripts/Game.asmdef"), STR_EMPTY) == SYN_LANG_JSON);
    CHECK(syn_detect_lang_by_path(STR("Assets/Input/Controls.inputactions"), STR_EMPTY) == SYN_LANG_JSON);
    CHECK(syn_detect_lang_by_path(STR("Assets/Shaders/Water.shadergraph"), STR_EMPTY) == SYN_LANG_JSON);
    CHECK(syn_detect_lang_by_path(STR("Assets/UI/Hud.uxml"), STR_EMPTY) == SYN_LANG_XML);
    CHECK(syn_detect_lang_by_path(STR("Assets/UI/Hud.uss"), STR_EMPTY) == SYN_LANG_CSS);
    CHECK(syn_detect_lang_by_path(STR("/home/dev/.config/unity3d/Editor.log"), STR_EMPTY) == SYN_LANG_LOG);
    CHECK(syn_detect_lang_by_path(STR("/tmp/Player.log"), STR_EMPTY) == SYN_LANG_LOG);
    CHECK(syn_detect_lang_by_path(STR("/tmp/Editor-prev.log"), STR_EMPTY) == SYN_LANG_LOG);
    CHECK(syn_detect_lang_by_path(STR("/tmp/Player-prev.log"), STR_EMPTY) == SYN_LANG_LOG);
}

static void test_w34_yaml_and_shader_lexers(void) {
    ArenaTemp sc = scratch_begin(0, 0);
    SynSpan *sp = arena_push_raw(sc.arena, SynSpan, 512);

    /* UnityYAML tokenization */
    Str uy = STR(
        "%YAML 1.1\n"
        "%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100 stripped\n"
        "GameObject:\n"
        "  m_Name: \"Player\" # main hero\n"
        "  m_IsActive: true\n"
        "  m_Script: {fileID: 11500000, guid: aabbccddeeff00112233445566778899, type: 3}\n"
        "  m_Notes: |-\n"
        "    block scalar line\n"
        "  m_Speed: -12.5\n");
    i32 n = syn_tokenize(uy, SYN_LANG_UNITY_YAML, sp, 512);
    CHECK(n > 15);
    CHECK(w34u_has_span(uy, sp, n, STR("%YAML 1.1"), SYN_PREPROC));
    CHECK(w34u_has_span(uy, sp, n, STR("---"), SYN_PREPROC));
    CHECK(w34u_has_span(uy, sp, n, STR("!u!1"), SYN_TYPE));
    CHECK(w34u_has_span(uy, sp, n, STR("&100"), SYN_FUNC));
    CHECK(w34u_has_span(uy, sp, n, STR("stripped"), SYN_KEYWORD));
    CHECK(w34u_has_span(uy, sp, n, STR("GameObject"), SYN_TYPE));
    CHECK(w34u_has_span(uy, sp, n, STR("m_Name"), SYN_FUNC));
    CHECK(w34u_has_span(uy, sp, n, STR("\"Player\""), SYN_STRING));
    CHECK(w34u_has_span(uy, sp, n, STR("# main hero"), SYN_COMMENT));
    CHECK(w34u_has_span(uy, sp, n, STR("true"), SYN_KEYWORD));
    CHECK(w34u_has_span(uy, sp, n, STR("fileID"), SYN_FUNC));
    CHECK(w34u_has_span(uy, sp, n, STR("11500000"), SYN_NUMBER));
    CHECK(w34u_has_span(uy, sp, n, STR("aabbccddeeff00112233445566778899"), SYN_STRING));
    CHECK(w34u_has_span(uy, sp, n, STR("|-"), SYN_PREPROC));
    CHECK(w34u_has_span(uy, sp, n, STR("block scalar line"), SYN_STRING));
    CHECK(w34u_has_span(uy, sp, n, STR("-12.5"), SYN_NUMBER));

    /* YAML block continuation init_state */
    NoteSynState yst = { SYN_ST_YAML_BLOCK, 3u, 0u, 0u };
    Str ycont = STR("    still inside scalar\n");
    i32 yn = syn_tokenize_ex(ycont, SYN_LANG_YAML, yst, sp, 512);
    CHECK(yn == 1);
    CHECK(w34u_has_span(ycont, sp, yn, STR("still inside scalar"), SYN_STRING));

    /* ShaderLab / HLSL / Compute tokenization */
    Str sh = STR(
        "Shader \"Custom/Lit\" {\n"
        "  Properties {\n"
        "    [MainTexture] _MainTex (\"Albedo\", 2D) = \"white\" {}\n"
        "  }\n"
        "  SubShader {\n"
        "    Pass {\n"
        "      Cull Back\n"
        "      CGPROGRAM\n"
        "      #pragma vertex vert\n"
        "      #include \"UnityCG.cginc\"\n"
        "      /* block comment */\n"
        "      float4 vert(float4 v : POSITION) : SV_Position {\n"
        "        float k = lerp(0.0, 1.0, saturate(v.x));\n"
        "        return UnityObjectToClipPos(v);\n"
        "      }\n"
        "      ENDCG\n"
        "    }\n"
        "  }\n"
        "}\n");
    i32 sn = syn_tokenize(sh, SYN_LANG_SHADER, sp, 512);
    CHECK(sn > 20);
    CHECK(w34u_has_span(sh, sp, sn, STR("Shader"), SYN_KEYWORD));
    CHECK(w34u_has_span(sh, sp, sn, STR("\"Custom/Lit\""), SYN_STRING));
    CHECK(w34u_has_span(sh, sp, sn, STR("Properties"), SYN_KEYWORD));
    CHECK(w34u_has_span(sh, sp, sn, STR("[MainTexture]"), SYN_PREPROC));
    CHECK(w34u_has_span(sh, sp, sn, STR("2D"), SYN_TYPE));
    CHECK(w34u_has_span(sh, sp, sn, STR("SubShader"), SYN_KEYWORD));
    CHECK(w34u_has_span(sh, sp, sn, STR("CGPROGRAM"), SYN_PREPROC));
    CHECK(w34u_has_span(sh, sp, sn, STR("#pragma"), SYN_PREPROC));
    CHECK(w34u_has_span(sh, sp, sn, STR("#include"), SYN_PREPROC));
    CHECK(w34u_has_span(sh, sp, sn, STR("\"UnityCG.cginc\""), SYN_STRING));
    CHECK(w34u_has_span(sh, sp, sn, STR("/* block comment */"), SYN_COMMENT));
    CHECK(w34u_has_span(sh, sp, sn, STR("float4"), SYN_TYPE));
    CHECK(w34u_has_span(sh, sp, sn, STR("POSITION"), SYN_TYPE));
    CHECK(w34u_has_span(sh, sp, sn, STR("SV_Position"), SYN_TYPE));
    CHECK(w34u_has_span(sh, sp, sn, STR("lerp"), SYN_FUNC));
    CHECK(w34u_has_span(sh, sp, sn, STR("saturate"), SYN_FUNC));
    CHECK(w34u_has_span(sh, sp, sn, STR("UnityObjectToClipPos"), SYN_FUNC));
    CHECK(w34u_has_span(sh, sp, sn, STR("ENDCG"), SYN_PREPROC));

    /* Shader SYN_ST_SHADER_CODE_CMT continuation */
    NoteSynState scmt = { SYN_ST_SHADER_CODE_CMT, 1u, 0u, 0u };
    Str sh2 = STR("still comment */ half3 col = normalize(n);\n");
    i32 sn2 = syn_tokenize_ex(sh2, SYN_LANG_SHADER, scmt, sp, 512);
    CHECK(w34u_has_span(sh2, sp, sn2, STR("still comment */"), SYN_COMMENT));
    CHECK(w34u_has_span(sh2, sp, sn2, STR("half3"), SYN_TYPE));
    CHECK(w34u_has_span(sh2, sp, sn2, STR("normalize"), SYN_FUNC));

    scratch_end(sc);
}

static void test_w34_classid_meta_and_links(void) {
    /* ClassID table sortedness & spot checks */
    for (isize i = 1; i < (isize)countof(kUnityClassTable); ++i) {
        CHECK(kUnityClassTable[i - 1].class_id < kUnityClassTable[i].class_id);
    }
    CHECK(str_eq(note_unity_class_name(1), STR("GameObject")));
    CHECK(str_eq(note_unity_class_name(4), STR("Transform")));
    CHECK(str_eq(note_unity_class_name(20), STR("Camera")));
    CHECK(str_eq(note_unity_class_name(21), STR("Material")));
    CHECK(str_eq(note_unity_class_name(114), STR("MonoBehaviour")));
    CHECK(str_eq(note_unity_class_name(115), STR("MonoScript")));
    CHECK(str_eq(note_unity_class_name(224), STR("RectTransform")));
    CHECK(str_eq(note_unity_class_name(1001), STR("PrefabInstance")));
    CHECK(str_eq(note_unity_class_name(2089858483), STR("NavMeshAgent")));
    CHECK(note_unity_class_name(999999).len == 0);

    /* Stacktrace frame parser */
    UnityLogFrame lf = {0};
    Str log1 = STR("PlayerController:Update() (at Assets/Scripts/Player.cs:42)");
    CHECK(note_unity_parse_log_frame(log1, 35, &lf));
    CHECK(str_eq(lf.rel_path, STR("Assets/Scripts/Player.cs")));
    CHECK(lf.line == 42);
    CHECK(lf.col == 0);

    Str log2 = STR("Assets/Scripts/Player.cs(42,15): error CS0103: The name 'foo' does not exist");
    CHECK(note_unity_parse_log_frame(log2, 5, &lf));
    CHECK(str_eq(lf.rel_path, STR("Assets/Scripts/Player.cs")));
    CHECK(lf.line == 42);
    CHECK(lf.col == 15);

    /* Mock Unity project .meta scanning + link tooltips + Ctrl+Click open/jump */
    mock_vfs_reset();
    static const char kPlayerCs[] = "using UnityEngine;\npublic class Player : MonoBehaviour {}\n";
    static const char kPlayerMeta[] =
        "fileFormatVersion: 2\n"
        "guid: 11223344556677889900aabbccddeeff\n"
        "MonoImporter:\n";
    static const char kScene[] =
        "%YAML 1.1\n"
        "%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\n"
        "GameObject:\n"
        "  m_Name: Hero\n"
        "--- !u!4 &400\n"
        "Transform:\n"
        "  m_GameObject: {fileID: 100}\n"
        "--- !u!114 &500\n"
        "MonoBehaviour:\n"
        "  m_GameObject: {fileID: 100}\n"
        "  m_Script: {fileID: 11500000, guid: 11223344556677889900aabbccddeeff, type: 3}\n";
    static const char kLog[] = "Assets/Player.cs(2,5): error CS0103: boom\n";

    CHECK(mock_vfs_put("/uproj/ProjectSettings/TagManager.asset", (const u8 *)"%YAML 1.1\n", 10));
    CHECK(mock_vfs_put("/uproj/Assets/Player.cs", (const u8 *)kPlayerCs, (isize)sizeof(kPlayerCs) - 1));
    CHECK(mock_vfs_put("/uproj/Assets/Player.cs.meta", (const u8 *)kPlayerMeta, (isize)sizeof(kPlayerMeta) - 1));
    CHECK(mock_vfs_put("/uproj/Assets/Main.unity", (const u8 *)kScene, (isize)sizeof(kScene) - 1));
    CHECK(mock_vfs_put("/uproj/Logs/Editor.log", (const u8 *)kLog, (isize)sizeof(kLog) - 1));

    char root[PATH_CAP];
    CHECK(note_unity_find_project_root(STR("/uproj/Assets/Main.unity"), root, PATH_CAP));
    CHECK(cstr_eq(root, "/uproj"));
    CHECK(note_unity_find_project_root(STR("/uproj/Logs/Editor.log"), root, PATH_CAP));
    CHECK(cstr_eq(root, "/uproj"));

    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 1);

    CHECK(note_app_open_path(app, "/uproj/Assets/Main.unity", 0) >= 0);
    NoteTab *sc_tab = note_app_active_tab(app);
    CHECK(sc_tab != 0);
    CHECK(sc_tab->lang == SYN_LANG_UNITY_YAML);

    /* Local &fileID scanner */
    i32 cid = 0;
    CHECK(note_unity_find_file_id_line(&sc_tab->doc, 400, &cid) == 5);
    CHECK(cid == 4);

    /* Hover tooltip for GUID ref & local ref */
    char tip[NOTE_TIP_CAP];
    CHECK(note_links_format_tooltip(
        app, sc_tab, STR("{fileID: 11500000, guid: 11223344556677889900aabbccddeeff, type: 3}"),
        tip, NOTE_TIP_CAP));
    CHECK(str_find(str_from_cstr(tip), STR("Unity Asset")) >= 0);
    CHECK(str_find(str_from_cstr(tip), STR("Assets/Player.cs")) >= 0);
    CHECK(str_find(str_from_cstr(tip), STR("MonoScript")) >= 0);

    CHECK(note_links_format_tooltip(app, sc_tab, STR("{fileID: 400}"), tip, NOTE_TIP_CAP));
    CHECK(str_find(str_from_cstr(tip), STR("Unity Local Ref")) >= 0);
    CHECK(str_find(str_from_cstr(tip), STR("&400")) >= 0);
    CHECK(str_find(str_from_cstr(tip), STR("Transform")) >= 0);

    /* Ctrl+Click on local ref jumps cursor to line 5 (&400) */
    CHECK(note_links_open_target(app, sc_tab, STR("{fileID: 400}")));
    CHECK(doc_line_from_offset(&sc_tab->doc, sc_tab->doc.cursor) == 5);

    /* Ctrl+Click on GUID ref opens Assets/Player.cs */
    CHECK(note_links_open_target(
        app, sc_tab, STR("{fileID: 11500000, guid: 11223344556677889900aabbccddeeff, type: 3}")));
    NoteTab *opened = note_app_active_tab(app);
    CHECK(opened != 0);
    CHECK(cstr_eq(opened->path, "/uproj/Assets/Player.cs"));

    /* Ctrl+Click on Editor.log stacktrace path resolves against project root & jumps to line 2 */
    CHECK(note_app_open_path(app, "/uproj/Logs/Editor.log", 0) >= 0);
    NoteTab *log_tab = note_app_active_tab(app);
    CHECK(log_tab != 0);
    CHECK(log_tab->lang == SYN_LANG_LOG);
    CHECK(note_links_open_target(app, log_tab, STR("Assets/Player.cs(2,5)")));
    NoteTab *cs_tab = note_app_active_tab(app);
    CHECK(cs_tab != 0);
    CHECK(cstr_eq(cs_tab->path, "/uproj/Assets/Player.cs"));
    CHECK(doc_line_from_offset(&cs_tab->doc, cs_tab->doc.cursor) == 1);

    /* Direct memory entry + uppercase normalization + zero-leak free */
    NoteUnityMetaCache *mc = note_unity_meta_ensure(app);
    CHECK(mc != 0);
    UnityMetaH mh = note_unity_meta_index_memory_entry(
        mc, STR("ABCDEF0123456789ABCDEF0123456789"), STR("Assets/Scripts/Enemy.cs"));
    CHECK(unity_meta_h_is_valid(mh));
    CHECK(unity_meta_h_is_valid(note_unity_meta_lookup_cache_only(mc, STR("abcdef0123456789abcdef0123456789"))));
    CHECK(note_unity_meta_ram_bytes(app) > 0);

    note_unity_meta_free(app);
    CHECK(note_unity_meta_ram_bytes(app) == 0);

    note_app_shutdown(app);
    os_mem_free(app);
    mock_vfs_reset();
}

static void test_w34_hierarchy_material_render_and_fold(void) {
    mock_vfs_reset();
    static const char kScene[] =
        "%YAML 1.1\n"
        "%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &10\n"
        "GameObject:\n"
        "  m_Name: Root\n"
        "  m_TagString: Player\n"
        "  m_Layer: 8\n"
        "  m_IsActive: 1\n"
        "--- !u!4 &11\n"
        "Transform:\n"
        "  m_GameObject: {fileID: 10}\n"
        "  m_LocalPosition: {x: 1, y: 2, z: 3}\n"
        "  m_LocalScale: {x: 2, y: 2, z: 2}\n"
        "  m_Father: {fileID: 0}\n"
        "--- !u!1 &20\n"
        "GameObject:\n"
        "  m_Name: ChildA\n"
        "  m_IsActive: 1\n"
        "--- !u!4 &21\n"
        "Transform:\n"
        "  m_GameObject: {fileID: 20}\n"
        "  m_Father: {fileID: 11}\n"
        "--- !u!114 &22\n"
        "MonoBehaviour:\n"
        "  m_GameObject: {fileID: 20}\n"
        "  m_Script: {fileID: 11500000, guid: aabbccddeeff00112233445566778899, type: 3}\n"
        "--- !u!1 &30\n"
        "GameObject:\n"
        "  m_Name: ChildB\n"
        "  m_IsActive: 0\n"
        "--- !u!4 &31\n"
        "Transform:\n"
        "  m_GameObject: {fileID: 30}\n"
        "  m_Father: {fileID: 11}\n";

    static const char kMat[] =
        "%YAML 1.1\n"
        "%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!21 &2100000\n"
        "Material:\n"
        "  m_Name: HeroArmor\n"
        "  m_Shader: {fileID: 4800000, guid: 00112233445566778899aabbccddeeff, type: 3}\n"
        "  m_ShaderKeywords: _EMISSION _METALLICGLOSSMAP\n"
        "  m_CustomRenderQueue: 2000\n"
        "  m_SavedProperties:\n"
        "    m_TexEnvs:\n"
        "    - _MainTex:\n"
        "        m_Texture: {fileID: 2800000, guid: ffeeddccbbaa99887766554433221100, type: 3}\n"
        "        m_Scale: {x: 2, y: 3}\n"
        "        m_Offset: {x: 0.5, y: 0.25}\n"
        "    m_Floats:\n"
        "    - _Metallic: 0.75\n"
        "    - _Smoothness: 0.4\n"
        "    m_Colors:\n"
        "    - _Color: {r: 1, g: 0.5, b: 0.25, a: 0.8}\n";

    static const char kShd[] =
        "Shader \"Test/Fold\" {\n"
        "  SubShader {\n"
        "    Pass {\n"
        "      Cull Off\n"
        "    }\n"
        "  }\n"
        "}\n";

    static const char kYaml[] =
        "server:\n"
        "  host: localhost\n"
        "  port: 8080\n"
        "logging:\n"
        "  level: info\n";

    /* Direct parser assertions for Scene Hierarchy */
    NoteDoc sdoc;
    doc_init(&sdoc);
    doc_set_text_mem(&sdoc, STR(kScene));
    NoteUnityView *suv = (NoteUnityView *)os_mem_calloc(1, sizeof(NoteUnityView));
    CHECK(suv != 0);
    if (suv) {
        note_unity_parse_doc(suv, &sdoc, STR("Assets/Main.unity"));
        CHECK(suv->mode == UVM_HIERARCHY);
        CHECK(suv->go_count == 3);
        CHECK(suv->root_count == 1);
        UnitySceneObj *root_o = &suv->objs[suv->roots[0].v];
        CHECK(cstr_eq(root_o->name, "Root"));
        CHECK(cstr_eq(root_o->tag, "Player"));
        CHECK(root_o->layer == 8);
        CHECK(root_o->child_count == 2);
        CHECK(root_o->pos[0] == 1.0f && root_o->pos[1] == 2.0f && root_o->pos[2] == 3.0f);
        CHECK(root_o->scale[0] == 2.0f);
        UnityObjH c1_h = root_o->first_child;
        CHECK(unity_obj_h_is_valid(c1_h));
        CHECK(cstr_eq(suv->objs[c1_h.v].name, "ChildA"));
        CHECK(suv->objs[c1_h.v].comp_count == 2);
        UnityObjH c2_h = suv->objs[c1_h.v].next_sibling;
        CHECK(unity_obj_h_is_valid(c2_h));
        CHECK(cstr_eq(suv->objs[c2_h.v].name, "ChildB"));
        CHECK(suv->objs[c2_h.v].is_active == 0);
        note_unity_view_destroy(suv);
    }
    doc_free(&sdoc);

    /* Direct parser assertions for .mat Material */
    NoteDoc mdoc;
    doc_init(&mdoc);
    doc_set_text_mem(&mdoc, STR(kMat));
    NoteUnityView *muv = (NoteUnityView *)os_mem_calloc(1, sizeof(NoteUnityView));
    CHECK(muv != 0);
    if (muv) {
        note_unity_parse_doc(muv, &mdoc, STR("Assets/HeroArmor.mat"));
        CHECK(muv->mode == UVM_MATERIAL);
        CHECK(muv->mat != 0);
        if (muv->mat) {
            CHECK(cstr_eq(muv->mat->name, "HeroArmor"));
            CHECK(cstr_eq(muv->mat->shader_guid, "00112233445566778899aabbccddeeff"));
            CHECK(muv->mat->render_queue == 2000);
            CHECK(muv->mat->color_count == 1);
            CHECK(cstr_eq(muv->mat->colors[0].name, "_Color"));
            CHECK(muv->mat->colors[0].rgba[0] == 1.0f && muv->mat->colors[0].rgba[1] == 0.5f);
            CHECK(muv->mat->float_count == 2);
            CHECK(cstr_eq(muv->mat->floats[0].name, "_Metallic"));
            CHECK(muv->mat->floats[0].val == 0.75f);
            CHECK(muv->mat->tex_count == 1);
            CHECK(cstr_eq(muv->mat->texs[0].name, "_MainTex"));
            CHECK(cstr_eq(muv->mat->texs[0].guid, "ffeeddccbbaa99887766554433221100"));
            CHECK(muv->mat->texs[0].scale[0] == 2.0f && muv->mat->texs[0].scale[1] == 3.0f);
        }
        note_unity_view_destroy(muv);
    }
    doc_free(&mdoc);

    /* Headless render smoke test + RAM accounting + Code Folding */
    CHECK(mock_vfs_put("/uvis/Assets/Main.unity", (const u8 *)kScene, (isize)sizeof(kScene) - 1));
    CHECK(mock_vfs_put("/uvis/Assets/Hero.mat", (const u8 *)kMat, (isize)sizeof(kMat) - 1));
    CHECK(mock_vfs_put("/uvis/Assets/Lit.shader", (const u8 *)kShd, (isize)sizeof(kShd) - 1));
    CHECK(mock_vfs_put("/uvis/config.yaml", (const u8 *)kYaml, (isize)sizeof(kYaml) - 1));

    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (app) {
        note_app_init_opts(app, 0, 1);
        u32 *fb = (u32 *)os_mem_calloc((usize)(960 * 600), sizeof(u32));
        CHECK(fb != 0);
        if (fb) {
            SwCanvas cv = {0};
            canvas_init(&cv, fb, 960, 600);
            OS_Input inp = {0};
            inp.focused = 1;
            inp.mouse_in_window = 1;

            /* Render Scene Hierarchy preview */
            CHECK(note_app_open_path(app, "/uvis/Assets/Main.unity", 0) >= 0);
            NoteTab *t_sc = note_app_active_tab(app);
            CHECK(t_sc != 0);
            t_sc->view_id = VIEW_VISUAL_PREVIEW;
            (void)note_app_update_and_render(app, &inp, &cv, 1.0);
            CHECK(note_unity_ram_bytes(app) > 0);

            /* Code folding on UnityYAML (section per --- !u!) */
            note_fold_all(app, t_sc, 1);
            CHECK(note_fold_line_is_hidden(t_sc, 3) == 1);
            note_fold_all(app, t_sc, 0);
            CHECK(note_fold_line_is_hidden(t_sc, 3) == 0);

            /* Render Material preview */
            CHECK(note_app_open_path(app, "/uvis/Assets/Hero.mat", 0) >= 0);
            NoteTab *t_mat = note_app_active_tab(app);
            CHECK(t_mat != 0);
            t_mat->view_id = VIEW_VISUAL_PREVIEW;
            (void)note_app_update_and_render(app, &inp, &cv, 1.2);
            CHECK(note_unity_ram_bytes(app) > 0);

            /* Code folding on .shader (brace) & .yaml (indent) */
            CHECK(note_app_open_path(app, "/uvis/Assets/Lit.shader", 0) >= 0);
            NoteTab *t_sh = note_app_active_tab(app);
            CHECK(t_sh != 0 && t_sh->lang == SYN_LANG_SHADER);
            note_fold_all(app, t_sh, 1);
            CHECK(note_fold_line_is_hidden(t_sh, 1) == 1);

            CHECK(note_app_open_path(app, "/uvis/config.yaml", 0) >= 0);
            NoteTab *t_ym = note_app_active_tab(app);
            CHECK(t_ym != 0 && t_ym->lang == SYN_LANG_YAML);
            note_fold_all(app, t_ym, 1);
            CHECK(note_fold_line_is_hidden(t_ym, 1) == 1);

            /* Clean free -> 0 bytes */
            for (i32 ti = 0; ti < app->tab_count; ++ti) note_unity_view_free(&app->tabs[ti]);
            note_unity_meta_free(app);
            CHECK(note_unity_ram_bytes(app) == 0);
            os_mem_free(fb);
        }
        note_app_shutdown(app);
        os_mem_free(app);
    }
    mock_vfs_reset();
}

static void run_w34_unity_tests(NoteApp *app) {
    (void)app;
    test_w34_unity_ext_and_tables();
    test_w34_yaml_and_shader_lexers();
    test_w34_classid_meta_and_links();
    test_w34_hierarchy_material_render_and_fold();
}
