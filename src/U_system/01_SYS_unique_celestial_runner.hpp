// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef U_SYSTEM_01_SYS_UNIQUE_CELESTIAL_RUNNER_HPP
#define U_SYSTEM_01_SYS_UNIQUE_CELESTIAL_RUNNER_HPP

// ============================================================================
// U_system 固有天体マスターパイプライン統括システム: 01_SYS_unique_celestial_runner
// 仕様書: src/U_system/02_SYS_docs/01_SYS_unique_celestial_runner.md
// 責務:
//   - 01_FB_unique_master_loader -> 02_FB_unique_geo_and_anchor_editor ->
//     03_FB_unique_fixed_state_compiler を順序厳守で直列配線する薄いオーケストレーター
// ============================================================================

#include <chrono>
#include <filesystem>

#include "../ST/10_PUB_unique_celestial.hpp"
#include "FB/01_FB_unique_master_loader.hpp"
#include "FB/02_FB_unique_geo_and_anchor_editor.hpp"
#include "FB/03_FB_unique_fixed_state_compiler.hpp"
#include "FB/04_FB_unique_usb2_bridge.hpp"

struct UniqueCelestialRunnerPathsST {
    std::filesystem::path fixed_states_bin_path;
    std::filesystem::path output_sst_bin_path;
    std::filesystem::path output_gst_bin_path;
    UniqueUsb2PathsST     usb2_paths;
};

inline UniqueCelestialDiagCode execute_unique_celestial_runner_01_sys(
    const UniqueCelestialConfigST& cfg,
    const UniqueCelestialRunnerPathsST& paths,
    UniqueCelestialWorkspaceST& ws,
    UniqueCelestialMetricsST& out_metrics
) {
    const auto t0 = std::chrono::steady_clock::now();

    UniqueCelestialDiagCode rc = execute_unique_master_loader_01_fb(
        cfg, paths.fixed_states_bin_path, ws, out_metrics
    );
    if (rc == PASS_UNIQUE_SUCCESS) {
        rc = execute_unique_geo_and_anchor_editor_02_fb(cfg, ws, out_metrics);
    }
    if (rc == PASS_UNIQUE_SUCCESS) {
        rc = execute_unique_fixed_state_compiler_03_fb(
            cfg, paths.output_sst_bin_path, paths.output_gst_bin_path, ws, out_metrics
        );
    }
    if (rc == PASS_UNIQUE_SUCCESS && cfg.export_usb2 != 0U) {
        rc = execute_unique_usb2_bridge_04_fb(cfg, paths.usb2_paths, ws, out_metrics);
    }

    const auto t1 = std::chrono::steady_clock::now();
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
    out_metrics.elapsed_ms = (ms > 0) ? static_cast<uint32_t>(ms) : 0U;
    out_metrics.diag_code  = static_cast<uint8_t>(rc);
    return rc;
}

#endif // U_SYSTEM_01_SYS_UNIQUE_CELESTIAL_RUNNER_HPP
