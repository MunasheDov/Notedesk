#pragma once

/*
 * app/note_syn_shader.h — Unity ShaderLab, HLSL, Cg & Compute Shader Tokenizer (Pure C11).
 * Included by app/note_syntax.c after app/note_syn_yaml.h.
 * Zero libc/POSIX headers, zero recursion, Power-of-Ten bounded loops, Win64 stack-safe.
 */

enum {
    SYN_SHD_2D_LEN      = 2,
    SYN_SHD_2DARR_LEN   = 7,
    SYN_SHD_INC_LEN     = 7,
    SYN_SHD_MAX_ATTR_LN = 256,
};

/* ---- Strictly ASCII-Sorted ShaderLab, HLSL/Cg & Compute Wordlists ---- */

static const char kKwShaderLab[] =
    "AlphaToMask BindChannels Blend BlendOp CGINCLUDE CGPROGRAM Category Color ColorMask"
    " Conservative Cull CustomEditor CustomEditorForRenderPipeline Dependency ENDCG ENDHLSL"
    " Fallback Fog GrabPass HLSLINCLUDE HLSLPROGRAM LOD Lighting Material Name Offset"
    " PackageRequirements Pass Properties SeparateSpecular SetTexture Shader Stencil SubShader"
    " Tags UsePass ZClip ZTest ZWrite";

static const char kKwHlsl[] =
    "BlendState Buffer ComputeShader DepthStencilState DomainShader GeometryShader HullShader"
    " PixelShader RasterizerState VertexShader break case cbuffer centroid const continue"
    " default discard do else export extern false for groupshared if in inline inout linear"
    " namespace nointerpolation noperspective numthreads out packoffset precise register return"
    " row_major sample shared static struct switch tbuffer technique technique10 technique11"
    " template this true typedef uniform unorm volatile while";

static const char kTyHlsl[] =
    "AppendStructuredBuffer ByteAddressBuffer COLOR COLOR0 COLOR1 Cube CubeArray Float Int"
    " NORMAL POSITION RWByteAddressBuffer RWStructuredBuffer RWTexture2D RWTexture2DArray"
    " RWTexture3D Range SV_Depth SV_DispatchThreadID SV_GroupID SV_GroupIndex SV_GroupThreadID"
    " SV_InstanceID SV_IsFrontFace SV_Position SV_PrimitiveID SV_RenderTargetArrayIndex"
    " SV_SampleIndex SV_Target SV_Target0 SV_Target1 SV_Target2 SV_Target3 SV_Target4"
    " SV_Target5 SV_Target6 SV_Target7 SV_VertexID SamplerComparisonState SamplerState"
    " StructuredBuffer SurfaceOutput SurfaceOutputStandard SurfaceOutputStandardSpecular"
    " TANGENT TEXCOORD TEXCOORD0 TEXCOORD1 TEXCOORD2 TEXCOORD3 TEXCOORD4 TEXCOORD5 TEXCOORD6"
    " TEXCOORD7 Texture2D Texture2DArray Texture3D TextureCube TextureCubeArray VFACE VPOS"
    " Vector appdata_base appdata_full appdata_img appdata_tan bool bool2 bool3 bool4 double"
    " double2 double3 double4 fixed fixed2 fixed2x2 fixed3 fixed3x3 fixed4 fixed4x4 float"
    " float2 float2x2 float2x3 float2x4 float3 float3x2 float3x3 float3x4 float4 float4x2"
    " float4x3 float4x4 half half2 half2x2 half3 half3x3 half4 half4x4 int int2 int3 int4"
    " matrix min10float min12int min16float min16int min16uint sampler sampler2D sampler3D"
    " samplerCUBE uint uint2 uint3 uint4 vector void";

static const char kFnHlsl[] =
    "CBUFFER_END CBUFFER_START SAMPLER SAMPLE_TEXTURE2D SAMPLE_TEXTURE2D_LOD SAMPLE_TEXTURECUBE"
    " TEXTURE2D TEXTURE2D_ARRAY TEXTURE3D TEXTURECUBE UNITY_INITIALIZE_OUTPUT UNITY_MATRIX_I_V"
    " UNITY_MATRIX_M UNITY_MATRIX_MV UNITY_MATRIX_MVP UNITY_MATRIX_P UNITY_MATRIX_V"
    " UNITY_MATRIX_VP UNITY_SETUP_INSTANCE_ID UNITY_TRANSFER_INSTANCE_ID UnityObjectToClipPos"
    " UnityObjectToWorldNormal abs acos all any asfloat asin asint asuint atan atan2 ceil"
    " clamp clip cos cosh countbits cross ddx ddx_coarse ddx_fine ddy ddy_coarse ddy_fine"
    " degrees determinant distance dot exp exp2 faceforward firstbithigh firstbitlow floor fma"
    " fmod frac frexp fwidth isfinite isinf isnan ldexp length lerp lit log log10 log2 mad max"
    " min modf mul normalize pow radians rcp reflect refract reversebits round rsqrt saturate"
    " sign sin sincos sinh smoothstep sqrt step tan tanh tex2D tex2Dgrad tex2Dlod tex2Dproj"
    " tex3D texCUBE transpose trunc";

static b32 syn_shader_verify_tables_sorted(void) {
    SynWordList sl = SYN_UNITY_WLIST(kKwShaderLab);
    SynWordList kw = SYN_UNITY_WLIST(kKwHlsl);
    SynWordList ty = SYN_UNITY_WLIST(kTyHlsl);
    SynWordList fn = SYN_UNITY_WLIST(kFnHlsl);
    return syn_list_is_sorted(sl) && syn_list_is_sorted(kw) &&
           syn_list_is_sorted(ty) && syn_list_is_sorted(fn);
}

static b32 syn_shader_is_code_enter(const u8 *w, i32 wlen) {
    return (syn_cmp_word(w, wlen, "CGPROGRAM", 0) == 0 ||
            syn_cmp_word(w, wlen, "HLSLPROGRAM", 0) == 0 ||
            syn_cmp_word(w, wlen, "CGINCLUDE", 0) == 0 ||
            syn_cmp_word(w, wlen, "HLSLINCLUDE", 0) == 0) ? 1 : 0;
}

static b32 syn_shader_is_code_exit(const u8 *w, i32 wlen) {
    return (syn_cmp_word(w, wlen, "ENDCG", 0) == 0 ||
            syn_cmp_word(w, wlen, "ENDHLSL", 0) == 0) ? 1 : 0;
}

static i32 syn_shader_try_attr(const u8 *d, i32 len, i32 start) {
    if (start + 2 >= len || d[start] != '[' || !syn_is_ident_start(d[start + 1])) return IDX_NONE;
    i32 p = start + 1;
    i32 depth = 1;
    i32 lim = i32_min(len, start + SYN_SHD_MAX_ATTR_LN);
    for (i32 s = 0; s < SYN_SHD_MAX_ATTR_LN && p < lim && depth > 0; ++s) {
        u8 c = d[p];
        if (c == '\n' || c == '\r') return IDX_NONE;
        if (c == '"') {
            p = syn_scan_quoted(d, lim, p, '"', 0, 1);
            continue;
        }
        if (c == '[') depth++;
        else if (c == ']') depth--;
        p++;
    }
    return (depth == 0) ? p : IDX_NONE;
}

static i32 syn_shader_try_tex_type(const u8 *d, i32 len, i32 i) {
    if (i + SYN_SHD_2DARR_LEN <= len &&
        syn_cmp_word(d + i, SYN_SHD_2DARR_LEN, "2DArray", 0) == 0 &&
        syn_is_word_boundary(d, len, i, i + SYN_SHD_2DARR_LEN)) {
        return i + SYN_SHD_2DARR_LEN;
    }
    if (i + SYN_SHD_2D_LEN <= len &&
        (syn_cmp_word(d + i, SYN_SHD_2D_LEN, "2D", 0) == 0 ||
         syn_cmp_word(d + i, SYN_SHD_2D_LEN, "3D", 0) == 0) &&
        syn_is_word_boundary(d, len, i, i + SYN_SHD_2D_LEN)) {
        return i + SYN_SHD_2D_LEN;
    }
    return IDX_NONE;
}

static i32 syn_tokenize_shader_ex(const u8 *d, i32 len, NoteSynState init_state,
                                  SynSpan *out, i32 cap) {
    if (!d || len <= 0 || !out || cap <= 0) return 0;
    SynWordList sl_kw = SYN_UNITY_WLIST(kKwShaderLab);
    SynWordList hl_kw = SYN_UNITY_WLIST(kKwHlsl);
    SynWordList hl_ty = SYN_UNITY_WLIST(kTyHlsl);
    SynWordList hl_fn = SYN_UNITY_WLIST(kFnHlsl);

    i32 out_n = 0;
    i32 i = 0;
    b32 in_code = (init_state.mode == SYN_ST_SHADER_CODE ||
                   init_state.mode == SYN_ST_SHADER_CODE_CMT) ? 1 : 0;

    if (init_state.mode == SYN_ST_BLOCK_CMT || init_state.mode == SYN_ST_SHADER_CODE_CMT) {
        i32 ce = syn_scan_delim2(d, len, 0, '*', '/');
        syn_push_span(out, &out_n, cap, 0, ce, SYN_COMMENT, len);
        i = ce;
        if (i >= len || out_n >= cap) return out_n;
    }

    b32 at_line_start = (i == 0) ? 1 : 0;

    for (i32 iter = 0; iter < len && i < len && out_n < cap; ++iter) {
        i32 prev = i;
        u8 c = d[i];

        if (c == '\n') {
            at_line_start = 1;
            i++;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r') {
            i++;
            continue;
        }

        if (c == '/' && i + 1 < len && d[i + 1] == '/') {
            i32 e = syn_scan_to_eol(d, len, i + 2);
            syn_push_span(out, &out_n, cap, i, e, SYN_COMMENT, len);
            i = e;
            at_line_start = 0;
        } else if (c == '/' && i + 1 < len && d[i + 1] == '*') {
            i32 e = syn_scan_delim2(d, len, i + 2, '*', '/');
            syn_push_span(out, &out_n, cap, i, e, SYN_COMMENT, len);
            i = e;
            at_line_start = 0;
        } else if (c == '#' && at_line_start) {
            i32 p = i + 1;
            while (p < len && (d[p] == ' ' || d[p] == '\t')) p++;
            i32 w0 = p;
            for (i32 s = 0; s < SYN_MAX_IDENT_LEN && p < len && (ascii_is_alnum(d[p]) || d[p] == '_'); ++s) p++;
            syn_push_span(out, &out_n, cap, i, p, SYN_PREPROC, len);
            if ((p - w0) == SYN_SHD_INC_LEN && syn_cmp_word(d + w0, p - w0, "include", 0) == 0) {
                while (p < len && (d[p] == ' ' || d[p] == '\t')) p++;
                if (p < len && (d[p] == '<' || d[p] == '"')) {
                    u8 end_ch = (d[p] == '<') ? '>' : '"';
                    i32 a0 = p++;
                    for (i32 s = 0; s < len && p < len && d[p] != end_ch && d[p] != '\n'; ++s) p++;
                    if (p < len && d[p] == end_ch) p++;
                    syn_push_span(out, &out_n, cap, a0, p, SYN_STRING, len);
                }
            }
            i = p;
            at_line_start = 0;
        } else if (c == '[' && at_line_start) {
            i32 ae = syn_shader_try_attr(d, len, i);
            if (ae > i) {
                syn_push_span(out, &out_n, cap, i, ae, SYN_PREPROC, len);
                i = ae;
            } else {
                i++;
                at_line_start = 0;
            }
        } else if (c == '"') {
            i32 e = syn_scan_quoted(d, len, i, '"', 0, 1);
            syn_push_span(out, &out_n, cap, i, e, SYN_STRING, len);
            i = e;
            at_line_start = 0;
        } else if (c == '\'') {
            i32 e = syn_scan_quoted(d, len, i, '\'', 0, 1);
            syn_push_span(out, &out_n, cap, i, e, SYN_STRING, len);
            i = e;
            at_line_start = 0;
        } else if (!in_code && (c == '2' || c == '3')) {
            i32 te = syn_shader_try_tex_type(d, len, i);
            if (te > i) {
                syn_push_span(out, &out_n, cap, i, te, SYN_TYPE, len);
                i = te;
            } else {
                i32 ne = syn_scan_number(d, len, i, 0);
                syn_push_span(out, &out_n, cap, i, ne, SYN_NUMBER, len);
                i = ne;
            }
            at_line_start = 0;
        } else if (ascii_is_digit(c) || (c == '.' && i + 1 < len && ascii_is_digit(d[i + 1]))) {
            i32 n0 = i;
            if (c == '.') i++;
            i = syn_scan_number(d, len, i, 0);
            syn_push_span(out, &out_n, cap, n0, i, SYN_NUMBER, len);
            at_line_start = 0;
        } else if (syn_is_ident_start(c)) {
            i32 w0 = i;
            for (i32 s = 0; s < len && i < len && (ascii_is_alnum(d[i]) || d[i] == '_'); ++s) i++;
            i32 wlen = i - w0;
            SynTokKind kind = SYN_PLAIN;
            if (syn_shader_is_code_enter(d + w0, wlen)) {
                kind = SYN_PREPROC;
                in_code = 1;
            } else if (syn_shader_is_code_exit(d + w0, wlen)) {
                kind = SYN_PREPROC;
                in_code = 0;
            } else if (!in_code && syn_wlist_contains(sl_kw, d + w0, wlen, 0)) {
                kind = SYN_KEYWORD;
            } else if (syn_wlist_contains(hl_kw, d + w0, wlen, 0)) {
                kind = SYN_KEYWORD;
            } else if (syn_wlist_contains(hl_ty, d + w0, wlen, 0)) {
                kind = SYN_TYPE;
            } else if (syn_wlist_contains(hl_fn, d + w0, wlen, 0)) {
                kind = SYN_FUNC;
            } else {
                i32 p = i;
                while (p < len && (d[p] == ' ' || d[p] == '\t')) p++;
                if (p < len && d[p] == '(') kind = SYN_FUNC;
            }
            syn_push_span(out, &out_n, cap, w0, i, kind, len);
            at_line_start = 0;
        } else {
            i++;
            at_line_start = 0;
        }

        if (i <= prev) i = prev + 1;
    }

    return out_n;
}
