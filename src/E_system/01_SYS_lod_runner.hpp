// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef E_SYSTEM_01_SYS_LOD_RUNNER_HPP
#define E_SYSTEM_01_SYS_LOD_RUNNER_HPP

// ============================================================================
// E_system ゲームエンジン向けスケールダウン＆Draco出力統括システム: 01_SYS_lod_runner
// 仕様書: src/E_system/02_SYS_docs/01_SYS_lod_runner.md
// 責務:
//   - フェーズ01: Blender実行バイナリ、入力実寸GLB、および非線形縮小パラメータの事前検証
//   - フェーズ02: 01_FB_spatial_tex_scaledown -> 02_FB_lod_render_preview ->
//                 03_FB_draco_export の直列結合と一時実行スクリプト書き出し (ポリゴン削減なし)
//   - フェーズ03: Blenderサブプロセス同期実行と所要時間計測
//   - フェーズ04: 出力GLB / 縮小WebP / 俯瞰PNG / クローズアップPNG / メトリクスファイル検証と書き戻し
// ============================================================================

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <system_error>

#include "../ST/05_PUB_lod_pipeline.hpp"
#include "FB/01_FB_spatial_tex_scaledown.hpp"
#include "FB/02_FB_lod_render_preview.hpp"
#include "FB/03_FB_draco_export.hpp"
#include "FB/04_FB_boundary_mesh_decimator.hpp"

inline constexpr uint16_t E_SYS_EXIT_CODE_BIN_MISSING   = 127U;
inline constexpr uint16_t E_SYS_EXIT_CODE_ASSET_MISSING = 2U;

struct LodRunnerPathsST {
    const char*                blender_bin_path = "app/blender/blender.exe";
    const char*                temp_script_path = "scratch/build_lod.py";
    SpatialTexScaledownPathsST scaledown_paths  = make_default_spatial_tex_scaledown_paths_e01_fb();
    LodRenderConfigST          render_cfg       = make_default_lod_render_config_e02_fb();
    DracoExportPathsST         export_paths     = make_default_draco_export_paths_e03_fb();
    DecimatePathsST            decimate_paths   = make_default_decimate_paths_e04_fb();
};

inline LodRunnerPathsST make_default_lod_runner_paths_01_sys() noexcept {
    return LodRunnerPathsST{};
}

inline bool e_sys_is_valid_c_path_01_sys(const char* path) noexcept {
    return (path != nullptr) && (path[0] != '\0');
}

inline bool e_sys_has_nonempty_file_01_sys(const char* path) noexcept {
    if (!e_sys_is_valid_c_path_01_sys(path)) {
        return false;
    }
    std::error_code ec;
    const std::filesystem::path p(path);
    if (!std::filesystem::exists(p, ec) || ec || std::filesystem::is_directory(p, ec) || ec) {
        return false;
    }
    const uintmax_t sz = std::filesystem::file_size(p, ec);
    return (!ec) && (sz > 0U);
}

inline std::string e_sys_normalize_exec_path_01_sys(const char* raw_path) {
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

inline bool e_sys_write_script_file_01_sys(const char* script_path, const std::string& content) noexcept {
    if (!e_sys_is_valid_c_path_01_sys(script_path)) {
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
    return std::fclose(fp) == 0;
}

inline bool e_sys_parse_metrics_txt_01_sys(const char* txt_path, LodMetricsReportST& out_m) {
    if (!e_sys_has_nonempty_file_01_sys(txt_path)) {
        return false;
    }
    std::ifstream ifs(txt_path);
    if (!ifs.is_open()) {
        return false;
    }
    std::string line;
    while (std::getline(ifs, line)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = line.substr(0U, eq);
        const char*       val = line.c_str() + eq + 1U;
        if      (key == "applied_scale_k")       out_m.applied_scale_k       = std::strtod(val, nullptr);
        else if (key == "before_bbox_x")         out_m.before_bbox_x         = std::strtod(val, nullptr);
        else if (key == "before_bbox_y")         out_m.before_bbox_y         = std::strtod(val, nullptr);
        else if (key == "before_bbox_z")         out_m.before_bbox_z         = std::strtod(val, nullptr);
        else if (key == "after_bbox_x")          out_m.after_bbox_x          = std::strtod(val, nullptr);
        else if (key == "after_bbox_y")          out_m.after_bbox_y          = std::strtod(val, nullptr);
        else if (key == "after_bbox_z")          out_m.after_bbox_z          = std::strtod(val, nullptr);
        else if (key == "before_glb_bytes")      out_m.before_glb_bytes      = std::strtoull(val, nullptr, 10);
        else if (key == "after_glb_bytes")       out_m.after_glb_bytes       = std::strtoull(val, nullptr, 10);
        else if (key == "before_vram_est_bytes") out_m.before_vram_est_bytes = std::strtoull(val, nullptr, 10);
        else if (key == "after_vram_est_bytes")  out_m.after_vram_est_bytes  = std::strtoull(val, nullptr, 10);
        else if (key == "before_verts")          out_m.before_verts          = static_cast<uint32_t>(std::strtoul(val, nullptr, 10));
        else if (key == "before_tris")           out_m.before_tris           = static_cast<uint32_t>(std::strtoul(val, nullptr, 10));
        else if (key == "after_verts")           out_m.after_verts           = static_cast<uint32_t>(std::strtoul(val, nullptr, 10));
        else if (key == "after_tris")            out_m.after_tris            = static_cast<uint32_t>(std::strtoul(val, nullptr, 10));
        else if (key == "before_ocean_tris")     out_m.before_ocean_tris     = static_cast<uint32_t>(std::strtoul(val, nullptr, 10));
        else if (key == "after_ocean_tris")      out_m.after_ocean_tris      = static_cast<uint32_t>(std::strtoul(val, nullptr, 10));
        else if (key == "before_tex_w")          out_m.before_tex_w          = static_cast<uint16_t>(std::strtoul(val, nullptr, 10));
        else if (key == "before_tex_h")          out_m.before_tex_h          = static_cast<uint16_t>(std::strtoul(val, nullptr, 10));
        else if (key == "after_tex_w")           out_m.after_tex_w           = static_cast<uint16_t>(std::strtoul(val, nullptr, 10));
        else if (key == "after_tex_h")           out_m.after_tex_h           = static_cast<uint16_t>(std::strtoul(val, nullptr, 10));
        else if (key == "draco_verified")             out_m.draco_verified             = static_cast<uint8_t>(std::strtoul(val, nullptr, 10));
        else if (key == "single_webp_verified")       out_m.single_webp_verified       = static_cast<uint8_t>(std::strtoul(val, nullptr, 10));
        else if (key == "audit_non_manifold_edges")   out_m.audit_non_manifold_edges   = static_cast<uint32_t>(std::strtoul(val, nullptr, 10));
        else if (key == "audit_boundary_edges")       out_m.audit_boundary_edges       = static_cast<uint32_t>(std::strtoul(val, nullptr, 10));
        else if (key == "audit_boundary_loops")       out_m.audit_boundary_loops       = static_cast<uint32_t>(std::strtoul(val, nullptr, 10));
        else if (key == "audit_duplicate_faces")      out_m.audit_duplicate_faces      = static_cast<uint32_t>(std::strtoul(val, nullptr, 10));
        else if (key == "terrain_material_count")     out_m.terrain_material_count     = static_cast<uint32_t>(std::strtoul(val, nullptr, 10));
        else if (key == "audit_locked_verts")         out_m.audit_locked_verts         = static_cast<uint32_t>(std::strtoul(val, nullptr, 10));
        else if (key == "audit_locked_edges")         out_m.audit_locked_edges         = static_cast<uint32_t>(std::strtoul(val, nullptr, 10));
        else if (key == "audit_max_locked_disp")      out_m.audit_max_locked_disp      = std::strtod(val, nullptr);
        else if (key == "ocean_skirt_faces_removed")  out_m.ocean_skirt_faces_removed  = static_cast<uint32_t>(std::strtoul(val, nullptr, 10));
        else if (key == "decimate_elapsed_ms")        out_m.decimate_elapsed_ms        = static_cast<uint32_t>(std::strtoul(val, nullptr, 10));
        else if (key == "open_sheet_verified")        out_m.open_sheet_verified        = static_cast<uint8_t>(std::strtoul(val, nullptr, 10));
    }
    return true;
}

inline LodPipelineDiagCode execute_lod_runner_01_sys(
    LodPipelineConfigST& cfg,
    const LodRunnerPathsST& paths = make_default_lod_runner_paths_01_sys(),
    LodMetricsReportST* out_metrics = nullptr
) {
    cfg.stage                = static_cast<uint8_t>(LOD_STAGE_NONE);
    cfg.diag_code            = static_cast<uint8_t>(PASS_LOD_SUCCESS);
    cfg.exit_code            = 0U;
    cfg.exec_elapsed_time_ms = 0U;
    if (out_metrics != nullptr) {
        std::memset(out_metrics, 0, sizeof(LodMetricsReportST));
    }

    auto fail_with = [&](LodPipelineDiagCode code, uint16_t exit_code_override = 0U) noexcept -> LodPipelineDiagCode {
        if (exit_code_override != 0U) {
            cfg.exit_code = exit_code_override;
        }
        cfg.diag_code = static_cast<uint8_t>(code);
        if (out_metrics != nullptr) {
            out_metrics->diag_code = static_cast<uint8_t>(code);
        }
        return code;
    };

    // フェーズ01: 事前入力およびパラメータ検証
    if (!is_valid_lod_pipeline_params_st05(cfg) ||
        !e_sys_is_valid_c_path_01_sys(paths.temp_script_path) ||
        !e_sys_is_valid_c_path_01_sys(paths.export_paths.output_lod_glb_path)) {
        return fail_with(FAIL_LOD_INVALID_PARAMS);
    }
    if (!e_sys_has_nonempty_file_01_sys(paths.blender_bin_path)) {
        return fail_with(FAIL_LOD_BINARY_NOT_FOUND, E_SYS_EXIT_CODE_BIN_MISSING);
    }
    if (!e_sys_has_nonempty_file_01_sys(paths.scaledown_paths.input_glb_path)) {
        return fail_with(FAIL_LOD_INPUT_GLB_MISSING, E_SYS_EXIT_CODE_ASSET_MISSING);
    }
    cfg.stage = static_cast<uint8_t>(LOD_STAGE_INPUT_VALIDATED);

    // フェーズ01.5: C++23 境界保護 3D ポリゴン削減 & 海面スカート削除
    SpatialTexScaledownPathsST effective_e01_paths = paths.scaledown_paths;
    DecimateBaselineST dec_baseline{};
    if (cfg.flag_enable_decimate != 0U) {
        DecimateMetricsST dec_m{};
        const LodPipelineDiagCode rc_dec = e04_decimate_glb_boundary_locked_fb(
            cfg, paths.scaledown_paths.input_glb_path, paths.decimate_paths, dec_m
        );
        if (rc_dec != PASS_LOD_SUCCESS) {
            return fail_with(rc_dec);
        }
        effective_e01_paths.input_glb_path = paths.decimate_paths.temp_decimated_glb_path;
        dec_baseline.has_baseline              = 1U;
        dec_baseline.orig_glb_bytes            = dec_m.before_glb_bytes;
        dec_baseline.orig_verts                = dec_m.before_verts;
        dec_baseline.orig_tris                 = dec_m.before_tris;
        dec_baseline.orig_ocean_verts          = dec_m.before_ocean_verts;
        dec_baseline.orig_ocean_tris           = dec_m.before_ocean_tris;
        dec_baseline.audit_locked_verts        = dec_m.audit_locked_verts;
        dec_baseline.audit_locked_edges        = dec_m.audit_locked_edges;
        dec_baseline.ocean_skirt_faces_removed = dec_m.ocean_skirt_faces_removed;
        dec_baseline.decimate_elapsed_ms       = dec_m.decimate_elapsed_ms;
        dec_baseline.audit_max_locked_disp     = dec_m.audit_max_locked_disp;
    }

    // フェーズ02: スケールダウン -> 検証撮影 -> GLB出力 の直列スクリプト結合
    std::string py_script;
    py_script.reserve(28672U);
    py_script += "# ============================================================================\n";
    py_script += "# [E_SYS][01_SYS_lod_runner] Serialized Scale-Down -> Render -> GLB Export\n";
    py_script += "# ============================================================================\n";
    py_script += "import sys\nimport bpy\n\n";

    LodPipelineDiagCode rc = append_spatial_tex_scaledown_script_e01_fb(
        py_script, cfg, effective_e01_paths, dec_baseline
    );
    if (rc != PASS_LOD_SUCCESS) {
        return fail_with(rc);
    }
    py_script.push_back('\n');
    rc = append_lod_render_preview_script_e02_fb(py_script, cfg, paths.render_cfg);
    if (rc != PASS_LOD_SUCCESS) {
        return fail_with(rc);
    }
    py_script.push_back('\n');
    rc = append_draco_export_script_e03_fb(py_script, cfg, paths.export_paths);
    if (rc != PASS_LOD_SUCCESS) {
        return fail_with(rc);
    }
    py_script += "\n# [01_SYS_lod_runner] Headless clean shutdown\n";
    py_script += "bpy.ops.wm.quit_blender()\n";
    py_script += "sys.exit(0)\n";

    if (!e_sys_write_script_file_01_sys(paths.temp_script_path, py_script)) {
        return fail_with(FAIL_LOD_SCRIPT_GEN_ERROR);
    }
    cfg.stage = static_cast<uint8_t>(LOD_STAGE_SCRIPT_EMITTED);

    // フェーズ03: 外部Blenderサブプロセス同期起動
    const std::string abs_bin    = e_sys_normalize_exec_path_01_sys(paths.blender_bin_path);
    const std::string abs_script = e_sys_normalize_exec_path_01_sys(paths.temp_script_path);
#ifdef _WIN32
    const std::string cmd =
        "\"\"" + abs_bin + "\" -b --python-exit-code 1 --python \"" + abs_script + "\"\"";
#else
    const std::string cmd =
        "\"" + abs_bin + "\" -b --python-exit-code 1 --python \"" + abs_script + "\"";
#endif

    const auto t0      = std::chrono::steady_clock::now();
    const int  raw_ret = std::system(cmd.c_str());
    const auto t1      = std::chrono::steady_clock::now();
    const auto dt_ms   = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
    if (dt_ms <= 0) {
        cfg.exec_elapsed_time_ms = 0U;
    } else if (dt_ms >= static_cast<decltype(dt_ms)>(std::numeric_limits<uint32_t>::max())) {
        cfg.exec_elapsed_time_ms = std::numeric_limits<uint32_t>::max();
    } else {
        cfg.exec_elapsed_time_ms = static_cast<uint32_t>(dt_ms);
    }
    cfg.exit_code = static_cast<uint16_t>(raw_ret);
    cfg.stage     = static_cast<uint8_t>(LOD_STAGE_PROCESS_FINISHED);

    // フェーズ04: 終了ステータス・成果物検証
    if (raw_ret != 0) {
        return fail_with(FAIL_LOD_PROCESS_CRASH);
    }
    if (cfg.timeout_limit_ms > 0U && cfg.exec_elapsed_time_ms > cfg.timeout_limit_ms) {
        return fail_with(FAIL_LOD_TIMEOUT_EXCEEDED);
    }
    if (!e_sys_has_nonempty_file_01_sys(paths.export_paths.output_lod_glb_path)) {
        return fail_with(FAIL_LOD_OUTPUT_VERIFY_ERROR);
    }
    if (e_sys_is_valid_c_path_01_sys(paths.export_paths.output_scaled_webp_path) &&
        !e_sys_has_nonempty_file_01_sys(paths.export_paths.output_scaled_webp_path)) {
        return fail_with(FAIL_LOD_OUTPUT_VERIFY_ERROR);
    }
    if (cfg.flag_export_preview_png != 0U &&
        !e_sys_has_nonempty_file_01_sys(paths.render_cfg.output_preview_png_path)) {
        return fail_with(FAIL_LOD_OUTPUT_VERIFY_ERROR);
    }
    if (cfg.flag_export_closeup_png != 0U &&
        !e_sys_has_nonempty_file_01_sys(paths.render_cfg.output_closeup_png_path)) {
        return fail_with(FAIL_LOD_OUTPUT_VERIFY_ERROR);
    }
    if (cfg.flag_export_metrics_txt != 0U) {
        if (!e_sys_has_nonempty_file_01_sys(paths.export_paths.output_metrics_txt_path)) {
            return fail_with(FAIL_LOD_OUTPUT_VERIFY_ERROR);
        }
        if (out_metrics != nullptr) {
            if (!e_sys_parse_metrics_txt_01_sys(paths.export_paths.output_metrics_txt_path, *out_metrics)) {
                return fail_with(FAIL_LOD_OUTPUT_VERIFY_ERROR);
            }
            if (out_metrics->open_sheet_verified == 0U) {
                return fail_with(FAIL_LOD_OUTPUT_VERIFY_ERROR);
            }
            out_metrics->diag_code = static_cast<uint8_t>(PASS_LOD_SUCCESS);
        }
    }

    cfg.stage     = static_cast<uint8_t>(LOD_STAGE_OUTPUT_VERIFIED);
    cfg.diag_code = static_cast<uint8_t>(PASS_LOD_SUCCESS);
    return PASS_LOD_SUCCESS;
}

#endif // E_SYSTEM_01_SYS_LOD_RUNNER_HPP
