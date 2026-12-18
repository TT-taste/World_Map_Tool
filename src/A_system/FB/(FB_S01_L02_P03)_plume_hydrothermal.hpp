// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L02_P03_PLUME_HYDROTHERMAL_HPP
#define FB_S01_L02_P03_PLUME_HYDROTHERMAL_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 02 (全球海洋惑星・ハイセアン圏):
//   第3幕 [L02-P03] 有機マントルプルーム海山・カルデラ礁湖・火山群島・熱水裂罅回廊
// 物理条件・判定順 (02_FB_全球海洋惑星.md):
//   1. 最短離隔を保証した 12 個の有機的非円形プルーム (主海山 6 + 二次海山バンク 6)
//      - 昼側海盆 + 夜側氷殻貫通ポリニャの両方に展開
//      - 扁平楕円 + 3D ドメインワープによる自然な火山島弧・カルデラ陥没湖の造形
//   2. 大円構造線に沿って走る滑らかな海底溶岩裂罅・熱水回廊 [ID 17] (面積 0.8〜2.5%)
//   3. 孤立スパイク抑制・物理勾配・DAG 水文更新 [ID 15, 16, 17, 18]
// =============================================================================

inline float smoothstep_l02_p03(float e0, float e1, float x) noexcept {
    const float span = std::max(1.0e-6f, e1 - e0);
    const float t = std::clamp((x - e0) / span, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float quintic_l02_p03(float t_raw) noexcept {
    const float t = std::clamp(t_raw, 0.0f, 1.0f);
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

inline void build_tangent_frame_l02_p03(
    float px, float py, float pz,
    float& ux, float& uy, float& uz,
    float& vx, float& vy, float& vz
) noexcept {
    float rx = 0.0f, ry = 1.0f, rz = 0.0f;
    if (std::abs(py) > 0.90f) {
        rx = 1.0f; ry = 0.0f; rz = 0.0f;
    }
    // u = normalize(ref x P)
    ux = ry * pz - rz * py;
    uy = rz * px - rx * pz;
    uz = rx * py - ry * px;
    const float ulen = std::max(1.0e-5f, std::sqrt(ux * ux + uy * uy + uz * uz));
    ux /= ulen; uy /= ulen; uz /= ulen;
    // v = P x u
    vx = py * uz - pz * uy;
    vy = pz * ux - px * uz;
    vz = px * uy - py * ux;
}

inline void execute_hycean_plume_hydrothermal_s01_l02_p03_fb(
    const HyceanRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x20203030ULL);
    const size_t total = ws.total_cells;
    const int32_t iw = static_cast<int32_t>(ws.width);
    const int32_t ih = static_cast<int32_t>(ws.height);
    const float planet_r_m = 6371000.0f * ws.planet_scale;

    // -------------------------------------------------------------------------
    // 1. 14 個のマントルプルーム配置 (主海山 6 + 二次海山ギヨー 8, 最小離隔距離を保証)
    //    - Plume 0..3 : 昼側温暖海盆の大型カルデラ・火山群島海山
    //    - Plume 4..5 : 夜側氷殻縁〜内部を融解貫通するポリニャ・フィヨルド熱水プルーム
    //    - Plume 6..13: 外洋の平頂ギヨー・浅礁海山バンク
    // -------------------------------------------------------------------------
    static constexpr int32_t NUM_PLUMES = 14;
    struct PlumeSpecST {
        float x, y, z;
        float ux, uy, uz;
        float vx, vy, vz;
        float radius_rad;
        float inv_sx;
        float inv_sy;
        float rot_cos;
        float rot_sin;
        float rim_amp;
        float top_elev;
        float rim_azim_shift;
        bool  is_major;
        bool  has_islets;
    };

    PlumeSpecST plumes[NUM_PLUMES]{};
    const float base_plume_rad = static_cast<float>(sheet.seamount_plume_radius_m) / planet_r_m;

    for (int32_t p = 0; p < NUM_PLUMES; ++p) {
        const bool is_major   = (p < 6);
        const bool is_polynya = (p == 4 || p == 5);
        float px = 1.0f, py = 0.0f, pz = 0.0f;

        for (uint32_t attempt = 0U; attempt < 96U; ++attempt) {
            const uint32_t salt = static_cast<uint32_t>(p * 131 + attempt * 17 + 7);
            const float u_y = hash_signed_float_l00_fb(salt * 29U + 3U, seed32) * (is_major ? 0.70f : 0.78f);
            float lon = 0.0f;
            if (is_polynya) {
                // 夜側氷殻縁 (|lon| ~108..140 deg) に配置して開水湾・融解ポリニャを形成
                const float side = (p == 4) ? +1.0f : -1.0f;
                const float frac = hash_unit_float_l00_fb(salt * 53U + 11U, seed32);
                lon = side * (1.88f + frac * 0.52f);
            } else {
                // 昼側〜明暗境界付近 (lon in [-1.52, +1.52])
                lon = hash_signed_float_l00_fb(salt * 53U + 11U, seed32) * 1.52f;
            }
            const float r_xy = std::sqrt(std::max(0.0f, 1.0f - u_y * u_y));
            px = r_xy * std::cos(lon);
            py = u_y;
            pz = r_xy * std::sin(lon);

            float min_sep = is_major ? 0.42f : 0.28f;
            if (attempt > 64U) {
                min_sep *= 0.72f;
            }
            bool ok = true;
            for (int32_t q = 0; q < p; ++q) {
                const float d = angular_dist_unit_sphere_l00_fb(px, py, pz, plumes[q].x, plumes[q].y, plumes[q].z);
                if (d < min_sep) {
                    ok = false;
                    break;
                }
            }
            if (ok) break;
        }

        PlumeSpecST& ps = plumes[p];
        ps.x = px; ps.y = py; ps.z = pz;
        build_tangent_frame_l02_p03(px, py, pz, ps.ux, ps.uy, ps.uz, ps.vx, ps.vy, ps.vz);

        const float r_var = 0.85f + hash_unit_float_l00_fb(static_cast<uint32_t>(p * 71 + 1), seed32) * 0.35f;
        ps.radius_rad     = base_plume_rad * (is_major ? r_var : (0.72f * r_var));
        const float asp   = 1.15f + hash_unit_float_l00_fb(static_cast<uint32_t>(p * 73 + 3), seed32) * 0.48f;
        ps.inv_sx         = 1.0f / std::sqrt(asp);
        ps.inv_sy         = std::sqrt(asp);
        const float ang   = hash_unit_float_l00_fb(static_cast<uint32_t>(p * 89 + 5), seed32) * 6.2831853f;
        ps.rot_cos        = std::cos(ang);
        ps.rot_sin        = std::sin(ang);
        ps.rim_amp        = is_major ? ((p == 5) ? 260.0f : (1150.0f + 520.0f * hash_unit_float_l00_fb(static_cast<uint32_t>(p * 97 + 2), seed32))) : 160.0f;
        ps.top_elev       = is_polynya
                                ? (-380.0f + 95.0f * hash_signed_float_l00_fb(static_cast<uint32_t>(p * 101 + 4), seed32))
                                : (is_major
                                       ? (-65.0f + 32.0f * hash_signed_float_l00_fb(static_cast<uint32_t>(p * 101 + 4), seed32))
                                       : (-195.0f + 115.0f * hash_signed_float_l00_fb(static_cast<uint32_t>(p * 101 + 4), seed32)));
        ps.rim_azim_shift = hash_unit_float_l00_fb(static_cast<uint32_t>(p * 107 + 8), seed32) * 6.2831853f;
        ps.is_major       = is_major;
        ps.has_islets     = (p < 4);
    }

    // -------------------------------------------------------------------------
    // 2. 5 本の大円構造線に沿った海底溶岩裂罅・熱水回廊 (Thermal Rift) を定義
    // -------------------------------------------------------------------------
    static constexpr int32_t NUM_RIFTS = 5;
    struct RiftArcST {
        float ax, ay, az;
        float bx, by, bz;
        float nx, ny, nz;
        float cos_half_len;
    };
    RiftArcST rifts[NUM_RIFTS]{};
    const int32_t rift_pairs[NUM_RIFTS][2] = {
        { 0, 1 }, { 1, 2 }, { 2, 3 }, { 0, 6 }, { 3, 7 }
    };
    for (int32_t k = 0; k < NUM_RIFTS; ++k) {
        const PlumeSpecST& pa = plumes[rift_pairs[k][0]];
        const PlumeSpecST& pb = plumes[rift_pairs[k][1]];
        float mx = 0.5f * (pa.x + pb.x);
        float my = 0.5f * (pa.y + pb.y);
        float mz = 0.5f * (pa.z + pb.z);
        const float mlen = std::max(1.0e-5f, std::sqrt(mx * mx + my * my + mz * mz));
        mx /= mlen; my /= mlen; mz /= mlen;

        // great-circle plane normal n = normalize(A x B)
        float n_x = pa.y * pb.z - pa.z * pb.y;
        float n_y = pa.z * pb.x - pa.x * pb.z;
        float n_z = pa.x * pb.y - pa.y * pb.x;
        const float nlen = std::max(1.0e-5f, std::sqrt(n_x * n_x + n_y * n_y + n_z * n_z));
        n_x /= nlen; n_y /= nlen; n_z /= nlen;

        // 始点・終点からの余弦しきい値 (海山本体手前まで自然に伸ばす)
        const float full_ang = angular_dist_unit_sphere_l00_fb(pa.x, pa.y, pa.z, pb.x, pb.y, pb.z);
        const float half_ang = std::clamp(full_ang * 0.52f, 0.25f, 1.35f);

        rifts[k].ax = mx; rifts[k].ay = my; rifts[k].az = mz;
        rifts[k].bx = pa.x; rifts[k].by = pa.y; rifts[k].bz = pa.z;
        rifts[k].nx = n_x; rifts[k].ny = n_y; rifts[k].nz = n_z;
        rifts[k].cos_half_len = std::cos(half_ang);
    }

    const float rift_half_w = std::max(0.012f, static_cast<float>(sheet.thermal_rift_half_width_m) / planet_r_m);

    // -------------------------------------------------------------------------
    // 3. プルーム海山・カルデラ・火山群島・熱水裂罅の空間統合評価
    // -------------------------------------------------------------------------
    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i];
        const float y = ws.ny[i];
        const float z = ws.nz[i];

        const float bend_macro  = fbm_noise_3d_l00_fb(x, y, z, 2.3f, 2, seed32 + 199U);
        const float warp_coarse = fbm_noise_3d_l00_fb(x, y, z, 4.5f, 3, seed32 + 73U);
        const float warp_fine   = fbm_noise_3d_l00_fb(x, y, z, 12.5f, 2, seed32 + 109U);
        const float dw_y1       = fbm_noise_3d_l00_fb(y, z, x, 4.5f, 3, seed32 + 137U);
        const float dw_x2       = fbm_noise_3d_l00_fb(x + 0.35f * warp_coarse, y + 0.35f * dw_y1, z, 12.5f, 2, seed32 + 211U);
        const float dw_y2       = fbm_noise_3d_l00_fb(z, x + 0.35f * dw_y1, y + 0.35f * warp_coarse, 12.5f, 2, seed32 + 269U);
        const float island_n    = fbm_noise_3d_l00_fb(x, y, z, 19.5f, 3, seed32 + 157U);

        float best_r_eff     = 10.0f;
        int32_t best_p       = -1;
        float best_azim_ang  = 0.0f;
        for (int32_t p = 0; p < NUM_PLUMES; ++p) {
            const PlumeSpecST& ps = plumes[p];
            const float dot_p = std::clamp(x * ps.x + y * ps.y + z * ps.z, -1.0f, 1.0f);
            if (dot_p < 0.25f) {
                continue;
            }
            // 接平面投影ベクトル + 2段階ベクトル・ドメインワープ (楕円シミ解消・複雑な岬/湾/突角造形)
            const float lu = x * ps.ux + y * ps.uy + z * ps.uz;
            const float lv = x * ps.vx + y * ps.vy + z * ps.vz;
            const float rx = (lu * ps.rot_cos - lv * ps.rot_sin) * ps.inv_sx;
            const float ry = (lu * ps.rot_sin + lv * ps.rot_cos) * ps.inv_sy;
            const float ang_approx = std::acos(dot_p);
            const float planar_r   = std::max(1.0e-5f, std::sqrt(lu * lu + lv * lv));

            const float shift_scale = ps.radius_rad * (planar_r / std::max(ang_approx, 1.0e-5f));
            const float rx_w = rx + shift_scale * (0.36f * warp_coarse + 0.14f * dw_x2);
            const float ry_w = ry + shift_scale * (0.36f * dw_y1 + 0.14f * dw_y2);
            const float ellip_ang_w = std::sqrt(rx_w * rx_w + ry_w * ry_w) * (ang_approx / planar_r);

            const float az_w = std::atan2(ry_w, rx_w);
            const float spur_harmonic = 0.14f * std::cos(3.0f * az_w + ps.rim_azim_shift)
                                      + 0.09f * std::sin(5.0f * az_w - 1.3f * ps.rim_azim_shift);
            const float norm_d = (ellip_ang_w / ps.radius_rad) * (1.0f + spur_harmonic);
            const float r_eff = std::max(0.0f, norm_d + 0.08f * warp_fine);
            if (r_eff < best_r_eff) {
                best_r_eff    = r_eff;
                best_p        = p;
                best_azim_ang = az_w;
            }
        }

        const bool was_ice_shell = (ws.biome_id[i] == sheet.id_nightside_glaciated_shell);

        if (best_p >= 0 && best_r_eff < 1.42f) {
            const PlumeSpecST& ps = plumes[best_p];
            const float abyss_z = static_cast<float>(ws.elevation_m[i]);
            const bool is_polynya_hit    = (best_p == 4 || best_p == 5);
            const bool melt_ice_or_apron = was_ice_shell || (is_polynya_hit && abyss_z > -1800.0f);

            // 夜側氷殻及び湾口海底モレーンエプロン上の熱プルームは中心ほど強く融解 (非反転 smoothstep)
            const float melt_core  = ps.is_major ? (1.0f - smoothstep_l02_p03(0.55f, 1.05f, best_r_eff)) : 0.0f;
            const float melt_apron = ps.is_major ? (1.0f - smoothstep_l02_p03(0.85f, 1.34f, best_r_eff)) : 0.0f;
            float base_floor_z = abyss_z;
            if (melt_ice_or_apron && melt_apron > 0.01f) {
                const float melted_abyss = -2450.0f + warp_coarse * 420.0f;
                base_floor_z = abyss_z + (melted_abyss - abyss_z) * melt_apron;
            }

            // 階段状プラトー段丘プロファイル (急峻な外縁崖 + 浅水環礁棚)
            const float t_base = std::clamp(1.0f - best_r_eff / 1.40f, 0.0f, 1.0f);
            const float q_slope = quintic_l02_p03(t_base);
            const float bench_out = smoothstep_l02_p03(0.22f, 0.34f, t_base) * 0.35f;
            const float bench_mid = smoothstep_l02_p03(0.50f, 0.62f, t_base) * 0.35f;
            const float plateau_w = std::clamp(0.62f * q_slope + bench_out * 0.55f + bench_mid * 0.55f, 0.0f, 1.0f);
            float plume_z = base_floor_z + (ps.top_elev - base_floor_z) * plateau_w;

            // 放射状海底渓谷・ガリ侵食 (水深 -140m 以深の斜面に海底谷を刻み、浅瀬・浜辺直近の異常彫り込みを抑止)
            const float spoke = 0.5f + 0.5f * std::sin(best_azim_ang * 6.0f + warp_coarse * 3.8f + ps.rim_azim_shift);
            const float canyon_depth_gate = 1.0f - smoothstep_l02_p03(-480.0f, -140.0f, plume_z);
            const float canyon_mask = smoothstep_l02_p03(0.38f, 0.54f, best_r_eff)
                                    * (1.0f - smoothstep_l02_p03(1.05f, 1.28f, best_r_eff))
                                    * std::pow(spoke, 3.0f)
                                    * canyon_depth_gate;
            plume_z -= canyon_mask * (280.0f + 260.0f * (0.5f + 0.5f * warp_fine));

            if (ps.is_major) {
                // 深くシャープな中央カルデラ陥没 (-75m .. -240m) + 珊瑚環礁リップ + 急峻な火山山脈弧 (+850..+2,350m)
                const float cald_bowl = std::exp(-(best_r_eff * best_r_eff) / 0.068f);
                plume_z -= cald_bowl * (88.0f + 56.0f * (0.5f + 0.5f * warp_fine));

                if (ps.has_islets) {
                    const float ring_dist = best_r_eff - (0.32f + 0.06f * warp_coarse);
                    const float ring_env  = std::exp(-(ring_dist * ring_dist) / 0.022f);
                    const float az_arc    = 0.50f + 0.36f * std::cos(best_azim_ang + ps.rim_azim_shift)
                                          + 0.24f * std::sin(2.0f * best_azim_ang - ps.rim_azim_shift * 0.7f);
                    const float break_n   = smoothstep_l02_p03(-0.04f, 0.30f, az_arc - 0.33f + island_n * 0.50f);
                    const float raw_uplift = ring_env * break_n;
                    // 水際ベンチ (+25..+145m) で海岸急崖を抑えつつ内陸火山脊を +850..+2,350m へ急峻隆起
                    const float ridge_mod  = 0.74f + 0.26f * std::max(0.0f, island_n + 0.35f * warp_fine);
                    const float coastal_bench = smoothstep_l02_p03(0.16f, 0.44f, raw_uplift) * 95.0f;
                    const float alpine_peak   = std::pow(std::max(0.0f, (raw_uplift - 0.42f) / 0.58f), 1.35f) * ps.rim_amp * ridge_mod;
                    plume_z += coastal_bench + alpine_peak;

                    // 外洋岩礁・火山尖峰小島 (0.56..0.78)
                    const float outer_ring = std::exp(-((best_r_eff - 0.65f) * (best_r_eff - 0.65f)) / 0.011f);
                    const float peak_sel   = smoothstep_l02_p03(0.24f, 0.54f, island_n + 0.25f * warp_fine);
                    plume_z += outer_ring * peak_sel * 420.0f;
                }
            } else {
                // 二次ギヨー海山: 平頂ベンチ (-480m .. -35m) + 鋭い外輪バリアリーフ段差
                const float guyot_cap = 1.0f - smoothstep_l02_p03(0.22f, 0.68f, best_r_eff);
                const float atoll_rim = std::exp(-((best_r_eff - 0.38f) * (best_r_eff - 0.38f)) / 0.012f);
                plume_z += guyot_cap * 125.0f + atoll_rim * 85.0f + warp_fine * 65.0f;
            }

            if (melt_ice_or_apron) {
                // 二段階融解プロファイル: 外周(0.95..1.50)で-28m浅水ハーバー棚へ下げ、中心(0.45..0.90)で海山/ポリニャへ滑らか移行
                const float harbor_t = ps.is_major ? (1.0f - smoothstep_l02_p03(0.95f, 1.50f, best_r_eff)) : 0.0f;
                const float basin_t  = ps.is_major ? (1.0f - smoothstep_l02_p03(0.45f, 0.90f, best_r_eff)) : 0.0f;
                const float shelf_z  = abyss_z + (-28.0f - abyss_z) * harbor_t;
                const float final_z  = shelf_z + (plume_z - shelf_z) * basin_t;
                int32_t zi = static_cast<int32_t>(std::lround(final_z));
                if (zi == sheet.sea_level_elevation_m) {
                    zi = (melt_core >= 0.50f) ? -4 : sheet.zero_offset_elevation_m;
                }
                ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(zi, -10000, 2600));

                const bool preserve_ice = was_ice_shell && (melt_core < 0.32f) && (ws.elevation_m[i] > sheet.sea_level_elevation_m);
                if (!preserve_ice) {
                    const float v_hot = 1.0f - smoothstep_l02_p03(0.15f, 0.85f, best_r_eff);
                    if (v_hot > 0.20f) {
                        ws.volcanic_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
                            static_cast<int32_t>(std::lround(v_hot * 225.0f)), 0, 250));
                    }
                    ws.sublimation_u8[i] = 0U;
                    if (ws.elevation_m[i] > sheet.sea_level_elevation_m) {
                        ws.biome_id[i] = sheet.id_floating_islets;         // [ID 18]
                    } else if (ws.elevation_m[i] >= sheet.caldera_shallows_min_elev_m) {
                        ws.biome_id[i] = sheet.id_caldera_shallows_lagoon; // [ID 16]
                    } else if (ws.elevation_m[i] >= sheet.seamount_plateau_min_elev_m) {
                        ws.biome_id[i] = sheet.id_mega_seamount_plateau;   // [ID 15]
                    } else {
                        ws.biome_id[i] = sheet.id_abyssal_void;            // ポリニャ開水面 [ID 14]
                    }
                }
            } else {
                int32_t zi = static_cast<int32_t>(std::lround(std::max(base_floor_z, plume_z)));
                if (zi == sheet.sea_level_elevation_m) {
                    zi = sheet.zero_offset_elevation_m;
                }
                ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(zi, -10000, 2600));

                // プルーム直上は火山活性が高い (カルデラ底・噴火脊)
                const float v_hot = 1.0f - smoothstep_l02_p03(0.15f, 0.85f, best_r_eff);
                if (v_hot > 0.20f) {
                    ws.volcanic_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
                        static_cast<int32_t>(std::lround(v_hot * 225.0f)), 0, 250));
                }

                ws.sublimation_u8[i] = 0U;
                if (ws.elevation_m[i] > sheet.sea_level_elevation_m) {
                    ws.biome_id[i] = sheet.id_floating_islets;         // [ID 18]
                } else if (ws.elevation_m[i] >= sheet.caldera_shallows_min_elev_m) {
                    ws.biome_id[i] = sheet.id_caldera_shallows_lagoon; // [ID 16]
                } else if (ws.elevation_m[i] >= sheet.seamount_plateau_min_elev_m) {
                    ws.biome_id[i] = sheet.id_mega_seamount_plateau;   // [ID 15]
                }
            }
        }

        // ---------------------------------------------------------------------
        // 4. 有機的蛇行を伴う大円構造線沿い深層海底溶岩裂罅・熱水回廊 [ID 17]
        // ---------------------------------------------------------------------
        if (ws.biome_id[i] != sheet.id_nightside_glaciated_shell &&
            ws.elevation_m[i] <= sheet.thermal_rift_max_elev_m) {
            float min_arc_d = 10.0f;
            float end_fade  = 0.0f;
            for (int32_t k = 0; k < NUM_RIFTS; ++k) {
                const RiftArcST& rk = rifts[k];
                const float dot_mid = x * rk.ax + y * rk.ay + z * rk.az;
                if (dot_mid < rk.cos_half_len) {
                    continue;
                }
                const float signed_plane_d = x * rk.nx + y * rk.ny + z * rk.nz;
                const float rift_meander = 0.068f * bend_macro + 0.052f * warp_coarse + 0.020f * warp_fine;
                const float dist_line = std::abs(signed_plane_d + rift_meander);
                const float e_w = smoothstep_l02_p03(rk.cos_half_len, std::min(0.99f, rk.cos_half_len + 0.08f), dot_mid);
                if (dist_line < min_arc_d) {
                    min_arc_d = dist_line;
                    end_fade  = e_w;
                }
            }

            const float local_rift_w = rift_half_w * std::clamp(0.78f + 0.40f * warp_coarse, 0.50f, 1.35f);
            if (min_arc_d < local_rift_w * 2.4f && end_fade > 0.05f) {
                const float d_norm = min_arc_d / local_rift_w;
                // 裂罅の断層ショルダー (+440m) + 滑らか中央熱水キャニオン (-920m 掘り下げ・鋸歯抑止)
                const float shoulder = std::exp(-((d_norm - 1.05f) * (d_norm - 1.05f)) / 0.42f) * 440.0f * end_fade;
                const float trench   = std::exp(-(d_norm * d_norm) / 0.36f) * 920.0f * end_fade;
                const float new_z = static_cast<float>(ws.elevation_m[i]) + shoulder - trench;
                ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(
                    static_cast<int32_t>(std::lround(new_z)), -10000, sheet.thermal_rift_max_elev_m));

                if (d_norm <= 0.98f && end_fade >= 0.20f) {
                    ws.biome_id[i]       = sheet.id_thermal_rift; // [ID 17]
                    ws.sublimation_u8[i] = 0U;
                    // 非反転 smoothstep: 中心軸と煙突噴出孔ほど高コントラスト地熱
                    const float axis_hot = (1.0f - smoothstep_l02_p03(0.08f, 0.98f, d_norm)) * end_fade;
                    const float chimney  = smoothstep_l02_p03(-0.08f, 0.45f, island_n + 0.30f * warp_fine);
                    const int32_t v_val  = static_cast<int32_t>(std::lround(165.0f + axis_hot * (55.0f + chimney * 35.0f)));
                    ws.volcanic_u8[i]    = static_cast<uint8_t>(std::clamp<int32_t>(v_val, 0, 255));
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 5. 海岸急崖・海底崖の段丘緩和 (2パス) + 孤立 1 セルスパイクダンパ (4パス, 球面論理近傍厳密参照)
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
                    if (z0 > 0 && n_min <= 0 && (z0 - n_min) > 520) {
                        ws.elevation_m[idx] = static_cast<int16_t>(std::max<int32_t>(12, std::min<int32_t>(z0, n_min + 480)));
                    } else if (z0 <= 0 && n_max > 0 && (n_max - z0) > 540) {
                        ws.elevation_m[idx] = static_cast<int16_t>(std::min<int32_t>(-8, std::max<int32_t>(z0, n_max - 500)));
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
                    if (z0 > n_max && (z0 - n_mean) > 780) {
                        ws.elevation_m[idx] = static_cast<int16_t>(std::min<int32_t>(z0, n_mean + 580));
                    } else if (z0 < n_min && (n_mean - z0) > 780) {
                        ws.elevation_m[idx] = static_cast<int16_t>(std::max<int32_t>(z0, n_mean - 580));
                    }
                }
            }
        }
    }

    compute_planetary_slope_permille_l00_fb(ws);
    solve_planetary_hydrology_dag_meander_l00_fb(ws, sheet.sea_level_elevation_m, 48.0f, true, true, 2U);
}

#endif // FB_S01_L02_P03_PLUME_HYDROTHERMAL_HPP
