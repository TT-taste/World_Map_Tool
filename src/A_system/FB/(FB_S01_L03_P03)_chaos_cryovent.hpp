// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L03_P03_CHAOS_CRYOVENT_HPP
#define FB_S01_L03_P03_CHAOS_CRYOVENT_HPP

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 03 (潮汐破砕・内部海氷殻惑星・エウロパ型): 第3幕 [L03-P03]
//   熱水ダイアピルによるコナマラ型カオス破砕氷原 [ID 26] + クライオ水蒸気噴出孔 [ID 25]
//   - ws.moisture_u8 上にカオス領域では平板氷塊マスク [20..252] を書き込み、
//     リネア側で格納した符号付き横断距離 SDF [3..253] と干渉しないよう Phase 間で領域分離
// =============================================================================

inline float smoothstep_l03_p03(float e0, float e1, float x) noexcept {
    if (e1 <= e0) {
        return (x >= e1) ? 1.0f : 0.0f;
    }
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline void build_tangent_frame_l03_p03(
    float px, float py, float pz,
    float& ux, float& uy, float& uz,
    float& vx, float& vy, float& vz
) noexcept {
    const float ref_x = (std::abs(py) < 0.85f) ? 0.0f : 1.0f;
    const float ref_y = (std::abs(py) < 0.85f) ? 1.0f : 0.0f;
    float tx = ref_y * pz;
    float ty = -ref_x * pz;
    float tz = ref_x * py - ref_y * px;
    const float len = std::max(1.0e-6f, std::sqrt(tx * tx + ty * ty + tz * tz));
    ux = tx / len; uy = ty / len; uz = tz / len;
    vx = py * uz - pz * uy;
    vy = pz * ux - px * uz;
    vz = px * uy - py * ux;
}

inline void execute_europa_chaos_cryovent_s01_l03_p03_fb(
    const EuropaRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    static constexpr float PI_VAL        = 3.14159265358979323846f;
    static constexpr float GOLDEN_ANGLE  = 2.39996322972865332f;
    static constexpr int32_t NUM_CHAOS   = 8;
    static constexpr int32_t NUM_SECTORS = 24;
    static constexpr int32_t MAX_VENTS   = 6;

    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x30303030ULL);
    const size_t   total  = ws.total_cells;
    const int32_t  iw     = static_cast<int32_t>(ws.width);
    const int32_t  ih     = static_cast<int32_t>(ws.height);

    struct ChaosBasinST {
        float x, y, z;
        float ux, uy, uz;
        float vx, vy, vz;
        float radius_rad;
        float rot_cos, rot_sin;
        float inv_sx, inv_sy;
        float azim_phase;
    };

    const float chaos_lon_base = hash_signed_float_l00_fb(199U, seed32) * PI_VAL;
    ChaosBasinST chaos_list[NUM_CHAOS]{};
    for (int32_t k = 0; k < NUM_CHAOS; ++k) {
        const float u_base = -0.68f + 0.195f * static_cast<float>(k);
        const float u      = std::clamp(u_base + hash_signed_float_l00_fb(static_cast<uint32_t>(k * 31 + 3), seed32) * 0.16f, -0.82f, 0.82f);
        const float lon    = chaos_lon_base + static_cast<float>(k) * GOLDEN_ANGLE
                           + hash_signed_float_l00_fb(static_cast<uint32_t>(k * 47 + 11), seed32) * 0.40f;
        const float rxy    = std::sqrt(std::max(0.0f, 1.0f - u * u));
        ChaosBasinST& cb   = chaos_list[k];
        cb.x = rxy * std::cos(lon);
        cb.y = u;
        cb.z = rxy * std::sin(lon);
        build_tangent_frame_l03_p03(cb.x, cb.y, cb.z, cb.ux, cb.uy, cb.uz, cb.vx, cb.vy, cb.vz);

        const float rot = hash_signed_float_l00_fb(static_cast<uint32_t>(k * 61 + 7), seed32) * PI_VAL;
        cb.rot_cos    = std::cos(rot);
        cb.rot_sin    = std::sin(rot);
        const float asp = 1.18f + 0.34f * hash_unit_float_l00_fb(static_cast<uint32_t>(k * 73 + 17), seed32);
        cb.inv_sx     = 1.0f / std::sqrt(asp);
        cb.inv_sy     = std::sqrt(asp);
        cb.radius_rad = 0.258f + 0.088f * hash_unit_float_l00_fb(static_cast<uint32_t>(k * 89 + 29), seed32);
        cb.azim_phase = hash_unit_float_l00_fb(static_cast<uint32_t>(k * 101 + 37), seed32) * 2.0f * PI_VAL;
    }

    for (size_t i = 0; i < total; ++i) {
        const uint8_t cur_bid = ws.biome_id[i];
        if (cur_bid == sheet.id_exposed_ocean_lead) {
            continue;
        }
        if (cur_bid == sheet.id_impact_palimpsest_basin && ws.sublimation_u8[i] >= 120U) {
            continue;
        }

        const float x = ws.nx[i];
        const float y = ws.ny[i];
        const float z = ws.nz[i];

        const float warp_a = fbm_noise_3d_l00_fb(x, y, z, 3.8f, 3, seed32 + 41U);
        const float warp_b = fbm_noise_3d_l00_fb(y, z, x, 6.4f, 2, seed32 + 73U);
        const float warp_f = fbm_noise_3d_l00_fb(z, x, y, 12.0f, 2, seed32 + 109U);

        float best_r_norm = 10.0f;
        for (int32_t k = 0; k < NUM_CHAOS; ++k) {
            const ChaosBasinST& cb = chaos_list[k];
            const float dot_p = std::clamp(x * cb.x + y * cb.y + z * cb.z, -1.0f, 1.0f);
            if (dot_p < 0.35f) {
                continue;
            }
            const float lu = x * cb.ux + y * cb.uy + z * cb.uz;
            const float lv = x * cb.vx + y * cb.vy + z * cb.vz;
            const float rx = (lu * cb.rot_cos - lv * cb.rot_sin) * cb.inv_sx;
            const float ry = (lu * cb.rot_sin + lv * cb.rot_cos) * cb.inv_sy;
            const float ang_a   = std::acos(dot_p);
            const float plan_r  = std::max(1.0e-5f, std::sqrt(lu * lu + lv * lv));
            const float s_scale = cb.radius_rad * (plan_r / std::max(ang_a, 1.0e-5f));
            const float rx_w    = rx + s_scale * (0.42f * warp_a + 0.22f * warp_b + 0.14f * warp_f);
            const float ry_w    = ry + s_scale * (0.42f * warp_b - 0.20f * warp_a + 0.14f * warp_f);
            const float dist_w  = std::sqrt(rx_w * rx_w + ry_w * ry_w) * (ang_a / plan_r);
            const float az_w    = std::atan2(ry_w, rx_w);
            const float harmonic = 1.0f + 0.22f * std::cos(3.0f * az_w + cb.azim_phase)
                                        + 0.14f * std::sin(5.0f * az_w - 0.9f * cb.azim_phase)
                                        + 0.08f * std::cos(7.0f * az_w + 1.4f * cb.azim_phase);
            const float r_norm = (dist_w / cb.radius_rad) * harmonic + 0.14f * warp_f;
            if (r_norm < best_r_norm) {
                best_r_norm = r_norm;
            }
        }

        // 熱融解による不規則崩落境界: 外周ほど氷原・不規則亀裂へ溶け出しシール感を解消
        const float edge_erode = best_r_norm + 0.24f * warp_b + 0.16f * warp_f;
        if (best_r_norm < 1.24f && edge_erode < 1.04f) {
            const float melt_core = 1.0f - smoothstep_l03_p03(0.45f, 1.04f, edge_erode);
            const float r_a = 1.0f - std::abs(fbm_noise_3d_l00_fb(x * 1.4f + 0.3f * warp_a, y * 1.3f, z * 1.4f, 9.5f, 2, seed32 + 131U));
            const float r_b = 1.0f - std::abs(fbm_noise_3d_l00_fb(y * 1.5f, z * 1.4f - 0.3f * warp_b, x * 1.3f, 11.0f, 2, seed32 + 157U));
            const float crack_field = std::max(std::pow(r_a, 1.85f), std::pow(r_b, 1.85f));
            const float tilt_val    = 0.50f + 0.50f * fbm_noise_3d_l00_fb(x, y, z, 20.0f, 2, seed32 + 173U);
            const float raft_raw    = 1.0f - smoothstep_l03_p03(0.32f, 0.72f, crack_field);
            const float is_raft     = std::clamp(raft_raw * (0.35f + 0.65f * tilt_val), 0.0f, 1.0f);

            const float orig_z   = static_cast<float>(ws.elevation_m[i]);
            const float matrix_z = -76.0f + warp_f * 26.0f;
            const float raft_z   = 205.0f + tilt_val * 225.0f;
            const float chaos_z  = matrix_z + (raft_z - matrix_z) * is_raft;
            const float blended  = orig_z + (chaos_z - orig_z) * melt_core;

            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::lround(blended)), -1600, 2250));
            ws.biome_id[i]    = sheet.id_congealed_chaos_terrain; // [ID 26]
            ws.moisture_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::lround(20.0f + is_raft * 232.0f)), 0, 255));
            const float heat_u = (85.0f + melt_core * 85.0f) * (1.0f - is_raft * 0.42f);
            ws.volcanic_u8[i]  = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::lround(heat_u)), 0, 255));
        }
    }

    // -------------------------------------------------------------------------
    // 2. 6x4 球面セクタ・トーナメントによる 5..6 個の活性クライオ水蒸気噴出孔選定 [ID 25]
    // -------------------------------------------------------------------------
    struct SectorBestST {
        float   score = -1.0e9f;
        float   x = 0.0f, y = 0.0f, z = 0.0f;
        bool    valid = false;
    };
    std::array<SectorBestST, NUM_SECTORS> sectors{};

    for (size_t i = 0; i < total; ++i) {
        const uint8_t bid = ws.biome_id[i];
        const bool on_fracture = (bid == sheet.id_exposed_ocean_lead || bid == sheet.id_tiger_stripe_fractures);
        if (!on_fracture) {
            continue;
        }
        const float x = ws.nx[i];
        const float y = ws.ny[i];
        const float z = ws.nz[i];
        if (std::abs(y) > 0.90f) {
            continue;
        }

        const float lon_ang = std::atan2(z, x) + PI_VAL;
        const int32_t s_col = std::clamp<int32_t>(static_cast<int32_t>((lon_ang / (2.0f * PI_VAL)) * 6.0f), 0, 5);
        const int32_t s_row = std::clamp<int32_t>(static_cast<int32_t>(((y + 0.90f) / 1.80f) * 4.0f), 0, 3);
        const int32_t s_idx = s_row * 6 + s_col;

        const float jit   = hash_unit_float_l00_fb(static_cast<uint32_t>(i), seed32 + 773U) * 14.0f;
        const float sdf_c = std::max(0.0f, 1.0f - std::abs(static_cast<float>(ws.moisture_u8[i]) - 128.0f) * 0.02f);
        const float score = static_cast<float>(ws.tidal_stress_kpa[i])
                          + ((bid == sheet.id_exposed_ocean_lead) ? 38.0f : 0.0f)
                          + sdf_c * 18.0f
                          + jit;
        if (!sectors[static_cast<size_t>(s_idx)].valid || score > sectors[static_cast<size_t>(s_idx)].score) {
            sectors[static_cast<size_t>(s_idx)] = {score, x, y, z, true};
        }
    }

    std::array<SectorBestST, MAX_VENTS> vents{};
    int32_t num_vents = 0;
    for (int32_t pick = 0; pick < MAX_VENTS; ++pick) {
        int32_t best_s = -1;
        float   best_v = -1.0e9f;
        for (int32_t s = 0; s < NUM_SECTORS; ++s) {
            const SectorBestST& cand = sectors[static_cast<size_t>(s)];
            if (!cand.valid) {
                continue;
            }
            bool far_enough = true;
            for (int32_t p = 0; p < num_vents; ++p) {
                if (angular_dist_unit_sphere_l00_fb(
                        cand.x, cand.y, cand.z,
                        vents[static_cast<size_t>(p)].x,
                        vents[static_cast<size_t>(p)].y,
                        vents[static_cast<size_t>(p)].z) < 0.48f) {
                    far_enough = false;
                    break;
                }
            }
            if (far_enough && cand.score > best_v) {
                best_v = cand.score;
                best_s = s;
            }
        }
        if (best_s < 0) {
            break;
        }
        vents[static_cast<size_t>(num_vents++)] = sectors[static_cast<size_t>(best_s)];
        sectors[static_cast<size_t>(best_s)].valid = false;
    }

    // -------------------------------------------------------------------------
    // 3. プルーム火口 [ID 25] ＋ 広大な氷晶昇華霜フォールアウトハロー焼き付け
    // -------------------------------------------------------------------------
    const float vent_scale = std::clamp(static_cast<float>(sheet.plume_vent_radius_m) / 5000.0f, 0.70f, 1.45f);
    const float core_rad   = 0.032f * vent_scale;
    const float halo_rad   = 0.110f * vent_scale;

    if (num_vents > 0) {
        for (size_t i = 0; i < total; ++i) {
            const float x = ws.nx[i];
            const float y = ws.ny[i];
            const float z = ws.nz[i];

            float min_ang = 10.0f;
            for (int32_t p = 0; p < num_vents; ++p) {
                const SectorBestST& vp = vents[static_cast<size_t>(p)];
                const float dp = x * vp.x + y * vp.y + z * vp.z;
                if (dp < 0.94f) {
                    continue;
                }
                const float ang = std::acos(std::clamp(dp, -1.0f, 1.0f));
                if (ang < min_ang) {
                    min_ang = ang;
                }
            }

            if (min_ang < halo_rad) {
                const float plume_f = fbm_noise_3d_l00_fb(x, y, z, 28.0f, 2, seed32 + 521U);
                const float eff_ang = min_ang * (1.0f + 0.18f * plume_f);
                if (eff_ang <= core_rad) {
                    const float throat_t = 1.0f - smoothstep_l03_p03(0.0f, core_rad, eff_ang);
                    const int32_t vent_z = static_cast<int32_t>(std::lround(-180.0f - throat_t * 190.0f));
                    ws.elevation_m[i]    = static_cast<int16_t>(std::min<int32_t>(ws.elevation_m[i], vent_z));
                    ws.biome_id[i]       = sheet.id_active_vapor_plume_vent; // [ID 25]
                    ws.volcanic_u8[i]    = 248U;
                    ws.sublimation_u8[i] = 252U;
                } else {
                    const float halo_t     = 1.0f - smoothstep_l03_p03(core_rad * 0.85f, halo_rad, eff_ang);
                    const float rim_ramp   = std::exp(-((eff_ang - core_rad * 1.45f) * (eff_ang - core_rad * 1.45f)) / (core_rad * core_rad * 0.45f)) * 75.0f;
                    const int32_t new_z    = static_cast<int32_t>(std::lround(static_cast<float>(ws.elevation_m[i]) + rim_ramp));
                    ws.elevation_m[i]      = static_cast<int16_t>(std::clamp<int32_t>(new_z, -1600, 2250));
                    const int32_t boost    = static_cast<int32_t>(std::lround(115.0f + halo_t * (105.0f + 32.0f * std::max(0.0f, plume_f))));
                    const int32_t merged_sub = std::max<int32_t>(ws.sublimation_u8[i], boost);
                    ws.sublimation_u8[i]   = static_cast<uint8_t>(std::clamp<int32_t>(merged_sub, 0, 245));
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 4. 0m境界の急崖ベンチ緩和 (2パス) ＋ 孤立スパイクダンパ (4パス, 球面論理近傍厳密参照)
    // -------------------------------------------------------------------------
    for (int32_t pass = 0; pass < 2; ++pass) {
        for (int32_t r = 0; r < ih; ++r) {
            for (int32_t c = 0; c < iw; ++c) {
                const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
                const int32_t z0 = static_cast<int32_t>(ws.elevation_m[idx]);
                int32_t n_max = -32700;
                int32_t n_min = +32700;
                int32_t n_cnt = 0;
                for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                    const int32_t nidx = get_sphere_neighbor_index_l00_fb(c, r, d, iw, ih);
                    if (nidx >= 0) {
                        const int32_t nz = static_cast<int32_t>(ws.elevation_m[nidx]);
                        if (nz > n_max) n_max = nz;
                        if (nz < n_min) n_min = nz;
                        ++n_cnt;
                    }
                }
                if (n_cnt > 0) {
                    if (z0 > 0 && n_min <= 0 && (z0 - n_min) > 500) {
                        ws.elevation_m[idx] = static_cast<int16_t>(std::max<int32_t>(12, std::min<int32_t>(z0, n_min + 460)));
                    } else if (z0 <= 0 && n_max > 0 && (n_max - z0) > 520) {
                        ws.elevation_m[idx] = static_cast<int16_t>(std::min<int32_t>(-12, std::max<int32_t>(z0, n_max - 480)));
                    }
                }
            }
        }
    }

    for (int32_t pass = 0; pass < 4; ++pass) {
        for (int32_t r = 0; r < ih; ++r) {
            for (int32_t c = 0; c < iw; ++c) {
                const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
                const int32_t z0 = static_cast<int32_t>(ws.elevation_m[idx]);
                int32_t n_sum = 0;
                int32_t n_max = -32700;
                int32_t n_min = +32700;
                int32_t n_cnt = 0;
                for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                    const int32_t nidx = get_sphere_neighbor_index_l00_fb(c, r, d, iw, ih);
                    if (nidx >= 0) {
                        const int32_t nz = static_cast<int32_t>(ws.elevation_m[nidx]);
                        n_sum += nz;
                        if (nz > n_max) n_max = nz;
                        if (nz < n_min) n_min = nz;
                        ++n_cnt;
                    }
                }
                if (n_cnt > 0) {
                    const int32_t n_mean = n_sum / n_cnt;
                    if (z0 > n_max && (z0 - n_mean) > 760) {
                        ws.elevation_m[idx] = static_cast<int16_t>(std::min<int32_t>(z0, n_mean + 560));
                    } else if (z0 < n_min && (n_mean - z0) > 760) {
                        ws.elevation_m[idx] = static_cast<int16_t>(std::max<int32_t>(z0, n_mean - 560));
                    }
                }
            }
        }
    }

    compute_planetary_slope_permille_l00_fb(ws);
}

#endif // FB_S01_L03_P03_CHAOS_CRYOVENT_HPP
