// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef U_SYSTEM_FB_05_FB_UNIQUE_BLENDER_SCULPTOR_HPP
#define U_SYSTEM_FB_05_FB_UNIQUE_BLENDER_SCULPTOR_HPP

// ============================================================================
// U_system 機能ブロック: 05_FB_unique_blender_sculptor
// 仕様書: src/U_system/01_FB_docs/05_FB_unique_blender_sculptor.md
// 責務:
//   - UniqueVertexSculptRecordST[] ('USCP' バイナリ仕様ファイル) を出力し、
//     Blender bmesh API 連携スクリプタ (refine_earth_surface_and_mesh.py) を
//     起動して頂点単位スカルプト・海岸段差緩和・高精細オーガニックテクスチャ合成を実行する。
//   - スカルプト後の planet_coords.bin をメモリへ再同期し、次工程 (FB1 海峡監査 /
//     FB4 USB2 更新 / E_system LOD 削減) との幾何整合性を 100% 維持する。
// ============================================================================

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

#include "../../ST/10_PUB_unique_celestial.hpp"
#include "01_FB_unique_master_loader.hpp"

struct UniqueBlenderSculptPathsST {
    std::filesystem::path blender_bin_path;
    std::filesystem::path refine_script_path;
    std::filesystem::path out_dir;
    std::filesystem::path out_coords_bin_path;
    std::filesystem::path out_glb_path;
    std::filesystem::path out_webp_path;
    std::filesystem::path out_preview_png_path;
    std::filesystem::path out_closeup_png_path;
    std::filesystem::path sculpt_bin_path;
};

struct UniqueSculptHeader05FbST {
    uint32_t magic;      // "USCP" (0x50435355)
    uint32_t version;    // 1
    uint32_t count;
    uint32_t flags;
};
static_assert(sizeof(UniqueSculptHeader05FbST) == 16, "UniqueSculptHeader05FbST must be strictly 16 bytes");

inline UniqueCelestialDiagCode execute_unique_blender_sculptor_05_fb(
    const UniqueCelestialConfigST& cfg,
    const UniqueBlenderSculptPathsST& paths,
    const UniqueVertexSculptRecordST* sculpt_recs,
    uint32_t sculpt_count,
    bool refine_surface,
    UniqueCelestialWorkspaceST& ws,
    UniqueCelestialMetricsST& io_metrics
) {
    if (sculpt_count == 0U && !refine_surface) {
        io_metrics.diag_code = PASS_UNIQUE_SUCCESS;
        return PASS_UNIQUE_SUCCESS;
    }

    if (paths.blender_bin_path.empty() || paths.refine_script_path.empty() ||
        paths.out_glb_path.empty() || paths.out_coords_bin_path.empty() ||
        ws.elev_m == nullptr) {
        io_metrics.diag_code = FAIL_UNIQUE_SCULPT_ERROR;
        return FAIL_UNIQUE_SCULPT_ERROR;
    }

    std::error_code ec;
    if (!std::filesystem::exists(paths.blender_bin_path, ec) ||
        !std::filesystem::exists(paths.refine_script_path, ec) ||
        !std::filesystem::exists(paths.out_glb_path, ec)) {
        io_metrics.diag_code = FAIL_UNIQUE_SCULPT_ERROR;
        return FAIL_UNIQUE_SCULPT_ERROR;
    }

    // 1. UniqueVertexSculptRecordST バイナリ仕様ファイル ('USCP') を書き出し
    const std::filesystem::path sculpt_spec =
        paths.sculpt_bin_path.empty() ? (paths.out_dir / "bin" / "unique_sculpt_spec.bin") : paths.sculpt_bin_path;
    if (!sculpt_spec.parent_path().empty()) {
        std::filesystem::create_directories(sculpt_spec.parent_path(), ec);
    }
    {
        std::ofstream ofs(sculpt_spec, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) {
            io_metrics.diag_code = FAIL_UNIQUE_SCULPT_ERROR;
            return FAIL_UNIQUE_SCULPT_ERROR;
        }
        UniqueSculptHeader05FbST hdr{};
        hdr.magic   = 0x50435355U; // "USCP"
        hdr.version = 1U;
        hdr.count   = sculpt_count;
        hdr.flags   = refine_surface ? 1U : 0U;
        ofs.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
        if (sculpt_count > 0U && sculpt_recs != nullptr) {
            ofs.write(
                reinterpret_cast<const char*>(sculpt_recs),
                static_cast<std::streamsize>(sculpt_count) * static_cast<std::streamsize>(sizeof(UniqueVertexSculptRecordST))
            );
        }
        ofs.flush();
        if (!ofs.good()) {
            io_metrics.diag_code = FAIL_UNIQUE_SCULPT_ERROR;
            return FAIL_UNIQUE_SCULPT_ERROR;
        }
    }

    // Read-Only が残っていれば解除して Blender から上書き可能にする
    auto clear_ro = [&](const std::filesystem::path& p) {
        if (!p.empty() && std::filesystem::exists(p, ec)) {
            std::filesystem::permissions(
                p, std::filesystem::perms::owner_write, std::filesystem::perm_options::add, ec
            );
        }
    };
    clear_ro(paths.out_coords_bin_path);
    clear_ro(paths.out_glb_path);
    clear_ro(paths.out_webp_path);
    clear_ro(paths.out_preview_png_path);
    clear_ro(paths.out_closeup_png_path);

    // 2. Blender bmesh 頂点スカルプト＆サーフェス再合成を実行
    auto norm_win = [](const std::filesystem::path& p) -> std::string {
        std::error_code aec;
        std::filesystem::path ap = std::filesystem::absolute(p, aec).lexically_normal();
        if (aec) ap = p;
        std::string s = ap.string();
#ifdef _WIN32
        std::replace(s.begin(), s.end(), '/', '\\');
#endif
        return s;
    };
    const std::string abs_bin    = norm_win(paths.blender_bin_path);
    const std::string abs_script = norm_win(paths.refine_script_path);
    std::string inner_cmd = "\"" + abs_bin + "\" -b --python-exit-code 1 --python \"" + abs_script + "\" -- \"" +
                            norm_win(paths.out_dir) + "\" \"" +
                            norm_win(sculpt_spec) + "\" \"" +
                            norm_win(paths.out_glb_path) + "\" \"" +
                            norm_win(paths.out_webp_path) + "\" \"" +
                            norm_win(paths.out_preview_png_path) + "\" \"" +
                            norm_win(paths.out_closeup_png_path) + "\"";
#ifdef _WIN32
    const std::string cmd = "\"" + inner_cmd + "\"";
#else
    const std::string cmd = inner_cmd;
#endif
    const int rc = std::system(cmd.c_str());
    if (rc != 0) {
        io_metrics.diag_code = FAIL_UNIQUE_SCULPT_ERROR;
        return FAIL_UNIQUE_SCULPT_ERROR;
    }

    // 3. スカルプト後の planet_coords.bin をメモリへ再同期
    const size_t total = static_cast<size_t>(cfg.map_width) * static_cast<size_t>(cfg.map_height);
    if (!usys_read_exact_bin_01_fb<int16_t>(paths.out_coords_bin_path, total, ws.elev_m)) {
        io_metrics.diag_code = FAIL_UNIQUE_SCULPT_ERROR;
        return FAIL_UNIQUE_SCULPT_ERROR;
    }

    io_metrics.sculpt_records_applied = sculpt_count;
    io_metrics.diag_code = PASS_UNIQUE_SUCCESS;
    return PASS_UNIQUE_SUCCESS;
}

#endif // U_SYSTEM_FB_05_FB_UNIQUE_BLENDER_SCULPTOR_HPP
