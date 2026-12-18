// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L04_P03_METHANE_FLUVIAL_CRYOVOLCANO_HPP
#define FB_S01_L04_P03_METHANE_FLUVIAL_CRYOVOLCANO_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 04 (炭化水素流体惑星・タイタン型): 第3幕 [L04-P03] (Cycle 2 立体造形)
//   メタン豪雨による V字峡谷水文DAG [ID 29] + 3D彫刻型迷路カルスト [ID 30] + 多葉氷火山 [ID 34]
// =============================================================================

inline float smoothstep_l04_p03(float e0, float e1, float x) noexcept {
    if (e1 <= e0) {
        return (x >= e1) ? 1.0f : 0.0f;
    }
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline void execute_titan_methane_fluvial_cryovolcano_s01_l04_p03_fb(
    const TitanRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    static constexpr int32_t NUM_CRYO_VENTS = 5;

    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x40403030ULL);
    const size_t   total  = ws.total_cells;
    const int32_t  iw     = static_cast<int32_t>(ws.width);
    const int32_t  ih     = static_cast<int32_t>(ws.height);

    // 1. 事前水文DAGによる自然なV字河川谷彫琢
    solve_planetary_hydrology_dag_meander_l00_fb(
        ws, sheet.sea_level_elevation_m, static_cast<float>(sheet.river_flow_min), true, false, 4U
    );
    const float pre_thresh = std::max(1.0f, ws.hydrology_flow_threshold);
    for (size_t i = 0; i < total; ++i) {
        const int16_t z = ws.elevation_m[i];
        if (z <= 24 || ws.flow_accum[i] < pre_thresh) {
            continue;
        }
        const float q_ratio = ws.flow_accum[i] / pre_thresh;
        const float depth_f = std::clamp(32.0f + 22.0f * std::log2(std::max(1.0f, q_ratio)), 32.0f, 165.0f)
                            * smoothstep_l04_p03(24.0f, 185.0f, static_cast<float>(z));
        ws.elevation_m[i] = static_cast<int16_t>(std::max<int32_t>(14, static_cast<int32_t>(z) - static_cast<int32_t>(std::round(depth_f))));
    }

    // 2. 不定形迷路カルスト台地 (ID 30: 大陸北端張り付き＆円形スタンプを廃し中低緯度低地に異方性配置)
    static constexpr int32_t NUM_KARST = 6;
    float kx[NUM_KARST]{}, ky[NUM_KARST]{}, kz[NUM_KARST]{};
    float kux[NUM_KARST]{}, kuy[NUM_KARST]{}, kuz[NUM_KARST]{};
    float kvx[NUM_KARST]{}, kvy[NUM_KARST]{}, kvz[NUM_KARST]{};
    float krx[NUM_KARST]{}, kry[NUM_KARST]{}, kph[NUM_KARST]{};
    for (int32_t k = 0; k < NUM_KARST; ++k) {
        const uint32_t hk = static_cast<uint32_t>(k * 89 + 47);
        const float u_k = hash_signed_float_l00_fb(hk, seed32 + 71U) * 0.72f;
        const float lon_k = hash_signed_float_l00_fb(hk + 11U, seed32 + 193U) * 3.14159265f;
        const float rxy_k = std::sqrt(std::max(0.0f, 1.0f - u_k * u_k));
        kx[k] = rxy_k * std::cos(lon_k);
        ky[k] = u_k;
        kz[k] = rxy_k * std::sin(lon_k);
        const float rx0 = (std::abs(ky[k]) < 0.85f) ? 0.0f : 1.0f;
        const float ry0 = (std::abs(ky[k]) < 0.85f) ? 1.0f : 0.0f;
        float ux = ry0 * kz[k], uy = -rx0 * kz[k], uz = rx0 * ky[k] - ry0 * kx[k];
        const float ulen = std::max(1.0e-5f, std::sqrt(ux * ux + uy * uy + uz * uz));
        kux[k] = ux / ulen; kuy[k] = uy / ulen; kuz[k] = uz / ulen;
        kvx[k] = ky[k] * kuz[k] - kz[k] * kuy[k];
        kvy[k] = kz[k] * kux[k] - kx[k] * kuz[k];
        kvz[k] = kx[k] * kuy[k] - ky[k] * kux[k];
        const float asp = 1.45f + 0.85f * hash_unit_float_l00_fb(hk + 23U, seed32);
        const float base_r = 0.220f + 0.075f * hash_unit_float_l00_fb(hk + 31U, seed32);
        krx[k] = base_r * asp;
        kry[k] = base_r / std::sqrt(asp);
        kph[k] = hash_unit_float_l00_fb(hk + 41U, seed32) * 6.2831853f;
    }

    for (size_t i = 0; i < total; ++i) {
        if (ws.elevation_m[i] <= sheet.sea_level_elevation_m) {
            continue;
        }
        if (ws.biome_id[i] == sheet.id_organic_evaporite_playa ||
            ws.biome_id[i] == sheet.id_water_ice_bedrock_highlands) {
            continue;
        }
        const int16_t z = ws.elevation_m[i];
        const float x = ws.nx[i];
        const float y = ws.ny[i];
        const float z_ax = ws.nz[i];
        const float karst_edge_n = fbm_noise_3d_l00_fb(x, y, z_ax, 5.4f, 3, seed32 + 71U);
        const float karst_warp_b = fbm_noise_3d_l00_fb(y, z_ax, x, 8.2f, 2, seed32 + 113U);

        bool in_karst = false;
        for (int32_t k = 0; k < NUM_KARST; ++k) {
            const float dp = x * kx[k] + y * ky[k] + z_ax * kz[k];
            if (dp < 0.45f) {
                continue;
            }
            const float lu = x * kux[k] + y * kuy[k] + z_ax * kuz[k];
            const float lv = x * kvx[k] + y * kvy[k] + z_ax * kvz[k];
            const float ang = std::acos(std::clamp(dp, -1.0f, 1.0f));
            const float pl  = std::max(1.0e-5f, std::sqrt(lu * lu + lv * lv));
            const float ex  = (lu * ang / pl) / krx[k];
            const float ey  = (lv * ang / pl) / kry[k];
            const float az  = std::atan2(ey, ex);
            const float bay = 1.0f + 0.30f * std::cos(2.0f * az + kph[k])
                                   + 0.22f * std::sin(3.0f * az - kph[k])
                                   + 0.14f * std::cos(5.0f * az);
            const float ang_w = std::sqrt(ex * ex + ey * ey) / (bay * (1.0f + 0.36f * karst_edge_n + 0.16f * karst_warp_b));
            if (ang_w < 1.0f) {
                in_karst = true;
                break;
            }
        }

        if (in_karst) {
            const float wx = x + 0.14f * fbm_noise_3d_l00_fb(y, z_ax, x, 4.5f, 2, seed32 + 131U);
            const float wy = y + 0.14f * fbm_noise_3d_l00_fb(z_ax, x, y, 4.5f, 2, seed32 + 149U);
            const float wz = z_ax + 0.14f * fbm_noise_3d_l00_fb(x, z_ax, y, 4.5f, 2, seed32 + 167U);
            const float c1 = std::abs(fbm_noise_3d_l00_fb(wx, wy, wz, 10.5f, 2, seed32 + 211U));
            const float c2 = std::abs(fbm_noise_3d_l00_fb(wy, wz, wx, 13.2f, 2, seed32 + 241U));
            const float slot = 1.0f - std::clamp(std::min(c1, c2) / 0.28f, 0.0f, 1.0f);
            const float dz_karst = (1.0f - slot) * 145.0f - slot * 160.0f;
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(
                static_cast<int32_t>(z) + static_cast<int32_t>(std::round(dz_karst)),
                25, 1600
            ));
            ws.biome_id[i] = sheet.id_labyrinth_karst_plateau;
            ws.sublimation_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(24.0f + slot * 216.0f)), 24, 240));
        }
    }

    // 3. 5個のソトラ・パテラ型クライオ氷火山複合体 [ID 34]
    //    丸シール感を排除するため、山麓断層帯寄り (260..950m) にも配置し、長大な異方性溶岩舌ローブを形成
    float vx[NUM_CRYO_VENTS]{}, vy[NUM_CRYO_VENTS]{}, vz[NUM_CRYO_VENTS]{};
    float vtx[NUM_CRYO_VENTS]{}, vty[NUM_CRYO_VENTS]{}, vtz[NUM_CRYO_VENTS]{};
    for (int32_t v = 0; v < NUM_CRYO_VENTS; ++v) {
        const float c_lo = static_cast<float>(v) / static_cast<float>(NUM_CRYO_VENTS);
        const float c_hi = static_cast<float>(v + 1) / static_cast<float>(NUM_CRYO_VENTS);
        const int32_t col_start = static_cast<int32_t>(c_lo * static_cast<float>(iw));
        const int32_t col_end   = std::max(col_start + 1, static_cast<int32_t>(c_hi * static_cast<float>(iw)));
        const int32_t row_lo    = static_cast<int32_t>(0.24f * static_cast<float>(ih));
        const int32_t row_hi    = static_cast<int32_t>(0.76f * static_cast<float>(ih));

        size_t best_idx = total;
        float  best_score = -1.0e9f;
        for (int32_t r = row_lo; r < row_hi; r += 2) {
            for (int32_t c = col_start + 4; c < col_end - 4; c += 2) {
                const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
                const int16_t ez = ws.elevation_m[idx];
                if (ez < 190) {
                    continue;
                }
                const float pref_band = 1.0f - std::clamp(std::abs(static_cast<float>(ez) - 520.0f) / 720.0f, 0.0f, 1.0f);
                const float jitter = hash_unit_float_l00_fb(static_cast<uint32_t>(idx), seed32 + static_cast<uint32_t>(v * 97U)) * 0.45f;
                const float sc = pref_band + jitter;
                if (sc > best_score) {
                    best_score = sc;
                    best_idx = idx;
                }
            }
        }
        if (best_idx < total) {
            vx[v] = ws.nx[best_idx];
            vy[v] = ws.ny[best_idx];
            vz[v] = ws.nz[best_idx];
        } else {
            seed_to_unit_sphere_l00_fb(seed32, static_cast<uint32_t>(v + 7), 0.55f, vx[v], vy[v], vz[v]);
        }
        // 非対称溶岩ローブ流出方向の単位接ベクトル
        const float az_dir = hash_signed_float_l00_fb(static_cast<uint32_t>(v * 113 + 17), seed32) * 3.14159265f;
        float rx_b = (std::abs(vy[v]) < 0.85f) ? 0.0f : 1.0f;
        float ry_b = (std::abs(vy[v]) < 0.85f) ? 1.0f : 0.0f;
        float ux = ry_b * vz[v], uy = -rx_b * vz[v], uz = rx_b * vy[v] - ry_b * vx[v];
        const float ulen = std::max(1.0e-5f, std::sqrt(ux * ux + uy * uy + uz * uz));
        ux /= ulen; uy /= ulen; uz /= ulen;
        const float wx_b = vy[v] * uz - vz[v] * uy;
        const float wy_b = vz[v] * ux - vx[v] * uz;
        const float wz_b = vx[v] * uy - vy[v] * ux;
        vtx[v] = ux * std::cos(az_dir) + wx_b * std::sin(az_dir);
        vty[v] = uy * std::cos(az_dir) + wy_b * std::sin(az_dir);
        vtz[v] = uz * std::cos(az_dir) + wz_b * std::sin(az_dir);
    }

    for (size_t i = 0; i < total; ++i) {
        if (ws.elevation_m[i] <= 30) {
            continue;
        }
        const float x = ws.nx[i];
        const float y = ws.ny[i];
        const float z_ax = ws.nz[i];
        const float lobe_m = fbm_noise_3d_l00_fb(x, y, z_ax, 9.5f, 3, seed32 + 317U);
        const float lobe_f = fbm_noise_3d_l00_fb(y, z_ax, x, 19.0f, 2, seed32 + 401U);

        for (int32_t v = 0; v < NUM_CRYO_VENTS; ++v) {
            const float ang = angular_dist_unit_sphere_l00_fb(x, y, z_ax, vx[v], vy[v], vz[v]);
            if (ang > 0.20f) {
                continue;
            }
            const float dir_proj = std::clamp((x - vx[v]) * vtx[v] + (y - vy[v]) * vty[v] + (z_ax - vz[v]) * vtz[v], -ang, ang);
            const float align    = (ang > 1.0e-4f) ? (dir_proj / ang) : 0.0f;
            // カルデラ火道＋長大な分岐アンモニア溶岩舌 (真円にならない異方性形状)
            const float reach    = 0.105f * (0.68f + 0.56f * std::max(0.0f, align) + 0.44f * lobe_m + 0.22f * lobe_f);
            const float ang_warp = ang / std::max(0.032f, reach);
            if (ang_warp < 1.0f) {
                const float cald  = (ang < 0.022f) ? -380.0f * (1.0f - ang / 0.022f) : 0.0f;
                const float dome  = 860.0f * std::exp(-(ang * ang) / 0.0012f);
                const float apron = 240.0f * (1.0f - smoothstep_l04_p03(0.42f, 1.0f, ang_warp));
                const int32_t z_old = ws.elevation_m[i];
                const int32_t z_new = std::clamp<int32_t>(
                    z_old + static_cast<int32_t>(std::round(dome + apron + cald)),
                    55, 2750
                );
                ws.elevation_m[i]    = static_cast<int16_t>(z_new);
                ws.biome_id[i]       = sheet.id_cryovolcanic_outflow_plain;
                ws.sublimation_u8[i] = 0U;
                const int32_t vol_v  = static_cast<int32_t>(std::round(115.0f + (1.0f - ang_warp) * 135.0f));
                ws.volcanic_u8[i]    = static_cast<uint8_t>(std::clamp(vol_v, 115, 250));
                break;
            }
        }
    }

    // 4. 水際段差緩和 (2回) ＋ 孤立 1 セルスパイク抑止 (4回)
    for (int32_t pass = 0; pass < 2; ++pass) {
        if (ws.scratch_elev_i16 != nullptr) {
            for (size_t i = 0; i < total; ++i) {
                ws.scratch_elev_i16[i] = ws.elevation_m[i];
            }
            for (int32_t r = 0; r < ih; ++r) {
                for (int32_t c = 0; c < iw; ++c) {
                    const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
                    const int32_t z0 = ws.scratch_elev_i16[idx];
                    bool adj_opposite = false;
                    int32_t sum_same = z0;
                    int32_t cnt_same = 1;
                    for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                        const int32_t nb = get_sphere_neighbor_index_l00_fb(c, r, d, iw, ih);
                        if (nb >= 0) {
                            const int32_t zn = ws.scratch_elev_i16[nb];
                            if ((z0 > 0 && zn <= 0) || (z0 <= 0 && zn > 0)) {
                                adj_opposite = true;
                            } else {
                                sum_same += zn;
                                ++cnt_same;
                            }
                        }
                    }
                    if (adj_opposite) {
                        if (z0 > 0 && z0 > 135) {
                            const int32_t avg = sum_same / cnt_same;
                            ws.elevation_m[idx] = static_cast<int16_t>(std::clamp<int32_t>(
                                std::min<int32_t>(z0, 125 + (avg - 125) / 2), 18, 220
                            ));
                        } else if (z0 <= 0 && z0 < -140) {
                            ws.elevation_m[idx] = static_cast<int16_t>(std::clamp<int32_t>(
                                -125 + (z0 + 125) / 3, -320, -18
                            ));
                        }
                    }
                }
            }
        }
    }

    for (int32_t pass = 0; pass < 4; ++pass) {
        if (ws.scratch_elev_i16 != nullptr) {
            for (size_t i = 0; i < total; ++i) {
                ws.scratch_elev_i16[i] = ws.elevation_m[i];
            }
            for (int32_t r = 0; r < ih; ++r) {
                for (int32_t c = 0; c < iw; ++c) {
                    const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
                    const int32_t z0 = ws.scratch_elev_i16[idx];
                    int32_t sum_n = 0;
                    int32_t max_n = -32700;
                    int32_t cnt_n = 0;
                    for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                        const int32_t nb = get_sphere_neighbor_index_l00_fb(c, r, d, iw, ih);
                        if (nb >= 0) {
                            const int32_t zn = ws.scratch_elev_i16[nb];
                            sum_n += zn;
                            if (zn > max_n) max_n = zn;
                            ++cnt_n;
                        }
                    }
                    if (cnt_n > 0) {
                        const int32_t n_mean = sum_n / cnt_n;
                        if (z0 > n_mean + 680 && z0 > max_n) {
                            ws.elevation_m[idx] = static_cast<int16_t>(std::clamp<int32_t>(
                                (z0 + max_n * 2) / 3, -780, 2750
                            ));
                        }
                    }
                }
            }
        }
    }

    // 5. 河川谷刻み込み＋最終標高確定後に 球面論理 水文DAG を再構築して ID 29 の純粋水文DAGを確定する
    carve_river_channels_l00_fb(ws, sheet.sea_level_elevation_m, 4U, 28.0f);
    solve_planetary_hydrology_dag_meander_l00_fb(
        ws, sheet.sea_level_elevation_m, static_cast<float>(sheet.river_flow_min), true, false, 4U
    );
    const float post_thresh = std::max(1.0f, ws.hydrology_flow_threshold);
    for (size_t i = 0; i < total; ++i) {
        const int16_t z = ws.elevation_m[i];
        if (z <= sheet.sea_level_elevation_m) {
            ws.biome_id[i] = sheet.id_liquid_hydrocarbon_sea;
            continue;
        }
        if (ws.flow_accum[i] >= post_thresh) {
            if (!(ws.biome_id[i] == sheet.id_cryovolcanic_outflow_plain && ws.volcanic_u8[i] >= 195U)) {
                ws.biome_id[i] = sheet.id_methane_fluvial_network;
            }
        }
    }

    // 6. 最終 球面論理近傍勾配確定
    compute_planetary_slope_permille_l00_fb(ws);
    (void)iw;
    (void)ih;
}

#endif // FB_S01_L04_P03_METHANE_FLUVIAL_CRYOVOLCANO_HPP
