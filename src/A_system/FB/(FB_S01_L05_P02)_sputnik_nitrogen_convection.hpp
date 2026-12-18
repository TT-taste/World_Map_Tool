// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L05_P02_SPUTNIK_NITROGEN_CONVECTION_HPP
#define FB_S01_L05_P02_SPUTNIK_NITROGEN_CONVECTION_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"
#include "(FB_S01_L05_P01)_water_ice_cthulhu.hpp"

// =============================================================================
// 天体クラス 05 (極低温揮発性氷惑星・冥王星型): 第2幕 [L05-P02] (Cycle 2 精密立体造形)
//   - 心臓型2葉 スプートニク巨大衝突盆地 (Sputnik Planitia [ID 35], 約14..18%)
//   - 真3D Voronoi F2-F1 + セル色価シグナル (対流多角形セルの明暗色差表現)
//   - 西〜南縁 漂流水氷山塊 (Al-Idrisi Montes [ID 36], 約5..7.5%, 山麓〜高地との滑らかな漸変)
//   - 0m 盆地縁の急崖スパイク・孤立穴の根絶
// =============================================================================

inline float voronoi_edge_3d_l05_p02(
    float px,
    float py,
    float pz,
    uint32_t seed32,
    float& out_cell_tone
) noexcept {
    const int32_t ix = static_cast<int32_t>(std::floor(px));
    const int32_t iy = static_cast<int32_t>(std::floor(py));
    const int32_t iz = static_cast<int32_t>(std::floor(pz));

    float d1 = 1.0e9f;
    float d2 = 1.0e9f;
    float best_tone = 0.5f;
    for (int32_t dz = -1; dz <= 1; ++dz) {
        for (int32_t dy = -1; dy <= 1; ++dy) {
            for (int32_t dx = -1; dx <= 1; ++dx) {
                const int32_t cx = ix + dx;
                const int32_t cy = iy + dy;
                const int32_t cz = iz + dz;
                const uint32_t key = static_cast<uint32_t>(cx) * 73856093U
                                   ^ static_cast<uint32_t>(cy) * 19349663U
                                   ^ static_cast<uint32_t>(cz) * 83492791U;
                const float jx = 0.16f + 0.68f * hash_unit_float_l00_fb(key ^ 0x11A3U, seed32 + 17U);
                const float jy = 0.16f + 0.68f * hash_unit_float_l00_fb(key ^ 0x47F9U, seed32 + 53U);
                const float jz = 0.16f + 0.68f * hash_unit_float_l00_fb(key ^ 0x9C2BU, seed32 + 97U);
                const float vx = (static_cast<float>(cx) + jx) - px;
                const float vy = (static_cast<float>(cy) + jy) - py;
                const float vz = (static_cast<float>(cz) + jz) - pz;
                const float dist = std::sqrt(vx * vx + vy * vy + vz * vz);
                if (dist < d1) {
                    d2 = d1;
                    d1 = dist;
                    best_tone = hash_unit_float_l00_fb(key ^ 0x7A21U, seed32 + 131U);
                } else if (dist < d2) {
                    d2 = dist;
                }
            }
        }
    }
    out_cell_tone = best_tone;
    return std::clamp((d2 - d1) * 1.65f, 0.0f, 1.0f);
}

inline void execute_pluto_sputnik_nitrogen_convection_s01_l05_p02_fb(
    const PlutoRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x50502020ULL);
    const size_t   total  = ws.total_cells;

    // 盤面中央付近に心臓型 2 葉スプートニク盆地中心をシードジッタ配置
    const float lon_1 = hash_signed_float_l00_fb(11U, seed32) * 0.28f;
    const float lat_1 = 0.12f + hash_signed_float_l00_fb(29U, seed32) * 0.10f;
    const float lon_2 = lon_1 + 0.56f + hash_signed_float_l00_fb(43U, seed32) * 0.08f;
    const float lat_2 = lat_1 - 0.22f + hash_signed_float_l00_fb(61U, seed32) * 0.08f;

    const float sp1_x = std::cos(lat_1) * std::cos(lon_1);
    const float sp1_y = std::sin(lat_1);
    const float sp1_z = std::cos(lat_1) * std::sin(lon_1);

    const float sp2_x = std::cos(lat_2) * std::cos(lon_2);
    const float sp2_y = std::sin(lat_2);
    const float sp2_z = std::cos(lat_2) * std::sin(lon_2);

    const float west_x = std::sin(lon_1);
    const float west_y = -0.35f;
    const float west_z = -std::cos(lon_1);

    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i];
        const float y = ws.ny[i];
        const float z = ws.nz[i];

        const float dw_x = fbm_noise_3d_l00_fb(x, y, z, 2.7f, 3, seed32 + 109U);
        const float dw_y = fbm_noise_3d_l00_fb(y, z, x, 2.7f, 3, seed32 + 223U);
        const float dw_z = fbm_noise_3d_l00_fb(z, x, y, 2.7f, 3, seed32 + 331U);
        float wx = x + 0.125f * dw_x;
        float wy = y + 0.095f * dw_y;
        float wz = z + 0.125f * dw_z;
        const float wl = std::max(1.0e-5f, std::sqrt(wx * wx + wy * wy + wz * wz));
        wx /= wl; wy /= wl; wz /= wl;

        // 非対称心臓型主葉 (西スプートニク) ＋ 氷河流入指状湾入を持つ東副葉 (トンボー地域右翼)
        const float d1_raw    = angular_dist_unit_sphere_l00_fb(wx, wy, wz, sp1_x, sp1_y, sp1_z);
        const float az_sp1    = std::atan2(wz - sp1_z * (wx*sp1_x+wy*sp1_y+wz*sp1_z), wx * (-std::sin(lon_1)) + wz * std::cos(lon_1));
        const float dlat_bias = 1.0f - 0.14f * smoothstep_l05_p01(0.0f, 0.55f, std::abs(y - sp1_y));
        const float lobe_arm  = 1.0f + 0.08f * std::sin(az_sp1 * 3.0f + 0.7f * dw_x) + 0.05f * std::cos(az_sp1 * 5.0f - dw_z);
        const float sd1       = d1_raw * dlat_bias - 0.790f * lobe_arm;
        const float d2_raw    = angular_dist_unit_sphere_l00_fb(wx, wy, wz, sp2_x, sp2_y, sp2_z);
        const float sd2       = d2_raw - (0.515f + 0.065f * dw_x + 0.045f * dw_z);

        const float k_sm      = 0.16f;
        const float h_sm      = std::clamp(0.5f + 0.5f * (sd2 - sd1) / k_sm, 0.0f, 1.0f);
        const float basin_sdf = (sd2 * (1.0f - h_sm) + sd1 * h_sm) - k_sm * h_sm * (1.0f - h_sm);

        // 全周均一フリンジを廃し、西〜南西側に断続的な氷塊山脈 (Al-Idrisi Montes) を集中配置、東〜北東は氷河湾入で直接接続
        const float w_dir      = (x - sp1_x) * west_x + (y - sp1_y) * west_y + (z - sp1_z) * west_z;
        const float west_arc   = smoothstep_l05_p01(-0.26f, 0.34f, w_dir);
        const float range_mod  = fbm_noise_3d_l00_fb(wx, wy, wz, 4.6f, 3, seed32 + 79U);
        const float gap_cut    = smoothstep_l05_p01(-0.30f, 0.18f, range_mod + 0.35f * dw_y);
        const float ring_w     = west_arc * gap_cut * (0.28f + 0.22f * (0.5f + 0.5f * range_mod));

        const float block_n   = fbm_noise_3d_l00_fb(x, y, z, 14.5f, 3, seed32 + 149U);
        const float block_r   = 1.0f - std::sqrt(block_n * block_n + 0.008f);

        float cell_tone = 0.5f;
        const float poly_edge = voronoi_edge_3d_l05_p02(wx * 13.8f, wy * 13.8f, wz * 13.8f, seed32 + 37U, cell_tone);

        if (basin_sdf < 0.0f) {
            // スプートニク盆地内: 縁 (-48m) から深部 (-1,900m) へ滑らかな岸辺ランプ＋多角形対流起伏
            const float d_in       = -basin_sdf;
            const float rim_ramp   = smoothstep_l05_p01(0.0f, 0.165f, d_in);
            const float basin_base = -48.0f - rim_ramp * 1820.0f;
            const float dome_h     = (poly_edge * 92.0f - (1.0f - poly_edge) * 32.0f) * rim_ramp;
            const float z_sp       = basin_base + dome_h;

            ws.elevation_m[i]  = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(z_sp)), -2100, -28));
            ws.biome_id[i]     = sheet.id_nitrogen_ice_plains; // [ID 35]
            ws.moisture_u8[i]  = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(22.0f + poly_edge * 224.0f)), 22, 246));
            ws.radiation_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(cell_tone * 240.0f)), 0, 240));
        } else if (ring_w > 0.025f && basin_sdf < ring_w) {
            // 西・南西側アル・イドリーシー山塊 [ID 36]: 盆地縁0mから滑らかに立ち上がり山塊内部でピーク形成
            const float t_ring    = basin_sdf / std::max(0.04f, ring_w);
            const float inner_up  = smoothstep_l05_p01(0.0f, 0.38f, t_ring);
            const float outer_dn  = 1.0f - smoothstep_l05_p01(0.65f, 1.00f, t_ring);
            const float spine_env = inner_up * (0.35f + 0.65f * outer_dn);
            const float outer_ref = static_cast<float>(ws.elevation_m[i]);

            const float pk_height = std::pow(block_r, 1.32f) * (1750.0f + 1350.0f * west_arc);
            const float ridge_z   = 95.0f + inner_up * (860.0f * outer_dn + pk_height * (0.30f + 0.70f * spine_env));
            const float blend_out = smoothstep_l05_p01(0.70f, 1.00f, t_ring);
            const float final_z   = ridge_z * (1.0f - blend_out * 0.48f) + outer_ref * (blend_out * 0.48f);

            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(
                static_cast<int32_t>(std::round(final_z)),
                std::min<int32_t>(95, sheet.chaos_range_min_elev_m),
                3550
            ));
            ws.biome_id[i] = sheet.id_floating_chaos_ranges; // [ID 36]

            const float ice_expo = std::clamp(0.24f + 0.76f * (block_r * spine_env + 0.35f * (1.0f - inner_up)), 0.0f, 1.0f);
            ws.moisture_u8[i]  = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(22.0f + ice_expo * 224.0f)), 22, 246));
            ws.radiation_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round((1.0f - ice_expo) * 160.0f)), 0, 175));
        } else if (basin_sdf < 0.095f) {
            // 東・北東 氷河漸移帯: 均一フリンジなしで穏やかに窒素氷原と高地谷筋を接続
            const float east_t  = smoothstep_l05_p01(0.0f, 0.095f, basin_sdf);
            const int32_t z_hi  = ws.elevation_m[i];
            const int32_t z_cap = static_cast<int32_t>(std::round(75.0f + east_t * static_cast<float>(std::max(0, z_hi - 75))));
            ws.elevation_m[i]   = static_cast<int16_t>(std::clamp<int32_t>(std::min(z_hi, z_cap), 65, 2750));
            const float glacier_frost = (1.0f - east_t) * (0.45f + 0.55f * (0.5f + 0.5f * block_n));
            ws.moisture_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
                std::max<int32_t>(ws.moisture_u8[i], static_cast<int32_t>(std::round(95.0f + glacier_frost * 135.0f))), 8, 248));
        }
    }

    const int32_t iw = static_cast<int32_t>(ws.width);
    const int32_t ih = static_cast<int32_t>(ws.height);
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
                    if (dz > max_dz) {
                        max_dz = dz;
                    }
                }
            }
            const int32_t pm = static_cast<int32_t>((static_cast<float>(max_dz) * 1000.0f) / run_m);
            ws.slope_permille[idx] = static_cast<uint16_t>(std::clamp(pm, 0, 65535));
        }
    }
}

#endif // FB_S01_L05_P02_SPUTNIK_NITROGEN_CONVECTION_HPP
