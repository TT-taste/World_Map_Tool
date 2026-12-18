// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L00_P02_HISTORY_EPOCH_OVERRIDE_HPP
#define FB_S01_L00_P02_HISTORY_EPOCH_OVERRIDE_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// L00-P02: 歴史イベント 3時代地質オーバーライド ＆ 特異放電・放射線帯適用 (純粋計算)
// 責務:
//   - is_pristine_boring == 1 の場合は歴史上書きをゼロコストスキップ
//   - flag_enable_exotic_singularity != 0 の場合のみ、注入された ExoticRuleSheetST
//     に基づき radiation_dose / radiation_u8 / Bit 7 (0x80) / ID 126 を確定する
// =============================================================================

// 歴史イベントによる標高・温度変動後のバイオーム整合再判定 (海面・高山・極氷跨ぎ補正)
inline void reconcile_history_biomes_l00_p02_fb(
    const CelestialSimConfigST& cfg,
    CelestialPhysicalFieldViewST& field
) noexcept {
    const size_t total = static_cast<size_t>(field.total_cells);
    const int16_t base_z = field.hydrology_base_level_m;
    const uint8_t cls = cfg.celestial_type;

    for (size_t i = 0; i < total; ++i) {
        const uint8_t rad_mask = field.biome_id[i] & BIOME_FLARE_RADIATION_MASK;
        uint8_t b = static_cast<uint8_t>(field.biome_id[i] & static_cast<uint8_t>(~BIOME_FLARE_RADIATION_MASK));
        if (b == 126U) {
            continue;
        }
        const int16_t z = field.elevation_m[i];
        if (cls == 1U) {
            if (z <= base_z) {
                if (b >= 5U && b <= 12U) {
                    if (z >= -45 && field.temperature_u8[i] <= 46U) {
                        b = 13U;
                    } else if (z >= -50) {
                        b = 3U;
                    } else if (z >= -200) {
                        b = 2U;
                    } else {
                        b = 1U;
                    }
                }
            } else {
                if (b <= 4U || b == 13U) {
                    if (field.temperature_u8[i] <= 48U) {
                        b = 12U;
                    } else if (z >= 2200) {
                        b = 11U;
                    } else if (field.moisture_u8[i] <= 70U && field.temperature_u8[i] >= 165U) {
                        b = 10U;
                    } else if (field.moisture_u8[i] >= 165U && field.temperature_u8[i] >= 155U) {
                        b = 7U;
                    } else if (field.moisture_u8[i] >= 120U) {
                        b = 8U;
                    } else {
                        b = 9U;
                    }
                } else if (b != 12U && z >= 2400) {
                    b = 11U;
                }
            }
        } else if (cls == 2U) {
            if (z > base_z && b < 20U) {
                b = 20U;
            } else if (z <= base_z && b == 20U) {
                b = 17U;
            }
        }
        field.biome_id[i] = static_cast<uint8_t>(b | rad_mask);
    }
}

inline void apply_history_epoch_override_s01_l00_p02_fb(
    const CelestialSimConfigST& cfg,
    const CelestialHistoryPlanST& plan,
    const ExoticRuleSheetST& exotic,
    CelestialPhysicalFieldViewST& field
) noexcept {
    const size_t total = static_cast<size_t>(field.total_cells);

    // 1. 歴史イベント介入 (10%の天体または極端軌道のみ発動、90%は即スキップ)
    if (plan.is_pristine_boring == 0U && plan.active_epoch_count > 0U) {
        const uint32_t hseed = plan.effective_seed32;
        for (uint8_t e = 0; e < plan.active_epoch_count && e < 3U; ++e) {
            const HistoryEpochPlanST& ep = plan.epochs[e];
            const float weight = static_cast<float>(ep.intensity_permille) * 0.001f;
            const float tpw_rad = std::clamp(
                static_cast<float>(ep.param_offset_a) * 0.0012f * weight,
                -0.48f, 0.48f
            );
            const float cos_tpw = std::cos(tpw_rad);
            const float sin_tpw = std::sin(tpw_rad);

            for (size_t i = 0; i < total; ++i) {
                const float nval = fbm_noise_3d_l00_fb(
                    field.nx[i], field.ny[i], field.nz[i],
                    3.5f + static_cast<float>(e), 2, hseed + static_cast<uint32_t>(e) * 77U
                );
                if (ep.epoch_event_type == 1U) {
                    if (nval > 0.42f && cfg.celestial_type <= 12U) {
                        const int32_t dz = static_cast<int32_t>(static_cast<float>(ep.param_offset_a) * weight);
                        field.elevation_m[i] = static_cast<int16_t>(
                            std::clamp<int32_t>(field.elevation_m[i] + dz, -32000, 32000)
                        );
                    }
                } else if (ep.epoch_event_type == 2U) {
                    if (std::abs(field.lat_mrad[i]) > 650 && field.elevation_m[i] > 0) {
                        field.elevation_m[i] = static_cast<int16_t>(static_cast<float>(field.elevation_m[i]) * 0.88f);
                    }
                } else if (ep.epoch_event_type == 3U) {
                    if (nval < -0.25f && field.elevation_m[i] < 400 && field.elevation_m[i] > -800) {
                        field.elevation_m[i] = static_cast<int16_t>((field.elevation_m[i] + ep.param_offset_b) / 2);
                    }
                } else if (ep.epoch_event_type == 4U) {
                    if (field.elevation_m[i] < 0 && field.elevation_m[i] > ep.param_offset_a) {
                        field.elevation_m[i] = static_cast<int16_t>(field.elevation_m[i] / 2);
                    }
                } else if (ep.epoch_event_type == 5U) {
                    // TPW (True Polar Wander): 回転膨隆再配分と極域温度帯変位
                    const float new_ny = field.ny[i] * cos_tpw - field.nz[i] * sin_tpw;
                    const float old_eq = 1.0f - field.ny[i] * field.ny[i];
                    const float new_eq = 1.0f - new_ny * new_ny;
                    const float bulge_shift = (new_eq - old_eq);
                    if (cfg.celestial_type <= 12U) {
                        const int32_t dz = static_cast<int32_t>(std::lround(bulge_shift * 340.0f * weight));
                        field.elevation_m[i] = static_cast<int16_t>(
                            std::clamp<int32_t>(field.elevation_m[i] + dz, -32000, 32000)
                        );
                    }
                    const float dtemp_k = bulge_shift * 14.0f * weight;
                    field.temp_k[i] = std::max(15.0f, field.temp_k[i] + dtemp_k);
                    const int32_t t_new = static_cast<int32_t>(field.temperature_u8[i])
                                        + static_cast<int32_t>(std::lround(bulge_shift * 18.0f * weight));
                    field.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(t_new, 0, 255));
                } else if (ep.epoch_event_type == 6U) {
                    // 軌道共鳴潮汐加熱: 潮汐応力・地殻隆起沈降・熱フラックス・火山活性変調
                    const float tidal_harm = 0.5f + 0.5f * std::cos(
                        2.0f * static_cast<float>(field.lon_mrad[i]) * 0.001f + nval * 1.4f
                    );
                    const uint32_t dstress = static_cast<uint32_t>(std::max<int32_t>(
                        8,
                        static_cast<int32_t>(std::lround((18.0f + 55.0f * tidal_harm) * weight))
                    ));
                    field.tidal_stress_kpa[i] = static_cast<uint16_t>(
                        std::min<uint32_t>(65535U, static_cast<uint32_t>(field.tidal_stress_kpa[i]) + dstress)
                    );
                    if (cfg.celestial_type <= 12U) {
                        const int32_t dz = static_cast<int32_t>(std::lround(
                            (tidal_harm - 0.35f) * static_cast<float>(std::abs(ep.param_offset_b) + 180) * 0.65f * weight * (0.6f + 0.4f * nval)
                        ));
                        field.elevation_m[i] = static_cast<int16_t>(
                            std::clamp<int32_t>(field.elevation_m[i] + dz, -32000, 32000)
                        );
                        field.thermal_flux[i] += 0.35f * tidal_harm * weight;
                        const int32_t v_new = static_cast<int32_t>(field.volcanic_u8[i])
                                            + static_cast<int32_t>(std::lround(18.0f * tidal_harm * weight));
                        field.volcanic_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(v_new, 0, 255));
                    }
                    field.temp_k[i] += 4.5f * tidal_harm * weight;
                    const int32_t t_new = static_cast<int32_t>(field.temperature_u8[i])
                                        + static_cast<int32_t>(std::lround(8.0f * tidal_harm * weight));
                    field.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(t_new, 0, 255));
                }
            }
        }
        compute_planetary_slope_permille_l00_fb(field);
        reconcile_history_biomes_l00_p02_fb(cfg, field);
    }

    // 2. 共通特異相 (星周放射線帯 Bit 7 + プラズマアーク放電峡谷 ID 126)
    if (cfg.flag_enable_exotic_singularity == 0U && exotic.discharge_active_enabled == 0U) {
        for (size_t i = 0; i < total; ++i) {
            field.radiation_dose[i] = 0.0f;
            field.radiation_u8[i]   = 0U;
            field.biome_id[i]      &= static_cast<uint8_t>(~BIOME_FLARE_RADIATION_MASK);
        }
        return;
    }

    // シード導出された傾斜磁気双極子軸によるバンアレン放射線帯・極冠カスプ被曝モデル
    float mx = 0.0f, my = 0.0f, mz = 0.0f;
    seed_to_unit_sphere_l00_fb(cfg.seed32 ^ 0x51A7F1A7U, 19U, 0.94f, mx, my, mz);

    for (size_t i = 0; i < total; ++i) {
        const float mag_sin_lat = std::abs(field.nx[i] * mx + field.ny[i] * my + field.nz[i] * mz);
        const float aurora_oval = std::exp(-((mag_sin_lat - 0.84f) * (mag_sin_lat - 0.84f)) / 0.018f);
        const float belt_noise  = 0.5f + 0.5f * fbm_noise_3d_l00_fb(field.nx[i], field.ny[i], field.nz[i], 6.5f, 3, cfg.seed32 + 711U);
        const float cusp_core   = std::clamp((mag_sin_lat - 0.72f) * 3.2f, 0.0f, 1.0f);

        const float dose = std::clamp(0.65f * aurora_oval + 0.45f * cusp_core * belt_noise + 0.25f * belt_noise, 0.0f, 1.5f);
        field.radiation_dose[i] = dose;
        const uint8_t rad_u8 = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(dose * 215.0f)), 0, 255));
        field.radiation_u8[i] = rad_u8;

        // 放射線フラックスが基準以上、または高勾配/深峡谷でアーク放電発生 -> ID 126
        if (rad_u8 >= exotic.discharge_min_flux &&
            (field.slope_permille[i] >= exotic.discharge_min_slope_pm || field.elevation_m[i] <= exotic.discharge_canyon_max_elev_m)) {
            field.biome_id[i] = exotic.id_arc_discharge_canyon;
        } else if (rad_u8 >= 150U) {
            // 磁気嵐・プラズマオーロラ被曝修飾 (Bit 7: 0x80)
            field.biome_id[i] |= BIOME_FLARE_RADIATION_MASK;
        }
    }
}

#endif // FB_S01_L00_P02_HISTORY_EPOCH_OVERRIDE_HPP
