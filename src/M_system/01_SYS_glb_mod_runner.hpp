// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef M_SYSTEM_01_SYS_GLB_MOD_RUNNER_HPP
#define M_SYSTEM_01_SYS_GLB_MOD_RUNNER_HPP

// ============================================================================
// M_system 統括ランナー: 01_SYS_glb_mod_runner
// 仕様書: src/M_system/02_SYS_docs/01_SYS_glb_mod_runner.md
// 責務:
//   - コマンド種別に応じて 02_FB_glb_meta_extractor / 03_FB_glb_meta_injector を
//     直列呼び出しし、処理時間計測・機械可読 JSON レポート出力・診断コード確定を行う。
// ============================================================================

#include <chrono>
#include <string>

#include "../ST/11_PUB_glb_mod_patcher.hpp"
#include "FB/01_FB_glb_container_io.hpp"
#include "FB/02_FB_glb_meta_extractor.hpp"
#include "FB/03_FB_glb_meta_injector.hpp"

inline const char* msys_diag_code_name_01_sys(GlbModDiagCode code) noexcept {
    switch (code) {
        case PASS_GLB_MOD_SUCCESS:          return "PASS_GLB_MOD_SUCCESS";
        case FAIL_GLB_MOD_INVALID_ARGS:     return "FAIL_GLB_MOD_INVALID_ARGS";
        case FAIL_GLB_MOD_IO_ERROR:         return "FAIL_GLB_MOD_IO_ERROR";
        case FAIL_GLB_MOD_GLB_CORRUPT:      return "FAIL_GLB_MOD_GLB_CORRUPT";
        case FAIL_GLB_MOD_JSON_SYNTAX:      return "FAIL_GLB_MOD_JSON_SYNTAX";
        case FAIL_GLB_MOD_BUNDLE_MISSING:   return "FAIL_GLB_MOD_BUNDLE_MISSING";
        case FAIL_GLB_MOD_INJECT_ERROR:     return "FAIL_GLB_MOD_INJECT_ERROR";
        case FAIL_GLB_MOD_ROUNDTRIP_FAILED: return "FAIL_GLB_MOD_ROUNDTRIP_FAILED";
        default:                            return "FAIL_GLB_MOD_UNKNOWN";
    }
}

inline GlbJsonValue msys_build_json_report_01_sys(
    const GlbModConfigST& cfg,
    const GlbModMetricsST& metrics,
    const GlbModReportST& report
) {
    GlbJsonValue root = GlbJsonValue::make_object();
    const GlbModDiagCode code = static_cast<GlbModDiagCode>(metrics.diag_code);
    root.set_or_replace("status", GlbJsonValue::make_string(code == PASS_GLB_MOD_SUCCESS ? "PASS" : "FAIL"));
    root.set_or_replace("exit_code", GlbJsonValue::make_uint(metrics.diag_code));
    root.set_or_replace("diag_code", GlbJsonValue::make_string(msys_diag_code_name_01_sys(code)));
    root.set_or_replace("command", GlbJsonValue::make_string(report.command_name));
    root.set_or_replace("error_message", GlbJsonValue::make_string(report.error_message));

    GlbJsonValue paths = GlbJsonValue::make_object();
    paths.set_or_replace("input_glb", GlbJsonValue::make_string(cfg.input_glb_path));
    paths.set_or_replace("bundle_dir", GlbJsonValue::make_string(cfg.bundle_dir_path));
    paths.set_or_replace("output_glb", GlbJsonValue::make_string(cfg.output_glb_path));
    root.set_or_replace("paths", std::move(paths));

    GlbJsonValue mobj = GlbJsonValue::make_object();
    mobj.set_or_replace("input_glb_bytes", GlbJsonValue::make_uint(metrics.input_glb_bytes));
    mobj.set_or_replace("output_glb_bytes", GlbJsonValue::make_uint(metrics.output_glb_bytes));
    mobj.set_or_replace("input_sha256", GlbJsonValue::make_string(report.input_sha256));
    mobj.set_or_replace("output_sha256", GlbJsonValue::make_string(report.output_sha256));
    mobj.set_or_replace("input_chunk_count", GlbJsonValue::make_uint(metrics.input_chunk_count));
    mobj.set_or_replace("output_chunk_count", GlbJsonValue::make_uint(metrics.output_chunk_count));
    mobj.set_or_replace("asset_extras_extracted", GlbJsonValue::make_bool(metrics.asset_extras_extracted != 0U));
    mobj.set_or_replace("asset_extras_applied", GlbJsonValue::make_bool(metrics.asset_extras_applied != 0U));
    mobj.set_or_replace("node_extras_extracted", GlbJsonValue::make_uint(metrics.node_extras_extracted));
    mobj.set_or_replace("node_extras_applied", GlbJsonValue::make_uint(metrics.node_extras_applied));
    mobj.set_or_replace("node_extras_missing", GlbJsonValue::make_uint(metrics.node_extras_missing));
    mobj.set_or_replace("aux_images_extracted", GlbJsonValue::make_uint(metrics.aux_images_extracted));
    mobj.set_or_replace("aux_images_injected", GlbJsonValue::make_uint(metrics.aux_images_injected));
    mobj.set_or_replace("aux_images_replaced", GlbJsonValue::make_uint(metrics.aux_images_replaced));
    mobj.set_or_replace("custom_chunks_extracted", GlbJsonValue::make_uint(metrics.custom_chunks_extracted));
    mobj.set_or_replace("custom_chunks_injected", GlbJsonValue::make_uint(metrics.custom_chunks_injected));
    mobj.set_or_replace("custom_chunks_replaced", GlbJsonValue::make_uint(metrics.custom_chunks_replaced));
    mobj.set_or_replace("items_skipped_apply_false", GlbJsonValue::make_uint(metrics.items_skipped_apply_false));
    mobj.set_or_replace("input_images_count", GlbJsonValue::make_uint(metrics.input_images_count));
    mobj.set_or_replace("output_images_count", GlbJsonValue::make_uint(metrics.output_images_count));
    mobj.set_or_replace("input_textures_count", GlbJsonValue::make_uint(metrics.input_textures_count));
    mobj.set_or_replace("output_textures_count", GlbJsonValue::make_uint(metrics.output_textures_count));
    mobj.set_or_replace("alignment_ok", GlbJsonValue::make_bool(metrics.alignment_ok != 0U));
    mobj.set_or_replace("draco_present", GlbJsonValue::make_bool(metrics.draco_present != 0U));
    mobj.set_or_replace("roundtrip_verified", GlbJsonValue::make_bool(metrics.roundtrip_verified != 0U));
    mobj.set_or_replace("geometry_diff_warning", GlbJsonValue::make_bool(metrics.geometry_diff_warning != 0U));
    mobj.set_or_replace("dry_run_executed", GlbJsonValue::make_bool(metrics.dry_run_executed != 0U));
    mobj.set_or_replace("warning_count", GlbJsonValue::make_uint(metrics.warning_count));
    mobj.set_or_replace("elapsed_ms", GlbJsonValue::make_uint(metrics.elapsed_ms));
    root.set_or_replace("metrics", std::move(mobj));

    GlbJsonValue fp = GlbJsonValue::make_object();
    fp.set_or_replace("mesh_count", GlbJsonValue::make_uint(report.mesh_fingerprint.mesh_count));
    fp.set_or_replace("primitive_count", GlbJsonValue::make_uint(report.mesh_fingerprint.primitive_count));
    fp.set_or_replace("node_count", GlbJsonValue::make_uint(report.mesh_fingerprint.node_count));
    fp.set_or_replace("total_vertex_count", GlbJsonValue::make_uint(report.mesh_fingerprint.total_vertex_count));
    fp.set_or_replace("total_index_count", GlbJsonValue::make_uint(report.mesh_fingerprint.total_index_count));
    fp.set_or_replace("has_draco_extension", GlbJsonValue::make_bool(report.mesh_fingerprint.has_draco_extension != 0U));
    fp.set_or_replace("has_texcoord_0", GlbJsonValue::make_bool(report.mesh_fingerprint.has_texcoord_0 != 0U));
    root.set_or_replace("mesh_fingerprint", std::move(fp));

    GlbJsonValue warr = GlbJsonValue::make_array();
    for (const auto& w : report.warnings) {
        warr.arr_val.push_back(GlbJsonValue::make_string(w));
    }
    root.set_or_replace("warnings", std::move(warr));

    GlbJsonValue carr = GlbJsonValue::make_array();
    for (const auto& ch : report.chunks) {
        GlbJsonValue co = GlbJsonValue::make_object();
        co.set_or_replace("chunk_index", GlbJsonValue::make_uint(ch.summary.chunk_index));
        co.set_or_replace("type_hex", GlbJsonValue::make_string(ch.type_hex));
        co.set_or_replace("type_ascii", GlbJsonValue::make_string(ch.type_ascii));
        co.set_or_replace("byte_length", GlbJsonValue::make_uint(ch.summary.byte_length));
        co.set_or_replace("aligned_4b", GlbJsonValue::make_bool(ch.summary.is_aligned_4b != 0U));
        co.set_or_replace("is_custom", GlbJsonValue::make_bool(ch.summary.is_custom_chunk != 0U));
        co.set_or_replace("sha256", GlbJsonValue::make_string(ch.sha256));
        carr.arr_val.push_back(std::move(co));
    }
    root.set_or_replace("chunks", std::move(carr));

    GlbJsonValue iarr = GlbJsonValue::make_array();
    for (const auto& im : report.images) {
        GlbJsonValue io = GlbJsonValue::make_object();
        io.set_or_replace("image_index", GlbJsonValue::make_uint(im.image_index));
        io.set_or_replace("name", GlbJsonValue::make_string(im.name));
        io.set_or_replace("mime_type", GlbJsonValue::make_string(im.mime_type));
        io.set_or_replace("buffer_view", GlbJsonValue::make_int(im.buffer_view));
        io.set_or_replace("byte_length", GlbJsonValue::make_uint(im.byte_length));
        io.set_or_replace("is_pbr_bound", GlbJsonValue::make_bool(im.is_pbr_bound));
        io.set_or_replace("is_aux_candidate", GlbJsonValue::make_bool(im.is_aux_candidate));
        io.set_or_replace("sha256", GlbJsonValue::make_string(im.sha256));
        iarr.arr_val.push_back(std::move(io));
    }
    root.set_or_replace("images", std::move(iarr));

    GlbJsonValue akarr = GlbJsonValue::make_array();
    for (const auto& k : report.asset_extras_keys) {
        akarr.arr_val.push_back(GlbJsonValue::make_string(k));
    }
    root.set_or_replace("asset_extras_keys", std::move(akarr));

    GlbJsonValue nkarr = GlbJsonValue::make_array();
    for (const auto& n : report.node_extras_names) {
        nkarr.arr_val.push_back(GlbJsonValue::make_string(n));
    }
    root.set_or_replace("node_extras_names", std::move(nkarr));

    return root;
}

inline GlbModDiagCode execute_glb_mod_runner_01_sys(
    const GlbModConfigST& cfg,
    GlbModMetricsST& out_metrics,
    GlbModReportST& out_report
) {
    const auto t0 = std::chrono::steady_clock::now();

    GlbModDiagCode rc = FAIL_GLB_MOD_INVALID_ARGS;
    switch (static_cast<GlbModCommandKind>(cfg.command_kind)) {
        case GLB_MOD_CMD_EXTRACT:
            rc = msys_extract_glb_bundle_02_fb(cfg, out_metrics, out_report);
            break;
        case GLB_MOD_CMD_INJECT:
            rc = msys_inject_glb_bundle_03_fb(cfg, out_metrics, out_report);
            break;
        case GLB_MOD_CMD_INSPECT:
            rc = msys_inspect_glb_02_fb(cfg, out_metrics, out_report);
            break;
        default:
            out_metrics = GlbModMetricsST{};
            out_report  = GlbModReportST{};
            out_report.command_name  = "unknown";
            out_report.error_message = "Invalid command kind";
            out_metrics.diag_code    = static_cast<uint8_t>(FAIL_GLB_MOD_INVALID_ARGS);
            rc = FAIL_GLB_MOD_INVALID_ARGS;
            break;
    }

    const auto t1 = std::chrono::steady_clock::now();
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
    out_metrics.elapsed_ms = (ms > 0) ? static_cast<uint32_t>(ms) : 0U;
    out_metrics.diag_code  = static_cast<uint8_t>(rc);

    if (cfg.json_report_path[0] != '\0') {
        const GlbJsonValue rep_json = msys_build_json_report_01_sys(cfg, out_metrics, out_report);
        const std::string rep_txt = msys_json_serialize_01_fb(rep_json, true);
        std::string io_err;
        if (!msys_write_text_file_01_fb(cfg.json_report_path, rep_txt, io_err)) {
            if (rc == PASS_GLB_MOD_SUCCESS) {
                rc = FAIL_GLB_MOD_IO_ERROR;
                out_metrics.diag_code = static_cast<uint8_t>(rc);
                out_report.error_message = "Failed to write JSON report: " + io_err;
            }
        }
    }

    return rc;
}

#endif // M_SYSTEM_01_SYS_GLB_MOD_RUNNER_HPP
