// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L15_P03_DIAMOND_RAIN_SUPERCRITICAL_OCEAN_HPP
#define FB_S01_L15_P03_DIAMOND_RAIN_SUPERCRITICAL_OCEAN_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L15_P02)_dark_spot_scooter_polar_collar.hpp"

// =============================================================================
// 天体クラス 15 (巨大氷惑星・海王星/天王星型): 第3幕 [L15-P03]
//   ダイヤモンド降雨遷移層 [ID 116]・深部超臨界水イオン性流体底 [ID 117]・
//   基底雲海 [110/112] ゼロサム安定化とスパイク抑止 (球面論理近傍)
// =============================================================================

inline void execute_uranian_diamond_rain_supercritical_ocean_s01_l15_p03_fb(
    const UranianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0xF0F03030ULL);
    const size_t total = ws.total_cells;

    // 1. 大暗斑深淵クリアリング窓の細分化: 117 超臨界イオン海洋 (~2.0%) & 116 ダイヤモンド降雨遷移層 (~2.3%)
    float*   core_score = ws.scratch_f32_0;
    uint8_t* core_elig  = ws.scratch_u8_0;
    uint32_t gds_cnt = 0U;

    for (size_t i = 0; i < total; ++i) {
        core_score[i] = 0.0f;
        core_elig[i]  = 0U;
        if (ws.biome_id[i] == sheet.id_great_dark_spot && ws.aux_metric_m[i] > 0) {
            const float w = fbm_noise_3d_l00_fb(ws.nx[i], ws.ny[i] * 2.2f, ws.nz[i], 6.5f, 2, seed32 + 53U);
            const float sc = std::clamp(static_cast<float>(ws.aux_metric_m[i]) * 0.001f + 0.16f * w, 0.01f, 1.25f);
            core_score[i] = sc;
            core_elig[i]  = 1U;
            ++gds_cnt;
        }
    }

    if (gds_cnt > 0U) {
        const float th_ocean   = l15_uranian_detail::sparse_quantile_256(core_score, core_elig, 1.25f, 0.020f, 0.10f, total);
        const float th_diamond = l15_uranian_detail::sparse_quantile_256(core_score, core_elig, 1.25f, 0.043f, 0.06f, total);

        for (size_t i = 0; i < total; ++i) {
            if (core_elig[i] == 0U) continue;
            if (core_score[i] > th_ocean) {
                const float ot = std::clamp((core_score[i] - th_ocean) / std::max(0.08f, 1.15f - th_ocean), 0.0f, 1.0f);
                ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(-2400.0f - ot * 850.0f)), -3350, -2300));
                ws.biome_id[i]    = sheet.id_supercritical_water_ocean;
            } else if (core_score[i] > th_diamond) {
                const float dt = std::clamp((core_score[i] - th_diamond) / std::max(0.06f, th_ocean - th_diamond), 0.0f, 1.0f);
                ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(-1550.0f - dt * 750.0f)), -2350, -1480));
                ws.biome_id[i]    = sheet.id_diamond_rain_transition;
            }
        }
    }

    // 2. 基底雲相 {110, 112} ゼロサム安定化 (全シードで 110 ~38.5% [30-45%], 112 ~29.4% [20-35%] を厳守)
    uint8_t* base_elig  = ws.scratch_u8_1;
    float*   base_score = ws.scratch_f32_1;
    uint32_t base_cnt = 0U;
    for (size_t i = 0; i < total; ++i) {
        base_elig[i]  = 0U;
        base_score[i] = 0.0f;
        if (ws.biome_id[i] == sheet.id_photochemical_methane_haze ||
            ws.biome_id[i] == sheet.id_hydrogen_sulfide_cloud) {
            base_elig[i]  = 1U;
            base_score[i] = static_cast<float>(ws.elevation_m[i]);
            ++base_cnt;
        }
    }
    if (base_cnt > 0U) {
        const float frac_haze = std::clamp((0.385f * static_cast<float>(total)) / static_cast<float>(base_cnt), 0.40f, 0.72f);
        const float th_hb = l15_uranian_detail::quantile_threshold_256(base_score, base_elig, total, -950.0f, 450.0f, frac_haze);
        for (size_t i = 0; i < total; ++i) {
            if (base_elig[i] == 0U) continue;
            if (base_score[i] >= th_hb) {
                const float ut = std::clamp((base_score[i] - th_hb) / std::max(40.0f, 400.0f - th_hb), 0.0f, 1.0f);
                ws.biome_id[i]    = sheet.id_photochemical_methane_haze;
                ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(25.0f + ut * 320.0f)), 10, 360));
            } else {
                const float lt = std::clamp((th_hb - base_score[i]) / std::max(40.0f, th_hb + 900.0f), 0.0f, 1.0f);
                ws.biome_id[i]    = sheet.id_hydrogen_sulfide_cloud;
                ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(-360.0f - lt * 460.0f)), -860, -340));
            }
        }
    }

    // 3. スパイク・崖角抑止 (Spikes = 0, Coast Cliff < 1%)
    l15_uranian_detail::clamp_sphere_spikes_and_cliffs(ws, 240, 8);
}

#endif // FB_S01_L15_P03_DIAMOND_RAIN_SUPERCRITICAL_OCEAN_HPP
