// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L01_P01_CRUST_TOPOLOGY_HPP
#define FB_S01_L01_P01_CRUST_TOPOLOGY_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 01 (温暖生命圏): 第1幕 [L01-P01] 全球プレート運動・大陸棚アイソスタシー・有機地殻形成
// =============================================================================

inline float smoothstep_l01_p01(float edge0, float edge1, float x) noexcept {
    if (edge1 <= edge0) {
        return (x >= edge1) ? 1.0f : 0.0f;
    }
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float lerpf_l01_p01(float a, float b, float t) noexcept {
    return a + (b - a) * std::clamp(t, 0.0f, 1.0f);
}

inline void execute_terran_crust_topology_s01_l01_p01_fb(
    const TerranRuleSheetST& sheet,
    const CelestialSimConfigST& cfg,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x10101010ULL);
    const int32_t plate_count = 14;
    const float vigor = std::clamp(cfg.tectonic_vigor, 0.25f, 3.0f);
    const float sea_off = cfg.initial_sea_level_m;

    float px[14], py[14], pz[14];
    float vx[14], vy[14], vz[14];
    bool  is_continental[14];

    // バランス配置 5大陸プレート + 9海洋プレート (全シードで複数大陸＋広域外洋＋多島海を保証)
    static constexpr float BASE_PLATE_U[14] = {
        +0.52f, -0.44f, +0.62f, +0.02f, -0.46f,
        +0.50f, -0.35f, +0.22f, -0.30f, -0.25f, +0.16f, +0.86f, +0.86f, -0.80f
    };
    static constexpr float BASE_PLATE_LON_DEG[14] = {
          0.0f,  36.0f, 168.0f, 134.0f, 250.0f,
         84.0f,  88.0f, 298.0f, 316.0f, 194.0f, 238.0f,  70.0f, 250.0f, 160.0f
    };
    static constexpr float DEG2RAD_F = 0.0174532925f;
    const float lon_off = hash_signed_float_l00_fb(991U, seed32) * 3.14159265f;
    const float mirror_lon = ((hash_u32_l00_fb(seed32, 7U) & 1U) != 0U) ? -1.0f : 1.0f;

    for (int32_t p = 0; p < plate_count; ++p) {
        const float u_jit  = hash_signed_float_l00_fb(static_cast<uint32_t>(p * 17 + 3), seed32) * 0.10f;
        const float u      = std::clamp(BASE_PLATE_U[p] + u_jit, -0.92f, 0.92f);
        const float l_jit  = hash_signed_float_l00_fb(static_cast<uint32_t>(p * 31 + 7), seed32) * 0.22f;
        const float lon    = lon_off + mirror_lon * (BASE_PLATE_LON_DEG[p] * DEG2RAD_F) + l_jit;
        const float r_xy   = std::sqrt(std::max(0.0f, 1.0f - u * u));
        float cx = r_xy * std::cos(lon);
        float cy = u;
        float cz = r_xy * std::sin(lon);
        const float clen = std::sqrt(cx * cx + cy * cy + cz * cz);
        if (clen > 1e-6f) {
            const float inv_c = 1.0f / clen;
            cx *= inv_c;
            cy *= inv_c;
            cz *= inv_c;
        }
        px[p] = cx;
        py[p] = cy;
        pz[p] = cz;

        vx[p] = hash_signed_float_l00_fb(static_cast<uint32_t>(p * 43 + 11), seed32);
        vy[p] = hash_signed_float_l00_fb(static_cast<uint32_t>(p * 59 + 13), seed32);
        vz[p] = hash_signed_float_l00_fb(static_cast<uint32_t>(p * 71 + 19), seed32);

        is_continental[p] = (p < 5);
    }

    // HoI4 太平洋型 戦略的島嶼群 (MAX=38: 中規模独立島国2+衛星, 拠点ハブ4+衛星, 弧状飛び石列島4, 外洋孤立前哨4)
    static constexpr int32_t MAX_STRAT_ISLANDS = 38;
    float isl_x[MAX_STRAT_ISLANDS]{}, isl_y[MAX_STRAT_ISLANDS]{}, isl_z[MAX_STRAT_ISLANDS]{};
    float itx[MAX_STRAT_ISLANDS]{}, ity[MAX_STRAT_ISLANDS]{}, itz[MAX_STRAT_ISLANDS]{};
    float ibx[MAX_STRAT_ISLANDS]{}, iby[MAX_STRAT_ISLANDS]{}, ibz[MAX_STRAT_ISLANDS]{};
    float irad_a[MAX_STRAT_ISLANDS]{}, irad_b[MAX_STRAT_ISLANDS]{}, ipeak_h[MAX_STRAT_ISLANDS]{};
    float icurv[MAX_STRAT_ISLANDS]{};
    uint8_t itier[MAX_STRAT_ISLANDS]{};
    int32_t isl_count = 0;

    auto build_tangent_frame = [](float cx, float cy, float cz, float az,
                                  float& out_tx, float& out_ty, float& out_tz,
                                  float& out_bx, float& out_by, float& out_bz) noexcept {
        const float ref_x = (std::abs(cy) < 0.9f) ? 0.0f : 1.0f;
        const float ref_y = (std::abs(cy) < 0.9f) ? 1.0f : 0.0f;
        const float ref_z = 0.0f;
        float t1x = ref_y * cz - ref_z * cy;
        float t1y = ref_z * cx - ref_x * cz;
        float t1z = ref_x * cy - ref_y * cx;
        const float t1l = std::max(1e-5f, std::sqrt(t1x * t1x + t1y * t1y + t1z * t1z));
        t1x /= t1l; t1y /= t1l; t1z /= t1l;

        const float t2x = cy * t1z - cz * t1y;
        const float t2y = cz * t1x - cx * t1z;
        const float t2z = cx * t1y - cy * t1x;

        const float ca = std::cos(az);
        const float sa = std::sin(az);
        out_tx = ca * t1x + sa * t2x;
        out_ty = ca * t1y + sa * t2y;
        out_tz = ca * t1z + sa * t2z;
        out_bx = -sa * t1x + ca * t2x;
        out_by = -sa * t1y + ca * t2y;
        out_bz = -sa * t1z + ca * t2z;
    };

    auto add_island_node = [&](float cx, float cy, float cz,
                               float ra, float rb, float az, float peak_h,
                               float curv, uint8_t tier) noexcept {
        if (isl_count >= MAX_STRAT_ISLANDS) {
            return;
        }
        const float clen = std::sqrt(cx * cx + cy * cy + cz * cz);
        if (clen <= 1e-6f) {
            return;
        }
        cx /= clen; cy /= clen; cz /= clen;
        const int32_t idx_new = isl_count++;
        isl_x[idx_new] = cx;
        isl_y[idx_new] = cy;
        isl_z[idx_new] = cz;
        irad_a[idx_new]  = ra;
        irad_b[idx_new]  = rb;
        ipeak_h[idx_new] = peak_h;
        icurv[idx_new]   = curv;
        itier[idx_new]   = tier;
        build_tangent_frame(
            cx, cy, cz, az,
            itx[idx_new], ity[idx_new], itz[idx_new],
            ibx[idx_new], iby[idx_new], ibz[idx_new]
        );
    };

    auto min_dist_to_cont_plates = [&](float cx, float cy, float cz) noexcept -> float {
        float md = 10.0f;
        for (int32_t p = 0; p < 5; ++p) {
            const float d = angular_dist_unit_sphere_l00_fb(cx, cy, cz, px[p], py[p], pz[p]);
            if (d < md) md = d;
        }
        return md;
    };

    auto min_dist_to_islands = [&](float cx, float cy, float cz) noexcept -> float {
        float md = 10.0f;
        for (int32_t j = 0; j < isl_count; ++j) {
            const float d = angular_dist_unit_sphere_l00_fb(cx, cy, cz, isl_x[j], isl_y[j], isl_z[j]);
            if (d < md) md = d;
        }
        return md;
    };

    auto min_dist_to_med_islands = [&](float cx, float cy, float cz) noexcept -> float {
        float md = 10.0f;
        for (int32_t j = 0; j < isl_count; ++j) {
            if (itier[j] == 0U) {
                const float d = angular_dist_unit_sphere_l00_fb(cx, cy, cz, isl_x[j], isl_y[j], isl_z[j]);
                if (d < md) md = d;
            }
        }
        return md;
    };

    auto eval_cont_soft_at = [&](float qx, float qy, float qz) noexcept -> float {
        float p_dist[14];
        float md = 1e9f;
        for (int32_t p = 0; p < plate_count; ++p) {
            const float dx = qx - px[p];
            const float dy = qy - py[p];
            const float dz = qz - pz[p];
            const float d  = std::sqrt(dx * dx + dy * dy + dz * dz);
            p_dist[p] = d;
            if (d < md) md = d;
        }
        float w_cont = 0.0f;
        float w_all  = 0.0f;
        for (int32_t p = 0; p < plate_count; ++p) {
            const float w = std::exp(-(p_dist[p] - md) * 9.2f);
            w_all += w;
            if (is_continental[p]) {
                w_cont += w;
            }
        }
        return (w_all > 1e-6f) ? (w_cont / w_all) : 0.0f;
    };

    auto warp_to_plate_space = [&](float qx, float qy, float qz,
                                   float& osx, float& osy, float& osz) noexcept {
        const float wl_x = fbm_noise_3d_l00_fb(qx, qy, qz, 1.85f, 3, seed32 + 101U) * 0.34f;
        const float wl_y = fbm_noise_3d_l00_fb(qy, qz, qx, 1.85f, 3, seed32 + 202U) * 0.34f;
        const float wl_z = fbm_noise_3d_l00_fb(qz, qx, qy, 1.85f, 3, seed32 + 303U) * 0.34f;
        const float wm_x = fbm_noise_3d_l00_fb(qx, qy, qz, 4.6f, 3, seed32 + 113U) * 0.12f;
        const float wm_y = fbm_noise_3d_l00_fb(qy, qz, qx, 4.6f, 3, seed32 + 223U) * 0.12f;
        const float wm_z = fbm_noise_3d_l00_fb(qz, qx, qy, 4.6f, 3, seed32 + 333U) * 0.12f;
        const float tsx  = qx + wl_x + wm_x;
        const float tsy  = qy + wl_y + wm_y;
        const float tsz  = qz + wl_z + wm_z;
        const float slen = std::sqrt(tsx * tsx + tsy * tsy + tsz * tsz);
        if (slen > 1e-5f) {
            const float inv_l = 1.0f / slen;
            osx = tsx * inv_l; osy = tsy * inv_l; osz = tsz * inv_l;
        } else {
            osx = qx; osy = qy; osz = qz;
        }
    };

    auto eval_cont_soft_unwarped = [&](float qx, float qy, float qz) noexcept -> float {
        float wsx = qx, wsy = qy, wsz = qz;
        warp_to_plate_space(qx, qy, qz, wsx, wsy, wsz);
        return eval_cont_soft_at(wsx, wsy, wsz);
    };

    float med_wx[2]{}, med_wy[2]{}, med_wz[2]{};
    int32_t med_wcnt = 0;
    auto min_dist_to_med_warped = [&](float cx, float cy, float cz) noexcept -> float {
        float md = 10.0f;
        for (int32_t j = 0; j < med_wcnt; ++j) {
            const float d = angular_dist_unit_sphere_l00_fb(cx, cy, cz, med_wx[j], med_wy[j], med_wz[j]);
            if (d < md) md = d;
        }
        return md;
    };

    // Group 0: 2 中規模独立島国 (イギリス・日本列島・マダガスカル級 120..280セル・無変形球面座標評価)
    for (int32_t med = 0; med < 2; ++med) {
        float best_x = 1.0f, best_y = 0.0f, best_z = 0.0f, best_score = -1e9f;
        for (int32_t t = 0; t < 128; ++t) {
            float cx = 0.0f, cy = 0.0f, cz = 0.0f;
            seed_to_unit_sphere_l00_fb(
                seed32 ^ 0x5EED0A00U, static_cast<uint32_t>(med * 151 + t * 19 + 7), 0.60f, cx, cy, cz
            );
            const float cs_c = eval_cont_soft_unwarped(cx, cy, cz);
            float tx_t = 0.0f, ty_t = 0.0f, tz_t = 0.0f, bx_t = 0.0f, by_t = 0.0f, bz_t = 0.0f;
            build_tangent_frame(cx, cy, cz, 0.0f, tx_t, ty_t, tz_t, bx_t, by_t, bz_t);
            float cs_ring_max = cs_c;
            for (int32_t a = 0; a < 8; ++a) {
                const float ang = static_cast<float>(a) * 0.78539816f;
                const float ca  = std::cos(ang);
                const float sa  = std::sin(ang);
                float prx = cx + (ca * tx_t + sa * bx_t) * 0.21f;
                float pry = cy + (ca * ty_t + sa * by_t) * 0.21f;
                float prz = cz + (ca * tz_t + sa * bz_t) * 0.21f;
                const float prl = std::max(1e-5f, std::sqrt(prx * prx + pry * pry + prz * prz));
                prx /= prl; pry /= prl; prz /= prl;
                const float pcs = eval_cont_soft_unwarped(prx, pry, prz);
                if (pcs > cs_ring_max) cs_ring_max = pcs;
            }
            for (int32_t a = 0; a < 4; ++a) {
                const float ang = static_cast<float>(a) * 1.57079633f + 0.39269908f;
                const float ca  = std::cos(ang);
                const float sa  = std::sin(ang);
                float prx = cx + (ca * tx_t + sa * bx_t) * 0.11f;
                float pry = cy + (ca * ty_t + sa * by_t) * 0.11f;
                float prz = cz + (ca * tz_t + sa * bz_t) * 0.11f;
                const float prl = std::max(1e-5f, std::sqrt(prx * prx + pry * pry + prz * prz));
                prx /= prl; pry /= prl; prz /= prl;
                const float pcs = eval_cont_soft_unwarped(prx, pry, prz);
                if (pcs > cs_ring_max) cs_ring_max = pcs;
            }
            float wsx = cx, wsy = cy, wsz = cz;
            warp_to_plate_space(cx, cy, cz, wsx, wsy, wsz);
            const float dc = min_dist_to_cont_plates(wsx, wsy, wsz);
            const float dm = min_dist_to_med_islands(cx, cy, cz);
            const float sc = std::min({dc, dm * 0.9f, (0.30f - cs_ring_max) * 3.0f});
            if (t == 0 || sc > best_score) {
                best_score = sc;
                best_x = cx; best_y = cy; best_z = cz;
            }
            const bool ok_strict   = (t < 80) && (cs_c <= 0.05f && cs_ring_max <= 0.14f && dc >= 0.60f && dm >= 0.72f);
            const bool ok_fallback = (t >= 80) && (cs_c <= 0.10f && cs_ring_max <= 0.22f && dc >= 0.50f && dm >= 0.62f);
            if (ok_strict || ok_fallback) {
                best_x = cx; best_y = cy; best_z = cz;
                break;
            }
        }
        const uint32_t salt_m = static_cast<uint32_t>(med * 313 + 71);
        const float cos_lat   = std::sqrt(std::max(0.32f, 1.0f - best_y * best_y));
        const float lat_scale = std::sqrt(cos_lat);
        const float ra_m = (0.132f + hash_unit_float_l00_fb(salt_m + 1U, seed32) * (0.146f - 0.132f)) * lat_scale;
        const float rb_m = (0.064f + hash_unit_float_l00_fb(salt_m + 2U, seed32) * (0.072f - 0.064f)) * lat_scale;
        const float pk_m = 820.0f + hash_unit_float_l00_fb(salt_m + 3U, seed32) * (1280.0f - 820.0f);
        const float az_m = hash_unit_float_l00_fb(salt_m + 4U, seed32) * 6.2831853f;
        const float cv_m = ((hash_signed_float_l00_fb(salt_m + 5U, seed32) >= 0.0f) ? 1.0f : -1.0f)
                         * (0.18f + hash_unit_float_l00_fb(salt_m + 6U, seed32) * 0.12f);
        add_island_node(best_x, best_y, best_z, ra_m, rb_m, az_m, pk_m, cv_m, 0U);
        if (med_wcnt < 2) {
            warp_to_plate_space(best_x, best_y, best_z, med_wx[med_wcnt], med_wy[med_wcnt], med_wz[med_wcnt]);
            ++med_wcnt;
        }

        // 付属小島 (アイルランド / 九州級: 無変形座標系で明確な海峡隔絶がある場合のみ配置)
        float mt_x = 0.0f, mt_y = 0.0f, mt_z = 0.0f, mb_x = 0.0f, mb_y = 0.0f, mb_z = 0.0f;
        build_tangent_frame(best_x, best_y, best_z, az_m, mt_x, mt_y, mt_z, mb_x, mb_y, mb_z);
        const float comp_sign = (cv_m >= 0.0f) ? -1.0f : 1.0f;
        const float comp_dir_a = (hash_unit_float_l00_fb(salt_m + 7U, seed32) - 0.5f) * 0.11f * lat_scale;
        const float comp_dir_b = comp_sign * 0.185f * lat_scale;
        const float cpx = best_x + comp_dir_a * mt_x + comp_dir_b * mb_x;
        const float cpy = best_y + comp_dir_a * mt_y + comp_dir_b * mb_y;
        const float cpz = best_z + comp_dir_a * mt_z + comp_dir_b * mb_z;
        const float cpl = std::max(1e-5f, std::sqrt(cpx * cpx + cpy * cpy + cpz * cpz));
        const float cnx = cpx / cpl, cny = cpy / cpl, cnz = cpz / cpl;
        if (eval_cont_soft_unwarped(cnx, cny, cnz) <= 0.12f && min_dist_to_med_islands(cnx, cny, cnz) >= 0.175f * lat_scale) {
            const float ra_c = 0.028f + hash_unit_float_l00_fb(salt_m + 8U, seed32) * (0.036f - 0.028f);
            const float rb_c = 0.019f + hash_unit_float_l00_fb(salt_m + 9U, seed32) * (0.025f - 0.019f);
            const float pk_c = 280.0f + hash_unit_float_l00_fb(salt_m + 10U, seed32) * (540.0f - 280.0f);
            const float az_c = az_m + hash_signed_float_l00_fb(salt_m + 11U, seed32) * 0.45f;
            const float cv_c = hash_signed_float_l00_fb(salt_m + 12U, seed32) * 0.22f;
            add_island_node(cnx, cny, cnz, ra_c, rb_c, az_c, pk_c, cv_c, 3U);
        }
    }

    // Group 1: 4 戦略拠点ハブ (ハワイ・沖縄・ガダルカナル級) + 各1..2伴星小島
    for (int32_t h = 0; h < 4; ++h) {
        float best_x = 1.0f, best_y = 0.0f, best_z = 0.0f, best_score = -1.0f;
        bool found = false;
        for (int32_t t = 0; t < 28; ++t) {
            float cx = 0.0f, cy = 0.0f, cz = 0.0f;
            seed_to_unit_sphere_l00_fb(
                seed32 ^ 0x5EED1001U, static_cast<uint32_t>(h * 97 + t * 13 + 5), 0.68f, cx, cy, cz
            );
            const float dc = min_dist_to_cont_plates(cx, cy, cz);
            const float di = min_dist_to_islands(cx, cy, cz);
            const float dm = min_dist_to_med_warped(cx, cy, cz);
            const float sc = std::min({dc, di * 1.15f, dm * 1.35f});
            if (t == 0 || sc > best_score) {
                best_score = sc; best_x = cx; best_y = cy; best_z = cz;
            }
            const float req_c = (t < 14) ? 0.56f : 0.44f;
            const float req_i = 0.48f;
            if (dc >= req_c && di >= req_i && dm >= 0.30f) {
                best_x = cx; best_y = cy; best_z = cz;
                found = true;
                break;
            }
        }
        (void)found;
        const float az_h = hash_unit_float_l00_fb(static_cast<uint32_t>(h * 131 + 17), seed32) * 6.2831853f;
        const float ra_h = 0.044f + hash_unit_float_l00_fb(static_cast<uint32_t>(h * 173 + 23), seed32) * (0.062f - 0.044f);
        const float rb_h = 0.028f + hash_unit_float_l00_fb(static_cast<uint32_t>(h * 197 + 29), seed32) * (0.042f - 0.028f);
        const float pk_h = 420.0f + hash_unit_float_l00_fb(static_cast<uint32_t>(h * 211 + 31), seed32) * (780.0f - 420.0f);
        const float cv_h = hash_signed_float_l00_fb(static_cast<uint32_t>(h * 227 + 37), seed32) * 0.24f;
        add_island_node(best_x, best_y, best_z, ra_h, rb_h, az_h, pk_h, cv_h, 1U);

        float ht_x = 0.0f, ht_y = 0.0f, ht_z = 0.0f, hb_x = 0.0f, hb_y = 0.0f, hb_z = 0.0f;
        build_tangent_frame(best_x, best_y, best_z, az_h, ht_x, ht_y, ht_z, hb_x, hb_y, hb_z);
        const int32_t sat_cnt = ((hash_u32_l00_fb(static_cast<uint32_t>(h * 41 + 9), seed32) & 1U) != 0U) ? 2 : 1;
        for (int32_t s = 0; s < sat_cnt; ++s) {
            const float sign_s = (s == 0) ? 1.0f : -1.0f;
            const float off_a = sign_s * (0.068f + hash_unit_float_l00_fb(static_cast<uint32_t>(h * 61 + s * 19), seed32) * (0.095f - 0.068f));
            const float off_b = hash_signed_float_l00_fb(static_cast<uint32_t>(h * 67 + s * 23), seed32) * 0.028f;
            const float sx = best_x + off_a * ht_x + off_b * hb_x;
            const float sy = best_y + off_a * ht_y + off_b * hb_y;
            const float sz = best_z + off_a * ht_z + off_b * hb_z;
            const float sl = std::max(1e-5f, std::sqrt(sx * sx + sy * sy + sz * sz));
            const float snx = sx / sl, sny = sy / sl, snz = sz / sl;
            if (min_dist_to_cont_plates(snx, sny, snz) >= 0.42f &&
                min_dist_to_islands(snx, sny, snz) >= 0.055f &&
                min_dist_to_med_warped(snx, sny, snz) >= 0.28f) {
                const float ra_s = 0.022f + hash_unit_float_l00_fb(static_cast<uint32_t>(h * 79 + s * 11), seed32) * (0.032f - 0.022f);
                const float rb_s = 0.017f + hash_unit_float_l00_fb(static_cast<uint32_t>(h * 83 + s * 13), seed32) * (0.025f - 0.017f);
                const float pk_s = 180.0f + hash_unit_float_l00_fb(static_cast<uint32_t>(h * 89 + s * 17), seed32) * (420.0f - 180.0f);
                const float az_s = hash_unit_float_l00_fb(static_cast<uint32_t>(h * 101 + s * 29), seed32) * 6.2831853f;
                const float cv_s = hash_signed_float_l00_fb(static_cast<uint32_t>(h * 107 + s * 31), seed32) * 0.24f;
                add_island_node(snx, sny, snz, ra_s, rb_s, az_s, pk_s, cv_s, 2U);
            }
        }
    }

    // Group 2: 4 弧状飛び石列島チェーン (マリアナ・カロリン・マーシャル・小笠原〜硫黄島級)
    for (int32_t ch = 0; ch < 4; ++ch) {
        float anch_x = 1.0f, anch_y = 0.0f, anch_z = 0.0f, best_score = -1.0f;
        for (int32_t t = 0; t < 28; ++t) {
            float cx = 0.0f, cy = 0.0f, cz = 0.0f;
            seed_to_unit_sphere_l00_fb(
                seed32 ^ 0x5EED2002U, static_cast<uint32_t>(ch * 113 + t * 17 + 9), 0.68f, cx, cy, cz
            );
            const float dc = min_dist_to_cont_plates(cx, cy, cz);
            const float di = min_dist_to_islands(cx, cy, cz);
            const float dm = min_dist_to_med_warped(cx, cy, cz);
            const float sc = std::min({dc, di * 1.10f, dm * 1.35f});
            if (t == 0 || sc > best_score) {
                best_score = sc; anch_x = cx; anch_y = cy; anch_z = cz;
            }
            const float req_c = (t < 14) ? 0.50f : 0.42f;
            const float req_i = (t < 14) ? 0.44f : 0.32f;
            if (dc >= req_c && di >= req_i && dm >= 0.30f) {
                anch_x = cx; anch_y = cy; anch_z = cz;
                break;
            }
        }
        const float az_c = hash_unit_float_l00_fb(static_cast<uint32_t>(ch * 139 + 19), seed32) * 6.2831853f;
        float ct_x = 0.0f, ct_y = 0.0f, ct_z = 0.0f, cb_x = 0.0f, cb_y = 0.0f, cb_z = 0.0f;
        build_tangent_frame(anch_x, anch_y, anch_z, az_c, ct_x, ct_y, ct_z, cb_x, cb_y, cb_z);
        const float curv     = hash_signed_float_l00_fb(static_cast<uint32_t>(ch * 149 + 7), seed32) * 0.22f;
        const float step_rad = 0.088f + hash_unit_float_l00_fb(static_cast<uint32_t>(ch * 157 + 11), seed32) * (0.125f - 0.088f);
        const int32_t node_n = 4 + static_cast<int32_t>(hash_u32_l00_fb(static_cast<uint32_t>(ch * 163 + 3), seed32) & 1U);
        const float mid_m = 0.5f * static_cast<float>(node_n - 1);
        for (int32_t m = 0; m < node_n; ++m) {
            const float s_step = (static_cast<float>(m) - mid_m) * step_rad;
            const float lat_jit = hash_signed_float_l00_fb(static_cast<uint32_t>(ch * 223 + m * 17), seed32) * 0.022f;
            const float b_off = curv * (s_step * s_step) / std::max(step_rad, 0.05f) + lat_jit;
            const float nx_i = anch_x + s_step * ct_x + b_off * cb_x;
            const float ny_i = anch_y + s_step * ct_y + b_off * cb_y;
            const float nz_i = anch_z + s_step * ct_z + b_off * cb_z;
            const float nl = std::max(1e-5f, std::sqrt(nx_i * nx_i + ny_i * ny_i + nz_i * nz_i));
            const float cx = nx_i / nl, cy = ny_i / nl, cz = nz_i / nl;
            if (min_dist_to_cont_plates(cx, cy, cz) >= 0.42f &&
                min_dist_to_islands(cx, cy, cz) >= 0.055f &&
                min_dist_to_med_warped(cx, cy, cz) >= 0.28f) {
                const uint32_t salt = static_cast<uint32_t>(ch * 251 + m * 31);
                const float ra_m = 0.022f + hash_unit_float_l00_fb(salt + 1U, seed32) * (0.036f - 0.022f);
                const float rb_m = 0.016f + hash_unit_float_l00_fb(salt + 2U, seed32) * (0.027f - 0.016f);
                const float pk_m = 160.0f + hash_unit_float_l00_fb(salt + 3U, seed32) * (480.0f - 160.0f);
                const float az_m = hash_unit_float_l00_fb(salt + 4U, seed32) * 6.2831853f;
                const float cv_m = hash_signed_float_l00_fb(salt + 5U, seed32) * 0.24f;
                add_island_node(cx, cy, cz, ra_m, rb_m, az_m, pk_m, cv_m, 2U);
            }
        }
    }

    // Group 3: 4 孤立遠洋前哨島 (ミッドウェー・ウェーク・南鳥島級)
    for (int32_t outp = 0; outp < 4; ++outp) {
        float best_x = 1.0f, best_y = 0.0f, best_z = 0.0f, best_score = -1.0f;
        for (int32_t t = 0; t < 28; ++t) {
            float cx = 0.0f, cy = 0.0f, cz = 0.0f;
            seed_to_unit_sphere_l00_fb(
                seed32 ^ 0x5EED3003U, static_cast<uint32_t>(outp * 127 + t * 19 + 11), 0.64f, cx, cy, cz
            );
            const float dc = min_dist_to_cont_plates(cx, cy, cz);
            const float di = min_dist_to_islands(cx, cy, cz);
            const float dm = min_dist_to_med_warped(cx, cy, cz);
            const float sc = std::min({dc, di * 1.40f, dm * 1.40f});
            if (t == 0 || sc > best_score) {
                best_score = sc; best_x = cx; best_y = cy; best_z = cz;
            }
            if (dc >= 0.60f && di >= 0.32f && dm >= 0.30f) {
                best_x = cx; best_y = cy; best_z = cz;
                break;
            }
        }
        if (min_dist_to_cont_plates(best_x, best_y, best_z) >= 0.42f &&
            min_dist_to_islands(best_x, best_y, best_z) >= 0.055f &&
            min_dist_to_med_warped(best_x, best_y, best_z) >= 0.28f) {
            const uint32_t salt = static_cast<uint32_t>(outp * 271 + 43);
            const float ra_o = 0.024f + hash_unit_float_l00_fb(salt + 1U, seed32) * (0.036f - 0.024f);
            const float rb_o = 0.018f + hash_unit_float_l00_fb(salt + 2U, seed32) * (0.028f - 0.018f);
            const float pk_o = 180.0f + hash_unit_float_l00_fb(salt + 3U, seed32) * (460.0f - 180.0f);
            const float az_o = hash_unit_float_l00_fb(salt + 4U, seed32) * 6.2831853f;
            const float cv_o = hash_signed_float_l00_fb(salt + 5U, seed32) * 0.24f;
            add_island_node(best_x, best_y, best_z, ra_o, rb_o, az_o, pk_o, cv_o, 2U);
        }
    }

    const float ap1  = hash_unit_float_l00_fb(seed32, 743U) * 6.2831853f;
    const float ap2  = hash_unit_float_l00_fb(seed32, 751U) * 6.2831853f;
    const float ap3  = hash_unit_float_l00_fb(seed32, 761U) * 6.2831853f;
    const float phi1 = hash_unit_float_l00_fb(seed32, 773U) * 6.2831853f;
    const float phi2 = hash_unit_float_l00_fb(seed32, 787U) * 6.2831853f;

    const size_t total = static_cast<size_t>(ws.total_cells);
    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i];
        const float y = ws.ny[i];
        const float z = ws.nz[i];

        // 1. 2段球面ドメインワープ ＋ 単位球面再正規化 (ボロノイ直線の完全除去)
        float sx = x, sy = y, sz = z;
        warp_to_plate_space(x, y, z, sx, sy, sz);

        // 2. 最寄り2プレート探索 ＋ 全プレートソフト最小による連続大陸性スカラー場
        int32_t p1 = 0, p2 = 1;
        float d1 = 1e9f, d2 = 1e9f;
        float plate_dist[14];
        float min_dist = 1e9f;

        for (int32_t p = 0; p < plate_count; ++p) {
            const float dx = sx - px[p];
            const float dy = sy - py[p];
            const float dz = sz - pz[p];
            const float dist2 = dx * dx + dy * dy + dz * dz;
            const float dist  = std::sqrt(dist2);
            plate_dist[p] = dist;
            if (dist < min_dist) {
                min_dist = dist;
            }
            if (dist2 < d1) {
                d2 = d1; p2 = p1;
                d1 = dist2; p1 = p;
            } else if (dist2 < d2) {
                d2 = dist2; p2 = p;
            }
        }

        float w_cont_sum = 0.0f;
        float w_all_sum  = 0.0f;
        for (int32_t p = 0; p < plate_count; ++p) {
            const float w = std::exp(-(plate_dist[p] - min_dist) * 9.2f);
            w_all_sum += w;
            if (is_continental[p]) {
                w_cont_sum += w;
            }
        }
        const float cont_soft = (w_all_sum > 1e-6f) ? (w_cont_sum / w_all_sum) : 0.0f;

        // 3. 海岸ノイズ・群島・海嶺弧・ホットスポット・両極大陸を統一 cont_field に統合 (連続大陸棚勾配の保証)
        const float coast_macro = fbm_noise_3d_l00_fb(x, y, z, 2.8f, 4, seed32 + 401U) * 0.14f;
        const float coast_micro = fbm_noise_3d_l00_fb(x, y, z, 8.5f, 3, seed32 + 409U) * 0.055f;
        float cont_field = cont_soft + coast_macro + coast_micro;

        const float raw_bdist = std::sqrt(d2) - std::sqrt(d1);
        const float b_noise   = fbm_noise_3d_l00_fb(x, y, z, 5.4f, 3, seed32 + 591U) * 0.036f;
        const float b_dist    = std::max(0.0f, raw_bdist + b_noise);

        const float rvx = vx[p1] - vx[p2];
        const float rvy = vy[p1] - vy[p2];
        const float rvz = vz[p1] - vz[p2];
        const float bnx = px[p2] - px[p1];
        const float bny = py[p2] - py[p1];
        const float bnz = pz[p2] - pz[p1];
        const float blen = std::max(0.15f, std::sqrt(bnx * bnx + bny * bny + bnz * bnz));
        const float conv = (rvx * bnx + rvy * bny + rvz * bnz) / blen;

        const float conv_pos = smoothstep_l01_p01(0.02f, 0.34f, conv);
        const float conv_neg = 1.0f - smoothstep_l01_p01(-0.36f, -0.04f, conv);

        // (a) 大陸棚周辺の控えめな群島・多島海 (連続陸棚付き、巨大大陸化を抑止)
        const float shelf_env = smoothstep_l01_p01(0.16f, 0.34f, cont_soft)
                              * (1.0f - smoothstep_l01_p01(0.48f, 0.62f, cont_soft));
        if (shelf_env > 0.01f) {
            const float isl_maj_n = fbm_noise_3d_l00_fb(x, y, z, 5.4f, 4, seed32 + 811U);
            const float isl_sub_n = fbm_noise_3d_l00_fb(x, y, z, 8.8f, 3, seed32 + 823U);
            const float isl_maj = smoothstep_l01_p01(0.22f, 0.58f, isl_maj_n) * 0.32f;
            const float isl_sub = smoothstep_l01_p01(0.28f, 0.64f, isl_sub_n)
                                * smoothstep_l01_p01(-0.02f, 0.38f, fbm_noise_3d_l00_fb(x, y, z, 3.4f, 2, seed32 + 829U)) * 0.26f;
            const float shelf_boost = std::min(0.73f, cont_soft + shelf_env * std::max(isl_maj, isl_sub));
            cont_field = std::max(cont_field, shelf_boost + coast_macro * 0.55f + coast_micro);
        }

        // (b) 大洋ホットスポット海山・小環礁 (主役は (c2) の離散戦略島群に委譲)
        const float ocean_env = 1.0f - smoothstep_l01_p01(0.32f, 0.48f, cont_soft);
        if (ocean_env > 0.01f) {
            const float hs_belt  = smoothstep_l01_p01(0.16f, 0.52f, fbm_noise_3d_l00_fb(x, y, z, 2.8f, 2, seed32 + 881U));
            const float hs_plume = smoothstep_l01_p01(0.26f, 0.62f, fbm_noise_3d_l00_fb(x, y, z, 5.8f, 3, seed32 + 909U));
            cont_field = std::max(cont_field, ocean_env * hs_belt * hs_plume * 0.72f);
        }

        // (c) 海洋-海洋収束境界の小規模火山弧 (小規模・離散点列化)
        float arc_cluster = 0.0f;
        float arc_band = 0.0f;
        if (conv_pos > 0.001f && !is_continental[p1] && !is_continental[p2]) {
            arc_band = std::exp(-std::pow(b_dist / 0.062f, 2.0f));
            arc_cluster = smoothstep_l01_p01(
                0.16f, 0.54f, fbm_noise_3d_l00_fb(x, y, z, 6.8f, 3, seed32 + 621U)
            );
            cont_field = std::max(cont_field, std::min(0.74f, arc_band * arc_cluster * conv_pos * vigor * 0.74f));
        }

        // (c2) HoI4 太平洋型 戦略要衝島 (中規模独立島国2 + ハワイ型ハブ4 + 硫黄島・グアム・ウェーク型飛び石連鎖)
        float island_relief_m = 0.0f;
        float med_island_w    = 0.0f;
        for (int32_t k = 0; k < isl_count; ++k) {
            const bool unwarped_isl = (itier[k] == 0U || itier[k] == 3U);
            const float qx = unwarped_isl ? x : sx;
            const float qy = unwarped_isl ? y : sy;
            const float qz = unwarped_isl ? z : sz;
            const float dot_c = qx * isl_x[k] + qy * isl_y[k] + qz * isl_z[k];
            if (dot_c <= 0.84f) {
                continue;
            }
            const float dx_i = qx - isl_x[k];
            const float dy_i = qy - isl_y[k];
            const float dz_i = qz - isl_z[k];
            const float da = dx_i * itx[k] + dy_i * ity[k] + dz_i * itz[k];
            const float db = dx_i * ibx[k] + dy_i * iby[k] + dz_i * ibz[k];
            const float db_c = db - icurv[k] * (da * da) / std::max(irad_a[k], 0.025f);
            const float nx_e = da / irad_a[k];
            const float ny_e = db_c / irad_b[k];
            float r_norm = std::sqrt(nx_e * nx_e + ny_e * ny_e);
            if (itier[k] == 0U) {
                // 中規模独立島国の副次半島ローブ (イギリス/本州/マダガスカル風の有機的非対称輪郭・過大膨張抑制)
                const float lx = (da - irad_a[k] * 0.34f) / (irad_a[k] * 0.54f);
                const float ly = (db_c + ((icurv[k] >= 0.0f) ? 1.0f : -1.0f) * irad_b[k] * 0.38f) / (irad_b[k] * 0.56f);
                const float r_lobe = std::sqrt(lx * lx + ly * ly);
                const float h_sm = std::clamp(0.5f + 0.5f * (r_lobe - r_norm) / 0.22f, 0.0f, 1.0f);
                r_norm = (r_lobe * (1.0f - h_sm) + r_norm * h_sm) - 0.22f * h_sm * (1.0f - h_sm);
            }
            if (r_norm >= 2.55f) {
                continue;
            }

            const uint32_t i_seed = seed32 + 950U + static_cast<uint32_t>(k) * 31U;
            const float isl_n1 = fbm_noise_3d_l00_fb(x, y, z, (itier[k] == 0U) ? 6.2f : 7.4f, 3, i_seed);
            const float isl_n2 = fbm_noise_3d_l00_fb(y, z, x, (itier[k] == 0U) ? 12.5f : 14.5f, 2, i_seed + 17U);
            const float wob1   = (itier[k] == 0U) ? 0.19f : 0.28f;
            const float wob2   = (itier[k] == 0U) ? 0.09f : 0.14f;
            const float r_eff  = std::max(0.0f, r_norm + isl_n1 * wob1 + isl_n2 * wob2);
            const float isl_skirt = 1.0f - smoothstep_l01_p01(0.84f, 2.25f, r_eff);
            const float isl_core  = (itier[k] == 0U)
                                        ? (1.0f - smoothstep_l01_p01(0.15f, 0.98f, r_eff))
                                        : (1.0f - smoothstep_l01_p01(0.14f, 0.84f, r_eff));
            const float core_w    = (itier[k] == 0U) ? 0.165f : 0.095f;
            const float isl_cont  = 0.655f * isl_skirt + core_w * isl_core;
            cont_field = std::max(cont_field, isl_cont);
            if (itier[k] == 0U) {
                med_island_w = std::max(med_island_w, 1.0f - smoothstep_l01_p01(0.55f, 0.94f, r_eff));
            }
            island_relief_m = std::max(
                island_relief_m,
                (1.0f - smoothstep_l01_p01(0.08f, 0.78f, r_eff)) * ipeak_h[k]
            );
        }

        // (d) 南極大陸 (極域縮小 cos(lat) による一直線化を解消する方位調和波＋円筒ノイズによる深い湾入と半島)
        const float lat_deg = static_cast<float>(ws.lat_mrad[i]) * 0.05729578f;
        const float lon_rad = static_cast<float>(ws.lon_mrad[i]) * 0.001f;
        const float cl_a = std::cos(lon_rad);
        const float sl_a = std::sin(lon_rad);
        const float ant_harm = 4.6f * std::sin(2.0f * lon_rad + ap1)
                             + 3.3f * std::cos(3.0f * lon_rad + ap2)
                             + 2.0f * std::sin(5.0f * lon_rad + ap3);
        const float ant_cyl_n = fbm_noise_3d_l00_fb(cl_a, sl_a, lat_deg * 0.035f, 1.9f, 3, seed32 + 741U) * 4.4f
                              + fbm_noise_3d_l00_fb(cl_a, sl_a, lat_deg * 0.070f, 4.2f, 2, seed32 + 749U) * 2.2f;
        const float ant_coast_lat = std::clamp(-77.5f + ant_harm + ant_cyl_n, -86.5f, -67.0f);
        const float ant_depth = ant_coast_lat - lat_deg;
        const float ant_cont  = smoothstep_l01_p01(-10.5f, 3.2f, ant_depth) * 0.84f;
        cont_field = std::max(cont_field, ant_cont);

        // (e) 北極諸島・極冠群島 (シード非依存の方位調和波で全シード極地諸島・海路両立を保証)
        const float arc_azim = 0.55f * std::sin(2.0f * lon_rad + phi1)
                             + 0.35f * std::cos(3.0f * lon_rad + phi2)
                             + 0.30f * fbm_noise_3d_l00_fb(x, y, z, 6.4f, 3, seed32 + 787U);
        const float arc_lat_w = smoothstep_l01_p01(69.5f, 79.5f, lat_deg);
        const float arc_core  = smoothstep_l01_p01(84.0f, 89.0f, lat_deg) * 0.55f;
        const float arc_isl_f = smoothstep_l01_p01(-0.18f, 0.45f, arc_azim + arc_core);
        const float arc_cont  = arc_lat_w * arc_isl_f * 0.80f;
        cont_field = std::max(cont_field, arc_cont);

        cont_field = std::clamp(cont_field, 0.0f, 1.0f);

        const float ocean_basin = fbm_noise_3d_l00_fb(x, y, z, 3.6f, 4, seed32 + 421U);
        const float craton_f    = fbm_noise_3d_l00_fb(x, y, z, 3.4f, 4, seed32 + 505U);
        const float hill_f      = fbm_noise_3d_l00_fb(x, y, z, 8.8f, 4, seed32 + 515U);
        const float hill_rdg_n  = fbm_noise_3d_l00_fb(x, y, z, 10.2f, 3, seed32 + 519U);
        const float hill_rdg    = std::pow(std::max(0.0f, 1.0f - std::abs(hill_rdg_n) * 1.45f), 1.55f);
        const float hill_combo  = hill_f * 760.0f + (hill_rdg - 0.35f) * 780.0f;
        const float old_ridge_n = fbm_noise_3d_l00_fb(x, y, z, 5.2f, 3, seed32 + 525U);
        const float old_belt_n  = fbm_noise_3d_l00_fb(x, y, z, 2.1f, 2, seed32 + 535U);
        const float basin_n     = fbm_noise_3d_l00_fb(x, y, z, 3.0f, 3, seed32 + 541U);
        const float detail_f    = fbm_noise_3d_l00_fb(x, y, z, 15.5f, 3, seed32 + 707U);

        float elev = 0.0f;
        if (cont_field < 0.420f) {
            // 深海平原 (-4400m .. -2500m) + 海底起伏
            const float t_ab = cont_field / 0.420f;
            elev = -4400.0f + t_ab * 1900.0f + ocean_basin * 640.0f + detail_f * 160.0f;
        } else if (cont_field < 0.555f) {
            // 緩やかな大陸斜面 (-2500m -> -165m)
            const float t_sl = smoothstep_l01_p01(0.420f, 0.555f, cont_field);
            elev = (-2500.0f + ocean_basin * 340.0f) * (1.0f - t_sl) + (-165.0f + detail_f * 36.0f) * t_sl;
        } else if (cont_field < 0.648f) {
            // 緩傾斜大陸棚テラス (-165m .. -14m)
            const float t_sh = smoothstep_l01_p01(0.555f, 0.648f, cont_field);
            elev = -165.0f + t_sh * 151.0f + detail_f * 20.0f;
        } else {
            // 沿岸平野 (+30m .. +670m) -> 内陸クラトン
            const float t_ld = smoothstep_l01_p01(0.648f, 0.910f, cont_field);
            elev = 30.0f + t_ld * 640.0f + craton_f * (85.0f + 560.0f * t_ld);
        }

        // 内陸丘陵(山麓尾根混成)・古期造山帯・内陸盆地・微細起伏 (外洋島嶼へ高山造山帯が過剰重畳しないよう本体マスク適用)
        const float mainland_mask = smoothstep_l01_p01(0.38f, 0.62f, cont_soft);
        const float orogen_body_w = 0.15f + 0.85f * mainland_mask;
        const float inland_mask = smoothstep_l01_p01(0.668f, 0.800f, cont_field);
        const float coast_detail_mask = smoothstep_l01_p01(0.654f, 0.738f, cont_field);
        const float r_core = std::max(0.0f, 1.0f - std::abs(old_ridge_n) * 1.45f);
        const float old_orogen = (r_core * r_core) * smoothstep_l01_p01(-0.08f, 0.38f, old_belt_n) * 2350.0f * orogen_body_w;
        const float interior_basin = (1.0f - smoothstep_l01_p01(-0.52f, -0.16f, basin_n)) * 540.0f;
        elev += inland_mask * (hill_combo + old_orogen - interior_basin);
        elev += coast_detail_mask * (detail_f * 280.0f);
        if (cont_field > 0.720f && elev < 55.0f) {
            elev = 55.0f + (elev - 55.0f) * 0.18f;
        }
        if (med_island_w > 0.01f && cont_field >= 0.648f) {
            const float med_floor = 24.0f + 130.0f * med_island_w;
            if (elev < med_floor) {
                elev = med_floor + (elev - med_floor) * 0.12f;
            }
        }

        // 4. 収束・発散境界の物理モデル (大陸棚/海岸湾入近傍および外洋島嶼では山脈隆起を抑制)
        const float ridge_raw = fbm_noise_3d_l00_fb(x, y, z, 6.8f, 4, seed32 + 601U);
        const float ridge_sec = fbm_noise_3d_l00_fb(x, y, z, 13.5f, 3, seed32 + 607U);
        const float ridge_pri = std::pow(std::max(0.0f, 1.0f - std::abs(ridge_raw) * 1.42f), 1.80f);
        const float ridge_sub = std::pow(std::max(0.0f, 1.0f - std::abs(ridge_sec) * 1.35f), 1.40f);
        const float ridge_tex = 0.25f + 0.95f * (0.62f * ridge_pri + 0.38f * ridge_pri * ridge_sub);
        const float chain_mod = std::clamp(
            0.55f + 0.75f * fbm_noise_3d_l00_fb(x, y, z, 3.2f, 3, seed32 + 611U),
            0.25f,
            1.30f
        );
        // 湾入・半島がプレート縁へ食い込んでも海岸垂直壁にならないよう大陸内陸寄りで造山帯を発達させる
        const float orogen_inland_taper = smoothstep_l01_p01(0.670f, 0.795f, cont_field) * orogen_body_w;

        float vol_activity = 0.0f;
        if (conv_pos > 0.001f) {
            if (is_continental[p1] && is_continental[p2]) {
                // 大陸-大陸衝突帯: 幅広アルプス/ヒマラヤ型の主脈＋支脈 (海岸近傍は漸減)
                const float gauss_cc = std::exp(-std::pow(b_dist / 0.095f, 2.0f));
                elev += gauss_cc * orogen_inland_taper * conv_pos * vigor * ridge_tex * chain_mod * 4800.0f;
            } else if (is_continental[p1] != is_continental[p2]) {
                if (is_continental[p1]) {
                    // 海洋-大陸沈み込み帯: 海岸から適度に内陸へ離したアンデス型造山帯
                    const float offset_arc = std::exp(-std::pow((b_dist - 0.095f) / 0.075f, 2.0f));
                    const float coast_taper = smoothstep_l01_p01(0.020f, 0.060f, b_dist);
                    const float inland_arc = offset_arc * coast_taper * orogen_inland_taper;
                    elev += inland_arc * conv_pos * vigor * ridge_tex * chain_mod * 4750.0f;
                    // 局所的な海岸前山岬ヘッドランド (海岸急崖を抑制した穏やかな隆起)
                    const float headland = std::exp(-std::pow((b_dist - 0.036f) / 0.026f, 2.0f))
                                         * smoothstep_l01_p01(0.28f, 0.62f, ridge_raw) * 240.0f;
                    elev += headland * conv_pos * vigor * smoothstep_l01_p01(0.654f, 0.718f, cont_field);
                    if (inland_arc > 0.60f && elev > sea_off + 1200.0f) {
                        vol_activity = std::max(vol_activity, (inland_arc - 0.60f) * 300.0f * conv_pos);
                    }
                } else {
                    const float gauss_tr = std::exp(-std::pow(b_dist / 0.068f, 2.0f));
                    const float offshore_mask = 1.0f - smoothstep_l01_p01(0.530f, 0.600f, cont_field);
                    elev -= gauss_tr * offshore_mask * conv_pos * vigor * 2100.0f;
                }
            } else {
                // 海洋-海洋沈み込み孤状列島: 地形台座は cont_field で連続隆起済み、内陸火山の山体・活性のみ加算
                elev += arc_band * arc_cluster * orogen_inland_taper * conv_pos * vigor * ridge_tex * 1400.0f;
                if (arc_band * arc_cluster > 0.50f && elev > sea_off + 80.0f) {
                    vol_activity = std::max(vol_activity, (arc_band * arc_cluster - 0.50f) * 320.0f);
                }
            }
        }

        if (conv_neg > 0.001f) {
            if (!is_continental[p1] && !is_continental[p2]) {
                // 海洋中央海嶺
                const float mor_band = std::exp(-std::pow(b_dist / 0.070f, 2.0f));
                elev += mor_band * conv_neg * vigor * (1250.0f + detail_f * 240.0f);
            } else {
                // 大陸間・縁辺発散リフト: 一直線溝を廃止し断続地溝帯＋リフト肩隆起へ
                const float rift_seg = smoothstep_l01_p01(
                    -0.05f, 0.55f, fbm_noise_3d_l00_fb(x, y, z, 4.6f, 3, seed32 + 631U)
                );
                const float rift_core = std::exp(-std::pow(b_dist / 0.048f, 2.0f));
                const float rift_shdr = std::exp(-std::pow((b_dist - 0.075f) / 0.036f, 2.0f));
                elev -= rift_core * conv_neg * rift_seg * vigor * 660.0f;
                elev += rift_shdr * conv_neg * rift_seg * vigor * 220.0f;
            }
        }

        // (d2) 戦略要衝島・火山飛び石の穏やかな火山ドーム隆起 (+150..+1,000m)
        if (island_relief_m > 0.5f && cont_field > 0.652f) {
            const float isl_taper = smoothstep_l01_p01(0.652f, 0.725f, cont_field);
            elev += island_relief_m * isl_taper * (0.65f + 0.55f * ridge_pri);
        }

        // 5. 内陸盾状火山帯 (海岸外スパイク防止のため cont_field>=0.67 かつ inland_mask で漸減)
        if (cont_field >= 0.67f) {
            const float hotspot = fbm_noise_3d_l00_fb(x, y, z, 7.2f, 3, seed32 + 909U);
            const float shield  = smoothstep_l01_p01(0.60f, 0.86f, hotspot);
            if (shield > 0.0f) {
                elev += shield * shield * inland_mask * 1650.0f;
                if (elev > sea_off + 200.0f && shield > 0.65f) {
                    vol_activity = std::max(vol_activity, 150.0f + (shield - 0.65f) * 210.0f);
                }
            }
        }

        // 6. 南極大陸氷床ドーム ＋ 南極横断山脈の穏やかな内陸隆起 (沿岸は連続斜面を維持)
        if (ant_depth > 2.5f && elev > 20.0f) {
            const float ant_dome = smoothstep_l01_p01(2.5f, 12.5f, ant_depth);
            const float ant_rdg  = std::pow(
                std::max(0.0f, 1.0f - std::abs(fbm_noise_3d_l00_fb(x, y, z, 5.8f, 3, seed32 + 757U)) * 1.42f),
                1.65f
            );
            elev += ant_dome * (900.0f + ant_rdg * 1250.0f);
        }

        if (elev > 4400.0f) {
            elev = 4400.0f + (elev - 4400.0f) * 0.42f;
        }

        ws.volcanic_u8[i]  = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(vol_activity)), 0, 255));
        ws.thermal_flux[i] = 0.065f + (static_cast<float>(ws.volcanic_u8[i]) / 255.0f) * 0.45f;

        int32_t z_int = static_cast<int32_t>(std::round(elev + sea_off));
        if (z_int == sheet.sea_level_elevation_m) {
            z_int = sheet.zero_offset_elevation_m;
        }
        ws.elevation_m[i] = static_cast<int16_t>(std::clamp(z_int, -10900, 8848));
        ws.bedrock_m[i]   = static_cast<float>(ws.elevation_m[i]);
        ws.sediment_m[i]  = (ws.elevation_m[i] < 0) ? 180.0f : 18.0f;
    }

    compute_planetary_slope_permille_l00_fb(ws);

    for (size_t i = 0; i < total; ++i) {
        const int16_t z = ws.elevation_m[i];
        if (z <= sheet.sea_level_elevation_m) {
            if (z >= sheet.shelf_min_elev_m) {
                ws.biome_id[i] = sheet.id_continental_shelf; // [ID 02]
            } else {
                ws.biome_id[i] = sheet.id_abyssal_ocean;     // [ID 01]
            }
        } else {
            if (z >= sheet.alpine_high_elev_m ||
                (z >= sheet.alpine_mid_elev_m && ws.slope_permille[i] >= sheet.alpine_slope_thresh_pm)) {
                ws.biome_id[i] = sheet.id_orogenic_alpine;   // [ID 11]
            } else {
                ws.biome_id[i] = sheet.id_savanna_steppe;    // [ID 09]
            }
        }
    }
}

#endif // FB_S01_L01_P01_CRUST_TOPOLOGY_HPP
