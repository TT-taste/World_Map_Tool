// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L03_P02_TIDAL_CYCLOID_LINEA_HPP
#define FB_S01_L03_P02_TIDAL_CYCLOID_LINEA_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 03 (潮汐破砕・内部海氷殻惑星・エウロパ型): 第2幕 [L03-P02]
//   潮汐屈曲応力と 10 本の連結サイクロイド大円リネア [ID 23] + 連続内部海露出リード [ID 24]
//   - ws.moisture_u8 にリネア中心からの符号付き横断距離 s_d (128 ± 100*s_d) を格納し、
//     三角形線形補間でも中央地溝のゼロ交差が 100% 連続線条となりビーズ途切れを根絶
//   - 主幹 3 本の高引張区間で 0.7..1.4% の連続深淵塩水リード [ID 24] を開口 (仕様上限 2.0% 以内厳守)
// =============================================================================

inline float smoothstep_l03_p02(float e0, float e1, float x) noexcept {
    if (e1 <= e0) {
        return (x >= e1) ? 1.0f : 0.0f;
    }
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline void execute_europa_tidal_cycloid_linea_s01_l03_p02_fb(
    const EuropaRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    static constexpr float PI_VAL      = 3.14159265358979323846f;
    static constexpr int32_t NUM_LINEA = 10;

    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x30302020ULL);
    const size_t   total  = ws.total_cells;

    struct LineaArcST {
        float nx, ny, nz;
        float ax, ay, az;
        float bx, by, bz;
        float half_width_rad;
        float cos_half_len;
        float ridge_amp_m;
        float cyc_phase;
        float cyc_freq;
        float cyc_amp;
        float open_bias;
        bool  is_primary;
        bool  can_open_lead;
    };

    const float hw_scale = std::clamp(static_cast<float>(sheet.linea_half_width_m) / 22000.0f, 0.70f, 1.45f);
    const float base_rot = hash_signed_float_l00_fb(13U, seed32) * PI_VAL;
    LineaArcST arcs[NUM_LINEA]{};

    for (int32_t k = 0; k < NUM_LINEA; ++k) {
        LineaArcST& lk = arcs[k];
        lk.is_primary    = (k < 5);
        lk.can_open_lead = (k < 3);

        const float u_n_base = lk.is_primary
                                   ? (-0.68f + 0.34f * static_cast<float>(k))
                                   : (-0.75f + 0.37f * static_cast<float>(k - 5));
        const float u_n   = std::clamp(u_n_base + hash_signed_float_l00_fb(static_cast<uint32_t>(k * 23 + 5), seed32) * 0.16f, -0.88f, 0.88f);
        const float lon_n = base_rot + static_cast<float>(k) * 2.39996323f
                          + hash_signed_float_l00_fb(static_cast<uint32_t>(k * 37 + 11), seed32) * 0.35f;
        const float rxy_n = std::sqrt(std::max(0.0f, 1.0f - u_n * u_n));
        lk.nx = rxy_n * std::cos(lon_n);
        lk.ny = u_n;
        lk.nz = rxy_n * std::sin(lon_n);

        float ref_x = (std::abs(lk.ny) < 0.85f) ? 0.0f : 1.0f;
        float ref_y = (std::abs(lk.ny) < 0.85f) ? 1.0f : 0.0f;
        float ux = ref_y * lk.nz;
        float uy = -ref_x * lk.nz;
        float uz = ref_x * lk.ny - ref_y * lk.nx;
        const float ulen = std::max(1.0e-6f, std::sqrt(ux * ux + uy * uy + uz * uz));
        ux /= ulen; uy /= ulen; uz /= ulen;

        const float vx = lk.ny * uz - lk.nz * uy;
        const float vy = lk.nz * ux - lk.nx * uz;
        const float vz = lk.nx * uy - lk.ny * ux;

        const float theta_a = hash_unit_float_l00_fb(static_cast<uint32_t>(k * 59 + 19), seed32) * 2.0f * PI_VAL;
        const float ca = std::cos(theta_a), sa = std::sin(theta_a);
        lk.ax = ux * ca + vx * sa;
        lk.ay = uy * ca + vy * sa;
        lk.az = uz * ca + vz * sa;
        lk.bx = lk.ny * lk.az - lk.nz * lk.ay;
        lk.by = lk.nz * lk.ax - lk.nx * lk.az;
        lk.bz = lk.nx * lk.ay - lk.ny * lk.ax;

        lk.half_width_rad = (lk.is_primary
                                 ? (0.028f + 0.007f * hash_unit_float_l00_fb(static_cast<uint32_t>(k * 71 + 29), seed32))
                                 : (0.020f + 0.005f * hash_unit_float_l00_fb(static_cast<uint32_t>(k * 73 + 31), seed32))) * hw_scale;
        lk.cos_half_len   = (k == 0 || k == 2) ? -1.0f : (-0.38f - 0.50f * hash_unit_float_l00_fb(static_cast<uint32_t>(k * 89 + 41), seed32));
        lk.ridge_amp_m    = lk.is_primary
                                ? (295.0f + 145.0f * hash_unit_float_l00_fb(static_cast<uint32_t>(k * 101 + 7), seed32))
                                : (210.0f + 100.0f * hash_unit_float_l00_fb(static_cast<uint32_t>(k * 107 + 13), seed32));
        lk.cyc_phase      = hash_unit_float_l00_fb(static_cast<uint32_t>(k * 113 + 3), seed32) * 2.0f * PI_VAL;
        lk.cyc_freq       = 3.0f + 2.0f * std::floor(hash_unit_float_l00_fb(static_cast<uint32_t>(k * 127 + 9), seed32) * 2.9f);
        lk.cyc_amp        = lk.is_primary ? 0.032f : 0.026f;
        lk.open_bias      = hash_signed_float_l00_fb(static_cast<uint32_t>(k * 139 + 17), seed32) * 0.45f;
    }

    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i];
        const float y = ws.ny[i];
        const float z = ws.nz[i];

        const float bend_coarse = fbm_noise_3d_l00_fb(x, y, z, 3.0f, 3, seed32 + 13U);
        const float warp_fine   = fbm_noise_3d_l00_fb(y, z, x, 6.8f, 2, seed32 + 53U);
        const float stress_n    = fbm_noise_3d_l00_fb(z, x, y, 2.4f, 3, seed32 + 97U);

        const float cos2_sub = x * x;
        const float polar_t  = y * y;
        float stress_kpa = 22.0f + 24.0f * (0.58f * cos2_sub + 0.42f * polar_t) + std::max(0.0f, stress_n) * 22.0f;

        float best_d_norm   = 10.0f;
        float best_signed_d = 0.0f;
        float second_d_norm = 10.0f;
        int32_t best_k      = -1;
        float best_end_fade = 0.0f;
        float best_arc_u    = 0.0f;

        for (int32_t k = 0; k < NUM_LINEA; ++k) {
            const LineaArcST& lk = arcs[k];
            const float dot_a = x * lk.ax + y * lk.ay + z * lk.az;
            if (dot_a < lk.cos_half_len) {
                continue;
            }
            const float dot_b     = x * lk.bx + y * lk.by + z * lk.bz;
            const float arc_u     = std::atan2(dot_b, dot_a);
            const float cyc_cusp  = (std::abs(std::sin(lk.cyc_freq * arc_u + lk.cyc_phase)) - 0.55f) * lk.cyc_amp;
            const float plane_d   = x * lk.nx + y * lk.ny + z * lk.nz;
            const float signed_m  = plane_d + cyc_cusp + 0.044f * bend_coarse + 0.006f * warp_fine;
            const float dist_line = std::abs(signed_m);
            const float end_fade  = (lk.cos_half_len <= -0.98f)
                                        ? 1.0f
                                        : smoothstep_l03_p02(lk.cos_half_len, std::min(0.98f, lk.cos_half_len + 0.14f), dot_a);
            if (end_fade <= 0.02f) {
                continue;
            }

            const float local_hw = lk.half_width_rad * std::clamp(0.88f + 0.24f * stress_n, 0.72f, 1.28f);
            const float d_norm   = dist_line / std::max(1.0e-4f, local_hw);

            if (d_norm < best_d_norm) {
                second_d_norm = best_d_norm;
                best_d_norm   = d_norm;
                best_signed_d = signed_m / std::max(1.0e-4f, local_hw);
                best_k        = k;
                best_end_fade = end_fade;
                best_arc_u    = arc_u;
            } else if (d_norm < second_d_norm) {
                second_d_norm = d_norm;
            }
        }

        if (best_d_norm < 1.15f && second_d_norm < 1.35f) {
            const float j1 = 1.0f - best_d_norm / 1.15f;
            const float j2 = 1.0f - second_d_norm / 1.35f;
            stress_kpa += j1 * j2 * 34.0f;
        }
        ws.tidal_stress_kpa[i] = static_cast<uint16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::lround(stress_kpa)), 0, 120));
        ws.temperature_u8[i]   = static_cast<uint8_t>(std::clamp<int32_t>(26 + static_cast<int32_t>((1.0f - polar_t) * 32.0f), 0, 255));

        if (best_k >= 0 && best_d_norm <= 1.38f && best_end_fade > 0.05f) {
            const LineaArcST& lk = arcs[best_k];
            const float orig_z = static_cast<float>(ws.elevation_m[i]);

            const float shoulder = std::exp(-((best_d_norm - 0.70f) * (best_d_norm - 0.70f)) / 0.09f) * lk.ridge_amp_m * best_end_fade;
            const float trough   = std::exp(-(best_d_norm * best_d_norm) / 0.13f) * (lk.is_primary ? 360.0f : 245.0f) * best_end_fade;

            const float terra_blend = smoothstep_l03_p02(320.0f, 1200.0f, orig_z);
            const float sculpted_z  = (orig_z * (1.0f - 0.42f * (1.0f - terra_blend))) + shoulder - trough * (1.0f + 0.50f * terra_blend);

            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::lround(sculpted_z)), -1600, 2250));

            // 1.38 以内で連続 SDF 符号付き距離を格納 (0=範囲外, 3..253=128 + 100*signed_d -> 中央 128 がゼロ交差連続線)
            const int32_t sdf_u8 = std::clamp<int32_t>(
                static_cast<int32_t>(std::lround(128.0f + std::clamp(best_signed_d, -1.25f, 1.25f) * 100.0f)), 3, 253);
            ws.moisture_u8[i] = static_cast<uint8_t>(sdf_u8);

            if (best_d_norm <= 1.00f && best_end_fade >= 0.25f) {
                // 主幹 3 本の高応力連続区間で内部海露出リード [ID 24] を開口 (仕様上限 2.0% 以内・0.55..1.35% 狙い)
                const float along_wave = std::sin(best_arc_u * 2.0f + lk.cyc_phase * 0.7f + lk.open_bias);
                const float seg_open   = smoothstep_l03_p02(0.14f, 0.44f, along_wave + 0.22f * bend_coarse) * best_end_fade;
                const bool  open_lead  = lk.can_open_lead &&
                                         (seg_open >= 0.28f) &&
                                         (best_d_norm < 0.46f) &&
                                         (static_cast<int32_t>(ws.tidal_stress_kpa[i]) + 2 >= static_cast<int32_t>(sheet.ocean_lead_stress_thresh_kpa));

                if (open_lead) {
                    const float lead_t  = 1.0f - smoothstep_l03_p02(0.05f, 0.46f, best_d_norm);
                    const float depth_z = static_cast<float>(sheet.ocean_lead_max_elev_m) - 240.0f - lead_t * 680.0f * seg_open;
                    ws.elevation_m[i]   = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::lround(depth_z)), -1600, -180));
                    ws.biome_id[i]      = sheet.id_exposed_ocean_lead; // [ID 24]
                    ws.volcanic_u8[i]   = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::lround(115.0f + lead_t * 65.0f)), 0, 255));
                } else {
                    ws.biome_id[i] = sheet.id_tiger_stripe_fractures; // [ID 23]
                }
            }
        }
    }

    compute_planetary_slope_permille_l00_fb(ws);
}

#endif // FB_S01_L03_P02_TIDAL_CYCLOID_LINEA_HPP
