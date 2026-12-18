// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L04_P02_POLAR_SEA_THOLIN_DUNES_HPP
#define FB_S01_L04_P02_POLAR_SEA_THOLIN_DUNES_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 04 (炭化水素流体惑星・タイタン型): 第2幕 [L04-P02]
//   極域ハドレー循環・液体炭化水素海 [ID 28]・蒸発プラヤ [ID 31]・赤道ソリン砂丘 [ID 32]
//   - ID 28 は湿潤極海＋中緯度内陸湖 (約 16..22%、生水深 -780m..0m 完全保持)
//   - ID 31 は L04-P01 が刻んだ 5 個の閉鎖プラヤ盆地 (約 1.8..3.8%) のみに限定し暴走を根絶
//   - メタン湿度は湿潤極およびザナドゥ風上高地斜面で高く、赤道ソリン砂漠は乾燥
// =============================================================================

inline void execute_titan_polar_sea_tholin_dunes_s01_l04_p02_fb(
    const TitanRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x40402020ULL);
    const size_t   total  = ws.total_cells;
    const float    wet_pole_sign = ((seed32 & 1U) == 0U) ? 1.0f : -1.0f;

    for (size_t i = 0; i < total; ++i) {
        const float   x       = ws.nx[i];
        const float   y       = ws.ny[i];
        const float   z_ax    = ws.nz[i];
        const float   abs_lat = std::abs(y);
        const int16_t z       = ws.elevation_m[i];

        // 温度 (90K〜94K の狭いレンジ + 標高減率を u8=28..98 で表現)
        const float temp_n = 86.0f - abs_lat * 26.0f - std::max(0.0f, static_cast<float>(z)) * 0.011f;
        ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(temp_n)), 24, 108));

        // 湿潤度: 湿潤極圏・中緯度雨季帯・ザナドゥ高地斜面で高く、赤道砂丘帯は乾燥
        const float pole_dir   = y * wet_pole_sign;
        const float rain_noise = fbm_noise_3d_l00_fb(x, y, z_ax, 3.6f, 3, seed32 + 73U);
        const float orog_moist = std::clamp(static_cast<float>(z) / 1450.0f, 0.0f, 1.0f) * 85.0f;
        const float wet_lat_m  = (pole_dir > -0.15f)
                                     ? std::clamp((pole_dir + 0.15f) * 145.0f, 0.0f, 165.0f)
                                     : std::clamp((-pole_dir - 0.50f) * 95.0f, 0.0f, 55.0f);
        const float m_val = 28.0f + wet_lat_m + orog_moist + rain_noise * 42.0f;
        ws.moisture_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(m_val)), 18, 250));

        // 1. 液体炭化水素海 [ID 28] (全負標高セルは生水深を維持したまま海として確定)
        if (z <= sheet.sea_level_elevation_m) {
            ws.biome_id[i] = sheet.id_liquid_hydrocarbon_sea;
            ws.sublimation_u8[i] = 0U;
            continue;
        }

        // 2. 水氷基盤岩高地 [ID 33] は保持 (サブカテゴリへ誤降格させない)
        if (ws.biome_id[i] == sheet.id_water_ice_bedrock_highlands) {
            ws.sublimation_u8[i] = 0U;
            continue;
        }

        // 3. 有機蒸発岩・乾季プラヤ [ID 31] (sublimation_u8 >= 128U、砂丘縁への連続ランプ 0..127 は保持)
        if (ws.sublimation_u8[i] >= 128U && z <= sheet.playa_max_elev_m + 35) {
            ws.biome_id[i] = sheet.id_organic_evaporite_playa;
            continue;
        }

        // 4. 赤道・中緯度ソリン有機物砂丘列 [ID 32]
        ws.biome_id[i] = sheet.id_tholin_erg_dune_field;
    }
}

#endif // FB_S01_L04_P02_POLAR_SEA_THOLIN_DUNES_HPP
