// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L03_P01_ICE_SHELL_REGIO_HPP
#define FB_S01_L03_P01_ICE_SHELL_REGIO_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 03 (潮汐破砕・内部海氷殻惑星・エウロパ型): 第1幕 [L03-P01]
//   全球凍結帯状氷原 [ID 21] / 古代安定氷殻小大陸 [ID 22] / 多重環パリンプセスト [ID 27]
//   - 高反射帯状氷原は微細交差尾根 (+75m..+295m) を保持
//   - 古代暗色テラは明確な山岳稜線と段丘構造 (+340m..+2,080m) でクレイ陰影にもくっきり出現
//   - 4個の多重環パリンプセスト [ID 27] (約 1.7..2.8%)
// =============================================================================

inline float smoothstep_l03_p01(float e0, float e1, float x) noexcept {
    if (e1 <= e0) {
        return (x >= e1) ? 1.0f : 0.0f;
    }
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float quintic_l03_p01(float t) noexcept {
    const float c = std::clamp(t, 0.0f, 1.0f);
    return c * c * c * (c * (c * 6.0f - 15.0f) + 10.0f);
}

inline void build_tangent_frame_l03_p01(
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

inline void execute_europa_ice_shell_regio_s01_l03_p01_fb(
    const EuropaRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    static constexpr float PI_VAL        = 3.14159265358979323846f;
    static constexpr float GOLDEN_ANGLE  = 2.39996322972865332f;
    static constexpr int32_t NUM_CRATONS = 5;
    static constexpr int32_t NUM_BASINS  = 4;

    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x30301010ULL);
    const size_t   total  = ws.total_cells;

    struct CratonSpecST {
        float x, y, z;
        float ux, uy, uz;
        float vx, vy, vz;
        float radius_rad;
        float rot_cos, rot_sin;
        float inv_sx, inv_sy;
        float amp_m;
        float azim_phase;
    };

    const float craton_lon_base = hash_signed_float_l00_fb(101U, seed32) * PI_VAL;
    CratonSpecST cratons[NUM_CRATONS]{};
    for (int32_t c = 0; c < NUM_CRATONS; ++c) {
        const float u_base = -0.60f + 0.30f * static_cast<float>(c);
        const float u_jitt = hash_signed_float_l00_fb(static_cast<uint32_t>(c * 29 + 7), seed32) * 0.14f;
        const float u      = std::clamp(u_base + u_jitt, -0.76f, 0.76f);
        const float lon    = craton_lon_base + static_cast<float>(c) * GOLDEN_ANGLE
                           + hash_signed_float_l00_fb(static_cast<uint32_t>(c * 43 + 17), seed32) * 0.36f;
        const float r_xy   = std::sqrt(std::max(0.0f, 1.0f - u * u));
        CratonSpecST& cs   = cratons[c];
        cs.x = r_xy * std::cos(lon);
        cs.y = u;
        cs.z = r_xy * std::sin(lon);
        build_tangent_frame_l03_p01(cs.x, cs.y, cs.z, cs.ux, cs.uy, cs.uz, cs.vx, cs.vy, cs.vz);

        const float rot = hash_signed_float_l00_fb(static_cast<uint32_t>(c * 61 + 5), seed32) * PI_VAL;
        cs.rot_cos    = std::cos(rot);
        cs.rot_sin    = std::sin(rot);
        const float asp = 1.24f + 0.32f * hash_unit_float_l00_fb(static_cast<uint32_t>(c * 71 + 3), seed32);
        cs.inv_sx     = 1.0f / std::sqrt(asp);
        cs.inv_sy     = std::sqrt(asp);
        cs.radius_rad = 0.380f + 0.072f * hash_unit_float_l00_fb(static_cast<uint32_t>(c * 83 + 19), seed32);
        cs.amp_m      = 1040.0f + 460.0f * hash_unit_float_l00_fb(static_cast<uint32_t>(c * 97 + 23), seed32);
        cs.azim_phase = hash_unit_float_l00_fb(static_cast<uint32_t>(c * 113 + 31), seed32) * 2.0f * PI_VAL;
    }

    struct BasinSpecST {
        float x, y, z;
        float ux, uy, uz;
        float vx, vy, vz;
        float rot_cos, rot_sin;
        float inv_sx, inv_sy;
        float radius_rad;
        float phase;
    };

    struct RegioCraterST {
        float x, y, z;
        float r_rad;
        float depth_m;
    };
    static constexpr int32_t NUM_REGIO_CRATERS = 16;
    RegioCraterST reg_craters[NUM_REGIO_CRATERS]{};
    for (int32_t rc = 0; rc < NUM_REGIO_CRATERS; ++rc) {
        const uint32_t hr = static_cast<uint32_t>(rc * 67 + 19);
        const float u_c = hash_signed_float_l00_fb(hr, seed32 ^ 0x7135U) * 0.80f;
        const float l_c = hash_signed_float_l00_fb(hr + 11U, seed32 ^ 0x2491U) * PI_VAL;
        const float rxy_c = std::sqrt(std::max(0.0f, 1.0f - u_c * u_c));
        reg_craters[rc].x = rxy_c * std::cos(l_c);
        reg_craters[rc].y = u_c;
        reg_craters[rc].z = rxy_c * std::sin(l_c);
        reg_craters[rc].r_rad = 0.045f + 0.068f * hash_unit_float_l00_fb(hr + 23U, seed32);
        reg_craters[rc].depth_m = 210.0f + 280.0f * hash_unit_float_l00_fb(hr + 37U, seed32);
    }

    const float basin_scale = std::clamp(static_cast<float>(sheet.basin_radius_m) / 115000.0f, 0.70f, 1.50f);
    BasinSpecST basins[NUM_BASINS]{};
    const float basin_lon_base = hash_signed_float_l00_fb(307U, seed32) * PI_VAL;
    for (int32_t b = 0; b < NUM_BASINS; ++b) {
        float best_bx = 0.0f, best_by = 0.0f, best_bz = 1.0f;
        for (int32_t attempt = 0; attempt < 24; ++attempt) {
            const float u_b = (-0.56f + 0.37f * static_cast<float>(b))
                            + hash_signed_float_l00_fb(static_cast<uint32_t>(b * 53 + attempt * 11), seed32) * 0.22f;
            const float uc  = std::clamp(u_b, -0.76f, 0.76f);
            const float lon = basin_lon_base + static_cast<float>(b) * 1.62f
                            + hash_signed_float_l00_fb(static_cast<uint32_t>(b * 79 + attempt * 19), seed32) * 0.45f;
            const float rxy = std::sqrt(std::max(0.0f, 1.0f - uc * uc));
            const float tx  = rxy * std::cos(lon);
            const float ty  = uc;
            const float tz  = rxy * std::sin(lon);
            bool spaced = true;
            for (int32_t prev = 0; prev < b; ++prev) {
                if (angular_dist_unit_sphere_l00_fb(tx, ty, tz, basins[prev].x, basins[prev].y, basins[prev].z) < 0.72f) {
                    spaced = false;
                    break;
                }
            }
            best_bx = tx; best_by = ty; best_bz = tz;
            if (spaced) {
                break;
            }
        }
        BasinSpecST& bs = basins[b];
        bs.x = best_bx; bs.y = best_by; bs.z = best_bz;
        build_tangent_frame_l03_p01(bs.x, bs.y, bs.z, bs.ux, bs.uy, bs.uz, bs.vx, bs.vy, bs.vz);
        const float b_rot = hash_signed_float_l00_fb(static_cast<uint32_t>(b * 107 + 29), seed32) * PI_VAL;
        bs.rot_cos = std::cos(b_rot);
        bs.rot_sin = std::sin(b_rot);
        const float b_asp = 1.18f + 0.28f * hash_unit_float_l00_fb(static_cast<uint32_t>(b * 119 + 31), seed32);
        bs.inv_sx  = 1.0f / std::sqrt(b_asp);
        bs.inv_sy  = std::sqrt(b_asp);
        bs.radius_rad = (0.195f + 0.042f * hash_unit_float_l00_fb(static_cast<uint32_t>(b * 131 + 41), seed32)) * basin_scale;
        bs.phase      = hash_unit_float_l00_fb(static_cast<uint32_t>(b * 149 + 59), seed32) * 2.0f * PI_VAL;
    }

    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i];
        const float y = ws.ny[i];
        const float z = ws.nz[i];

        const float warp_coarse = fbm_noise_3d_l00_fb(x, y, z, 3.6f, 3, seed32 + 23U);
        const float warp_cross  = fbm_noise_3d_l00_fb(y, z, x, 5.2f, 2, seed32 + 41U);
        const float warp_fine   = fbm_noise_3d_l00_fb(z, x, y, 11.0f, 3, seed32 + 61U);
        const float ridge_fold  = 1.0f - std::abs(fbm_noise_3d_l00_fb(x, y, z, 9.2f, 3, seed32 + 89U));
        const float plain_rdg_a = 1.0f - std::abs(fbm_noise_3d_l00_fb(x + 0.25f * warp_coarse, y, z, 15.0f, 2, seed32 + 127U));
        const float plain_rdg_b = 1.0f - std::abs(fbm_noise_3d_l00_fb(z, x + 0.25f * warp_cross, y, 18.0f, 2, seed32 + 163U));

        // 1. 高反射平滑帯状氷原 [ID 21]: 微細圧縮尾根を伴う全球基底氷殻 (+70m .. +295m)
        const float cross_ridges = std::max(std::pow(plain_rdg_a, 2.8f), std::pow(plain_rdg_b, 2.8f)) * 96.0f;
        float elev = 152.0f + warp_coarse * 54.0f + warp_cross * 28.0f + std::pow(ridge_fold, 2.2f) * 38.0f + cross_ridges;
        uint8_t bid    = sheet.id_high_albedo_ridged_plains;
        uint8_t sub_u8 = 0U;

        // 2. 古代安定氷殻小大陸・暗色テラ [ID 22] (段丘棚 + 険峻山脈尾根 +340m .. +2,080m)
        float best_craton_norm = 10.0f;
        int32_t best_craton    = -1;
        for (int32_t c = 0; c < NUM_CRATONS; ++c) {
            const CratonSpecST& cs = cratons[c];
            const float dot_p = std::clamp(x * cs.x + y * cs.y + z * cs.z, -1.0f, 1.0f);
            if (dot_p < 0.28f) {
                continue;
            }
            const float lu = x * cs.ux + y * cs.uy + z * cs.uz;
            const float lv = x * cs.vx + y * cs.vy + z * cs.vz;
            const float rx = (lu * cs.rot_cos - lv * cs.rot_sin) * cs.inv_sx;
            const float ry = (lu * cs.rot_sin + lv * cs.rot_cos) * cs.inv_sy;
            const float ang_a   = std::acos(dot_p);
            const float plan_r  = std::max(1.0e-5f, std::sqrt(lu * lu + lv * lv));
            const float s_scale = cs.radius_rad * (plan_r / std::max(ang_a, 1.0e-5f));
            const float rx_w    = rx + s_scale * (0.28f * warp_coarse + 0.08f * warp_fine);
            const float ry_w    = ry + s_scale * (0.28f * warp_cross  + 0.08f * warp_fine);
            const float dist_w  = std::sqrt(rx_w * rx_w + ry_w * ry_w) * (ang_a / plan_r);
            const float az_w    = std::atan2(ry_w, rx_w);
            const float lobe    = 1.0f + 0.14f * std::cos(3.0f * az_w + cs.azim_phase)
                                       + 0.08f * std::sin(5.0f * az_w - 0.7f * cs.azim_phase);
            const float d_norm  = (dist_w / cs.radius_rad) * lobe + 0.04f * warp_fine;
            if (d_norm < best_craton_norm) {
                best_craton_norm = d_norm;
                best_craton      = c;
            }
        }

        if (best_craton >= 0 && best_craton_norm < 1.10f) {
            const CratonSpecST& cs = cratons[best_craton];
            const float tc     = std::clamp(1.0f - best_craton_norm / 1.10f, 0.0f, 1.0f);
            const float bench  = smoothstep_l03_p01(0.0f, 0.16f, tc) * 265.0f;
            const float spine  = std::pow(ridge_fold, 1.5f);
            const float massif = quintic_l03_p01(tc) * (cs.amp_m * (0.38f + 0.62f * spine)
                               + 290.0f * std::max(0.0f, warp_coarse + 0.35f * warp_fine));
            elev += bench + massif;
            // 古代高地 (Regio) 内部の古クレーター痕と緩やかなリム地形彫り込み
            for (int32_t rc = 0; rc < NUM_REGIO_CRATERS; ++rc) {
                const RegioCraterST& cr = reg_craters[rc];
                const float cdot = x * cr.x + y * cr.y + z * cr.z;
                if (cdot > 0.96f) {
                    const float c_ang = std::acos(std::clamp(cdot, -1.0f, 1.0f));
                    const float cu = (c_ang * (1.0f + 0.14f * warp_fine)) / cr.r_rad;
                    if (cu < 1.35f) {
                        const float bowl = (1.0f - smoothstep_l03_p01(0.0f, 0.85f, cu)) * cr.depth_m;
                        const float rim  = std::exp(-std::pow((cu - 0.94f) / 0.18f, 2.0f)) * cr.depth_m * 0.42f;
                        elev += (rim - bowl) * smoothstep_l03_p01(0.10f, 0.35f, tc);
                    }
                }
            }
            if (elev >= static_cast<float>(sheet.terra_min_elev_m)) {
                bid = sheet.id_ancient_stable_terra; // [ID 22]
                if (elev > 1100.0f) {
                    const float frost = std::clamp((elev - 1100.0f) / 850.0f * 0.65f + 0.35f * spine, 0.0f, 1.0f);
                    sub_u8 = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::lround(frost * 105.0f)), 0, 110));
                }
            }
        }

        // 3. パリンプセスト衝突断裂盆地 [ID 27] (楕円歪み・破断孤状リング・放射破砕を加えて脱「的」感)
        float best_basin_norm = 10.0f;
        float best_basin_az   = 0.0f;
        int32_t best_basin    = -1;
        for (int32_t b = 0; b < NUM_BASINS; ++b) {
            const BasinSpecST& bs = basins[b];
            const float dot_p = std::clamp(x * bs.x + y * bs.y + z * bs.z, -1.0f, 1.0f);
            if (dot_p < 0.62f) {
                continue;
            }
            const float lu = x * bs.ux + y * bs.uy + z * bs.uz;
            const float lv = x * bs.vx + y * bs.vy + z * bs.vz;
            const float rx = (lu * bs.rot_cos - lv * bs.rot_sin) * bs.inv_sx;
            const float ry = (lu * bs.rot_sin + lv * bs.rot_cos) * bs.inv_sy;
            const float az = std::atan2(ry, rx);
            const float ang = std::acos(dot_p);
            const float r_ellip = std::sqrt(std::max(1.0e-5f, rx * rx + ry * ry)) / std::max(1.0e-5f, std::sqrt(lu * lu + lv * lv));
            const float r_mod = bs.radius_rad * (1.0f + 0.24f * warp_coarse + 0.12f * warp_cross + 0.14f * std::cos(2.0f * az + bs.phase) + 0.09f * std::sin(3.0f * az - bs.phase));
            const float d_norm = (ang * r_ellip / std::max(0.05f, r_mod)) + 0.06f * warp_fine;
            if (d_norm < best_basin_norm) {
                best_basin_norm = d_norm;
                best_basin_az   = az;
                best_basin      = b;
            }
        }

        if (best_basin >= 0 && best_basin_norm < 1.00f) {
            const BasinSpecST& bs = basins[best_basin];
            const float edge_w      = 1.0f - smoothstep_l03_p01(0.72f, 1.00f, best_basin_norm);
            const float arc_break   = 0.35f + 0.65f * std::clamp(0.55f + 0.45f * std::sin(best_basin_az * 3.0f + bs.phase + 2.4f * warp_coarse) + 0.25f * warp_cross, 0.0f, 1.0f);
            const float rad_rays    = std::pow(std::abs(std::sin(best_basin_az * 7.0f - bs.phase + 1.6f * warp_fine)), 3.0f);
            const float ring_phase  = best_basin_norm * 20.5f + 2.6f * warp_coarse + 1.1f * warp_cross;
            const float ring_cos    = std::cos(ring_phase) * arc_break;
            const float damping     = std::exp(-best_basin_norm * 1.45f);
            const float center_disk = 1.0f - smoothstep_l03_p01(0.0f, 0.26f, best_basin_norm + 0.05f * warp_coarse);
            const float pal_z       = 118.0f + center_disk * 75.0f + ring_cos * damping * 82.0f - rad_rays * 36.0f + warp_fine * 24.0f;
            elev = elev + (pal_z - elev) * edge_w;

            if (best_basin_norm < 0.90f) {
                bid = sheet.id_impact_palimpsest_basin; // [ID 27]
                const float crest_sig = std::clamp(0.18f + 0.62f * (0.5f + 0.5f * ring_cos) * damping + 0.32f * center_disk - 0.30f * rad_rays * best_basin_norm, 0.0f, 1.0f);
                sub_u8 = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::lround(25.0f + crest_sig * 210.0f)), 25, 240));
            }
        }

        ws.elevation_m[i]    = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::lround(elev)), -1600, 2250));
        ws.biome_id[i]       = bid;
        ws.sublimation_u8[i] = sub_u8;
        ws.moisture_u8[i]    = 0U;
        ws.volcanic_u8[i]    = 0U;
    }

    compute_planetary_slope_permille_l00_fb(ws);
}

#endif // FB_S01_L03_P01_ICE_SHELL_REGIO_HPP
