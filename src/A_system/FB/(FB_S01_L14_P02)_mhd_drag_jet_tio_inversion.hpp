// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L14_P02_MHD_DRAG_JET_TIO_INVERSION_HPP
#define FB_S01_L14_P02_MHD_DRAG_JET_TIO_INVERSION_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L14_P01)_h_minus_photosphere_hotspot.hpp"

// =============================================================================
// 天体クラス 14 (超高温木星・ウルトラ・ホット・ジュピター型): 第2幕 [L14-P02]
//   気化金属赤道超回転ジェット [ID 105]・TiO/VO 成層圏温度逆転層 [ID 103] (球面論理近傍)
// =============================================================================

inline void execute_uhj_mhd_drag_jet_tio_inversion_s01_l14_p02_fb(
    const UltraHotJovianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0xE0E02020ULL);
    const size_t total = ws.total_cells;

    float*   jet_score  = ws.scratch_f32_0;
    float*   veil_score = ws.scratch_f32_1;
    uint8_t* jet_elig   = ws.scratch_u8_0;
    uint8_t* veil_elig  = ws.scratch_u8_1;

    for (size_t i = 0; i < total; ++i) {
        jet_score[i]  = 0.0f;
        veil_score[i] = 0.0f;
        jet_elig[i]   = 0U;
        veil_elig[i]  = 0U;
        if (ws.biome_id[i] == sheet.id_substellar_thermal_peak) continue;

        const float lat = static_cast<float>(ws.lat_mrad[i]) * 0.001f;
        const float lon = static_cast<float>(ws.lon_mrad[i]) * 0.001f;
        const float sx = ws.nx[i];
        const float sy = ws.ny[i];
        const float sz = ws.nz[i];

        const float w0 = fbm_noise_3d_l00_fb(sx, sy * 3.5f, sz, 3.6f, 3, seed32 + 23U);
        const float w1 = fbm_noise_3d_l00_fb(sx * 1.5f, sy * 6.0f, sz * 1.5f, 5.2f, 2, seed32 + 59U);

        float lon_adv = 0.0f, sx_flow = 0.0f, sz_flow = 0.0f, sub_flow = 0.0f, ft1 = 0.0f, ft2 = 0.0f;
        l14_uhj_detail::eval_uhj_chevron_flow(
            lat, lon, sx, sy, sz, ws.seed,
            lon_adv, sx_flow, sz_flow, sub_flow, ft1, ft2
        );

        // 超回転赤道ジェット気流スコア (昼側から夕方側へ力強く弓なりに拡大し波動シアを伴う)
        const float chevron_flare = 0.14f * std::max(0.0f, std::sin(lon_adv));
        const float jet_wave = 0.105f * w0 + 0.045f * w1 + 0.055f * std::sin(lon * 2.0f + w0 * 2.5f);
        const float lat_dist = std::abs(lat + jet_wave);
        const float east_ext = (sz_flow >= -0.15f) ? (1.12f + chevron_flare) : 0.74f;
        const float j_sc = std::max(0.0f, 1.0f - lat_dist / (0.36f * east_ext))
                         * (0.58f + 0.42f * std::max(0.0f, 1.0f - sub_flow / 2.90f));
        jet_score[i] = j_sc;
        if (j_sc > 0.12f) jet_elig[i] = 1U;

        // TiO/VO 成層圏温度逆転層スコア (シェブロン気流に沿って昼側高層ベールを展開)
        if (sub_flow < 1.58f) {
            const float v_sc = (1.58f - sub_flow) / 1.58f + 0.28f * w0 + 0.10f * ft2;
            veil_score[i] = std::max(0.0f, v_sc);
            if (veil_score[i] > 0.10f) veil_elig[i] = 1U;
        }
    }

    // 目標: 105 Vaporized Metal Jet ~12.0% (8-18%), 103 TiO Veil ~21.0% (15-30%)
    const float th_jet  = l14_uhj_detail::sparse_quantile_256(jet_score,  jet_elig,  1.1f, 0.175f, 0.12f, total);
    const float th_veil = l14_uhj_detail::sparse_quantile_256(veil_score, veil_elig, 1.3f, 0.215f, 0.14f, total);

    for (size_t i = 0; i < total; ++i) {
        if (ws.biome_id[i] == sheet.id_substellar_thermal_peak) continue;

        if (jet_elig[i] && jet_score[i] > th_jet) {
            const float jt = std::clamp((jet_score[i] - th_jet) / std::max(0.10f, 1.0f - th_jet), 0.0f, 1.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(420.0f + jt * 880.0f)), 250, 1450));
            ws.biome_id[i]    = sheet.id_vaporized_metal_jet;
            continue;
        }

        if (veil_elig[i] && veil_score[i] > th_veil) {
            const float vt = std::clamp((veil_score[i] - th_veil) / std::max(0.10f, 1.1f - th_veil), 0.0f, 1.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(820.0f + vt * 1550.0f)), 650, 2600));
            ws.biome_id[i]    = sheet.id_tio_inversion_veil;
        }
    }

    l14_uhj_detail::recompute_sphere_slope_permille(ws);
}

#endif // FB_S01_L14_P02_MHD_DRAG_JET_TIO_INVERSION_HPP
