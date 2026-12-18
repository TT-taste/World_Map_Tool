// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L12_P03_CARBIDE_SALTATION_BLACK_ERG_HPP
#define FB_S01_L12_P03_CARBIDE_SALTATION_BLACK_ERG_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L12_P01)_graphite_sic_diamond_exhumation.hpp"

// =============================================================================
// 天体クラス 12 (炭素過剰・還元鉱物惑星・カーボン・プラネット型): 第3幕 [L12-P03]
//   炭素質コンドライト黒色大砂丘列 (Black Erg / ID 91) の風成展開と
//   グラファイト平原 [ID 85] との精密ゼロサム均衡・スパイク抑止 (球面論理近傍)
// =============================================================================

inline void execute_carbon_carbide_saltation_black_erg_s01_l12_p03_fb(
    const CarbonRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0xC0C03030ULL);
    const size_t total = ws.total_cells;

    float*   erg_score = ws.scratch_f32_0;
    uint8_t* erg_elig  = ws.scratch_u8_0;
    uint32_t p_cnt = 0U;

    for (size_t i = 0; i < total; ++i) {
        const float sx = ws.nx[i];
        const float sy = ws.ny[i];
        const float sz = ws.nz[i];
        const float lon = static_cast<float>(ws.lon_mrad[i]) * 0.001f;
        erg_score[i] = 0.0f;
        erg_elig[i]  = 0U;

        const float w0 = fbm_noise_3d_l00_fb(sx, sy, sz, 2.8f, 3, seed32 + 19U);
        const float dune_f = fbm_noise_3d_l00_fb(sx + 0.3f * w0, sy + 0.25f * w0, sz, 3.6f, 3, seed32 + 29U);
        const float m_f = clamp01f_01_fb(0.5f + 0.5f * (-dune_f * 0.72f + (std::abs(sy) - 0.35f) * 0.45f));
        ws.moisture_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(m_f * 210.0f), 8, 235));

        if (ws.elevation_m[i] > sheet.sea_level_elevation_m &&
            ws.biome_id[i] == sheet.id_graphite_sheet_plains) {
            const float polar_erg = l12_carbon_detail::smoothstep_l12(
                0.76f, 0.95f, std::abs(sy) + 0.08f * std::sin(lon * 4.0f + 1.2f * w0)
            );
            erg_score[i] = 0.72f * dune_f - 0.28f * (static_cast<float>(ws.elevation_m[i]) / 1800.0f) - polar_erg * 0.55f;
            erg_elig[i]  = 1U;
            ++p_cnt;
        }
    }

    // ブラックエルグ [ID 91]: 全体 ~11.2% (spec 4-15%)
    const float erg_frac = (p_cnt > 0U)
        ? std::clamp((0.112f * static_cast<float>(total)) / static_cast<float>(p_cnt), 0.10f, 0.48f)
        : 0.25f;
    const float th_erg = l12_carbon_detail::quantile_threshold_256(erg_score, erg_elig, total, -1.2f, 1.0f, erg_frac);

    for (size_t i = 0; i < total; ++i) {
        if (erg_elig[i] != 0U && erg_score[i] >= th_erg) {
            ws.biome_id[i] = sheet.id_carbonaceous_black_erg;
        }
    }

    // 球面論理 スパイク・海岸崖角抑止 (Isolated Spikes = 0, Coast Cliff < 2%)
    l12_carbon_detail::clamp_sphere_spikes_and_cliffs(ws, 460, 6);
}

#endif // FB_S01_L12_P03_CARBIDE_SALTATION_BLACK_ERG_HPP
