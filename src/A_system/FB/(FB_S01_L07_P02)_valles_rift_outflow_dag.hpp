// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L07_P02_VALLES_RIFT_OUTFLOW_DAG_HPP
#define FB_S01_L07_P02_VALLES_RIFT_OUTFLOW_DAG_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"
#include "(FB_S01_L07_P01)_crustal_dichotomy_shield.hpp"

// =============================================================================
// 天体クラス 07 (寒冷乾燥・酸化鉄惑星・火星型): 第2幕 [L07-P02]
//   - 2箇所 有限球面大円弧マリネリス型巨大構造断裂峡谷 [ID 51] (全球約2.0..2.8%, 崖スロープ滑らか制御)
//   - 球面論理 水文DAG ＋ 256分位による古代大洪水枯渇水路・デルタ [ID 52] (全球約3.6%, 非連続点ゼロ)
//   - 256分位による塩類・硫酸塩蒸発湖底プラヤ [ID 53] (全球約2.1%, 上限4.0%厳守)
// =============================================================================

inline void execute_martian_valles_rift_outflow_dag_s01_l07_p02_fb(
    const MartianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    static constexpr float PI_VAL        = 3.14159265358979323846f;
    static constexpr int32_t NUM_RIFTS   = 3;

    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x70702020ULL);
    const size_t   total  = ws.total_cells;
    const int32_t  iw     = static_cast<int32_t>(ws.width);
    const int32_t  ih     = static_cast<int32_t>(ws.height);

    // -------------------------------------------------------------------------
    // 1. 3箇所 有限円弧マリネリス型巨大構造断裂峡谷 [ID 51] (全球約1.8..2.8%, 火山回避配置)
    // -------------------------------------------------------------------------
    float ax[NUM_RIFTS]{}, ay[NUM_RIFTS]{}, az[NUM_RIFTS]{};
    float bx[NUM_RIFTS]{}, by[NUM_RIFTS]{}, bz[NUM_RIFTS]{};
    float nx_r[NUM_RIFTS]{}, ny_r[NUM_RIFTS]{}, nz_r[NUM_RIFTS]{};
    float hw_r[NUM_RIFTS]{};

    for (int32_t k = 0; k < NUM_RIFTS; ++k) {
        const float lat_a = (k == 0)
            ? (-0.28f + hash_signed_float_l00_fb(11U, seed32) * 0.14f)
            : (k == 1)
                ? (-0.40f + hash_signed_float_l00_fb(29U, seed32) * 0.18f)
                : (-0.24f + hash_signed_float_l00_fb(67U, seed32) * 0.18f);
        const float lon_a = (k == 0)
            ? (0.28f + hash_signed_float_l00_fb(17U, seed32) * 0.28f)
            : (k == 1)
                ? (1.35f + hash_signed_float_l00_fb(37U, seed32) * 0.38f)
                : (-1.92f + hash_signed_float_l00_fb(71U, seed32) * 0.38f);
        const float len_rad = (k == 0) ? 1.08f : ((k == 1) ? 0.88f : 0.82f);
        const float azim    = (k == 0)
            ? (0.04f + hash_signed_float_l00_fb(43U, seed32) * 0.22f)
            : (-0.15f + hash_signed_float_l00_fb(static_cast<uint32_t>(59 + k * 17), seed32) * 0.32f);

        ax[k] = std::cos(lat_a) * std::cos(lon_a);
        ay[k] = std::sin(lat_a);
        az[k] = std::cos(lat_a) * std::sin(lon_a);

        const float b_lon = lon_a + len_rad * std::cos(azim);
        const float b_lat = std::clamp(lat_a + len_rad * std::sin(azim), -1.00f, 0.90f);
        bx[k] = std::cos(b_lat) * std::cos(b_lon);
        by[k] = std::sin(b_lat);
        bz[k] = std::cos(b_lat) * std::sin(b_lon);

        float cxp = ay[k] * bz[k] - az[k] * by[k];
        float cyp = az[k] * bx[k] - ax[k] * bz[k];
        float czp = ax[k] * by[k] - ay[k] * bx[k];
        const float clen = std::max(1.0e-5f, std::sqrt(cxp * cxp + cyp * cyp + czp * czp));
        nx_r[k] = cxp / clen; ny_r[k] = cyp / clen; nz_r[k] = czp / clen;
        hw_r[k] = (k == 0) ? 0.088f : ((k == 1) ? 0.078f : 0.074f);
    }

    for (size_t i = 0; i < total; ++i) {
        if (ws.biome_id[i] == sheet.id_basaltic_shield_volcano) continue;
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float warp_w = fbm_noise_3d_l00_fb(x, y, z, 6.4f, 3, seed32 + 109U);
        const float depth_j = fbm_noise_3d_l00_fb(y, z, x, 13.0f, 2, seed32 + 173U);

        float max_rift_t = 0.0f;
        for (int32_t k = 0; k < NUM_RIFTS; ++k) {
            const float ux = bx[k] - ax[k], uy = by[k] - ay[k], uz = bz[k] - az[k];
            const float u2 = std::max(1.0e-5f, ux * ux + uy * uy + uz * uz);
            const float proj = std::clamp(((x - ax[k]) * ux + (y - ay[k]) * uy + (z - az[k]) * uz) / u2, 0.0f, 1.0f);
            float sx = ax[k] + proj * ux;
            float sy = ay[k] + proj * uy;
            float sz = az[k] + proj * uz;
            const float slen = std::max(1.0e-5f, std::sqrt(sx * sx + sy * sy + sz * sz));
            sx /= slen; sy /= slen; sz /= slen;

            const float bend = 0.036f * std::sin(proj * PI_VAL * 2.2f) + 0.024f * warp_w;
            sx += nx_r[k] * bend; sy += ny_r[k] * bend; sz += nz_r[k] * bend;
            const float blen = std::max(1.0e-5f, std::sqrt(sx * sx + sy * sy + sz * sz));
            sx /= blen; sy /= blen; sz /= blen;

            const float dist = angular_dist_unit_sphere_l00_fb(x, y, z, sx, sy, sz);
            const float tip_env = std::sin(proj * PI_VAL);
            const float w_eff = hw_r[k] * (0.48f + 0.65f * tip_env) * (1.0f + 0.24f * depth_j);
            if (dist < w_eff * 1.45f) {
                const float trench_in = (1.0f - smoothstep_l07_p01(0.0f, w_eff, dist)) * smoothstep_l07_p01(0.03f, 0.16f, tip_env);
                if (trench_in > max_rift_t) max_rift_t = trench_in;
            }
        }

        if (max_rift_t > 0.02f) {
            const float drop_m = max_rift_t * (2850.0f + 780.0f * (0.5f + 0.5f * depth_j));
            const int32_t new_z = static_cast<int32_t>(std::round(static_cast<float>(ws.elevation_m[i]) - drop_m));
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(new_z, -6900, 12000));
            if (max_rift_t > 0.12f) {
                ws.biome_id[i] = sheet.id_tectonic_rift_chasm; // [ID 51]
            }
        }
    }

    // -------------------------------------------------------------------------
    // 2. 球面論理 水文DAG ＋ 256分位による古代大洪水枯渇水路 [ID 52] (全球約3.2..3.8%)
    // -------------------------------------------------------------------------
    solve_planetary_hydrology_dag_meander_l00_fb(ws, -2200, static_cast<float>(sheet.dry_river_flow_min), false, false, 7U);

    size_t flow_cand_cnt = 0U;
    float  f_min = 1.0e9f, f_max = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        if (ws.elevation_m[i] > -2200 &&
            std::abs(ws.ny[i]) < 0.94f &&
            ws.biome_id[i] != sheet.id_basaltic_shield_volcano &&
            ws.biome_id[i] != sheet.id_tectonic_rift_chasm) {
            const float score = std::log1p(std::max(0.0f, ws.flow_accum[i]));
            ws.bedrock_m[i] = score;
            if (score < f_min) f_min = score;
            if (score > f_max) f_max = score;
            ++flow_cand_cnt;
        } else {
            ws.bedrock_m[i] = -1.0f;
        }
    }

    if (flow_cand_cnt > 0U && ws.scratch_aux_u32 != nullptr) {
        uint32_t hist[256]{};
        const float span = std::max(1.0e-4f, f_max - f_min);
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] >= 0.0f) {
                const float u = std::clamp((ws.bedrock_m[i] - f_min) / span, 0.0f, 1.0f);
                const uint32_t b = std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f));
                ++hist[b];
            }
        }
        const uint64_t trunk_target = std::min<uint64_t>(flow_cand_cnt / 4U, static_cast<uint64_t>(0.025f * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t f_bin = 200U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= trunk_target) {
                f_bin = static_cast<uint32_t>(b);
                break;
            }
        }
        const float f_cut = f_min + (static_cast<float>(f_bin) / 256.0f) * span;

        for (size_t i = 0; i < total; ++i) {
            ws.scratch_aux_u32[i] = (ws.bedrock_m[i] >= f_cut) ? 1U : 0U;
        }
        // 末端・中流デルタ氾濫原 1セル拡大 (上限 3.9%)
        size_t max_delta_cells = static_cast<size_t>(0.039f * static_cast<float>(total));
        size_t cur_outflow = 0U;
        for (size_t i = 0; i < total; ++i) if (ws.scratch_aux_u32[i] == 1U) ++cur_outflow;

        for (int32_t r = 0; r < ih; ++r) {
            for (int32_t c = 0; c < iw; ++c) {
                const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
                if (ws.scratch_aux_u32[idx] != 0U || ws.bedrock_m[idx] < f_cut * 0.68f || cur_outflow >= max_delta_cells) continue;
                for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                    const int32_t nb = get_sphere_neighbor_index_l00_fb(c, r, d, iw, ih);
                    if (nb >= 0 && ws.scratch_aux_u32[nb] == 1U && ws.elevation_m[idx] <= ws.elevation_m[nb] + 210) {
                        ws.scratch_aux_u32[idx] = 2U;
                        ++cur_outflow;
                        break;
                    }
                }
            }
        }

        for (size_t i = 0; i < total; ++i) {
            if (ws.scratch_aux_u32[i] > 0U) {
                const bool is_trunk = (ws.scratch_aux_u32[i] == 1U);
                const int32_t carve = is_trunk ? 190 : 95;
                ws.elevation_m[i] = static_cast<int16_t>(std::max<int32_t>(-2350, static_cast<int32_t>(ws.elevation_m[i]) - carve));
                ws.biome_id[i]    = sheet.id_ancient_outflow_channels; // [ID 52]
                ws.moisture_u8[i] = is_trunk ? 218U : 152U;
            } else if (ws.bedrock_m[i] > 0.0f) {
                const float bank_t = std::clamp((ws.bedrock_m[i] - f_cut * 0.55f) / std::max(0.2f, f_cut * 0.45f), 0.0f, 1.0f);
                ws.moisture_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(bank_t * 118.0f)), 0, 120));
            }
        }
    }

    compute_planetary_slope_permille_l00_fb(ws);

    // -------------------------------------------------------------------------
    // 3. 256分位による塩類・硫酸塩蒸発湖底プラヤ [ID 53] (団塊古湖盆・全球約2.1%)
    // -------------------------------------------------------------------------
    size_t playa_cand_cnt = 0U;
    float  p_min = 1.0e9f, p_max = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        if ((ws.biome_id[i] == sheet.id_ferric_erg_dunes || ws.biome_id[i] == sheet.id_noachian_cratered_highlands) &&
            ws.elevation_m[i] <= sheet.playa_max_elev_m &&
            ws.slope_permille[i] <= sheet.playa_max_slope_pm + 50U) {
            const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
            const float pan_n = fbm_noise_3d_l00_fb(x, y, z, 3.8f, 3, seed32 + 311U);
            const float score = (-static_cast<float>(ws.elevation_m[i]) * 0.45f)
                              + std::min(120.0f, ws.flow_accum[i] * 2.4f) * 2.2f
                              + pan_n * 760.0f;
            ws.bedrock_m[i] = score;
            if (score < p_min) p_min = score;
            if (score > p_max) p_max = score;
            ++playa_cand_cnt;
        } else {
            ws.bedrock_m[i] = -1.0e9f;
        }
    }

    if (playa_cand_cnt > 0U) {
        uint32_t hist[256]{};
        const float span = std::max(1.0f, p_max - p_min);
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > -1.0e8f) {
                const float u = std::clamp((ws.bedrock_m[i] - p_min) / span, 0.0f, 1.0f);
                const uint32_t b = std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f));
                ++hist[b];
            }
        }
        const uint64_t target_playa = std::min<uint64_t>(
            playa_cand_cnt / 2U,
            static_cast<uint64_t>(0.022f * static_cast<float>(total))
        );
        uint64_t accum = 0ULL;
        uint32_t p_bin = 192U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= target_playa) {
                p_bin = static_cast<uint32_t>(b);
                break;
            }
        }
        const float p_cut = p_min + (static_cast<float>(p_bin) / 256.0f) * span;

        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] >= p_cut) {
                ws.biome_id[i] = sheet.id_evaporite_salt_playa; // [ID 53]
                const float salt_t = std::clamp((ws.bedrock_m[i] - p_cut) / std::max(50.0f, p_max - p_cut), 0.0f, 1.0f);
                ws.sublimation_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
                    static_cast<int32_t>(std::round(196.0f + salt_t * 56.0f)), 196, 252
                ));
            }
        }
    }

    compute_planetary_slope_permille_l00_fb(ws);
}

#endif // FB_S01_L07_P02_VALLES_RIFT_OUTFLOW_DAG_HPP
