// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L05_P01_WATER_ICE_CTHULHU_HPP
#define FB_S01_L05_P01_WATER_ICE_CTHULHU_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 05 (極低温揮発性氷惑星・冥王星型): 第1幕 [L05-P01] (Cycle 2 精密立体造形)
//   - 純粋球面論理格子中心への球面座標再計算
//   - 40K水氷剛体基盤岩の広域起伏 (+260m..+2,680m) ＋ 4条の有限長大円断裂地溝帯 (Virgil Fossae型)
//   - 28個の多重サイズ古代衝突クレーター群 (隆起イジェクタ縁 + 平坦底 + 中央丘)
//   - 赤道暗色ソリン帯 (radiation_u8) ＆ 霜縁・破砕露岩強度 (moisture_u8) の連続符号化 [ID 39]
// =============================================================================

inline float smoothstep_l05_p01(float e0, float e1, float x) noexcept {
    if (e1 <= e0) {
        return (x >= e1) ? 1.0f : 0.0f;
    }
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline void execute_pluto_water_ice_cthulhu_s01_l05_p01_fb(
    const PlutoRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    static constexpr float PI_VAL        = 3.14159265358979323846f;
    static constexpr float GOLDEN_ANGLE  = 2.39996322972865332f;
    static constexpr int32_t NUM_CRATERS = 28;
    static constexpr int32_t NUM_FOSSAE  = 4;

    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x50501010ULL);
    const size_t   total  = ws.total_cells;
    const uint16_t iw_u16 = ws.width;
    const uint16_t ih_u16 = ws.height;
    (void)iw_u16;
    (void)ih_u16;

    // 28個の決定論的古代衝突クレーター
    float cr_x[NUM_CRATERS]{}, cr_y[NUM_CRATERS]{}, cr_z[NUM_CRATERS]{};
    float cr_rad[NUM_CRATERS]{}, cr_depth[NUM_CRATERS]{};
    for (int32_t k = 0; k < NUM_CRATERS; ++k) {
        const float t = (static_cast<float>(k) + 0.5f) / static_cast<float>(NUM_CRATERS);
        const float y_c = std::clamp(
            (1.0f - 2.0f * t) * 0.86f + hash_signed_float_l00_fb(static_cast<uint32_t>(k * 37 + 5), seed32) * 0.08f,
            -0.88f, 0.88f
        );
        const float lon = static_cast<float>(k) * GOLDEN_ANGLE
                        + hash_signed_float_l00_fb(static_cast<uint32_t>(k * 71 + 13), seed32) * 0.50f;
        const float r_xy = std::sqrt(std::max(0.0f, 1.0f - y_c * y_c));
        cr_x[k] = r_xy * std::cos(lon);
        cr_y[k] = y_c;
        cr_z[k] = r_xy * std::sin(lon);

        const float u_sz = hash_unit_float_l00_fb(static_cast<uint32_t>(k * 97 + 29), seed32);
        cr_rad[k]   = (k < 6) ? (0.105f + u_sz * 0.048f) : (0.042f + u_sz * 0.056f);
        cr_depth[k] = 310.0f + u_sz * 410.0f + ((k < 6) ? 160.0f : 0.0f);
    }

    // 4条の有限長大円断裂地溝帯 (Virgil Fossae / Sleipnir Fossa 型 — 閉じた等高線ミミズ模様を完全排除)
    float fs_ax[NUM_FOSSAE]{}, fs_ay[NUM_FOSSAE]{}, fs_az[NUM_FOSSAE]{};
    float fs_nx[NUM_FOSSAE]{}, fs_ny[NUM_FOSSAE]{}, fs_nz[NUM_FOSSAE]{};
    float fs_len[NUM_FOSSAE]{};
    for (int32_t f = 0; f < NUM_FOSSAE; ++f) {
        seed_to_unit_sphere_l00_fb(seed32 + 193U, static_cast<uint32_t>(f * 23 + 7), 0.65f, fs_ax[f], fs_ay[f], fs_az[f]);
        const float ang = hash_signed_float_l00_fb(static_cast<uint32_t>(f * 59 + 17), seed32) * PI_VAL;
        float tx = 0.0f, ty = 1.0f, tz = 0.0f;
        if (std::abs(fs_ay[f]) > 0.85f) { tx = 1.0f; ty = 0.0f; }
        float ux = ty * fs_az[f] - tz * fs_ay[f];
        float uy = tz * fs_ax[f] - tx * fs_az[f];
        float uz = tx * fs_ay[f] - ty * fs_ax[f];
        const float ul = std::max(1.0e-5f, std::sqrt(ux * ux + uy * uy + uz * uz));
        ux /= ul; uy /= ul; uz /= ul;
        const float vx = fs_ay[f] * uz - fs_az[f] * uy;
        const float vy = fs_az[f] * ux - fs_ax[f] * uz;
        const float vz = fs_ax[f] * uy - fs_ay[f] * ux;
        fs_nx[f] = ux * std::cos(ang) + vx * std::sin(ang);
        fs_ny[f] = uy * std::cos(ang) + vy * std::sin(ang);
        fs_nz[f] = uz * std::cos(ang) + vz * std::sin(ang);
        fs_len[f] = 0.34f + hash_unit_float_l00_fb(static_cast<uint32_t>(f * 83 + 31), seed32) * 0.24f;
    }

    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i];
        const float y = ws.ny[i];
        const float z = ws.nz[i];

        ws.volcanic_u8[i]    = 0U;
        ws.sublimation_u8[i] = 0U;

        const float dw_x = fbm_noise_3d_l00_fb(x, y, z, 2.4f, 3, seed32 + 101U);
        const float dw_y = fbm_noise_3d_l00_fb(y, z, x, 2.4f, 3, seed32 + 211U);
        const float dw_z = fbm_noise_3d_l00_fb(z, x, y, 2.4f, 3, seed32 + 307U);
        float wx = x + 0.16f * dw_x;
        float wy = y + 0.12f * dw_y;
        float wz = z + 0.16f * dw_z;
        const float wl = std::max(1.0e-5f, std::sqrt(wx * wx + wy * wy + wz * wz));
        wx /= wl; wy /= wl; wz /= wl;

        // 1. 40K水氷基盤の広域起伏・地塊高地
        const float macro_f = fbm_noise_3d_l00_fb(wx, wy, wz, 2.2f, 4, seed32 + 17U);
        const float meso_f  = fbm_noise_3d_l00_fb(x, y, z, 5.8f, 3, seed32 + 53U);
        const float fine_f  = fbm_noise_3d_l00_fb(x, y, z, 13.0f, 2, seed32 + 89U);
        const float ridge_backbone = 1.0f - std::sqrt(meso_f * meso_f + 0.008f);

        float elev = 880.0f + macro_f * 780.0f + meso_f * 360.0f + fine_f * 140.0f
                   + smoothstep_l05_p01(0.45f, 0.94f, ridge_backbone) * 410.0f;

        // 4条の有限長正断層グラーベン (Virgil Fossae 型)
        float fossae_trough = 0.0f;
        for (int32_t f = 0; f < NUM_FOSSAE; ++f) {
            const float d_center = angular_dist_unit_sphere_l00_fb(x, y, z, fs_ax[f], fs_ay[f], fs_az[f]);
            if (d_center < fs_len[f]) {
                const float plane_d = std::abs(x * fs_nx[f] + y * fs_ny[f] + z * fs_nz[f] + 0.045f * meso_f);
                const float end_taper = 1.0f - smoothstep_l05_p01(fs_len[f] * 0.55f, fs_len[f], d_center);
                const float graben = (1.0f - smoothstep_l05_p01(0.012f, 0.038f, plane_d)) * end_taper;
                if (graben > fossae_trough) {
                    fossae_trough = graben;
                }
            }
        }
        elev -= fossae_trough * 520.0f;

        // 2. 28個の古代衝突クレーター彫刻と縁霜強度計算
        float best_rim_frost = 0.0f;
        for (int32_t k = 0; k < NUM_CRATERS; ++k) {
            const float ang = angular_dist_unit_sphere_l00_fb(x, y, z, cr_x[k], cr_y[k], cr_z[k]);
            if (ang > cr_rad[k] * 1.65f) {
                continue;
            }
            const float r_n = ang / (cr_rad[k] * (1.0f + 0.14f * fine_f));
            if (r_n < 1.55f) {
                const float bowl   = 1.0f - smoothstep_l05_p01(0.68f, 1.02f, r_n);
                const float rim_d  = (r_n - 1.00f) / 0.19f;
                const float rim    = std::exp(-(rim_d * rim_d));
                const float c_peak = (cr_rad[k] >= 0.095f)
                                         ? (std::exp(-(r_n * r_n) / 0.032f) * 280.0f)
                                         : 0.0f;
                elev = elev - bowl * cr_depth[k] + rim * (cr_depth[k] * 0.78f) + c_peak;
                if (rim > best_rim_frost) {
                    best_rim_frost = rim;
                }
                if (c_peak > 40.0f) {
                    best_rim_frost = std::max(best_rim_frost, std::clamp(c_peak / 280.0f, 0.0f, 1.0f));
                }
            }
        }

        const int32_t elev_i = std::clamp<int32_t>(static_cast<int32_t>(std::round(elev)), 220, 2750);
        ws.elevation_m[i] = static_cast<int16_t>(elev_i);
        ws.biome_id[i]    = sheet.id_dark_tholin_highlands; // [ID 39]

        const float frost_high = smoothstep_l05_p01(1280.0f, 2450.0f, static_cast<float>(elev_i));
        const float moist_val  = 40.0f + frost_high * 105.0f + best_rim_frost * 125.0f
                               - fossae_trough * 38.0f + fine_f * 26.0f;
        ws.moisture_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(moist_val)), 8, 250));

        // クトゥルフ赤道暗色ソリン帯: 地形標高・正断層地溝・多重破砕起伏と連動した自然階調 (エアブラシ暗斑を廃止)
        const float eq_band   = std::exp(-((y + 0.08f) * (y + 0.08f)) / 0.28f);
        const float whale_n   = fbm_noise_3d_l00_fb(wx, wy, wz, 2.4f, 3, seed32 + 433U);
        const float strata_n  = fbm_noise_3d_l00_fb(x + 0.2f * dw_x, y + 0.2f * dw_y, z, 6.2f, 3, seed32 + 577U);
        const float basin_low = 1.0f - smoothstep_l05_p01(650.0f, 1950.0f, static_cast<float>(elev_i));
        const float raw_tho   = eq_band * (0.58f + 0.44f * whale_n + 0.26f * strata_n) * (0.62f + 0.38f * basin_low)
                              + fossae_trough * 0.24f;
        const float tholin_w  = std::clamp(
            raw_tho * (1.0f - best_rim_frost * 0.62f) - frost_high * 0.30f,
            0.0f, 1.0f
        );
        ws.radiation_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
            static_cast<int32_t>(std::round(tholin_w * 245.0f)), 0, 245
        ));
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
}

#endif // FB_S01_L05_P01_WATER_ICE_CTHULHU_HPP
