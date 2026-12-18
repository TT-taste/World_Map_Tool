// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L08_P01_ANORTHOSITE_TERRA_MULTIRING_HPP
#define FB_S01_L08_P01_ANORTHOSITE_TERRA_MULTIRING_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 08 (不毛岩石・無大気衝突惑星・月/水星型): 第1幕 [L08-P01]
//   - 純粋球面論理格子中心への球面座標再計算
//   - 地殻厚二分性 (斜長岩質高地 テラ 56% [ID 58] / 玄武岩海低地基盤 44% [ID 57]) ＋ 0m緩傾斜スロープ
//   - 4箇所 巨大多重リング衝突盆地 (カロリス/オリエンターレ型: 同心円山脈リング & 溶融盆地底 [ID 59])
//   - 42個 決定論的重畳クレーター群 (ボウル・隆起リム・中央丘)
// =============================================================================

inline float smoothstep_l08_p01(float e0, float e1, float x) noexcept {
    if (e1 <= e0) {
        return (x >= e1) ? 1.0f : 0.0f;
    }
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float histogram_quantile_256_l08_p01(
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

inline void execute_mercurian_anorthosite_terra_multiring_s01_l08_p01_fb(
    const MercurianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    static constexpr float PI_VAL        = 3.14159265358979323846f;
    static constexpr int32_t NUM_BASINS  = 5;
    static constexpr int32_t NUM_CRATERS = 42;

    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x80801010ULL);
    const size_t   total  = ws.total_cells;
    const uint16_t iw_u16 = ws.width;
    const uint16_t ih_u16 = ws.height;
    (void)iw_u16;
    (void)ih_u16;

    // 1. 表側低地海・裏側斜長岩高地の非対称地殻骨格 (256分位による安定比率)
    float min_crust = 1.0e9f, max_crust = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float macro_f = fbm_noise_3d_l00_fb(x, y, z, 2.2f, 3, seed32 + 17U);
        const float meso_f  = fbm_noise_3d_l00_fb(y, z, x, 5.0f, 3, seed32 + 43U);
        // 表側 (+x) 寄り＋全球大域波動による海/高地分布
        const float raw_c = -0.34f * x + macro_f * 0.72f + meso_f * 0.28f;
        ws.bedrock_m[i] = raw_c;
        if (raw_c < min_crust) min_crust = raw_c;
        if (raw_c > max_crust) max_crust = raw_c;

        ws.volcanic_u8[i]    = 0U;
        ws.moisture_u8[i]    = 0U;
        ws.sublimation_u8[i] = 0U;
        ws.radiation_u8[i]   = 0U;
        ws.thermal_flux[i]   = 0.0f;
        ws.aux_metric_m[i]   = 0;
        ws.flow_accum[i]     = 0.0f;
        ws.downslope_index[i]= -1;
        ws.downslope_dir[i]  = 255U;
    }
    ws.hydrology_flow_threshold = 1.0e6f;
    ws.hydrology_base_level_m   = -6000;

    // 下位 41% を玄武岩低地海基盤、上位 59% を斜長岩高地基盤に設定
    const float crust_cut = histogram_quantile_256_l08_p01(ws.bedrock_m, total, min_crust, max_crust, 0.41f);

    // 2. 4個 巨大多重リング衝突盆地 (カロリス/オリエンターレ型)
    float bx[NUM_BASINS]{}, by[NUM_BASINS]{}, bz[NUM_BASINS]{}, br[NUM_BASINS]{};
    for (int32_t b = 0; b < NUM_BASINS; ++b) {
        float cx = 1.0f, cy = 0.0f, cz = 0.0f;
        for (int32_t attempt = 0; attempt < 24; ++attempt) {
            const float yv  = -0.62f + hash_unit_float_l00_fb(static_cast<uint32_t>(b * 89 + attempt * 17 + 5), seed32) * 1.24f;
            const float rxy = std::sqrt(std::max(0.0f, 1.0f - yv * yv));
            const float lon = -PI_VAL + static_cast<float>(b) * (2.0f * PI_VAL / static_cast<float>(NUM_BASINS))
                            + hash_signed_float_l00_fb(static_cast<uint32_t>(b * 53 + attempt * 11), seed32) * 0.42f;
            cx = rxy * std::cos(lon);
            cy = yv;
            cz = rxy * std::sin(lon);
            bool close = false;
            for (int32_t prev = 0; prev < b; ++prev) {
                if (angular_dist_unit_sphere_l00_fb(cx, cy, cz, bx[prev], by[prev], bz[prev]) < 0.64f) {
                    close = true;
                    break;
                }
            }
            if (!close) break;
        }
        bx[b] = cx; by[b] = cy; bz[b] = cz;
        br[b] = 0.30f + hash_unit_float_l00_fb(static_cast<uint32_t>(b * 71 + 19), seed32) * 0.08f;
    }

    // 3. 42個 重畳ノアキス・水星衝突クレーター群
    float crx[NUM_CRATERS]{}, cry[NUM_CRATERS]{}, crz[NUM_CRATERS]{};
    float crr[NUM_CRATERS]{}, crd[NUM_CRATERS]{};
    for (int32_t k = 0; k < NUM_CRATERS; ++k) {
        const float yv  = -0.84f + hash_unit_float_l00_fb(static_cast<uint32_t>(k * 31 + 7), seed32) * 1.68f;
        const float rxy = std::sqrt(std::max(0.0f, 1.0f - yv * yv));
        const float lon = -PI_VAL + hash_unit_float_l00_fb(static_cast<uint32_t>(k * 61 + 13), seed32) * (2.0f * PI_VAL);
        crx[k] = rxy * std::cos(lon);
        cry[k] = yv;
        crz[k] = rxy * std::sin(lon);
        const float su = hash_unit_float_l00_fb(static_cast<uint32_t>(k * 97 + 29), seed32);
        crr[k] = 0.036f + std::pow(su, 1.40f) * 0.074f;
        crd[k] = 420.0f + su * 780.0f;
    }

    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float d_c = ws.bedrock_m[i] - crust_cut;

        const float terra_f  = fbm_noise_3d_l00_fb(x, y, z, 3.6f, 3, seed32 + 19U);
        const float crater_f = fbm_noise_3d_l00_fb(x, y, z, 11.2f, 3, seed32 + 57U);
        const float fine_f   = fbm_noise_3d_l00_fb(y, z, x, 19.0f, 2, seed32 + 91U);

        // 0m 付近で急崖を起こさない滑らかな二分地殻スロープ (-2,100m 低地 .. +2,900m 高地)
        const float h_w = std::tanh(d_c * 2.8f); // +1=Terra, -1=Mare
        float elev = 180.0f + h_w * 2050.0f
                   + terra_f * (h_w > 0.0f ? 620.0f : 310.0f)
                   + crater_f * (h_w > 0.0f ? 320.0f : 140.0f)
                   + fine_f * 85.0f;

        uint8_t bid = (elev >= static_cast<float>(sheet.highlands_min_elev_m))
                          ? sheet.id_anorthositic_cratered_highlands // [ID 58]
                          : sheet.id_mare_basalt_regolith_plains;    // [ID 57]

        // 多重リング衝突盆地 (滑らかなボウル + 2〜3重リング尾根: 鉛直崖なし)
        float max_basin_depth = 0.0f;
        for (int32_t b = 0; b < NUM_BASINS; ++b) {
            const float ang = angular_dist_unit_sphere_l00_fb(x, y, z, bx[b], by[b], bz[b]) /
                              (1.0f + 0.18f * terra_f + 0.11f * crater_f);
            const float R   = br[b];
            if (ang < R * 1.24f) {
                const float u = ang / R;
                // 滑らかな大盆地掘削ボウル (-3,450m まで連続に沈降)
                const float bowl_w = 1.0f - smoothstep_l08_p01(0.45f, 0.99f, u);
                const float floor_z = -3450.0f + crater_f * 160.0f;
                // 同心円多重山脈リング (u=0.74 内環山, u=0.94 外環コルディレラ壁)
                const float ring1 = std::exp(-((u - 0.74f) * (u - 0.74f)) / (2.0f * 0.068f * 0.068f)) * 760.0f;
                const float ring2 = std::exp(-((u - 0.94f) * (u - 0.94f)) / (2.0f * 0.085f * 0.085f)) * 1120.0f;
                const float basin_elev = elev * (1.0f - bowl_w) + floor_z * bowl_w + ring1 + ring2;
                elev = basin_elev;

                if (u < 0.85f && bowl_w > 0.14f && (ring1 + ring2) < 680.0f) {
                    max_basin_depth = std::max(max_basin_depth, bowl_w);
                    ws.aux_metric_m[i] = b + 1;
                }
            }
        }

        // 重畳クレーター群 + Ejecta/リム指標 (sublimation_u8: 15..125)
        float cr_rim = 0.0f;
        for (int32_t k = 0; k < NUM_CRATERS; ++k) {
            const float c_ang = angular_dist_unit_sphere_l00_fb(x, y, z, crx[k], cry[k], crz[k]);
            if (c_ang > crr[k] * 1.55f) continue;
            const float uc = c_ang / std::max(0.012f, crr[k] * (1.0f + 0.12f * crater_f));
            if (uc < 1.0f) {
                const float bw = std::cos(uc * 1.5707963f);
                elev -= bw * bw * crd[k];
                if (crr[k] > 0.074f && uc < 0.25f) {
                    const float cp = 1.0f - (uc / 0.25f);
                    elev += cp * cp * 360.0f;
                }
            }
            const float rw = std::exp(-((uc - 1.0f) * (uc - 1.0f)) / (2.0f * 0.16f * 0.16f));
            elev += rw * (crd[k] * 0.54f);
            cr_rim = std::max(cr_rim, rw);
        }

        const int32_t z_clamped = std::clamp<int32_t>(static_cast<int32_t>(std::round(elev)), -5800, 6800);
        ws.elevation_m[i] = static_cast<int16_t>(z_clamped);
        ws.biome_id[i]    = (max_basin_depth > 0.15f && z_clamped <= sheet.basin_floor_max_elev_m)
                              ? sheet.id_multi_ring_basin_floor // [ID 59]
                              : bid;
        ws.thermal_flux[i] = max_basin_depth;
        ws.sublimation_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
            static_cast<int32_t>(std::round(32.0f + 42.0f * (0.5f + 0.5f * crater_f) + cr_rim * 50.0f)), 15, 125
        ));
    }

    compute_planetary_slope_permille_l00_fb(ws);
}

#endif // FB_S01_L08_P01_ANORTHOSITE_TERRA_MULTIRING_HPP
