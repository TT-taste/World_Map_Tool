// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L01_P02_ATMOSPHERIC_CLIMATE_HPP
#define FB_S01_L01_P02_ATMOSPHERIC_CLIMATE_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 01 (温暖生命圏): 第2幕 [L01-P02] 3セル大気大循環・双方向連続移流・植生帯展開
// =============================================================================

inline float smoothstep_l01_p02(float edge0, float edge1, float x) noexcept {
    if (edge1 <= edge0) {
        return (x >= edge1) ? 1.0f : 0.0f;
    }
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline void execute_terran_atmospheric_climate_s01_l01_p02_fb(
    const TerranRuleSheetST& sheet,
    const CelestialSimConfigST& cfg,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x10102020ULL);
    const int32_t w = static_cast<int32_t>(ws.width);
    const int32_t h = static_cast<int32_t>(ws.height);
    const size_t total = static_cast<size_t>(ws.total_cells);

    const float insol_scale = std::pow(std::max(1.0f, cfg.stellar_insolation_w_m2) / 1361.0f, 0.25f);
    const float base_eq_k   = 270.0f * insol_scale + cfg.greenhouse_forcing_k; // 地球標準 ~303K
    const float tilt_ratio  = std::clamp(cfg.axial_tilt_deg / 23.44f, 0.35f, 2.2f);
    const float hadley_lat  = std::clamp(0.45f * (0.75f + 0.25f * tilt_ratio), 0.25f, 0.72f);

    // 1. ロスビー波型緯度蛇行 ＋ 標高減率 (-6.5 K/km) ＋ 3セル基礎湿潤度
    for (size_t i = 0; i < total; ++i) {
        const float abs_sin_lat = std::abs(ws.ny[i]);
        const float rossby_lat  = fbm_noise_3d_l00_fb(ws.nx[i], ws.ny[i], ws.nz[i], 2.0f, 3, seed32 + 41U) * 0.145f;
        const float eff_lat     = std::clamp(abs_sin_lat + rossby_lat, 0.0f, 1.0f);
        const float eff_cos     = std::sqrt(std::max(0.0f, 1.0f - eff_lat * eff_lat));

        const int16_t z         = ws.elevation_m[i];
        const float alt_km      = (z > 0) ? (static_cast<float>(z) * 0.001f) : 0.0f;

        const float temp_noise  = fbm_noise_3d_l00_fb(ws.nx[i], ws.ny[i], ws.nz[i], 1.7f, 3, seed32 + 11U) * 9.5f
                                + fbm_noise_3d_l00_fb(ws.nx[i], ws.ny[i], ws.nz[i], 4.5f, 2, seed32 + 17U) * 4.5f;
        const float polar_chill = smoothstep_l01_p02(0.935f, 0.992f, abs_sin_lat) * 14.0f;
        const float tk = (base_eq_k - 39.0f) + 39.0f * std::pow(eff_cos, 1.06f) - alt_km * 6.2f + temp_noise - polar_chill;
        ws.temp_k[i] = tk;

        const float t_raw = (tk - 260.0f) * 5.0f;
        ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(t_raw)), 0, 255));

        const float itcz_peak   = std::exp(-(eff_lat * eff_lat) / 0.056f) * 96.0f;
        const float sub_tropic  = -std::exp(-((eff_lat - hadley_lat) * (eff_lat - hadley_lat)) / 0.036f) * 66.0f;
        const float ferrel_peak = std::exp(-((eff_lat - 0.72f) * (eff_lat - 0.72f)) / 0.068f) * 64.0f;
        const float moist_noise = fbm_noise_3d_l00_fb(ws.nx[i], ws.ny[i], ws.nz[i], 3.2f, 3, seed32 + 29U) * 42.0f
                                + fbm_noise_3d_l00_fb(ws.nx[i], ws.ny[i], ws.nz[i], 7.2f, 2, seed32 + 37U) * 18.0f;

        float m_raw = 117.0f + itcz_peak + sub_tropic + ferrel_peak + moist_noise;
        if (z <= sheet.sea_level_elevation_m) {
            m_raw = std::max(m_raw, 192.0f);
        }
        ws.moisture_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(m_raw)), 0, 255));
    }

    // 2. 解像度正規化・双方向連続水蒸気移流 (貿易風 <-> 偏西風 の1行即反転を排除, ゼロヒープ)
    //    Pass 2a の結果を ws.humidity[idx] へ一時格納し、Pass 2b で連続重みブレンド
    const float step_scale = 90.0f / std::max(32.0f, static_cast<float>(w));
    const float land_decay = std::pow(0.925f, step_scale);
    const float evap_gain  = 22.0f * step_scale;
    const float land_sink  = 2.6f * step_scale;
    const int32_t warmup_steps = std::max(8, w / 4);

    for (int32_t r = 0; r < h; ++r) {
        // 2a: 東向き移流 (偏西風成分)
        float vapor_e = 140.0f;
        for (int32_t step = 0; step < warmup_steps + w; ++step) {
            const int32_t c = step % w;
            const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(w) + static_cast<size_t>(c);
            const int16_t z = ws.elevation_m[idx];

            float oro_rain = 0.0f;
            if (z <= sheet.sea_level_elevation_m) {
                const float evap_cap = 148.0f + static_cast<float>(ws.temperature_u8[idx]) * 0.42f;
                vapor_e = std::min(evap_cap, vapor_e + evap_gain);
            } else {
                const float barrier = std::max(0.0f, static_cast<float>(z) / 1600.0f);
                oro_rain = std::min(vapor_e * 0.22f, barrier * 24.0f) * step_scale;
                vapor_e = std::max(18.0f, vapor_e * land_decay - oro_rain * 0.72f - land_sink);
            }
            if (step >= warmup_steps) {
                ws.humidity[idx] = vapor_e + oro_rain * 1.15f;
            }
        }

        // 2b: 西向き移流 (貿易風・極東風成分) ＋ セル別 eff_lat 連続重みブレンド
        float vapor_w = 140.0f;
        for (int32_t step = 0; step < warmup_steps + w; ++step) {
            const int32_t c = ((w - 1) - (step % w) + w) % w;
            const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(w) + static_cast<size_t>(c);
            const int16_t z = ws.elevation_m[idx];

            float oro_rain = 0.0f;
            if (z <= sheet.sea_level_elevation_m) {
                const float evap_cap = 148.0f + static_cast<float>(ws.temperature_u8[idx]) * 0.42f;
                vapor_w = std::min(evap_cap, vapor_w + evap_gain);
            } else {
                const float barrier = std::max(0.0f, static_cast<float>(z) / 1600.0f);
                oro_rain = std::min(vapor_w * 0.22f, barrier * 24.0f) * step_scale;
                vapor_w = std::max(18.0f, vapor_w * land_decay - oro_rain * 0.72f - land_sink);
            }
            if (step >= warmup_steps && z > sheet.sea_level_elevation_m) {
                const float abs_sin_lat = std::abs(ws.ny[idx]);
                const float rossby_lat  = fbm_noise_3d_l00_fb(ws.nx[idx], ws.ny[idx], ws.nz[idx], 2.0f, 3, seed32 + 41U) * 0.145f;
                const float eff_lat     = std::clamp(abs_sin_lat + rossby_lat, 0.0f, 1.0f);
                const float w_west      = smoothstep_l01_p02(0.32f, 0.56f, eff_lat)
                                        * (1.0f - smoothstep_l01_p02(0.76f, 0.92f, eff_lat));

                const float adv_e = ws.humidity[idx];
                const float adv_w = vapor_w + oro_rain * 1.15f;
                const float adv_blend = adv_e * w_west + adv_w * (1.0f - w_west);

                const int32_t m_combined = static_cast<int32_t>(std::round(
                    static_cast<float>(ws.moisture_u8[idx]) * 0.52f + adv_blend * 0.48f
                ));
                ws.moisture_u8[idx] = static_cast<uint8_t>(std::clamp(m_combined, 0, 255));
            }
        }
    }

    // 3. 物理湿度正規化と空間ゆらぎ付きケッペン・ホールドリッジ分類
    for (size_t i = 0; i < total; ++i) {
        ws.humidity[i] = static_cast<float>(ws.moisture_u8[i]) / 255.0f;

        const int16_t z = ws.elevation_m[i];
        const float bio_dither = fbm_noise_3d_l00_fb(ws.nx[i], ws.ny[i], ws.nz[i], 3.5f, 3, seed32 + 83U) * 20.0f
                               + fbm_noise_3d_l00_fb(ws.nx[i], ws.ny[i], ws.nz[i], 8.2f, 2, seed32 + 89U) * 8.0f;
        const float t_eff = static_cast<float>(ws.temperature_u8[i]) + bio_dither * 0.72f;
        const float m_eff = static_cast<float>(ws.moisture_u8[i]) + bio_dither;

        if (z <= sheet.sea_level_elevation_m) {
            // 水面直下浅縁 (-45m..0m) のみ海氷を許可し、-4000m深海海底が白く凍結する破綻を防止
            if (z >= -45 && t_eff <= static_cast<float>(sheet.polar_sea_ice_temp_max)) {
                ws.biome_id[i] = sheet.id_polar_sea_ice; // [ID 13] 極地海氷
            }
            continue;
        }

        // 極地大陸氷床 [ID 12]
        if (t_eff <= static_cast<float>(sheet.polar_ice_sheet_temp_max)) {
            ws.biome_id[i] = sheet.id_polar_ice_sheet;
            continue;
        }

        // 造山帯高山 [ID 11] は保護
        if (ws.biome_id[i] == sheet.id_orogenic_alpine) {
            continue;
        }

        const float desert_m_max    = static_cast<float>(sheet.desert_moisture_max) + 18.0f;
        const float desert_t_min    = static_cast<float>(sheet.desert_temp_min) + 8.0f;
        const float rain_t_min      = static_cast<float>(sheet.rainforest_temp_min) - 10.0f;
        const float rain_m_min      = static_cast<float>(sheet.rainforest_moisture_min) - 18.0f;
        const float temp_m_min      = static_cast<float>(sheet.temperate_moisture_min) - 2.0f;
        const float temp_t_max      = static_cast<float>(sheet.rainforest_temp_min) + 18.0f;

        if (m_eff <= desert_m_max && t_eff >= desert_t_min) {
            ws.biome_id[i] = sheet.id_erg_dune_desert;     // [ID 10] 風食乾燥砂漠
        } else if (t_eff >= rain_t_min && m_eff >= rain_m_min) {
            ws.biome_id[i] = sheet.id_tropical_rainforest; // [ID 07] 熱帯雨林
        } else if (m_eff >= temp_m_min && t_eff < temp_t_max) {
            ws.biome_id[i] = sheet.id_temperate_forest;    // [ID 08] 温帯森林
        } else {
            ws.biome_id[i] = sheet.id_savanna_steppe;      // [ID 09] サバナ・温帯草原
        }
    }
}

#endif // FB_S01_L01_P02_ATMOSPHERIC_CLIMATE_HPP
