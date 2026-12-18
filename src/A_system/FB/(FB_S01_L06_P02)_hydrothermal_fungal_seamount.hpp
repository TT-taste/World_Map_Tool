// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L06_P02_HYDROTHERMAL_FUNGAL_SEAMOUNT_HPP
#define FB_S01_L06_P02_HYDROTHERMAL_FUNGAL_SEAMOUNT_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"
#include "(FB_S01_L06_P01)_atmospheric_collapse_abyss.hpp"

// =============================================================================
// 天体クラス 06 (星間孤立・暗黒地熱惑星・ローグプラネット型): 第2幕 [L06-P02]
//   - 7セクタ深海熱水チムニー鉱塔原 [ID 44] (全球約1.0..1.7%, 深海底 <= -1,000m)
//   - 周囲を取り巻く生体石灰化キノコ海山・発光バイオリーフ [ID 43] (全球約6.5..9.0%, -780..-55m)
//   - 256分位ヒストグラムによる菌糸バインディング結氷殻 [ID 45] (全球約11.5..13.5%, Voronoi F2-F1圧氷脈)
// =============================================================================

inline float voronoi_edge_3d_l06_p02(
    float px,
    float py,
    float pz,
    uint32_t seed32
) noexcept {
    const int32_t ix = static_cast<int32_t>(std::floor(px));
    const int32_t iy = static_cast<int32_t>(std::floor(py));
    const int32_t iz = static_cast<int32_t>(std::floor(pz));

    float d1 = 1.0e9f;
    float d2 = 1.0e9f;
    for (int32_t dz = -1; dz <= 1; ++dz) {
        for (int32_t dy = -1; dy <= 1; ++dy) {
            for (int32_t dx = -1; dx <= 1; ++dx) {
                const int32_t cx = ix + dx;
                const int32_t cy = iy + dy;
                const int32_t cz = iz + dz;
                const uint32_t key = static_cast<uint32_t>(cx) * 73856093U
                                   ^ static_cast<uint32_t>(cy) * 19349663U
                                   ^ static_cast<uint32_t>(cz) * 83492791U;
                const float jx = 0.16f + 0.68f * hash_unit_float_l00_fb(key ^ 0x22A1U, seed32 + 19U);
                const float jy = 0.16f + 0.68f * hash_unit_float_l00_fb(key ^ 0x58D3U, seed32 + 53U);
                const float jz = 0.16f + 0.68f * hash_unit_float_l00_fb(key ^ 0x8F41U, seed32 + 97U);
                const float vx = (static_cast<float>(cx) + jx) - px;
                const float vy = (static_cast<float>(cy) + jy) - py;
                const float vz = (static_cast<float>(cz) + jz) - pz;
                const float dist = std::sqrt(vx * vx + vy * vy + vz * vz);
                if (dist < d1) {
                    d2 = d1;
                    d1 = dist;
                } else if (dist < d2) {
                    d2 = dist;
                }
            }
        }
    }
    return std::clamp((d2 - d1) * 1.65f, 0.0f, 1.0f);
}

inline void execute_rogue_hydrothermal_fungal_seamount_s01_l06_p02_fb(
    const RogueRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    static constexpr float PI_VAL        = 3.14159265358979323846f;
    static constexpr int32_t NUM_VENTS   = 7;

    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x60602020ULL);
    const size_t   total  = ws.total_cells;
    const int32_t  iw     = static_cast<int32_t>(ws.width);
    const int32_t  ih     = static_cast<int32_t>(ws.height);

    // -------------------------------------------------------------------------
    // 1. 7セクタ深海熱水チムニー中心の選出 (水深 <= -1,250m & 均等離間)
    // -------------------------------------------------------------------------
    float vx[NUM_VENTS]{}, vy[NUM_VENTS]{}, vz[NUM_VENTS]{};
    float vtx[NUM_VENTS]{}, vty[NUM_VENTS]{}, vtz[NUM_VENTS]{};
    for (int32_t k = 0; k < NUM_VENTS; ++k) {
        const float c_lo = static_cast<float>(k) / static_cast<float>(NUM_VENTS);
        const float c_hi = static_cast<float>(k + 1) / static_cast<float>(NUM_VENTS);
        const int32_t col_s  = static_cast<int32_t>(c_lo * static_cast<float>(iw));
        const int32_t col_e  = std::max(col_s + 1, static_cast<int32_t>(c_hi * static_cast<float>(iw)));
        const int32_t row_lo = static_cast<int32_t>(0.16f * static_cast<float>(ih));
        const int32_t row_hi = static_cast<int32_t>(0.84f * static_cast<float>(ih));

        size_t best_idx = total;
        float  best_sc  = -1.0e9f;
        for (int32_t r = row_lo; r < row_hi; r += 2) {
            for (int32_t c = col_s + 2; c < col_e - 2; c += 2) {
                const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
                if (ws.elevation_m[idx] > -1250) {
                    continue;
                }
                const float x = ws.nx[idx], y = ws.ny[idx], z = ws.nz[idx];
                bool near_prev = false;
                for (int32_t prev = 0; prev < k; ++prev) {
                    if (angular_dist_unit_sphere_l00_fb(x, y, z, vx[prev], vy[prev], vz[prev]) < 0.36f) {
                        near_prev = true;
                        break;
                    }
                }
                if (near_prev) continue;
                const float tf  = ws.thermal_flux[idx];
                const float jit = hash_unit_float_l00_fb(static_cast<uint32_t>(idx), seed32 + static_cast<uint32_t>(k * 127U + 13U));
                const float sc  = tf * 0.75f + jit * 0.45f;
                if (sc > best_sc) {
                    best_sc  = sc;
                    best_idx = idx;
                }
            }
        }
        if (best_idx < total) {
            vx[k] = ws.nx[best_idx]; vy[k] = ws.ny[best_idx]; vz[k] = ws.nz[best_idx];
        } else {
            seed_to_unit_sphere_l00_fb(seed32 + 197U, static_cast<uint32_t>(k * 17 + 3), 0.68f, vx[k], vy[k], vz[k]);
        }

        const float az_dir = hash_signed_float_l00_fb(static_cast<uint32_t>(k * 97 + 29), seed32) * PI_VAL;
        const float rx_b = (std::abs(vy[k]) < 0.85f) ? 0.0f : 1.0f;
        const float ry_b = (std::abs(vy[k]) < 0.85f) ? 1.0f : 0.0f;
        float ux = ry_b * vz[k], uy = -rx_b * vz[k], uz = rx_b * vy[k] - ry_b * vx[k];
        const float ulen = std::max(1.0e-5f, std::sqrt(ux * ux + uy * uy + uz * uz));
        ux /= ulen; uy /= ulen; uz /= ulen;
        const float wx_b = vy[k] * uz - vz[k] * uy;
        const float wy_b = vz[k] * ux - vx[k] * uz;
        const float wz_b = vx[k] * uy - vy[k] * ux;
        vtx[k] = ux * std::cos(az_dir) + wx_b * std::sin(az_dir);
        vty[k] = uy * std::cos(az_dir) + wy_b * std::sin(az_dir);
        vtz[k] = uz * std::cos(az_dir) + wz_b * std::sin(az_dir);
    }

    // -------------------------------------------------------------------------
    // 2. 深海熱水チムニー [ID 44] ＆ 生体石灰化キノコ海山・発光バイオリーフ [ID 43]
    // -------------------------------------------------------------------------
    for (size_t i = 0; i < total; ++i) {
        if (ws.elevation_m[i] > sheet.sea_level_elevation_m) {
            continue;
        }
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float pw_x = fbm_noise_3d_l00_fb(x, y, z, 3.8f, 3, seed32 + 17U);
        const float pw_y = fbm_noise_3d_l00_fb(y, z, x, 3.8f, 3, seed32 + 41U);
        const float pw_z = fbm_noise_3d_l00_fb(z, x, y, 3.8f, 3, seed32 + 73U);
        const float wx = x + 0.095f * pw_x;
        const float wy = y + 0.095f * pw_y;
        const float wz = z + 0.095f * pw_z;
        const float reef_w1 = fbm_noise_3d_l00_fb(wx, wy, wz, 5.4f, 3, seed32 + 29U);
        const float reef_w2 = fbm_noise_3d_l00_fb(wy, wz, wx, 11.5f, 2, seed32 + 67U);
        const float dome_r  = 1.0f - std::sqrt(reef_w2 * reef_w2 + 0.008f);

        float min_chim_rn = 10.0f;
        float min_reef_rn = 10.0f;
        for (int32_t k = 0; k < NUM_VENTS; ++k) {
            const float ang = angular_dist_unit_sphere_l00_fb(wx, wy, wz, vx[k], vy[k], vz[k]);
            if (ang > 0.44f) continue;
            const float dir_proj = std::clamp((wx - vx[k]) * vtx[k] + (wy - vy[k]) * vty[k] + (wz - vz[k]) * vtz[k], -ang, ang);
            const float align    = (ang > 1.0e-4f) ? (dir_proj / ang) : 0.0f;
            const float aniso_ch = 0.112f * (0.68f + 0.56f * std::abs(align) + 0.34f * reef_w1);
            const float aniso_rf = 0.258f * (0.72f + 0.44f * std::abs(align) + 0.44f * reef_w1 + 0.18f * reef_w2);

            const float ch_rn = ang / std::max(0.032f, aniso_ch);
            const float rf_rn = ang / std::max(0.065f, aniso_rf);
            if (ch_rn < min_chim_rn) min_chim_rn = ch_rn;
            if (rf_rn < min_reef_rn) min_reef_rn = rf_rn;
        }

        if (min_chim_rn < 1.0f && ws.elevation_m[i] <= sheet.chimney_max_elev_m + 300) {
            // 深海熱水チムニー鉱塔原 [ID 44] (緩やかなカルデラ凹地内に硫化鉱塔が点在、周縁崖ゼロ)
            const float spire_env = 1.0f - smoothstep_l06_p01(0.0f, 1.0f, min_chim_rn);
            const float rim_rise  = smoothstep_l06_p01(0.45f, 1.00f, min_chim_rn);
            const float ch_base   = -1520.0f + spire_env * (120.0f + dome_r * 340.0f) + rim_rise * 480.0f;
            const int32_t ch_z    = std::clamp<int32_t>(static_cast<int32_t>(std::round(ch_base)), -4200, sheet.chimney_max_elev_m - 15);
            ws.elevation_m[i]    = static_cast<int16_t>(ch_z);
            ws.biome_id[i]       = sheet.id_hydrothermal_chimney_field; // [ID 44]
            ws.volcanic_u8[i]    = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(192.0f + spire_env * 60.0f)), 192, 252));
            ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(175.0f + spire_env * 70.0f)), 175, 245));
            ws.moisture_u8[i]    = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(215.0f - min_chim_rn * 45.0f)), 150, 235));
            ws.thermal_flux[i]   = std::max(ws.thermal_flux[i], 0.85f);
        } else if (min_reef_rn < 1.0f) {
            // 生体石灰化キノコ海山・発光バイオリーフ [ID 43] (-780m .. -58m の連続カルデラ周縁〜多層段丘)
            const float inner_collar = (min_chim_rn < 2.0f) ? smoothstep_l06_p01(0.96f, 1.46f, min_chim_rn) : 1.0f;
            const float outer_slope  = 1.0f - smoothstep_l06_p01(0.62f, 1.00f, min_reef_rn);
            const float plateau_in   = inner_collar * outer_slope;
            const float base_rf      = -780.0f + plateau_in * (500.0f + dome_r * 215.0f);
            const int32_t rf_z       = std::clamp<int32_t>(static_cast<int32_t>(std::round(base_rf)), sheet.fungal_seamount_min_elev_m, -58);
            ws.elevation_m[i]      = static_cast<int16_t>(rf_z);
            ws.biome_id[i]         = sheet.id_biomineralized_fungal_seamount; // [ID 43]
            ws.temperature_u8[i]   = static_cast<uint8_t>(std::max<int32_t>(ws.temperature_u8[i], static_cast<int32_t>(std::round(95.0f + plateau_in * 65.0f))));
            ws.moisture_u8[i]      = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(128.0f + (1.0f - min_reef_rn) * 122.0f)), 128, 250));
            ws.thermal_flux[i]     = std::max(ws.thermal_flux[i], 0.58f);
        } else if (min_reef_rn < 1.32f) {
            // 周囲の深海に向けたC0連続バイオ発光リーフ外縁ハロー ＋ 滑らかな海山裾野スロープ
            const float halo_t = (1.32f - min_reef_rn) / 0.32f;
            const int32_t skirt_z = static_cast<int32_t>(std::round(
                halo_t * static_cast<float>(std::max<int32_t>(ws.elevation_m[i], -790))
                + (1.0f - halo_t) * static_cast<float>(ws.elevation_m[i])
            ));
            ws.elevation_m[i] = static_cast<int16_t>(std::max<int32_t>(ws.elevation_m[i], skirt_z));
            ws.moisture_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(halo_t * 127.0f)), 0, 127));
        }
    }

    // -------------------------------------------------------------------------
    // 3. 菌糸バインディング結氷殻 [ID 45] (全球約12.2% = ID 42 残余海洋を分位点凍結)
    //    ID 42 に対する割合 = 0.122 / (約0.515) ≒ 23.7% を直接全セル数換算で分位確定
    // -------------------------------------------------------------------------
    size_t ocean42_count = 0U;
    float  cold_min      = 1.0e9f;
    float  cold_max      = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        if (ws.elevation_m[i] <= sheet.sea_level_elevation_m &&
            ws.biome_id[i] == sheet.id_abyssal_dark_ocean) {
            const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
            const float ice_drift = fbm_noise_3d_l00_fb(x, y, z, 3.4f, 3, seed32 + 401U);
            const float shore_aff = smoothstep_l06_p01(-1800.0f, -60.0f, static_cast<float>(ws.elevation_m[i]));
            const float score     = (1.0f - ws.thermal_flux[i]) * 0.72f + shore_aff * 0.34f + ice_drift * 0.28f;
            ws.bedrock_m[i] = score;
            if (score < cold_min) cold_min = score;
            if (score > cold_max) cold_max = score;
            ++ocean42_count;
        }
    }

    if (ocean42_count > 0U) {
        uint32_t hist[256]{};
        const float span = std::max(1.0e-5f, cold_max - cold_min);
        for (size_t i = 0; i < total; ++i) {
            if (ws.elevation_m[i] <= sheet.sea_level_elevation_m &&
                ws.biome_id[i] == sheet.id_abyssal_dark_ocean) {
                const float u = std::clamp((ws.bedrock_m[i] - cold_min) / span, 0.0f, 1.0f);
                const uint32_t b = std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f));
                ++hist[b];
            }
        }
        // 目標: 全球セルの 12.2% (spec 5.0%..20.0% の中央値帯)
        const uint64_t target_ice_cells = std::min<uint64_t>(
            ocean42_count / 2U,
            static_cast<uint64_t>(0.122f * static_cast<float>(total))
        );
        uint64_t accum = 0ULL;
        uint32_t ice_bin = 192U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= target_ice_cells) {
                ice_bin = static_cast<uint32_t>(b);
                break;
            }
        }
        const float ice_cut = cold_min + (static_cast<float>(ice_bin) / 256.0f) * span;

        for (size_t i = 0; i < total; ++i) {
            if (ws.elevation_m[i] <= sheet.sea_level_elevation_m &&
                ws.biome_id[i] == sheet.id_abyssal_dark_ocean) {
                const float score = ws.bedrock_m[i];
                const float diff  = score - ice_cut;
                if (diff >= 0.0f) {
                    const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
                    const float ridge_edge = voronoi_edge_3d_l06_p02(x * 13.0f, y * 13.0f, z * 13.0f, seed32 + 509U);
                    const float thick_u    = std::clamp(diff / std::max(0.05f, cold_max - ice_cut), 0.0f, 1.0f);
                    const float ice_elev   = -48.0f + thick_u * 20.0f + (1.0f - ridge_edge) * 14.0f;

                    ws.elevation_m[i]    = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(ice_elev)), -58, -18));
                    ws.biome_id[i]       = sheet.id_mycelial_bound_sea_ice; // [ID 45]
                    ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
                        static_cast<int32_t>(std::round(static_cast<float>(sheet.sea_ice_temp_max) - thick_u * 26.0f)),
                        14, sheet.sea_ice_temp_max
                    ));
                    // 結氷殻上の Voronoi F2-F1 菌糸圧氷脈 (低値=結氷菌糸脈, 高値=平滑氷板)
                    ws.moisture_u8[i]    = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(24.0f + ridge_edge * 222.0f)), 24, 246));
                } else {
                    // 非結氷海面へのC0連続温度ランプ (53..98)
                    const float warm_t = std::clamp((-diff) / 0.14f, 0.0f, 1.0f);
                    const uint8_t ice_halo_t = static_cast<uint8_t>(std::clamp<int32_t>(
                        static_cast<int32_t>(std::round(53.0f + warm_t * 45.0f)), 53, 98
                    ));
                    ws.temperature_u8[i] = std::max<uint8_t>(ws.temperature_u8[i], ice_halo_t);
                }
            }
        }
    }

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

#endif // FB_S01_L06_P02_HYDROTHERMAL_FUNGAL_SEAMOUNT_HPP
