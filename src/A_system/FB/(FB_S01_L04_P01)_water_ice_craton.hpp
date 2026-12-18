// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L04_P01_WATER_ICE_CRATON_HPP
#define FB_S01_L04_P01_WATER_ICE_CRATON_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 04 (炭化水素流体惑星・タイタン型): 第1幕 [L04-P01] (Cycle 2 精密立体造形)
//   - 純粋球面論理格子中心評価
//   - ID 28 湿潤極海を 18..22% に適正化し、メイダ島弧＋深いフィヨルド湾入を構築
//   - 4個のドメインワープ ザナドゥ大陸 + 急峻ミスリム衝上断層山脈 (+760m..+2,680m)
//   - 5個の乾季蒸発プラヤ盆地 [ID 31] (約 1.8..2.6%) + 起伏豊かな砂丘低地
// =============================================================================

inline float smoothstep_l04_p01(float e0, float e1, float x) noexcept {
    if (e1 <= e0) {
        return (x >= e1) ? 1.0f : 0.0f;
    }
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline void execute_titan_water_ice_craton_s01_l04_p01_fb(
    const TitanRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    static constexpr float PI_VAL       = 3.14159265358979323846f;
    static constexpr float GOLDEN_ANGLE = 2.39996322972865332f;
    static constexpr int32_t NUM_CRATON = 5;
    static constexpr int32_t NUM_LAKES  = 2;
    static constexpr int32_t NUM_PLAYAS = 6;

    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x40401010ULL);
    const size_t   total  = ws.total_cells;
    const uint16_t iw_u16 = ws.width;
    const uint16_t ih_u16 = ws.height;
    (void)iw_u16;
    (void)ih_u16;

    const float wet_pole_sign = (((static_cast<uint32_t>(ws.seed ^ 0x40402020ULL)) & 1U) == 0U) ? 1.0f : -1.0f;

    // 5個の非対称大陸群 (主ザナドゥ巨大陸塊 + 突出半島 + 対蹠中型大陸 + 2島嶼弧/高地)
    struct CratonShapeST {
        float x, y, z;
        float ux, uy, uz;
        float vx, vy, vz;
        float rx_rad, ry_rad;
        float rot_cos, rot_sin;
        float phase;
        float weight;
    };
    CratonShapeST cratons[NUM_CRATON]{};
    const float lon_anchor = hash_signed_float_l00_fb(17U, seed32) * PI_VAL;
    for (int32_t k = 0; k < NUM_CRATON; ++k) {
        const uint32_t hk = static_cast<uint32_t>(k * 73 + 29);
        float y_c = 0.0f, lon = 0.0f, rx = 0.5f, ry = 0.3f, wt = 1.0f;
        if (k == 0) {
            // 主ザナドゥ巨大大陸 (東西に不規則に広がる非対称主大陸)
            y_c = -0.18f * wet_pole_sign + hash_signed_float_l00_fb(hk, seed32) * 0.20f;
            lon = lon_anchor;
            rx  = 1.02f + 0.16f * hash_unit_float_l00_fb(hk + 7U, seed32);
            ry  = 0.50f + 0.10f * hash_unit_float_l00_fb(hk + 13U, seed32);
            wt  = 1.08f;
        } else if (k == 1) {
            // 主大陸から斜めに張り出す半島の枝尾根
            y_c = std::clamp(cratons[0].y + hash_signed_float_l00_fb(hk, seed32) * 0.34f, -0.58f, 0.52f);
            lon = lon_anchor + (0.68f + 0.35f * hash_unit_float_l00_fb(hk + 7U, seed32)) * (hash_signed_float_l00_fb(hk + 3U, seed32) >= 0.0f ? 1.0f : -1.0f);
            rx  = 0.62f + 0.12f * hash_unit_float_l00_fb(hk + 13U, seed32);
            ry  = 0.34f + 0.08f * hash_unit_float_l00_fb(hk + 19U, seed32);
            wt  = 0.96f;
        } else if (k == 2) {
            // 反対半球側の中規模大陸 (緯度をずらして斜め配置)
            y_c = 0.06f * wet_pole_sign + hash_signed_float_l00_fb(hk, seed32) * 0.30f;
            lon = lon_anchor + PI_VAL * 0.88f + hash_signed_float_l00_fb(hk + 7U, seed32) * 0.55f;
            rx  = 0.70f + 0.12f * hash_unit_float_l00_fb(hk + 13U, seed32);
            ry  = 0.42f + 0.09f * hash_unit_float_l00_fb(hk + 19U, seed32);
            wt  = 1.00f;
        } else {
            // 中〜小規模の亜大陸・山岳半島 (ランダム経度・緯度差)
            y_c = -0.26f * wet_pole_sign + hash_signed_float_l00_fb(hk, seed32) * 0.42f;
            lon = lon_anchor + (k == 3 ? -1.45f : 1.72f) + hash_signed_float_l00_fb(hk + 7U, seed32) * 0.48f;
            rx  = 0.40f + 0.11f * hash_unit_float_l00_fb(hk + 13U, seed32);
            ry  = 0.25f + 0.08f * hash_unit_float_l00_fb(hk + 19U, seed32);
            wt  = 0.90f;
        }
        const float r_xy = std::sqrt(std::max(0.0f, 1.0f - y_c * y_c));
        CratonShapeST& cs = cratons[k];
        cs.x = r_xy * std::cos(lon);
        cs.y = y_c;
        cs.z = r_xy * std::sin(lon);
        const float ref_x = (std::abs(cs.y) < 0.85f) ? 0.0f : 1.0f;
        const float ref_y = (std::abs(cs.y) < 0.85f) ? 1.0f : 0.0f;
        float ux = ref_y * cs.z, uy = -ref_x * cs.z, uz = ref_x * cs.y - ref_y * cs.x;
        const float ulen = std::max(1.0e-5f, std::sqrt(ux * ux + uy * uy + uz * uz));
        cs.ux = ux / ulen; cs.uy = uy / ulen; cs.uz = uz / ulen;
        cs.vx = cs.y * cs.uz - cs.z * cs.uy;
        cs.vy = cs.z * cs.ux - cs.x * cs.uz;
        cs.vz = cs.x * cs.uy - cs.y * cs.ux;
        const float rot = hash_signed_float_l00_fb(hk + 31U, seed32) * 1.15f;
        cs.rot_cos = std::cos(rot);
        cs.rot_sin = std::sin(rot);
        cs.rx_rad  = rx;
        cs.ry_rad  = ry;
        cs.phase   = hash_unit_float_l00_fb(hk + 41U, seed32) * 6.2831853f;
        cs.weight  = wt;
    }

    // 中緯度湿潤内陸メタン湖 2個 (オンタリオ湖型)
    float lk_x[NUM_LAKES]{}, lk_y[NUM_LAKES]{}, lk_z[NUM_LAKES]{}, lk_rad[NUM_LAKES]{};
    for (int32_t l = 0; l < NUM_LAKES; ++l) {
        const float y_c = wet_pole_sign * (0.28f + hash_unit_float_l00_fb(static_cast<uint32_t>(l * 41 + 9), seed32) * 0.25f);
        const float lon = static_cast<float>(l) * 3.14159f + 0.9f
                        + hash_signed_float_l00_fb(static_cast<uint32_t>(l * 79 + 23), seed32) * 0.8f;
        const float r_xy = std::sqrt(std::max(0.0f, 1.0f - y_c * y_c));
        lk_x[l]   = r_xy * std::cos(lon);
        lk_y[l]   = y_c;
        lk_z[l]   = r_xy * std::sin(lon);
        lk_rad[l] = (l == 0) ? 0.125f : 0.088f;
    }

    // 6個の不定形・湾入乾季蒸発プラヤ低地盆地 (ID 31: 大陸北端張り付き＆円盤スタンプを廃止)
    struct PlayaShapeST {
        float x, y, z;
        float ux, uy, uz;
        float vx, vy, vz;
        float rx, ry;
        float phase;
    };
    PlayaShapeST playas[NUM_PLAYAS]{};
    for (int32_t p = 0; p < NUM_PLAYAS; ++p) {
        const uint32_t hp = static_cast<uint32_t>(p * 97 + 13);
        const bool is_dry_hem = (p < 3);
        const float y_c = is_dry_hem
                              ? (-wet_pole_sign * (0.50f + hash_unit_float_l00_fb(hp, seed32) * 0.30f))
                              : (hash_signed_float_l00_fb(hp + 5U, seed32) * 0.42f);
        const float lon = lon_anchor + static_cast<float>(p) * GOLDEN_ANGLE
                        + hash_signed_float_l00_fb(hp + 11U, seed32) * 0.85f;
        const float r_xy = std::sqrt(std::max(0.0f, 1.0f - y_c * y_c));
        PlayaShapeST& ps = playas[p];
        ps.x = r_xy * std::cos(lon);
        ps.y = y_c;
        ps.z = r_xy * std::sin(lon);
        const float ref_x = (std::abs(ps.y) < 0.85f) ? 0.0f : 1.0f;
        const float ref_y = (std::abs(ps.y) < 0.85f) ? 1.0f : 0.0f;
        float ux = ref_y * ps.z, uy = -ref_x * ps.z, uz = ref_x * ps.y - ref_y * ps.x;
        const float ulen = std::max(1.0e-5f, std::sqrt(ux * ux + uy * uy + uz * uz));
        ps.ux = ux / ulen; ps.uy = uy / ulen; ps.uz = uz / ulen;
        ps.vx = ps.y * ps.uz - ps.z * ps.uy;
        ps.vy = ps.z * ps.ux - ps.x * ps.uz;
        ps.vz = ps.x * ps.uy - ps.y * ps.ux;
        const float base_r = 0.125f + 0.055f * hash_unit_float_l00_fb(hp + 23U, seed32);
        const float asp = 1.45f + 0.70f * hash_unit_float_l00_fb(hp + 31U, seed32);
        ps.rx = base_r * asp;
        ps.ry = base_r / std::sqrt(asp);
        ps.phase = hash_unit_float_l00_fb(hp + 41U, seed32) * 6.2831853f;
    }

    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i];
        const float y = ws.ny[i];
        const float z = ws.nz[i];

        ws.sublimation_u8[i] = 0U;
        ws.volcanic_u8[i]    = 0U;

        const float dw_x = fbm_noise_3d_l00_fb(x, y, z, 2.5f, 3, seed32 + 101U);
        const float dw_y = fbm_noise_3d_l00_fb(y, z, x, 2.5f, 3, seed32 + 211U);
        const float dw_z = fbm_noise_3d_l00_fb(z, x, y, 2.5f, 3, seed32 + 307U);
        float wx = x + 0.19f * dw_x;
        float wy = y + 0.14f * dw_y;
        float wz = z + 0.19f * dw_z;
        const float w_len = std::max(1.0e-5f, std::sqrt(wx * wx + wy * wy + wz * wz));
        wx /= w_len; wy /= w_len; wz /= w_len;

        // 1. 赤道・低地ソリン砂丘盤面ベース (+120m .. +440m の豊かな丘陵起伏で直線河川を防止)
        const float macro_n  = fbm_noise_3d_l00_fb(wx, wy, wz, 2.2f, 3, seed32 + 19U);
        const float meso_n   = fbm_noise_3d_l00_fb(x, y, z, 5.6f, 3, seed32 + 41U);
        const float fine_n   = fbm_noise_3d_l00_fb(x, y, z, 11.5f, 2, seed32 + 67U);
        const float ridge_bg = 1.0f - std::sqrt(meso_n * meso_n + 0.015f);
        float elev = 215.0f + macro_n * 195.0f + meso_n * 115.0f + ridge_bg * 95.0f + fine_n * 38.0f;

        // 2. ザナドゥ古代水氷大陸群 (大小階層化＋非対称輪郭)
        float craton_cov = 0.0f;
        for (int32_t k = 0; k < NUM_CRATON; ++k) {
            const CratonShapeST& cs = cratons[k];
            const float dot_c = wx * cs.x + wy * cs.y + wz * cs.z;
            if (dot_c < 0.0f) {
                continue;
            }
            const float lu = wx * cs.ux + wy * cs.uy + wz * cs.uz;
            const float lv = wx * cs.vx + wy * cs.vy + wz * cs.vz;
            const float rx = (lu * cs.rot_cos - lv * cs.rot_sin);
            const float ry = (lu * cs.rot_sin + lv * cs.rot_cos);
            const float ang = std::acos(std::clamp(dot_c, -1.0f, 1.0f));
            const float pl  = std::max(1.0e-5f, std::sqrt(lu * lu + lv * lv));
            const float ex  = (rx * ang / pl) / cs.rx_rad;
            const float ey  = (ry * ang / pl) / cs.ry_rad;
            const float az  = std::atan2(ey, ex);
            const float lobe = 1.0f + 0.22f * std::cos(2.0f * az + cs.phase)
                                    + 0.15f * std::sin(3.0f * az - cs.phase)
                                    + 0.09f * std::cos(5.0f * az + 1.3f * cs.phase);
            const float d_n = std::sqrt(ex * ex + ey * ey) / lobe + 0.18f * meso_n + 0.08f * fine_n;
            const float c_w = (1.0f - smoothstep_l04_p01(0.42f, 1.00f, d_n)) * cs.weight;
            if (c_w > craton_cov) {
                craton_cov = std::min(1.0f, c_w);
            }
        }
        const float fold_in_a = fbm_noise_3d_l00_fb(wx, wy, wz, 4.4f, 3, seed32 + 503U);
        const float fold_in_b = fbm_noise_3d_l00_fb(wx + 0.4f, wy - 0.3f, wz + 0.2f, 7.0f, 2, seed32 + 601U);
        const float rdg_a = 1.0f - std::sqrt(fold_in_a * fold_in_a + 0.005f);
        const float rdg_b = 1.0f - std::sqrt(fold_in_b * fold_in_b + 0.008f);
        const float mithrim_spine = std::pow(smoothstep_l04_p01(0.42f, 0.95f, rdg_a), 1.45f) * 0.72f
                                  + std::pow(smoothstep_l04_p01(0.50f, 0.96f, rdg_b), 1.35f) * 0.28f;

        const float xanadu_lift = craton_cov * (820.0f + 460.0f * (0.5f + 0.5f * meso_n) + 1500.0f * mithrim_spine);
        elev += xanadu_lift;

        // 乾燥極側は適度なステップ地形 (+160m..+680m) と離散丘陵のみに抑え、人工的帯状高地を作らない
        const float dry_hem = (-y * wet_pole_sign);
        if (dry_hem > 0.48f) {
            const float up_t = smoothstep_l04_p01(0.48f, 0.92f, dry_hem);
            const float subpolar_dome = smoothstep_l04_p01(0.10f, 0.65f, macro_n + 0.35f * meso_n);
            elev += up_t * (120.0f + 260.0f * subpolar_dome + 420.0f * mithrim_spine * subpolar_dome);
        }

        // 3. 湿潤極海盆地 (ID 28: 約 18..22% — クラーケン海 / リゲイア海型フィヨルド＋メイダ群島)
        const float py_wet = y * wet_pole_sign;
        const float bay_n  = fbm_noise_3d_l00_fb(wx, wy, wz, 4.8f, 3, seed32 + 709U);
        const float isl_n  = fbm_noise_3d_l00_fb(x, y, z, 9.2f, 3, seed32 + 811U);
        const float sea_thresh = 0.735f + 0.105f * dw_y + 0.075f * bay_n;
        if (py_wet > sea_thresh - 0.11f) {
            const float shore_in = smoothstep_l04_p01(sea_thresh - 0.11f, sea_thresh, py_wet);
            const float basin_in = smoothstep_l04_p01(sea_thresh, sea_thresh + 0.18f, py_wet);
            const float mayda_isl = smoothstep_l04_p01(0.24f, 0.46f, isl_n)
                                  * (1.0f - smoothstep_l04_p01(0.84f, 0.94f, py_wet));
            const float sea_pull = shore_in * 245.0f + basin_in * (720.0f - mayda_isl * 810.0f);
            elev -= sea_pull;
            if (py_wet > sea_thresh && mayda_isl < 0.52f) {
                const float d_depth = std::clamp((py_wet - sea_thresh) / 0.22f, 0.0f, 1.0f);
                const float bed_target = -26.0f - 620.0f * d_depth * (0.4f + 0.6f * d_depth) + meso_n * 42.0f;
                elev = std::min(elev, bed_target);
            }
        }

        // 4. 中緯度湿潤内陸メタン湖 2個
        for (int32_t l = 0; l < NUM_LAKES; ++l) {
            const float ang = angular_dist_unit_sphere_l00_fb(wx, wy, wz, lk_x[l], lk_y[l], lk_z[l]);
            const float ang_n = ang / (lk_rad[l] * (1.0f + 0.26f * bay_n));
            if (ang_n < 1.38f) {
                const float bowl = 1.0f - smoothstep_l04_p01(0.75f, 1.38f, ang_n);
                elev = elev * (1.0f - bowl) + (-165.0f + meso_n * 35.0f) * bowl;
            }
        }

        // 5. 6個の不定形・湾入乾季プラヤ低地盆地 (ID 31: 円盤スタンプ完全廃止)
        float best_playa_sub = 0.0f;
        for (int32_t p = 0; p < NUM_PLAYAS; ++p) {
            const PlayaShapeST& ps = playas[p];
            const float dp = wx * ps.x + wy * ps.y + wz * ps.z;
            if (dp < 0.55f) {
                continue;
            }
            const float lu = wx * ps.ux + wy * ps.uy + wz * ps.uz;
            const float lv = wx * ps.vx + wy * ps.vy + wz * ps.vz;
            const float ang = std::acos(std::clamp(dp, -1.0f, 1.0f));
            const float pl  = std::max(1.0e-5f, std::sqrt(lu * lu + lv * lv));
            const float ex  = (lu * ang / pl) / ps.rx;
            const float ey  = (lv * ang / pl) / ps.ry;
            const float az  = std::atan2(ey, ex);
            const float embay = 1.0f + 0.28f * std::cos(2.0f * az + ps.phase)
                                     + 0.20f * std::sin(3.0f * az - ps.phase)
                                     + 0.14f * std::cos(5.0f * az);
            const float ang_n = std::sqrt(ex * ex + ey * ey) / (embay * (1.0f + 0.26f * bay_n)) + 0.10f * fine_n;
            if (ang_n < 1.28f) {
                const float rim_w = smoothstep_l04_p01(0.92f, 1.06f, ang_n) * (1.0f - smoothstep_l04_p01(1.06f, 1.26f, ang_n));
                const float pan_w = 1.0f - smoothstep_l04_p01(0.70f, 1.00f, ang_n);
                elev += rim_w * 52.0f;
                if (elev > 0.0f && craton_cov < 0.42f) {
                    if (pan_w > 0.05f) {
                        const float floor_z = 24.0f + (1.0f - pan_w) * 42.0f + fine_n * 8.0f;
                        elev = elev * (1.0f - pan_w * 0.92f) + floor_z * (pan_w * 0.92f);
                    }
                    const float sub_f = (ang_n <= 1.0f)
                                            ? (128.0f + (1.0f - ang_n) * 122.0f)
                                            : (128.0f * (1.28f - ang_n) / 0.28f);
                    if (sub_f > best_playa_sub) {
                        best_playa_sub = sub_f;
                    }
                }
            }
        }
        if (best_playa_sub > 0.5f && elev > 0.0f) {
            const int32_t sub_val = static_cast<int32_t>(std::round(best_playa_sub));
            ws.sublimation_u8[i] = static_cast<uint8_t>(std::clamp(sub_val, 0, 250));
        }

        int32_t z_int = static_cast<int32_t>(std::round(elev));
        if (z_int == sheet.sea_level_elevation_m) {
            z_int = sheet.zero_offset_elevation_m;
        }
        ws.elevation_m[i] = static_cast<int16_t>(std::clamp(z_int, -780, 2750));
    }

    const int32_t iw = static_cast<int32_t>(ws.width);
    const int32_t ih = static_cast<int32_t>(ws.height);
    const float run_m = std::max(1000.0f, ws.slope_reference_run_m);
    for (int32_t r = 0; r < ih; ++r) {
        for (int32_t c = 0; c < iw; ++c) {
            const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
            const int32_t z0 = ws.elevation_m[idx];
            int32_t max_dz = 0;
            for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                const int32_t nidx = get_sphere_neighbor_index_l00_fb(c, r, d, iw, ih);
                if (nidx >= 0) {
                    const int32_t dz = std::abs(z0 - static_cast<int32_t>(ws.elevation_m[nidx]));
                    if (dz > max_dz) {
                        max_dz = dz;
                    }
                }
            }
            const int32_t pm = static_cast<int32_t>((static_cast<float>(max_dz) * 1000.0f) / run_m);
            ws.slope_permille[idx] = static_cast<uint16_t>(std::clamp(pm, 0, 65535));
        }
    }

    for (size_t i = 0; i < total; ++i) {
        const int16_t z = ws.elevation_m[i];
        if (z > sheet.sea_level_elevation_m &&
            (z >= sheet.bedrock_high_elev_m ||
             (z >= sheet.bedrock_mid_elev_m && ws.slope_permille[i] >= sheet.bedrock_slope_pm))) {
            ws.biome_id[i] = sheet.id_water_ice_bedrock_highlands;
            ws.sublimation_u8[i] = 0U;
        } else {
            ws.biome_id[i] = sheet.id_tholin_erg_dune_field;
        }
    }
}

#endif // FB_S01_L04_P01_WATER_ICE_CRATON_HPP
