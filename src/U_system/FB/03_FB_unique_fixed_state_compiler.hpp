// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef U_SYSTEM_FB_03_FB_UNIQUE_FIXED_STATE_COMPILER_HPP
#define U_SYSTEM_FB_03_FB_UNIQUE_FIXED_STATE_COMPILER_HPP

// ============================================================================
// U_system 機能ブロック: 03_FB_unique_fixed_state_compiler
// 仕様書: src/U_system/01_FB_docs/03_FB_unique_fixed_state_compiler.md
// 責務:
//   - fixed_cell_states (W*H) を 0..M-1 密採番し、6セクタ配列 (W*H*6) へ展開
//   - 海陸混在エラー (fixed_mix_errors) および単一連結性 (fixed_disconnected_states) 監査
//   - ST/07 完全互換の StateRecordST[M], StateEdgeST[E], SST1/GST1 バイナリ生成
//   - ゼロヒープ契約 (呼出元提供のワークスペース配列・スクラッチのみ使用)
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <system_error>

#include "../../ST/04_PUB_output_geometry.hpp"
#include "../../ST/07_PUB_state_partition.hpp"
#include "../../ST/10_PUB_unique_celestial.hpp"

inline uint32_t usys_hash_u32_03_fb(uint32_t x) noexcept {
    x ^= x >> 16U;
    x *= 0x85EBCA6BU;
    x ^= x >> 13U;
    x *= 0xC2B2AE35U;
    x ^= x >> 16U;
    return x;
}

inline uint32_t usys_floor_pow2_03_fb(uint32_t n) noexcept {
    uint32_t p = 1U;
    while ((p << 1U) <= n && (p << 1U) != 0U) {
        p <<= 1U;
    }
    return p;
}

template <typename HeaderT, typename RecA, typename RecB>
inline bool usys_write_state_bin_03_fb(
    const std::filesystem::path& dst_path,
    const HeaderT& hdr,
    const RecA* arr_a,
    size_t count_a,
    const RecB* arr_b,
    size_t count_b
) noexcept {
    if (dst_path.empty()) {
        return false;
    }
    std::error_code ec;
    const std::filesystem::path parent = dst_path.parent_path();
    if (!parent.empty() && !std::filesystem::exists(parent, ec)) {
        if (!std::filesystem::create_directories(parent, ec) && ec) {
            return false;
        }
    }
    std::FILE* fp = nullptr;
#ifdef _WIN32
    fp = _wfopen(dst_path.c_str(), L"wb");
#else
    fp = std::fopen(dst_path.c_str(), "wb");
#endif
    if (fp == nullptr) {
        return false;
    }
    bool ok = (std::fwrite(&hdr, sizeof(HeaderT), 1U, fp) == 1U);
    if (ok && arr_a != nullptr && count_a > 0U) {
        ok = (std::fwrite(arr_a, sizeof(RecA), count_a, fp) == count_a);
    }
    if (ok && arr_b != nullptr && count_b > 0U) {
        ok = (std::fwrite(arr_b, sizeof(RecB), count_b, fp) == count_b);
    }
    if (std::fflush(fp) != 0) ok = false;
    if (std::fclose(fp) != 0) ok = false;
    return ok;
}

inline UniqueCelestialDiagCode execute_unique_fixed_state_compiler_03_fb(
    const UniqueCelestialConfigST& cfg,
    const std::filesystem::path& out_sst_path,
    const std::filesystem::path& out_gst_path,
    UniqueCelestialWorkspaceST& ws,
    UniqueCelestialMetricsST& io_metrics
) noexcept {
    if (cfg.use_fixed_states == 0U) {
        io_metrics.diag_code = PASS_UNIQUE_SUCCESS;
        return PASS_UNIQUE_SUCCESS;
    }

    if (cfg.map_width == 0U || cfg.map_height == 0U) {
        io_metrics.diag_code = FAIL_UNIQUE_INVALID_DIMENSIONS;
        return FAIL_UNIQUE_INVALID_DIMENSIONS;
    }

    const uint32_t w = static_cast<uint32_t>(cfg.map_width);
    const uint32_t h = static_cast<uint32_t>(cfg.map_height);
    const uint32_t total = w * h;

    if (ws.elev_m == nullptr || ws.biome_id == nullptr || ws.river_edges == nullptr ||
        ws.fixed_cell_states == nullptr || ws.compiled_sector_states == nullptr ||
        ws.compiled_state_records == nullptr || ws.compiled_state_edges == nullptr ||
        ws.bfs_queue_u32 == nullptr || ws.bfs_stamp_u32 == nullptr || ws.scratch_u8 == nullptr ||
        ws.cell_capacity < total || ws.max_state_records == 0U || ws.max_state_edges == 0U) {
        io_metrics.diag_code = FAIL_UNIQUE_NULL_PTR;
        return FAIL_UNIQUE_NULL_PTR;
    }

    StateRecordST* records = static_cast<StateRecordST*>(ws.compiled_state_records);
    StateEdgeST*   edges   = static_cast<StateEdgeST*>(ws.compiled_state_edges);

    // -------------------------------------------------------------------------
    // 1. raw state ID -> dense state ID (0 .. M-1)
    //    すでに 0 .. M-1 密採番済みの永久マスターの場合は ID をそのまま保持する
    // -------------------------------------------------------------------------
    const uint32_t ht_cap  = std::max<uint32_t>(64U, usys_floor_pow2_03_fb(total));
    const uint32_t ht_mask = ht_cap - 1U;
    uint16_t max_raw_id = 0U;
    bool all_below_cap = true;
    for (uint32_t u = 0U; u < total; ++u) {
        const uint16_t rid = ws.fixed_cell_states[u];
        if (rid >= ws.max_state_records || rid >= 65534U) {
            all_below_cap = false;
        }
        if (rid > max_raw_id) {
            max_raw_id = rid;
        }
    }

    uint32_t state_count = 0U;
    bool preserve_permanent = false;
    if (all_below_cap && static_cast<uint32_t>(max_raw_id) + 1U <= ht_cap) {
        const uint32_t cand_m = static_cast<uint32_t>(max_raw_id) + 1U;
        for (uint32_t i = 0U; i < cand_m; ++i) {
            ws.bfs_stamp_u32[i] = 0U;
        }
        for (uint32_t u = 0U; u < total; ++u) {
            ws.bfs_stamp_u32[ws.fixed_cell_states[u]] = 1U;
        }
        preserve_permanent = true;
        for (uint32_t i = 0U; i < cand_m; ++i) {
            if (ws.bfs_stamp_u32[i] == 0U) {
                preserve_permanent = false;
                break;
            }
        }
        if (preserve_permanent) {
            state_count = cand_m;
            for (uint32_t u = 0U; u < total; ++u) {
                const uint16_t sid = ws.fixed_cell_states[u];
                for (uint32_t s = 0U; s < STATE_SECTORS_PER_CELL_U16; ++s) {
                    ws.compiled_sector_states[static_cast<size_t>(u) * STATE_SECTORS_PER_CELL_U16 + s] = sid;
                }
            }
        }
    }

    if (!preserve_permanent) {
        for (uint32_t i = 0U; i < ht_cap; ++i) {
            ws.bfs_stamp_u32[i] = 0U; // 0 = empty, else dense_id + 1
        }
        for (uint32_t u = 0U; u < total; ++u) {
            const uint32_t raw_id = static_cast<uint32_t>(ws.fixed_cell_states[u]);
            uint32_t slot = usys_hash_u32_03_fb(raw_id) & ht_mask;
            uint32_t dense_id = 0U;
            bool found = false;
            for (uint32_t probe = 0U; probe < ht_cap; ++probe) {
                if (ws.bfs_stamp_u32[slot] == 0U) {
                    break;
                }
                if (ws.bfs_queue_u32[slot] == raw_id) {
                    dense_id = ws.bfs_stamp_u32[slot] - 1U;
                    found = true;
                    break;
                }
                slot = (slot + 1U) & ht_mask;
            }
            if (!found) {
                if (state_count >= ws.max_state_records || state_count >= 65534U) {
                    io_metrics.diag_code = FAIL_UNIQUE_FIXED_STATE_INVALID;
                    return FAIL_UNIQUE_FIXED_STATE_INVALID;
                }
                dense_id = state_count++;
                ws.bfs_queue_u32[slot] = raw_id;
                ws.bfs_stamp_u32[slot] = dense_id + 1U;
            }
            ws.fixed_cell_states[u] = static_cast<uint16_t>(dense_id);
            for (uint32_t s = 0U; s < STATE_SECTORS_PER_CELL_U16; ++s) {
                ws.compiled_sector_states[static_cast<size_t>(u) * STATE_SECTORS_PER_CELL_U16 + s] =
                    static_cast<uint16_t>(dense_id);
            }
        }
    }

    // -------------------------------------------------------------------------
    // 2. StateRecordST 初期化・海陸混在監査・6近傍連結性 BFS 監査
    // -------------------------------------------------------------------------
    for (uint32_t sid = 0U; sid < state_count; ++sid) {
        records[sid] = StateRecordST{};
        records[sid].state_id = static_cast<uint16_t>(sid);
        records[sid].representative_cell = UINT32_MAX;
    }

    static constexpr double PI_D = 3.14159265358979323846;
    const double inv_w = 1.0 / static_cast<double>(w);
    const double inv_h = 1.0 / static_cast<double>(h);

    for (uint32_t u = 0U; u < total; ++u) {
        const uint16_t sid = ws.fixed_cell_states[u];
        StateRecordST& rec = records[sid];

        const uint32_t r = u / w;
        const uint32_t c = u % w;
        const double stagger = ((r & 1U) != 0U) ? 0.5 : 0.0;
        const double uc = (static_cast<double>(c) + stagger + 0.5) * inv_w;
        const double vc = std::clamp((static_cast<double>(r) + 0.5) * inv_h, 0.001, 0.999);
        const double lat = (0.5 - vc) * PI_D;
        const double lon = (uc * 2.0 - 1.0) * PI_D;
        const double cos_lat = std::cos(lat);

        rec.centroid_x += static_cast<float>(cos_lat * std::cos(lon));
        rec.centroid_y += static_cast<float>(std::sin(lat));
        rec.centroid_z += static_cast<float>(cos_lat * std::sin(lon));
        rec.area_sectors += STATE_SECTORS_PER_CELL_U16;
        ++rec.intact_hex_count;
        if (rec.representative_cell == UINT32_MAX) {
            rec.representative_cell = u;
        }

        const bool is_land = (ws.elev_m[u] >= cfg.sea_level_m);
        if (is_land) {
            ws.scratch_u8[u] = 1U;
            if ((rec.domain_flags & STATE_DOMAIN_OCEAN) != 0U) {
                ++io_metrics.fixed_mix_errors;
            }
        } else {
            ws.scratch_u8[u] = 0U;
            if (rec.intact_hex_count > 1U && (rec.domain_flags & STATE_DOMAIN_OCEAN) == 0U) {
                ++io_metrics.fixed_mix_errors;
            }
            rec.domain_flags |= STATE_DOMAIN_OCEAN;
        }
        rec.dominant_biome = static_cast<uint8_t>(ws.biome_id[u] & 0x7FU);
        rec.urban_tier_hint = is_land ? 2U : 1U;
    }

    for (uint32_t sid = 0U; sid < state_count; ++sid) {
        StateRecordST& rec = records[sid];
        const float n = static_cast<float>(std::max<uint16_t>(1U, rec.intact_hex_count));
        rec.centroid_x /= n;
        rec.centroid_y /= n;
        rec.centroid_z /= n;
        const float len = std::sqrt(
            rec.centroid_x * rec.centroid_x +
            rec.centroid_y * rec.centroid_y +
            rec.centroid_z * rec.centroid_z
        );
        if (len > 1e-6f) {
            rec.centroid_x /= len;
            rec.centroid_y /= len;
            rec.centroid_z /= len;
        }
    }

    // 連結性監査: 各ステートごとに representative_cell から BFS 走査し全セル到達確認
    for (uint32_t i = 0U; i < total; ++i) {
        ws.bfs_stamp_u32[i] = 0U;
    }
    uint32_t seen_states = 0U;
    uint32_t disconn_cnt = 0U;
    const int32_t iw = static_cast<int32_t>(w);
    const int32_t ih = static_cast<int32_t>(h);

    for (uint32_t seed_u = 0U; seed_u < total; ++seed_u) {
        if (ws.bfs_stamp_u32[seed_u] != 0U) {
            continue;
        }
        const uint16_t sid = ws.fixed_cell_states[seed_u];
        uint32_t qh = 0U;
        uint32_t qt = 0U;
        ws.bfs_queue_u32[qt++] = seed_u;
        ws.bfs_stamp_u32[seed_u] = 1U;
        while (qh < qt) {
            const uint32_t u = ws.bfs_queue_u32[qh++];
            const int32_t ur = static_cast<int32_t>(u / w);
            const int32_t uc = static_cast<int32_t>(u % w);
            for (int32_t d = 0; d < 6; ++d) {
                const int32_t v_i = hex_row_stagger_neighbor_index_st04(uc, ur, d, iw, ih);
                if (v_i < 0) continue;
                const uint32_t v = static_cast<uint32_t>(v_i);
                if (ws.bfs_stamp_u32[v] == 0U && ws.fixed_cell_states[v] == sid) {
                    ws.bfs_stamp_u32[v] = 1U;
                    ws.bfs_queue_u32[qt++] = v;
                }
            }
        }
        if (qt < records[sid].intact_hex_count) {
            ++disconn_cnt;
        }
        ++seen_states;
        (void)seen_states;
    }
    io_metrics.fixed_disconnected_states = disconn_cnt;

    // -------------------------------------------------------------------------
    // 3. 無向隣接グラフ StateEdgeST[E] 構築 (bfs_queue_u32 / bfs_stamp_u32 ハッシュ再利用)
    // -------------------------------------------------------------------------
    for (uint32_t i = 0U; i < ht_cap; ++i) {
        ws.bfs_stamp_u32[i] = 0U;
    }
    uint32_t edge_count = 0U;

    for (uint32_t u = 0U; u < total; ++u) {
        const uint16_t su = ws.fixed_cell_states[u];
        const int32_t ur = static_cast<int32_t>(u / w);
        const int32_t uc = static_cast<int32_t>(u % w);
        const bool u_land = (ws.elev_m[u] >= cfg.sea_level_m);

        for (int32_t d = 0; d < 6; ++d) {
            const int32_t v_i = hex_row_stagger_neighbor_index_st04(uc, ur, d, iw, ih);
            if (v_i < 0 || static_cast<uint32_t>(v_i) <= u) {
                continue;
            }
            const uint32_t v = static_cast<uint32_t>(v_i);
            const uint16_t sv = ws.fixed_cell_states[v];
            if (su == sv) {
                continue;
            }
            const uint16_t sa = std::min(su, sv);
            const uint16_t sb = std::max(su, sv);
            const uint32_t key = (static_cast<uint32_t>(sa) << 16U) | static_cast<uint32_t>(sb);

            uint32_t slot = usys_hash_u32_03_fb(key) & ht_mask;
            uint32_t eidx = UINT32_MAX;
            for (uint32_t probe = 0U; probe < ht_cap; ++probe) {
                if (ws.bfs_stamp_u32[slot] == 0U) {
                    break;
                }
                if (ws.bfs_queue_u32[slot] == key) {
                    eidx = ws.bfs_stamp_u32[slot] - 1U;
                    break;
                }
                slot = (slot + 1U) & ht_mask;
            }
            if (eidx == UINT32_MAX) {
                if (edge_count >= ws.max_state_edges || edge_count >= 65535U) {
                    io_metrics.diag_code = FAIL_UNIQUE_FIXED_STATE_INVALID;
                    return FAIL_UNIQUE_FIXED_STATE_INVALID;
                }
                eidx = edge_count++;
                ws.bfs_queue_u32[slot] = key;
                ws.bfs_stamp_u32[slot] = eidx + 1U;
                edges[eidx] = StateEdgeST{};
                edges[eidx].state_a = sa;
                edges[eidx].state_b = sb;
                ++records[sa].adj_degree;
                ++records[sb].adj_degree;
            }

            StateEdgeST& ed = edges[eidx];
            if (ed.total_contact_len < 65535U) {
                ++ed.total_contact_len;
            }
            const bool v_land = (ws.elev_m[v] >= cfg.sea_level_m);
            const bool has_riv =
                ((ws.river_edges[u] & static_cast<uint8_t>(1U << static_cast<unsigned>(d))) != 0U);
            if (has_riv && ed.river_contact_len < 65535U) {
                ++ed.river_contact_len;
            }

            if (u_land != v_land) {
                ed.primary_edge_type = static_cast<uint8_t>(StatePrimaryEdgeType::LAND_SEA_COAST);
                ed.crossable_flags |= STATE_EDGE_FLAG_NAVAL;
            } else if (!u_land) {
                if (ed.primary_edge_type != static_cast<uint8_t>(StatePrimaryEdgeType::LAND_SEA_COAST)) {
                    ed.primary_edge_type = static_cast<uint8_t>(StatePrimaryEdgeType::SEA_TO_SEA);
                    ed.crossable_flags |= STATE_EDGE_FLAG_NAVAL;
                }
            } else {
                if (has_riv) {
                    ed.primary_edge_type = static_cast<uint8_t>(StatePrimaryEdgeType::BRIDGE_MAJOR_RIVER);
                    ed.crossable_flags |= STATE_EDGE_FLAG_NEEDS_BRIDGE;
                } else if (ed.primary_edge_type == static_cast<uint8_t>(StatePrimaryEdgeType::OPEN_LAND)) {
                    ed.crossable_flags |= STATE_EDGE_FLAG_LAND_PASSABLE;
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 3.5 ドメインフラグ補完 (ISLAND / COASTAL_SEA) および portal_id 永久正準ソート
    // -------------------------------------------------------------------------
    for (uint32_t e = 0U; e < edge_count; ++e) {
        const StateEdgeST& ed = edges[e];
        if (ed.primary_edge_type == static_cast<uint8_t>(StatePrimaryEdgeType::LAND_SEA_COAST)) {
            if ((records[ed.state_a].domain_flags & STATE_DOMAIN_OCEAN) != 0U) {
                records[ed.state_a].domain_flags |= STATE_DOMAIN_COASTAL_SEA;
            }
            if ((records[ed.state_b].domain_flags & STATE_DOMAIN_OCEAN) != 0U) {
                records[ed.state_b].domain_flags |= STATE_DOMAIN_COASTAL_SEA;
            }
        }
    }
    // 陸ステートで陸接エッジを持たないものは ISLAND 認定
    for (uint32_t i = 0U; i < state_count && i < total; ++i) {
        ws.bfs_stamp_u32[i] = 0U;
    }
    for (uint32_t e = 0U; e < edge_count; ++e) {
        const StateEdgeST& ed = edges[e];
        if (ed.primary_edge_type != static_cast<uint8_t>(StatePrimaryEdgeType::LAND_SEA_COAST) &&
            ed.primary_edge_type != static_cast<uint8_t>(StatePrimaryEdgeType::SEA_TO_SEA)) {
            ws.bfs_stamp_u32[ed.state_a] = 1U;
            ws.bfs_stamp_u32[ed.state_b] = 1U;
        }
    }
    for (uint32_t sid = 0U; sid < state_count; ++sid) {
        if ((records[sid].domain_flags & STATE_DOMAIN_OCEAN) == 0U && ws.bfs_stamp_u32[sid] == 0U) {
            records[sid].domain_flags |= STATE_DOMAIN_ISLAND;
        }
    }
    std::sort(
        edges,
        edges + edge_count,
        [](const StateEdgeST& lhs, const StateEdgeST& rhs) noexcept {
            if (lhs.state_a != rhs.state_a) return lhs.state_a < rhs.state_a;
            return lhs.state_b < rhs.state_b;
        }
    );

    io_metrics.fixed_state_count = state_count;
    io_metrics.fixed_edge_count  = edge_count;

    if (io_metrics.fixed_mix_errors != 0U || io_metrics.fixed_disconnected_states != 0U) {
        io_metrics.diag_code = FAIL_UNIQUE_FIXED_STATE_INVALID;
        return FAIL_UNIQUE_FIXED_STATE_INVALID;
    }

    // -------------------------------------------------------------------------
    // 4. 指定時 ST/07 互換バイナリ ('SST1' / 'GST1') 出力
    // -------------------------------------------------------------------------
    if (cfg.export_fixed_state_bins != 0U) {
        const uint32_t pid = (cfg.planet_id != 0U)
                                 ? cfg.planet_id
                                 : compute_planet_id_st07(cfg.celestial_type, cfg.planet_seed, cfg.exotic_flag);
        const uint8_t hdr_flags = STATE_HEADER_FLAG_AUDIT_PASSED |
                                  ((io_metrics.sea_cells > 0U) ? STATE_HEADER_FLAG_HAS_OCEAN : 0U);

        SectorStatesHeaderST sst_hdr{};
        sst_hdr.magic            = SECTOR_STATES_MAGIC_U32;
        sst_hdr.version          = STATE_BINARY_VERSION_U32;
        sst_hdr.planet_id        = pid;
        sst_hdr.planet_seed      = cfg.planet_seed;
        sst_hdr.celestial_type   = cfg.celestial_type;
        sst_hdr.grid_width       = cfg.map_width;
        sst_hdr.grid_height      = cfg.map_height;
        sst_hdr.sectors_per_cell = STATE_SECTORS_PER_CELL_U16;
        sst_hdr.state_count      = static_cast<uint16_t>(state_count);
        sst_hdr.edge_count       = 0U;
        sst_hdr.exotic_flag      = cfg.exotic_flag;
        sst_hdr.flags            = hdr_flags;

        StateGraphHeaderST gst_hdr{};
        gst_hdr.magic            = STATE_GRAPH_MAGIC_U32;
        gst_hdr.version          = STATE_GRAPH_VERSION_U32;
        gst_hdr.planet_id        = pid;
        gst_hdr.planet_seed      = cfg.planet_seed;
        gst_hdr.celestial_type   = cfg.celestial_type;
        gst_hdr.grid_width       = cfg.map_width;
        gst_hdr.grid_height      = cfg.map_height;
        gst_hdr.sectors_per_cell = STATE_SECTORS_PER_CELL_U16;
        gst_hdr.state_count      = static_cast<uint16_t>(state_count);
        gst_hdr.edge_count       = static_cast<uint16_t>(edge_count);
        gst_hdr.exotic_flag      = cfg.exotic_flag;
        gst_hdr.flags            = hdr_flags;

        const size_t total_sectors = static_cast<size_t>(total) * STATE_SECTORS_PER_CELL_U16;
        if (!usys_write_state_bin_03_fb<SectorStatesHeaderST, uint16_t, uint8_t>(
                out_sst_path, sst_hdr, ws.compiled_sector_states, total_sectors, nullptr, 0U) ||
            !usys_write_state_bin_03_fb<StateGraphHeaderST, StateRecordST, StateEdgeST>(
                out_gst_path, gst_hdr, records, state_count, edges, edge_count)) {
            io_metrics.diag_code = FAIL_UNIQUE_EXPORT_ERROR;
            return FAIL_UNIQUE_EXPORT_ERROR;
        }
        io_metrics.fixed_bins_exported = 1U;
    }

    io_metrics.diag_code = PASS_UNIQUE_SUCCESS;
    return PASS_UNIQUE_SUCCESS;
}

#endif // U_SYSTEM_FB_03_FB_UNIQUE_FIXED_STATE_COMPILER_HPP
