// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L16_P03_SOLAR_SPUTTERING_NIGHTSIDE_MIRROR_HPP
#define FB_S01_L16_P03_SOLAR_SPUTTERING_NIGHTSIDE_MIRROR_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L16_P02)_flash_steam_coriolis_l2_nozzle.hpp"

// =============================================================================
// 天体クラス 16 (大気散逸・蒸発コア惑星・クトニア型): 第3幕 [L16-P03]
//   原子スパッタリング鏡面研磨平野 [ID 123]・夜側シャドウ重金属凝結クラスト [ID 125]・
//   基底相 {118/122} ゼロサム安定化とスパイク抑止 (球面論理近傍)
// =============================================================================

inline void execute_chthonian_solar_sputtering_nightside_mirror_s01_l16_p03_fb(
    const ChthonianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x16163030ULL);
    const size_t total = ws.total_cells;

    float*   plain_score = ws.scratch_f32_0;
    uint8_t* plain_elig  = ws.scratch_u8_0;
    float*   crust_score = ws.scratch_f32_1;
    uint8_t* crust_elig  = ws.scratch_u8_1;

    for (size_t i = 0; i < total; ++i) {
        plain_score[i] = 0.0f;
        plain_elig[i]  = 0U;
        crust_score[i] = 0.0f;
        crust_elig[i]  = 0U;
        const float sub_w = static_cast<float>(ws.aux_metric_m[i]) * 0.001f;
        const float w0 = fbm_noise_3d_l00_fb(ws.nx[i], ws.ny[i], ws.nz[i], 4.2f, 2, seed32 + 23U);
        const float w1 = fbm_noise_3d_l00_fb(ws.nx[i], ws.ny[i] * 1.5f, ws.nz[i], 6.4f, 2, seed32 + 67U);

        ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
            static_cast<int32_t>(std::round(235.0f * std::max(0.0f, std::cos(sub_w * 0.65f)) + 18.0f + w0 * 6.0f)), 16, 255));
        ws.sublimation_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
            static_cast<int32_t>(std::round(248.0f * std::max(0.0f, std::cos(sub_w * 0.92f)))), 0, 255));

        const bool is_base = (ws.biome_id[i] == sheet.id_supercritical_interface ||
                              ws.biome_id[i] == sheet.id_decompression_magma_sea);
        if (!is_base) continue;

        // 1. 昼側中距離・原子スパッタリング鏡面研磨平野 [ID 123]
        if (sub_w > 0.42f && sub_w < 1.70f) {
            const float ps = (1.0f - std::abs(sub_w - 1.06f) / 0.85f) * (0.72f + 0.28f * std::max(0.0f, w0));
            plain_score[i] = std::max(0.0f, ps);
            if (plain_score[i] > 0.12f) plain_elig[i] = 1U;
        }

        // 2. 夜側シャドウ帯・高融点重金属凝結クラスト [ID 125]
        if (sub_w >= 1.70f) {
            const float cs = std::clamp((sub_w - 1.65f) / 1.35f, 0.0f, 1.1f) * (0.72f + 0.28f * std::max(0.0f, w1));
            crust_score[i] = cs;
            if (cs > 0.12f) crust_elig[i] = 1U;
        }
    }

    // 目標: 123 鏡面研磨平野 ~13.5% (8-20%), 125 夜側重金属クラスト ~10.2% (5-15%)
    const float th_plain = l16_chthonian_detail::sparse_quantile_256(plain_score, plain_elig, 1.15f, 0.135f, 0.14f, total);
    const float th_crust = l16_chthonian_detail::sparse_quantile_256(crust_score, crust_elig, 1.25f, 0.102f, 0.14f, total);

    for (size_t i = 0; i < total; ++i) {
        if (plain_elig[i] && plain_score[i] > th_plain) {
            const float pt = std::clamp((plain_score[i] - th_plain) / std::max(0.10f, 1.05f - th_plain), 0.0f, 1.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(130.0f + pt * 490.0f)), 110, 660));
            ws.biome_id[i]    = sheet.id_sputtered_amorphous_plains;
            continue;
        }
        if (crust_elig[i] && crust_score[i] > th_crust) {
            const float ct = std::clamp((crust_score[i] - th_crust) / std::max(0.10f, 1.10f - th_crust), 0.0f, 1.0f);
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(640.0f + ct * 1650.0f)), 580, 2380));
            ws.biome_id[i]    = sheet.id_nightside_refractory_crust;
        }
    }

    // 3. 基底相 {118, 122} ゼロサム安定化 (全シードで 118 ~32.0% [25-40%], 122 ~16.5% [10-25%] を厳守)
    uint8_t* base_elig = ws.scratch_u8_2;
    float*   base_elev = ws.scratch_f32_2;
    uint32_t base_cnt  = 0U;
    for (size_t i = 0; i < total; ++i) {
        base_elig[i] = 0U;
        base_elev[i] = 0.0f;
        if (ws.biome_id[i] == sheet.id_supercritical_interface ||
            ws.biome_id[i] == sheet.id_decompression_magma_sea) {
            base_elig[i] = 1U;
            base_elev[i] = static_cast<float>(ws.elevation_m[i]);
            ++base_cnt;
        }
    }
    if (base_cnt > 0U) {
        const float frac_iface = std::clamp((0.320f * static_cast<float>(total)) / static_cast<float>(base_cnt), 0.45f, 0.80f);
        const float th_bi = l16_chthonian_detail::quantile_threshold_256(base_elev, base_elig, total, -2000.0f, 400.0f, frac_iface);
        for (size_t i = 0; i < total; ++i) {
            if (base_elig[i] == 0U) continue;
            if (base_elev[i] >= th_bi) {
                const float it = std::clamp((base_elev[i] - th_bi) / std::max(40.0f, 340.0f - th_bi), 0.0f, 1.0f);
                ws.biome_id[i]    = sheet.id_supercritical_interface;
                ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(-110.0f + it * 400.0f)), -140, 320));
            } else {
                const float mt = std::clamp((th_bi - base_elev[i]) / std::max(40.0f, th_bi + 1900.0f), 0.0f, 1.0f);
                ws.biome_id[i]    = sheet.id_decompression_magma_sea;
                ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(-460.0f - mt * 1320.0f)), -1880, -420));
            }
        }
    }

    // 4. スパイク・崖角抑止 (Spikes = 0, Coast Cliff < 2%)
    l16_chthonian_detail::clamp_sphere_spikes_and_cliffs(ws, 300, 8);
}

#endif // FB_S01_L16_P03_SOLAR_SPUTTERING_NIGHTSIDE_MIRROR_HPP
