// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef H_SYSTEM_01_SYS_EXTERNAL_MANIFEST_RUNNER_HPP
#define H_SYSTEM_01_SYS_EXTERNAL_MANIFEST_RUNNER_HPP

// ============================================================================
// H_system 外部参照統括システム: 01_SYS_external_manifest_runner
// 仕様書: src/H_system/02_SYS_docs/01_SYS_external_manifest_runner.md
// 責務:
//   - data/ 配下の外部定義ファイル参照または現行デフォルトフォールバックを実行し、
//     PlanetManifestST を構築して下流 I_system へ引き渡す。
// ============================================================================

#include <cstdint>

#include "../ST/08_PUB_planet_manifest.hpp"
#include "FB/01_FB_data_manifest_loader.hpp"

inline ManifestPackDiagCode execute_external_manifest_runner_01_sys(
    const ExternalManifestQueryST& query,
    PlanetManifestST& out_manifest
) {
    return hsys_load_external_manifest_01_fb(query, out_manifest);
}

inline void hsys_refresh_manifest_state_count_01_sys(
    PlanetManifestST& io_manifest,
    uint32_t confirmed_state_count
) noexcept {
    io_manifest.state_count = confirmed_state_count;
    format_planet_manifest_filenames_st08(io_manifest);
}

#endif // H_SYSTEM_01_SYS_EXTERNAL_MANIFEST_RUNNER_HPP
