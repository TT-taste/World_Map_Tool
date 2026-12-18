// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L02_P01_ABYSSAL_ICE_VII_HPP
#define FB_S01_L02_P01_ABYSSAL_ICE_VII_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 02 (全球海洋惑星・ハイセアン圏):
//   第1幕 [L02-P01] 超深海静水圧場と高圧結晶氷底 (Ice VII) 露頭の形成
// 物理条件・判定順 (02_FB_全球海洋惑星.md):
//   1. ドメインワープ付き 3D 球面調和うねりによる滑らかな超深海海底盆地 (-2,200m 〜 -6,600m)
//   2. 超高圧水氷相転移域 (深海最深部 + Ice VII 浮力ダイアピル結晶脊) での滑らかな露頭形成
//   3. 基底生標高・bedrock・Ice VII 結晶強度 (sublimation_u8) 及び初期深海 ID [ID 14, 19] 確定
// =============================================================================

inline float smoothstep_l02_p01(float e0, float e1, float x) noexcept {
    const float span = std::max(1.0e-6f, e1 - e0);
    const float t = std::clamp((x - e0) / span, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline void execute_hycean_abyssal_ice_vii_s01_l02_p01_fb(
    const HyceanRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x20201010ULL);
    const size_t total = ws.total_cells;
    const float ice_vii_thresh = static_cast<float>(sheet.ice_vii_max_depth_m);

    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i];
        const float y = ws.ny[i];
        const float z = ws.nz[i];

        // 広域超深海盆地うねり + ドメインワープ (格子階段・量子化段差の完全排除)
        const float wx = fbm_noise_3d_l00_fb(x, y, z, 1.4f, 2, seed32 + 11U) * 0.24f;
        const float wy = fbm_noise_3d_l00_fb(x, y, z, 1.4f, 2, seed32 + 23U) * 0.24f;
        const float wz = fbm_noise_3d_l00_fb(x, y, z, 1.4f, 2, seed32 + 37U) * 0.24f;

        const float basin_macro    = fbm_noise_3d_l00_fb(x + wx, y + wy, z + wz, 1.85f, 4, seed32 + 53U);
        const float basin_mid      = fbm_noise_3d_l00_fb(x, y, z, 4.4f, 3, seed32 + 79U);
        const float fault_raw      = 1.0f - std::abs(fbm_noise_3d_l00_fb(x + wx * 0.5f, y + wy * 0.5f, z + wz * 0.5f, 5.2f, 3, seed32 + 139U));
        const float tectonic_ridge = std::pow(std::clamp(fault_raw, 0.0f, 1.0f), 2.2f) * 580.0f;

        const float cryst_r1   = 1.0f - std::abs(fbm_noise_3d_l00_fb(x + wx * 0.6f, y + wy * 0.6f, z + wz * 0.6f, 3.4f, 3, seed32 + 109U));
        const float cryst_r2   = 1.0f - std::abs(fbm_noise_3d_l00_fb(x - wy * 0.4f, y + wz * 0.4f, z + wx * 0.4f, 7.2f, 2, seed32 + 173U));
        const float cryst_comb = 0.64f * (cryst_r1 * cryst_r1) + 0.36f * (cryst_r2 * cryst_r2);

        // 基準超深海: -4,350m 中心 (急峻な構造断層崖・深淵海溝 〜 深海台地)
        float elev = -4350.0f + basin_macro * 2400.0f + basin_mid * 680.0f + tectonic_ridge;

        // 高圧結晶 Ice VII 段丘ファセット隆起: 最深海盆に多段テラス状の結晶露頭を刻む
        const float deep_weight  = 1.0f - smoothstep_l02_p01(-5250.0f, -3850.0f, elev);
        const float facet_u      = smoothstep_l02_p01(0.32f, 0.78f, cryst_comb);
        const float terrace_s    = 0.3333f * (
            smoothstep_l02_p01(0.24f, 0.34f, facet_u) +
            smoothstep_l02_p01(0.50f, 0.60f, facet_u) +
            smoothstep_l02_p01(0.75f, 0.85f, facet_u)
        );
        const float crystal_step = (0.58f * facet_u + 0.42f * terrace_s) * deep_weight;
        elev += crystal_step * 1050.0f;

        const int32_t z_int = std::clamp<int32_t>(static_cast<int32_t>(std::lround(elev)), -8600, -1400);
        ws.elevation_m[i]    = static_cast<int16_t>(z_int);
        ws.bedrock_m[i]      = static_cast<float>(z_int);
        ws.volcanic_u8[i]    = 0U;
        ws.sublimation_u8[i] = 0U;

        const bool is_deep_trench  = (elev <= ice_vii_thresh - 120.0f);
        const bool is_ice_vii_vein = (elev <= ice_vii_thresh + 720.0f && crystal_step >= 0.24f);
        if (is_deep_trench || is_ice_vii_vein) {
            ws.biome_id[i] = sheet.id_ice_vii_bedrock; // [ID 19] 高圧結晶熱氷底・Ice VII露頭
            const float c_norm = std::clamp(
                std::max((ice_vii_thresh + 240.0f - elev) / 1450.0f, crystal_step),
                0.15f,
                1.0f
            );
            ws.sublimation_u8[i] = static_cast<uint8_t>(std::lround(130.0f + c_norm * 120.0f));
        } else {
            ws.biome_id[i] = sheet.id_abyssal_void;    // [ID 14] 虚無超深海・ヴォイド深淵
        }
    }

    compute_planetary_slope_permille_l00_fb(ws);
}

#endif // FB_S01_L02_P01_ABYSSAL_ICE_VII_HPP
