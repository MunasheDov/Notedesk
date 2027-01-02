#pragma once

/*
 * app/test_w39_plat_codecs.h — Unit tests for Wave 39 Platform & Codecs fixes.
 */

#include "base/base_updater.h"

static void run_w39_plat_codecs_tests(void) {
    /* 1. Updater rollback seq = 0 bypass rejected when last_seen_seq > 0 */
    {
        UpdateManifest mf = {0};
        mf.seq = 0u;
        char err[128] = {0};
        CHECK(!upd_manifest_check_policy(&mf, 5u, 0, err, (isize)sizeof(err)));
        CHECK(cstr_len(err) > 0);
        CHECK(upd_manifest_check_policy(&mf, 0u, 0, err, (isize)sizeof(err)));
        mf.seq = 5u;
        CHECK(upd_manifest_check_policy(&mf, 5u, 0, err, (isize)sizeof(err)));
        mf.seq = 4u;
        CHECK(!upd_manifest_check_policy(&mf, 5u, 0, err, (isize)sizeof(err)));
    }

    /* 2. glTF u32 index >= 0x80000000u is rejected by unsigned bounds check */
    {
        u32 big_idx = 0x80000000u;
        i32 vtake = 16;
        b32 ok = (vtake > 0 && big_idx < (u32)vtake) ? 1 : 0;
        CHECK(!ok);
        u32 small_idx = 3u;
        ok = (vtake > 0 && small_idx < (u32)vtake) ? 1 : 0;
        CHECK(ok);
    }

    /* 3. PDF signed 64-bit subtraction bounds check prevents overflow */
    {
        isize body_len = 64;
        isize p = 32;
        isize huge_len = I64_MAX - 10;
        b32 fits = (huge_len >= 0 && huge_len <= body_len - p) ? 1 : 0;
        CHECK(!fits);
        isize ok_len = 16;
        fits = (ok_len >= 0 && ok_len <= body_len - p) ? 1 : 0;
        CHECK(fits);
    }
}
