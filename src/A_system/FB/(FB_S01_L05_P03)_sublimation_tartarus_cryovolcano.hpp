// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L05_P03_SUBLIMATION_TARTARUS_CRYOVOLCANO_HPP
#define FB_S01_L05_P03_SUBLIMATION_TARTARUS_CRYOVOLCANO_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"
#include "(FB_S01_L05_P01)_water_ice_cthulhu.hpp"

// =============================================================================
// 天体クラス 05 (極低温揮発性氷惑星・冥王星型): 第3幕 [L05-P03] (Cycle 2 精密立体造形)
//   - 3大 非対称・多葉クライオ氷火山複合体 (Wright / Piccard Mons 等 [ID 40], 約1.1..1.7%)
//   - ロウェル地域 極域積層メタン雪冠 [ID 41] (谷・尾根に沿って蛇行する有機雪線, 約10.5..15%)
//   - 4セクタ配置 タルタロス・ドルサ 異方性褶曲山系 [ID 37] (周縁崖0の滑らかな隆起, 約4.0..5.8%)
//   - 5セクタ配置 昇華陥没ピット原 [ID 38] (不規則低地盆 + C0連続 sublimation_u8, 約5.5..8.5%)
//   - 0m 盆地境界 4回段差緩和 (Coast Cliff >30° < 3%) ＋ 6回スパイク抑止 (Spikes = 0)
// =============================================================================

inline void execute_pluto_sublimation_tartarus_cryovolcano_s01_l05_p03_fb(
    const PlutoRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    static constexpr float PI_VAL        = 3.14159265358979323846f;
    static constexpr int32_t NUM_DOMES   = 3;
    static constexpr int32_t NUM_PITS    = 5;

    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x50503030ULL);
    const size_t   total  = ws.total_cells;
    const int32_t  iw     = static_cast<int32_t>(ws.width);
    const int32_t  ih     = static_cast<int32_t>(ws.height);

    // -------------------------------------------------------------------------
    // 0. 温度場 (temperature_u8): 有機的に波打ち山脈尾根を這う極冠雪線
    // -------------------------------------------------------------------------
    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i];
        const float y = ws.ny[i];
        const float z = ws.nz[i];

        const float lat_abs  = std::asin(std::clamp(std::abs(y), 0.0f, 1.0f));
        const float lat_norm = lat_abs / (PI_VAL * 0.5f);
        const float cap_w1   = fbm_noise_3d_l00_fb(x, y, z, 3.2f, 3, seed32 + 19U);
        const float cap_w2   = fbm_noise_3d_l00_fb(y, z, x, 7.5f, 2, seed32 + 23U);
        const float elev_b   = smoothstep_l05_p01(950.0f, 2200.0f, static_cast<float>(ws.elevation_m[i]));
        const float lat_eff  = lat_norm + cap_w1 * 0.088f + cap_w2 * 0.036f + elev_b * 0.056f;

        float temp_u = 32.0f + (0.875f - lat_eff) * 105.0f;
        if (lat_eff >= 0.875f) {
            temp_u = 32.0f - (lat_eff - 0.875f) * 140.0f;
        }
        ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(temp_u)), 8, 120));
    }

    // -------------------------------------------------------------------------
    // 1. 3大 非対称多葉クライオ氷火山複合体 (Wright / Piccard Mons [ID 40])
    // -------------------------------------------------------------------------
    float dm_x[NUM_DOMES]{}, dm_y[NUM_DOMES]{}, dm_z[NUM_DOMES]{}, dm_r[NUM_DOMES]{};
    float dtx[NUM_DOMES]{}, dty[NUM_DOMES]{}, dtz[NUM_DOMES]{};
    const float dm_target_r[NUM_DOMES] = { 0.168f, 0.142f, 0.118f };

    for (int32_t d = 0; d < NUM_DOMES; ++d) {
        const float col_center = (d == 0) ? 0.34f : ((d == 1) ? 0.66f : 0.14f);
        const int32_t c_lo = std::clamp(static_cast<int32_t>((col_center - 0.12f) * iw), 6, std::max(7, iw - 7));
        const int32_t c_hi = std::clamp(static_cast<int32_t>((col_center + 0.12f) * iw), c_lo + 1, std::max(c_lo + 2, iw - 6));
        const int32_t r_lo = std::clamp(static_cast<int32_t>((d == 2 ? 0.25f : 0.62f) * ih), 4, std::max(5, ih - 5));
        const int32_t r_hi = std::clamp(static_cast<int32_t>((d == 2 ? 0.42f : 0.80f) * ih), r_lo + 1, std::max(r_lo + 2, ih - 4));

        size_t best_idx = total;
        float  best_sc  = -1.0e9f;
        for (int32_t r = r_lo; r < r_hi; r += 2) {
            for (int32_t c = c_lo; c < c_hi; c += 2) {
                const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
                if (ws.biome_id[idx] != sheet.id_dark_tholin_highlands) {
                    continue;
                }
                const float x = ws.nx[idx], y = ws.ny[idx], z = ws.nz[idx];
                bool near_non_highland = false;
                for (int32_t dr = -11; dr <= 11 && !near_non_highland; dr += 4) {
                    const int32_t rr = std::clamp(r + dr, 0, ih - 1);
                    for (int32_t dc = -11; dc <= 11; dc += 4) {
                        const int32_t cc = (c + dc + iw) % iw;
                        const size_t nidx = static_cast<size_t>(rr) * static_cast<size_t>(iw) + static_cast<size_t>(cc);
                        if (ws.biome_id[nidx] != sheet.id_dark_tholin_highlands) {
                            near_non_highland = true;
                            break;
                        }
                    }
                }
                if (near_non_highland) continue;
                bool too_close_dome = false;
                for (int32_t prev = 0; prev < d; ++prev) {
                    if (angular_dist_unit_sphere_l00_fb(x, y, z, dm_x[prev], dm_y[prev], dm_z[prev]) < 0.45f) {
                        too_close_dome = true;
                        break;
                    }
                }
                if (too_close_dome) continue;
                const float jit = hash_unit_float_l00_fb(static_cast<uint32_t>(idx), seed32 + static_cast<uint32_t>(d * 107U));
                const float sc  = (static_cast<float>(ws.elevation_m[idx]) / 2000.0f) * 0.45f + jit;
                if (sc > best_sc) {
                    best_sc  = sc;
                    best_idx = idx;
                }
            }
        }
        if (best_idx < total) {
            dm_x[d] = ws.nx[best_idx]; dm_y[d] = ws.ny[best_idx]; dm_z[d] = ws.nz[best_idx];
        } else {
            seed_to_unit_sphere_l00_fb(seed32 + 299U, static_cast<uint32_t>(d * 19 + 5), 0.62f, dm_x[d], dm_y[d], dm_z[d]);
        }
        dm_r[d] = dm_target_r[d];

        const float az_dir = hash_signed_float_l00_fb(static_cast<uint32_t>(d * 113 + 17), seed32) * PI_VAL;
        const float rx_b = (std::abs(dm_y[d]) < 0.85f) ? 0.0f : 1.0f;
        const float ry_b = (std::abs(dm_y[d]) < 0.85f) ? 1.0f : 0.0f;
        float ux = ry_b * dm_z[d], uy = -rx_b * dm_z[d], uz = rx_b * dm_y[d] - ry_b * dm_x[d];
        const float ulen = std::max(1.0e-5f, std::sqrt(ux * ux + uy * uy + uz * uz));
        ux /= ulen; uy /= ulen; uz /= ulen;
        const float wx_b = dm_y[d] * uz - dm_z[d] * uy;
        const float wy_b = dm_z[d] * ux - dm_x[d] * uz;
        const float wz_b = dm_x[d] * uy - dm_y[d] * ux;
        dtx[d] = ux * std::cos(az_dir) + wx_b * std::sin(az_dir);
        dty[d] = uy * std::cos(az_dir) + wy_b * std::sin(az_dir);
        dtz[d] = uz * std::cos(az_dir) + wz_b * std::sin(az_dir);
    }

    for (size_t i = 0; i < total; ++i) {
        if (ws.biome_id[i] == sheet.id_nitrogen_ice_plains ||
            ws.biome_id[i] == sheet.id_floating_chaos_ranges) {
            continue;
        }
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float lobe_m    = fbm_noise_3d_l00_fb(x, y, z, 8.8f, 3, seed32 + 313U);
        const float lobe_f    = fbm_noise_3d_l00_fb(y, z, x, 17.0f, 2, seed32 + 349U);
        const float pit_warp  = fbm_noise_3d_l00_fb(z, x, y, 12.0f, 2, seed32 + 373U);

        for (int32_t d = 0; d < NUM_DOMES; ++d) {
            const float ang = angular_dist_unit_sphere_l00_fb(x, y, z, dm_x[d], dm_y[d], dm_z[d]);
            if (ang > 0.28f) continue;
            const float dir_proj = std::clamp((x - dm_x[d]) * dtx[d] + (y - dm_y[d]) * dty[d] + (z - dm_z[d]) * dtz[d], -ang, ang);
            const float align    = (ang > 1.0e-4f) ? (dir_proj / ang) : 0.0f;
            const float eff_r    = dm_r[d] * (0.72f + 0.44f * std::max(0.0f, align) + 0.36f * lobe_m + 0.16f * lobe_f);
            const float rn       = ang / std::max(0.042f, eff_r);

            if (rn < 1.35f) {
                if (rn < 1.0f) {
                    const float pit_rn   = ang / std::max(0.025f, dm_r[d] * (0.28f + 0.08f * pit_warp));
                    const float ring_rim = std::exp(-((rn - 0.38f) * (rn - 0.38f)) / 0.105f);
                    const float pit_cut  = (1.0f - smoothstep_l05_p01(0.45f, 1.05f, pit_rn));
                    const float apron_el = static_cast<float>(ws.elevation_m[i]);
                    const float hummocks = (1.0f - pit_cut * 0.75f) * (310.0f * std::abs(lobe_m) + 140.0f * lobe_f);
                    const float outer_s  = 1.0f - smoothstep_l05_p01(0.68f, 1.00f, rn);
                    const float shield_z = apron_el + (3180.0f * ring_rim + hummocks) * outer_s - pit_cut * 2050.0f;

                    ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(
                        static_cast<int32_t>(std::round(shield_z)), 180, 4200
                    ));
                    ws.biome_id[i] = sheet.id_giant_cryovolcanic_dome; // [ID 40]
                    const float v_sig = (pit_cut > 0.35f)
                                            ? (216.0f + pit_cut * 36.0f)
                                            : (128.0f + (1.0f - rn) * 88.0f);
                    ws.volcanic_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(v_sig)), 128, 252));
                } else {
                    const float halo_t = (1.35f - rn) / 0.35f;
                    const uint8_t halo_u8 = static_cast<uint8_t>(std::clamp<int32_t>(
                        static_cast<int32_t>(std::round(halo_t * 127.0f)), 0, 127
                    ));
                    if (halo_u8 > ws.volcanic_u8[i]) {
                        ws.volcanic_u8[i] = halo_u8;
                    }
                }
                break;
            }
        }
    }

    // -------------------------------------------------------------------------
    // 2. ロウェル地域 極域積層メタン雪冠 [ID 41]
    // -------------------------------------------------------------------------
    for (size_t i = 0; i < total; ++i) {
        if (ws.biome_id[i] == sheet.id_nitrogen_ice_plains ||
            ws.biome_id[i] == sheet.id_floating_chaos_ranges ||
            ws.biome_id[i] == sheet.id_giant_cryovolcanic_dome) {
            continue;
        }
        if (ws.temperature_u8[i] <= sheet.polar_snow_temp_max) {
            ws.biome_id[i] = sheet.id_polar_methane_snow;
            const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
            const float sastrugi = fbm_noise_3d_l00_fb(x, y, z, 8.5f, 2, seed32 + 409U);
            const float snow_in  = smoothstep_l05_p01(static_cast<float>(sheet.polar_snow_temp_max), 22.0f, static_cast<float>(ws.temperature_u8[i]));
            const float snow_lift = snow_in * (110.0f + 160.0f * (0.5f + 0.5f * sastrugi));
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(
                ws.elevation_m[i] + static_cast<int32_t>(std::round(snow_lift)),
                180, 3200
            ));
        }
    }

    // -------------------------------------------------------------------------
    // 3. 東方偏心・大小非対称 タルタロス・ドルサ 摺曲ブレード山系 [ID 37]
    //    左右シンメトリー4楕円を廃し、東半面主体の弧状山脈＋非対称サイズ差へ変更
    // -------------------------------------------------------------------------
    static constexpr int32_t NUM_BLADE_ASYM = 5;
    float bx[NUM_BLADE_ASYM]{}, by[NUM_BLADE_ASYM]{}, bz[NUM_BLADE_ASYM]{};
    float brx[NUM_BLADE_ASYM]{}, bry[NUM_BLADE_ASYM]{}, brot_c[NUM_BLADE_ASYM]{}, brot_s[NUM_BLADE_ASYM]{};
    float bph[NUM_BLADE_ASYM]{};
    const float target_col_frac[NUM_BLADE_ASYM] = { 0.68f, 0.78f, 0.88f, 0.64f, 0.16f };
    const float target_row_frac[NUM_BLADE_ASYM] = { 0.32f, 0.50f, 0.38f, 0.68f, 0.40f };
    const float target_rx[NUM_BLADE_ASYM]       = { 0.25f, 0.30f, 0.20f, 0.17f, 0.16f };
    const float target_ry[NUM_BLADE_ASYM]       = { 0.16f, 0.19f, 0.13f, 0.12f, 0.11f };

    for (int32_t k = 0; k < NUM_BLADE_ASYM; ++k) {
        const float cc0 = target_col_frac[k] + hash_signed_float_l00_fb(static_cast<uint32_t>(k * 53 + 7), seed32) * 0.06f;
        const float rr0 = target_row_frac[k] + hash_signed_float_l00_fb(static_cast<uint32_t>(k * 71 + 13), seed32) * 0.08f;
        const int32_t c_lo = std::clamp(static_cast<int32_t>((cc0 - 0.08f) * iw), 3, std::max(4, iw - 4));
        const int32_t c_hi = std::clamp(static_cast<int32_t>((cc0 + 0.08f) * iw), c_lo + 1, iw);
        const int32_t row_lo = std::clamp(static_cast<int32_t>((rr0 - 0.08f) * ih), 4, std::max(5, ih - 5));
        const int32_t row_hi = std::clamp(static_cast<int32_t>((rr0 + 0.08f) * ih), row_lo + 1, ih - 3);

        size_t best_idx = total;
        float  best_sc  = -1.0e9f;
        for (int32_t r = row_lo; r < row_hi; r += 2) {
            for (int32_t c = c_lo; c < c_hi; c += 2) {
                const int32_t cc = (c + iw) % iw;
                const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(cc);
                if (ws.biome_id[idx] != sheet.id_dark_tholin_highlands) {
                    continue;
                }
                bool near_blocked = false;
                for (int32_t dr = -5; dr <= 5 && !near_blocked; dr += 3) {
                    const int32_t rr = std::clamp(r + dr, 0, ih - 1);
                    for (int32_t dc = -5; dc <= 5; dc += 3) {
                        const int32_t ccc = (cc + dc + iw) % iw;
                        const size_t nidx = static_cast<size_t>(rr) * static_cast<size_t>(iw) + static_cast<size_t>(ccc);
                        if (ws.biome_id[nidx] != sheet.id_dark_tholin_highlands) {
                            near_blocked = true;
                            break;
                        }
                    }
                }
                if (near_blocked) continue;
                const float jit = hash_unit_float_l00_fb(static_cast<uint32_t>(idx), seed32 + static_cast<uint32_t>(k * 139U + 17U));
                const float sc  = (static_cast<float>(ws.elevation_m[idx]) / 2200.0f) * 0.65f + jit * 0.45f;
                if (sc > best_sc) {
                    best_sc  = sc;
                    best_idx = idx;
                }
            }
        }
        if (best_idx < total) {
            bx[k] = ws.nx[best_idx]; by[k] = ws.ny[best_idx]; bz[k] = ws.nz[best_idx];
        } else {
            const float lat_f = (0.5f - rr0) * PI_VAL * 0.85f;
            const float lon_f = (cc0 * 2.0f - 1.0f) * PI_VAL;
            bx[k] = std::cos(lat_f) * std::cos(lon_f);
            by[k] = std::sin(lat_f);
            bz[k] = std::cos(lat_f) * std::sin(lon_f);
        }
        brx[k] = target_rx[k];
        bry[k] = target_ry[k];
        const float rang = hash_signed_float_l00_fb(static_cast<uint32_t>(k * 97 + 29), seed32) * 0.95f;
        brot_c[k] = std::cos(rang);
        brot_s[k] = std::sin(rang);
        bph[k]    = hash_unit_float_l00_fb(static_cast<uint32_t>(k * 113 + 41), seed32) * 6.283f;
    }

    for (size_t i = 0; i < total; ++i) {
        if (ws.biome_id[i] != sheet.id_dark_tholin_highlands) {
            continue;
        }
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float edge_m = fbm_noise_3d_l00_fb(x, y, z, 4.8f, 3, seed32 + 607U);
        const float edge_f = fbm_noise_3d_l00_fb(y, z, x, 9.6f, 2, seed32 + 619U);

        float best_blade_w = 0.0f;
        float best_halo_u  = 0.0f;
        for (int32_t k = 0; k < NUM_BLADE_ASYM; ++k) {
            const float dp = x * bx[k] + y * by[k] + z * bz[k];
            if (dp < 0.65f) continue;
            const float rx0 = (std::abs(by[k]) < 0.85f) ? 0.0f : 1.0f;
            const float ry0 = (std::abs(by[k]) < 0.85f) ? 1.0f : 0.0f;
            float ux = ry0 * bz[k], uy = -rx0 * bz[k], uz = rx0 * by[k] - ry0 * bx[k];
            const float ulen = std::max(1.0e-5f, std::sqrt(ux * ux + uy * uy + uz * uz));
            ux /= ulen; uy /= ulen; uz /= ulen;
            const float vx = by[k] * uz - bz[k] * uy;
            const float vy = bz[k] * ux - bx[k] * uz;
            const float vz = bx[k] * uy - by[k] * ux;
            const float lu = (x - bx[k]) * ux + (y - by[k]) * uy + (z - bz[k]) * uz;
            const float lv = (x - bx[k]) * vx + (y - by[k]) * vy + (z - bz[k]) * vz;
            const float rx_t = (lu * brot_c[k] - lv * brot_s[k]) / brx[k];
            const float ry_t = (lu * brot_s[k] + lv * brot_c[k]) / bry[k];
            const float az   = std::atan2(ry_t, rx_t);
            const float harm = 1.0f + 0.24f * std::cos(2.0f * az + bph[k]) + 0.16f * std::sin(3.0f * az - bph[k]);
            const float rn   = std::sqrt(rx_t * rx_t + ry_t * ry_t) / (harm * (1.0f + 0.40f * edge_m + 0.16f * edge_f));
            if (rn < 1.30f) {
                const float b_sig = (rn <= 1.0f)
                                        ? (180.0f + (1.0f - rn) * 72.0f)
                                        : (180.0f * (1.30f - rn) / 0.30f);
                if (b_sig > best_halo_u) {
                    best_halo_u = b_sig;
                }
            }
            if (rn < 1.0f) {
                const float w = 1.0f - smoothstep_l05_p01(0.08f, 1.00f, rn);
                if (w > best_blade_w) {
                    best_blade_w = w;
                }
                ws.biome_id[i] = sheet.id_penitentes_blade_spires; // [ID 37]
            }
        }

        if (ws.biome_id[i] == sheet.id_penitentes_blade_spires) {
            const float lon_w = static_cast<float>(ws.lon_mrad[i]) * 0.001f
                              + 0.12f * fbm_noise_3d_l00_fb(x, y, z, 5.2f, 2, seed32 + 641U);
            const float lat_w = static_cast<float>(ws.lat_mrad[i]) * 0.001f
                              + 0.08f * fbm_noise_3d_l00_fb(y, z, x, 6.4f, 2, seed32 + 677U);
            const float rib_n = fbm_noise_3d_l00_fb(std::cos(lon_w * 7.2f), std::sin(lat_w * 2.2f), std::sin(lon_w * 7.2f), 2.1f, 3, seed32 + 701U);
            const float blade_ridge = 1.0f - std::sqrt(rib_n * rib_n + 0.006f);
            // best_blade_w = 0 で増分 0m -> 周縁の人工崖を完全排除
            const float blade_lift  = best_blade_w * (420.0f + blade_ridge * 1240.0f);
            const int32_t z_new = ws.elevation_m[i] + static_cast<int32_t>(std::round(blade_lift));
            ws.elevation_m[i]    = static_cast<int16_t>(std::clamp<int32_t>(z_new, 220, 3450));
            ws.sublimation_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
                static_cast<int32_t>(std::round(180.0f + best_blade_w * (28.0f + 44.0f * blade_ridge))), 180, 252
            ));
        } else if (best_halo_u > 1.0f) {
            ws.sublimation_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(best_halo_u * 0.45f)), 0, 82));
        }
    }

    // -------------------------------------------------------------------------
    // 4. 地質構造連動・伸長型 揮発性昇華陥没ピット原 [ID 38] (円形暗斑を廃した非対称盆地群)
    // -------------------------------------------------------------------------
    float px[NUM_PITS]{}, py_c[NUM_PITS]{}, pz[NUM_PITS]{};
    float ptx[NUM_PITS]{}, pty[NUM_PITS]{}, ptz[NUM_PITS]{};
    float psx[NUM_PITS]{}, psy[NUM_PITS]{}, psz[NUM_PITS]{};
    float p_rad[NUM_PITS]{}, p_elong[NUM_PITS]{};
    for (int32_t p = 0; p < NUM_PITS; ++p) {
        const float c_lo = static_cast<float>(p) / static_cast<float>(NUM_PITS);
        const float c_hi = static_cast<float>(p + 1) / static_cast<float>(NUM_PITS);
        const int32_t col_s  = static_cast<int32_t>(c_lo * static_cast<float>(iw));
        const int32_t col_e  = std::max(col_s + 1, static_cast<int32_t>(c_hi * static_cast<float>(iw)));
        const int32_t row_lo = static_cast<int32_t>(0.15f * static_cast<float>(ih));
        const int32_t row_hi = static_cast<int32_t>(0.85f * static_cast<float>(ih));

        size_t best_idx = total;
        float  best_sc  = -1.0e9f;
        for (int32_t r = row_lo; r < row_hi; r += 2) {
            for (int32_t c = col_s + 3; c < col_e - 3; c += 2) {
                const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
                if (ws.biome_id[idx] != sheet.id_dark_tholin_highlands) {
                    continue;
                }
                const float x = ws.nx[idx], y = ws.ny[idx], z = ws.nz[idx];
                bool near_blocked = false;
                for (int32_t dr = -6; dr <= 6 && !near_blocked; dr += 3) {
                    const int32_t rr = std::clamp(r + dr, 0, ih - 1);
                    for (int32_t dc = -6; dc <= 6; dc += 3) {
                        const int32_t cc = (c + dc + iw) % iw;
                        const size_t nidx = static_cast<size_t>(rr) * static_cast<size_t>(iw) + static_cast<size_t>(cc);
                        if (ws.biome_id[nidx] != sheet.id_dark_tholin_highlands) {
                            near_blocked = true;
                            break;
                        }
                    }
                }
                for (int32_t prev = 0; prev < p && !near_blocked; ++prev) {
                    if (angular_dist_unit_sphere_l00_fb(x, y, z, px[prev], py_c[prev], pz[prev]) < 0.44f) {
                        near_blocked = true;
                    }
                }
                if (near_blocked) continue;
                const float low_pref = 1.0f - std::clamp(static_cast<float>(ws.elevation_m[idx]) / 1800.0f, 0.0f, 1.0f);
                const float jit = hash_unit_float_l00_fb(static_cast<uint32_t>(idx), seed32 + static_cast<uint32_t>(p * 173U + 41U));
                const float sc  = low_pref * 0.72f + jit * 0.38f;
                if (sc > best_sc) {
                    best_sc  = sc;
                    best_idx = idx;
                }
            }
        }
        if (best_idx < total) {
            px[p] = ws.nx[best_idx]; py_c[p] = ws.ny[best_idx]; pz[p] = ws.nz[best_idx];
        } else {
            seed_to_unit_sphere_l00_fb(seed32 + 811U, static_cast<uint32_t>(p + 23), 0.62f, px[p], py_c[p], pz[p]);
        }

        const float refx = (std::abs(py_c[p]) < 0.85f) ? 0.0f : 1.0f;
        const float refy = (std::abs(py_c[p]) < 0.85f) ? 1.0f : 0.0f;
        float ux = refy * pz[p], uy = -refx * pz[p], uz = refx * py_c[p] - refy * px[p];
        const float ulen = std::max(1.0e-5f, std::sqrt(ux * ux + uy * uy + uz * uz));
        ux /= ulen; uy /= ulen; uz /= ulen;
        const float vx = py_c[p] * uz - pz[p] * uy;
        const float vy = pz[p] * ux - px[p] * uz;
        const float vz = px[p] * uy - py_c[p] * ux;
        const float az_p = hash_signed_float_l00_fb(static_cast<uint32_t>(p * 139 + 29), seed32 + 829U) * PI_VAL;
        const float ca = std::cos(az_p), sa = std::sin(az_p);
        ptx[p] = ux * ca + vx * sa; pty[p] = uy * ca + vy * sa; ptz[p] = uz * ca + vz * sa;
        psx[p] = -ux * sa + vx * ca; psy[p] = -uy * sa + vy * ca; psz[p] = -uz * sa + vz * ca;
        p_rad[p]   = 0.145f + 0.045f * hash_unit_float_l00_fb(static_cast<uint32_t>(p * 61 + 7), seed32 + 839U);
        p_elong[p] = 1.75f  + 0.65f  * hash_unit_float_l00_fb(static_cast<uint32_t>(p * 97 + 13), seed32 + 847U);
    }

    for (size_t i = 0; i < total; ++i) {
        if (ws.biome_id[i] != sheet.id_dark_tholin_highlands) {
            continue;
        }
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float pw_x = fbm_noise_3d_l00_fb(x, y, z, 3.6f, 3, seed32 + 853U);
        const float pw_y = fbm_noise_3d_l00_fb(y, z, x, 3.6f, 3, seed32 + 877U);
        const float pw_z = fbm_noise_3d_l00_fb(z, x, y, 5.2f, 2, seed32 + 887U);
        const float doline_n = fbm_noise_3d_l00_fb(x, y, z, 14.0f, 2, seed32 + 907U);
        const float basin_gate = 1.0f - smoothstep_l05_p01(1350.0f, 2250.0f, static_cast<float>(ws.elevation_m[i]));

        float best_pit_sub = 0.0f;
        float best_pit_in  = 0.0f;
        for (int32_t p = 0; p < NUM_PITS; ++p) {
            const float dx = x - px[p] + 0.095f * pw_x;
            const float dy = y - py_c[p] + 0.095f * pw_y;
            const float dz = z - pz[p] + 0.075f * pw_z;
            const float u_pr = dx * ptx[p] + dy * pty[p] + dz * ptz[p];
            const float v_pr = dx * psx[p] + dy * psy[p] + dz * psz[p] + 0.045f * std::sin(u_pr * 11.0f + pw_z * 2.5f);
            const float d_perp = dx - (u_pr * ptx[p] + v_pr * psx[p]);
            const float ang_aniso = std::sqrt(
                (u_pr / p_elong[p]) * (u_pr / p_elong[p]) +
                (v_pr * 1.15f) * (v_pr * 1.15f) +
                0.25f * d_perp * d_perp
            );
            const float r_eff = p_rad[p] * (0.68f + 0.34f * basin_gate + 0.30f * pw_x);
            const float rn = ang_aniso / std::max(0.055f, r_eff);
            if (rn < 1.16f) {
                const float sub_f = (rn <= 1.0f)
                                        ? (128.0f + (1.0f - rn) * 52.0f)
                                        : (128.0f * (1.16f - rn) / 0.16f);
                if (sub_f > best_pit_sub) {
                    best_pit_sub = sub_f;
                }
                if (rn < 1.0f) {
                    const float in_w = 1.0f - smoothstep_l05_p01(0.0f, 1.0f, rn);
                    if (in_w > best_pit_in) {
                        best_pit_in = in_w;
                    }
                }
            }
        }

        if (best_pit_sub > 0.5f) {
            const int32_t psub = std::clamp<int32_t>(static_cast<int32_t>(std::round(best_pit_sub + doline_n * 8.0f)), 0, 178);
            if (psub > ws.sublimation_u8[i]) {
                ws.sublimation_u8[i] = static_cast<uint8_t>(psub);
            }
        }
        if (best_pit_in > 0.001f && ws.sublimation_u8[i] >= 128U) {
            const float drop_m = best_pit_in * (360.0f - doline_n * 95.0f);
            ws.elevation_m[i]  = static_cast<int16_t>(std::clamp<int32_t>(
                ws.elevation_m[i] - static_cast<int32_t>(std::round(drop_m)),
                85, 2200
            ));
            ws.biome_id[i] = sheet.id_sublimation_pit_field; // [ID 38]
        }
    }

    // -------------------------------------------------------------------------
    // 5. L00_P02 (-260m) 耐性付き 0m盆地縁 5相ランプ緩和 (6回) ＋ 孤立スパイク抑止 (6回)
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
        // fl==3 (1列内陸 z>0) および fl==5 (1列盆地内 z<=0) のマーキング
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
        // fl==4 (2列内陸 z>0 かつ fl==3 に隣接) のマーキング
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
            for (size_t i = 0; i < total; ++i) {
                ws.scratch_elev_i16[i] = ws.elevation_m[i];
            }
            for (int32_t r = 0; r < ih; ++r) {
                for (int32_t c = 0; c < iw; ++c) {
                    const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
                    const uint32_t fl = ws.scratch_aux_u32[idx];
                    if (fl == 0U) continue;
                    const int32_t z0 = ws.scratch_elev_i16[idx];
                    int32_t min_n = 32700;
                    for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                        const int32_t nb = get_sphere_neighbor_index_l00_fb(c, r, d, iw, ih);
                        if (nb >= 0 && ws.scratch_elev_i16[nb] < min_n) {
                            min_n = ws.scratch_elev_i16[nb];
                        }
                    }
                    if (fl == 1U) {
                        ws.elevation_m[idx] = static_cast<int16_t>(std::clamp<int32_t>(z0, 275, 295));
                    } else if (fl == 2U) {
                        ws.elevation_m[idx] = static_cast<int16_t>(std::clamp<int32_t>(z0, -95, -30));
                    } else if (fl == 5U) {
                        ws.elevation_m[idx] = static_cast<int16_t>(std::clamp<int32_t>(std::max<int32_t>(z0, -420), -420, -35));
                    } else if (fl == 3U) {
                        ws.elevation_m[idx] = static_cast<int16_t>(std::clamp<int32_t>(std::min<int32_t>(z0, min_n + 240), 275, 540));
                    } else if (fl == 4U) {
                        ws.elevation_m[idx] = static_cast<int16_t>(std::clamp<int32_t>(std::min<int32_t>(z0, min_n + 380), 275, 960));
                    }
                }
            }
        }
    }

    for (int32_t pass = 0; pass < 6; ++pass) {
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
                        if (z0 > n_mean + 620 && z0 > max_n) {
                            ws.elevation_m[idx] = static_cast<int16_t>(std::clamp<int32_t>(
                                (z0 + max_n * 2) / 3, -2100, 4200
                            ));
                        }
                    }
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 6. 最終 球面論理近傍勾配確定
    // -------------------------------------------------------------------------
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

#endif // FB_S01_L05_P03_SUBLIMATION_TARTARUS_CRYOVOLCANO_HPP
