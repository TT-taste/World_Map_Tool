// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef C_SYSTEM_01_SYS_PROCESS_RUNNER_HPP
#define C_SYSTEM_01_SYS_PROCESS_RUNNER_HPP

// ============================================================================
// C_system プロセス起動統括システムヘッダー: 01_SYS_process_runner
// 仕様書: src/C_system/02_SYS_docs/01_SYS_process_runner.md
// 責務:
//   - フェーズ01: 外部Blender実行バイナリ、B_system出力資産、金型GLBアセットの存在検証
//   - フェーズ02: 01_FB_mesh_builder -> 02_FB_elevation_displace ->
//                 03_FB_material_texture -> 04_FB_diorama_export の直列結合と一時スクリプト書き出し
//   - フェーズ03: OS標準絶対パス正規化・クォート保護コマンド構築とBlender同期サブプロセス起動
//   - フェーズ04: OS終了コード・タイムアウト・期待出力成果物(PNG/GLB)検証と診断結果書き戻し
// ============================================================================

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <string>
#include <system_error>

#include "../ST/02_PUB_blender_pipeline.hpp"
#include "FB/01_FB_mesh_builder.hpp"
#include "FB/02_FB_elevation_displace.hpp"
#include "FB/03_FB_material_texture.hpp"
#include "FB/04_FB_diorama_export.hpp"

// ----------------------------------------------------------------------------
// プロセス起動統括 構成データシート構造体・既定定数
// ----------------------------------------------------------------------------

inline constexpr uint16_t C_SYS_EXIT_CODE_BIN_MISSING   = 127U;
inline constexpr uint16_t C_SYS_EXIT_CODE_ASSET_MISSING = 2U;

struct ProcessRunnerConfigST {
    const char*               blender_bin_path = "app/blender/blender.exe";
    const char*               temp_script_path = "scratch/build_terrain.py";
    MeshBuilderPathsST        mesh_paths       = make_default_mesh_builder_paths_01_fb();
    MeshBuilderGeometryST     mesh_geom        = make_default_mesh_builder_geometry_01_fb();
    ElevationDisplaceConfigST disp_cfg         = make_default_elevation_displace_config_02_fb();
    MaterialTextureConfigST   mat_cfg          = make_default_material_texture_config_03_fb();
    DioramaExportConfigST     dio_cfg          = make_default_diorama_export_config_04_fb();
};

inline ProcessRunnerConfigST make_default_process_runner_config_01_sys() noexcept {
    return ProcessRunnerConfigST{};
}

// ----------------------------------------------------------------------------
// 内部パス検証・正規化・スクリプト書き出しヘルパー
// ----------------------------------------------------------------------------

inline bool c_sys_is_valid_c_path_01_sys(const char* path) noexcept {
    return (path != nullptr) && (path[0] != '\0');
}

inline bool c_sys_has_nonempty_file_01_sys(const char* path) noexcept {
    if (!c_sys_is_valid_c_path_01_sys(path)) {
        return false;
    }
    std::error_code ec;
    const std::filesystem::path p(path);
    if (!std::filesystem::exists(p, ec) || ec) {
        return false;
    }
    if (std::filesystem::is_directory(p, ec) || ec) {
        return false;
    }
    const uintmax_t sz = std::filesystem::file_size(p, ec);
    return (!ec) && (sz > 0U);
}

inline std::string c_sys_normalize_exec_path_01_sys(const char* raw_path) {
    std::error_code ec;
    std::filesystem::path abs_p = std::filesystem::absolute(raw_path, ec);
    if (ec) {
        abs_p = std::filesystem::path(raw_path);
    }
    abs_p = abs_p.lexically_normal();
    std::string out = abs_p.string();
#ifdef _WIN32
    std::replace(out.begin(), out.end(), '/', '\\');
#endif
    return out;
}

inline bool c_sys_write_script_file_01_sys(const char* script_path, const std::string& content) noexcept {
    if (!c_sys_is_valid_c_path_01_sys(script_path)) {
        return false;
    }
    std::error_code ec;
    const std::filesystem::path sp(script_path);
    const std::filesystem::path parent_dir = sp.parent_path();
    if (!parent_dir.empty() && !std::filesystem::exists(parent_dir, ec)) {
        if (!std::filesystem::create_directories(parent_dir, ec) && ec) {
            return false;
        }
    }

    std::FILE* fp = std::fopen(script_path, "wb");
    if (fp == nullptr) {
        return false;
    }
    if (!content.empty()) {
        const size_t written = std::fwrite(content.data(), 1U, content.size(), fp);
        if (written != content.size()) {
            (void)std::fclose(fp);
            return false;
        }
    }
    if (std::fflush(fp) != 0) {
        (void)std::fclose(fp);
        return false;
    }
    if (std::fclose(fp) != 0) {
        return false;
    }
    return true;
}

// ----------------------------------------------------------------------------
// C_system プロセス起動統括エントリーポイント: 01_SYS_process_runner
// ----------------------------------------------------------------------------

inline BlenderPipelineDiagCode execute_process_runner_01_sys(
    BlenderPipelineConfigST& cfg,
    const ProcessRunnerConfigST& runner_cfg = make_default_process_runner_config_01_sys()
) {
    cfg.flag_handshake_verified = 0U;
    cfg.handshake_stage         = static_cast<uint8_t>(BLD_STAGE_NONE);
    cfg.exit_code               = 0U;
    cfg.exec_elapsed_time_ms    = 0U;

    auto fail_with = [&](BlenderPipelineDiagCode code, uint16_t exit_code_override = 0U) noexcept -> BlenderPipelineDiagCode {
        if (exit_code_override != 0U) {
            cfg.exit_code = exit_code_override;
        }
        cfg.pipeline_diag_code = static_cast<uint8_t>(code);
        return code;
    };

    // ========================================================================
    // フェーズ01: 事前資産および環境検証 (Pre-flight Validation Phase)
    // ========================================================================
    if (!c_sys_has_nonempty_file_01_sys(runner_cfg.blender_bin_path)) {
        return fail_with(FAIL_BLD_BINARY_NOT_FOUND, C_SYS_EXIT_CODE_BIN_MISSING);
    }

    if (cfg.map_width == 0U || cfg.map_height == 0U ||
        !c_sys_is_valid_c_path_01_sys(runner_cfg.temp_script_path)) {
        return fail_with(FAIL_BLD_TERRAIN_SCRIPT_GEN_ERROR);
    }

    if (!c_sys_has_nonempty_file_01_sys(runner_cfg.mesh_paths.hex_grid_coords_bin_path) ||
        !c_sys_has_nonempty_file_01_sys(runner_cfg.disp_cfg.coords_bin_path) ||
        !c_sys_has_nonempty_file_01_sys(runner_cfg.mat_cfg.webp_texture_path)) {
        return fail_with(FAIL_BLD_INPUT_ASSET_MISSING, C_SYS_EXIT_CODE_ASSET_MISSING);
    }

    if (!c_sys_has_nonempty_file_01_sys(runner_cfg.mesh_paths.hex_unit_glb_path)) {
        return fail_with(FAIL_BLD_BINARY_NOT_FOUND, C_SYS_EXIT_CODE_BIN_MISSING);
    }

    cfg.handshake_stage = static_cast<uint8_t>(BLD_STAGE_ASSETS_VALIDATED);

    // ========================================================================
    // フェーズ02: 機能ブロック直列結合およびスクリプト書き出し (Wiring & Emit)
    // ========================================================================
    std::string py_script;
    py_script.reserve(24576U);

    // シーン・ビューポート初期化命令
    py_script += "# ============================================================================\n";
    py_script += "# [C_SYS][01_SYS_process_runner] Auto-generated Serialized Blender Pipeline\n";
    py_script += "# ============================================================================\n";
    py_script += "import sys\n";
    py_script += "import bpy\n";
    py_script += "try:\n";
    py_script += "    bpy.context.preferences.view.show_splash = False\n";
    py_script += "except Exception:\n";
    py_script += "    pass\n\n";

    BlenderPipelineDiagCode rc = append_mesh_builder_script_01_fb(
        py_script, cfg, runner_cfg.mesh_paths, runner_cfg.mesh_geom
    );
    if (rc != PASS_BLD_PIPELINE_SUCCESS) {
        return fail_with(rc);
    }

    py_script.push_back('\n');
    rc = append_elevation_displace_script_02_fb(py_script, cfg, runner_cfg.disp_cfg);
    if (rc != PASS_BLD_PIPELINE_SUCCESS) {
        return fail_with(rc);
    }

    py_script.push_back('\n');
    rc = append_material_texture_script_03_fb(py_script, cfg, runner_cfg.mat_cfg);
    if (rc != PASS_BLD_PIPELINE_SUCCESS) {
        return fail_with(rc);
    }

    py_script.push_back('\n');
    DioramaExportConfigST synced_dio_cfg = runner_cfg.dio_cfg;
    synced_dio_cfg.ocean_z_scale_multiplier = runner_cfg.disp_cfg.z_scale_multiplier;
    rc = append_diorama_export_script_04_fb(py_script, cfg, synced_dio_cfg);
    if (rc != PASS_BLD_PIPELINE_SUCCESS) {
        return fail_with(rc);
    }

    // GUI維持フラグ無効時はヘッドレス実行後の明示的正常終了を保証
    if (cfg.flag_keep_blender_open == 0U) {
        py_script += "\n# [01_SYS_process_runner] Headless clean shutdown\n";
        py_script += "bpy.ops.wm.quit_blender()\n";
        py_script += "sys.exit(0)\n";
    }

    if (!c_sys_write_script_file_01_sys(runner_cfg.temp_script_path, py_script)) {
        return fail_with(FAIL_BLD_TERRAIN_SCRIPT_GEN_ERROR);
    }

    cfg.handshake_stage = static_cast<uint8_t>(BLD_STAGE_SCRIPT_EMITTED);

    // ========================================================================
    // フェーズ03: 外部Blenderサブプロセス起動および時間監視 (Subprocess Exec)
    // ========================================================================
    const std::string abs_bin    = c_sys_normalize_exec_path_01_sys(runner_cfg.blender_bin_path);
    const std::string abs_script = c_sys_normalize_exec_path_01_sys(runner_cfg.temp_script_path);
    const char*       mode_arg   = (cfg.flag_keep_blender_open == 0U) ? " -b" : "";

#ifdef _WIN32
    // Windows cmd.exe の外周クォート剥離仕様に対応した2重クォート保護
    const std::string cmd =
        "\"\"" + abs_bin + "\"" + mode_arg + " --python-exit-code 1 --python \"" + abs_script + "\"\"";
#else
    const std::string cmd =
        "\"" + abs_bin + "\"" + mode_arg + " --python-exit-code 1 --python \"" + abs_script + "\"";
#endif

    const auto t_start = std::chrono::steady_clock::now();
    const int  raw_ret = std::system(cmd.c_str());
    const auto t_end   = std::chrono::steady_clock::now();

    const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(t_end - t_start).count();
    if (elapsed_ms <= 0) {
        cfg.exec_elapsed_time_ms = 0U;
    } else if (elapsed_ms >= static_cast<decltype(elapsed_ms)>(std::numeric_limits<uint32_t>::max())) {
        cfg.exec_elapsed_time_ms = std::numeric_limits<uint32_t>::max();
    } else {
        cfg.exec_elapsed_time_ms = static_cast<uint32_t>(elapsed_ms);
    }

    cfg.exit_code       = static_cast<uint16_t>(raw_ret);
    cfg.handshake_stage = static_cast<uint8_t>(BLD_STAGE_PROCESS_FINISHED);

    // ========================================================================
    // フェーズ04: 終了ステータスおよび成果物生成確認 (Completion Verify)
    // ========================================================================
    if (raw_ret != 0) {
        return fail_with(FAIL_BLD_PROCESS_CRASH);
    }

    if (cfg.flag_keep_blender_open == 0U &&
        cfg.timeout_limit_ms > 0U &&
        cfg.exec_elapsed_time_ms > cfg.timeout_limit_ms) {
        return fail_with(FAIL_BLD_TIMEOUT_EXCEEDED);
    }

    if (cfg.flag_export_verification_images != 0U) {
        if (!c_sys_has_nonempty_file_01_sys(runner_cfg.dio_cfg.verification_png_path)) {
            return fail_with(FAIL_BLD_OUTPUT_VERIFY_ERROR);
        }
    }

    if (cfg.flag_export_final_glb != 0U) {
        if (!c_sys_has_nonempty_file_01_sys(runner_cfg.dio_cfg.final_glb_path)) {
            return fail_with(FAIL_BLD_OUTPUT_VERIFY_ERROR);
        }
    }

    cfg.flag_handshake_verified = 1U;
    cfg.handshake_stage         = static_cast<uint8_t>(BLD_STAGE_OUTPUT_VERIFIED);
    cfg.pipeline_diag_code      = static_cast<uint8_t>(PASS_BLD_PIPELINE_SUCCESS);
    return PASS_BLD_PIPELINE_SUCCESS;
}

#endif // C_SYSTEM_01_SYS_PROCESS_RUNNER_HPP
