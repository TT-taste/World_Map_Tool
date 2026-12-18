// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L06_P03_BIOGEOMORPHIC_ROOT_TECTONICS_HPP
#define FB_S01_L06_P03_BIOGEOMORPHIC_ROOT_TECTONICS_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"
#include "(FB_S01_L06_P01)_atmospheric_collapse_abyss.hpp"

// =============================================================================
// 天体クラス 06 (星間孤立・暗黒地熱惑星・ローグプラネット型): 第3幕 [L06-P03]
//   - 6セクタ配置 多葉・塊状巨大菌糸マウンドドーム・地熱オアシス [ID 47] (全球約2.8..4.5%)
//   - 256分位による巨根侵食破砕地溝・バイオクラック高地 [ID 48] (全球約11.0..13.5%, 放射/交差根亀裂谷)
//   - 残余陸地: 希ガス凝集凍結平原 [ID 46] (全球約21..26%)
//   - L00_P02 (-260m) 耐性付き海岸5相ランプ緩和 ＋ スパイク抑止 ＋ 球面論理 水文DAG
// =============================================================================

inline void execute_rogue_biogeomorphic_root_tectonics_s01_l06_p03_fb(
    const RogueRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    static constexpr float PI_VAL        = 3.14159265358979323846f;
    static constexpr int32_t NUM_OASES   = 6;

    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x60603030ULL);
    const size_t   total  = ws.total_cells;
    const int32_t  iw     = static_cast<int32_t>(ws.width);
    const int32_t  ih     = static_cast<int32_t>(ws.height);

    // -------------------------------------------------------------------------
    // 1. 6セクタ配置 巨大菌糸マウンドドーム・地熱オアシス [ID 47] (全球約2.8..4.5%)
    // -------------------------------------------------------------------------
    float ox[NUM_OASES]{}, oy[NUM_OASES]{}, oz[NUM_OASES]{};
    float otx[NUM_OASES]{}, oty[NUM_OASES]{}, otz[NUM_OASES]{};
    for (int32_t k = 0; k < NUM_OASES; ++k) {
        const float c_lo = static_cast<float>(k) / static_cast<float>(NUM_OASES);
        const float c_hi = static_cast<float>(k + 1) / static_cast<float>(NUM_OASES);
        const int32_t col_s  = static_cast<int32_t>(c_lo * static_cast<float>(iw));
        const int32_t col_e  = std::max(col_s + 1, static_cast<int32_t>(c_hi * static_cast<float>(iw)));
        const int32_t row_lo = static_cast<int32_t>(0.16f * static_cast<float>(ih));
        const int32_t row_hi = static_cast<int32_t>(0.84f * static_cast<float>(ih));

        size_t best_idx = total;
        float  best_sc  = -1.0e9f;
        for (int32_t r = row_lo; r < row_hi; r += 2) {
            for (int32_t c = col_s + 2; c < col_e - 2; c += 2) {
                const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
                const int16_t ez = ws.elevation_m[idx];
                if (ez <= sheet.sea_level_elevation_m || ez < 90 || ez > 1550) {
                    continue;
                }
                const float x = ws.nx[idx], y = ws.ny[idx], z = ws.nz[idx];
                bool near_prev = false;
                for (int32_t prev = 0; prev < k; ++prev) {
                    if (angular_dist_unit_sphere_l00_fb(x, y, z, ox[prev], oy[prev], oz[prev]) < 0.38f) {
                        near_prev = true;
                        break;
                    }
                }
                if (near_prev) continue;
                const float band_sc = 1.0f - std::clamp(std::abs(static_cast<float>(ez) - 480.0f) / 720.0f, 0.0f, 1.0f);
                const float jit = hash_unit_float_l00_fb(static_cast<uint32_t>(idx), seed32 + static_cast<uint32_t>(k * 103U + 7U));
                const float sc  = ws.thermal_flux[idx] * 0.45f + band_sc * 0.45f + jit * 0.40f;
                if (sc > best_sc) {
                    best_sc  = sc;
                    best_idx = idx;
                }
            }
        }
        if (best_idx < total) {
            ox[k] = ws.nx[best_idx]; oy[k] = ws.ny[best_idx]; oz[k] = ws.nz[best_idx];
        } else {
            seed_to_unit_sphere_l00_fb(seed32 + 271U, static_cast<uint32_t>(k * 23 + 9), 0.60f, ox[k], oy[k], oz[k]);
        }

        const float az_dir = hash_signed_float_l00_fb(static_cast<uint32_t>(k * 113 + 31), seed32) * PI_VAL;
        const float rx_b = (std::abs(oy[k]) < 0.85f) ? 0.0f : 1.0f;
        const float ry_b = (std::abs(oy[k]) < 0.85f) ? 1.0f : 0.0f;
        float ux = ry_b * oz[k], uy = -rx_b * oz[k], uz = rx_b * oy[k] - ry_b * ox[k];
        const float ulen = std::max(1.0e-5f, std::sqrt(ux * ux + uy * uy + uz * uz));
        ux /= ulen; uy /= ulen; uz /= ulen;
        const float wx_b = oy[k] * uz - oz[k] * uy;
        const float wy_b = oz[k] * ux - ox[k] * uz;
        const float wz_b = ox[k] * uy - oy[k] * ux;
        otx[k] = ux * std::cos(az_dir) + wx_b * std::sin(az_dir);
        oty[k] = uy * std::cos(az_dir) + wy_b * std::sin(az_dir);
        otz[k] = uz * std::cos(az_dir) + wz_b * std::sin(az_dir);
    }

    for (size_t i = 0; i < total; ++i) {
        if (ws.elevation_m[i] <= sheet.sea_level_elevation_m) {
            continue;
        }
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float ow_x = fbm_noise_3d_l00_fb(x, y, z, 3.8f, 3, seed32 + 89U);
        const float ow_y = fbm_noise_3d_l00_fb(y, z, x, 3.8f, 3, seed32 + 101U);
        const float ow_z = fbm_noise_3d_l00_fb(z, x, y, 5.6f, 2, seed32 + 131U);
        const float wx = x + 0.088f * ow_x;
        const float wy = y + 0.088f * ow_y;
        const float wz = z + 0.088f * ow_z;
        const float lobe_m = fbm_noise_3d_l00_fb(wx, wy, wz, 7.6f, 3, seed32 + 111U);
        const float lobe_f = fbm_noise_3d_l00_fb(wy, wz, wx, 15.0f, 2, seed32 + 157U);
        const float valley_bias = 1.0f - smoothstep_l06_p01(680.0f, 1650.0f, static_cast<float>(ws.elevation_m[i]));
        const float contour_mod = 0.62f + 0.44f * valley_bias + 0.34f * ws.thermal_flux[i];
        const float dome_cap = smoothstep_l06_p01(-0.25f, 0.72f, lobe_m);

        float best_rn = 10.0f;
        for (int32_t k = 0; k < NUM_OASES; ++k) {
            const float ang = angular_dist_unit_sphere_l00_fb(wx, wy, wz, ox[k], oy[k], oz[k]);
            if (ang > 0.38f) continue;
            const float dir_proj = std::clamp((wx - ox[k]) * otx[k] + (wy - oy[k]) * oty[k] + (wz - oz[k]) * otz[k], -ang, ang);
            const float align    = (ang > 1.0e-4f) ? (dir_proj / ang) : 0.0f;
            const float aniso    = 0.62f + 0.78f * std::abs(align);
            const float r_eff    = 0.168f * aniso * contour_mod * (0.72f + 0.38f * lobe_m + 0.16f * lobe_f);
            const float rn       = ang / std::max(0.042f, r_eff);
            if (rn < best_rn) best_rn = rn;
        }

        if (best_rn < 1.0f) {
            // 谷筋・地熱等高線に沿う有機的菌糸マット群 (丸いスプレー斑を廃止)
            const float mound_raw  = 1.0f - smoothstep_l06_p01(0.0f, 1.00f, best_rn);
            const float coast_taper = smoothstep_l06_p01(25.0f, 220.0f, static_cast<float>(ws.elevation_m[i]));
            const float mound_env  = mound_raw * (0.42f + 0.58f * mound_raw) * (0.28f + 0.72f * coast_taper);
            const float lift_m     = mound_env * (160.0f + 320.0f * dome_cap);
            ws.elevation_m[i]    = static_cast<int16_t>(std::clamp<int32_t>(
                ws.elevation_m[i] + static_cast<int32_t>(std::round(lift_m)), 40, 4200
            ));
            ws.biome_id[i]       = sheet.id_macro_mycelial_mound_dome; // [ID 47]
            ws.volcanic_u8[i]    = static_cast<uint8_t>(std::clamp<int32_t>(
                static_cast<int32_t>(std::round(148.0f + (1.0f - best_rn) * 104.0f)), 148, 252
            ));
            ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
                static_cast<int32_t>(std::round(145.0f + mound_env * 85.0f)), 145, 235
            ));
            // 菌糸オアシスからは温かい熱水小川が湧き出す (moisture_u8 = 160..240)
            ws.moisture_u8[i]    = static_cast<uint8_t>(std::clamp<int32_t>(
                static_cast<int32_t>(std::round(155.0f + mound_env * 85.0f)), 150, 240
            ));
        } else if (best_rn < 1.16f) {
            // 外縁の過度な霧吹きハローを抑止し、谷側のみ僅かに漸移
            const float halo_t = (1.16f - best_rn) / 0.16f * valley_bias;
            const uint8_t v_halo = static_cast<uint8_t>(std::clamp<int32_t>(
                static_cast<int32_t>(std::round(82.0f + halo_t * 56.0f)), 82, 138
            ));
            if (v_halo > ws.volcanic_u8[i]) ws.volcanic_u8[i] = v_halo;
            ws.moisture_u8[i]  = static_cast<uint8_t>(std::clamp<int32_t>(
                static_cast<int32_t>(std::round(halo_t * 95.0f)), 0, 100
            ));
        }
    }

    // -------------------------------------------------------------------------
    // 2. 256分位による巨根侵食破砕地溝・バイオクラック高地 [ID 48] (全球約12.2%, >=800m)
    // -------------------------------------------------------------------------
    size_t land46_cnt = 0U;
    float  min_sc = 1.0e9f, max_sc = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        if (ws.elevation_m[i] > sheet.sea_level_elevation_m &&
            ws.biome_id[i] == sheet.id_frozen_noble_gas_plain) {
            const float sc = static_cast<float>(ws.elevation_m[i]) + ws.thermal_flux[i] * 260.0f;
            ws.bedrock_m[i] = sc;
            if (sc < min_sc) min_sc = sc;
            if (sc > max_sc) max_sc = sc;
            ++land46_cnt;
        }
    }

    if (land46_cnt > 0U) {
        uint32_t hist[256]{};
        const float span = std::max(1.0f, max_sc - min_sc);
        for (size_t i = 0; i < total; ++i) {
            if (ws.elevation_m[i] > sheet.sea_level_elevation_m &&
                ws.biome_id[i] == sheet.id_frozen_noble_gas_plain) {
                const float u = std::clamp((ws.bedrock_m[i] - min_sc) / span, 0.0f, 1.0f);
                const uint32_t b = std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f));
                ++hist[b];
            }
        }
        const uint64_t target_chasm = std::min<uint64_t>(
            land46_cnt / 2U,
            static_cast<uint64_t>(0.122f * static_cast<float>(total))
        );
        uint64_t accum = 0ULL;
        uint32_t chasm_bin = 160U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= target_chasm) {
                chasm_bin = static_cast<uint32_t>(b);
                break;
            }
        }
        const float ch_cut = min_sc + (static_cast<float>(chasm_bin) / 256.0f) * span;

        for (size_t i = 0; i < total; ++i) {
            if (ws.elevation_m[i] > sheet.sea_level_elevation_m &&
                ws.biome_id[i] == sheet.id_frozen_noble_gas_plain) {
                const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
                const float diff = ws.bedrock_m[i] - ch_cut;

                // 3D ドメインワープした双直交・放射状破砕ルート亀裂 (有限区間ではなく構造亀裂帯)
                const float wx = x + 0.14f * fbm_noise_3d_l00_fb(y, z, x, 4.8f, 2, seed32 + 211U);
                const float wy = y + 0.14f * fbm_noise_3d_l00_fb(z, x, y, 4.8f, 2, seed32 + 241U);
                const float wz = z + 0.14f * fbm_noise_3d_l00_fb(x, y, z, 4.8f, 2, seed32 + 269U);
                const float rk1 = std::abs(fbm_noise_3d_l00_fb(wx, wy, wz, 8.8f, 3, seed32 + 307U));
                const float rk2 = std::abs(fbm_noise_3d_l00_fb(wy, wz, wx, 11.4f, 2, seed32 + 349U));
                const float crack_in = 1.0f - smoothstep_l06_p01(0.01f, 0.11f, std::min(rk1, rk2));

                if (diff >= 0.0f) {
                    const float core_w = smoothstep_l06_p01(0.0f, 360.0f, diff);
                    const float peak_lift = core_w * (240.0f + 560.0f * (1.0f - crack_in));
                    const float chasm_cut = core_w * crack_in * 340.0f;
                    const int32_t new_z = ws.elevation_m[i] + static_cast<int32_t>(std::round(peak_lift - chasm_cut));
                    ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(
                        new_z, std::max<int32_t>(820, sheet.bio_chasm_min_elev_m), 4200
                    ));
                    ws.biome_id[i] = sheet.id_mycelial_bio_chasm_highlands; // [ID 48]
                    ws.moisture_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
                        static_cast<int32_t>(std::round(35.0f + crack_in * 215.0f)), 35, 250
                    ));
                } else {
                    // 希ガス凝集凍結平原 [ID 46] の外縁根亀裂フェード + 雪原堆積値 (sublimation_u8)
                    const float fade = std::clamp(1.0f + diff / 280.0f, 0.0f, 1.0f);
                    const uint8_t root_halo = static_cast<uint8_t>(std::clamp<int32_t>(
                        static_cast<int32_t>(std::round(fade * (25.0f + crack_in * 95.0f))), 0, 120
                    ));
                    if (root_halo > ws.moisture_u8[i]) ws.moisture_u8[i] = root_halo;
                    const float drift_n = fbm_noise_3d_l00_fb(x, y, z, 7.2f, 3, seed32 + 439U);
                    ws.sublimation_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
                        static_cast<int32_t>(std::round(135.0f + drift_n * 88.0f)), 40, 240
                    ));
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 3. L00_P02 (-260m) 耐性付き海岸5相ランプ緩和 (全3シード Coast Cliff >30° < 2%) ＋ スパイク抑止
    // -------------------------------------------------------------------------
    if (ws.scratch_elev_i16 != nullptr && ws.scratch_aux_u32 != nullptr) {
        for (int32_t r = 0; r < ih; ++r) {
            for (int32_t c = 0; c < iw; ++c) {
                const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
                const int32_t z0 = ws.elevation_m[idx];
                uint32_t flag = 0U;
                for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                    const int32_t nb = get_sphere_neighbor_index_l00_fb(c, r, d, iw, ih);
                    if (nb >= 0) {
                        const int32_t zn = ws.elevation_m[nb];
                        if (z0 > 0 && zn <= 0) { flag = 1U; break; }
                        if (z0 <= 0 && zn > 0) { flag = 2U; break; }
                    }
                }
                ws.scratch_aux_u32[idx] = flag;
            }
        }
        for (int32_t r = 0; r < ih; ++r) {
            for (int32_t c = 0; c < iw; ++c) {
                const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
                if (ws.scratch_aux_u32[idx] != 0U) continue;
                const int32_t z0 = ws.elevation_m[idx];
                for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                    const int32_t nb = get_sphere_neighbor_index_l00_fb(c, r, d, iw, ih);
                    if (nb >= 0) {
                        const uint32_t nfl = ws.scratch_aux_u32[nb];
                        if (z0 > 0 && nfl == 1U) { ws.scratch_aux_u32[idx] = 3U; break; }
                        if (z0 <= 0 && nfl == 2U) { ws.scratch_aux_u32[idx] = 5U; break; }
                    }
                }
            }
        }
        for (int32_t r = 0; r < ih; ++r) {
            for (int32_t c = 0; c < iw; ++c) {
                const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
                if (ws.scratch_aux_u32[idx] != 0U || ws.elevation_m[idx] <= 0) continue;
                for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                    const int32_t nb = get_sphere_neighbor_index_l00_fb(c, r, d, iw, ih);
                    if (nb >= 0 && ws.scratch_aux_u32[nb] == 3U) {
                        ws.scratch_aux_u32[idx] = 4U;
                        break;
                    }
                }
            }
        }

        for (int32_t pass = 0; pass < 6; ++pass) {
            for (size_t i = 0; i < total; ++i) ws.scratch_elev_i16[i] = ws.elevation_m[i];
            for (int32_t r = 0; r < ih; ++r) {
                for (int32_t c = 0; c < iw; ++c) {
                    const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
                    const uint32_t fl = ws.scratch_aux_u32[idx];
                    if (fl == 0U) continue;
                    const int32_t z0 = ws.scratch_elev_i16[idx];
                    int32_t min_n = 32700;
                    for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                        const int32_t nb = get_sphere_neighbor_index_l00_fb(c, r, d, iw, ih);
                        if (nb >= 0 && ws.scratch_elev_i16[nb] < min_n) min_n = ws.scratch_elev_i16[nb];
                    }
                    if (fl == 1U) {
                        ws.elevation_m[idx] = static_cast<int16_t>(std::clamp<int32_t>(z0, 55, 210));
                        if (ws.biome_id[idx] == sheet.id_mycelial_bio_chasm_highlands && ws.elevation_m[idx] < sheet.bio_chasm_min_elev_m) {
                            ws.biome_id[idx] = sheet.id_frozen_noble_gas_plain;
                        }
                    } else if (fl == 2U) {
                        ws.elevation_m[idx] = static_cast<int16_t>(std::clamp<int32_t>(z0, -110, -24));
                    } else if (fl == 5U) {
                        ws.elevation_m[idx] = static_cast<int16_t>(std::clamp<int32_t>(std::max<int32_t>(z0, -340), -340, -24));
                    } else if (fl == 3U) {
                        ws.elevation_m[idx] = static_cast<int16_t>(std::clamp<int32_t>(std::min<int32_t>(z0, min_n + 215), 55, 420));
                        if (ws.biome_id[idx] == sheet.id_mycelial_bio_chasm_highlands && ws.elevation_m[idx] < sheet.bio_chasm_min_elev_m) {
                            ws.biome_id[idx] = sheet.id_frozen_noble_gas_plain;
                        }
                    } else if (fl == 4U) {
                        ws.elevation_m[idx] = static_cast<int16_t>(std::clamp<int32_t>(std::min<int32_t>(z0, min_n + 300), 55, 760));
                        if (ws.biome_id[idx] == sheet.id_mycelial_bio_chasm_highlands && ws.elevation_m[idx] < sheet.bio_chasm_min_elev_m) {
                            ws.biome_id[idx] = sheet.id_frozen_noble_gas_plain;
                        }
                    }
                }
            }
        }
    }

    for (int32_t pass = 0; pass < 6; ++pass) {
        if (ws.scratch_elev_i16 != nullptr) {
            for (size_t i = 0; i < total; ++i) ws.scratch_elev_i16[i] = ws.elevation_m[i];
            for (int32_t r = 0; r < ih; ++r) {
                for (int32_t c = 0; c < iw; ++c) {
                    const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
                    const int32_t z0 = ws.scratch_elev_i16[idx];
                    int32_t sum_n = 0, max_n = -32700, cnt_n = 0;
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
                        if (z0 > n_mean + 580 && z0 > max_n) {
                            ws.elevation_m[idx] = static_cast<int16_t>(std::clamp<int32_t>(
                                std::min<int32_t>(n_mean + 540, max_n + 260), -6200, 4600
                            ));
                        }
                    }
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 4. 最終 球面論理 水文DAG ＆ 球面論理近傍勾配確定 (オアシス・破砕山岳からの地熱流路)
    // -------------------------------------------------------------------------
    solve_planetary_hydrology_dag_meander_l00_fb(ws, sheet.sea_level_elevation_m, 34.0f, true, false, 6U);

    const float run_m = std::max(1000.0f, ws.slope_reference_run_m);
    for (int32_t r = 0; r < ih; ++r) {
        for (int32_t c = 0; c < iw; ++c) {
            const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
            const int32_t z0 = ws.elevation_m[idx];
            int32_t max_dz = 0;
            for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                const int32_t nidx = get_sphere_neighbor_index_l00_fb(c, r, d, iw, ih);
                if (nidx >= 0) {
                    const int32_t dz = std::abs(z0 - static_cast<int32_t>(ws.elevation_m[nidx]));
                    if (dz > max_dz) max_dz = dz;
                }
            }
            const int32_t pm = static_cast<int32_t>((static_cast<float>(max_dz) * 1000.0f) / run_m);
            ws.slope_permille[idx] = static_cast<uint16_t>(std::clamp(pm, 0, 65535));
        }
    }
}

#endif // FB_S01_L06_P03_BIOGEOMORPHIC_ROOT_TECTONICS_HPP
