// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L15_P02_DARK_SPOT_SCOOTER_POLAR_COLLAR_HPP
#define FB_S01_L15_P02_DARK_SPOT_SCOOTER_POLAR_COLLAR_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L15_P01)_internal_heat_retrograde_methane.hpp"

// =============================================================================
// 天体クラス 15 (巨大氷惑星・海王星/天王星型): 第2幕 [L15-P02]
//   極域環状カラー [ID 115]・歪んだ大暗斑渦群 [ID 113]・
//   メタン氷晶伴雲/スクーター白雲列 [ID 111] の形成 (球面論理近傍)
// =============================================================================

inline void execute_uranian_dark_spot_scooter_polar_collar_s01_l15_p02_fb(
    const UranianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0xF0F02020ULL);
    const size_t total = ws.total_cells;
    const uint16_t w = ws.width;
    const uint16_t h = ws.height;

    // シード変動付き3つの大暗斑中心 (GDS・NGDS・副暗斑)
    const float gds_lat[3] = {
        -0.37f + hash_signed_float_l00_fb(1U, seed32) * 0.08f,
         0.45f + hash_signed_float_l00_fb(2U, seed32) * 0.08f,
        -0.58f + hash_signed_float_l00_fb(3U, seed32) * 0.06f
    };
    const float gds_lon[3] = {
        hash_signed_float_l00_fb(4U, seed32) * 1.6f,
        hash_signed_float_l00_fb(5U, seed32) * 2.2f + 1.4f,
        hash_signed_float_l00_fb(6U, seed32) * 2.2f - 1.7f
    };
    const float gds_ry[3] = {0.25f, 0.21f, 0.18f};
    const float gds_rx[3] = {0.72f, 0.58f, 0.46f};

    float*   polar_score  = ws.scratch_f32_0;
    uint8_t* polar_elig   = ws.scratch_u8_0;
    float*   gds_score    = ws.scratch_f32_1;
    uint8_t* gds_elig     = ws.scratch_u8_1;
    float*   cirrus_score = ws.scratch_f32_2;
    uint8_t* cirrus_elig  = ws.scratch_u8_2;
    (void)w;
    (void)h;

    const float scooter_lon_p = hash_signed_float_l00_fb(9U, seed32) * 2.0f;

    for (size_t i = 0; i < total; ++i) {
        polar_score[i]  = 0.0f;
        polar_elig[i]   = 0U;
        gds_score[i]    = 0.0f;
        gds_elig[i]     = 0U;
        cirrus_score[i] = 0.0f;
        cirrus_elig[i]  = 0U;

        const float lon = static_cast<float>(ws.lon_mrad[i]) * 0.001f;
        const float sx = ws.nx[i];
        const float sy = ws.ny[i];
        const float sz = ws.nz[i];

        const float w0 = fbm_noise_3d_l00_fb(sx, sy * 2.6f, sz, 3.6f, 3, seed32 + 23U);
        const float w1 = fbm_noise_3d_l00_fb(sx * 1.4f, sy * 4.2f, sz * 1.4f, 6.5f, 2, seed32 + 41U);
        const float abs_lat_w = std::abs(sy) + 0.085f * w0 + 0.035f * w1;

        // 1. 極域環状カラー・温和極渦 [ID 115]
        const float p_sc = std::max(0.0f, abs_lat_w - 0.72f) * 3.2f;
        polar_score[i] = p_sc;
        if (p_sc > 0.06f) polar_elig[i] = 1U;

        // 2. 歪んだ大暗斑渦スコア [ID 113] (楕円をドメインワープして有機的な傾圧渦に)
        const float y_w   = sy + 0.055f * w0 + 0.025f * w1;
        const float lon_w = lon + 0.16f * w0 + 0.07f * w1;
        float best_gds = 0.0f;
        float best_rim = 0.0f;
        for (int v = 0; v < 3; ++v) {
            const float dy = (y_w - gds_lat[v]) / gds_ry[v];
            float dl_signed = lon_w - gds_lon[v];
            while (dl_signed > 3.14159265f) dl_signed -= 6.28318530f;
            while (dl_signed < -3.14159265f) dl_signed += 6.28318530f;
            const float dx_s = dl_signed / gds_rx[v];
            const float dist = std::sqrt(dx_s * dx_s + dy * dy);
            best_gds = std::max(best_gds, std::max(0.0f, 1.0f - dist));
            // 伴雲 (GDS 極側・後縁のみの三日月型プルームに制限し目玉焼きリングを回避)
            if (dist > 0.85f && dist < 1.55f) {
                const float wake = std::exp(-std::pow((dist - 1.12f) / 0.24f, 2.0f));
                const float pole_sign = (gds_lat[v] < 0.0f) ? -1.0f : 1.0f;
                const float flank = std::clamp(0.55f * (dy * pole_sign) + 0.45f * dx_s + 0.15f, 0.0f, 1.0f);
                best_rim = std::max(best_rim, wake * flank);
            }
        }
        gds_score[i] = best_gds;
        if (best_gds > 0.06f) gds_elig[i] = 1U;

        // 3. 高層メタン氷晶伴雲・スクーター白雲列 [ID 111]
        const float scooter_band = std::max(
            std::exp(-std::pow((std::abs(sy + 0.06f * w0) - 0.42f) / 0.14f, 2.0f)),
            0.78f * std::exp(-std::pow((std::abs(sy + 0.05f * w0) - 0.26f) / 0.09f, 2.0f))
        );
        const float streak_n = std::max(0.0f, fbm_noise_3d_l00_fb(sx * 0.9f, sy * 5.2f, sz * 0.9f + scooter_lon_p * 0.2f, 5.4f, 3, seed32 + 83U));
        const float c_sc = std::max(best_rim * (0.68f + 0.32f * std::max(0.0f, w1)), scooter_band * streak_n * 1.65f);
        cirrus_score[i] = c_sc;
        if (c_sc > 0.12f && abs_lat_w < 0.78f) cirrus_elig[i] = 1U;
    }

    // 目標: 115 極域カラー ~7.2% (4-10%), 113 初期大暗斑 ~6.9% (P03で116+117に4.3%譲り残~2.6%), 111 伴雲/スクーター ~4.6% (2-7%)
    const float th_polar  = l15_uranian_detail::sparse_quantile_256(polar_score,  polar_elig,  1.20f, 0.072f, 0.14f, total);
    const float th_gds    = l15_uranian_detail::sparse_quantile_256(gds_score,    gds_elig,    1.00f, 0.069f, 0.08f, total);
    const float th_cirrus = l15_uranian_detail::sparse_quantile_256(cirrus_score, cirrus_elig, 1.15f, 0.046f, 0.18f, total);

    for (size_t i = 0; i < total; ++i) {
        if (polar_elig[i] && polar_score[i] > th_polar) {
            const float pt = std::clamp((polar_score[i] - th_polar) / std::max(0.10f, 0.90f - th_polar), 0.0f, 1.0f);
            // 極域環状カラー波打ち + 中心の温和極渦の窪み
            const float collar_h = (pt < 0.55f) ? (100.0f + pt * 300.0f) : (230.0f - (pt - 0.55f) * 860.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(collar_h)), -300, 300));
            ws.biome_id[i]    = sheet.id_polar_collar_vortex;
            continue;
        }
        if (gds_elig[i] && gds_score[i] > th_gds) {
            const float gt = std::clamp((gds_score[i] - th_gds) / std::max(0.08f, 1.0f - th_gds), 0.0f, 1.0f);
            ws.elevation_m[i]  = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(-620.0f - gt * 780.0f)), -1500, -580));
            ws.biome_id[i]     = sheet.id_great_dark_spot;
            ws.aux_metric_m[i] = static_cast<int32_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(50.0f + gt * 950.0f)), 50, 1000));
            continue;
        }
        if (cirrus_elig[i] && cirrus_score[i] > th_cirrus) {
            const float ct = std::clamp((cirrus_score[i] - th_cirrus) / std::max(0.08f, 1.0f - th_cirrus), 0.0f, 1.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(880.0f + ct * 1550.0f)), 760, 2600));
            ws.biome_id[i]    = sheet.id_methane_cirrus_spires;
        }
    }

    l15_uranian_detail::recompute_sphere_slope_permille(ws);
}

#endif // FB_S01_L15_P02_DARK_SPOT_SCOOTER_POLAR_COLLAR_HPP
