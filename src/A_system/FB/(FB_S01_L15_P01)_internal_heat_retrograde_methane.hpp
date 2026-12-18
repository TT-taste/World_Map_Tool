// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L15_P01_INTERNAL_HEAT_RETROGRADE_METHANE_HPP
#define FB_S01_L15_P01_INTERNAL_HEAT_RETROGRADE_METHANE_HPP

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 15 (巨大氷惑星・海王星/天王星型): 第1幕 [L15-P01]
//   歪んだ帯状循環・メタン光化学煙霧 [ID 110]・硫化水素厚雲平原 [ID 112]・
//   超音速逆行赤道ジェット気流帯 [ID 114] の形成 (球面論理近傍)
// =============================================================================

namespace l15_uranian_detail {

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

inline float sparse_quantile_256(
    const float* scores,
    const uint8_t* eligible,
    float f_max,
    float target_global_frac,
    float min_floor,
    size_t total_cells
) noexcept {
    uint32_t ecnt = 0U;
    for (size_t i = 0; i < total_cells; ++i) ecnt += eligible[i];
    if (ecnt == 0U) return f_max + 1.0f;
    const float frac = std::clamp((target_global_frac * static_cast<float>(total_cells)) / static_cast<float>(ecnt), 0.04f, 0.96f);
    return std::max(min_floor, quantile_threshold_256(scores, eligible, total_cells, 0.0f, f_max, frac));
}

inline void clamp_sphere_spikes_and_cliffs(
    CelestialPhysicalFieldViewST& ws,
    int32_t max_step_m = 240,
    int passes = 8
) noexcept {
    clamp_sphere_spikes_and_cliffs_l00_fb(ws, max_step_m, passes, -4200, 3600, 650);
}

} // namespace l15_uranian_detail

inline void execute_uranian_internal_heat_retrograde_methane_s01_l15_p01_fb(
    const UranianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0xF0F01010ULL);
    const size_t total = ws.total_cells;

    const float phase_shift = hash_signed_float_l00_fb(11U, seed32) * 1.4f;
    float*   belt_score = ws.scratch_f32_0;
    float*   jet_score  = ws.scratch_f32_1;
    uint8_t* jet_elig   = ws.scratch_u8_0;

    for (size_t i = 0; i < total; ++i) {
        jet_elig[i] = 0U;
        const float lat = static_cast<float>(ws.lat_mrad[i]) * 0.001f;
        const float lon = static_cast<float>(ws.lon_mrad[i]) * 0.001f;
        const float sx = ws.nx[i];
        const float sy = ws.ny[i];
        const float sz = ws.nz[i];

        const float w0 = fbm_noise_3d_l00_fb(sx, sy * 2.4f, sz, 3.2f, 3, seed32 + 19U);
        const float w1 = fbm_noise_3d_l00_fb(sx * 1.5f, sy * 4.5f, sz * 1.5f, 5.6f, 2, seed32 + 53U);

        // 温度場 (極域と赤道域が対流混合して穏やかに変化 22..72K相当)
        const float temp_f = 56.0f - std::abs(sy) * 26.0f + w0 * 9.0f + 5.0f * std::max(0.0f, std::abs(sy) - 0.72f);
        ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(temp_f)), 16, 96));

        // 帯状メタン煙霧 [110] vs H2S凝縮厚雲 [112] (斜行・三次元乱流優位で水平一直線を解消)
        const float obl_f = fbm_noise_3d_l00_fb(sx, sy * 1.3f, sz, 2.5f, 3, seed32 + 31U);
        const float lat_w = lat + 0.34f * w0 + 0.14f * w1;
        const float zonal = 0.42f * std::cos(lat_w * 3.4f + phase_shift) + 0.95f * obl_f + 0.55f * w0 + 0.25f * w1;
        belt_score[i] = zonal;

        // 超音速逆行赤道ジェット気流帯 [ID 114] (Rossby 波動うねり付き)
        const float rossby = 0.085f * std::sin(lon * 3.0f + phase_shift * 2.0f) + 0.075f * w0 + 0.040f * w1;
        const float eq_dist = std::abs(sy + rossby);
        const float j_sc = std::max(0.0f, 1.0f - eq_dist / 0.31f) + 0.14f * std::max(0.0f, w1);
        jet_score[i] = j_sc;
        if (j_sc > 0.14f) jet_elig[i] = 1U;
    }

    // 初期分割: 114 逆行赤道ジェット ~13.8% (spec 8-18%), 残りを 110 (~58%) / 112 (~42%) に仮配置
    const float th_jet  = l15_uranian_detail::sparse_quantile_256(jet_score, jet_elig, 1.15f, 0.138f, 0.18f, total);
    const float th_belt = l15_uranian_detail::quantile_threshold_256(belt_score, nullptr, total, -1.8f, 1.8f, 0.56f);

    for (size_t i = 0; i < total; ++i) {
        const float fine = fbm_noise_3d_l00_fb(ws.nx[i], ws.ny[i] * 2.5f, ws.nz[i], 6.4f, 2, seed32 + 91U);
        if (jet_elig[i] && jet_score[i] > th_jet) {
            const float jt = std::clamp((jet_score[i] - th_jet) / std::max(0.10f, 1.1f - th_jet), 0.0f, 1.0f);
            const float wave = std::sin(static_cast<float>(ws.lon_mrad[i]) * 0.005f + fine * 3.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(-60.0f + wave * 150.0f - (1.0f - jt) * 110.0f)), -290, 240));
            ws.biome_id[i]    = sheet.id_retrograde_equatorial_jet;
        } else if (belt_score[i] >= th_belt) {
            const float bt = std::clamp((belt_score[i] - th_belt) / std::max(0.20f, 1.8f - th_belt), 0.0f, 1.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(40.0f + bt * 290.0f + fine * 45.0f)), 10, 380));
            ws.biome_id[i]    = sheet.id_photochemical_methane_haze;
        } else {
            const float ht = std::clamp((th_belt - belt_score[i]) / std::max(0.20f, th_belt + 1.8f), 0.0f, 1.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(-360.0f - ht * 460.0f + fine * 55.0f)), -880, -320));
            ws.biome_id[i]    = sheet.id_hydrogen_sulfide_cloud;
        }
        ws.aux_metric_m[i] = 0;
    }

    l15_uranian_detail::recompute_sphere_slope_permille(ws);
}

#endif // FB_S01_L15_P01_INTERNAL_HEAT_RETROGRADE_METHANE_HPP
