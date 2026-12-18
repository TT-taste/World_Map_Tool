// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L12_P02_HYDROCARBON_DAG_TAR_TIC_HPP
#define FB_S01_L12_P02_HYDROCARBON_DAG_TAR_TIC_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L12_P01)_graphite_sic_diamond_exhumation.hpp"

// =============================================================================
// 天体クラス 12 (炭素過剰・還元鉱物惑星・カーボン・プラネット型): 第2幕 [L12-P02]
//   球面論理 炭化水素樹状水文流路 [ID 89] と 炭化チタン黄金露頭 [ID 90] の削り出し
// =============================================================================

inline void execute_carbon_hydrocarbon_dag_tar_tic_s01_l12_p02_fb(
    const CarbonRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0xC0C02020ULL);
    const size_t total = ws.total_cells;

    // 1. 球面論理 水文DAG 集水累積の構築 (ID 89 樹状流域確定)
    solve_planetary_hydrology_dag_meander_l00_fb(ws, sheet.sea_level_elevation_m, 136.0f, false, false, 12U);

    // 非海盆・非SiC極高地の集水渓谷に ID 89 (~3.2% global, spec 1.5-5%)
    float*   riv_score = ws.scratch_f32_0;
    uint8_t* riv_elig  = ws.scratch_u8_0;
    uint32_t r_cnt = 0U;
    for (size_t i = 0; i < total; ++i) {
        riv_score[i] = 0.0f;
        riv_elig[i]  = 0U;
        if (ws.elevation_m[i] > sheet.sea_level_elevation_m &&
            ws.biome_id[i] == sheet.id_graphite_sheet_plains &&
            ws.flow_accum[i] >= 5.0f) {
            riv_score[i] = std::log2(ws.flow_accum[i]);
            riv_elig[i]  = 1U;
            ++r_cnt;
        }
    }
    const float r_frac = (r_cnt > 0U)
        ? std::clamp((0.032f * static_cast<float>(total)) / static_cast<float>(r_cnt), 0.05f, 0.92f)
        : 0.30f;
    const float th_riv = std::max(2.3f, l12_carbon_detail::quantile_threshold_256(riv_score, riv_elig, total, 2.0f, 16.0f, r_frac));

    // 2. 24個の炭化チタン黄金結晶露頭 (TiC Batholiths)
    constexpr int32_t kTicCnt = 24;
    float tx_p[kTicCnt], ty_p[kTicCnt], tz_p[kTicCnt], tr_p[kTicCnt];
    for (int32_t k = 0; k < kTicCnt; ++k) {
        const float u = hash_signed_float_l00_fb(static_cast<uint32_t>(k * 41 + 11), seed32) * 0.76f;
        const float lon = -2.7f + (static_cast<float>(k) + 0.5f) * (5.4f / kTicCnt)
                        + hash_signed_float_l00_fb(static_cast<uint32_t>(k * 67 + 19), seed32) * 0.20f;
        const float r_xy = std::sqrt(std::max(0.0f, 1.0f - u * u));
        tx_p[k] = r_xy * std::cos(lon);
        ty_p[k] = u;
        tz_p[k] = r_xy * std::sin(lon);
        tr_p[k] = 0.074f + 0.026f * (0.5f + 0.5f * hash_signed_float_l00_fb(static_cast<uint32_t>(k * 89 + 5), seed32));
    }

    float*   tic_score = ws.scratch_f32_1;
    uint8_t* tic_elig  = ws.scratch_u8_1;
    uint32_t tic_cnt = 0U;

    for (size_t i = 0; i < total; ++i) {
        tic_score[i] = 0.0f;
        tic_elig[i]  = 0U;
        const float sx = ws.nx[i];
        const float sy = ws.ny[i];
        const float sz = ws.nz[i];

        ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(175.0f - std::abs(sy) * 80.0f), 45, 225));

        if (riv_elig[i] != 0U && riv_score[i] > th_riv) {
            ws.elevation_m[i] = static_cast<int16_t>(std::max<int32_t>(18, ws.elevation_m[i] - 95));
            ws.biome_id[i]    = sheet.id_hydrocarbon_fluvial_network;
            continue;
        }

        if (ws.elevation_m[i] > sheet.sea_level_elevation_m &&
            ws.biome_id[i] == sheet.id_graphite_sheet_plains) {
            const float w0 = fbm_noise_3d_l00_fb(sx, sy, sz, 5.2f, 2, seed32 + 43U);
            float best_t = 0.0f;
            for (int32_t k = 0; k < kTicCnt; ++k) {
                const float dx = sx - tx_p[k];
                const float dy = sy - ty_p[k];
                const float dz = sz - tz_p[k];
                const float d  = std::sqrt(dx * dx + dy * dy + dz * dz) + 0.014f * w0;
                const float nr = d / tr_p[k];
                if (nr < 1.35f) {
                    const float val = std::exp(-std::pow(nr / 0.85f, 2.0f));
                    if (val > best_t) best_t = val;
                }
            }
            tic_score[i] = best_t;
            if (best_t > 0.08f) {
                tic_elig[i] = 1U;
                ++tic_cnt;
            }
        }
    }

    const float tic_frac = (tic_cnt > 0U)
        ? std::clamp((0.026f * static_cast<float>(total)) / static_cast<float>(tic_cnt), 0.06f, 0.94f)
        : 0.40f;
    const float th_tic = std::max(0.09f, l12_carbon_detail::quantile_threshold_256(tic_score, tic_elig, total, 0.0f, 1.0f, tic_frac));

    for (size_t i = 0; i < total; ++i) {
        if (tic_elig[i] != 0U && tic_score[i] > th_tic) {
            const float lift = std::clamp((tic_score[i] - th_tic) / 0.45f, 0.0f, 1.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(std::max<int32_t>(ws.elevation_m[i] + 520, 920) + static_cast<int32_t>(std::round(lift * 950.0f)), 600, 3200));
            ws.biome_id[i]    = sheet.id_titanium_carbide_outcrops;
        }
    }

    solve_planetary_hydrology_dag_meander_l00_fb(ws, sheet.sea_level_elevation_m, 136.0f, false, false, 12U);
    l12_carbon_detail::recompute_sphere_slope_permille(ws);
}

#endif // FB_S01_L12_P02_HYDROCARBON_DAG_TAR_TIC_HPP
