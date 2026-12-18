// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L16_P02_FLASH_STEAM_CORIOLIS_L2_NOZZLE_HPP
#define FB_S01_L16_P02_FLASH_STEAM_CORIOLIS_L2_NOZZLE_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L16_P01)_bow_shock_core_decompression_magma.hpp"

// =============================================================================
// 天体クラス 16 (大気散逸・蒸発コア惑星・クトニア型): 第2幕 [L16-P02]
//   反恒星側L2超臨界噴出ノズル [ID 124]・コリオリ湾曲プラズマ流出回廊 [ID 121]・
//   減圧相転移超高圧熱氷尾根 [ID 120] の形成 (球面論理近傍)
// =============================================================================

inline void execute_chthonian_flash_steam_coriolis_l2_nozzle_s01_l16_p02_fb(
    const ChthonianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x16162020ULL);
    const size_t total = ws.total_cells;

    const float ph = hash_signed_float_l00_fb(13U, seed32) * 2.2f;

    float*   noz_score  = ws.scratch_f32_0;
    uint8_t* noz_elig   = ws.scratch_u8_0;
    float*   corr_score = ws.scratch_f32_1;
    uint8_t* corr_elig  = ws.scratch_u8_1;
    float*   ice_score  = ws.scratch_f32_2;
    uint8_t* ice_elig   = ws.scratch_u8_2;

    for (size_t i = 0; i < total; ++i) {
        noz_score[i]  = 0.0f;
        noz_elig[i]   = 0U;
        corr_score[i] = 0.0f;
        corr_elig[i]  = 0U;
        ice_score[i]  = 0.0f;
        ice_elig[i]   = 0U;
        if (ws.biome_id[i] == sheet.id_bow_shock_exposed_core) continue;

        const float sx = ws.nx[i];
        const float sy = ws.ny[i];
        const float sz = ws.nz[i];

        const float sub_w = static_cast<float>(ws.aux_metric_m[i]) * 0.001f;
        const float w0 = fbm_noise_3d_l00_fb(sx, sy * 1.6f, sz, 3.6f, 3, seed32 + 29U);
        const float w1 = fbm_noise_3d_l00_fb(sx * 1.3f, sy * 2.4f, sz * 1.3f, 6.2f, 2, seed32 + 67U);

        // 1. 反恒星側 L2 超臨界噴出ノズル・チョークポイント [ID 124]
        const float n_sc = std::max(0.0f, sub_w - 2.15f) + 0.14f * std::max(0.0f, w0);
        noz_score[i] = n_sc;
        if (sub_w > 2.25f && n_sc > 0.06f) noz_elig[i] = 1U;

        // 2. コリオリ湾曲プラズマ流出回廊 [ID 121] (3本の螺旋散逸渓谷)
        const float d1 = std::abs(sy - 0.18f * std::sin(sz * 3.2f + ph) - 0.08f * w0);
        const float d2 = std::abs(sy + 0.34f - 0.16f * std::cos(sz * 2.8f - ph) - 0.07f * w1);
        const float d3 = std::abs(sy - 0.36f - 0.15f * std::sin(sz * 2.6f + ph) + 0.07f * w0);
        const float best_c = std::min(d1, std::min(d2, d3));
        const float c_sc = std::max(0.0f, 1.0f - best_c / 0.24f) * (0.75f + 0.25f * std::max(0.0f, w0));
        corr_score[i] = c_sc;
        if (sub_w >= 0.62f && sub_w <= 2.88f && c_sc > 0.10f) corr_elig[i] = 1U;

        // 3. 超高圧熱氷 (Ice VII / Ice X) 巨晶尾根 [ID 120]
        const float ridge_raw = fbm_noise_3d_l00_fb(sx, sy * 1.4f, sz, 4.8f, 3, seed32 + 97U);
        const float ridge_sc  = (1.0f - std::min(1.0f, std::abs(ridge_raw) * 2.6f)) * (0.75f + 0.25f * std::max(0.0f, w1));
        ice_score[i] = ridge_sc;
        if (sub_w >= 0.50f && sub_w <= 2.55f && ridge_sc > 0.14f) ice_elig[i] = 1U;
    }

    // 目標: 124 L2噴出ノズル ~2.5% (1-4%), 121 流出回廊 ~8.3% (4-12%), 120 熱氷尾根 ~6.8% (3-10%)
    const float th_noz  = l16_chthonian_detail::sparse_quantile_256(noz_score,  noz_elig,  1.15f, 0.025f, 0.12f, total);
    const float th_corr = l16_chthonian_detail::sparse_quantile_256(corr_score, corr_elig, 1.25f, 0.083f, 0.14f, total);
    const float th_ice  = l16_chthonian_detail::sparse_quantile_256(ice_score,  ice_elig,  1.20f, 0.068f, 0.16f, total);

    for (size_t i = 0; i < total; ++i) {
        if (ws.biome_id[i] == sheet.id_bow_shock_exposed_core) continue;

        if (noz_elig[i] && noz_score[i] > th_noz) {
            const float nt = std::clamp((noz_score[i] - th_noz) / std::max(0.08f, 1.05f - th_noz), 0.0f, 1.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(2100.0f + nt * 2250.0f)), 1900, 4500));
            ws.biome_id[i]    = sheet.id_antistellar_escape_nozzle;
            continue;
        }
        if (corr_elig[i] && corr_score[i] > th_corr) {
            const float kt = std::clamp((corr_score[i] - th_corr) / std::max(0.08f, 1.15f - th_corr), 0.0f, 1.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(-850.0f - kt * 1350.0f)), -2350, -760));
            ws.biome_id[i]    = sheet.id_hydrodynamic_escape_corridor;
            continue;
        }
        if (ice_elig[i] && ice_score[i] > th_ice) {
            const float it = std::clamp((ice_score[i] - th_ice) / std::max(0.08f, 1.10f - th_ice), 0.0f, 1.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(860.0f + it * 1720.0f)), 760, 2750));
            ws.biome_id[i]    = sheet.id_hot_ice_ridge_complex;
        }
    }

    l16_chthonian_detail::recompute_sphere_slope_permille(ws);
}

#endif // FB_S01_L16_P02_FLASH_STEAM_CORIOLIS_L2_NOZZLE_HPP
