// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L13_P01_TAYLOR_COLUMN_ZONES_BELTS_HPP
#define FB_S01_L13_P01_TAYLOR_COLUMN_ZONES_BELTS_HPP

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 13 (巨大ガス惑星・木星型): 第1幕 [L13-P01]
//   東西帯状アンモニア白雲ゾーン [ID 94] と 沈降褐色ベルト [ID 95] の乱流形成 (球面論理近傍)
// =============================================================================

namespace l13_jovian_detail {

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
    int32_t max_step_m = 360,
    int passes = 6
) noexcept {
    clamp_sphere_spikes_and_cliffs_l00_fb(ws, max_step_m, passes, -3200, 4600, 480);
}

inline float wrap_lon_pi(float dlon) noexcept {
    constexpr float kPi = 3.14159265f;
    constexpr float kTwoPi = 6.28318530f;
    while (dlon > kPi) dlon -= kTwoPi;
    while (dlon < -kPi) dlon += kTwoPi;
    return dlon;
}

struct JovianStormSpec {
    float lat;
    float lon;
    float r_lat;
    float r_lon;
    float tilt;
    bool  is_grs;
};

inline void build_jovian_storms(uint64_t ws_seed, JovianStormSpec out_storms[5]) noexcept {
    // 盘面比 1.134:1 上で視覚アスペクト比 E を得る換算係数: 2.0 / 1.134 = 1.76367
    constexpr float kAspectLonPerLat = 1.76367f;
    const uint32_t s = static_cast<uint32_t>(ws_seed ^ 0xD0D07777ULL);

    // k=0: 大赤斑 (GRS) — 東西に長い堂々たる楕円渦 (視覚比 ~2.20:1)
    out_storms[0].lat    = -0.34f + hash_signed_float_l00_fb(13U, s) * 0.08f;
    out_storms[0].lon    = hash_signed_float_l00_fb(29U, s) * 1.95f;
    out_storms[0].r_lat  = 0.120f;
    out_storms[0].r_lon  = out_storms[0].r_lat * 2.20f * kAspectLonPerLat;
    out_storms[0].tilt   = -0.04f + hash_signed_float_l00_fb(37U, s) * 0.03f;
    out_storms[0].is_grs = true;

    // k=1..4: ホワイトオーバル群 (Oval BA + 大小差のある白斑3個, 横長楕円渦 1.65〜2.05:1)
    const float base_lats[4] = { -0.58f, 0.34f, 0.56f, -0.74f };
    const float r_lats[4]    = {  0.084f, 0.068f, 0.053f, 0.042f };
    const float aspects[4]   = {  2.02f,  1.90f,  1.78f,  1.66f };
    for (int k = 0; k < 4; ++k) {
        const uint32_t hk = static_cast<uint32_t>(41 + k * 23);
        float lon_k = wrap_lon_pi(out_storms[0].lon + 1.35f + static_cast<float>(k) * 1.48f
                                  + hash_signed_float_l00_fb(hk + 7U, s) * 0.55f);
        // GRS との極端な重なりを避ける
        if (k == 0 && std::abs(wrap_lon_pi(lon_k - out_storms[0].lon)) < 0.75f) {
            lon_k = wrap_lon_pi(out_storms[0].lon + 2.15f);
        }
        out_storms[k + 1].lat    = base_lats[k] + hash_signed_float_l00_fb(hk, s) * 0.07f;
        out_storms[k + 1].lon    = lon_k;
        out_storms[k + 1].r_lat  = r_lats[k] * (0.94f + 0.14f * hash_signed_float_l00_fb(hk + 13U, s));
        out_storms[k + 1].r_lon  = out_storms[k + 1].r_lat * aspects[k] * kAspectLonPerLat;
        out_storms[k + 1].tilt   = hash_signed_float_l00_fb(hk + 19U, s) * 0.05f;
        out_storms[k + 1].is_grs = false;
    }
}

} // namespace l13_jovian_detail

inline void execute_jovian_taylor_column_zones_belts_s01_l13_p01_fb(
    const JovianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0xD0D01010ULL);
    const size_t total = ws.total_cells;
    const uint16_t w = ws.width;
    const uint16_t h = ws.height;

    l13_jovian_detail::JovianStormSpec storms[5]{};
    l13_jovian_detail::build_jovian_storms(ws.seed, storms);
    const l13_jovian_detail::JovianStormSpec& grs = storms[0];

    const float phase_shift = hash_signed_float_l00_fb(11U, seed32) * 0.22f;
    float* band_scores = ws.scratch_f32_0;
    float* wake_boost  = ws.scratch_f32_1;
    (void)w;
    (void)h;

    for (size_t i = 0; i < total; ++i) {
        const float lat = static_cast<float>(ws.lat_mrad[i]) * 0.001f;
        const float lon = static_cast<float>(ws.lon_mrad[i]) * 0.001f;
        const float sx = ws.nx[i];
        const float sy = ws.ny[i];
        const float sz = ws.nz[i];

        // 東西引き伸ばしロスビー波乱流 + ケルビン・ヘルムホルツ波動
        const float eddy_1 = fbm_noise_3d_l00_fb(sx * 1.3f, sy * 5.2f, sz * 1.3f, 2.8f, 3, seed32 + 19U);
        const float eddy_2 = fbm_noise_3d_l00_fb(sx * 2.1f, sy * 8.5f, sz * 2.1f, 3.6f, 2, seed32 + 53U);
        const float polar_fade = 1.0f - std::clamp((std::abs(sy) - 0.80f) / 0.20f, 0.0f, 1.0f);

        // 大赤斑 (GRS) および白斑群を避けてベルト・ゾーン気流が迂回・巻き込む流線変位 (Flow Deflection)
        float push_total = 0.0f;
        float wake_turbulence = 0.0f;
        {
            const float dl = l13_jovian_detail::wrap_lon_pi(lon - grs.lon);
            const float dlat = lat - grs.lat;
            const float u = dl / (grs.r_lon * 1.48f);
            const float v = dlat / (grs.r_lat * 1.30f);
            const float radial_env = std::exp(-0.28f * u * u - 0.20f * v * v);
            const float sign_v = v / std::sqrt(v * v + 0.14f);
            // lat_w = lat - push -> 北側(v>0)でpush>0なら内側の縞が外側へ押し広げられ、GRSを迂回する
            push_total += sign_v * radial_env * (grs.r_lat * 1.92f);

            // GRS 西側下流の乱流カルマン・ウェイク巻き込み (dl < 0 に長く尾を引く)
            const float wake_u = (dl < 0.0f) ? (-dl / (grs.r_lon * 3.4f)) : (dl / (grs.r_lon * 1.3f));
            const float wake_env = std::exp(-0.60f * wake_u * wake_u - 0.50f * v * v);
            const float wake_osc = std::sin(dl * 6.5f + dlat * 15.0f + eddy_1 * 2.2f);
            wake_turbulence = wake_env * (0.048f * wake_osc + 0.038f * eddy_1);
            push_total += wake_turbulence;
            wake_boost[i] = std::clamp(wake_env * 0.55f + radial_env * 0.25f, 0.0f, 0.65f);
        }
        for (int k = 1; k < 5; ++k) {
            const float dl = l13_jovian_detail::wrap_lon_pi(lon - storms[k].lon);
            const float dlat = lat - storms[k].lat;
            const float u = dl / (storms[k].r_lon * 1.45f);
            const float v = dlat / (storms[k].r_lat * 1.35f);
            const float radial_env = std::exp(-0.42f * u * u - 0.36f * v * v);
            const float sign_v = v / std::sqrt(v * v + 0.18f);
            push_total += sign_v * radial_env * (storms[k].r_lat * 0.85f);
        }

        const float lat_w = lat + phase_shift - push_total * polar_fade + (0.092f * eddy_1 + 0.032f * eddy_2) * polar_fade;
        const float b_main = std::cos(lat_w * 14.5f) + 0.22f * std::cos(lat_w * 7.25f + 0.6f);
        band_scores[i] = b_main * (0.45f + 0.55f * polar_fade) + eddy_1 * 0.11f;
    }

    // ゾーン (94) ~50.5% vs ベルト (95) ~49.5% の初期配分
    const float th_band = l13_jovian_detail::quantile_threshold_256(band_scores, nullptr, total, -1.4f, 1.4f, 0.505f);

    for (size_t i = 0; i < total; ++i) {
        const float d = band_scores[i] - th_band;
        const float turb = fbm_noise_3d_l00_fb(ws.nx[i] * 1.5f, ws.ny[i] * 5.0f, ws.nz[i] * 1.5f, 4.5f, 2, seed32 + 97U);
        if (d >= 0.0f) {
            const float zone_h = std::min(1.0f, d * 1.8f) * 320.0f + turb * 65.0f;
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(zone_h)), -60, 420));
            ws.biome_id[i]    = sheet.id_ammonia_cloud_zone;
            ws.moisture_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(165.0f + turb * 30.0f), 110, 220));
        } else {
            const float belt_h = -220.0f + d * 680.0f + turb * 75.0f;
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(belt_h)), -1050, -80));
            ws.biome_id[i]    = sheet.id_ammonium_brown_belt;
            ws.moisture_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(68.0f + turb * 24.0f), 25, 115));
        }
        // シアー境界からの近接スコア + GRS周辺ウェイクを aux_metric_m (0..1000) に記録
        const float shear_prox = std::max(0.0f, 1.0f - std::abs(d) / 0.36f);
        const float combined_prox = std::clamp(shear_prox + wake_boost[i] * 0.42f, 0.0f, 1.0f);
        ws.aux_metric_m[i] = static_cast<int32_t>(std::round(combined_prox * 1000.0f));
    }

    l13_jovian_detail::recompute_sphere_slope_permille(ws);
}

#endif // FB_S01_L13_P01_TAYLOR_COLUMN_ZONES_BELTS_HPP
