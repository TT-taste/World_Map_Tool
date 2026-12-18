// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L10_P01_SUBSTELLAR_MAGMA_OCEAN_HPP
#define FB_S01_L10_P01_SUBSTELLAR_MAGMA_OCEAN_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 10 (超高温溶融マグマ圏 / Lava World): 第1幕 [L10-P01]
//   - 純粋球面論理格子中心への球面座標再計算
//   - ドメインワープ潮汐直下点による昼側珪酸塩マグマオーシャン [ID 71] (約44%, -3600..-120m)
//   - 難揮発性(Ca/Al/Ti)残存島弧・山岳高地 [ID 77] / 夜側黒曜石ガラス低地基盤 [ID 73]
//   - 連続 0m 海岸スロープ (Coast Cliff ゼロ)
// =============================================================================

inline float smoothstep_l10_p01(float e0, float e1, float x) noexcept {
    if (e1 <= e0) {
        return (x >= e1) ? 1.0f : 0.0f;
    }
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float histogram_quantile_256_l10_p01(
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
        ++hist[std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f))];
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

inline void execute_lava_substellar_magma_ocean_s01_l10_p01_fb(
    const LavaRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0xA0A01010ULL);
    const size_t   total  = ws.total_cells;
    const uint16_t iw_u16 = ws.width;
    const uint16_t ih_u16 = ws.height;
    (void)iw_u16;
    (void)ih_u16;

    float min_land = 1.0e9f, max_land = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float sub_rad = static_cast<float>(ws.substellar_mrad[i]) * 0.001f;
        const float w_sub   = fbm_noise_3d_l00_fb(x, y, z, 2.3f, 3, seed32 + 19U);
        const float sub_w   = sub_rad + w_sub * 0.34f;
        const float temp_f  = 244.0f * std::pow(std::max(0.0f, std::cos(sub_w * 0.68f)), 0.85f) + 12.0f;
        ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(temp_f)), 10, 255));

        const float crust_f  = fbm_noise_3d_l00_fb(y, z, x, 2.7f, 4, seed32 + 53U);
        const float isl_f    = fbm_noise_3d_l00_fb(z, x, y, 5.4f, 3, seed32 + 97U);
        // 高スコア = 固化陸地（夜側半球 + 昼側の難揮発性焦土群島）, 低スコア = 白熱マグマオーシャン
        const float land_sc  = (0.5f - 0.5f * std::cos(sub_w)) * 1.18f + crust_f * 0.68f + isl_f * 0.32f;
        ws.bedrock_m[i]      = land_sc;
        if (land_sc < min_land) min_land = land_sc;
        if (land_sc > max_land) max_land = land_sc;

        ws.moisture_u8[i]     = 24U;
        ws.volcanic_u8[i]     = 0U;
        ws.sublimation_u8[i]  = 0U;
        ws.radiation_u8[i]    = 0U;
        ws.thermal_flux[i]    = 0.0f;
        ws.sediment_m[i]      = 0.0f;
        ws.aux_metric_m[i]    = 0;
        ws.flow_accum[i]      = 0.0f;
        ws.downslope_index[i] = -1;
        ws.downslope_dir[i]   = 255U;
    }

    // 海洋率 ~47.5% (うち外縁 ~2.8% が パホホイ溶岩岸になるため 海底 ID 71 ~44.0% に着地)
    const float sea_cut = histogram_quantile_256_l10_p01(ws.bedrock_m, total, min_land, max_land, 0.475f);
    const float span    = std::max(0.08f, (max_land - min_land) * 0.45f);

    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float ridge = 1.0f - std::abs(fbm_noise_3d_l00_fb(x, y, z, 6.2f, 3, seed32 + 131U));
        const float fin   = fbm_noise_3d_l00_fb(z, y, x, 10.5f, 2, seed32 + 173U);
        const float norm  = std::clamp((ws.bedrock_m[i] - sea_cut) / span, -1.0f, 1.0f);

        float elev = 0.0f;
        if (norm >= 0.0f) {
            elev = 40.0f + std::pow(norm, 0.85f) * 2350.0f + ridge * 480.0f + fin * 140.0f;
        } else {
            elev = -35.0f - std::pow(-norm, 0.88f) * 3200.0f + fin * 120.0f;
        }
        int32_t z_int = std::clamp<int32_t>(static_cast<int32_t>(std::round(elev)), -4200, 4400);
        if (z_int == sheet.sea_level_elevation_m) z_int = (norm >= 0.0f) ? 1 : -1;
        ws.elevation_m[i] = static_cast<int16_t>(z_int);

        if (z_int <= sheet.sea_level_elevation_m) {
            ws.biome_id[i]    = sheet.id_silicate_magma_ocean; // [ID 71]
            const float depth_u = std::clamp(static_cast<float>(-z_int) / 3400.0f, 0.0f, 1.0f);
            ws.volcanic_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(155.0f + (1.0f - depth_u) * 80.0f)), 140, 240));
        } else if (z_int >= 1250 || (ws.substellar_mrad[i] < 1350U && z_int >= 350)) {
            ws.biome_id[i] = sheet.id_condensed_heavy_metal_highlands; // [ID 77]
        } else {
            ws.biome_id[i] = sheet.id_obsidian_vitrophyre_plain; // [ID 73]
        }
    }

    ws.hydrology_base_level_m   = sheet.sea_level_elevation_m;
    ws.hydrology_flow_threshold = std::max(36.0f, static_cast<float>(total) * 0.00085f);
    compute_planetary_slope_permille_l00_fb(ws);
}

#endif // FB_S01_L10_P01_SUBSTELLAR_MAGMA_OCEAN_HPP
