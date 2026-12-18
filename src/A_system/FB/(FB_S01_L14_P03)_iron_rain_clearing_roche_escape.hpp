// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L14_P03_IRON_RAIN_CLEARING_ROCHE_ESCAPE_HPP
#define FB_S01_L14_P03_IRON_RAIN_CLEARING_ROCHE_ESCAPE_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L14_P01)_h_minus_photosphere_hotspot.hpp"

// =============================================================================
// 天体クラス 14 (超高温木星・ウルトラ・ホット・ジュピター型): 第3幕 [L14-P03]
//   夕方液体鉄・コランダム降雨フロント [ID 106]・朝方再蒸発クリアリング [ID 108]・
//   ロッシュローブプラズマ流出プルーム [ID 109] の確定と スパイク抑止 (球面論理近傍)
// =============================================================================

inline void execute_uhj_iron_rain_clearing_roche_escape_s01_l14_p03_fb(
    const UltraHotJovianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0xE0E03030ULL);
    const size_t total = ws.total_cells;

    float*   rain_score  = ws.scratch_f32_0;
    float*   chasm_score = ws.scratch_f32_1;
    float*   esc_score   = ws.scratch_f32_2;
    uint8_t* rain_elig   = ws.scratch_u8_0;
    uint8_t* chasm_elig  = ws.scratch_u8_1;
    uint8_t* esc_elig    = ws.scratch_u8_2;

    for (size_t i = 0; i < total; ++i) {
        rain_score[i]  = 0.0f;
        chasm_score[i] = 0.0f;
        esc_score[i]   = 0.0f;
        rain_elig[i]   = 0U;
        chasm_elig[i]  = 0U;
        esc_elig[i]    = 0U;

        const float lat = static_cast<float>(ws.lat_mrad[i]) * 0.001f;
        const float lon = static_cast<float>(ws.lon_mrad[i]) * 0.001f;
        const float sx = ws.nx[i];
        const float sy = ws.ny[i];
        const float sz = ws.nz[i];

        const float w0 = fbm_noise_3d_l00_fb(sx, sy * 2.2f, sz, 3.8f, 3, seed32 + 37U);
        const float w1 = fbm_noise_3d_l00_fb(sx * 1.4f, sy * 3.4f, sz * 1.4f, 6.2f, 2, seed32 + 71U);

        float lon_adv = 0.0f, sx_flow = 0.0f, sz_flow = 0.0f, sub_flow = 0.0f, ft1 = 0.0f, ft2 = 0.0f;
        l14_uhj_detail::eval_uhj_chevron_flow(
            lat, lon, sx, sy, sz, ws.seed,
            lon_adv, sx_flow, sz_flow, sub_flow, ft1, ft2
        );
        const float sub_w = sub_flow + 0.12f * w0 + 0.06f * ft2;

        // L1 ロッシュローブプラズマ流出プルーム (シェブロン熱核と調和する非対称螺旋流出尾)
        const float sub_raw = std::acos(std::clamp(sx_flow + 0.10f * w0, -1.0f, 1.0f));
        const float e_sc = std::max(0.0f, 1.0f - sub_raw / 0.44f) + std::max(0.0f, w1) * 0.20f * std::max(0.0f, 1.0f - sub_raw / 0.58f);
        esc_score[i] = e_sc;
        if (e_sc > 0.14f) esc_elig[i] = 1U;

        // 夕方側・シェブロン弓なり前線 (sz_flow > 0) 液体鉄・コランダム豪雨前線 [ID 106]
        const float lat_taper = std::max(0.0f, 1.0f - std::pow(std::abs(lat) / 1.48f, 2.2f));
        const float break_mod = 0.72f + 0.28f * w1 + 0.16f * std::sin(lat * 5.0f + w0 * 3.0f);
        if (sz_flow > 0.04f && sub_w >= 1.18f && sub_w <= 2.08f && lat_taper > 0.08f) {
            const float band = std::exp(-std::pow((sub_w - 1.60f) / 0.27f, 2.0f)) * break_mod * lat_taper;
            rain_score[i] = std::max(0.0f, band);
            if (rain_score[i] > 0.14f) rain_elig[i] = 1U;
        }

        // 朝方側・シェブロン弓なり前線 (sz_flow < 0) 再加熱・雲蒸発クリアリング深淵 [ID 108]
        if (sz_flow < -0.04f && sub_w >= 1.20f && sub_w <= 2.04f && lat_taper > 0.08f) {
            const float band = std::exp(-std::pow((sub_w - 1.54f) / 0.23f, 2.0f)) * (0.72f + 0.28f * w0) * lat_taper;
            chasm_score[i] = std::max(0.0f, band);
            if (chasm_score[i] > 0.14f) chasm_elig[i] = 1U;
        }
    }

    // 目標: 109 Roche Escape ~2.4% (1-5%), 106 Iron Rain ~5.2% (3-8%), 108 Morning Chasm ~3.8% (2-6%)
    const float th_esc   = l14_uhj_detail::sparse_quantile_256(esc_score,   esc_elig,   1.2f, 0.024f, 0.18f, total);
    const float th_rain  = l14_uhj_detail::sparse_quantile_256(rain_score,  rain_elig,  1.1f, 0.052f, 0.16f, total);
    const float th_chasm = l14_uhj_detail::sparse_quantile_256(chasm_score, chasm_elig, 1.1f, 0.038f, 0.16f, total);

    for (size_t i = 0; i < total; ++i) {
        if (esc_elig[i] && esc_score[i] > th_esc) {
            const float t_e = std::clamp((esc_score[i] - th_esc) / std::max(0.10f, 1.0f - th_esc), 0.0f, 1.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(3200.0f + t_e * 1750.0f)), 2600, 5000));
            ws.biome_id[i]    = sheet.id_roche_lobe_escape_corridor;
            continue;
        }
        if (ws.biome_id[i] == sheet.id_substellar_thermal_peak) continue;

        if (rain_elig[i] && rain_score[i] > th_rain) {
            const float t_r = std::clamp((rain_score[i] - th_rain) / std::max(0.10f, 1.0f - th_rain), 0.0f, 1.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(-380.0f - t_r * 680.0f)), -1200, -240));
            ws.biome_id[i]    = sheet.id_liquid_iron_rain_front;
            ws.moisture_u8[i] = 240U;
            continue;
        }
        if (chasm_elig[i] && chasm_score[i] > th_chasm) {
            const float t_c = std::clamp((chasm_score[i] - th_chasm) / std::max(0.10f, 1.0f - th_chasm), 0.0f, 1.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(-1550.0f - t_c * 1350.0f)), -3100, -1300));
            ws.biome_id[i]    = sheet.id_morning_evaporation_chasm;
            ws.moisture_u8[i] = 15U;
        }
    }

    // 基盤三相 (102 H-雲海 / 103 TiO反転層 / 107 夜側雲海) の安定割合保護
    uint8_t* day_elig = ws.scratch_u8_3;
    float*   day_elev = ws.scratch_f32_3;
    uint32_t day_cnt  = 0U;
    for (size_t i = 0; i < total; ++i) {
        day_elig[i] = 0U;
        day_elev[i] = 0.0f;
        if (ws.biome_id[i] == sheet.id_atomic_hydrogen_deck || ws.biome_id[i] == sheet.id_tio_inversion_veil) {
            day_elig[i] = 1U;
            day_elev[i] = static_cast<float>(ws.elevation_m[i]);
            ++day_cnt;
        }
    }
    if (day_cnt > 0U) {
        const float frac_tio = std::clamp((0.215f * static_cast<float>(total)) / static_cast<float>(day_cnt), 0.25f, 0.65f);
        const float th_dt = l14_uhj_detail::quantile_threshold_256(day_elev, day_elig, total, -200.0f, 2800.0f, frac_tio);
        for (size_t i = 0; i < total; ++i) {
            if (day_elig[i] == 0U) continue;
            if (day_elev[i] >= th_dt) {
                ws.biome_id[i] = sheet.id_tio_inversion_veil;
                if (ws.elevation_m[i] < 650) ws.elevation_m[i] = 650;
            } else {
                ws.biome_id[i] = sheet.id_atomic_hydrogen_deck;
                if (ws.elevation_m[i] > 420) ws.elevation_m[i] = 420;
            }
        }
    }

    // スパイク・崖角抑止 (Spikes = 0, Coast Cliff < 1%)
    l14_uhj_detail::clamp_sphere_spikes_and_cliffs(ws, 360, 6);
}

#endif // FB_S01_L14_P03_IRON_RAIN_CLEARING_ROCHE_ESCAPE_HPP
