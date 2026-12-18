// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef G_SYSTEM_FB_02_FB_STATE_BINARY_EXPORTER_HPP
#define G_SYSTEM_FB_02_FB_STATE_BINARY_EXPORTER_HPP

// ============================================================================
// G_system ステートバイナリ出力機能ブロック: 02_FB_state_binary_exporter
// 仕様書: src/G_system/01_FB_docs/02_FB_state_binary_exporter.md
// 責務:
//   - 書き出し直前の独立4項目自己監査:
//       1) 海陸混在エラー == 0
//       2) 6セクタグラフ非連結ステート == 0
//       3) 平地誤分割セル (spoke==0 での多ステート割当) == 0
//       4) 完全六角形 0 個の陸ステート == 0
//   - output/bin/planet_<planet_id>_sector_states.bin (Header 32B + W*H*6*2 B = 1,555,232 B) および
//     output/bin/planet_<planet_id>_state_graph.bin (Header 32B + Records 32B*M + Edges 16B*E)
//     へのチャンクストリーム書き出し・OS Read-Only 属性付与・往復(Read-Back)整合検証
// ============================================================================

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <system_error>
#include <vector>

#ifdef _WIN32
#include <io.h>
#include <sys/stat.h>
#else
#include <sys/stat.h>
#endif

#include "../../ST/06_PUB_natural_borders.hpp"
#include "../../ST/07_PUB_state_partition.hpp"

inline constexpr size_t STATE_BIN_STREAM_CHUNK_BYTES = 4096U;

inline bool gsys_is_valid_path_02_fb(const char* path) noexcept {
    return (path != nullptr) && (path[0] != '\0');
}

inline bool gsys_set_file_readonly_02_fb(const char* file_path, bool enable_readonly) noexcept {
    if (!gsys_is_valid_path_02_fb(file_path)) {
        return false;
    }
#ifdef _WIN32
    const int mode = enable_readonly ? _S_IREAD : (_S_IREAD | _S_IWRITE);
    return (_chmod(file_path, mode) == 0);
#else
    const mode_t mode = enable_readonly ? (S_IRUSR | S_IRGRP | S_IROTH)
                                        : (S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH);
    return (chmod(file_path, mode) == 0);
#endif
}

inline StatePipelineDiagCode gsys_run_self_audit_02_fb(
    const StatePartitionConfigST& cfg,
    size_t n_cells,
    const uint8_t* biome_raw,
    const uint8_t* packed_edges,
    const std::vector<uint16_t>& sector_states,
    const std::vector<StateRecordST>& records,
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<int32_t>& opp_tbl,
    StatePartitionMetricsST& metrics
) {
    const size_t secN = n_cells * 6U;
    const uint32_t n_states = static_cast<uint32_t>(records.size());
    if (n_states == 0U || sector_states.size() != secN ||
        nbr_tbl.size() != secN || opp_tbl.size() != secN) {
        return FAIL_STATE_INVALID_DIMENSIONS;
    }

    // 1) 海陸混在エラー == 0 チェック
    std::vector<uint8_t> has_land(n_states, 0U);
    std::vector<uint8_t> has_sea(n_states, 0U);
    for (size_t u = 0U; u < n_cells; ++u) {
        const uint8_t b = biome_raw[u] & 0x7FU;
        const bool is_oc = test_state_biome_mask_bit_st07(cfg.ocean_biome_mask_lo, cfg.ocean_biome_mask_hi, b);
        for (size_t s = 0U; s < 6U; ++s) {
            const uint16_t sid = sector_states[u * 6U + s];
            if (sid >= n_states) {
                return FAIL_STATE_INVALID_DIMENSIONS;
            }
            if (is_oc) has_sea[sid] = 1U;
            else has_land[sid] = 1U;
        }
    }
    uint32_t mix_err = 0U;
    for (uint32_t s = 0U; s < n_states; ++s) {
        if (has_land[s] != 0U && has_sea[s] != 0U) {
            ++mix_err;
        }
    }
    metrics.land_sea_mix_errors = mix_err;

    // 2) 非連結ステート == 0 チェック (全 6*N セクタグラフ＋諸島/極小島海域架橋 BFS 監査)
    std::vector<uint8_t> is_cell_ocean(n_cells, 0U);
    for (size_t u = 0U; u < n_cells; ++u) {
        const uint8_t b = biome_raw[u] & 0x7FU;
        is_cell_ocean[u] = test_state_biome_mask_bit_st07(cfg.ocean_biome_mask_lo, cfg.ocean_biome_mask_hi, b) ? 1U : 0U;
    }

    std::vector<uint8_t>  visited(secN, 0U);
    std::vector<uint32_t> comp_cnt(n_states, 0U);
    std::vector<uint32_t> comp0_seed_cell(n_states, 0U);
    std::vector<uint32_t> bfs_q;
    bfs_q.reserve(4096U);

    for (size_t st = 0U; st < secN; ++st) {
        if (visited[st] != 0U) continue;
        const uint16_t s0 = sector_states[st];
        if (comp_cnt[s0] == 0U) {
            comp0_seed_cell[s0] = static_cast<uint32_t>(st / 6U);
        }
        ++comp_cnt[s0];
        visited[st] = 1U;
        bfs_q.clear();
        bfs_q.push_back(static_cast<uint32_t>(st));
        size_t head = 0U;
        while (head < bfs_q.size()) {
            const size_t cur = static_cast<size_t>(bfs_q[head++]);
            const size_t u = cur / 6U;
            const int32_t s = static_cast<int32_t>(cur % 6U);
            const size_t base_e = u * 6U;
            const int32_t d_ccw = s;
            const int32_t d_cw  = (s + 1) % 6;
            const int32_t v2 = nbr_tbl[base_e + static_cast<size_t>(d_ccw)];
            const int32_t o2 = opp_tbl[base_e + static_cast<size_t>(d_ccw)];
            const int32_t v3 = nbr_tbl[base_e + static_cast<size_t>(d_cw)];
            const int32_t o3 = opp_tbl[base_e + static_cast<size_t>(d_cw)];

            const size_t nb4[4] = {
                base_e + static_cast<size_t>((s + 5) % 6),
                base_e + static_cast<size_t>(d_cw),
                static_cast<size_t>(v2) * 6U + static_cast<size_t>((o2 + 5) % 6),
                static_cast<size_t>(v3) * 6U + static_cast<size_t>(o3)
            };
            for (size_t k = 0U; k < 4U; ++k) {
                const size_t nb = nb4[k];
                if (visited[nb] == 0U && sector_states[nb] == s0) {
                    visited[nb] = 1U;
                    bfs_q.push_back(static_cast<uint32_t>(nb));
                }
            }
        }
    }

    uint32_t disconn = 0U;
    std::vector<uint32_t> state_stamp(n_cells, 0U);
    std::vector<uint32_t> bfs_stamp(n_cells, 0U);
    std::vector<uint8_t>  bfs_hops(n_cells, 255U);
    uint32_t cur_stamp = 0U;

    for (uint32_t s = 0U; s < n_states; ++s) {
        if (comp_cnt[s] <= 1U) continue;
        const uint8_t dflags = records[s].domain_flags;
        const bool allow_sea_bridge =
            ((dflags & (STATE_DOMAIN_ARCHIPELAGO | STATE_DOMAIN_HAS_COASTAL_ISLET)) != 0U);
        if (!allow_sea_bridge) {
            ++disconn;
            continue;
        }
        uint8_t max_hops = 0U;
        if ((dflags & STATE_DOMAIN_ARCHIPELAGO) != 0U) {
            max_hops = std::max(max_hops, cfg.archipelago_max_sea_hops);
        }
        if ((dflags & STATE_DOMAIN_HAS_COASTAL_ISLET) != 0U) {
            max_hops = std::max(max_hops, cfg.coastal_islet_max_sea_hops);
        }

        ++cur_stamp;
        uint32_t tot_state_cells = 0U;
        for (size_t u = 0U; u < n_cells; ++u) {
            for (size_t k = 0U; k < 6U; ++k) {
                if (sector_states[u * 6U + k] == s) {
                    state_stamp[u] = cur_stamp;
                    ++tot_state_cells;
                    break;
                }
            }
        }

        std::deque<uint32_t> dq;
        const uint32_t seed_u = comp0_seed_cell[s];
        bfs_stamp[seed_u] = cur_stamp;
        bfs_hops[seed_u]  = 0U;
        dq.push_back(seed_u);
        uint32_t reached_state_cells = 1U;

        while (!dq.empty()) {
            const uint32_t u = dq.front();
            dq.pop_front();
            const uint8_t du = bfs_hops[u];
            for (int d = 0; d < 6; ++d) {
                const uint32_t v = static_cast<uint32_t>(nbr_tbl[static_cast<size_t>(u) * 6U + static_cast<size_t>(d)]);
                if (state_stamp[v] == cur_stamp) {
                    if (bfs_stamp[v] != cur_stamp || bfs_hops[v] > 0U) {
                        if (bfs_stamp[v] != cur_stamp) {
                            ++reached_state_cells;
                        }
                        bfs_stamp[v] = cur_stamp;
                        bfs_hops[v]  = 0U;
                        dq.push_front(v);
                    }
                } else if (is_cell_ocean[v] != 0U && du < max_hops) {
                    const uint8_t nd = static_cast<uint8_t>(du + 1U);
                    if (bfs_stamp[v] != cur_stamp || bfs_hops[v] > nd) {
                        bfs_stamp[v] = cur_stamp;
                        bfs_hops[v]  = nd;
                        dq.push_back(v);
                    }
                }
            }
        }
        if (reached_state_cells != tot_state_cells) {
            ++disconn;
        }
    }
    metrics.disconnected_states = disconn;

    // 3) 平地誤分割セル == 0 ＆ 4) 完全六角形 0 セル陸ステート == 0 チェック
    uint32_t flat_split = 0U;
    std::vector<uint32_t> intact_cnt(n_states, 0U);
    for (size_t u = 0U; u < n_cells; ++u) {
        const size_t base = u * 6U;
        const uint16_t s0 = sector_states[base];
        bool all_same = true;
        for (size_t k = 1U; k < 6U; ++k) {
            if (sector_states[base + k] != s0) {
                all_same = false;
                break;
            }
        }
        if (all_same) {
            ++intact_cnt[s0];
        } else {
            bool has_spoke = false;
            for (size_t d = 0U; d < 6U; ++d) {
                if (unpack_spoke_edge_type_st06(packed_edges[base + d]) != BorderEdgeType::NONE) {
                    has_spoke = true;
                    break;
                }
            }
            if (!has_spoke) {
                ++flat_split;
            }
        }
    }
    metrics.non_spoke_split_cells = flat_split;

    uint32_t zero_intact_land = 0U;
    for (uint32_t s = 0U; s < n_states; ++s) {
        if ((records[s].domain_flags & STATE_DOMAIN_OCEAN) == 0U && intact_cnt[s] == 0U) {
            ++zero_intact_land;
        }
    }
    metrics.zero_intact_land_states = zero_intact_land;

    if (mix_err != 0U) return FAIL_STATE_AUDIT_MIX_ERROR;
    if (disconn != 0U) return FAIL_STATE_AUDIT_DISCONNECTED;
    if (flat_split != 0U) return FAIL_STATE_AUDIT_FLAT_SPLIT;
    if (zero_intact_land != 0U) return FAIL_STATE_AUDIT_ZERO_INTACT;

    metrics.audit_passed = 1U;
    return PASS_STATE_SUCCESS;
}

inline StatePipelineDiagCode gsys_stream_write_file_02_fb(
    const StatePartitionConfigST& cfg,
    const char* out_path,
    const uint8_t* bytes_ptr,
    size_t total_bytes,
    bool& out_ro_ok
) noexcept {
    out_ro_ok = false;
    if (!gsys_is_valid_path_02_fb(out_path) || bytes_ptr == nullptr) {
        return FAIL_STATE_NULL_PTR;
    }

    std::error_code ec;
    const std::filesystem::path target_path(out_path);
    const std::filesystem::path parent_dir = target_path.parent_path();
    if (!parent_dir.empty() && !std::filesystem::exists(parent_dir, ec)) {
        if (!std::filesystem::create_directories(parent_dir, ec) && ec) {
            return FAIL_STATE_DIR_CREATE_ERROR;
        }
    }

    // 既存ファイルが Read-Only の場合のみ、直前に解除して上書き後に再ロックする
    if (std::filesystem::exists(target_path, ec) && !ec) {
        (void)gsys_set_file_readonly_02_fb(out_path, false);
    }

    std::FILE* fp = std::fopen(out_path, "wb");
    if (fp == nullptr) {
        return FAIL_STATE_FILE_WRITE_ERROR;
    }

    std::array<uint8_t, STATE_BIN_STREAM_CHUNK_BYTES> chunk_buf{};
    size_t offset = 0U;
    while (offset < total_bytes) {
        const size_t remaining = total_bytes - offset;
        const size_t batch = (remaining < STATE_BIN_STREAM_CHUNK_BYTES)
                                 ? remaining
                                 : STATE_BIN_STREAM_CHUNK_BYTES;
        std::memcpy(chunk_buf.data(), bytes_ptr + offset, batch);
        const size_t written = std::fwrite(chunk_buf.data(), sizeof(uint8_t), batch, fp);
        if (written != batch) {
            (void)std::fclose(fp);
            return FAIL_STATE_FILE_WRITE_ERROR;
        }
        offset += batch;
    }

    if (std::fflush(fp) != 0) {
        (void)std::fclose(fp);
        return FAIL_STATE_FILE_WRITE_ERROR;
    }
    if (std::fclose(fp) != 0) {
        return FAIL_STATE_FILE_WRITE_ERROR;
    }

    if (cfg.flag_enable_readonly_lock != 0U) {
        if (!gsys_set_file_readonly_02_fb(out_path, true)) {
            out_ro_ok = false;
            return FAIL_STATE_READONLY_LOCK_ERROR;
        }
        out_ro_ok = true;
    } else {
        out_ro_ok = false;
    }
    return PASS_STATE_SUCCESS;
}

inline bool gsys_read_exact_file_bytes_02_fb(
    const char* file_path,
    std::vector<uint8_t>& out_bytes
) noexcept {
    if (!gsys_is_valid_path_02_fb(file_path)) {
        return false;
    }
    std::error_code ec;
    const uintmax_t fsz = std::filesystem::file_size(file_path, ec);
    if (ec || fsz == 0ULL) {
        return false;
    }
    std::FILE* fp = std::fopen(file_path, "rb");
    if (fp == nullptr) {
        return false;
    }
    out_bytes.resize(static_cast<size_t>(fsz));
    const size_t got = std::fread(out_bytes.data(), 1U, out_bytes.size(), fp);
    (void)std::fclose(fp);
    return (got == out_bytes.size());
}

inline bool gsys_load_sector_states_bin_02_fb(
    const char* sector_states_bin_path,
    SectorStatesHeaderST& out_hdr,
    std::vector<uint16_t>& out_sector_states
) noexcept {
    std::vector<uint8_t> raw;
    if (!gsys_read_exact_file_bytes_02_fb(sector_states_bin_path, raw) ||
        raw.size() < sizeof(SectorStatesHeaderST)) {
        return false;
    }
    std::memcpy(&out_hdr, raw.data(), sizeof(SectorStatesHeaderST));
    if (out_hdr.magic != SECTOR_STATES_MAGIC_U32 ||
        out_hdr.version != STATE_BINARY_VERSION_U32 ||
        out_hdr.grid_width == 0U || out_hdr.grid_height == 0U ||
        out_hdr.sectors_per_cell != STATE_SECTORS_PER_CELL_U16 ||
        out_hdr.state_count == 0U) {
        return false;
    }
    const size_t expected_elems = static_cast<size_t>(out_hdr.grid_width) *
                                  static_cast<size_t>(out_hdr.grid_height) *
                                  static_cast<size_t>(out_hdr.sectors_per_cell);
    const size_t expected_bytes = sizeof(SectorStatesHeaderST) + expected_elems * sizeof(uint16_t);
    if (raw.size() != expected_bytes) {
        return false;
    }
    out_sector_states.resize(expected_elems);
    std::memcpy(out_sector_states.data(), raw.data() + sizeof(SectorStatesHeaderST), expected_elems * sizeof(uint16_t));
    for (const uint16_t sid : out_sector_states) {
        if (sid >= out_hdr.state_count) {
            return false;
        }
    }
    return true;
}

inline bool gsys_load_state_graph_bin_02_fb(
    const char* state_graph_bin_path,
    StateGraphHeaderST& out_hdr,
    std::vector<StateRecordST>& out_records,
    std::vector<StateEdgeST>& out_edges
) noexcept {
    std::vector<uint8_t> raw;
    if (!gsys_read_exact_file_bytes_02_fb(state_graph_bin_path, raw) ||
        raw.size() < sizeof(StateGraphHeaderST)) {
        return false;
    }
    std::memcpy(&out_hdr, raw.data(), sizeof(StateGraphHeaderST));
    if (out_hdr.magic != STATE_GRAPH_MAGIC_U32 ||
        out_hdr.version != STATE_BINARY_VERSION_U32 ||
        out_hdr.grid_width == 0U || out_hdr.grid_height == 0U ||
        out_hdr.sectors_per_cell != STATE_SECTORS_PER_CELL_U16 ||
        out_hdr.state_count == 0U) {
        return false;
    }
    const size_t rec_bytes = static_cast<size_t>(out_hdr.state_count) * sizeof(StateRecordST);
    const size_t edg_bytes = static_cast<size_t>(out_hdr.edge_count) * sizeof(StateEdgeST);
    const size_t expected_bytes = sizeof(StateGraphHeaderST) + rec_bytes + edg_bytes;
    if (raw.size() != expected_bytes) {
        return false;
    }
    out_records.resize(out_hdr.state_count);
    out_edges.resize(out_hdr.edge_count);
    if (rec_bytes > 0U) {
        std::memcpy(out_records.data(), raw.data() + sizeof(StateGraphHeaderST), rec_bytes);
    }
    if (edg_bytes > 0U) {
        std::memcpy(out_edges.data(), raw.data() + sizeof(StateGraphHeaderST) + rec_bytes, edg_bytes);
    }
    for (size_t i = 0U; i < out_records.size(); ++i) {
        if (out_records[i].state_id != static_cast<uint16_t>(i)) {
            return false;
        }
    }
    for (const StateEdgeST& e : out_edges) {
        if (e.state_a >= e.state_b || e.state_b >= out_hdr.state_count) {
            return false;
        }
    }
    return true;
}

inline bool gsys_verify_exported_binaries_roundtrip_02_fb(
    const char* sector_states_bin_path,
    const char* state_graph_bin_path,
    const SectorStatesHeaderST& expected_sec_hdr,
    const StateGraphHeaderST& expected_grp_hdr,
    const std::vector<uint16_t>& expected_sector_states,
    const std::vector<StateRecordST>& expected_records,
    const std::vector<StateEdgeST>& expected_edges
) noexcept {
    SectorStatesHeaderST rd_sec_hdr{};
    std::vector<uint16_t> rd_sec;
    if (!gsys_load_sector_states_bin_02_fb(sector_states_bin_path, rd_sec_hdr, rd_sec)) {
        return false;
    }
    StateGraphHeaderST rd_grp_hdr{};
    std::vector<StateRecordST> rd_recs;
    std::vector<StateEdgeST>   rd_edgs;
    if (!gsys_load_state_graph_bin_02_fb(state_graph_bin_path, rd_grp_hdr, rd_recs, rd_edgs)) {
        return false;
    }

    if (std::memcmp(&rd_sec_hdr, &expected_sec_hdr, sizeof(SectorStatesHeaderST)) != 0 ||
        std::memcmp(&rd_grp_hdr, &expected_grp_hdr, sizeof(StateGraphHeaderST)) != 0) {
        return false;
    }
    if (rd_sec.size() != expected_sector_states.size() ||
        rd_recs.size() != expected_records.size() ||
        rd_edgs.size() != expected_edges.size()) {
        return false;
    }
    if (!rd_sec.empty() &&
        std::memcmp(rd_sec.data(), expected_sector_states.data(), rd_sec.size() * sizeof(uint16_t)) != 0) {
        return false;
    }
    if (!rd_recs.empty() &&
        std::memcmp(rd_recs.data(), expected_records.data(), rd_recs.size() * sizeof(StateRecordST)) != 0) {
        return false;
    }
    if (!rd_edgs.empty() &&
        std::memcmp(rd_edgs.data(), expected_edges.data(), rd_edgs.size() * sizeof(StateEdgeST)) != 0) {
        return false;
    }
    return true;
}

inline StatePipelineDiagCode execute_state_binary_exporter_g02_fb(
    const StatePartitionConfigST& cfg,
    const char* sector_states_bin_path,
    const char* state_graph_bin_path,
    const uint8_t* biome_raw,
    const uint8_t* packed_edges,
    const std::vector<uint16_t>& sector_states,
    const std::vector<StateRecordST>& records,
    const std::vector<StateEdgeST>& edges,
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<int32_t>& opp_tbl,
    StatePartitionMetricsST& metrics
) {
    if (!gsys_is_valid_path_02_fb(sector_states_bin_path) ||
        !gsys_is_valid_path_02_fb(state_graph_bin_path) ||
        biome_raw == nullptr || packed_edges == nullptr) {
        metrics.diag_code = static_cast<uint8_t>(FAIL_STATE_NULL_PTR);
        return FAIL_STATE_NULL_PTR;
    }

    const size_t n = static_cast<size_t>(cfg.map_width) * static_cast<size_t>(cfg.map_height);
    if (n == 0U || sector_states.size() != n * static_cast<size_t>(STATE_SECTORS_PER_CELL_U16) ||
        records.empty() || records.size() > 65534U || edges.size() > 65535U) {
        metrics.diag_code = static_cast<uint8_t>(FAIL_STATE_INVALID_DIMENSIONS);
        return FAIL_STATE_INVALID_DIMENSIONS;
    }

    if (cfg.flag_strict_self_audit != 0U) {
        const StatePipelineDiagCode audit_rc = gsys_run_self_audit_02_fb(
            cfg, n, biome_raw, packed_edges, sector_states, records, nbr_tbl, opp_tbl, metrics
        );
        if (audit_rc != PASS_STATE_SUCCESS) {
            metrics.audit_passed = 0U;
            metrics.diag_code = static_cast<uint8_t>(audit_rc);
            return audit_rc;
        }
    } else {
        metrics.audit_passed = 1U;
    }

    const uint32_t eff_pid = (cfg.planet_id != 0U)
        ? cfg.planet_id
        : compute_planet_id_st07(cfg.celestial_type, cfg.planet_seed, cfg.exotic_flag);
    metrics.planet_id = eff_pid;

    uint8_t hdr_flags = 0U;
    if (metrics.audit_passed != 0U)                hdr_flags |= STATE_HEADER_FLAG_AUDIT_PASSED;
    if (metrics.sea_states > 0U)                   hdr_flags |= STATE_HEADER_FLAG_HAS_OCEAN;
    if (cfg.flag_soft_biome_for_gas_giant != 0U)   hdr_flags |= STATE_HEADER_FLAG_GAS_GIANT;

    // 1. planet_<planet_id>_sector_states.bin (SectorStatesHeaderST 32B + uint16_t[W * H * 6])
    SectorStatesHeaderST sec_hdr{};
    sec_hdr.magic            = SECTOR_STATES_MAGIC_U32;
    sec_hdr.version          = STATE_BINARY_VERSION_U32;
    sec_hdr.planet_id        = eff_pid;
    sec_hdr.planet_seed      = cfg.planet_seed;
    sec_hdr.celestial_type   = static_cast<uint16_t>(cfg.celestial_type);
    sec_hdr.grid_width       = cfg.map_width;
    sec_hdr.grid_height      = cfg.map_height;
    sec_hdr.sectors_per_cell = STATE_SECTORS_PER_CELL_U16;
    sec_hdr.state_count      = static_cast<uint16_t>(records.size());
    sec_hdr.edge_count       = 0U;
    sec_hdr.exotic_flag      = cfg.exotic_flag;
    sec_hdr.flags            = hdr_flags;
    sec_hdr.reserved_u8[0]   = 0U;
    sec_hdr.reserved_u8[1]   = 0U;

    const size_t sec_hdr_bytes = sizeof(SectorStatesHeaderST);
    const size_t sec_pay_bytes = sector_states.size() * sizeof(uint16_t);
    const size_t sec_total_bytes = sec_hdr_bytes + sec_pay_bytes;
    std::vector<uint8_t> sec_buf(sec_total_bytes);
    std::memcpy(sec_buf.data(), &sec_hdr, sec_hdr_bytes);
    std::memcpy(sec_buf.data() + sec_hdr_bytes, sector_states.data(), sec_pay_bytes);

    bool ro_sec_ok = false;
    const StatePipelineDiagCode rc1 = gsys_stream_write_file_02_fb(
        cfg,
        sector_states_bin_path,
        sec_buf.data(),
        sec_total_bytes,
        ro_sec_ok
    );
    if (rc1 != PASS_STATE_SUCCESS) {
        metrics.diag_code = static_cast<uint8_t>(rc1);
        return rc1;
    }
    metrics.sector_states_bytes_written = static_cast<uint64_t>(sec_total_bytes);

    // 2. planet_<planet_id>_state_graph.bin (StateGraphHeaderST 32B + StateRecordST[M] + StateEdgeST[E])
    StateGraphHeaderST hdr{};
    hdr.magic            = STATE_GRAPH_MAGIC_U32;
    hdr.version          = STATE_BINARY_VERSION_U32;
    hdr.planet_id        = eff_pid;
    hdr.planet_seed      = cfg.planet_seed;
    hdr.celestial_type   = static_cast<uint16_t>(cfg.celestial_type);
    hdr.grid_width       = cfg.map_width;
    hdr.grid_height      = cfg.map_height;
    hdr.sectors_per_cell = STATE_SECTORS_PER_CELL_U16;
    hdr.state_count      = static_cast<uint16_t>(records.size());
    hdr.edge_count       = static_cast<uint16_t>(edges.size());
    hdr.exotic_flag      = cfg.exotic_flag;
    hdr.flags            = hdr_flags;
    hdr.reserved_u8[0]   = 0U;
    hdr.reserved_u8[1]   = 0U;

    const size_t hdr_bytes = sizeof(StateGraphHeaderST);
    const size_t rec_bytes = records.size() * sizeof(StateRecordST);
    const size_t edg_bytes = edges.size() * sizeof(StateEdgeST);
    const size_t graph_bytes = hdr_bytes + rec_bytes + edg_bytes;

    std::vector<uint8_t> graph_buf(graph_bytes);
    std::memcpy(graph_buf.data(), &hdr, hdr_bytes);
    if (rec_bytes > 0U) {
        std::memcpy(graph_buf.data() + hdr_bytes, records.data(), rec_bytes);
    }
    if (edg_bytes > 0U) {
        std::memcpy(graph_buf.data() + hdr_bytes + rec_bytes, edges.data(), edg_bytes);
    }

    bool ro_graph_ok = false;
    const StatePipelineDiagCode rc2 = gsys_stream_write_file_02_fb(
        cfg,
        state_graph_bin_path,
        graph_buf.data(),
        graph_bytes,
        ro_graph_ok
    );
    if (rc2 != PASS_STATE_SUCCESS) {
        metrics.diag_code = static_cast<uint8_t>(rc2);
        return rc2;
    }
    metrics.state_graph_bytes_written = static_cast<uint64_t>(graph_bytes);
    metrics.readonly_lock_ok = (ro_sec_ok && ro_graph_ok) ? 1U : 0U;

    // 3. 書き出し直後の往復(Read-Back)整合検証
    if (!gsys_verify_exported_binaries_roundtrip_02_fb(
            sector_states_bin_path, state_graph_bin_path,
            sec_hdr, hdr, sector_states, records, edges)) {
        metrics.roundtrip_verified = 0U;
        metrics.diag_code = static_cast<uint8_t>(FAIL_STATE_ROUNDTRIP_MISMATCH);
        return FAIL_STATE_ROUNDTRIP_MISMATCH;
    }
    metrics.roundtrip_verified = 1U;
    metrics.diag_code = static_cast<uint8_t>(PASS_STATE_SUCCESS);
    return PASS_STATE_SUCCESS;
}

#endif // G_SYSTEM_FB_02_FB_STATE_BINARY_EXPORTER_HPP
