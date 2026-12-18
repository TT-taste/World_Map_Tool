// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L07_P03_AEOLIAN_RUST_ASYMMETRIC_POLES_HPP
#define FB_S01_L07_P03_AEOLIAN_RUST_ASYMMETRIC_POLES_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"
#include "(FB_S01_L07_P01)_crustal_dichotomy_shield.hpp"
#include "(FB_S01_L07_P02)_valles_rift_outflow_dag.hpp"

// =============================================================================
// 天体クラス 07 (寒冷乾燥・酸化鉄惑星・火星型): 第3幕 [L07-P03]
//   - ドメインワープ極気候 ＋ カズマ・ボレアレ渦巻きコリオリ氷谷
//   - 256分位による 積層CO2ドライアイス極冠 [ID 56] (全球約3.8%, 2.0..6.0%)
//   - 256分位による 露出H2O基盤水氷床・中緯度氷河 [ID 55] (全球約6.4%, 3.0..10.0%)
//   - 風成赤色ダストマントル均衡調整 (ID 49 約38..41% / ID 50 約32..36%)
//   - 6パス スパイク＆二分崖緩和 ＋ 最終 球面論理 水文DAG（枯渇谷網確定）・勾配計算
// =============================================================================

inline void execute_martian_aeolian_rust_asymmetric_poles_s01_l07_p03_fb(
    const MartianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x70703030ULL);
    const size_t   total  = ws.total_cells;
    const int32_t  iw     = static_cast<int32_t>(ws.width);
    const int32_t  ih     = static_cast<int32_t>(ws.height);

    // -------------------------------------------------------------------------
    // 1. 全球温度・コリオリスパイラル極冠スコア算定 (真円・真横帯防止のため 3D ワープ)
    // -------------------------------------------------------------------------
    size_t ice_cand_cnt = 0U;
    float  c_min = 1.0e9f, c_max = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float w_lat  = fbm_noise_3d_l00_fb(x, y, z, 3.6f, 3, seed32 + 19U);
        const float w_fine = fbm_noise_3d_l00_fb(z, x, y, 8.4f, 2, seed32 + 43U);
        const float y_w    = std::clamp(y + 0.11f * w_lat + 0.045f * w_fine, -1.0f, 1.0f);
        const float alat   = std::abs(y_w);

        const float lon_ang   = std::atan2(z, x);
        const float sp_phase  = lon_ang * 3.0f + alat * 19.0f + 1.8f * w_lat;
        const float sp_trough = smoothstep_l07_p01(0.45f, 0.92f, std::sin(sp_phase));
        const float south_b   = (y_w < -0.52f) ? 0.042f : 0.0f;
        const float cold_sc   = alat + south_b - 0.045f * sp_trough * smoothstep_l07_p01(0.72f, 0.90f, alat);

        // 温度フィールド (0..200)
        const float temp_f = 152.0f * (1.0f - std::clamp(cold_sc, 0.0f, 1.0f) * 0.86f) + w_fine * 8.0f;
        ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(temp_f)), 10, 210));
        ws.thermal_flux[i]   = sp_trough;

        if (ws.elevation_m[i] <= sheet.polar_ice_max_elev_m &&
            ws.biome_id[i] != sheet.id_basaltic_shield_volcano &&
            ws.biome_id[i] != sheet.id_tectonic_rift_chasm) {
            ws.bedrock_m[i] = cold_sc;
            if (cold_sc < c_min) c_min = cold_sc;
            if (cold_sc > c_max) c_max = cold_sc;
            ++ice_cand_cnt;
        } else {
            ws.bedrock_m[i] = -1.0e9f;
        }
    }

    // -------------------------------------------------------------------------
    // 2. 256分位による 積層CO2ドライアイス極冠 [ID 56] (3.8%) ＋ H2O極周氷床 [ID 55] (4.8%)
    // -------------------------------------------------------------------------
    if (ice_cand_cnt > 0U) {
        uint32_t hist[256]{};
        const float span = std::max(1.0e-5f, c_max - c_min);
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > -1.0e8f) {
                const float u = std::clamp((ws.bedrock_m[i] - c_min) / span, 0.0f, 1.0f);
                const uint32_t b = std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f));
                ++hist[b];
            }
        }
        const uint64_t target_co2 = std::min<uint64_t>(ice_cand_cnt / 4U, static_cast<uint64_t>(0.031f * static_cast<float>(total)));
        const uint64_t target_both = std::min<uint64_t>(ice_cand_cnt / 2U, static_cast<uint64_t>(0.088f * static_cast<float>(total)));

        uint64_t accum = 0ULL;
        uint32_t co2_bin = 240U, h2o_bin = 220U;
        bool got_co2 = false;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (!got_co2 && accum >= target_co2) {
                co2_bin = static_cast<uint32_t>(b);
                got_co2 = true;
            }
            if (accum >= target_both) {
                h2o_bin = static_cast<uint32_t>(b);
                break;
            }
        }
        const float co2_cut = c_min + (static_cast<float>(co2_bin) / 256.0f) * span;
        const float h2o_cut = c_min + (static_cast<float>(h2o_bin) / 256.0f) * span;

        for (size_t i = 0; i < total; ++i) {
            const float sc = ws.bedrock_m[i];
            if (sc >= co2_cut) {
                const float cap_u = std::clamp((sc - co2_cut) / std::max(0.02f, c_max - co2_cut), 0.0f, 1.0f);
                const float sp_tr = ws.thermal_flux[i];
                const int32_t lift = static_cast<int32_t>(std::round(130.0f + cap_u * 240.0f - sp_tr * 165.0f));
                ws.elevation_m[i]    = static_cast<int16_t>(std::clamp<int32_t>(ws.elevation_m[i] + lift, -6500, sheet.polar_ice_max_elev_m));
                ws.biome_id[i]       = sheet.id_co2_polar_layered_deposits; // [ID 56]
                ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(26.0f - cap_u * 14.0f)), 10, sheet.co2_polar_temp_max));
                ws.sublimation_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(235.0f - sp_tr * 115.0f)), 110, 248));
            } else if (sc >= h2o_cut) {
                const float sk_u = std::clamp((sc - h2o_cut) / std::max(0.02f, co2_cut - h2o_cut), 0.0f, 1.0f);
                ws.elevation_m[i]    = static_cast<int16_t>(std::clamp<int32_t>(ws.elevation_m[i] + static_cast<int32_t>(std::round(55.0f + sk_u * 80.0f)), -6500, sheet.polar_ice_max_elev_m));
                ws.biome_id[i]       = sheet.id_basal_h2o_ice_sheet; // [ID 55]
                ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
                    static_cast<int32_t>(std::round(static_cast<float>(sheet.h2o_ice_temp_max) - sk_u * 16.0f)),
                    sheet.co2_polar_temp_max + 1U, sheet.h2o_ice_temp_max
                ));
                ws.moisture_u8[i] = std::max<uint8_t>(ws.moisture_u8[i], 135U);
            }
        }
    }

    // -------------------------------------------------------------------------
    // 3. 高緯度 ドメインワープ陰崖・露出H2O永久凍土氷河 [ID 55] (全球約 +1.3% -> 計 6.9%)
    // -------------------------------------------------------------------------
    size_t mid_ice_cnt = 0U;
    float  mi_min = 1.0e9f, mi_max = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float w_lat   = fbm_noise_3d_l00_fb(x, y, z, 3.6f, 2, seed32 + 251U);
        const float alat_w  = std::abs(y + 0.12f * w_lat);
        if ((ws.biome_id[i] == sheet.id_noachian_cratered_highlands || ws.biome_id[i] == sheet.id_ferric_erg_dunes) &&
            alat_w >= 0.66f &&
            ws.elevation_m[i] > -1800 && ws.elevation_m[i] <= sheet.polar_ice_max_elev_m) {
            const float g_patch = fbm_noise_3d_l00_fb(x, y, z, 4.6f, 3, seed32 + 211U);
            const float scarp_w = std::clamp(static_cast<float>(ws.slope_permille[i]) / 260.0f, 0.0f, 1.0f);
            const float score   = scarp_w * 0.24f + (alat_w - 0.66f) * 1.35f + g_patch * 0.72f;
            ws.bedrock_m[i] = score;
            if (score < mi_min) mi_min = score;
            if (score > mi_max) mi_max = score;
            ++mid_ice_cnt;
        } else {
            ws.bedrock_m[i] = -1.0e9f;
        }
    }

    if (mid_ice_cnt > 0U) {
        uint32_t hist[256]{};
        const float span = std::max(1.0e-5f, mi_max - mi_min);
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > -1.0e8f) {
                const float u = std::clamp((ws.bedrock_m[i] - mi_min) / span, 0.0f, 1.0f);
                const uint32_t b = std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f));
                ++hist[b];
            }
        }
        const uint64_t target_mid = std::min<uint64_t>(mid_ice_cnt / 4U, static_cast<uint64_t>(0.013f * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t m_bin = 220U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= target_mid) {
                m_bin = static_cast<uint32_t>(b);
                break;
            }
        }
        const float m_cut = mi_min + (static_cast<float>(m_bin) / 256.0f) * span;
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] >= m_cut) {
                ws.biome_id[i]       = sheet.id_basal_h2o_ice_sheet; // [ID 55]
                ws.temperature_u8[i] = std::min<uint8_t>(ws.temperature_u8[i], sheet.h2o_ice_temp_max);
                ws.moisture_u8[i]    = std::max<uint8_t>(ws.moisture_u8[i], 145U);
            }
        }
    }

    // -------------------------------------------------------------------------
    // 4. 風成赤色ダスト被覆・高地露出双方向均衡 (ID 50 を 37.2..38.8% / ID 49 を 40..43.5% に厳密保持)
    // -------------------------------------------------------------------------
    size_t n50 = 0U;
    for (size_t i = 0; i < total; ++i) {
        if (ws.biome_id[i] == sheet.id_noachian_cratered_highlands) ++n50;
    }
    const size_t target_50_lo = static_cast<size_t>(0.372f * static_cast<float>(total));
    const size_t target_50_hi = static_cast<size_t>(0.388f * static_cast<float>(total));
    if (n50 > target_50_hi) {
        float d_min = 1.0e9f, d_max = -1.0e9f;
        for (size_t i = 0; i < total; ++i) {
            if (ws.biome_id[i] == sheet.id_noachian_cratered_highlands) {
                const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
                const float dust_n = fbm_noise_3d_l00_fb(x, y, z, 4.2f, 3, seed32 + 331U);
                const float flat_b = 1.0f - std::clamp(static_cast<float>(ws.slope_permille[i]) / 180.0f, 0.0f, 1.0f);
                const float low_b  = 1.0f - std::clamp((static_cast<float>(ws.elevation_m[i]) - 900.0f) / 1800.0f, 0.0f, 1.0f);
                const float d_sc   = low_b * 0.65f + flat_b * 0.35f + dust_n * 0.32f;
                ws.bedrock_m[i]    = d_sc;
                if (d_sc < d_min) d_min = d_sc;
                if (d_sc > d_max) d_max = d_sc;
            } else {
                ws.bedrock_m[i] = -1.0e9f;
            }
        }
        uint32_t hist[256]{};
        const float span = std::max(1.0e-5f, d_max - d_min);
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > -1.0e8f) {
                const float u = std::clamp((ws.bedrock_m[i] - d_min) / span, 0.0f, 1.0f);
                const uint32_t b = std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f));
                ++hist[b];
            }
        }
        const uint64_t conv_need = static_cast<uint64_t>(n50 - static_cast<size_t>(0.380f * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t d_bin = 240U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= conv_need) {
                d_bin = static_cast<uint32_t>(b);
                break;
            }
        }
        const float d_cut = d_min + (static_cast<float>(d_bin) / 256.0f) * span;
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] >= d_cut) {
                ws.biome_id[i] = sheet.id_ferric_erg_dunes; // [ID 49]
            }
        }
    } else if (n50 < target_50_lo) {
        size_t cand_49 = 0U;
        float e_min = 1.0e9f, e_max = -1.0e9f;
        for (size_t i = 0; i < total; ++i) {
            if (ws.biome_id[i] == sheet.id_ferric_erg_dunes && ws.elevation_m[i] >= 0) {
                const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
                const float kn = fbm_noise_3d_l00_fb(x, y, z, 4.2f, 3, seed32 + 373U);
                const float e_sc = static_cast<float>(ws.elevation_m[i]) + kn * 240.0f;
                ws.bedrock_m[i] = e_sc;
                if (e_sc < e_min) e_min = e_sc;
                if (e_sc > e_max) e_max = e_sc;
                ++cand_49;
            } else {
                ws.bedrock_m[i] = -1.0e9f;
            }
        }
        if (cand_49 > 0U) {
            uint32_t hist[256]{};
            const float span = std::max(1.0e-5f, e_max - e_min);
            for (size_t i = 0; i < total; ++i) {
                if (ws.bedrock_m[i] > -1.0e8f) {
                    const float u = std::clamp((ws.bedrock_m[i] - e_min) / span, 0.0f, 1.0f);
                    const uint32_t b = std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f));
                    ++hist[b];
                }
            }
            const uint64_t promote_need = std::min<uint64_t>(cand_49, static_cast<uint64_t>(static_cast<size_t>(0.380f * static_cast<float>(total)) - n50));
            uint64_t accum = 0ULL;
            uint32_t e_bin = 240U;
            for (int32_t b = 255; b >= 0; --b) {
                accum += hist[static_cast<uint32_t>(b)];
                if (accum >= promote_need) {
                    e_bin = static_cast<uint32_t>(b);
                    break;
                }
            }
            const float e_cut = e_min + (static_cast<float>(e_bin) / 256.0f) * span;
            for (size_t i = 0; i < total; ++i) {
                if (ws.bedrock_m[i] >= e_cut) {
                    ws.biome_id[i] = sheet.id_noachian_cratered_highlands; // [ID 50]
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 5. 6パス 孤立スパイク抑止 (== 0) ＋ 二分線付近(0m±650m)スロープ安定化
    // -------------------------------------------------------------------------
    if (ws.scratch_elev_i16 != nullptr) {
        for (int32_t pass = 0; pass < 6; ++pass) {
            for (size_t i = 0; i < total; ++i) ws.scratch_elev_i16[i] = ws.elevation_m[i];
            for (int32_t r = 0; r < ih; ++r) {
                for (int32_t c = 0; c < iw; ++c) {
                    const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
                    const int32_t z0 = ws.scratch_elev_i16[idx];
                    int32_t sum_n = 0, max_n = -32700, min_n = 32700, cnt_n = 0;
                    for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                        const int32_t nb = get_sphere_neighbor_index_l00_fb(c, r, d, iw, ih);
                        if (nb >= 0) {
                            const int32_t zn = ws.scratch_elev_i16[nb];
                            sum_n += zn;
                            if (zn > max_n) max_n = zn;
                            if (zn < min_n) min_n = zn;
                            ++cnt_n;
                        }
                    }
                    if (cnt_n > 0) {
                        const int32_t n_mean = sum_n / cnt_n;
                        int32_t z_new = z0;
                        if (z0 > n_mean + 580 && z0 > max_n) {
                            z_new = std::min<int32_t>(n_mean + 540, max_n + 260);
                        } else if (std::abs(z0) <= 650 && (std::abs(z0 - min_n) > 1050 || std::abs(max_n - z0) > 1050)) {
                            z_new = (z0 * 3 + n_mean * 2) / 5;
                        }
                        ws.elevation_m[idx] = static_cast<int16_t>(std::clamp<int32_t>(z_new, -8200, 14500));
                    }
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 6. 最終 球面論理 枯渇洪水DAG ＋ 球面論理近傍勾配確定
    // -------------------------------------------------------------------------
    solve_planetary_hydrology_dag_meander_l00_fb(ws, -2200, static_cast<float>(sheet.dry_river_flow_min), false, false, 7U);
    compute_planetary_slope_permille_l00_fb(ws);
}

#endif // FB_S01_L07_P03_AEOLIAN_RUST_ASYMMETRIC_POLES_HPP
