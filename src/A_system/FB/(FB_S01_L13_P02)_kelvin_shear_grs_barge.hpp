// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L13_P02_KELVIN_SHEAR_GRS_BARGE_HPP
#define FB_S01_L13_P02_KELVIN_SHEAR_GRS_BARGE_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L13_P01)_taylor_column_zones_belts.hpp"

// =============================================================================
// 天体クラス 13 (巨大ガス惑星・木星型): 第2幕 [L13-P02]
//   超音速ジェットシアー・シェブロン乱流帯 [ID 96]・大赤斑/白斑群 [ID 97]・
//   低気圧性暗色バージ [ID 98] の形成
// =============================================================================

inline void execute_jovian_kelvin_shear_grs_barge_s01_l13_p02_fb(
    const JovianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0xD0D02020ULL);
    const size_t total = ws.total_cells;
    const uint16_t w = ws.width;
    const uint16_t h = ws.height;

    // 5個の反低気圧性暴風渦 (大赤斑 GRS + Oval BA + 大小3白斑) を共通配置から取得
    constexpr int32_t kStormCnt = 5;
    l13_jovian_detail::JovianStormSpec storms[kStormCnt]{};
    l13_jovian_detail::build_jovian_storms(ws.seed, storms);

    float*   shear_score  = ws.scratch_f32_0;
    float*   storm_score  = ws.scratch_f32_1;
    float*   storm_phase  = ws.scratch_f32_2;
    float*   barge_score  = ws.scratch_f32_3;
    uint8_t* shear_elig   = ws.scratch_u8_0;
    uint8_t* storm_elig   = ws.scratch_u8_1;
    uint8_t* storm_is_grs = ws.scratch_u8_2;
    uint8_t* barge_elig   = ws.scratch_u8_3;
    (void)w;
    (void)h;

    for (size_t i = 0; i < total; ++i) {
        const float lat = static_cast<float>(ws.lat_mrad[i]) * 0.001f;
        const float lon = static_cast<float>(ws.lon_mrad[i]) * 0.001f;
        const float sx = ws.nx[i];
        const float sy = ws.ny[i];
        const float sz = ws.nz[i];
        shear_score[i]  = 0.0f;
        storm_score[i]  = 0.0f;
        storm_phase[i]  = 0.0f;
        barge_score[i]  = 0.0f;
        shear_elig[i]   = 0U;
        storm_elig[i]   = 0U;
        storm_is_grs[i] = 0U;
        barge_elig[i]   = 0U;

        const float chev = fbm_noise_3d_l00_fb(sx * 2.8f, sy * 7.5f, sz * 2.8f, 4.2f, 3, seed32 + 17U);
        const float prox = static_cast<float>(ws.aux_metric_m[i]) * 0.001f;
        if (std::abs(sy) < 0.88f && prox > 0.10f) {
            shear_score[i] = prox * (0.75f + 0.35f * (0.5f + 0.5f * chev));
            shear_elig[i]  = 1U;
        }

        // 褐色ベルト内の引き伸ばされた低気圧バージ
        if (ws.biome_id[i] == sheet.id_ammonium_brown_belt && std::abs(sy) < 0.84f) {
            const float bf = -fbm_noise_3d_l00_fb(sx * 1.2f, sy * 4.6f, sz * 1.2f, 5.0f, 3, seed32 + 41U);
            barge_score[i] = bf;
            if (bf > 0.05f) barge_elig[i] = 1U;
        }

        // 大赤斑 (GRS)・ホワイトオーバル群 (盤面正規化座標で真の横長楕円渦)
        float best_st = 0.0f;
        uint8_t best_grs = 0U;
        float best_ang = 0.0f;
        for (int32_t k = 0; k < kStormCnt; ++k) {
            const float dl = l13_jovian_detail::wrap_lon_pi(lon - storms[k].lon);
            const float dlat = lat - storms[k].lat;
            const float ux = dl / storms[k].r_lon;
            const float vy = (dlat - dl * storms[k].tilt) / storms[k].r_lat;
            const float ang = std::atan2(vy, ux);
            const float rad_dist = std::sqrt(ux * ux + vy * vy);
            // 反低気圧渦の接線方向フィラメント揺らぎ
            const float swirl_edge = 0.08f * chev + 0.05f * std::sin(ang * 2.0f + rad_dist * 7.0f);
            const float r2 = ux * ux + vy * vy + swirl_edge;
            if (r2 < 1.32f) {
                const float val = std::max(0.0f, 1.32f - r2);
                if (val > best_st) {
                    best_st  = val;
                    best_grs = storms[k].is_grs ? 1U : 0U;
                    best_ang = 0.5f + 0.5f * std::sin(ang * 2.0f + rad_dist * 10.5f + chev * 2.4f);
                }
            }
        }
        storm_score[i]  = best_st;
        storm_is_grs[i] = best_grs;
        storm_phase[i]  = best_ang;
        if (best_st > 0.06f) storm_elig[i] = 1U;
    }

    auto sparse_q = [&](const float* sc, const uint8_t* el, float fmax, float target_g, float min_fl) -> float {
        uint32_t cnt = 0U;
        for (size_t i = 0; i < total; ++i) cnt += el[i];
        if (cnt == 0U) return fmax + 1.0f;
        const float frac = std::clamp((target_g * static_cast<float>(total)) / static_cast<float>(cnt), 0.05f, 0.94f);
        return std::max(min_fl, l13_jovian_detail::quantile_threshold_256(sc, el, total, 0.0f, fmax, frac));
    };

    // 目標: 96 Jet Shear ~11.0% (5-15%), 98 Barge ~5.2% (2-8%), 97 Megastorm ~2.4% (1-5%)
    const float th_shear = sparse_q(shear_score, shear_elig, 1.2f, 0.115f, 0.12f);
    const float th_barge = sparse_q(barge_score, barge_elig, 1.0f, 0.060f, 0.10f);
    const float th_storm = sparse_q(storm_score, storm_elig, 1.4f, 0.024f, 0.14f);

    for (size_t i = 0; i < total; ++i) {
        if (shear_elig[i] && shear_score[i] > th_shear) {
            const float chev_z = fbm_noise_3d_l00_fb(ws.nx[i] * 2.5f, ws.ny[i] * 6.5f, ws.nz[i] * 2.5f, 7.2f, 2, seed32 + 127U);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(-180.0f + chev_z * 210.0f)), -550, 220));
            ws.biome_id[i]    = sheet.id_supersonic_jet_shear;
        }

        if (barge_elig[i] && barge_score[i] > th_barge) {
            const float depth_b = -880.0f - std::min(1.0f, (barge_score[i] - th_barge) * 2.2f) * 580.0f;
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(depth_b)), -1550, -760));
            ws.biome_id[i]    = sheet.id_cyclonic_filament_barge;
        }

        if (storm_elig[i] && storm_score[i] > th_storm) {
            const float t_st = std::clamp((storm_score[i] - th_storm) / std::max(0.10f, 1.32f - th_storm), 0.0f, 1.0f);
            const float dome = (storm_is_grs[i] != 0U)
                                   ? (640.0f + std::sqrt(t_st) * 1650.0f)
                                   : (520.0f + std::sqrt(t_st) * 1150.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(dome)), 450, 2600));
            ws.biome_id[i]    = sheet.id_anticyclonic_megastorm;
            // moisture_u8 に GRS(180..250) vs ホワイトオーバル白斑(20..95) + 渦フィラメント位相を符号化
            const float spiral_mix = 0.55f * t_st + 0.45f * storm_phase[i];
            if (storm_is_grs[i] != 0U) {
                ws.moisture_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(175.0f + spiral_mix * 75.0f)), 170, 252));
            } else {
                ws.moisture_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(18.0f + spiral_mix * 72.0f)), 16, 96));
            }
        }
    }

    l13_jovian_detail::recompute_sphere_slope_permille(ws);
}

#endif // FB_S01_L13_P02_KELVIN_SHEAR_GRS_BARGE_HPP
