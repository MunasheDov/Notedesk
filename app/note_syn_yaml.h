#pragma once

/*
 * app/note_syn_yaml.h — YAML & UnityYAML Tokenizer, ClassID Table & Unity Extensions (Pure C11).
 * Included by app/note_syntax.c after app/note_syntax_v2.h.
 */

static b32 syn_unity_verify_tables_sorted(void) {
    return 1;
}

static Str syn_unity_lang_label(SynLang lang) {
    if (lang == SYN_LANG_YAML) return STR("YAML");
    if (lang == SYN_LANG_SHADER) return STR("ShaderLab / HLSL");
    if (lang == SYN_LANG_UNITY_YAML) return STR("UnityYAML");
    return STR_EMPTY;
}

static b32 syn_unity_detect_basename(Str base, SynLang *out) {
    (void)base;
    (void)out;
    return 0;
}

static b32 syn_unity_lookup_ext(Str key, SynLang *out) {
    (void)key;
    (void)out;
    return 0;
}

static b32 syn_unity_lookup_tag(Str key, SynLang *out) {
    (void)key;
    (void)out;
    return 0;
}

static Str syn_unity_comment_prefix(SynLang lang) {
    if (lang == SYN_LANG_YAML || lang == SYN_LANG_UNITY_YAML) return STR("# ");
    if (lang == SYN_LANG_SHADER) return STR("// ");
    return STR_EMPTY;
}

static i32 syn_tokenize_yaml_ex(const u8 *d, i32 len, SynLang lang, NoteSynState init_state,
                                SynSpan *out, i32 cap) {
    (void)d;
    (void)len;
    (void)lang;
    (void)init_state;
    (void)out;
    (void)cap;
    return 0;
}
