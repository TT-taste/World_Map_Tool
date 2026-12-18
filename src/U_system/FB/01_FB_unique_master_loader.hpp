// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef U_SYSTEM_FB_01_FB_UNIQUE_MASTER_LOADER_HPP
#define U_SYSTEM_FB_01_FB_UNIQUE_MASTER_LOADER_HPP

// ============================================================================
// U_system 機能ブロック: 01_FB_unique_master_loader
// 仕様書: src/U_system/01_FB_docs/01_FB_unique_master_loader.md
// 責務:
//   - 1:1 マスター変換済み RAW バイナリ (planet_coords.bin, planet_biome_master.bin,
//     planet_river_edges.bin, 任意 fixed_states.bin) の読込・サイズ検証
//   - 基本地形/河川統計量の集計
//   - 地球モード時の主要 9 海峡・2 地峡トポロジー検証 (ST/04 6近傍・ゼロヒープ BFS)
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <system_error>

#include "../../ST/04_PUB_output_geometry.hpp"
#include "../../ST/10_PUB_unique_celestial.hpp"

struct UniqueChokepointSpec01FbST {
    float    src_lon;
    float    src_lat;
    float    dst_lon;
    float    dst_lat;
    float    sep_a_lon;
    float    sep_a_lat;
    float    sep_b_lon;
    float    sep_b_lat;
    uint16_t max_hops;
    uint8_t  is_isthmus;
    uint8_t  cp_id;
};

inline constexpr UniqueChokepointSpec01FbST UNIQUE_EARTH_CHOKEPOINTS_01_FB[UNIQUE_CHOKEPOINT_COUNT_U32] = {
    {  -8.0f,  36.0f,  -3.0f,  36.0f,   0.0f,  0.0f,   0.0f,  0.0f, 20U, 0U, UNIQUE_CP_GIBRALTAR     },
    {  -0.5f,  50.2f,   2.6f,  52.5f,   0.0f,  0.0f,   0.0f,  0.0f, 20U, 0U, UNIQUE_CP_DOVER         },
    {  24.5f,  39.8f,  30.5f,  42.0f,   0.0f,  0.0f,   0.0f,  0.0f, 25U, 0U, UNIQUE_CP_BOSPHORUS     },
    {  52.5f,  26.5f,  58.5f,  25.5f,   0.0f,  0.0f,   0.0f,  0.0f, 25U, 0U, UNIQUE_CP_HORMUZ        },
    {  98.0f,   5.8f, 105.2f,   0.8f,   0.0f,  0.0f,   0.0f,  0.0f, 25U, 0U, UNIQUE_CP_MALACCA       },
    { 104.0f,  -6.5f, 107.0f,  -5.0f,   0.0f,  0.0f,   0.0f,  0.0f, 20U, 0U, UNIQUE_CP_SUNDA         },
    { 139.0f,  41.4f, 142.4f,  41.4f,   0.0f,  0.0f,   0.0f,  0.0f, 18U, 0U, UNIQUE_CP_TSUGARU       },
    { 127.6f,  33.6f, 131.2f,  35.4f,   0.0f,  0.0f,   0.0f,  0.0f, 18U, 0U, UNIQUE_CP_TSUSHIMA      },
    {-171.5f,  64.5f,-166.5f,  67.0f,   0.0f,  0.0f,   0.0f,  0.0f, 22U, 0U, UNIQUE_CP_BERING        },
    {  30.5f,  30.0f,  34.5f,  31.2f,  30.8f, 31.8f,  33.4f, 28.4f, 48U, 1U, UNIQUE_CP_SUEZ          },
    { -82.0f,   8.8f, -77.2f,   8.2f, -79.5f, 10.4f, -79.5f,  7.2f, 48U, 1U, UNIQUE_CP_PANAMA        },
    { -75.0f, -52.5f, -67.8f, -52.5f,   0.0f,  0.0f,   0.0f,  0.0f, 18U, 0U, UNIQUE_CP_MAGELLAN      },
    { 117.5f,  22.5f, 121.5f,  26.0f,   0.0f,  0.0f,   0.0f,  0.0f, 18U, 0U, UNIQUE_CP_TAIWAN        },
    {  42.2f,  13.8f,  44.8f,  12.0f,   0.0f,  0.0f,   0.0f,  0.0f, 18U, 0U, UNIQUE_CP_BAB_EL_MANDEB },
    { 115.6f,  -9.5f, 115.8f,  -7.5f,   0.0f,  0.0f,   0.0f,  0.0f, 14U, 0U, UNIQUE_CP_LOMBOK        },
    {  10.8f,  57.5f,  15.6f,  55.6f,   0.0f,  0.0f,   0.0f,  0.0f, 22U, 0U, UNIQUE_CP_ORESUND       },
    { 131.0f,  33.8f, 135.0f,  34.5f,   0.0f,  0.0f,   0.0f,  0.0f, 16U, 0U, UNIQUE_CP_SETO_INLAND   }
};

inline const char* usys_chokepoint_name_01_fb(uint8_t cp_id) noexcept {
    switch (cp_id) {
        case UNIQUE_CP_GIBRALTAR:     return "Gibraltar_Strait";
        case UNIQUE_CP_DOVER:         return "Dover_Strait";
        case UNIQUE_CP_BOSPHORUS:     return "Bosphorus_Strait";
        case UNIQUE_CP_HORMUZ:        return "Hormuz_Strait";
        case UNIQUE_CP_MALACCA:       return "Malacca_Strait";
        case UNIQUE_CP_SUNDA:         return "Sunda_Strait";
        case UNIQUE_CP_TSUGARU:       return "Tsugaru_Strait";
        case UNIQUE_CP_TSUSHIMA:      return "Tsushima_Strait";
        case UNIQUE_CP_BERING:        return "Bering_Strait";
        case UNIQUE_CP_SUEZ:          return "Suez_Isthmus";
        case UNIQUE_CP_PANAMA:        return "Panama_Isthmus";
        case UNIQUE_CP_MAGELLAN:      return "Magellan_Strait";
        case UNIQUE_CP_TAIWAN:        return "Taiwan_Strait";
        case UNIQUE_CP_BAB_EL_MANDEB: return "Bab_el_Mandeb";
        case UNIQUE_CP_LOMBOK:        return "Lombok_Strait";
        case UNIQUE_CP_ORESUND:       return "Oresund_Baltic";
        case UNIQUE_CP_SETO_INLAND:   return "Seto_Inland_Sea";
        default:                      return "Unknown_Chokepoint";
    }
}

template <typename ElemT>
inline bool usys_read_exact_bin_01_fb(
    const std::filesystem::path& file_path,
    size_t expected_elems,
    ElemT* out_buf
) noexcept {
    if (out_buf == nullptr || expected_elems == 0U) {
        return false;
    }
    std::error_code ec;
    if (!std::filesystem::exists(file_path, ec) || ec) {
        return false;
    }
    const uintmax_t actual_bytes = std::filesystem::file_size(file_path, ec);
    const uintmax_t expected_bytes =
        static_cast<uintmax_t>(expected_elems) * static_cast<uintmax_t>(sizeof(ElemT));
    if (ec || actual_bytes != expected_bytes) {
        return false;
    }
    std::FILE* fp = nullptr;
#ifdef _WIN32
    fp = _wfopen(file_path.c_str(), L"rb");
#else
    fp = std::fopen(file_path.c_str(), "rb");
#endif
    if (fp == nullptr) {
        return false;
    }
    const size_t read_cnt = std::fread(out_buf, sizeof(ElemT), expected_elems, fp);
    (void)std::fclose(fp);
    return (read_cnt == expected_elems);
}

inline uint32_t usys_lonlat_to_hex_01_fb(
    float lon_deg,
    float lat_deg,
    uint16_t width,
    uint16_t height
) noexcept {
    const double wf = static_cast<double>(width);
    const double hf = static_cast<double>(height);
    double u = std::fmod((static_cast<double>(lon_deg) + 180.0) / 360.0, 1.0);
    if (u < 0.0) {
        u += 1.0;
    }
    const double v = std::clamp((90.0 - static_cast<double>(lat_deg)) / 180.0, 0.0, 0.999999);
    const double xs = u * wf;
    const double ys = v * hf;
    const int32_t r_base = static_cast<int32_t>(std::floor(ys - 0.5));

    int32_t best_u = 0;
    double best_d2 = 1.0e18;
    const int32_t iw = static_cast<int32_t>(width);
    const int32_t ih = static_cast<int32_t>(height);

    for (int32_t dr = -1; dr <= 2; ++dr) {
        const int32_t r = r_base + dr;
        if (r < 0 || r >= ih) {
            continue;
        }
        const double stagger = ((r & 1) != 0) ? 0.5 : 0.0;
        const double dy = ys - (static_cast<double>(r) + 0.5);
        const int32_t c_est = static_cast<int32_t>(std::lround(xs - stagger - 0.5));
        for (int32_t dc = -1; dc <= 1; ++dc) {
            const int32_t c = ((c_est + dc) % iw + iw) % iw;
            double xc = std::fmod(static_cast<double>(c) + stagger + 0.5, wf);
            if (xc < 0.0) {
                xc += wf;
            }
            double dx = xs - xc;
            if (dx > wf * 0.5) {
                dx -= wf;
            } else if (dx < -wf * 0.5) {
                dx += wf;
            }
            const double d2 = dx * dx + (dy * dy) / 12.0;
            if (d2 < best_d2) {
                best_d2 = d2;
                best_u = r * iw + c;
            }
        }
    }
    return static_cast<uint32_t>(best_u);
}

inline bool usys_bfs_reach_01_fb(
    uint32_t src,
    uint32_t dst,
    bool want_land,
    int16_t sea_level_m,
    uint16_t width,
    uint16_t height,
    uint32_t max_hops,
    const int16_t* elev_m,
    uint32_t* bfs_queue,
    uint32_t* bfs_stamp,
    uint32_t& io_epoch
) noexcept {
    const uint32_t total = static_cast<uint32_t>(width) * static_cast<uint32_t>(height);
    if (src >= total || dst >= total || elev_m == nullptr || bfs_queue == nullptr || bfs_stamp == nullptr) {
        return false;
    }
    const bool src_land = (elev_m[src] >= sea_level_m);
    const bool dst_land = (elev_m[dst] >= sea_level_m);
    if (src_land != want_land || dst_land != want_land) {
        return false;
    }
    if (src == dst) {
        return true;
    }

    ++io_epoch;
    if (io_epoch == 0U) {
        for (uint32_t i = 0U; i < total; ++i) {
            bfs_stamp[i] = 0U;
        }
        io_epoch = 1U;
    }
    const uint32_t stamp = io_epoch;
    uint32_t q_head = 0U;
    uint32_t q_tail = 0U;
    bfs_queue[q_tail++] = src;
    bfs_stamp[src] = stamp;

    uint32_t layer_end = q_tail;
    uint32_t dist = 0U;
    const int32_t iw = static_cast<int32_t>(width);
    const int32_t ih = static_cast<int32_t>(height);

    while (q_head < q_tail) {
        if (q_head == layer_end) {
            ++dist;
            if (dist >= max_hops) {
                break;
            }
            layer_end = q_tail;
        }
        const uint32_t u = bfs_queue[q_head++];
        const int32_t ur = static_cast<int32_t>(u / static_cast<uint32_t>(iw));
        const int32_t uc = static_cast<int32_t>(u % static_cast<uint32_t>(iw));
        for (int32_t d = 0; d < 6; ++d) {
            const int32_t v_i = hex_row_stagger_neighbor_index_st04(uc, ur, d, iw, ih);
            if (v_i < 0) {
                continue;
            }
            const uint32_t v = static_cast<uint32_t>(v_i);
            if (bfs_stamp[v] == stamp) {
                continue;
            }
            if ((elev_m[v] >= sea_level_m) != want_land) {
                continue;
            }
            if (v == dst) {
                return true;
            }
            bfs_stamp[v] = stamp;
            bfs_queue[q_tail++] = v;
        }
    }
    return false;
}

inline UniqueCelestialDiagCode execute_unique_master_loader_01_fb(
    const UniqueCelestialConfigST& cfg,
    const std::filesystem::path& fixed_states_override,
    UniqueCelestialWorkspaceST& ws,
    UniqueCelestialMetricsST& out_metrics
) noexcept {
    out_metrics = UniqueCelestialMetricsST{};
    if (cfg.map_width == 0U || cfg.map_height == 0U) {
        out_metrics.diag_code = FAIL_UNIQUE_INVALID_DIMENSIONS;
        return FAIL_UNIQUE_INVALID_DIMENSIONS;
    }

    const uint32_t total_u32 = static_cast<uint32_t>(cfg.map_width) * static_cast<uint32_t>(cfg.map_height);
    const size_t total = static_cast<size_t>(total_u32);
    out_metrics.grid_width = cfg.map_width;
    out_metrics.grid_height = cfg.map_height;
    out_metrics.total_cells = static_cast<uint64_t>(total_u32);

    if (ws.elev_m == nullptr || ws.biome_id == nullptr || ws.river_edges == nullptr ||
        ws.bfs_queue_u32 == nullptr || ws.bfs_stamp_u32 == nullptr ||
        ws.cell_capacity < total_u32 || cfg.raw_dir[0] == '\0') {
        out_metrics.diag_code = FAIL_UNIQUE_NULL_PTR;
        return FAIL_UNIQUE_NULL_PTR;
    }

    const std::filesystem::path raw_dir(cfg.raw_dir);
    if (!usys_read_exact_bin_01_fb<int16_t>(raw_dir / "planet_coords.bin", total, ws.elev_m) ||
        !usys_read_exact_bin_01_fb<uint8_t>(raw_dir / "planet_biome_master.bin", total, ws.biome_id) ||
        !usys_read_exact_bin_01_fb<uint8_t>(raw_dir / "planet_river_edges.bin", total, ws.river_edges)) {
        out_metrics.diag_code = FAIL_UNIQUE_INPUT_READ_ERROR;
        return FAIL_UNIQUE_INPUT_READ_ERROR;
    }
    out_metrics.raw_loaded_ok = 1U;

    if (cfg.use_fixed_states != 0U) {
        if (ws.fixed_cell_states == nullptr) {
            out_metrics.diag_code = FAIL_UNIQUE_NULL_PTR;
            return FAIL_UNIQUE_NULL_PTR;
        }
        const std::filesystem::path fs_path =
            fixed_states_override.empty() ? (raw_dir / "fixed_states.bin") : fixed_states_override;
        if (!usys_read_exact_bin_01_fb<uint16_t>(fs_path, total, ws.fixed_cell_states)) {
            out_metrics.diag_code = FAIL_UNIQUE_INPUT_READ_ERROR;
            return FAIL_UNIQUE_INPUT_READ_ERROR;
        }
        out_metrics.fixed_states_loaded = 1U;
    }

    int32_t emin = std::numeric_limits<int32_t>::max();
    int32_t emax = std::numeric_limits<int32_t>::min();
    uint32_t land_cnt = 0U;
    uint32_t sea_cnt = 0U;
    uint32_t riv_cells = 0U;
    uint32_t riv_edge_dir_cnt = 0U;

    for (size_t i = 0U; i < total; ++i) {
        const int32_t e = static_cast<int32_t>(ws.elev_m[i]);
        if (e < emin) emin = e;
        if (e > emax) emax = e;
        if (e >= cfg.sea_level_m) {
            ++land_cnt;
        } else {
            ++sea_cnt;
        }
        const uint8_t rm = ws.river_edges[i];
        if (rm != 0U) {
            ++riv_cells;
            for (int d = 0; d < 6; ++d) {
                if ((rm & static_cast<uint8_t>(1U << static_cast<unsigned>(d))) != 0U) {
                    ++riv_edge_dir_cnt;
                }
            }
        }
    }
    out_metrics.elev_min_m = emin;
    out_metrics.elev_max_m = emax;
    out_metrics.land_cells = land_cnt;
    out_metrics.sea_cells  = sea_cnt;
    out_metrics.river_cells = riv_cells;
    out_metrics.river_edges = riv_edge_dir_cnt / 2U;

    if (cfg.verify_chokepoints != 0U && cfg.celestial_type == 1U) {
        for (uint32_t i = 0U; i < total_u32; ++i) {
            ws.bfs_stamp_u32[i] = 0U;
        }
        uint32_t epoch = 0U;
        const uint32_t cfg_max_hops = (cfg.max_chokepoint_bfs_hops > 0U) ? cfg.max_chokepoint_bfs_hops : 48U;

        for (uint32_t k = 0U; k < UNIQUE_CHOKEPOINT_COUNT_U32; ++k) {
            const UniqueChokepointSpec01FbST& cp = UNIQUE_EARTH_CHOKEPOINTS_01_FB[k];
            const uint32_t max_hops = (cp.max_hops > 0U) ? static_cast<uint32_t>(cp.max_hops) : cfg_max_hops;
            const uint32_t src = usys_lonlat_to_hex_01_fb(cp.src_lon, cp.src_lat, cfg.map_width, cfg.map_height);
            const uint32_t dst = usys_lonlat_to_hex_01_fb(cp.dst_lon, cp.dst_lat, cfg.map_width, cfg.map_height);

            bool ok = false;
            if (cp.is_isthmus == 0U) {
                ok = usys_bfs_reach_01_fb(
                    src, dst, false, cfg.sea_level_m, cfg.map_width, cfg.map_height,
                    max_hops, ws.elev_m, ws.bfs_queue_u32, ws.bfs_stamp_u32, epoch
                );
            } else {
                const bool land_ok = usys_bfs_reach_01_fb(
                    src, dst, true, cfg.sea_level_m, cfg.map_width, cfg.map_height,
                    max_hops, ws.elev_m, ws.bfs_queue_u32, ws.bfs_stamp_u32, epoch
                );
                const uint32_t sa = usys_lonlat_to_hex_01_fb(cp.sep_a_lon, cp.sep_a_lat, cfg.map_width, cfg.map_height);
                const uint32_t sb = usys_lonlat_to_hex_01_fb(cp.sep_b_lon, cp.sep_b_lat, cfg.map_width, cfg.map_height);
                const bool sea_connected = usys_bfs_reach_01_fb(
                    sa, sb, false, cfg.sea_level_m, cfg.map_width, cfg.map_height,
                    max_hops, ws.elev_m, ws.bfs_queue_u32, ws.bfs_stamp_u32, epoch
                );
                ok = land_ok && !sea_connected;
            }

            ++out_metrics.chokepoints_checked;
            const uint32_t bit = (uint32_t{1} << static_cast<unsigned>(cp.cp_id));
            if (ok) {
                out_metrics.chokepoint_pass_mask |= bit;
                ++out_metrics.chokepoints_passed;
            } else {
                out_metrics.chokepoint_fail_mask |= bit;
            }
        }
        if (out_metrics.chokepoint_fail_mask != 0U) {
            out_metrics.diag_code = FAIL_UNIQUE_CHOKEPOINT_FAILED;
            return FAIL_UNIQUE_CHOKEPOINT_FAILED;
        }
    }

    out_metrics.diag_code = PASS_UNIQUE_SUCCESS;
    return PASS_UNIQUE_SUCCESS;
}

#endif // U_SYSTEM_FB_01_FB_UNIQUE_MASTER_LOADER_HPP
