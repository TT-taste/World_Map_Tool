// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef G_SYSTEM_01_SYS_STATE_RUNNER_HPP
#define G_SYSTEM_01_SYS_STATE_RUNNER_HPP

// ============================================================================
// G_system ステート分割統合パイプライン統括システム: 01_SYS_state_runner
// 仕様書: src/G_system/02_SYS_docs/01_SYS_state_runner.md
// 責務:
//   - フェーズ01: F_system / B_system バイナリを Read-Only ("rb") で無破壊ロード・検証
//   - フェーズ02: 01_FB_state_partitioner による4段階ステート分割・グラフ構築
//   - フェーズ03: 02_FB_state_binary_exporter による4項目自己監査＋ReadOnlyロック出力
//   - フェーズ04: 03_FB_state_map_renderer によるステート色分けマップ PNG 出力
// ============================================================================

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "../ST/07_PUB_state_partition.hpp"
#include "FB/01_FB_state_partitioner.hpp"
#include "FB/02_FB_state_binary_exporter.hpp"
#include "FB/03_FB_state_map_renderer.hpp"
#include "FB/04_FB_border_overlay_exporter.hpp"

struct StateRunnerPathsST {
    std::string biome_master_bin_path    = "output/bin/planet_biome_master.bin";
    std::string border_edges_bin_path    = "output/bin/planet_border_edges.bin";
    std::string sector_states_bin_path   = "output/bin/planet_00000001_sector_states.bin";
    std::string state_graph_bin_path     = "output/bin/planet_00000001_state_graph.bin";
    std::string state_map_png_path       = "output/img/planet_state_map.png";
    std::string border_overlay_webp_path = "output/img/planet_border_overlay.webp";
};

inline StateRunnerPathsST make_default_state_runner_paths_01_sys() noexcept {
    return StateRunnerPathsST{};
}

template <typename ElemT>
inline bool gsys_read_exact_bin_01_sys(
    const char* path,
    size_t expected_elems,
    std::vector<ElemT>& out_vec
) noexcept {
    if (path == nullptr || path[0] == '\0' || expected_elems == 0U) {
        return false;
    }
    std::error_code ec;
    const uintmax_t fsz = std::filesystem::file_size(path, ec);
    const uintmax_t expected_bytes = static_cast<uintmax_t>(expected_elems) * static_cast<uintmax_t>(sizeof(ElemT));
    if (ec || fsz != expected_bytes) {
        return false;
    }
    std::FILE* fp = std::fopen(path, "rb");
    if (fp == nullptr) {
        return false;
    }
    out_vec.resize(expected_elems);
    const size_t got = std::fread(out_vec.data(), sizeof(ElemT), expected_elems, fp);
    (void)std::fclose(fp);
    return (got == expected_elems);
}

inline StatePipelineDiagCode execute_state_runner_01_sys(
    const StatePartitionConfigST& cfg,
    const StateRunnerPathsST& paths,
    StatePartitionMetricsST& out_metrics
) {
    out_metrics = StatePartitionMetricsST{};
    const auto t_start = std::chrono::steady_clock::now();

    if (cfg.map_width == 0U || cfg.map_height == 0U) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_STATE_INVALID_DIMENSIONS);
        return FAIL_STATE_INVALID_DIMENSIONS;
    }
    if (paths.biome_master_bin_path.empty() || paths.border_edges_bin_path.empty() ||
        paths.sector_states_bin_path.empty() || paths.state_graph_bin_path.empty()) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_STATE_NULL_PTR);
        return FAIL_STATE_NULL_PTR;
    }

    const size_t n = static_cast<size_t>(cfg.map_width) * static_cast<size_t>(cfg.map_height);
    std::vector<uint8_t> biome_raw;
    std::vector<uint8_t> packed_edges;
    if (!gsys_read_exact_bin_01_sys(paths.biome_master_bin_path.c_str(), n, biome_raw) ||
        !gsys_read_exact_bin_01_sys(paths.border_edges_bin_path.c_str(), n * 6U, packed_edges)) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_STATE_INPUT_MISSING);
        return FAIL_STATE_INPUT_MISSING;
    }

    StatePartitionInputViewST input_view{};
    input_view.biome_raw    = biome_raw.data();
    input_view.packed_edges = packed_edges.data();
    input_view.cell_count   = n;

    std::vector<uint16_t>      sector_states;
    std::vector<StateRecordST> records;
    std::vector<StateEdgeST>   edges;
    std::vector<int32_t>       nbr_tbl;
    std::vector<int32_t>       opp_tbl;

    const StatePipelineDiagCode part_rc = execute_state_partitioner_g01_fb(
        cfg, input_view, sector_states, records, edges, nbr_tbl, opp_tbl, out_metrics
    );
    if (part_rc != PASS_STATE_SUCCESS) {
        return part_rc;
    }

    const StatePipelineDiagCode exp_rc = execute_state_binary_exporter_g02_fb(
        cfg,
        paths.sector_states_bin_path.c_str(),
        paths.state_graph_bin_path.c_str(),
        biome_raw.data(),
        packed_edges.data(),
        sector_states,
        records,
        edges,
        nbr_tbl,
        opp_tbl,
        out_metrics
    );
    if (exp_rc != PASS_STATE_SUCCESS) {
        return exp_rc;
    }

    StatePipelineDiagCode map_rc = PASS_STATE_SUCCESS;
    if (cfg.flag_export_state_map_png != 0U && !paths.state_map_png_path.empty()) {
        map_rc = execute_state_map_renderer_g03_fb(
            cfg,
            paths.state_map_png_path.c_str(),
            packed_edges,
            sector_states,
            records,
            edges,
            nbr_tbl,
            out_metrics
        );
        if (map_rc != PASS_STATE_SUCCESS) {
            return map_rc;
        }
    }

    StatePipelineDiagCode ov_rc = PASS_STATE_SUCCESS;
    if (cfg.flag_export_border_overlay_webp != 0U && !paths.border_overlay_webp_path.empty()) {
        ov_rc = execute_border_overlay_exporter_g04_fb(
            cfg,
            paths.border_overlay_webp_path.c_str(),
            packed_edges,
            sector_states,
            records,
            nbr_tbl,
            opp_tbl,
            out_metrics
        );
    }

    const auto t_end = std::chrono::steady_clock::now();
    out_metrics.elapsed_ms = static_cast<uint32_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(t_end - t_start).count()
    );
    if (ov_rc == PASS_STATE_SUCCESS) {
        std::printf(
            "[G_system] Cycles: PlanetID:0x%08X S0=%u -> C1=%u -> C2=%u -> C3=%u (Bypass:%u, HomMrg:%u, TrSplit:%u, SpkSm:%u, ClfMrg:%u, MixedPairs:%u, IsletsAnx:%u, Arch:%u [%u isl], RT:%u, Overlay:%ux%u [%llu B, %u segs])\n",
            out_metrics.planet_id,
            out_metrics.stage0_states,
            out_metrics.cycle_states[0],
            out_metrics.cycle_states[1],
            out_metrics.cycle_states[2],
            static_cast<unsigned>(out_metrics.bypassed_from_stage),
            out_metrics.homogeneous_merges,
            out_metrics.transition_splits,
            out_metrics.spike_smoothed_edges,
            out_metrics.cliff_unlock_merges,
            out_metrics.mixed_border_edge_pairs,
            out_metrics.annexed_coastal_islets,
            out_metrics.archipelago_states,
            out_metrics.archipelago_islands_grouped,
            static_cast<unsigned>(out_metrics.roundtrip_verified),
            out_metrics.border_overlay_width,
            out_metrics.border_overlay_height,
            static_cast<unsigned long long>(out_metrics.border_overlay_webp_bytes_written),
            out_metrics.overlay_unique_segments
        );
    }
    return ov_rc;
}

#endif // G_SYSTEM_01_SYS_STATE_RUNNER_HPP
