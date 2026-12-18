// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L11_P01_POLYPHASE_TESSERA_CRATON_HPP
#define FB_S01_L11_P01_POLYPHASE_TESSERA_CRATON_HPP

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 11 (超高圧温室・酸性惑星・金星型): 第1幕 [L11-P01]
//   古代多方向剪断テセラ大陸 (Tesserae / ID 80) と
//   超臨界CO2玄武岩低平原 (Dense CO2 Basaltic Planitia / ID 78) の形成
// =============================================================================

namespace l11_venus_detail {

inline void recompute_sphere_slope_permille(CelestialPhysicalFieldViewST& ws) noexcept {
    compute_planetary_slope_permille_l00_fb(ws);
}

inline float quantile_threshold_256(
    const float* scores,
    const uint8_t* eligible,
    size_t count,
    float f_min,
    float f_max,
    float target_fraction
) noexcept {
    return quantile_threshold_256_l00_fb(scores, eligible, count, f_min, f_max, target_fraction);
}

inline void clamp_sphere_spikes_and_cliffs(
    CelestialPhysicalFieldViewST& ws,
    int32_t max_step_m = 480,
    int passes = 6
) noexcept {
    clamp_sphere_spikes_and_cliffs_l00_fb(ws, max_step_m, passes, -4200, 6400, 380);
}

} // namespace l11_venus_detail

inline void execute_venusian_polyphase_tessera_craton_s01_l11_p01_fb(
    const VenusianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0xB0B01010ULL);
    const size_t total = ws.total_cells;

    float* craton_score = ws.scratch_f32_0;
    for (size_t i = 0; i < total; ++i) {
        const float sx = ws.nx[i];
        const float sy = ws.ny[i];
        const float sz = ws.nz[i];

        // ドメインワープされたアフロディーテ/イシュタル型テセラ高地クラトン
        const float wx = fbm_noise_3d_l00_fb(sx, sy, sz, 1.9f, 3, seed32 + 11U);
        const float wy = fbm_noise_3d_l00_fb(sy, sz, sx, 1.9f, 3, seed32 + 37U);
        const float wz = fbm_noise_3d_l00_fb(sz, sx, sy, 1.9f, 3, seed32 + 61U);
        const float tx = sx + 0.36f * wx;
        const float ty = sy + 0.36f * wy;
        const float tz = sz + 0.36f * wz;

        const float macro = fbm_noise_3d_l00_fb(tx, ty, tz, 2.15f, 4, seed32 + 83U);
        const float ridge = 1.0f - std::abs(fbm_noise_3d_l00_fb(tx * 1.6f, ty * 1.6f, tz * 1.6f, 3.8f, 3, seed32 + 109U));
        // 歪んだ二段階斜交剪断テクスチャ (格子条紋を避け有機的な褶曲山稜を形成)
        const float sh1 = 1.0f - std::abs(fbm_noise_3d_l00_fb(tx * 2.4f + ty * 0.8f, ty * 2.4f - tz * 0.7f, tz * 2.2f, 5.2f, 2, seed32 + 137U));
        const float sh2 = 1.0f - std::abs(fbm_noise_3d_l00_fb(tz * 2.3f - tx * 0.7f, sx * 2.1f + sz * 0.8f, sy * 2.5f, 5.5f, 2, seed32 + 173U));
        const float tessera_shear = 0.50f * sh1 + 0.50f * sh2;

        craton_score[i] = 0.62f * macro + 0.24f * (ridge - 0.5f) + 0.14f * (tessera_shear - 0.5f);
    }

    // 上位 ~35% をテセラ候補クラトン (残り ~65% を低平原ベース) として連続標高生成
    const float th_tessera = l11_venus_detail::quantile_threshold_256(craton_score, nullptr, total, -0.75f, 0.85f, 0.35f);

    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i];
        const float y = ws.ny[i];
        const float z = ws.nz[i];
        const float d = craton_score[i] - th_tessera;
        const float t_up = std::clamp(0.5f + std::tanh(d * 5.0f) * 0.5f, 0.0f, 1.0f);
        const float fine = fbm_noise_3d_l00_fb(x, y, z, 6.2f, 2, seed32 + 211U);

        // 低地 (-1450..+240m) -> テセラ高地 (+650..+3250m) へ滑らかに立ち上げ
        float elev = -920.0f + craton_score[i] * 780.0f + t_up * 2250.0f + fine * (240.0f + 420.0f * t_up);
        if (d >= 0.0f) {
            elev = std::max(elev, 320.0f + d * 1950.0f);
        }
        ws.elevation_m[i]    = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(elev)), -2600, 4800));
        ws.biome_id[i]       = (d >= 0.0f) ? sheet.id_tessera_shear_highlands : sheet.id_dense_co2_basaltic_planitia;
        ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(228.0f - (elev * 0.008f)), 145, 255));
        ws.moisture_u8[i]    = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(55.0f + fine * 30.0f), 10, 120));
        ws.bedrock_m[i]      = 12000;
        ws.sediment_m[i]     = (d < 0.0f) ? 450 : 90;
    }

    l11_venus_detail::recompute_sphere_slope_permille(ws);
}

#endif // FB_S01_L11_P01_POLYPHASE_TESSERA_CRATON_HPP
