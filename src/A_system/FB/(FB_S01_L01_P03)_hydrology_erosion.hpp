// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L01_P03_HYDROLOGY_EROSION_HPP
#define FB_S01_L01_P03_HYDROLOGY_EROSION_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 01 (温暖生命圏): 第3幕 [L01-P03] 弱平滑化・水文DAG・谷肩侵食・沿岸確定
// =============================================================================

inline void execute_terran_hydrology_erosion_s01_l01_p03_fb(
    const TerranRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const int32_t w = static_cast<int32_t>(ws.width);
    const int32_t h = static_cast<int32_t>(ws.height);
    const size_t total = static_cast<size_t>(ws.total_cells);

    // 1. ゼロヒープ1パス陸地弱平滑化 ＋ 孤立スパイク除去 (水文DAG実行前)
    for (size_t i = 0; i < total; ++i) {
        ws.scratch_elev_i16[i] = ws.elevation_m[i];
    }

    for (int32_t r = 0; r < h; ++r) {
        for (int32_t c = 0; c < w; ++c) {
            const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(w) + static_cast<size_t>(c);
            const int32_t z0 = static_cast<int32_t>(ws.scratch_elev_i16[idx]);

            int32_t nbr_sum = 0;
            int32_t nbr_cnt = 0;
            int32_t nbr_max = -32768;
            int32_t land_sum = 0;
            int32_t land_cnt = 0;
            bool has_sea_nbr = false;
            bool has_land_nbr = false;

            for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                const int32_t nidx = get_sphere_neighbor_index_l00_fb(c, r, d, w, h);
                if (nidx >= 0) {
                    const int32_t nz = static_cast<int32_t>(ws.scratch_elev_i16[nidx]);
                    nbr_sum += nz;
                    ++nbr_cnt;
                    if (nz > nbr_max) {
                        nbr_max = nz;
                    }
                    if (nz <= static_cast<int32_t>(sheet.sea_level_elevation_m)) {
                        has_sea_nbr = true;
                    } else {
                        has_land_nbr = true;
                        land_sum += nz;
                        ++land_cnt;
                    }
                }
            }

            if (nbr_cnt == 0) {
                continue;
            }

            if (z0 <= static_cast<int32_t>(sheet.sea_level_elevation_m)) {
                // 陸地隣接の直近海底のみ急峻海溝ドロップを和らげる (海面のまま負値厳守)
                if (has_land_nbr && z0 < -260) {
                    const float z_sea = static_cast<float>(z0) * 0.62f + (-180.0f) * 0.38f;
                    ws.elevation_m[idx] = static_cast<int16_t>(std::clamp<int32_t>(
                        static_cast<int32_t>(std::round(z_sea)),
                        -10900,
                        -1
                    ));
                }
                continue;
            }

            const float nbr_mean = static_cast<float>(nbr_sum) / static_cast<float>(nbr_cnt);
            float z_new = static_cast<float>(z0);

            if (z0 > nbr_max && (static_cast<float>(z0) - nbr_mean) > 350.0f) {
                // 孤立スパイク頂点の抑制 (alpha=0.72)
                const float target = (land_cnt > 0) ? (static_cast<float>(land_sum) / static_cast<float>(land_cnt)) : nbr_mean;
                z_new = static_cast<float>(z0) * 0.28f + target * 0.72f;
            } else if (has_sea_nbr) {
                // 海隣接陸セル: Z_SCALE 95x 向けに海岸急崖 (>30 deg) を穏やかに抑制
                if (land_cnt > 0) {
                    const float land_mean = static_cast<float>(land_sum) / static_cast<float>(land_cnt);
                    if ((static_cast<float>(z0) - land_mean) > 70.0f) {
                        z_new = static_cast<float>(z0) * 0.45f + land_mean * 0.55f;
                    } else if (z_new > 220.0f) {
                        z_new = z_new * 0.68f + std::min(land_mean, 165.0f) * 0.32f;
                    }
                }
            } else {
                // 内陸セル: 鋭い3D山脈稜線を潰さぬよう極微小平滑化 (alpha=0.03)
                z_new = static_cast<float>(z0) * 0.97f + nbr_mean * 0.03f;
            }

            const int32_t z_clamped = std::clamp<int32_t>(
                static_cast<int32_t>(std::round(z_new)),
                static_cast<int32_t>(sheet.zero_offset_elevation_m),
                8848
            );
            ws.elevation_m[idx] = static_cast<int16_t>(z_clamped);
        }
    }

    compute_planetary_slope_permille_l00_fb(ws);

    // 2. Planchon-Darboux ピット埋め ＋ 湿潤重み付きDAG累積流量算定 (球面論理 蛇行・極氷遮断)
    solve_planetary_hydrology_dag_meander_l00_fb(
        ws,
        sheet.sea_level_elevation_m,
        static_cast<float>(sheet.delta_river_flow_min),
        true,
        true,
        1U
    );

    // 3. ストリームパワー河道＋谷肩侵食と下流低地・沿岸への土砂堆積
    const float delta_thresh = std::max(3.2f, ws.hydrology_flow_threshold * 0.45f);
    for (int32_t r = 0; r < h; ++r) {
        for (int32_t c = 0; c < w; ++c) {
            const size_t i = static_cast<size_t>(r) * static_cast<size_t>(w) + static_cast<size_t>(c);
            const int16_t z = ws.elevation_m[i];
            if (z <= sheet.sea_level_elevation_m) {
                continue;
            }
            const float flow = ws.flow_accum[i];
            if (flow >= 4.0f) {
                const float stream_power = std::sqrt(flow) * (static_cast<float>(ws.slope_permille[i]) * 0.002f + 0.45f);
                if (z > 160) {
                    const int32_t incise_m = std::clamp<int32_t>(static_cast<int32_t>(stream_power * 6.8f), 1, 340);
                    ws.elevation_m[i] = static_cast<int16_t>(
                        std::max<int32_t>(sheet.zero_offset_elevation_m, static_cast<int32_t>(z) - incise_m)
                    );
                    if (flow >= delta_thresh) {
                        const int32_t shoulder_m = std::max<int32_t>(1, (incise_m * 42) / 100);
                        for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                            const int32_t nidx = get_sphere_neighbor_index_l00_fb(c, r, d, w, h);
                            if (nidx >= 0 && ws.elevation_m[nidx] > 90) {
                                const int32_t nz = static_cast<int32_t>(ws.elevation_m[nidx]);
                                const int32_t drop = std::min<int32_t>(shoulder_m, (nz - 90) / 2);
                                if (drop > 0) {
                                    ws.elevation_m[nidx] = static_cast<int16_t>(
                                        std::max<int32_t>(sheet.zero_offset_elevation_m, nz - drop)
                                    );
                                }
                            }
                        }
                    }
                } else {
                    const float dep_m = std::min(16.0f, stream_power * 0.4f);
                    ws.sediment_m[i] += dep_m;
                }
            }
        }
    }

    // 3b. 河川侵食後の残留孤立スパイク頂点抑制 (周囲球面論理近傍最大値より突出かつ平均+700m超を抑制)
    for (size_t i = 0; i < total; ++i) {
        ws.scratch_elev_i16[i] = ws.elevation_m[i];
    }
    for (int32_t r = 0; r < h; ++r) {
        for (int32_t c = 0; c < w; ++c) {
            const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(w) + static_cast<size_t>(c);
            const int32_t z0 = static_cast<int32_t>(ws.scratch_elev_i16[idx]);
            int32_t nbr_sum = 0;
            int32_t nbr_cnt = 0;
            int32_t nbr_max = -32768;
            for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                const int32_t nidx = get_sphere_neighbor_index_l00_fb(c, r, d, w, h);
                if (nidx >= 0) {
                    const int32_t nz = static_cast<int32_t>(ws.scratch_elev_i16[nidx]);
                    nbr_sum += nz;
                    ++nbr_cnt;
                    if (nz > nbr_max) {
                        nbr_max = nz;
                    }
                }
            }
            if (nbr_cnt > 0 && z0 > nbr_max) {
                const float nbr_mean = static_cast<float>(nbr_sum) / static_cast<float>(nbr_cnt);
                const float spike_gap = static_cast<float>(z0) - nbr_mean;
                if (z0 <= static_cast<int32_t>(sheet.sea_level_elevation_m)) {
                    if (spike_gap > 800.0f) {
                        const float z_clamp = static_cast<float>(z0) * 0.20f + nbr_mean * 0.80f;
                        ws.elevation_m[idx] = static_cast<int16_t>(std::clamp<int32_t>(
                            static_cast<int32_t>(std::round(z_clamp)),
                            -10900,
                            -1
                        ));
                    }
                } else if (spike_gap > 600.0f) {
                    const float z_clamp = static_cast<float>(z0) * 0.15f + nbr_mean * 0.85f;
                    ws.elevation_m[idx] = static_cast<int16_t>(std::clamp<int32_t>(
                        static_cast<int32_t>(std::round(z_clamp)),
                        static_cast<int32_t>(sheet.zero_offset_elevation_m),
                        8848
                    ));
                }
            }
        }
    }

    compute_planetary_slope_permille_l00_fb(ws);

    // 最終地形確定後の水文DAG再構築 (純粋論理格子DAG + 極氷遮断)
    solve_planetary_hydrology_dag_meander_l00_fb(
        ws,
        sheet.sea_level_elevation_m,
        static_cast<float>(sheet.delta_river_flow_min),
        true,
        true,
        1U
    );

    // 4. 沿岸・河口バイオームIDの最終確定 [ID 03, 06, 05, 04] (ID 02 大陸棚は境界外側で保持)
    for (int32_t r = 0; r < h; ++r) {
        for (int32_t c = 0; c < w; ++c) {
            const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(w) + static_cast<size_t>(c);
            const int16_t z = ws.elevation_m[idx];

            bool touches_sea = false;
            for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                const int32_t nidx = get_sphere_neighbor_index_l00_fb(c, r, d, w, h);
                if (nidx >= 0 && ws.elevation_m[nidx] <= sheet.sea_level_elevation_m) {
                    touches_sea = true;
                    break;
                }
            }

            if (z <= sheet.sea_level_elevation_m) {
                if (ws.biome_id[idx] != sheet.id_polar_sea_ice) {
                    if (z >= sheet.coastal_waters_min_elev_m - 5 ||
                        (z >= sheet.shelf_min_elev_m + 20 && ws.elevation_m[idx] > sheet.shelf_min_elev_m)) {
                        // check touches_land explicitly for coastal waters
                        bool touches_land = false;
                        for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                            const int32_t nidx = get_sphere_neighbor_index_l00_fb(c, r, d, w, h);
                            if (nidx >= 0 && ws.elevation_m[nidx] > sheet.sea_level_elevation_m) {
                                touches_land = true;
                                break;
                            }
                        }
                        if (z >= sheet.coastal_waters_min_elev_m - 5 ||
                            (touches_land && z >= sheet.shelf_min_elev_m + 20)) {
                            ws.biome_id[idx] = sheet.id_coastal_waters; // [ID 03]
                        }
                    }
                }
            } else {
                if (ws.biome_id[idx] == sheet.id_polar_ice_sheet) {
                    continue;
                }
                if (touches_sea) {
                    ws.coastal_dist_m[idx] = 0;
                    if (ws.flow_accum[idx] >= delta_thresh && z <= sheet.delta_max_elev_m + 320) {
                        ws.biome_id[idx] = sheet.id_delta_wetland;      // [ID 06] 河口デルタ・湿地
                    } else if (ws.slope_permille[idx] >= sheet.cliff_coast_min_slope_pm || z >= 1050) {
                        ws.biome_id[idx] = sheet.id_cliff_coast;        // [ID 05] 急峻断崖海岸
                    } else if (z <= sheet.beach_max_elev_m + 220 && ws.slope_permille[idx] <= sheet.beach_max_slope_pm + 40U) {
                        ws.biome_id[idx] = sheet.id_sandy_beach_coast;  // [ID 04] 砂浜海岸
                    }
                } else if (ws.flow_accum[idx] >= ws.hydrology_flow_threshold * 0.85f && z <= sheet.delta_max_elev_m + 140) {
                    ws.biome_id[idx] = sheet.id_delta_wetland;          // [ID 06] 大河川下流氾濫原・内陸デルタ湿地
                }
            }
        }
    }
}

#endif // FB_S01_L01_P03_HYDROLOGY_EROSION_HPP
