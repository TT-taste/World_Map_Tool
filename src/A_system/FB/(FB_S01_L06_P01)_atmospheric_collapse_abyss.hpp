// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L06_P01_ATMOSPHERIC_COLLAPSE_ABYSS_HPP
#define FB_S01_L06_P01_ATMOSPHERIC_COLLAPSE_ABYSS_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 06 (星間孤立・暗黒地熱惑星・ローグプラネット型): 第1幕 [L06-P01]
//   - 純粋球面論理格子中心への球面座標再計算
//   - ゼロヒープ 256分割ヒストグラム分位点による安定 60.5% 海洋 / 39.5% 大陸骨格形成
//   - 緯度無依存 (S0=0) 内部放射性崩壊地熱フラックス (thermal_flux) の生成
//   - 基盤標高と初期海洋 [ID 42] / 希ガス凍結平原 [ID 46] の確定
// =============================================================================

inline float smoothstep_l06_p01(float e0, float e1, float x) noexcept {
    if (e1 <= e0) {
        return (x >= e1) ? 1.0f : 0.0f;
    }
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float histogram_quantile_256_l06_p01(
    const float* values,
    size_t count,
    float min_v,
    float max_v,
    float target_fraction
) noexcept {
    uint32_t hist[256]{};
    const float span = std::max(1.0e-5f, max_v - min_v);
    for (size_t i = 0; i < count; ++i) {
        const float u = std::clamp((values[i] - min_v) / span, 0.0f, 1.0f);
        const uint32_t b = std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f));
        ++hist[b];
    }
    const uint64_t target_cnt = static_cast<uint64_t>(std::clamp(target_fraction, 0.0f, 1.0f) * static_cast<float>(count));
    uint64_t accum = 0ULL;
    uint32_t chosen_b = 128U;
    for (uint32_t b = 0U; b < 256U; ++b) {
        accum += hist[b];
        if (accum >= target_cnt) {
            chosen_b = b;
            break;
        }
    }
    return min_v + (static_cast<float>(chosen_b) + 0.5f) / 256.0f * span;
}

inline void execute_rogue_atmospheric_collapse_abyss_s01_l06_p01_fb(
    const RogueRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    static constexpr float PI_VAL      = 3.14159265358979323846f;
    static constexpr int32_t NUM_CRATON = 4;

    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x60601010ULL);
    const size_t   total  = ws.total_cells;
    const uint16_t iw_u16 = ws.width;
    const uint16_t ih_u16 = ws.height;
    (void)iw_u16;
    (void)ih_u16;

    // 4象限暗黒大陸盾母点 (盤面端の極端な寸断を防ぎ戦略地形を確保)
    float cr_x[NUM_CRATON]{}, cr_y[NUM_CRATON]{}, cr_z[NUM_CRATON]{}, cr_r[NUM_CRATON]{};
    for (int32_t k = 0; k < NUM_CRATON; ++k) {
        const float yc = hash_signed_float_l00_fb(static_cast<uint32_t>(k * 37 + 11), seed32) * 0.58f;
        const float lon = -PI_VAL + (static_cast<float>(k) + 0.5f) * (PI_VAL * 0.5f)
                        + hash_signed_float_l00_fb(static_cast<uint32_t>(k * 61 + 19), seed32) * 0.34f;
        const float rxy = std::sqrt(std::max(0.0f, 1.0f - yc * yc));
        cr_x[k] = rxy * std::cos(lon);
        cr_y[k] = yc;
        cr_z[k] = rxy * std::sin(lon);
        cr_r[k] = 0.52f + hash_unit_float_l00_fb(static_cast<uint32_t>(k * 89 + 23), seed32) * 0.14f;
    }

    float min_raw = 1.0e9f;
    float max_raw = -1.0e9f;

    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i];
        const float y = ws.ny[i];
        const float z = ws.nz[i];

        const float dw_x = fbm_noise_3d_l00_fb(x, y, z, 2.5f, 3, seed32 + 101U);
        const float dw_y = fbm_noise_3d_l00_fb(y, z, x, 2.5f, 3, seed32 + 211U);
        const float dw_z = fbm_noise_3d_l00_fb(z, x, y, 2.5f, 3, seed32 + 307U);
        float wx = x + 0.18f * dw_x;
        float wy = y + 0.14f * dw_y;
        float wz = z + 0.18f * dw_z;
        const float wl = std::max(1.0e-5f, std::sqrt(wx * wx + wy * wy + wz * wz));
        wx /= wl; wy /= wl; wz /= wl;

        const float crust_f  = fbm_noise_3d_l00_fb(wx, wy, wz, 2.3f, 4, seed32 + 19U);
        const float detail_f = fbm_noise_3d_l00_fb(x, y, z, 6.8f, 3, seed32 + 47U);
        const float fine_f   = fbm_noise_3d_l00_fb(x, y, z, 13.5f, 2, seed32 + 67U);
        const float rdg_raw  = fbm_noise_3d_l00_fb(wx, wy, wz, 4.4f, 3, seed32 + 97U);
        const float spine    = smoothstep_l06_p01(0.46f, 0.94f, 1.0f - std::sqrt(rdg_raw * rdg_raw + 0.008f));

        float craton_w = 0.0f;
        for (int32_t k = 0; k < NUM_CRATON; ++k) {
            const float ang = angular_dist_unit_sphere_l00_fb(wx, wy, wz, cr_x[k], cr_y[k], cr_z[k]);
            const float aw  = ang / (cr_r[k] * (1.0f + 0.28f * detail_f));
            const float cw  = 1.0f - smoothstep_l06_p01(0.35f, 1.15f, aw);
            if (cw > craton_w) {
                craton_w = cw;
            }
        }

        const float raw_h = craton_w * 0.72f + crust_f * 0.56f + spine * 0.34f + detail_f * 0.18f + fine_f * 0.06f;
        ws.bedrock_m[i] = raw_h;
        if (raw_h < min_raw) min_raw = raw_h;
        if (raw_h > max_raw) max_raw = raw_h;

        // 恒星日射ゼロのため、内部地熱熱源のみに基づく熱フラックス場 (thermal_flux 0..1)
        const float heat_macro = fbm_noise_3d_l00_fb(wx, wy, wz, 3.0f, 3, seed32 + 83U);
        const float heat_meso  = fbm_noise_3d_l00_fb(x, y, z, 6.5f, 2, seed32 + 127U);
        const float t_flux     = std::clamp(0.48f + 0.42f * heat_macro + 0.22f * heat_meso, 0.0f, 1.0f);
        ws.thermal_flux[i]   = t_flux;
        ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(28.0f + t_flux * 94.0f)), 14, 175));
        ws.volcanic_u8[i]    = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(t_flux * 105.0f)), 0, 120));
        ws.moisture_u8[i]    = 0U;
        ws.sublimation_u8[i] = 0U;
        ws.radiation_u8[i]   = 0U;
    }

    // 全シード不変 60.5% 海洋 / 39.5% 陸地 海水準しきい値を確定
    const float sea_cut = histogram_quantile_256_l06_p01(ws.bedrock_m, total, min_raw, max_raw, 0.605f);
    const float pos_span = std::max(0.05f, max_raw - sea_cut);
    const float neg_span = std::max(0.05f, sea_cut - min_raw);

    for (size_t i = 0; i < total; ++i) {
        const float diff = ws.bedrock_m[i] - sea_cut;
        float elev = 0.0f;
        if (diff > 0.0f) {
            const float u = std::clamp(diff / pos_span, 0.0f, 1.0f);
            // 緩やかな沿岸台地(+30m..+750m) 〜 高峻山岳地帯(+800m..+3,450m)
            elev = 32.0f + std::pow(u, 1.38f) * 3350.0f;
            ws.biome_id[i] = sheet.id_frozen_noble_gas_plain; // [ID 46]
        } else {
            const float u = std::clamp(-diff / neg_span, 0.0f, 1.0f);
            // 緩やかな大陸棚(-30m..-450m) 〜 深海平原(-1,200m..-4,800m)
            elev = -32.0f - std::pow(u, 1.15f) * 4650.0f;
            ws.biome_id[i] = sheet.id_abyssal_dark_ocean;     // [ID 42]
        }
        int32_t z_int = static_cast<int32_t>(std::round(elev));
        if (z_int == sheet.sea_level_elevation_m) {
            z_int = sheet.zero_offset_elevation_m;
        }
        ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(z_int, -6200, 4600));
    }

    const int32_t iw = static_cast<int32_t>(ws.width);
    const int32_t ih = static_cast<int32_t>(ws.height);
    const float run_m = std::max(1000.0f, ws.slope_reference_run_m);
    for (int32_t r = 0; r < ih; ++r) {
        for (int32_t c = 0; c < iw; ++c) {
            const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
            const int32_t z0 = ws.elevation_m[idx];
            int32_t max_dz = 0;
            for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                const int32_t nidx = get_sphere_neighbor_index_l00_fb(c, r, d, iw, ih);
                if (nidx >= 0) {
                    const int32_t dz = std::abs(z0 - static_cast<int32_t>(ws.elevation_m[nidx]));
                    if (dz > max_dz) max_dz = dz;
                }
            }
            const int32_t pm = static_cast<int32_t>((static_cast<float>(max_dz) * 1000.0f) / run_m);
            ws.slope_permille[idx] = static_cast<uint16_t>(std::clamp(pm, 0, 65535));
        }
    }
}

#endif // FB_S01_L06_P01_ATMOSPHERIC_COLLAPSE_ABYSS_HPP
