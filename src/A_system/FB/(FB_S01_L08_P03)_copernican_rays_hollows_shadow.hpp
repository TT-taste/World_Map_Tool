// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L08_P03_COPERNICAN_RAYS_HOLLOWS_SHADOW_HPP
#define FB_S01_L08_P03_COPERNICAN_RAYS_HOLLOWS_SHADOW_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"
#include "(FB_S01_L08_P01)_anorthosite_terra_multiring.hpp"
#include "(FB_S01_L08_P02)_basalt_mare_contraction_rupes.hpp"

// =============================================================================
// 天体クラス 08 (不毛岩石・無大気衝突惑星・月/水星型): 第3幕 [L08-P03]
//   - 4個 極域永久影（PSR）深部クレーター掘削 ＋ コールドトラップ水氷 [ID 63] (256分位 1.0%, 0.2..2.0%)
//   - 4個 コペルニクス紀新鮮放射条クレーター（Ray System）[ID 60] (接平面方位角・全球約 5.5..7.2%)
//   - 256分位による昇華陥没ホロウ群・火砕噴出原 [ID 62] (全球約 2.1%, 0.5..4.0%)
//   - ID 58 (41..44%) / ID 57 (31..36%) 双方向分位均衡 ＋ 6パス スパイク・0m崖抑止 (Spike=0)
// =============================================================================

inline void execute_mercurian_copernican_rays_hollows_shadow_s01_l08_p03_fb(
    const MercurianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    static constexpr float PI_VAL          = 3.14159265358979323846f;
    static constexpr int32_t NUM_POLAR_PSR = 4;
    static constexpr int32_t NUM_RAYS      = 5;

    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x80803030ULL);
    const size_t   total  = ws.total_cells;
    const int32_t  iw     = static_cast<int32_t>(ws.width);
    const int32_t  ih     = static_cast<int32_t>(ws.height);

    // -------------------------------------------------------------------------
    // 1. 極域永久影 (PSR) 深部クレーター 4箇所掘削 ＆ 水氷コールドトラップ [ID 63] (1.0%)
    // -------------------------------------------------------------------------
    float px_p[NUM_POLAR_PSR]{}, py_p[NUM_POLAR_PSR]{}, pz_p[NUM_POLAR_PSR]{}, pr_p[NUM_POLAR_PSR]{};
    for (int32_t p = 0; p < NUM_POLAR_PSR; ++p) {
        const bool north = (p < 2);
        const float lat_p = (north ? 1.0f : -1.0f)
                          * (1.36f + hash_unit_float_l00_fb(static_cast<uint32_t>(p * 37 + 5), seed32) * 0.14f);
        const float lon_p = ((p & 1) == 0 ? -1.4f : 1.7f)
                          + hash_signed_float_l00_fb(static_cast<uint32_t>(p * 61 + 13), seed32) * 0.75f;
        px_p[p] = std::cos(lat_p) * std::cos(lon_p);
        py_p[p] = std::sin(lat_p);
        pz_p[p] = std::cos(lat_p) * std::sin(lon_p);
        pr_p[p] = 0.088f + hash_unit_float_l00_fb(static_cast<uint32_t>(p * 83 + 19), seed32) * 0.025f;
    }

    size_t psr_cand = 0U;
    float  psr_min = 1.0e9f, psr_max = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float abs_lat = std::abs(y);
        const float sub_rad = static_cast<float>(ws.substellar_mrad[i]) * 0.001f;
        const float temp_f  = 225.0f * std::max(0.0f, std::cos(sub_rad)) * (1.0f - abs_lat * 0.72f) + 16.0f;
        ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(temp_f)), 10, 255));

        const float polar_warp = fbm_noise_3d_l00_fb(x, y, z, 9.0f, 2, seed32 + 19U);
        float psr_depth = 0.0f;
        for (int32_t p = 0; p < NUM_POLAR_PSR; ++p) {
            const float ang = angular_dist_unit_sphere_l00_fb(x, y, z, px_p[p], py_p[p], pz_p[p]) /
                              (1.0f + 0.15f * polar_warp);
            if (ang < pr_p[p] * 1.45f) {
                const float u = ang / pr_p[p];
                if (u < 1.0f) {
                    const float bowl = std::cos(u * 1.5707963f);
                    const float dig  = bowl * bowl * 2150.0f;
                    const int32_t target_z = static_cast<int32_t>(std::round(static_cast<float>(ws.elevation_m[i]) - dig));
                    ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(target_z, -5800, 6800));
                    psr_depth = std::max(psr_depth, bowl * bowl);
                }
                const float rim = std::exp(-((u - 1.0f) * (u - 1.0f)) / (2.0f * 0.16f * 0.16f));
                ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(
                    ws.elevation_m[i] + static_cast<int32_t>(std::round(rim * 420.0f)), -5800, 6800
                ));
            }
        }

        if (psr_depth > 0.05f || (abs_lat > 0.90f && ws.elevation_m[i] <= sheet.cold_trap_max_elev_m)) {
            if (psr_depth > 0.15f && ws.elevation_m[i] > sheet.cold_trap_max_elev_m) {
                ws.elevation_m[i] = static_cast<int16_t>(-120 - static_cast<int32_t>(std::round(psr_depth * 420.0f)));
            }
            if (ws.elevation_m[i] <= sheet.cold_trap_max_elev_m) {
                const float cold_sc = psr_depth * 2.2f + std::max(0.0f, abs_lat - 0.88f) * 4.5f;
                ws.bedrock_m[i] = cold_sc;
                if (cold_sc < psr_min) psr_min = cold_sc;
                if (cold_sc > psr_max) psr_max = cold_sc;
                ++psr_cand;
            } else {
                ws.bedrock_m[i] = -1.0e9f;
            }
        } else {
            ws.bedrock_m[i] = -1.0e9f;
        }
    }

    if (psr_cand > 0U) {
        const float span = std::max(1.0e-5f, psr_max - psr_min);
        uint32_t hist[256]{};
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > -1.0e8f) {
                const float u = std::clamp((ws.bedrock_m[i] - psr_min) / span, 0.0f, 1.0f);
                const uint32_t b = std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f));
                ++hist[b];
            }
        }
        const uint64_t target_psr = std::min<uint64_t>(psr_cand, static_cast<uint64_t>(0.0105f * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t p_bin = 200U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= target_psr) {
                p_bin = static_cast<uint32_t>(b);
                break;
            }
        }
        const float psr_cut = psr_min + (static_cast<float>(p_bin) / 256.0f) * span;
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] >= psr_cut) {
                ws.biome_id[i]       = sheet.id_polar_cold_trap_water_ice; // [ID 63]
                ws.temperature_u8[i] = std::min<uint8_t>(ws.temperature_u8[i], sheet.cold_trap_temp_max);
                ws.moisture_u8[i]    = 225U;
            }
        }
    }

    // -------------------------------------------------------------------------
    // 2. 5個 コペルニクス紀 新鮮非対称放射条クレーター（Ray System）[ID 60] (256分位・全球約 6.3%)
    // -------------------------------------------------------------------------
    float rx[NUM_RAYS]{}, ry[NUM_RAYS]{}, rz[NUM_RAYS]{};
    float ex[NUM_RAYS]{}, ey[NUM_RAYS]{}, ez[NUM_RAYS]{};
    float nx_t[NUM_RAYS]{}, ny_t[NUM_RAYS]{}, nz_t[NUM_RAYS]{};
    float rr[NUM_RAYS]{};

    for (int32_t c = 0; c < NUM_RAYS; ++c) {
        float cand_x = 1.0f, cand_y = 0.0f, cand_z = 0.0f;
        for (int32_t att = 0; att < 24; ++att) {
            const float yv = -0.62f + hash_unit_float_l00_fb(static_cast<uint32_t>(c * 97 + att * 17 + 7), seed32) * 1.24f;
            const float rxy = std::sqrt(std::max(0.0f, 1.0f - yv * yv));
            const float lon = -PI_VAL + (static_cast<float>(c) + 0.5f) * (2.0f * PI_VAL / static_cast<float>(NUM_RAYS))
                            + hash_signed_float_l00_fb(static_cast<uint32_t>(c * 53 + att * 11), seed32) * 0.42f;
            cand_x = rxy * std::cos(lon);
            cand_y = yv;
            cand_z = rxy * std::sin(lon);
            bool close = false;
            for (int32_t prev = 0; prev < c; ++prev) {
                if (angular_dist_unit_sphere_l00_fb(cand_x, cand_y, cand_z, rx[prev], ry[prev], rz[prev]) < 0.54f) {
                    close = true;
                    break;
                }
            }
            if (!close) break;
        }
        rx[c] = cand_x; ry[c] = cand_y; rz[c] = cand_z;
        rr[c] = 0.052f + hash_unit_float_l00_fb(static_cast<uint32_t>(c * 71 + 29), seed32) * 0.018f;

        // 接平面基底ベクトル (ex,ey,ez), (nx_t,ny_t,nz_t)
        float tx0 = (std::abs(ry[c]) < 0.85f) ? 0.0f : 1.0f;
        float ty0 = (std::abs(ry[c]) < 0.85f) ? 1.0f : 0.0f;
        float ux = ty0 * rz[c], uy = -tx0 * rz[c], uz = tx0 * ry[c] - ty0 * rx[c];
        const float ulen = std::max(1.0e-5f, std::sqrt(ux * ux + uy * uy + uz * uz));
        ex[c] = ux / ulen; ey[c] = uy / ulen; ez[c] = uz / ulen;
        nx_t[c] = ry[c] * ez[c] - rz[c] * ey[c];
        ny_t[c] = rz[c] * ex[c] - rx[c] * ez[c];
        nz_t[c] = rx[c] * ey[c] - ry[c] * ex[c];
    }

    size_t ray_cand_cnt = 0U;
    for (size_t i = 0; i < total; ++i) {
        if (ws.biome_id[i] == sheet.id_polar_cold_trap_water_ice) {
            ws.bedrock_m[i] = -1.0e9f;
            continue;
        }
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float warp_r = fbm_noise_3d_l00_fb(x, y, z, 6.4f, 2, seed32 + 211U);

        float best_ray_str = 0.0f;
        for (int32_t c = 0; c < NUM_RAYS; ++c) {
            const float ang = angular_dist_unit_sphere_l00_fb(x, y, z, rx[c], ry[c], rz[c]);
            if (ang > 0.56f) continue;

            if (ang < rr[c]) {
                // 新鮮クレーターボウル + 中央峰 + リムテラス
                const float u = ang / rr[c];
                const float bw = std::cos(u * 1.5707963f);
                const float rim = std::exp(-((u - 0.92f) * (u - 0.92f)) / (2.0f * 0.14f * 0.14f)) * 780.0f;
                const float pk  = (u < 0.22f) ? (1.0f - u / 0.22f) * 520.0f : 0.0f;
                const int32_t z_cr = static_cast<int32_t>(std::round(static_cast<float>(ws.elevation_m[i]) * 0.55f - bw * bw * 980.0f + rim + pk));
                ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(z_cr, -5800, 6800));
                best_ray_str = std::max(best_ray_str, 1.0f);
            } else {
                // 接平面方位角を非対称ドメインワープして伸長するティコ/コペルニクス型光条フィラメントを生成
                const float dx = x - rx[c], dy = y - ry[c], dz = z - rz[c];
                const float pu = dx * ex[c] + dy * ey[c] + dz * ez[c];
                const float pv = dx * nx_t[c] + dy * ny_t[c] + dz * nz_t[c];
                const float az = std::atan2(pv, pu) + warp_r * 0.28f;
                const float ca = std::cos(az), sa = std::sin(az);
                const float asym_dir = 0.35f + 0.65f * std::pow(0.5f + 0.5f * std::cos(az - (static_cast<float>(c) * 1.97f + 0.6f)), 1.3f);
                const float n_lobe = 0.5f + 0.5f * fbm_noise_3d_l00_fb(ca, sa, static_cast<float>(c) * 0.41f, 3.2f, 2, seed32 + static_cast<uint32_t>(c * 131));
                const float n_fil  = 1.0f - std::abs(fbm_noise_3d_l00_fb(ca * 2.1f, sa * 2.1f, static_cast<float>(c) * 0.73f, 3.8f, 2, seed32 + static_cast<uint32_t>(c * 179)));
                const float ray_lobe = std::clamp(
                    (std::pow(n_lobe, 2.0f) * 0.38f + std::pow(n_fil, 3.4f) * 0.88f) * asym_dir,
                    0.0f, 1.0f
                );
                const float falloff = 1.0f - smoothstep_l08_p01(rr[c] * 0.85f, 0.54f, ang);
                const float collar  = (ang < rr[c] * 1.42f)
                                        ? (1.0f - smoothstep_l08_p01(rr[c] * 0.88f, rr[c] * 1.42f, ang)) * 0.88f
                                        : 0.0f;
                const float str = std::clamp(std::max(ray_lobe * falloff * 1.75f, collar), 0.0f, 1.0f);
                best_ray_str = std::max(best_ray_str, str);
            }
        }

        if (best_ray_str > 0.08f &&
            ws.biome_id[i] != sheet.id_lobate_thrust_scarp &&
            ws.biome_id[i] != sheet.id_multi_ring_basin_floor) {
            ws.bedrock_m[i] = best_ray_str;
            ++ray_cand_cnt;
        } else {
            ws.bedrock_m[i] = -1.0e9f;
        }
        // 外縁微弱光条ハロー (70..134)
        if (best_ray_str > 0.12f) {
            const uint8_t ray_halo = static_cast<uint8_t>(std::clamp<int32_t>(
                static_cast<int32_t>(std::round(64.0f + best_ray_str * 120.0f)), 64, 134
            ));
            if (ray_halo > ws.sublimation_u8[i]) ws.sublimation_u8[i] = ray_halo;
        }
    }

    if (ray_cand_cnt > 0U) {
        uint32_t hist[256]{};
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > 0.0f) {
                const uint32_t b = std::min<uint32_t>(255U, static_cast<uint32_t>(std::clamp(ws.bedrock_m[i], 0.0f, 1.0f) * 255.0f));
                ++hist[b];
            }
        }
        const uint64_t target_ray = std::min<uint64_t>(ray_cand_cnt, static_cast<uint64_t>(0.064f * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t r_bin = 128U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= target_ray) { r_bin = static_cast<uint32_t>(b); break; }
        }
        const float ray_cut = std::max(0.18f, static_cast<float>(r_bin) / 256.0f);
        const float r_span  = std::max(0.05f, 1.0f - ray_cut);
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] >= ray_cut) {
                ws.biome_id[i] = sheet.id_ray_system_ejecta_rim; // [ID 60]
                const float rn = std::clamp((ws.bedrock_m[i] - ray_cut) / r_span, 0.0f, 1.0f);
                ws.sublimation_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
                    static_cast<int32_t>(std::round(138.0f + rn * 114.0f)), 138, 252
                ));
            }
        }
    }

    // -------------------------------------------------------------------------
    // 3. 256分位による 昇華陥没ホロウ群・火砕噴出原 [ID 62] (全球約 2.1%, 0.5..4.0%)
    // -------------------------------------------------------------------------
    size_t hol_cnt = 0U;
    float  h_min = 1.0e9f, h_max = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        if ((ws.biome_id[i] == sheet.id_mare_basalt_regolith_plains || ws.biome_id[i] == sheet.id_anorthositic_cratered_highlands) &&
            std::abs(ws.ny[i]) < 0.86f) {
            const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
            const float cl1 = fbm_noise_3d_l00_fb(x, y, z, 5.4f, 3, seed32 + 313U);
            const float cl2 = fbm_noise_3d_l00_fb(y, z, x, 11.8f, 2, seed32 + 349U);
            const float insol = static_cast<float>(ws.temperature_u8[i]) / 255.0f;
            const float rim_a = static_cast<float>(ws.sublimation_u8[i]) / 255.0f;
            const float hsc = cl1 * 0.72f + cl2 * 0.34f + insol * 0.38f + rim_a * 0.35f;
            ws.bedrock_m[i] = hsc;
            if (hsc < h_min) h_min = hsc;
            if (hsc > h_max) h_max = hsc;
            ++hol_cnt;
        } else {
            ws.bedrock_m[i] = -1.0e9f;
        }
    }

    if (hol_cnt > 0U) {
        const float span = std::max(1.0e-5f, h_max - h_min);
        uint32_t hist[256]{};
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > -1.0e8f) {
                const float u = std::clamp((ws.bedrock_m[i] - h_min) / span, 0.0f, 1.0f);
                const uint32_t b = std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f));
                ++hist[b];
            }
        }
        const uint64_t target_hol = std::min<uint64_t>(hol_cnt / 4U, static_cast<uint64_t>(0.021f * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t h_bin = 230U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= target_hol) {
                h_bin = static_cast<uint32_t>(b);
                break;
            }
        }
        const float hol_cut = h_min + (static_cast<float>(h_bin) / 256.0f) * span;
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] >= hol_cut) {
                const float hu = std::clamp((ws.bedrock_m[i] - hol_cut) / std::max(0.05f, h_max - hol_cut), 0.0f, 1.0f);
                ws.biome_id[i]    = sheet.id_sublimation_hollow_pyro_vents; // [ID 62]
                ws.volcanic_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(132.0f + hu * 120.0f)), 132, 252));
            } else if (ws.bedrock_m[i] > hol_cut - 0.16f) {
                // 周囲の暗色火砕灰（Pyroclastic）外輪ハロー (0..127)
                const float ash_t = std::clamp(1.0f - (hol_cut - ws.bedrock_m[i]) / 0.16f, 0.0f, 1.0f);
                ws.volcanic_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(ash_t * 126.0f)), 0, 127));
            }
        }
    }

    // -------------------------------------------------------------------------
    // 4. ID 57 (33.5..37.5%) / ID 58 (<= 48.0%) 双方向分位安定化
    // -------------------------------------------------------------------------
    size_t n57 = 0U, n58 = 0U;
    for (size_t i = 0; i < total; ++i) {
        if (ws.biome_id[i] == sheet.id_mare_basalt_regolith_plains) ++n57;
        else if (ws.biome_id[i] == sheet.id_anorthositic_cratered_highlands) ++n58;
    }
    const size_t min_57 = static_cast<size_t>(0.335f * static_cast<float>(total));
    const size_t max_57 = static_cast<size_t>(0.375f * static_cast<float>(total));
    if (n57 < min_57 && n58 > min_57 - n57) {
        float e_min = 1.0e9f, e_max = -1.0e9f;
        for (size_t i = 0; i < total; ++i) {
            if (ws.biome_id[i] == sheet.id_anorthositic_cratered_highlands) {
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
                const uint32_t b = std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f));
                ++hist[b];
            }
        }
        const uint64_t need = static_cast<uint64_t>(static_cast<size_t>(0.355f * static_cast<float>(total)) - n57);
        uint64_t accum = 0ULL;
        uint32_t e_bin = 10U;
        for (uint32_t b = 0U; b < 256U; ++b) {
            accum += hist[b];
            if (accum >= need) { e_bin = b; break; }
        }
        const float e_cut = e_min + (static_cast<float>(e_bin) / 256.0f) * span;
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] <= e_cut) {
                ws.biome_id[i] = sheet.id_mare_basalt_regolith_plains; // [ID 57]
            }
        }
    } else if (n57 > max_57) {
        float e_min = 1.0e9f, e_max = -1.0e9f;
        for (size_t i = 0; i < total; ++i) {
            if (ws.biome_id[i] == sheet.id_mare_basalt_regolith_plains) {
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
                const uint32_t b = std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f));
                ++hist[b];
            }
        }
        const uint64_t need = static_cast<uint64_t>(n57 - static_cast<size_t>(0.355f * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t e_bin = 240U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= need) { e_bin = static_cast<uint32_t>(b); break; }
        }
        const float e_cut = e_min + (static_cast<float>(e_bin) / 256.0f) * span;
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] >= e_cut) {
                ws.biome_id[i] = sheet.id_anorthositic_cratered_highlands; // [ID 58]
            }
        }
    }
    n58 = 0U;
    for (size_t i = 0; i < total; ++i) {
        if (ws.biome_id[i] == sheet.id_anorthositic_cratered_highlands) ++n58;
    }
    const size_t max_58 = static_cast<size_t>(0.485f * static_cast<float>(total));
    if (n58 > max_58) {
        float e_min = 1.0e9f, e_max = -1.0e9f;
        for (size_t i = 0; i < total; ++i) {
            if (ws.biome_id[i] == sheet.id_anorthositic_cratered_highlands) {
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
                const uint32_t b = std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f));
                ++hist[b];
            }
        }
        const uint64_t need = static_cast<uint64_t>(n58 - static_cast<size_t>(0.470f * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t e_bin = 10U;
        for (uint32_t b = 0U; b < 256U; ++b) {
            accum += hist[b];
            if (accum >= need) { e_bin = b; break; }
        }
        const float e_cut = e_min + (static_cast<float>(e_bin) / 256.0f) * span;
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] <= e_cut) {
                ws.biome_id[i] = sheet.id_mare_basalt_regolith_plains; // [ID 57]
            }
        }
    }

    // -------------------------------------------------------------------------
    // 5. 6パス 孤立スパイク抑止 (== 0) ＋ 0m境界スロープ安定化 (Coast Cliff >30° < 1%)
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
                        } else if (std::abs(z0) <= 680 && (std::abs(z0 - min_n) > 850 || std::abs(max_n - z0) > 850)) {
                            z_new = (z0 * 3 + n_mean * 2) / 5;
                        }
                        ws.elevation_m[idx] = static_cast<int16_t>(std::clamp<int32_t>(z_new, -5800, 6800));
                    }
                }
            }
        }
    }

    compute_planetary_slope_permille_l00_fb(ws);
}

#endif // FB_S01_L08_P03_COPERNICAN_RAYS_HOLLOWS_SHADOW_HPP
