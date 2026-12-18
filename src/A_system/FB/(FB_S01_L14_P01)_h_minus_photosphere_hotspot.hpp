// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L14_P01_H_MINUS_PHOTOSPHERE_HOTSPOT_HPP
#define FB_S01_L14_P01_H_MINUS_PHOTOSPHERE_HOTSPOT_HPP

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 14 (超高温木星・ウルトラ・ホット・ジュピター型): 第1幕 [L14-P01]
//   歪んだ潮汐ロック温度場・H-白熱光球面 [ID 102]・夜側ケイ酸塩厚雲 [ID 107]・
//   東向きMatsuno-Gill熱核 [ID 104] の形成 (球面論理近傍)
// =============================================================================

namespace l14_uhj_detail {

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
    int32_t max_step_m = 360,
    int passes = 6
) noexcept {
    clamp_sphere_spikes_and_cliffs_l00_fb(ws, max_step_m, passes, -3400, 5200, 480);
}

inline float wrap_lon_pi_l14(float a) noexcept {
    constexpr float kPi = 3.14159265f;
    constexpr float kTwoPi = 6.28318530f;
    while (a > kPi) a -= kTwoPi;
    while (a < -kPi) a += kTwoPi;
    return a;
}

// 超回転赤道ジェットによるシェブロン型流線座標への逆移流計算
inline void eval_uhj_chevron_flow(
    float lat,
    float lon,
    float sx,
    float sy,
    float sz,
    uint64_t ws_seed,
    float& out_lon_adv,
    float& out_sx_flow,
    float& out_sz_flow,
    float& out_sub_flow,
    float& out_turb1,
    float& out_turb2
) noexcept {
    const uint32_t s = static_cast<uint32_t>(ws_seed ^ 0xE0E07777ULL);
    const float lon_jiggle = hash_signed_float_l00_fb(7U, s) * 0.12f;

    // 東西方向へ大きく引き伸ばされたロスビー波・シア乱流
    const float t1 = fbm_noise_3d_l00_fb(sx * 1.15f, sy * 2.4f, sz * 1.15f, 2.3f, 3, s + 13U);
    const float t2 = fbm_noise_3d_l00_fb(sx * 1.65f, sy * 3.8f, sz * 1.65f, 4.4f, 2, s + 47U);
    out_turb1 = t1;
    out_turb2 = t2;

    // Matsuno-Gill 超回転シェブロン流線: 赤道付近で東(+lon)へ大きく弓なりに突き出し、
    // 中高緯度で滑らかに西へ戻る (垂直定規境界を完全に解消)
    const float eq_jet    = std::exp(-(lat * lat) / (0.50f * 0.50f));
    const float mid_ret   = std::exp(-std::pow((std::abs(lat) - 0.82f) / 0.34f, 2.0f));
    const float eddy_wave = 0.18f * t1 + 0.08f * t2 + 0.07f * std::sin(lon * 2.0f + lat * 4.5f) * eq_jet;
    const float chev_shift = (0.76f + lon_jiggle) * eq_jet - 0.24f * mid_ret + eddy_wave;

    out_lon_adv = wrap_lon_pi_l14(lon - chev_shift);
    const float cos_lat = std::cos(lat);
    out_sx_flow = cos_lat * std::cos(out_lon_adv);
    out_sz_flow = cos_lat * std::sin(out_lon_adv);
    // 極域では cos(lat)->0 になるのを避け、高緯度夜側/昼側の連続性を維持
    const float polar_eff_cos = std::cos(lat * 0.78f);
    const float sx_polar = polar_eff_cos * std::cos(out_lon_adv);
    out_sub_flow = std::acos(std::clamp(sx_polar + 0.14f * t1 + 0.06f * t2, -1.0f, 1.0f));
}

} // namespace l14_uhj_detail

inline void execute_uhj_h_minus_photosphere_hotspot_s01_l14_p01_fb(
    const UltraHotJovianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0xE0E01010ULL);
    const size_t total = ws.total_cells;
    const uint16_t w = ws.width;
    const uint16_t h = ws.height;

    float*   therm_score = ws.scratch_f32_0;
    float*   peak_score  = ws.scratch_f32_1;
    uint8_t* peak_elig   = ws.scratch_u8_0;
    (void)w;
    (void)h;

    for (size_t i = 0; i < total; ++i) {
        peak_score[i] = 0.0f;
        peak_elig[i]  = 0U;
        const float lat = static_cast<float>(ws.lat_mrad[i]) * 0.001f;
        const float lon = static_cast<float>(ws.lon_mrad[i]) * 0.001f;
        const float sx = ws.nx[i];
        const float sy = ws.ny[i];
        const float sz = ws.nz[i];

        float lon_adv = 0.0f, sx_flow = 0.0f, sz_flow = 0.0f, sub_flow = 0.0f, turb1 = 0.0f, turb2 = 0.0f;
        l14_uhj_detail::eval_uhj_chevron_flow(
            lat, lon, sx, sy, sz, ws.seed,
            lon_adv, sx_flow, sz_flow, sub_flow, turb1, turb2
        );

        // 高緯度でも水平帯が上下端に残らないよう流線角 cos(lon_adv) と極勾配を組み合わせる
        const float day_cos_eff = std::cos(lat * 0.72f) * std::cos(lon_adv);
        const float shifted_cos = std::clamp(day_cos_eff + 0.24f * turb1 + 0.11f * turb2, -1.35f, 1.35f);
        therm_score[i] = shifted_cos;

        const float norm_t = std::clamp((shifted_cos + 0.68f) / 1.78f, 0.0f, 1.0f);
        const float temp_f = 24.0f + 228.0f * std::pow(norm_t, 1.25f);
        ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(temp_f)), 16, 255));
        // シェブロン流線上の角距離を aux_metric_m (0..3200 mrad) へ記録
        ws.aux_metric_m[i] = static_cast<int32_t>(std::round(sub_flow * 1000.0f));

        // 亜恒星熱核は赤道ジェットでやや東進・弓なり変形した位置へ配置
        const float pk = std::max(0.0f, sx_flow - 0.52f + 0.10f * turb1);
        peak_score[i] = pk;
        if (pk > 0.04f) peak_elig[i] = 1U;
    }

    // 初期夜側 (~30% -> 最終 ~24-26%) と昼側 H- 光球面 (~70%)
    const float th_night = l14_uhj_detail::quantile_threshold_256(therm_score, nullptr, total, -1.35f, 1.35f, 0.692f);
    // 亜恒星点白熱熱核 [ID 104]: 上書き前 ~5.6% -> 最終 ~3.2% (spec 2-8%)
    const float th_peak  = l14_uhj_detail::sparse_quantile_256(peak_score, peak_elig, 0.80f, 0.056f, 0.08f, total);

    for (size_t i = 0; i < total; ++i) {
        const float turb = fbm_noise_3d_l00_fb(ws.nx[i], ws.ny[i] * 2.5f, ws.nz[i], 4.0f, 2, seed32 + 97U);
        if (therm_score[i] < th_night) {
            const float dip = -360.0f + (therm_score[i] - th_night) * 620.0f + turb * 90.0f;
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(dip)), -1150, -120));
            ws.biome_id[i]    = sheet.id_nightside_silicate_deck;
        } else {
            const float deck_h = 40.0f + (therm_score[i] - th_night) * 420.0f + turb * 75.0f;
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(deck_h)), -60, 680));
            ws.biome_id[i]    = sheet.id_atomic_hydrogen_deck;
        }
        if (peak_elig[i] && peak_score[i] > th_peak) {
            const float u = std::clamp((peak_score[i] - th_peak) / std::max(0.06f, 0.72f - th_peak), 0.0f, 1.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(1650.0f + u * 2150.0f)), 1400, 4000));
            ws.biome_id[i]    = sheet.id_substellar_thermal_peak;
        }
    }

    l14_uhj_detail::recompute_sphere_slope_permille(ws);
}

#endif // FB_S01_L14_P01_H_MINUS_PHOTOSPHERE_HOTSPOT_HPP
