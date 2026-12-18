// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L08_P02_BASALT_MARE_CONTRACTION_RUPES_HPP
#define FB_S01_L08_P02_BASALT_MARE_CONTRACTION_RUPES_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"
#include "(FB_S01_L08_P01)_anorthosite_terra_multiring.hpp"

// =============================================================================
// 天体クラス 08 (不毛岩石・無大気衝突惑星・月/水星型): 第2幕 [L08-P02]
//   - 表側低地盆地への玄武岩マグマ溢流・リンクルリッジ（Dorsa）形成 ＋ 多重リング盆地底 [ID 59] 分位調整 (6.4%)
//   - 5本 有限曲線球面大円弧 冷却収縮スラスト断崖（Lobate Scarp / Rupes）[ID 61] (全球約2.4..3.3%, 閉鎖線なし)
// =============================================================================

inline void execute_mercurian_basalt_mare_contraction_rupes_s01_l08_p02_fb(
    const MercurianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    static constexpr float PI_VAL       = 3.14159265358979323846f;
    static constexpr int32_t NUM_SCARPS = 5;

    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x80802020ULL);
    const size_t   total  = ws.total_cells;

    // -------------------------------------------------------------------------
    // 1. 表側低地への玄武岩洪水溢流（Mare [ID 57]）と 多重リング溶融盆地底 [ID 59] (約 6.5%)
    // -------------------------------------------------------------------------
    size_t basin_cnt = 0U;
    float  b_min = 1.0e9f, b_max = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        if (ws.biome_id[i] == sheet.id_multi_ring_basin_floor ||
            (ws.aux_metric_m[i] > 0 && ws.elevation_m[i] <= sheet.basin_floor_max_elev_m)) {
            const float x = ws.nx[i];
            // 裏側 (-x) かつ最深部の盆地ほどインパクトメルト原盤として保存されやすい
            const float score = ws.thermal_flux[i] * 1.2f + (0.4f - 0.8f * x) - static_cast<float>(ws.elevation_m[i]) * 0.00025f;
            ws.bedrock_m[i] = score;
            if (score < b_min) b_min = score;
            if (score > b_max) b_max = score;
            ++basin_cnt;
        } else {
            ws.bedrock_m[i] = -1.0e9f;
        }
    }

    float basin_cut = b_min;
    if (basin_cnt > 0U) {
        const float span = std::max(1.0e-5f, b_max - b_min);
        uint32_t hist[256]{};
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > -1.0e8f) {
                const float u = std::clamp((ws.bedrock_m[i] - b_min) / span, 0.0f, 1.0f);
                const uint32_t b = std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f));
                ++hist[b];
            }
        }
        const uint64_t target_basin = std::min<uint64_t>(basin_cnt, static_cast<uint64_t>(0.066f * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t b_bin = 0U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= target_basin) {
                b_bin = static_cast<uint32_t>(b);
                break;
            }
        }
        basin_cut = b_min + (static_cast<float>(b_bin) / 256.0f) * span;
    }

    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        if (ws.bedrock_m[i] >= basin_cut) {
            ws.biome_id[i] = sheet.id_multi_ring_basin_floor; // [ID 59]
        } else if (ws.aux_metric_m[i] > 0 && ws.elevation_m[i] <= -700) {
            // 表側玄武岩海で満たされた巨大盆地底: リンクルリッジ付き玄武岩海 [ID 57]
            const float dorsa = 1.0f - std::sqrt(std::pow(fbm_noise_3d_l00_fb(x, y, z, 11.5f, 2, seed32 + 29U), 2.0f) + 0.01f);
            const float mare_z = -1250.0f + dorsa * 110.0f + fbm_noise_3d_l00_fb(y, z, x, 6.2f, 2, seed32 + 53U) * 140.0f;
            ws.elevation_m[i] = static_cast<int16_t>(std::round(mare_z));
            ws.biome_id[i]    = sheet.id_mare_basalt_regolith_plains; // [ID 57]
        } else if (ws.biome_id[i] == sheet.id_mare_basalt_regolith_plains) {
            // 一般海面のリンクルリッジ (Dorsa)
            const float dorsa = smoothstep_l08_p01(0.65f, 0.96f, 1.0f - std::abs(fbm_noise_3d_l00_fb(x, y, z, 10.5f, 2, seed32 + 73U)));
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(ws.elevation_m[i] + static_cast<int32_t>(std::round(dorsa * 95.0f)), -5800, 6800));
        }
    }

    // -------------------------------------------------------------------------
    // 2. 5本 有限円弧 冷却収縮スラスト断崖（Lobate Scarp / Rupes）[ID 61] (全球約 2.4..3.2%)
    // -------------------------------------------------------------------------
    float sx0[NUM_SCARPS]{}, sy0[NUM_SCARPS]{}, sz0[NUM_SCARPS]{};
    float sx1[NUM_SCARPS]{}, sy1[NUM_SCARPS]{}, sz1[NUM_SCARPS]{};
    float snx[NUM_SCARPS]{}, sny[NUM_SCARPS]{}, snz[NUM_SCARPS]{};
    float shw[NUM_SCARPS]{};

    for (int32_t k = 0; k < NUM_SCARPS; ++k) {
        const float lat_a = -0.58f + (static_cast<float>(k) + 0.5f) * (1.16f / static_cast<float>(NUM_SCARPS))
                          + hash_signed_float_l00_fb(static_cast<uint32_t>(k * 29 + 11), seed32) * 0.14f;
        const float lon_a = -PI_VAL + static_cast<float>(k) * (2.0f * PI_VAL / static_cast<float>(NUM_SCARPS))
                          + hash_signed_float_l00_fb(static_cast<uint32_t>(k * 43 + 17), seed32) * 0.35f;
        const float len_r = 0.68f + hash_unit_float_l00_fb(static_cast<uint32_t>(k * 61 + 23), seed32) * 0.24f;
        const float az    = 0.65f + hash_signed_float_l00_fb(static_cast<uint32_t>(k * 79 + 31), seed32) * 1.15f;

        sx0[k] = std::cos(lat_a) * std::cos(lon_a);
        sy0[k] = std::sin(lat_a);
        sz0[k] = std::cos(lat_a) * std::sin(lon_a);

        const float lat_b = std::clamp(lat_a + len_r * std::sin(az), -1.08f, 1.08f);
        const float lon_b = lon_a + len_r * std::cos(az);
        sx1[k] = std::cos(lat_b) * std::cos(lon_b);
        sy1[k] = std::sin(lat_b);
        sz1[k] = std::cos(lat_b) * std::sin(lon_b);

        float cxp = sy0[k] * sz1[k] - sz0[k] * sy1[k];
        float cyp = sz0[k] * sx1[k] - sx0[k] * sz1[k];
        float czp = sx0[k] * sy1[k] - sy0[k] * sx1[k];
        const float clen = std::max(1.0e-5f, std::sqrt(cxp * cxp + cyp * cyp + czp * czp));
        snx[k] = cxp / clen; sny[k] = cyp / clen; snz[k] = czp / clen;
        shw[k] = 0.088f + 0.024f * hash_unit_float_l00_fb(static_cast<uint32_t>(k * 97 + 41), seed32);
    }

    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float warp_w = fbm_noise_3d_l00_fb(x, y, z, 7.2f, 3, seed32 + 131U);

        float best_scarp_cov = 0.0f;
        float net_shift_m    = 0.0f;

        for (int32_t k = 0; k < NUM_SCARPS; ++k) {
            const float ux = sx1[k] - sx0[k], uy = sy1[k] - sy0[k], uz = sz1[k] - sz0[k];
            const float u2 = std::max(1.0e-5f, ux * ux + uy * uy + uz * uz);
            const float proj = std::clamp(((x - sx0[k]) * ux + (y - sy0[k]) * uy + (z - sz0[k]) * uz) / u2, 0.0f, 1.0f);
            float cx = sx0[k] + proj * ux;
            float cy = sy0[k] + proj * uy;
            float cz = sz0[k] + proj * uz;
            const float slen = std::max(1.0e-5f, std::sqrt(cx * cx + cy * cy + cz * cz));
            cx /= slen; cy /= slen; cz /= slen;

            // 蛇行湾曲 ＋ 両端テーパー (絆創膏状の等幅帯を廃止)
            const float arc = 0.068f * std::sin(proj * PI_VAL)
                            + 0.028f * std::sin(proj * 2.0f * PI_VAL + static_cast<float>(k))
                            + 0.028f * warp_w;
            cx += snx[k] * arc; cy += sny[k] * arc; cz += snz[k] * arc;
            const float blen = std::max(1.0e-5f, std::sqrt(cx * cx + cy * cy + cz * cz));
            cx /= blen; cy /= blen; cz /= blen;

            const float dist = angular_dist_unit_sphere_l00_fb(x, y, z, cx, cy, cz);
            const float tip  = std::pow(std::max(0.0f, std::sin(proj * PI_VAL)), 1.15f);
            const float w_s  = shw[k] * (0.08f + 1.05f * tip) * (0.82f + 0.32f * warp_w);
            if (dist < w_s * 1.9f && tip > 0.01f) {
                const float side = ((x - cx) * snx[k] + (y - cy) * sny[k] + (z - cz) * snz[k] >= 0.0f) ? +1.0f : -1.0f;
                const float ramp = (side > 0.0f)
                    ? (1.0f - smoothstep_l08_p01(0.0f, w_s * 1.7f, dist)) * 880.0f
                    : -(1.0f - smoothstep_l08_p01(0.0f, w_s * 0.9f, dist)) * 180.0f;
                net_shift_m += tip * ramp;

                const float w_cov = (side > 0.0f) ? (w_s * 1.38f) : (w_s * 0.58f);
                const float cov = (1.0f - smoothstep_l08_p01(0.0f, std::max(0.004f, w_cov), dist)) * tip;
                if (cov > best_scarp_cov) best_scarp_cov = cov;
            }
        }

        if (std::abs(net_shift_m) > 1.0f) {
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(
                ws.elevation_m[i] + static_cast<int32_t>(std::round(net_shift_m)), -5800, 6800
            ));
        }
        if (best_scarp_cov > 0.10f && ws.biome_id[i] != sheet.id_multi_ring_basin_floor) {
            ws.biome_id[i] = sheet.id_lobate_thrust_scarp; // [ID 61]
        }
    }

    compute_planetary_slope_permille_l00_fb(ws);
}

#endif // FB_S01_L08_P02_BASALT_MARE_CONTRACTION_RUPES_HPP
