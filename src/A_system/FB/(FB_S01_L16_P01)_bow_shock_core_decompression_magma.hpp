// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L16_P01_BOW_SHOCK_CORE_DECOMPRESSION_MAGMA_HPP
#define FB_S01_L16_P01_BOW_SHOCK_CORE_DECOMPRESSION_MAGMA_HPP

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 16 (大気散逸・蒸発コア惑星・クトニア型): 第1幕 [L16-P01]
//   歪んだ潮汐ロック明暗場・超臨界剥き出し界面 [ID 118]・急減圧マグマ海 [ID 122]・
//   恒星風バウショック露出金属岩石核 [ID 119] の形成 (球面論理近傍)
// =============================================================================

namespace l16_chthonian_detail {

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
    int32_t max_step_m = 300,
    int passes = 8
) noexcept {
    clamp_sphere_spikes_and_cliffs_l00_fb(ws, max_step_m, passes, -3200, 4800, 650);
}

} // namespace l16_chthonian_detail

inline void execute_chthonian_bow_shock_core_decompression_magma_s01_l16_p01_fb(
    const ChthonianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x16161010ULL);
    const size_t total = ws.total_cells;

    const float sub_lon_jit = hash_signed_float_l00_fb(3U, seed32) * 0.14f;
    const float sub_lat_jit = hash_signed_float_l00_fb(5U, seed32) * 0.08f;

    float*   base_score = ws.scratch_f32_0;
    float*   core_score = ws.scratch_f32_1;
    uint8_t* core_elig  = ws.scratch_u8_0;

    for (size_t i = 0; i < total; ++i) {
        core_elig[i] = 0U;
        const float lat = static_cast<float>(ws.lat_mrad[i]) * 0.001f;
        const float lon = static_cast<float>(ws.lon_mrad[i]) * 0.001f;
        const float cos_lat = std::cos(lat);
        const float sin_lat = std::sin(lat);
        const float sx = cos_lat * std::cos(lon - sub_lon_jit);
        const float sy = sin_lat;
        const float sz = cos_lat * std::sin(lon - sub_lon_jit);

        const float w0 = fbm_noise_3d_l00_fb(sx, sy * 1.4f, sz, 2.8f, 3, seed32 + 19U);
        const float w1 = fbm_noise_3d_l00_fb(sx * 1.5f, sy * 2.2f, sz * 1.5f, 5.4f, 2, seed32 + 47U);

        // 有機的ワープ済み恒星直下角距離 (P01..P03共有)
        const float dot_star = std::clamp(sx * std::cos(sub_lat_jit) + sy * std::sin(sub_lat_jit) + 0.22f * w0 + 0.08f * w1, -1.0f, 1.0f);
        const float sub_w = std::acos(dot_star);
        ws.aux_metric_m[i] = static_cast<int32_t>(std::round(sub_w * 1000.0f));

        // 急激減圧融解スコア (118 超臨界界面 vs 122 減圧マグマ海)
        base_score[i] = 0.65f * w0 + 0.35f * w1 + 0.28f * std::cos(sub_w);

        // バウショック露出金属岩石核 [ID 119]
        const float c_sc = std::max(0.0f, 1.35f - sub_w) + 0.14f * std::max(0.0f, w1);
        core_score[i] = c_sc;
        if (sub_w < 1.30f && c_sc > 0.08f) core_elig[i] = 1U;
    }

    // 目標: 119 露出金属核 ~10.2% (spec 5-15%), 残りを 118 (~66%) / 122 (~34%) に初期分割
    const float th_core = l16_chthonian_detail::sparse_quantile_256(core_score, core_elig, 1.50f, 0.102f, 0.16f, total);
    const float th_base = l16_chthonian_detail::quantile_threshold_256(base_score, nullptr, total, -1.30f, 1.30f, 0.65f);

    // 露出金属核 [ID 119] 上の大小衝突クレーター群 (6個, 重複あり)
    constexpr int32_t kCoreCraterCnt = 6;
    float cc_lat[kCoreCraterCnt], cc_lon[kCoreCraterCnt], cc_r[kCoreCraterCnt];
    const float cc_radii[kCoreCraterCnt] = { 0.145f, 0.112f, 0.088f, 0.072f, 0.058f, 0.046f };
    for (int32_t k = 0; k < kCoreCraterCnt; ++k) {
        const uint32_t hk = static_cast<uint32_t>(k * 29 + 11);
        cc_lat[k] = sub_lat_jit + hash_signed_float_l00_fb(hk, seed32 ^ 0x9123U) * 0.42f;
        cc_lon[k] = sub_lon_jit + hash_signed_float_l00_fb(hk + 5U, seed32 ^ 0x7311U) * 0.48f;
        cc_r[k]   = cc_radii[k] * (0.88f + 0.24f * (0.5f + 0.5f * hash_signed_float_l00_fb(hk + 9U, seed32)));
    }

    for (size_t i = 0; i < total; ++i) {
        const float lat = static_cast<float>(ws.lat_mrad[i]) * 0.001f;
        const float lon = static_cast<float>(ws.lon_mrad[i]) * 0.001f;
        const float micro = fbm_noise_3d_l00_fb(ws.nx[i], ws.ny[i], ws.nz[i], 6.0f, 2, seed32 + 83U);

        if (core_elig[i] && core_score[i] > th_core) {
            const float ct = std::clamp((core_score[i] - th_core) / std::max(0.10f, 1.40f - th_core), 0.0f, 1.0f);

            // 冷却地殻亀裂・リフト谷ネットワーク (平滑・多スケール)
            const float rift_a = std::abs(fbm_noise_3d_l00_fb(ws.nx[i] * 1.4f, ws.ny[i] * 1.4f, ws.nz[i] * 1.4f, 6.2f, 3, seed32 + 131U));
            const float rift_b = std::abs(fbm_noise_3d_l00_fb(ws.nx[i] * 2.1f, ws.ny[i] * 2.1f, ws.nz[i] * 2.1f, 9.5f, 2, seed32 + 197U));
            const float fissure_main = std::max(0.0f, 1.0f - rift_a / 0.14f);
            const float fissure_sub  = std::max(0.0f, 1.0f - rift_b / 0.11f) * 0.65f;
            const float fissure_heat = std::clamp(std::max(fissure_main, fissure_sub), 0.0f, 1.0f);

            // 段丘状金属プレート起伏
            const float plate_n = fbm_noise_3d_l00_fb(ws.nx[i], ws.ny[i], ws.nz[i], 3.8f, 3, seed32 + 251U);
            const float terrace = std::floor((ct * 4.5f + plate_n * 0.65f)) * 165.0f;

            // 衝突クレーター造形 (外輪山リム + 凹み床)
            float crater_dz = 0.0f;
            float crater_feature = 0.5f; // 0.5=中立, >0.65=リム光沢, <0.35=クレーター床
            for (int32_t k = 0; k < kCoreCraterCnt; ++k) {
                float dlon = lon - cc_lon[k];
                if (dlon > 3.14159265f) dlon -= 6.28318530f;
                if (dlon < -3.14159265f) dlon += 6.28318530f;
                const float dlat = lat - cc_lat[k];
                const float rn = std::sqrt((dlon * 0.72f) * (dlon * 0.72f) + dlat * dlat) / cc_r[k] + 0.08f * plate_n;
                if (rn < 1.38f) {
                    if (rn < 0.85f) {
                        const float bowl = 1.0f - (rn / 0.85f) * (rn / 0.85f);
                        crater_dz -= bowl * (420.0f + cc_r[k] * 2600.0f);
                        crater_feature = std::min(crater_feature, 0.22f + 0.18f * (rn / 0.85f));
                    } else {
                        const float t_rim = 1.0f - std::abs(rn - 1.00f) / 0.38f;
                        const float rim = std::max(0.0f, t_rim) * std::max(0.0f, t_rim);
                        crater_dz += rim * (320.0f + cc_r[k] * 1700.0f);
                        crater_feature = std::max(crater_feature, 0.52f + 0.42f * rim);
                    }
                }
            }

            const float base_core_h = 1480.0f + ct * 1850.0f + terrace + plate_n * 380.0f - fissure_heat * 760.0f + crater_dz;
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(base_core_h)), 760, 4200));
            ws.biome_id[i]    = sheet.id_bow_shock_exposed_core;
            ws.volcanic_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(fissure_heat * 255.0f)), 0, 255));
            const float luster = std::clamp(crater_feature + 0.22f * ct + 0.20f * plate_n - 0.35f * fissure_heat, 0.0f, 1.0f);
            ws.moisture_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(luster * 255.0f)), 0, 255));
        } else if (base_score[i] >= th_base) {
            const float bt = std::clamp((base_score[i] - th_base) / std::max(0.12f, 1.25f - th_base), 0.0f, 1.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(-60.0f + bt * 340.0f + micro * 45.0f)), -140, 340));
            ws.biome_id[i]    = sheet.id_supercritical_interface;
        } else {
            const float mt = std::clamp((th_base - base_score[i]) / std::max(0.12f, th_base + 1.25f), 0.0f, 1.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(-460.0f - mt * 1300.0f + micro * 85.0f)), -1900, -400));
            ws.biome_id[i]    = sheet.id_decompression_magma_sea;
        }
    }

    l16_chthonian_detail::recompute_sphere_slope_permille(ws);
}

#endif // FB_S01_L16_P01_BOW_SHOCK_CORE_DECOMPRESSION_MAGMA_HPP
