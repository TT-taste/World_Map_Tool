// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L09_P01_EXPOSED_CORE_VISCOUS_RELAXATION_HPP
#define FB_S01_L09_P01_EXPOSED_CORE_VISCOUS_RELAXATION_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 09 (超高密度・露出金属核惑星・スーパー・マーキュリー型): 第1幕 [L09-P01]
//   - 純粋球面論理格子中心への球面座標再計算
//   - Fe-Ni 純鉄クラトン基盤 [ID 64] / 重金属酸化物スラグ低地 [ID 65] の粘性緩和分離
//   - 5個 巨大金属多重リング盆地 [ID 67 候補] ＋ 14個 延性塑性変形クレーター環山 [ID 68 候補]
// =============================================================================

inline float smoothstep_l09_p01(float e0, float e1, float x) noexcept {
    if (e1 <= e0) {
        return (x >= e1) ? 1.0f : 0.0f;
    }
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float histogram_quantile_256_l09_p01(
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
        const uint32_t b = std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f));
        ++hist[b];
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

inline void execute_super_mercurian_exposed_core_viscous_relaxation_s01_l09_p01_fb(
    const SuperMercurianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    static constexpr float PI_VAL        = 3.14159265358979323846f;
    static constexpr float ASPECT_LON_LAT = 1.76367f; // 盤面比 1.134:1 上で等方円に近づける換算係数
    static constexpr int32_t NUM_ALL_CRATERS = 32;    // 巨大2 + 中5 + 小25 (べき乗則・重複破壊)

    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x90901010ULL);
    const size_t   total  = ws.total_cells;
    const uint16_t iw_u16 = ws.width;
    const uint16_t ih_u16 = ws.height;
    (void)iw_u16;
    (void)ih_u16;

    float min_crust = 1.0e9f, max_crust = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float broad  = fbm_noise_3d_l00_fb(x, y, z, 2.2f, 4, seed32 + 17U);
        const float med    = fbm_noise_3d_l00_fb(y, z, x, 5.1f, 3, seed32 + 53U);
        const float octah  = 1.0f - std::abs(fbm_noise_3d_l00_fb(z, x, y, 9.8f, 2, seed32 + 97U));
        const float craton = broad * 0.58f + med * 0.27f + (octah - 0.5f) * 0.15f;
        ws.bedrock_m[i]      = craton;
        if (craton < min_crust) min_crust = craton;
        if (craton > max_crust) max_crust = craton;

        ws.moisture_u8[i]     = 0U;
        ws.volcanic_u8[i]     = 0U;
        ws.sublimation_u8[i]  = 0U;
        ws.radiation_u8[i]    = 0U;
        ws.thermal_flux[i]    = 0.0f;
        ws.sediment_m[i]      = 0.0f;
        ws.radiation_dose[i]  = 0.0f;
        ws.aux_metric_m[i]    = 0;
        ws.flow_accum[i]      = 0.0f;
        ws.downslope_index[i] = -1;
        ws.downslope_dir[i]   = 255U;
    }
    ws.hydrology_flow_threshold = 1.0e6f;
    ws.hydrology_base_level_m   = -6000;

    // 下位 42% を重金属酸化物スラグ低地基盤、上位 58% を純鉄ニッケル結晶クラトンに設定
    const float crust_cut = histogram_quantile_256_l09_p01(ws.bedrock_m, total, min_crust, max_crust, 0.42f);

    // 1. 階層的衝突盆地・クレーター群 (0..1:超巨大盆地, 2..6:中規模盆地, 7..31:大小重複クレーター)
    float clat[NUM_ALL_CRATERS]{}, clon[NUM_ALL_CRATERS]{}, crad[NUM_ALL_CRATERS]{};
    float cellip[NUM_ALL_CRATERS]{}, ctilt[NUM_ALL_CRATERS]{};
    uint8_t is_basin[NUM_ALL_CRATERS]{};
    for (int32_t k = 0; k < NUM_ALL_CRATERS; ++k) {
        const uint32_t hk = static_cast<uint32_t>(k * 73 + 17);
        float lat_c = 0.0f, lon_c = 0.0f;
        const float max_lat = (k < 2) ? 0.82f : ((k < 7) ? 1.02f : 1.24f);
        for (int32_t att = 0; att < 18; ++att) {
            const uint32_t ha = hk + static_cast<uint32_t>(att * 29);
            lat_c = hash_signed_float_l00_fb(ha, seed32) * max_lat;
            lon_c = hash_signed_float_l00_fb(ha + 11U, seed32 ^ 0x4A13U) * PI_VAL;
            if (k < 2) {
                bool too_close = false;
                for (int32_t p = 0; p < k; ++p) {
                    float dlon = std::abs(lon_c - clon[p]);
                    if (dlon > PI_VAL) dlon = 2.0f * PI_VAL - dlon;
                    const float dlat = std::abs(lat_c - clat[p]);
                    if (std::sqrt((dlon / ASPECT_LON_LAT) * (dlon / ASPECT_LON_LAT) + dlat * dlat) < 0.42f) {
                        too_close = true;
                        break;
                    }
                }
                if (!too_close) break;
            } else {
                break; // 中・小クレーターは自由重複破壊を許可
            }
        }
        clat[k] = lat_c;
        clon[k] = lon_c;
        if (k == 0) {
            crad[k] = 0.34f + hash_unit_float_l00_fb(hk + 3U, seed32) * 0.08f;
            is_basin[k] = 1U;
        } else if (k == 1) {
            crad[k] = 0.23f + hash_unit_float_l00_fb(hk + 3U, seed32) * 0.06f;
            is_basin[k] = 1U;
        } else if (k < 7) {
            crad[k] = 0.115f + hash_unit_float_l00_fb(hk + 3U, seed32) * 0.075f;
            is_basin[k] = (k < 5) ? 1U : 0U;
        } else {
            const float u = hash_unit_float_l00_fb(hk + 3U, seed32);
            crad[k] = 0.032f + u * u * 0.068f;
            is_basin[k] = 0U;
        }
        cellip[k] = 0.88f + hash_unit_float_l00_fb(hk + 19U, seed32) * 0.24f;
        ctilt[k]  = hash_signed_float_l00_fb(hk + 23U, seed32) * 0.28f;
    }

    for (size_t i = 0; i < total; ++i) {
        const float lat = static_cast<float>(ws.lat_mrad[i]) * 0.001f;
        const float lon = static_cast<float>(ws.lon_mrad[i]) * 0.001f;
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
            const float diff = ws.bedrock_m[i] - crust_cut;
            const float widman_f = fbm_noise_3d_l00_fb(x, y, z, 11.2f, 2, seed32 + 131U);
            const float warp_f   = fbm_noise_3d_l00_fb(z, x, y, 6.4f, 2, seed32 + 179U);

            // 長波長粘性緩和 (Craton +350..+2100m vs Slag Lowland -1800..-150m, 連続 0m スロープ)
            const float norm_d = std::clamp(diff / std::max(0.08f, (max_crust - min_crust) * 0.42f), -1.0f, 1.0f);
            float elev = (norm_d >= 0.0f)
                       ? (90.0f + std::pow(norm_d, 0.78f) * 1680.0f + widman_f * 260.0f)
                       : (-80.0f - std::pow(-norm_d, 0.80f) * 1480.0f + widman_f * 150.0f);
            uint8_t bid = (elev >= 0.0f) ? sheet.id_metallic_crystalline_bedrock : sheet.id_heavy_metal_slag_plains;

            float best_melt_score    = 0.0f;
            float best_ductile_score = 0.0f;

            // 大→小の順に衝突痕を重ね、後発クレーターが古い外輪山を部分的に破壊・上書きする
            for (int32_t k = 0; k < NUM_ALL_CRATERS; ++k) {
                float dlon = lon - clon[k];
                if (dlon > PI_VAL) dlon -= 2.0f * PI_VAL;
                if (dlon < -PI_VAL) dlon += 2.0f * PI_VAL;
                const float dlat = lat - clat[k];
                // 盤面視覚比補正 + 高緯度過拡張抑止
                const float dx_vis = (dlon / ASPECT_LON_LAT) * cellip[k];
                const float dy_vis = dlat + dx_vis * ctilt[k];
                const float dist = std::sqrt(dx_vis * dx_vis + dy_vis * dy_vis) / (1.0f + 0.12f * warp_f);
                const float R = crad[k];

                if (is_basin[k] != 0U) {
                    if (dist < R * 1.28f) {
                        const float u = dist / R;
                        const float az = std::atan2(dy_vis, dx_vis) + warp_f * 0.30f;
                        const float petal = 0.62f + 0.38f * std::sin(az * 7.0f + static_cast<float>(k) * 1.4f);

                        const float bowl_w = 1.0f - smoothstep_l09_p01(0.46f, 0.98f, u);
                        const float floor_z = -2850.0f + widman_f * 100.0f - (R > 0.25f ? 220.0f : 0.0f);
                        const float ring1 = std::exp(-((u - 0.72f) * (u - 0.72f)) / (2.0f * 0.075f * 0.075f)) * (460.0f + R * 420.0f);
                        const float ring2 = std::exp(-((u - 0.94f) * (u - 0.94f)) / (2.0f * 0.092f * 0.092f)) * (820.0f + 360.0f * petal);
                        elev = elev * (1.0f - bowl_w) + floor_z * bowl_w + ring1 + ring2;

                        // 後発盆地による古いリムの重複破壊
                        if (u < 0.78f) {
                            best_ductile_score *= (1.0f - 0.75f * bowl_w);
                        }
                        if (u < 0.80f && bowl_w > 0.16f && (ring1 + ring2) < 620.0f) {
                            const float m_sc = bowl_w * (1.0f - smoothstep_l09_p01(0.56f, 0.80f, u));
                            if (m_sc > best_melt_score) {
                                best_melt_score = m_sc;
                                ws.aux_metric_m[i] = k + 1;
                            }
                        }
                        const float rim_sc = (ring2 / 1180.0f) * (0.75f + 0.25f * petal);
                        if (rim_sc > best_ductile_score && u >= 0.72f) {
                            best_ductile_score = rim_sc;
                        }
                    }
                } else {
                    if (dist < R * 1.42f) {
                        const float u = dist / R;
                        const float az = std::atan2(dy_vis, dx_vis) + warp_f * 0.34f;
                        const float petal = 0.58f + 0.42f * std::sin(az * 6.0f + static_cast<float>(k) * 1.9f);

                        const float bw = (u < 0.90f) ? (1.0f - smoothstep_l09_p01(0.18f, 0.90f, u)) : 0.0f;
                        const float rim_h = 460.0f + R * 2600.0f;
                        const float rim = std::exp(-((u - 0.95f) * (u - 0.95f)) / (2.0f * 0.15f * 0.15f)) * (rim_h + 220.0f * petal);
                        const float peak = (u < 0.22f) ? (1.0f - u / 0.22f) * (200.0f + R * 1200.0f) : 0.0f;
                        elev = elev * (1.0f - 0.58f * bw) - bw * (680.0f + R * 2400.0f) + rim + peak;

                        // 後発クレーターによる重複破壊: 古い盆地リムやメルト床を一部上書き
                        if (u < 0.75f) {
                            best_ductile_score *= (1.0f - 0.70f * bw);
                            best_melt_score *= (1.0f - 0.65f * bw);
                        }
                        const float d_sc = std::clamp((rim / 920.0f) * 1.05f, 0.0f, 1.25f);
                        if (d_sc > best_ductile_score) {
                            best_ductile_score = d_sc;
                        }
                    }
                }
            }

            int32_t z_clamped = std::clamp<int32_t>(static_cast<int32_t>(std::round(elev)), -4500, 5200);
            if (z_clamped == 0) z_clamped = (norm_d >= 0.0f) ? 1 : -1;

            ws.elevation_m[i] = static_cast<int16_t>(z_clamped);
            ws.thermal_flux[i] = best_melt_score;
            ws.sediment_m[i]   = best_ductile_score;

            if (best_melt_score > 0.20f && z_clamped <= sheet.melt_basin_max_elev_m) {
                ws.biome_id[i] = sheet.id_metallic_impact_melt_floor; // [ID 67]
            } else if (best_ductile_score > 0.38f && z_clamped > 250) {
                ws.biome_id[i] = sheet.id_ductile_rim_crater_complex; // [ID 68]
            } else {
                ws.biome_id[i] = (z_clamped > 0) ? sheet.id_metallic_crystalline_bedrock : sheet.id_heavy_metal_slag_plains;
                (void)bid;
            }
    }

    compute_planetary_slope_permille_l00_fb(ws);
}

#endif // FB_S01_L09_P01_EXPOSED_CORE_VISCOUS_RELAXATION_HPP
