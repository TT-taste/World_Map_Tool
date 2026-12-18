// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef F_SYSTEM_01_SYS_BORDER_RUNNER_HPP
#define F_SYSTEM_01_SYS_BORDER_RUNNER_HPP

// ============================================================================
// F_system 自然境界線統合パイプライン統括システム: 01_SYS_border_runner
// 仕様書: src/F_system/02_SYS_docs/01_SYS_border_runner.md
// 責務:
//   - フェーズ01: B_system バイナリ群を読み取り専用 ("rb") で無破壊ロード・検証
//   - フェーズ02: 01_FB_natural_border_extractor による全8種境界線抽出＋6セクタ検証
//   - フェーズ03: 02_FB_border_binary_exporter による対称性自己監査＋ReadOnlyロック出力
// ============================================================================

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <system_error>
#include <vector>

#include "../ST/06_PUB_natural_borders.hpp"
#include "FB/01_FB_natural_border_extractor.hpp"
#include "FB/02_FB_border_binary_exporter.hpp"

struct BorderRunnerPathsST {
    const char* biome_master_bin_path = "output/bin/planet_biome_master.bin";
    const char* coords_bin_path       = "output/bin/planet_coords.bin";
    const char* river_edges_bin_path  = "output/bin/planet_river_edges.bin";
    const char* border_edges_bin_path = "output/bin/planet_border_edges.bin";
};

inline BorderRunnerPathsST make_default_border_runner_paths_01_sys() noexcept {
    return BorderRunnerPathsST{};
}

template <typename ElemT>
inline bool fsys_read_exact_bin_01_sys(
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

inline BorderPipelineDiagCode execute_border_runner_01_sys(
    const NaturalBorderConfigST& cfg,
    const BorderRunnerPathsST& paths,
    NaturalBorderMetricsST& out_metrics
) {
    out_metrics = NaturalBorderMetricsST{};
    const auto t_start = std::chrono::steady_clock::now();

    if (cfg.map_width == 0U || cfg.map_height == 0U) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_BORDER_INVALID_DIMENSIONS);
        return FAIL_BORDER_INVALID_DIMENSIONS;
    }
    if (paths.biome_master_bin_path == nullptr || paths.coords_bin_path == nullptr ||
        paths.border_edges_bin_path == nullptr) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_BORDER_NULL_PTR);
        return FAIL_BORDER_NULL_PTR;
    }

    const size_t n = static_cast<size_t>(cfg.map_width) * static_cast<size_t>(cfg.map_height);
    std::vector<uint8_t> biome_raw;
    std::vector<int16_t> elev_raw;
    std::vector<uint8_t> river_raw;

    if (!fsys_read_exact_bin_01_sys(paths.biome_master_bin_path, n, biome_raw) ||
        !fsys_read_exact_bin_01_sys(paths.coords_bin_path, n, elev_raw)) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_BORDER_INPUT_MISSING);
        return FAIL_BORDER_INPUT_MISSING;
    }

    const uint8_t* river_ptr = nullptr;
    if (cfg.flag_has_rivers != 0U && cfg.flag_enable_major_river != 0U &&
        paths.river_edges_bin_path != nullptr && paths.river_edges_bin_path[0] != '\0') {
        if (fsys_read_exact_bin_01_sys(paths.river_edges_bin_path, n, river_raw)) {
            river_ptr = river_raw.data();
        }
    }

    NaturalBorderInputViewST input_view{};
    input_view.biome_raw   = biome_raw.data();
    input_view.elevation_m = elev_raw.data();
    input_view.river_mask  = river_ptr;
    input_view.cell_count  = n;

    std::vector<uint8_t> packed_edges;
    std::vector<int32_t> nbr_tbl;
    std::vector<int32_t> opp_tbl;
    const BorderPipelineDiagCode ext_rc = execute_natural_border_extractor_f01_fb(
        cfg, input_view, packed_edges, nbr_tbl, opp_tbl, out_metrics
    );
    if (ext_rc != PASS_BORDER_SUCCESS) {
        return ext_rc;
    }

    const BorderPipelineDiagCode exp_rc = execute_border_binary_exporter_f02_fb(
        cfg, paths.border_edges_bin_path, packed_edges, nbr_tbl, opp_tbl, out_metrics
    );
    const auto t_end = std::chrono::steady_clock::now();
    out_metrics.elapsed_ms = static_cast<uint32_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(t_end - t_start).count()
    );
    return exp_rc;
}

#endif // F_SYSTEM_01_SYS_BORDER_RUNNER_HPP
