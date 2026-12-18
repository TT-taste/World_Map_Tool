// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L09_P02_MEGA_RUPES_IMPACT_MELT_HPP
#define FB_S01_L09_P02_MEGA_RUPES_IMPACT_MELT_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"
#include "(FB_S01_L09_P01)_exposed_core_viscous_relaxation.hpp"

// =============================================================================
// 天体クラス 09 (超高密度・露出金属核惑星・スーパー・マーキュリー型): 第2幕 [L09-P02]
//   - 金属多重リング衝突盆地底 [ID 67] (256分位 約 6.4%, 3..10%)
//   - 延性塑性変形クレーター環山 [ID 68] (256分位 約 5.2%, 2..8%)
//   - 6本 有限曲線球面大円弧 金属衝上メガクリフ [ID 66] (256分位 約 4.5%, 2..7%)
// =============================================================================

inline void execute_super_mercurian_mega_rupes_impact_melt_s01_l09_p02_fb(
    const SuperMercurianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    static constexpr float PI_VAL       = 3.14159265358979323846f;
    static constexpr int32_t NUM_SCARPS = 13;

    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x90902020ULL);
    const size_t   total  = ws.total_cells;

    // -------------------------------------------------------------------------
    // 1. [ID 67] 金属多重リング衝突盆地底・インパクトメルト平原 (256分位 約 6.4%)
    // -------------------------------------------------------------------------
    size_t melt_cnt = 0U;
    float  m_min = 1.0e9f, m_max = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        if (ws.aux_metric_m[i] > 0 || ws.thermal_flux[i] > 0.12f) {
            const float sc = ws.thermal_flux[i] * 1.4f - static_cast<float>(ws.elevation_m[i]) * 0.00025f;
            ws.bedrock_m[i] = sc;
            if (sc < m_min) m_min = sc;
            if (sc > m_max) m_max = sc;
            ++melt_cnt;
        } else {
            ws.bedrock_m[i] = -1.0e9f;
        }
    }

    if (melt_cnt > 0U) {
        const float span = std::max(1.0e-5f, m_max - m_min);
        uint32_t hist[256]{};
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > -1.0e8f) {
                const float u = std::clamp((ws.bedrock_m[i] - m_min) / span, 0.0f, 1.0f);
                ++hist[std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f))];
            }
        }
        const float target_melt_frac = 0.058f;
        const uint64_t target_melt = std::min<uint64_t>(melt_cnt, static_cast<uint64_t>(target_melt_frac * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t m_bin = 0U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= target_melt) { m_bin = static_cast<uint32_t>(b); break; }
        }
        const float melt_cut = m_min + (static_cast<float>(m_bin) / 256.0f) * span;
        for (size_t i = 0; i < total; ++i) {
            const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
            if (ws.bedrock_m[i] >= melt_cut) {
                ws.biome_id[i] = sheet.id_metallic_impact_melt_floor; // [ID 67]
                const float ripple = fbm_noise_3d_l00_fb(x, y, z, 9.5f, 2, seed32 + 19U);
                ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(
                    static_cast<int32_t>(std::round(-2150.0f + ripple * 120.0f)), -3800, -900
                ));
            } else if (ws.aux_metric_m[i] > 0 && ws.elevation_m[i] <= -500) {
                // 外縁スラグ分離溜まり
                ws.biome_id[i] = sheet.id_heavy_metal_slag_plains; // [ID 65]
            }
        }
    }

    // -------------------------------------------------------------------------
    // 2. [ID 68] 延性塑性変形クレーター・めくれ上がり環山群 (256分位 約 5.2%)
    // -------------------------------------------------------------------------
    size_t rim_cnt = 0U;
    float  d_min = 1.0e9f, d_max = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        if (ws.biome_id[i] != sheet.id_metallic_impact_melt_floor && ws.sediment_m[i] > 0.14f) {
            const float sc = ws.sediment_m[i];
            ws.bedrock_m[i] = sc;
            if (sc < d_min) d_min = sc;
            if (sc > d_max) d_max = sc;
            ++rim_cnt;
        } else {
            ws.bedrock_m[i] = -1.0e9f;
        }
    }
    if (rim_cnt > 0U) {
        const float span = std::max(1.0e-5f, d_max - d_min);
        uint32_t hist[256]{};
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > -1.0e8f) {
                const float u = std::clamp((ws.bedrock_m[i] - d_min) / span, 0.0f, 1.0f);
                ++hist[std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f))];
            }
        }
        const uint64_t target_rim = std::min<uint64_t>(rim_cnt, static_cast<uint64_t>(0.052f * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t d_bin = 128U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= target_rim) { d_bin = static_cast<uint32_t>(b); break; }
        }
        const float d_cut = d_min + (static_cast<float>(d_bin) / 256.0f) * span;
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] >= d_cut) {
                ws.biome_id[i] = sheet.id_ductile_rim_crater_complex; // [ID 68]
                if (ws.elevation_m[i] < 450) {
                    ws.elevation_m[i] = static_cast<int16_t>(std::min<int32_t>(3200, ws.elevation_m[i] + 480));
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 3. [ID 66] 13本 長大かつ鋭い片側急崖 巨大スラスト断層 (256分位 約 3.4%, 2..7%)
    // -------------------------------------------------------------------------
    float sx0[NUM_SCARPS]{}, sy0[NUM_SCARPS]{}, sz0[NUM_SCARPS]{};
    float sx1[NUM_SCARPS]{}, sy1[NUM_SCARPS]{}, sz1[NUM_SCARPS]{};
    float snx[NUM_SCARPS]{}, sny[NUM_SCARPS]{}, snz[NUM_SCARPS]{};
    float shw[NUM_SCARPS]{}, sc_arc[NUM_SCARPS]{}, sc_wave[NUM_SCARPS]{};

    for (int32_t k = 0; k < NUM_SCARPS; ++k) {
        const uint32_t hk = static_cast<uint32_t>(k * 53 + 11);
        const float lat_a = hash_signed_float_l00_fb(hk, seed32) * 0.86f;
        const float lon_a = hash_signed_float_l00_fb(hk + 7U, seed32 ^ 0x3C21U) * PI_VAL;
        // 地形を大きく横切る長大なスラスト断層弧 (0.95..1.85 rad)
        const float len_r = 0.95f + hash_unit_float_l00_fb(hk + 17U, seed32) * 0.90f;
        const float az    = hash_signed_float_l00_fb(hk + 31U, seed32) * PI_VAL;

        sx0[k] = std::cos(lat_a) * std::cos(lon_a);
        sy0[k] = std::sin(lat_a);
        sz0[k] = std::cos(lat_a) * std::sin(lon_a);

        const float lat_b = std::clamp(lat_a + len_r * 0.65f * std::sin(az), -1.06f, 1.06f);
        const float lon_b = lon_a + len_r * std::cos(az);
        sx1[k] = std::cos(lat_b) * std::cos(lon_b);
        sy1[k] = std::sin(lat_b);
        sz1[k] = std::cos(lat_b) * std::sin(lon_b);

        const float cxp = sy0[k] * sz1[k] - sz0[k] * sy1[k];
        const float cyp = sz0[k] * sx1[k] - sx0[k] * sz1[k];
        const float czp = sx0[k] * sy1[k] - sy0[k] * sx1[k];
        const float clen = std::max(1.0e-5f, std::sqrt(cxp * cxp + cyp * cyp + czp * czp));
        snx[k] = cxp / clen; sny[k] = cyp / clen; snz[k] = czp / clen;
        // 鋭く長い急崖幅 (0.018..0.026 rad)
        shw[k]     = 0.018f + hash_unit_float_l00_fb(hk + 41U, seed32) * 0.008f;
        sc_arc[k]  = 0.095f * hash_signed_float_l00_fb(hk + 47U, seed32);
        sc_wave[k] = 0.038f * hash_signed_float_l00_fb(hk + 59U, seed32);
    }

    size_t scarp_cand = 0U;
    float  s_min = 1.0e9f, s_max = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float warp_w = fbm_noise_3d_l00_fb(x, y, z, 5.4f, 3, seed32 + 131U);

        float best_cov    = 0.0f;
        float net_shift_m = 0.0f;

        for (int32_t k = 0; k < NUM_SCARPS; ++k) {
            const float ux = sx1[k] - sx0[k], uy = sy1[k] - sy0[k], uz = sz1[k] - sz0[k];
            const float u2 = std::max(1.0e-5f, ux * ux + uy * uy + uz * uz);
            const float proj = std::clamp(((x - sx0[k]) * ux + (y - sy0[k]) * uy + (z - sz0[k]) * uz) / u2, 0.0f, 1.0f);
            float cx = sx0[k] + proj * ux;
            float cy = sy0[k] + proj * uy;
            float cz = sz0[k] + proj * uz;
            const float slen = std::max(1.0e-5f, std::sqrt(cx * cx + cy * cy + cz * cz));
            cx /= slen; cy /= slen; cz /= slen;

            const float arc = sc_arc[k] * std::sin(proj * PI_VAL) + sc_wave[k] * std::sin(proj * 2.0f * PI_VAL) + 0.036f * warp_w;
            cx += snx[k] * arc; cy += sny[k] * arc; cz += snz[k] * arc;
            const float blen = std::max(1.0e-5f, std::sqrt(cx * cx + cy * cy + cz * cz));
            cx /= blen; cy /= blen; cz /= blen;

            const float dist = angular_dist_unit_sphere_l00_fb(x, y, z, cx, cy, cz);
            // 両端へ鋭く先細りテーパー
            const float s_proj = std::clamp(std::sin(proj * PI_VAL), 0.0f, 1.0f);
            const float tip = std::pow(s_proj, 1.25f);
            const float w_s = shw[k] * (0.28f + 0.72f * tip);
            if (dist < w_s * 6.5f && tip > 0.02f) {
                // 片側急崖 (sd >= 0 上盤側: 鋭く立ち上がり背面がなだらかに傾く / sd < 0 下盤側: 軽く沈降)
                const float sd = (x - cx) * snx[k] + (y - cy) * sny[k] + (z - cz) * snz[k];
                if (sd >= -w_s * 0.5f) {
                    const float sd_pos = std::max(0.0f, sd + w_s * 0.5f);
                    const float rise = smoothstep_l09_p01(0.0f, w_s * 1.15f, sd_pos);
                    const float back = std::exp(-sd_pos / (w_s * 3.8f));
                    net_shift_m += tip * rise * back * 1280.0f;
                } else {
                    const float foot = std::exp(-(std::abs(sd) - w_s * 0.5f) / (w_s * 1.6f));
                    net_shift_m -= tip * foot * 240.0f;
                }

                // ID 66 露岩急崖面は片側急崖の鋭い立ち上がりエッジのみに限定
                const float cliff_dist = std::abs(sd - w_s * 0.62f);
                if (cliff_dist < w_s * 1.48f) {
                    const float cov = (1.0f - smoothstep_l09_p01(0.0f, w_s * 1.48f, cliff_dist)) * tip;
                    if (cov > best_cov) best_cov = cov;
                }
            }
        }

        if (std::abs(net_shift_m) > 1.0f && ws.biome_id[i] != sheet.id_metallic_impact_melt_floor) {
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(
                ws.elevation_m[i] + static_cast<int32_t>(std::round(net_shift_m)), -4500, 5600
            ));
        }

        if (best_cov > 0.06f &&
            ws.biome_id[i] != sheet.id_metallic_impact_melt_floor &&
            ws.biome_id[i] != sheet.id_ductile_rim_crater_complex) {
            ws.bedrock_m[i] = best_cov;
            if (best_cov < s_min) s_min = best_cov;
            if (best_cov > s_max) s_max = best_cov;
            ++scarp_cand;
        } else {
            ws.bedrock_m[i] = -1.0e9f;
        }
    }

    if (scarp_cand > 0U) {
        const float span = std::max(1.0e-5f, s_max - s_min);
        uint32_t hist[256]{};
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > 0.0f) {
                const float u = std::clamp((ws.bedrock_m[i] - s_min) / span, 0.0f, 1.0f);
                ++hist[std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f))];
            }
        }
        const uint64_t target_s = std::min<uint64_t>(scarp_cand, static_cast<uint64_t>(0.035f * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t s_bin = 128U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= target_s) { s_bin = static_cast<uint32_t>(b); break; }
        }
        const float s_cut = s_min + (static_cast<float>(s_bin) / 256.0f) * span;
        const float s_hi  = std::max(0.05f, s_max - s_cut);
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] >= s_cut) {
                ws.biome_id[i] = sheet.id_metallic_thrust_megacliffs; // [ID 66]
                const float sn = std::clamp((ws.bedrock_m[i] - s_cut) / s_hi, 0.0f, 1.0f);
                ws.volcanic_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
                    static_cast<int32_t>(std::round(138.0f + sn * 114.0f)), 138, 252
                ));
            } else if (ws.bedrock_m[i] > s_cut * 0.45f) {
                const float sh = std::clamp(ws.bedrock_m[i] / std::max(0.05f, s_cut), 0.0f, 1.0f);
                ws.volcanic_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
                    static_cast<int32_t>(std::round(40.0f + sh * 90.0f)), 40, 130
                ));
            }
        }
    }

    compute_planetary_slope_permille_l00_fb(ws);
}

#endif // FB_S01_L09_P02_MEGA_RUPES_IMPACT_MELT_HPP
