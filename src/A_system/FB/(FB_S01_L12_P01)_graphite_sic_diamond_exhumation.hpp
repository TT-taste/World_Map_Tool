// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L12_P01_GRAPHITE_SIC_DIAMOND_EXHUMATION_HPP
#define FB_S01_L12_P01_GRAPHITE_SIC_DIAMOND_EXHUMATION_HPP

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 12 (炭素過剰・還元鉱物惑星・カーボン・プラネット型): 第1幕 [L12-P01]
//   結晶グラファイト平原 [ID 85]・炭化ケイ素(SiC)鋭峰 [ID 86]・
//   粘性ピッチタール海盆地 [ID 88]・多結晶ダイヤモンド露頭 [ID 87] の形成
// =============================================================================

namespace l12_carbon_detail {

inline float smoothstep_l12(float e0, float e1, float x) noexcept {
    if (e1 <= e0) return (x >= e1) ? 1.0f : 0.0f;
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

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
    int32_t max_step_m = 460,
    int passes = 6
) noexcept {
    clamp_sphere_spikes_and_cliffs_l00_fb(ws, max_step_m, passes, -3200, 5800, 340);
    const size_t total = static_cast<size_t>(ws.total_cells);
    for (size_t i = 0; i < total; ++i) {
        if (ws.elevation_m[i] == 0) {
            ws.elevation_m[i] = 1;
        }
    }
}

} // namespace l12_carbon_detail

inline void execute_carbon_graphite_sic_diamond_exhumation_s01_l12_p01_fb(
    const CarbonRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0xC0C01010ULL);
    const size_t total = ws.total_cells;

    // 18個の多結晶ダイヤモンド衝突変成・キンバーライト環母点
    constexpr int32_t kDiaCnt = 18;
    float dx_p[kDiaCnt], dy_p[kDiaCnt], dz_p[kDiaCnt], dr_p[kDiaCnt];
    for (int32_t k = 0; k < kDiaCnt; ++k) {
        const float u = hash_signed_float_l00_fb(static_cast<uint32_t>(k * 31 + 7), seed32) * 0.74f;
        const float lon = -2.65f + (static_cast<float>(k) + 0.5f) * (5.30f / kDiaCnt)
                        + hash_signed_float_l00_fb(static_cast<uint32_t>(k * 53 + 13), seed32) * 0.24f;
        const float r_xy = std::sqrt(std::max(0.0f, 1.0f - u * u));
        dx_p[k] = r_xy * std::cos(lon);
        dy_p[k] = u;
        dz_p[k] = r_xy * std::sin(lon);
        dr_p[k] = 0.126f + 0.042f * (0.5f + 0.5f * hash_signed_float_l00_fb(static_cast<uint32_t>(k * 71 + 3), seed32));
    }

    float*   macro_score = ws.scratch_f32_0;
    float*   crag_score  = ws.scratch_f32_1;
    float*   dia_score   = ws.scratch_f32_2;
    uint8_t* dia_elig    = ws.scratch_u8_0;
    uint8_t* land_elig   = ws.scratch_u8_1;

    for (size_t i = 0; i < total; ++i) {
        const float sx = ws.nx[i];
        const float sy = ws.ny[i];
        const float sz = ws.nz[i];
        const float lon = static_cast<float>(ws.lon_mrad[i]) * 0.001f;
        dia_elig[i]  = 0U;
        land_elig[i] = 0U;

        const float wx = fbm_noise_3d_l00_fb(sx, sy, sz, 2.0f, 3, seed32 + 11U);
        const float wy = fbm_noise_3d_l00_fb(sy, sz, sx, 2.0f, 3, seed32 + 37U);
        const float wz = fbm_noise_3d_l00_fb(sz, sx, sy, 2.0f, 3, seed32 + 61U);
        const float tx = sx + 0.34f * wx;
        const float ty = sy + 0.34f * wy;
        const float tz = sz + 0.34f * wz;

        const float craton_f = fbm_noise_3d_l00_fb(tx, ty, tz, 2.1f, 4, seed32 + 83U);
        const float ridge_f  = 1.0f - std::abs(fbm_noise_3d_l00_fb(tx * 1.4f, ty * 1.4f, tz * 1.4f, 3.8f, 3, seed32 + 109U));
        const float polar_lobe = l12_carbon_detail::smoothstep_l12(
            0.75f, 0.96f,
            std::abs(sy) + 0.085f * std::sin(lon * 3.0f + 1.4f * wx) + 0.055f * std::cos(lon * 5.0f - wy)
        );

        macro_score[i] = craton_f + 0.14f * (ridge_f - 0.5f) + polar_lobe * 0.52f;
        crag_score[i]  = 0.55f * craton_f + 0.45f * (ridge_f - 0.4f);

        float best_dia = 0.0f;
        for (int32_t k = 0; k < kDiaCnt; ++k) {
            const float dx = sx - dx_p[k];
            const float dy = sy - dy_p[k];
            const float dz = sz - dz_p[k];
            const float d  = std::sqrt(dx * dx + dy * dy + dz * dz) + 0.020f * wx;
            const float nr = d / dr_p[k];
            if (nr < 1.35f) {
                const float val = std::exp(-std::pow(nr / 0.85f, 2.0f));
                if (val > best_dia) best_dia = val;
            }
        }
        dia_score[i] = best_dia;
    }

    // 粘性ピッチタール海 [ID 88]: 下位 ~18.5% (spec 10-25%)
    const float th_sea = l12_carbon_detail::quantile_threshold_256(macro_score, nullptr, total, -0.95f, 0.95f, 0.815f);

    uint32_t land_cnt = 0U;
    for (size_t i = 0; i < total; ++i) {
        const float fine = fbm_noise_3d_l00_fb(ws.nx[i], ws.ny[i], ws.nz[i], 5.6f, 2, seed32 + 173U);
        const float d_sea = macro_score[i] - th_sea;
        float elev = 0.0f;
        if (d_sea <= 0.0f) {
            elev = -8.0f + d_sea * 2800.0f + fine * 140.0f;
            elev = std::min(elev, -8.0f);
            ws.biome_id[i] = sheet.id_viscous_pitch_tar_sea;
        } else {
            elev = 8.0f + d_sea * 2650.0f + crag_score[i] * 780.0f + fine * 220.0f;
            elev = std::max(elev, 8.0f);
            ws.biome_id[i] = sheet.id_graphite_sheet_plains;
            land_elig[i] = 1U;
            ++land_cnt;
            if (dia_score[i] > 0.04f) dia_elig[i] = 1U;
        }
        int32_t z_int = static_cast<int32_t>(std::round(elev));
        if (z_int == sheet.sea_level_elevation_m) z_int = (d_sea <= 0.0f) ? -8 : 8;
        ws.elevation_m[i] = static_cast<int16_t>(std::clamp(z_int, -2600, 4800));
        ws.bedrock_m[i]   = 12000;
        ws.sediment_m[i]  = (d_sea <= 0.0f) ? 600 : 120;
    }

    // 炭化ケイ素鋭峰 [ID 86]: 全体 ~23.5% (spec 15-30%) を陸地上位 crag_score に割り当て
    const float sic_frac = (land_cnt > 0U)
        ? std::clamp((0.235f * static_cast<float>(total)) / static_cast<float>(land_cnt), 0.15f, 0.55f)
        : 0.25f;
    const float th_sic = l12_carbon_detail::quantile_threshold_256(crag_score, land_elig, total, -0.80f, 1.00f, sic_frac);

    for (size_t i = 0; i < total; ++i) {
        if (land_elig[i] != 0U && crag_score[i] >= th_sic) {
            const float lift = std::clamp((crag_score[i] - th_sic) / 0.45f, 0.0f, 1.0f);
            const int32_t ne = std::max<int32_t>(static_cast<int32_t>(ws.elevation_m[i]) + 720, 1450 + static_cast<int32_t>(std::round(lift * 2850.0f)));
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp(ne, 1200, 5200));
            ws.biome_id[i]    = sheet.id_silicon_carbide_crag;
            dia_elig[i]       = 0U;
        }
    }

    // 多結晶ダイヤモンド基盤 [ID 87]: 全体 ~4.6% (spec 3-8%) を非SiC陸地に割り当て
    uint32_t dia_cnt = 0U;
    for (size_t i = 0; i < total; ++i) dia_cnt += dia_elig[i];
    const float dia_frac = (dia_cnt > 0U)
        ? std::clamp((0.048f * static_cast<float>(total)) / static_cast<float>(dia_cnt), 0.06f, 0.94f)
        : 0.40f;
    const float th_dia = std::max(0.05f, l12_carbon_detail::quantile_threshold_256(dia_score, dia_elig, total, 0.0f, 1.0f, dia_frac));

    for (size_t i = 0; i < total; ++i) {
        if (dia_elig[i] != 0U && dia_score[i] > th_dia) {
            const float bump = std::clamp((dia_score[i] - th_dia) / 0.45f, 0.0f, 1.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(ws.elevation_m[i] + 380 + static_cast<int32_t>(std::round(bump * 520.0f)), 250, 3800));
            ws.biome_id[i]    = sheet.id_polycrystalline_diamond_bedrock;
        }
    }

    l12_carbon_detail::recompute_sphere_slope_permille(ws);
}

#endif // FB_S01_L12_P01_GRAPHITE_SIC_DIAMOND_EXHUMATION_HPP
