// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L09_P03_CUSP_SPUTTERING_THERMAL_CHASM_HPP
#define FB_S01_L09_P03_CUSP_SPUTTERING_THERMAL_CHASM_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"
#include "(FB_S01_L09_P01)_exposed_core_viscous_relaxation.hpp"
#include "(FB_S01_L09_P02)_mega_rupes_impact_melt.hpp"

// =============================================================================
// 天体クラス 09 (超高密度・露出金属核惑星・スーパー・マーキュリー型): 第3幕 [L09-P03]
//   - 昼夜明暗遷移域の熱衝撃自己破砕テラス・地割れ回廊 [ID 70] (256分位 約 5.0%, 2..8%)
//   - 双極子磁場カスプ＆磁気異常帯への強磁性鉄粉トラップレゴリス原 [ID 69] (256分位 約 10.0%, 5..15%)
//   - ID 64 (36..41%, <=43%) / ID 65 (27..32%, <=33.5%) 双方向分位均衡 ＋ 6パス スパイク・0m崖抑止
// =============================================================================

inline void execute_super_mercurian_cusp_sputtering_thermal_chasm_s01_l09_p03_fb(
    const SuperMercurianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x90903030ULL);
    const size_t   total  = ws.total_cells;
    const int32_t  iw     = static_cast<int32_t>(ws.width);
    const int32_t  ih     = static_cast<int32_t>(ws.height);

    // -------------------------------------------------------------------------
    // 1. 昼夜熱疲労破砕テラス・熱亀裂回廊 [ID 70] (約 5.0%, ドメインワープ済明暗帯)
    // -------------------------------------------------------------------------
    size_t thm_cand = 0U;
    float  t_min = 1.0e9f, t_max = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float w_term  = fbm_noise_3d_l00_fb(x, y, z, 3.2f, 3, seed32 + 19U);
        const float chasm_f = 1.0f - std::abs(fbm_noise_3d_l00_fb(y, z, x, 7.6f, 2, seed32 + 67U));

        const float sub_rad = static_cast<float>(ws.substellar_mrad[i]) * 0.001f + w_term * 0.40f;
        const float temp_f  = 240.0f * std::max(0.0f, std::cos(sub_rad * 0.72f)) + 16.0f;
        ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(temp_f)), 10, 255));

        const float slope_n   = std::clamp(static_cast<float>(ws.slope_permille[i]) / 160.0f, 0.0f, 1.0f);
        const float polar_att = 1.0f - 0.65f * (y * y);
        const float term_band = std::exp(-((sub_rad - 1.48f) * (sub_rad - 1.48f)) / (2.0f * 0.30f * 0.30f)) * polar_att;
        const float t_score   = term_band * (0.48f + 0.52f * chasm_f) + slope_n * 0.24f + chasm_f * 0.22f;

        if (ws.biome_id[i] != sheet.id_metallic_thrust_megacliffs &&
            ws.biome_id[i] != sheet.id_metallic_impact_melt_floor &&
            ws.biome_id[i] != sheet.id_ductile_rim_crater_complex) {
            ws.bedrock_m[i] = t_score;
            if (t_score < t_min) t_min = t_score;
            if (t_score > t_max) t_max = t_score;
            ++thm_cand;
        } else {
            ws.bedrock_m[i] = -1.0e9f;
        }
    }

    if (thm_cand > 0U) {
        const float span = std::max(1.0e-5f, t_max - t_min);
        uint32_t hist[256]{};
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > -1.0e8f) {
                const float u = std::clamp((ws.bedrock_m[i] - t_min) / span, 0.0f, 1.0f);
                ++hist[std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f))];
            }
        }
        const uint64_t target_thm = std::min<uint64_t>(thm_cand, static_cast<uint64_t>(0.050f * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t t_bin = 128U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= target_thm) { t_bin = static_cast<uint32_t>(b); break; }
        }
        const float t_cut  = t_min + (static_cast<float>(t_bin) / 256.0f) * span;
        const float t_span = std::max(0.05f, t_max - t_cut);
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] >= t_cut) {
                ws.biome_id[i] = sheet.id_thermal_shock_shattered_terraces; // [ID 70]
                const float tn = std::clamp((ws.bedrock_m[i] - t_cut) / t_span, 0.0f, 1.0f);
                ws.radiation_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
                    static_cast<int32_t>(std::round(140.0f + tn * 112.0f)), 140, 252
                ));
            }
        }
    }

    // -------------------------------------------------------------------------
    // 2. 磁気トラップ微細鉄粉レゴリス原 [ID 69] (約 10.0%, 5..15%)
    // -------------------------------------------------------------------------
    size_t mag_cand = 0U;
    float  g_min = 1.0e9f, g_max = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float w_lat    = fbm_noise_3d_l00_fb(x, y, z, 3.6f, 2, seed32 + 43U);
        const float mag_anom = fbm_noise_3d_l00_fb(z, x, y, 5.8f, 3, seed32 + 89U);
        const float y_w      = std::clamp(y + w_lat * 0.38f, -1.0f, 1.0f);
        const float mag_flux = 90.0f + std::abs(y_w) * 70.0f + (0.5f + 0.5f * mag_anom) * 105.0f;
        ws.sublimation_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(mag_flux)), 0, 255));

        if (ws.biome_id[i] != sheet.id_metallic_thrust_megacliffs &&
            ws.biome_id[i] != sheet.id_metallic_impact_melt_floor &&
            ws.biome_id[i] != sheet.id_ductile_rim_crater_complex &&
            ws.biome_id[i] != sheet.id_thermal_shock_shattered_terraces) {
            // 低〜中標高緩斜面を優先して磁気吸着堆積させる
            const float low_w = 1.0f - smoothstep_l09_p01(-600.0f, 1200.0f, static_cast<float>(ws.elevation_m[i]));
            const float sc    = (mag_flux / 255.0f) * 0.68f + low_w * 0.32f;
            ws.bedrock_m[i] = sc;
            if (sc < g_min) g_min = sc;
            if (sc > g_max) g_max = sc;
            ++mag_cand;
        } else {
            ws.bedrock_m[i] = -1.0e9f;
        }
    }

    if (mag_cand > 0U) {
        const float span = std::max(1.0e-5f, g_max - g_min);
        uint32_t hist[256]{};
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > -1.0e8f) {
                const float u = std::clamp((ws.bedrock_m[i] - g_min) / span, 0.0f, 1.0f);
                ++hist[std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f))];
            }
        }
        const uint64_t target_mag = std::min<uint64_t>(mag_cand, static_cast<uint64_t>(0.100f * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t g_bin = 128U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= target_mag) { g_bin = static_cast<uint32_t>(b); break; }
        }
        const float g_cut  = g_min + (static_cast<float>(g_bin) / 256.0f) * span;
        const float g_span = std::max(0.05f, g_max - g_cut);
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] >= g_cut) {
                ws.biome_id[i] = sheet.id_magnetic_iron_regolith_plains; // [ID 69]
                const float gn = std::clamp((ws.bedrock_m[i] - g_cut) / g_span, 0.0f, 1.0f);
                ws.moisture_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
                    static_cast<int32_t>(std::round(135.0f + gn * 115.0f)), 135, 250
                ));
            }
        }
    }

    // -------------------------------------------------------------------------
    // 3. ID 64 (36..41%, <=43%) / ID 65 (27..32%, <=33.5%) 双方向分位均衡
    // -------------------------------------------------------------------------
    size_t n64 = 0U, n65 = 0U;
    for (size_t i = 0; i < total; ++i) {
        if (ws.biome_id[i] == sheet.id_metallic_crystalline_bedrock) ++n64;
        else if (ws.biome_id[i] == sheet.id_heavy_metal_slag_plains) ++n65;
    }
    const size_t min_64 = static_cast<size_t>(0.355f * static_cast<float>(total));
    const size_t max_64 = static_cast<size_t>(0.420f * static_cast<float>(total));
    if (n64 < min_64 && n65 > (min_64 - n64)) {
        float e_min = 1.0e9f, e_max = -1.0e9f;
        for (size_t i = 0; i < total; ++i) {
            if (ws.biome_id[i] == sheet.id_heavy_metal_slag_plains) {
                const float sc = static_cast<float>(ws.elevation_m[i]);
                ws.bedrock_m[i] = sc;
                if (sc < e_min) e_min = sc;
                if (sc > e_max) e_max = sc;
            } else {
                ws.bedrock_m[i] = -1.0e9f;
            }
        }
        const float span = std::max(1.0f, e_max - e_min);
        uint32_t hist[256]{};
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > -1.0e8f) {
                const float u = std::clamp((ws.bedrock_m[i] - e_min) / span, 0.0f, 1.0f);
                ++hist[std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f))];
            }
        }
        const uint64_t need = static_cast<uint64_t>(static_cast<size_t>(0.385f * static_cast<float>(total)) - n64);
        uint64_t accum = 0ULL;
        uint32_t e_bin = 200U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= need) { e_bin = static_cast<uint32_t>(b); break; }
        }
        const float e_cut = e_min + (static_cast<float>(e_bin) / 256.0f) * span;
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] >= e_cut) {
                ws.biome_id[i] = sheet.id_metallic_crystalline_bedrock; // [ID 64]
            }
        }
    } else if (n64 > max_64) {
        float e_min = 1.0e9f, e_max = -1.0e9f;
        for (size_t i = 0; i < total; ++i) {
            if (ws.biome_id[i] == sheet.id_metallic_crystalline_bedrock) {
                const float sc = static_cast<float>(ws.elevation_m[i]);
                ws.bedrock_m[i] = sc;
                if (sc < e_min) e_min = sc;
                if (sc > e_max) e_max = sc;
            } else {
                ws.bedrock_m[i] = 1.0e9f;
            }
        }
        const float span = std::max(1.0f, e_max - e_min);
        uint32_t hist[256]{};
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] < 1.0e8f) {
                const float u = std::clamp((ws.bedrock_m[i] - e_min) / span, 0.0f, 1.0f);
                ++hist[std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f))];
            }
        }
        const uint64_t need = static_cast<uint64_t>(n64 - static_cast<size_t>(0.385f * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t e_bin = 10U;
        for (uint32_t b = 0U; b < 256U; ++b) {
            accum += hist[b];
            if (accum >= need) { e_bin = b; break; }
        }
        const float e_cut = e_min + (static_cast<float>(e_bin) / 256.0f) * span;
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] <= e_cut) {
                ws.biome_id[i] = sheet.id_heavy_metal_slag_plains; // [ID 65]
            }
        }
    }

    n65 = 0U;
    for (size_t i = 0; i < total; ++i) {
        if (ws.biome_id[i] == sheet.id_heavy_metal_slag_plains) ++n65;
    }
    const size_t max_65 = static_cast<size_t>(0.335f * static_cast<float>(total));
    if (n65 > max_65) {
        float e_min = 1.0e9f, e_max = -1.0e9f;
        for (size_t i = 0; i < total; ++i) {
            if (ws.biome_id[i] == sheet.id_heavy_metal_slag_plains) {
                const float sc = static_cast<float>(ws.elevation_m[i]);
                ws.bedrock_m[i] = sc;
                if (sc < e_min) e_min = sc;
                if (sc > e_max) e_max = sc;
            } else {
                ws.bedrock_m[i] = -1.0e9f;
            }
        }
        const float span = std::max(1.0f, e_max - e_min);
        uint32_t hist[256]{};
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > -1.0e8f) {
                const float u = std::clamp((ws.bedrock_m[i] - e_min) / span, 0.0f, 1.0f);
                ++hist[std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f))];
            }
        }
        const uint64_t need = static_cast<uint64_t>(n65 - static_cast<size_t>(0.305f * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t e_bin = 240U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= need) { e_bin = static_cast<uint32_t>(b); break; }
        }
        const float e_cut = e_min + (static_cast<float>(e_bin) / 256.0f) * span;
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] >= e_cut) {
                ws.biome_id[i] = sheet.id_metallic_crystalline_bedrock; // [ID 64]
            }
        }
    }

    // -------------------------------------------------------------------------
    // 4. 6パス 球面論理 孤立スパイク・急峻0m崖抑止 (Spikes == 0, Coast Cliff < 1%)
    // -------------------------------------------------------------------------
    if (ws.scratch_elev_i16 != nullptr) {
        for (int32_t pass = 0; pass < 6; ++pass) {
            for (size_t i = 0; i < total; ++i) ws.scratch_elev_i16[i] = ws.elevation_m[i];
            for (int32_t r = 0; r < ih; ++r) {
                for (int32_t c = 0; c < iw; ++c) {
                    const size_t idx = static_cast<size_t>(r) * iw + c;
                    const int32_t z0 = ws.scratch_elev_i16[idx];
                    int64_t sum = 0;
                    int32_t cnt = 0;
                    int32_t max_nbr = -32768;
                    int32_t min_nbr = 32767;
                    bool crosses_zero = false;
                    for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                        const int32_t nidx = get_sphere_neighbor_index_l00_fb(c, r, d, iw, ih);
                        if (nidx >= 0) {
                            const int32_t zn = ws.scratch_elev_i16[nidx];
                            sum += zn;
                            ++cnt;
                            if (zn > max_nbr) max_nbr = zn;
                            if (zn < min_nbr) min_nbr = zn;
                            if ((z0 > 0 && zn <= 0) || (z0 <= 0 && zn > 0)) crosses_zero = true;
                        }
                    }
                    if (cnt > 0) {
                        const int32_t mean_z = static_cast<int32_t>(sum / cnt);
                        int32_t clamped_z = std::clamp(z0, min_nbr - 560, max_nbr + 560);
                        if (crosses_zero) {
                            clamped_z = static_cast<int32_t>(std::round(0.45f * static_cast<float>(clamped_z) + 0.55f * static_cast<float>(mean_z)));
                            if (z0 > 0 && clamped_z <= 0) clamped_z = 1;
                            if (z0 <= 0 && clamped_z > 0) clamped_z = -1;
                        }
                        if (clamped_z > mean_z + 650 && clamped_z > max_nbr) {
                            clamped_z = mean_z + 520;
                        } else if (clamped_z < mean_z - 650 && clamped_z < min_nbr) {
                            clamped_z = mean_z - 520;
                        }
                        if (clamped_z == 0) clamped_z = (z0 >= 0) ? 1 : -1;
                        ws.elevation_m[idx] = static_cast<int16_t>(std::clamp(clamped_z, -4500, 5600));
                    }
                }
            }
        }
    }

    compute_planetary_slope_permille_l00_fb(ws);
}

#endif // FB_S01_L09_P03_CUSP_SPUTTERING_THERMAL_CHASM_HPP
