// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L10_P02_SILICATE_RAIN_OBSIDIAN_HPP
#define FB_S01_L10_P02_SILICATE_RAIN_OBSIDIAN_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"
#include "(FB_S01_L10_P01)_substellar_magma_ocean.hpp"

// =============================================================================
// 天体クラス 10 (超高温溶融マグマ圏 / Lava World): 第2幕 [L10-P02]
//   - 半凝固パホホイ溶岩岸・薄殻マージン [ID 72] (256分位 約 5.4%, 3..8%)
//   - 珪酸塩鉱物降雨・火砕凝結フロント [ID 74] (256分位 約 5.2%, 2..7%, 極帯横縞抑止)
//   - 球面論理 水文溶岩流路閾値設定 (実流路マスクは B_system 03_FB で構築)
// =============================================================================

inline void execute_lava_silicate_rain_obsidian_s01_l10_p02_fb(
    const LavaRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0xA0A02020ULL);
    const size_t   total  = ws.total_cells;
    const int32_t  iw     = static_cast<int32_t>(ws.width);
    const int32_t  ih     = static_cast<int32_t>(ws.height);

    // -------------------------------------------------------------------------
    // 1. [ID 72] 半凝固パホホイ溶岩岸 (海岸線近傍 ±280m に 256分位 約 5.4%)
    // -------------------------------------------------------------------------
    size_t coast_cand = 0U;
    float  c_min = 1.0e9f, c_max = -1.0e9f;
    for (int32_t r = 0; r < ih; ++r) {
        for (int32_t c = 0; c < iw; ++c) {
            const size_t idx = static_cast<size_t>(r) * iw + c;
            const int16_t z0 = ws.elevation_m[idx];
            bool touches_coast = false;
            for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                const int32_t nidx = get_sphere_neighbor_index_l00_fb(c, r, d, iw, ih);
                if (nidx >= 0) {
                    const int16_t zn = ws.elevation_m[nidx];
                    if ((z0 <= 0 && zn > 0) || (z0 > 0 && zn <= 0)) {
                        touches_coast = true;
                        break;
                    }
                }
            }
            if (std::abs(z0) <= 320 || touches_coast) {
                const float x = ws.nx[idx], y = ws.ny[idx], z = ws.nz[idx];
                const float jw = fbm_noise_3d_l00_fb(x, y, z, 8.2f, 2, seed32 + 19U);
                const float prox = 1.0f - std::clamp(static_cast<float>(std::abs(z0)) / 340.0f, 0.0f, 1.0f);
                const float sc = prox * 0.72f + (touches_coast ? 0.35f : 0.0f) + jw * 0.14f;
                ws.bedrock_m[idx] = sc;
                if (sc < c_min) c_min = sc;
                if (sc > c_max) c_max = sc;
                ++coast_cand;
            } else {
                ws.bedrock_m[idx] = -1.0e9f;
            }
        }
    }

    if (coast_cand > 0U) {
        const float span = std::max(1.0e-5f, c_max - c_min);
        uint32_t hist[256]{};
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > -1.0e8f) {
                const float u = std::clamp((ws.bedrock_m[i] - c_min) / span, 0.0f, 1.0f);
                ++hist[std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f))];
            }
        }
        const uint64_t target_c = std::min<uint64_t>(coast_cand, static_cast<uint64_t>(0.054f * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t c_bin = 128U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= target_c) { c_bin = static_cast<uint32_t>(b); break; }
        }
        const float c_cut = c_min + (static_cast<float>(c_bin) / 256.0f) * span;
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] >= c_cut) {
                ws.biome_id[i]    = sheet.id_pahoehoe_lava_crust_margin; // [ID 72]
                ws.volcanic_u8[i] = std::max<uint8_t>(ws.volcanic_u8[i], 145U);
            }
        }
    }

    // -------------------------------------------------------------------------
    // 2. [ID 74] 珪酸塩鉱物降雨・火砕凝結フロント (約 5.2%, 2..7%)
    // -------------------------------------------------------------------------
    size_t rain_cand = 0U;
    float  r_min = 1.0e9f, r_max = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        if (ws.elevation_m[i] > 0 && ws.biome_id[i] != sheet.id_pahoehoe_lava_crust_margin) {
            const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
            const float w_term   = fbm_noise_3d_l00_fb(x, y, z, 3.4f, 3, seed32 + 43U);
            const float vent_f   = 0.5f + 0.5f * fbm_noise_3d_l00_fb(y, z, x, 7.6f, 2, seed32 + 89U);
            const float sub_rad  = static_cast<float>(ws.substellar_mrad[i]) * 0.001f + w_term * 0.38f;
            const float pol_att  = 1.0f - 0.65f * (y * y);
            const float tw_band  = std::exp(-((sub_rad - 1.52f) * (sub_rad - 1.52f)) / (2.0f * 0.34f * 0.34f)) * pol_att;
            const float r_sc     = tw_band * (0.48f + 0.52f * vent_f) + vent_f * 0.24f;
            ws.bedrock_m[i] = r_sc;
            if (r_sc < r_min) r_min = r_sc;
            if (r_sc > r_max) r_max = r_sc;
            ++rain_cand;
        } else {
            ws.bedrock_m[i] = -1.0e9f;
        }
    }

    if (rain_cand > 0U) {
        const float span = std::max(1.0e-5f, r_max - r_min);
        uint32_t hist[256]{};
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > -1.0e8f) {
                const float u = std::clamp((ws.bedrock_m[i] - r_min) / span, 0.0f, 1.0f);
                ++hist[std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f))];
            }
        }
        const uint64_t target_r = std::min<uint64_t>(rain_cand, static_cast<uint64_t>(0.052f * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t r_bin = 128U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= target_r) { r_bin = static_cast<uint32_t>(b); break; }
        }
        const float r_cut  = r_min + (static_cast<float>(r_bin) / 256.0f) * span;
        const float r_span = std::max(0.05f, r_max - r_cut);
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] >= r_cut) {
                ws.biome_id[i] = sheet.id_pyroclastic_vent_rock_rain; // [ID 74]
                const float rn = std::clamp((ws.bedrock_m[i] - r_cut) / r_span, 0.0f, 1.0f);
                ws.moisture_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
                    static_cast<int32_t>(std::round(150.0f + rn * 95.0f)), 150, 245
                ));
                ws.volcanic_u8[i] = std::max<uint8_t>(ws.volcanic_u8[i], static_cast<uint8_t>(110.0f + rn * 90.0f));
            }
        }
    }

    ws.hydrology_base_level_m   = sheet.sea_level_elevation_m;
    ws.hydrology_flow_threshold = std::max(58.0f, static_cast<float>(total) * 0.0014f);
    compute_planetary_slope_permille_l00_fb(ws);
}

#endif // FB_S01_L10_P02_SILICATE_RAIN_OBSIDIAN_HPP
