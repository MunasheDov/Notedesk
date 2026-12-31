#pragma once

/*
 * base_updater.h — Freestanding C11 SHA-256, SemVer Comparison & INI Update Manifest Parser.
 *
 * Reusable across any kit application (zero libc, zero OS headers, zero app types).
 * Supports both HTTP(S) manifest URLs and local/shared filesystem paths so developers
 * can publish updates locally in seconds via `./nob dist` without slow CI pipelines.
 */

#include "base/base_str.h"
#include "base/base_ed25519.h"

enum {
    UPD_VER_CAP        = 32,
    UPD_SHA256_BYTES   = 32,
    UPD_SHA256_HEX_LEN = 64,
    UPD_SHA256_HEX_CAP = 68,
    UPD_SIG_HEX_LEN    = 128,
    UPD_SIG_HEX_CAP    = 132,
    UPD_PUBKEY_HEX_LEN = 64,
    UPD_NOTES_CAP      = 512,
    UPD_CHANGELOG_CAP  = 8192,
    UPD_URL_CAP        = 512,
    UPD_ERR_CAP        = 192,
    UPD_SHA_BLOCK_LEN  = 64,
    UPD_SHA_PAD_LIMIT  = 56,
    UPD_SHA_WORDS      = 64,
    UPD_SHA_STATE_N    = 8,
    UPD_SHA_INIT_WORDS = 16,
    UPD_SEMVER_PARTS   = 3,
    UPD_BITS_PER_BYTE  = 8,
    UPD_HEX_NIBBLE_SH  = 4,
    UPD_HEX_NIBBLE_MSK = 0x0Fu,
    UPD_HEX_DEC_MAX    = 10,
    UPD_PAD_BYTE       = 0x80u,
    UPD_CL_HDR_MIN_LEN = 3,
};

typedef u32 UpdaterStage;
enum {
    UPD_STAGE_IDLE          = 0,
    UPD_STAGE_CHECKING      = 1,
    UPD_STAGE_UP_TO_DATE    = 2,
    UPD_STAGE_AVAILABLE     = 3,
    UPD_STAGE_DOWNLOADING   = 4,
    UPD_STAGE_READY_RESTART = 5,
    UPD_STAGE_ERROR         = 6,
};

typedef struct {
    char version[UPD_VER_CAP];
    char notes[UPD_NOTES_CAP];
    char changelog[UPD_CHANGELOG_CAP];
    char linux_url[UPD_URL_CAP];
    char linux_sha256[UPD_SHA256_HEX_CAP];
    i64  linux_size;
    char win_url[UPD_URL_CAP];
    char win_sha256[UPD_SHA256_HEX_CAP];
    i64  win_size;
    u64  seq;
    i64  expires_unix;
    char sig_ed25519[UPD_SIG_HEX_CAP];
    char delta_from[UPD_VER_CAP];
    char linux_delta_url[UPD_URL_CAP];
    char linux_delta_sha256[UPD_SHA256_HEX_CAP];
    i64  linux_delta_size;
    char win_delta_url[UPD_URL_CAP];
    char win_delta_sha256[UPD_SHA256_HEX_CAP];
    i64  win_delta_size;
} UpdateManifest;

typedef struct {
    UpdaterStage stage;
    char         current_version[UPD_VER_CAP];
    char         available_version[UPD_VER_CAP];
    char         download_url[UPD_URL_CAP];
    char         expected_sha256[UPD_SHA256_HEX_CAP];
    char         staged_path[PATH_CAP];
    char         notes[UPD_NOTES_CAP];
    char         changelog[UPD_CHANGELOG_CAP];
    char         error[UPD_ERR_CAP];
    i64          expected_size;
    b32          delta_available;
    i64          delta_size;
    b32          used_delta;
    u64          manifest_seq;
    b32          sig_verified;
} UpdaterInfo;

/* ---- Pure Freestanding SHA-256 (FIPS 180-4) ---- */

static inline u32 upd_rotr32(u32 x, u32 n) {
    static const u32 kWordBits = 32u;
    return (x >> n) | (x << (kWordBits - n));
}

static inline void upd_sha256_transform(u32 state[UPD_SHA_STATE_N], const u8 blk[UPD_SHA_BLOCK_LEN]) {
    static const u32 kShaK[UPD_SHA_WORDS] = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
        0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
        0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
        0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
        0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
        0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
        0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
        0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
    };
    static const i32 kWOff15 = 15;
    static const i32 kWOff16 = 16;
    static const i32 kWOff7  = 7;
    static const u32 kS0R1 = 7u,  kS0R2 = 18u, kS0Sh = 3u;
    static const u32 kS1R1 = 17u, kS1R2 = 19u, kS1Sh = 10u;
    static const u32 kE0R1 = 2u,  kE0R2 = 13u, kE0R3 = 22u;
    static const u32 kE1R1 = 6u,  kE1R2 = 11u, kE1R3 = 25u;
    static const i32 kIdxA = 0, kIdxB = 1, kIdxC = 2, kIdxD = 3;
    static const i32 kIdxE = 4, kIdxF = 5, kIdxG = 6, kIdxH = 7;
    static const i32 kBytesPerWord = 4;
    static const i32 kByteOff2 = 2, kByteOff3 = 3;

    u32 w[UPD_SHA_WORDS];
    for (i32 i = 0; i < UPD_SHA_INIT_WORDS; ++i) {
        i32 o = i * kBytesPerWord;
        w[i] = ((u32)blk[o] << 24) | ((u32)blk[o + 1] << 16) |
               ((u32)blk[o + kByteOff2] << 8) | (u32)blk[o + kByteOff3];
    }
    for (i32 i = UPD_SHA_INIT_WORDS; i < UPD_SHA_WORDS; ++i) {
        u32 s0 = upd_rotr32(w[i - kWOff15], kS0R1) ^ upd_rotr32(w[i - kWOff15], kS0R2) ^ (w[i - kWOff15] >> kS0Sh);
        u32 s1 = upd_rotr32(w[i - 2], kS1R1) ^ upd_rotr32(w[i - 2], kS1R2) ^ (w[i - 2] >> kS1Sh);
        w[i] = w[i - kWOff16] + s0 + w[i - kWOff7] + s1;
    }

    u32 a = state[kIdxA], b = state[kIdxB], c = state[kIdxC], d = state[kIdxD];
    u32 e = state[kIdxE], f = state[kIdxF], g = state[kIdxG], h = state[kIdxH];
    for (i32 i = 0; i < UPD_SHA_WORDS; ++i) {
        u32 S1 = upd_rotr32(e, kE1R1) ^ upd_rotr32(e, kE1R2) ^ upd_rotr32(e, kE1R3);
        u32 ch = (e & f) ^ ((~e) & g);
        u32 t1 = h + S1 + ch + kShaK[i] + w[i];
        u32 S0 = upd_rotr32(a, kE0R1) ^ upd_rotr32(a, kE0R2) ^ upd_rotr32(a, kE0R3);
        u32 maj = (a & b) ^ (a & c) ^ (b & c);
        u32 t2 = S0 + maj;
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }
    state[kIdxA] += a;
    state[kIdxB] += b;
    state[kIdxC] += c;
    state[kIdxD] += d;
    state[kIdxE] += e;
    state[kIdxF] += f;
    state[kIdxG] += g;
    state[kIdxH] += h;
}

static inline void upd_sha256_bytes(const u8 *data, usize len, u8 out_digest[UPD_SHA256_BYTES]) {
    static const u32 kInit[UPD_SHA_STATE_N] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u,
    };
    static const i32 kLenBytes = 8;
    static const i32 kWordBytes = 4;

    u32 st[UPD_SHA_STATE_N];
    mem_copy(st, kInit, sizeof(st));

    usize off = 0u;
    while (len - off >= (usize)UPD_SHA_BLOCK_LEN) {
        upd_sha256_transform(st, data + off);
        off += (usize)UPD_SHA_BLOCK_LEN;
    }

    u8 tail[UPD_SHA_BLOCK_LEN];
    mem_zero(tail, sizeof(tail));
    usize rem = len - off;
    if (rem > 0u && data) mem_copy(tail, data + off, rem);
    tail[rem] = UPD_PAD_BYTE;
    if (rem >= (usize)UPD_SHA_PAD_LIMIT) {
        upd_sha256_transform(st, tail);
        mem_zero(tail, sizeof(tail));
    }
    u64 bit_len = (u64)len * (u64)UPD_BITS_PER_BYTE;
    for (i32 i = 0; i < kLenBytes; ++i) {
        u32 sh = (u32)((kLenBytes - 1 - i) * UPD_BITS_PER_BYTE);
        tail[UPD_SHA_PAD_LIMIT + i] = (u8)((bit_len >> sh) & BYTE_MASK);
    }
    upd_sha256_transform(st, tail);

    isize p = 0;
    for (i32 i = 0; i < UPD_SHA_STATE_N; ++i) {
        u32 v = st[i];
        for (i32 b = 0; b < kWordBytes; ++b) {
            out_digest[p++] = (u8)((v >> ((kWordBytes - 1 - b) * UPD_BITS_PER_BYTE)) & BYTE_MASK);
        }
    }
}

static inline void upd_sha256_hex(const u8 *data, usize len, char out_hex[UPD_SHA256_HEX_CAP]) {
    static const char kHex[] = "0123456789abcdef";
    u8 digest[UPD_SHA256_BYTES];
    upd_sha256_bytes(data, len, digest);
    isize p = 0;
    for (i32 i = 0; i < UPD_SHA256_BYTES; ++i) {
        u8 byte = digest[i];
        out_hex[p++] = kHex[(byte >> UPD_HEX_NIBBLE_SH) & UPD_HEX_NIBBLE_MSK];
        out_hex[p++] = kHex[byte & UPD_HEX_NIBBLE_MSK];
    }
    out_hex[p] = 0;
}

static inline b32 upd_sha256_is_valid_hex(const char *hex) {
    if (!hex) return 0;
    isize n = 0;
    while (hex[n]) {
        if (!ascii_is_xdigit((u8)hex[n])) return 0;
        n++;
        if (n > UPD_SHA256_HEX_LEN) return 0;
    }
    return n == UPD_SHA256_HEX_LEN;
}

/* ---- SemVer Comparison ("MAJOR.MINOR.PATCH", ignores optional leading 'v') ---- */

static inline i32 upd_semver_cmp(const char *a, const char *b) {
    Str sa = str_trim(str_from_cstr(a));
    Str sb = str_trim(str_from_cstr(b));
    if (sa.len > 0 && (sa.data[0] == 'v' || sa.data[0] == 'V')) sa = str_slice(sa, 1, sa.len);
    if (sb.len > 0 && (sb.data[0] == 'v' || sb.data[0] == 'V')) sb = str_slice(sb, 1, sb.len);

    for (i32 part = 0; part < UPD_SEMVER_PARTS; ++part) {
        Cut ca = str_cut(sa, '.');
        Cut cb = str_cut(sb, '.');
        i64 va = 0;
        i64 vb = 0;
        if (ca.head.len > 0) str_parse_i64(ca.head, &va);
        if (cb.head.len > 0) str_parse_i64(cb.head, &vb);
        if (va != vb) return (va < vb) ? -1 : 1;
        sa = ca.ok ? ca.tail : STR_EMPTY;
        sb = cb.ok ? cb.tail : STR_EMPTY;
    }
    return 0;
}

/* ---- INI Update Manifest Parser ---- */

static inline b32 upd_parse_u64(Str s, u64 *out) {
    s = str_trim(s);
    if (s.len <= 0) return 0;
    u64 acc = 0u;
    for (isize i = 0; i < s.len; ++i) {
        if (!ascii_is_digit(s.data[i])) return 0;
        u64 d = (u64)(s.data[i] - '0');
        if (acc > (U64_MAX - d) / (u64)UPD_HEX_DEC_MAX) return 0;
        acc = acc * (u64)UPD_HEX_DEC_MAX + d;
    }
    if (out) *out = acc;
    return 1;
}

static inline b32 upd_manifest_parse(Str text, UpdateManifest *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    b32 in_changelog = 0;
    b32 in_other_section = 0;
    isize cl_len = 0;
    Str rem = text;
    while (rem.len > 0) {
        Cut ln = str_cut(rem, '\n');
        rem = ln.ok ? ln.tail : STR_EMPTY;
        Str raw = ln.head;
        if (raw.len > 0 && raw.data[raw.len - 1] == '\r') raw.len--;
        Str line = str_trim(raw);
        if (in_changelog) {
            if (line.len > 2 && line.data[0] == '[' && line.data[line.len - 1] == ']') {
                in_changelog = str_eq_nocase(line, STR("[changelog]")) ? 1 : 0;
                in_other_section = in_changelog ? 0 : 1;
                continue;
            }
            if (cl_len == 0 && line.len == 0) continue;
            isize need = raw.len + (cl_len > 0 ? 1 : 0);
            if (cl_len + need >= UPD_CHANGELOG_CAP) break;
            if (cl_len > 0) out->changelog[cl_len++] = '\n';
            if (raw.len > 0) {
                mem_copy(out->changelog + cl_len, raw.data, (usize)raw.len);
                cl_len += raw.len;
            }
            out->changelog[cl_len] = 0;
            continue;
        }
        if (line.len == 0 || line.data[0] == '#' || line.data[0] == ';') continue;
        if (line.data[0] == '[') {
            if (str_eq_nocase(line, STR("[changelog]"))) {
                in_changelog = 1;
                in_other_section = 0;
            } else {
                in_other_section = 1;
            }
            continue;
        }
        if (in_other_section) continue;
        Cut kv = str_cut(line, '=');
        if (!kv.ok) continue;
        Str key = str_trim(kv.head);
        Str val = str_trim(kv.tail);
        i64 iv = 0;
        u64 uv = 0u;
        if (str_eq(key, STR("version"))) cstr_copy(out->version, (isize)sizeof(out->version), val);
        else if (str_eq(key, STR("notes"))) cstr_copy(out->notes, (isize)sizeof(out->notes), val);
        else if (str_eq(key, STR("linux_url"))) cstr_copy(out->linux_url, (isize)sizeof(out->linux_url), val);
        else if (str_eq(key, STR("linux_sha256"))) cstr_copy(out->linux_sha256, (isize)sizeof(out->linux_sha256), val);
        else if (str_eq(key, STR("linux_size")) && str_parse_i64(val, &iv) && iv > 0) out->linux_size = iv;
        else if (str_eq(key, STR("win_url"))) cstr_copy(out->win_url, (isize)sizeof(out->win_url), val);
        else if (str_eq(key, STR("win_sha256"))) cstr_copy(out->win_sha256, (isize)sizeof(out->win_sha256), val);
        else if (str_eq(key, STR("win_size")) && str_parse_i64(val, &iv) && iv > 0) out->win_size = iv;
        else if (str_eq(key, STR("seq")) && upd_parse_u64(val, &uv)) out->seq = uv;
        else if (str_eq(key, STR("expires_unix")) && str_parse_i64(val, &iv) && iv > 0) out->expires_unix = iv;
        else if (str_eq(key, STR("sig_ed25519"))) cstr_copy(out->sig_ed25519, (isize)sizeof(out->sig_ed25519), val);
        else if (str_eq(key, STR("delta_from"))) cstr_copy(out->delta_from, (isize)sizeof(out->delta_from), val);
        else if (str_eq(key, STR("linux_delta_url"))) cstr_copy(out->linux_delta_url, (isize)sizeof(out->linux_delta_url), val);
        else if (str_eq(key, STR("linux_delta_sha256"))) cstr_copy(out->linux_delta_sha256, (isize)sizeof(out->linux_delta_sha256), val);
        else if (str_eq(key, STR("linux_delta_size")) && str_parse_i64(val, &iv) && iv > 0) out->linux_delta_size = iv;
        else if (str_eq(key, STR("win_delta_url"))) cstr_copy(out->win_delta_url, (isize)sizeof(out->win_delta_url), val);
        else if (str_eq(key, STR("win_delta_sha256"))) cstr_copy(out->win_delta_sha256, (isize)sizeof(out->win_delta_sha256), val);
        else if (str_eq(key, STR("win_delta_size")) && str_parse_i64(val, &iv) && iv > 0) out->win_delta_size = iv;
    }
    while (cl_len > 0 && (out->changelog[cl_len - 1] == '\n' || out->changelog[cl_len - 1] == ' ')) {
        out->changelog[--cl_len] = 0;
    }
    return out->version[0] != 0;
}

/* Parses a markdown release heading ("## v0.1.7 (2026-12-29)" or "## [0.1.7] - ...").
 * Returns 1 if line is a version heading, extracting its SemVer into out_ver and clean label into out_label. */
static inline b32 upd_changelog_parse_header(Str line, char out_ver[UPD_VER_CAP], Str *out_label) {
    Str s = str_trim(line);
    if (s.len < UPD_CL_HDR_MIN_LEN || s.data[0] != '#' || s.data[1] != '#') return 0;
    isize p = 2;
    while (p < s.len && s.data[p] == '#') p++;
    Str rest = str_trim(str_slice(s, p, s.len));
    if (rest.len == 0) return 0;
    if (out_label) *out_label = rest;

    Str tok = rest;
    if (tok.len > 0 && tok.data[0] == '[') tok = str_slice(tok, 1, tok.len);
    if (tok.len > 0 && (tok.data[0] == 'v' || tok.data[0] == 'V')) tok = str_slice(tok, 1, tok.len);
    isize vend = 0;
    while (vend < tok.len && ((tok.data[vend] >= '0' && tok.data[vend] <= '9') || tok.data[vend] == '.')) {
        vend++;
    }
    if (vend == 0 || !ascii_is_digit(tok.data[0])) return 0;
    if (out_ver) cstr_copy(out_ver, UPD_VER_CAP, str_slice(tok, 0, vend));
    return 1;
}

/* Resolves relative binary URL/path against manifest URL or local directory path. */
static inline void upd_resolve_asset_ref(const char *manifest_ref, const char *asset_ref,
                                         char *out, isize out_cap) {
    if (!out || out_cap <= 0) return;
    out[0] = 0;
    if (!asset_ref || !asset_ref[0]) return;
    if (str_url_is_http(asset_ref) || asset_ref[0] == '/' ||
        (asset_ref[1] == ':' && (asset_ref[2] == '\\' || asset_ref[2] == '/'))) {
        cstr_copy_cstr(out, out_cap, asset_ref);
        return;
    }
    if (!manifest_ref || !manifest_ref[0]) {
        cstr_copy_cstr(out, out_cap, asset_ref);
        return;
    }
    const char *s1 = cstr_find_last_char(manifest_ref, '/');
    const char *s2 = cstr_find_last_char(manifest_ref, '\\');
    const char *sep = (s1 && (!s2 || s1 > s2)) ? s1 : s2;
    if (!sep) {
        cstr_copy_cstr(out, out_cap, asset_ref);
        return;
    }
    isize plen = (isize)(sep - manifest_ref) + 1;
    cstr_fmt(out, out_cap, "%.*s%s", (i32)plen, manifest_ref, asset_ref);
}

/* ---- TUF-Lite Security Policy: URL Safety, Ed25519 Verification, Rollback/Freeze Guards ---- */

static inline b32 upd_url_ref_safe(const char *ref) {
    if (!ref || !ref[0]) return 0;
    isize len = cstr_len(ref);
    if (len > UPD_URL_CAP) return 0;
    for (isize i = 0; i < len; ++i) {
        u8 c = (u8)ref[i];
        if (c <= ASCII_SPACE || c == ASCII_DEL || c == '\\') return 0;
        if (c == '.' && i + 1 < len && ref[i + 1] == '.') return 0;
    }
    if (str_url_is_http(ref)) return 1;
    if (ref[0] == '/') return 0;
    for (isize i = 0; i < len; ++i) {
        if (ref[i] == ':') return 0;
    }
    return 1;
}

static inline b32 upd_manifest_verify_sig(Str raw_manifest, const char *pubkey_hex,
                                          b32 *out_verified, char *err, isize err_cap) {
    if (out_verified) *out_verified = 0;
    if (err && err_cap > 0) err[0] = 0;
    if (!pubkey_hex || !pubkey_hex[0]) return 1;

    u8 pk[ED_PK_BYTES];
    if (!ed25519_hex_to_bytes(pubkey_hex, cstr_len(pubkey_hex), pk, ED_PK_BYTES)) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Invalid updater Ed25519 public key");
        return 0;
    }

    Cut ln = str_cut(raw_manifest, '\n');
    if (!ln.ok) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Manifest missing sig_ed25519 header");
        return 0;
    }
    Str first = ln.head;
    if (first.len > 0 && first.data[first.len - 1] == '\r') first.len--;
    Cut kv = str_cut(first, '=');
    if (!kv.ok || !str_eq(str_trim(kv.head), STR("sig_ed25519"))) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Manifest first line must be sig_ed25519");
        return 0;
    }
    Str sig_hex = str_trim(kv.tail);
    u8 sig[ED_SIG_BYTES];
    if (sig_hex.len != UPD_SIG_HEX_LEN ||
        !ed25519_hex_to_bytes(sig_hex.cdata, sig_hex.len, sig, ED_SIG_BYTES)) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Malformed sig_ed25519 value");
        return 0;
    }
    if (!ed25519_verify(sig, pk, ln.tail.data, (usize)ln.tail.len)) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Manifest Ed25519 signature invalid");
        return 0;
    }
    if (out_verified) *out_verified = 1;
    return 1;
}

static inline b32 upd_manifest_check_policy(const UpdateManifest *mf, u64 last_seen_seq,
                                            i64 now_unix, char *err, isize err_cap) {
    if (err && err_cap > 0) err[0] = 0;
    if (!mf) return 0;
    if (mf->seq > 0u && last_seen_seq > 0u && mf->seq < last_seen_seq) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Manifest rollback rejected (seq)");
        return 0;
    }
    if (mf->expires_unix > 0 && now_unix > 0 && now_unix > mf->expires_unix) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Manifest expired (freeze protection)");
        return 0;
    }
    return 1;
}
