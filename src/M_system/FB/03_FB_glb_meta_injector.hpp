// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef M_SYSTEM_FB_03_FB_GLB_META_INJECTOR_HPP
#define M_SYSTEM_FB_03_FB_GLB_META_INJECTOR_HPP

// ============================================================================
// M_system 機能ブロック 03: GLB 非 3D メタデータ上書き移植 (inject) ＆ 往復検証
// 仕様書: src/M_system/01_FB_docs/03_FB_glb_meta_injector.md
// 責務:
//   - bundle_dir/manifest.json の apply:true 項目のみを編集後 GLB へ冪等移植する。
//   - asset.extras / node_extras / aux_images (Chunk 1 末尾へ 4B 整列安全追記・同名上書き)
//     / Chunk 2 以降の独自チャンク (同タグ置換・重複禁止) を正確に統合する。
//   - 事前メッシュ指紋差分警告、--dry-run モード、書出後の自動読み戻し往復検証を実施する。
// ============================================================================

#include <cstdlib>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "02_FB_glb_meta_extractor.hpp"

namespace msys_inject_detail {

struct ExpectedAuxImageCheckST {
    std::string name;
    std::string sha256;
    size_t      byte_length = 0U;
};

struct ExpectedCustomChunkCheckST {
    uint32_t    chunk_type = 0U;
    std::string sha256_padded;
    size_t      padded_length = 0U;
};

struct ExpectedNodeExtraCheckST {
    size_t       node_index = 0U;
    GlbJsonValue extras;
};

inline bool get_bool_or(const GlbJsonValue& obj, const char* key, bool def_val) noexcept {
    const GlbJsonValue* v = obj.find(key);
    if (v != nullptr && v->is_bool()) {
        return v->bool_val;
    }
    return def_val;
}

inline std::string get_str_or(const GlbJsonValue& obj, const char* key, const std::string& def_val = "") {
    const GlbJsonValue* v = obj.find(key);
    if (v != nullptr && v->is_string()) {
        return v->str_val;
    }
    return def_val;
}

inline bool parse_fingerprint(const GlbJsonValue& fp_obj, GlbModMeshFingerprintST& out_fp) noexcept {
    if (!fp_obj.is_object()) return false;
    auto u64 = [&](const char* k, uint64_t& dst) {
        if (const GlbJsonValue* v = fp_obj.find(k)) {
            uint64_t tmp = 0U;
            if (v->as_uint64(tmp)) dst = tmp;
        }
    };
    auto u32 = [&](const char* k, uint32_t& dst) {
        if (const GlbJsonValue* v = fp_obj.find(k)) {
            uint64_t tmp = 0U;
            if (v->as_uint64(tmp)) dst = static_cast<uint32_t>(tmp);
        }
    };
    u64("total_vertex_count", out_fp.total_vertex_count);
    u64("total_index_count", out_fp.total_index_count);
    u32("mesh_count", out_fp.mesh_count);
    u32("primitive_count", out_fp.primitive_count);
    u32("node_count", out_fp.node_count);
    u32("texcoord_primitive_count", out_fp.texcoord_primitive_count);
    u32("draco_primitive_count", out_fp.draco_primitive_count);
    out_fp.has_draco_extension = get_bool_or(fp_obj, "has_draco_extension", false) ? 1U : 0U;
    out_fp.has_texcoord_0      = get_bool_or(fp_obj, "has_texcoord_0", false) ? 1U : 0U;
    return true;
}

inline void check_geometry_diff(
    const GlbModMeshFingerprintST& src,
    const GlbModMeshFingerprintST& tgt,
    GlbModMetricsST& out_metrics,
    GlbModReportST& out_report
) {
    bool warn = false;
    if (src.mesh_count != tgt.mesh_count) {
        out_report.warnings.push_back(
            "Mesh count changed: source=" + std::to_string(src.mesh_count) +
            " -> target=" + std::to_string(tgt.mesh_count)
        );
        warn = true;
    }
    if (src.total_vertex_count > 0ULL) {
        const uint64_t diff = (tgt.total_vertex_count >= src.total_vertex_count)
                                  ? (tgt.total_vertex_count - src.total_vertex_count)
                                  : (src.total_vertex_count - tgt.total_vertex_count);
        if (diff * 5ULL > src.total_vertex_count) {
            out_report.warnings.push_back(
                "Vertex count shifted by >20%: source=" + std::to_string(src.total_vertex_count) +
                " -> target=" + std::to_string(tgt.total_vertex_count)
            );
            warn = true;
        }
    }
    if (src.has_texcoord_0 != 0U && tgt.has_texcoord_0 == 0U) {
        out_report.warnings.push_back("Target GLB is missing TEXCOORD_0 attribute present in source GLB");
        warn = true;
    }
    if (src.has_draco_extension != tgt.has_draco_extension) {
        out_report.warnings.push_back(
            std::string("Draco compression state changed: source=") +
            (src.has_draco_extension ? "true" : "false") +
            " -> target=" + (tgt.has_draco_extension ? "true" : "false")
        );
        warn = true;
    }
    if (warn) {
        out_metrics.geometry_diff_warning = 1U;
    }
}

inline size_t ensure_bin_chunk_and_buffer(GlbContainerST& glb, GlbJsonValue& root) {
    for (size_t i = 1U; i < glb.chunks.size(); ++i) {
        if (glb.chunks[i].chunk_type == GLB_MOD_CHUNK_BIN_U32) {
            return i;
        }
    }
    GlbChunkRawST bin_ch;
    bin_ch.chunk_index = 1U;
    bin_ch.chunk_type  = GLB_MOD_CHUNK_BIN_U32;
    glb.chunks.insert(glb.chunks.begin() + 1, std::move(bin_ch));
    for (size_t i = 0U; i < glb.chunks.size(); ++i) {
        glb.chunks[i].chunk_index = static_cast<uint32_t>(i);
    }

    GlbJsonValue* bufs = root.find_mut("buffers");
    if (bufs == nullptr || !bufs->is_array()) {
        GlbJsonValue arr = GlbJsonValue::make_array();
        GlbJsonValue b0 = GlbJsonValue::make_object();
        b0.set_or_replace("byteLength", GlbJsonValue::make_uint(0U));
        arr.arr_val.push_back(std::move(b0));
        root.set_or_replace("buffers", std::move(arr));
    } else if (bufs->arr_val.empty()) {
        GlbJsonValue b0 = GlbJsonValue::make_object();
        b0.set_or_replace("byteLength", GlbJsonValue::make_uint(0U));
        bufs->arr_val.push_back(std::move(b0));
    }
    return 1U;
}

inline void ensure_extension_used(GlbJsonValue& root, const std::string& ext_name) {
    GlbJsonValue* ext_used = root.find_mut("extensionsUsed");
    if (ext_used == nullptr || !ext_used->is_array()) {
        GlbJsonValue arr = GlbJsonValue::make_array();
        arr.arr_val.push_back(GlbJsonValue::make_string(ext_name));
        root.set_or_replace("extensionsUsed", std::move(arr));
        return;
    }
    for (const auto& v : ext_used->arr_val) {
        if (v.is_string() && v.str_val == ext_name) {
            return;
        }
    }
    ext_used->arr_val.push_back(GlbJsonValue::make_string(ext_name));
}

inline bool texture_points_to_image(const GlbJsonValue& tex_obj, uint32_t img_idx) noexcept {
    if (!tex_obj.is_object()) return false;
    uint64_t uv = 0U;
    if (const GlbJsonValue* sv = tex_obj.find("source"); sv != nullptr && sv->as_uint64(uv)) {
        if (uv == static_cast<uint64_t>(img_idx)) return true;
    }
    if (const GlbJsonValue* ext = tex_obj.find("extensions"); ext != nullptr && ext->is_object()) {
        if (const GlbJsonValue* wext = ext->find("EXT_texture_webp"); wext != nullptr && wext->is_object()) {
            if (const GlbJsonValue* es = wext->find("source"); es != nullptr && es->as_uint64(uv)) {
                if (uv == static_cast<uint64_t>(img_idx)) return true;
            }
        }
    }
    return false;
}

} // namespace msys_inject_detail

inline GlbModDiagCode msys_inject_glb_bundle_03_fb(
    const GlbModConfigST& cfg,
    GlbModMetricsST& out_metrics,
    GlbModReportST& out_report
) {
    out_metrics = GlbModMetricsST{};
    out_report  = GlbModReportST{};
    out_report.command_name = "inject";

    const std::string bundle_dir_str(cfg.bundle_dir_path);
    const std::string target_glb_str(cfg.input_glb_path);
    const std::string output_glb_str(cfg.output_glb_path);

    if (target_glb_str.empty() || bundle_dir_str.empty() ||
        (cfg.dry_run == 0U && output_glb_str.empty())) {
        out_report.error_message = "Missing required input GLB, bundle directory, or output GLB path";
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_INVALID_ARGS);
        return FAIL_GLB_MOD_INVALID_ARGS;
    }

    const std::filesystem::path bundle_dir = msys_path_from_utf8_01_fb(bundle_dir_str);
    std::error_code ec;
    if (!std::filesystem::exists(bundle_dir, ec) || !std::filesystem::is_directory(bundle_dir, ec)) {
        out_report.error_message = "Bundle directory does not exist: " + bundle_dir_str;
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_BUNDLE_MISSING);
        return FAIL_GLB_MOD_BUNDLE_MISSING;
    }

    const std::string manifest_path = msys_path_to_utf8_01_fb(bundle_dir / "manifest.json");
    if (!std::filesystem::exists(msys_path_from_utf8_01_fb(manifest_path), ec)) {
        out_report.error_message = "Bundle manifest.json missing: " + manifest_path;
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_BUNDLE_MISSING);
        return FAIL_GLB_MOD_BUNDLE_MISSING;
    }

    std::string io_err;
    std::string manifest_txt;
    if (!msys_read_text_file_01_fb(manifest_path, manifest_txt, io_err)) {
        out_report.error_message = io_err;
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_BUNDLE_MISSING);
        return FAIL_GLB_MOD_BUNDLE_MISSING;
    }

    GlbJsonValue manifest;
    std::string json_err;
    if (!msys_json_parse_01_fb(manifest_txt, manifest, json_err) || !manifest.is_object()) {
        out_report.error_message = "Invalid manifest.json syntax: " + json_err;
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_JSON_SYNTAX);
        return FAIL_GLB_MOD_JSON_SYNTAX;
    }

    // ターゲット GLB 読込 & 解析
    GlbContainerST glb;
    GlbJsonValue root;
    {
        GlbModMetricsST inspect_m{};
        GlbModReportST  inspect_r{};
        const GlbModDiagCode irc = msys_extract_detail::analyze_glb_common(
            target_glb_str, glb, root, inspect_m, inspect_r
        );
        if (irc != PASS_GLB_MOD_SUCCESS) {
            out_report = std::move(inspect_r);
            out_report.command_name = "inject";
            out_metrics.diag_code = static_cast<uint8_t>(irc);
            return irc;
        }
        out_metrics = inspect_m;
        out_report.warnings         = std::move(inspect_r.warnings);
        out_report.mesh_fingerprint = inspect_r.mesh_fingerprint;
        out_report.input_sha256     = inspect_r.input_sha256;
        out_report.asset_version    = inspect_r.asset_version;
        out_report.asset_generator  = inspect_r.asset_generator;
    }

    // 元 GLB メッシュ指紋とターゲットの差分検証
    if (const GlbJsonValue* src_glb = manifest.find("source_glb"); src_glb != nullptr && src_glb->is_object()) {
        if (const GlbJsonValue* fp_v = src_glb->find("mesh_fingerprint")) {
            GlbModMeshFingerprintST src_fp{};
            if (msys_inject_detail::parse_fingerprint(*fp_v, src_fp)) {
                msys_inject_detail::check_geometry_diff(src_fp, out_report.mesh_fingerprint, out_metrics, out_report);
            }
        }
    }

    bool verify_asset_extras = false;
    GlbJsonValue expected_asset_extras;
    std::vector<msys_inject_detail::ExpectedNodeExtraCheckST> expected_node_extras;
    std::vector<msys_inject_detail::ExpectedAuxImageCheckST> expected_aux_images;
    std::vector<msys_inject_detail::ExpectedCustomChunkCheckST> expected_custom_chunks;

    // ------------------------------------------------------------------------
    // 1. asset.extras 移植
    // ------------------------------------------------------------------------
    if (const GlbJsonValue* ax = manifest.find("asset_extras"); ax != nullptr && ax->is_object()) {
        const bool present = msys_inject_detail::get_bool_or(*ax, "present", false);
        const bool apply   = msys_inject_detail::get_bool_or(*ax, "apply", true);
        if (present && !apply) {
            ++out_metrics.items_skipped_apply_false;
        } else if (present && apply) {
            const std::string rel = msys_inject_detail::get_str_or(*ax, "file", "chunk0_extras.json");
            const std::string fpath = msys_path_to_utf8_01_fb(bundle_dir / msys_path_from_utf8_01_fb(rel));
            std::string etxt;
            if (!msys_read_text_file_01_fb(fpath, etxt, io_err)) {
                out_report.error_message = "Missing chunk0_extras file: " + fpath;
                out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_BUNDLE_MISSING);
                return FAIL_GLB_MOD_BUNDLE_MISSING;
            }
            GlbJsonValue new_extras;
            if (!msys_json_parse_01_fb(etxt, new_extras, json_err)) {
                out_report.error_message = "Invalid JSON in " + rel + ": " + json_err;
                out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_JSON_SYNTAX);
                return FAIL_GLB_MOD_JSON_SYNTAX;
            }

            GlbJsonValue* asset_obj = root.find_mut("asset");
            if (asset_obj == nullptr || !asset_obj->is_object()) {
                GlbJsonValue a = GlbJsonValue::make_object();
                a.set_or_replace("version", GlbJsonValue::make_string("2.0"));
                asset_obj = &root.set_or_replace("asset", std::move(a));
            }
            const std::string mode = msys_inject_detail::get_str_or(*ax, "mode", "replace");
            const bool do_merge = (mode == "merge") || (cfg.merge_asset_extras != 0U);
            GlbJsonValue* cur_ex = asset_obj->find_mut("extras");
            if (do_merge && cur_ex != nullptr && cur_ex->is_object() && new_extras.is_object()) {
                for (const auto& kv : new_extras.obj_val) {
                    cur_ex->set_or_replace(kv.first, kv.second);
                }
                expected_asset_extras = *cur_ex;
            } else {
                expected_asset_extras = new_extras;
                asset_obj->set_or_replace("extras", std::move(new_extras));
            }
            verify_asset_extras = true;
            out_metrics.asset_extras_applied = 1U;
        }
    }

    // ------------------------------------------------------------------------
    // 2. node_extras.json 移植（ノード名一致・欠落時は警告記録のみ）
    // ------------------------------------------------------------------------
    if (const GlbJsonValue* nx = manifest.find("node_extras"); nx != nullptr && nx->is_object()) {
        const bool present = msys_inject_detail::get_bool_or(*nx, "present", false);
        const bool apply   = msys_inject_detail::get_bool_or(*nx, "apply", true);
        if (present && !apply) {
            ++out_metrics.items_skipped_apply_false;
        } else if (present && apply) {
            const std::string rel = msys_inject_detail::get_str_or(*nx, "file", "node_extras.json");
            const std::string fpath = msys_path_to_utf8_01_fb(bundle_dir / msys_path_from_utf8_01_fb(rel));
            std::string ntxt;
            if (!msys_read_text_file_01_fb(fpath, ntxt, io_err)) {
                out_report.error_message = "Missing node_extras file: " + fpath;
                out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_BUNDLE_MISSING);
                return FAIL_GLB_MOD_BUNDLE_MISSING;
            }
            GlbJsonValue nroot;
            if (!msys_json_parse_01_fb(ntxt, nroot, json_err) || !nroot.is_object()) {
                out_report.error_message = "Invalid JSON in " + rel + ": " + json_err;
                out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_JSON_SYNTAX);
                return FAIL_GLB_MOD_JSON_SYNTAX;
            }
            const GlbJsonValue* items = nroot.find("nodes");
            if (items != nullptr && items->is_array()) {
                GlbJsonValue* tgt_nodes = root.find_mut("nodes");
                for (const auto& item : items->arr_val) {
                    if (!item.is_object()) continue;
                    if (!msys_inject_detail::get_bool_or(item, "apply", true)) {
                        ++out_metrics.items_skipped_apply_false;
                        continue;
                    }
                    const std::string target_name = msys_inject_detail::get_str_or(item, "name");
                    const GlbJsonValue* item_ex = item.find("extras");
                    if (target_name.empty() || item_ex == nullptr) continue;

                    bool matched = false;
                    if (tgt_nodes != nullptr && tgt_nodes->is_array()) {
                        for (size_t ni = 0U; ni < tgt_nodes->arr_val.size(); ++ni) {
                            GlbJsonValue& tn = tgt_nodes->arr_val[ni];
                            if (!tn.is_object()) continue;
                            const GlbJsonValue* tnv = tn.find("name");
                            if (tnv != nullptr && tnv->is_string() && tnv->str_val == target_name) {
                                tn.set_or_replace("extras", *item_ex);
                                expected_node_extras.push_back({ni, *item_ex});
                                ++out_metrics.node_extras_applied;
                                matched = true;
                            }
                        }
                    }
                    if (!matched) {
                        ++out_metrics.node_extras_missing;
                        out_report.warnings.push_back(
                            "Node extras target not found in edited GLB (skipped): '" + target_name + "'"
                        );
                    }
                }
            }
        }
    }

    // ------------------------------------------------------------------------
    // 3. aux_images 安全移植（Chunk 1 末尾へ 4B 整列追記・同名上書き・完全冪等）
    // ------------------------------------------------------------------------
    if (const GlbJsonValue* aux = manifest.find("aux_images"); aux != nullptr && aux->is_array()) {
        for (const auto& entry : aux->arr_val) {
            if (!entry.is_object()) continue;
            if (!msys_inject_detail::get_bool_or(entry, "apply", true)) {
                ++out_metrics.items_skipped_apply_false;
                continue;
            }
            const std::string img_name = msys_inject_detail::get_str_or(entry, "name");
            const std::string mime     = msys_inject_detail::get_str_or(entry, "mime_type", "image/png");
            const std::string rel      = msys_inject_detail::get_str_or(entry, "file");
            if (img_name.empty() || rel.empty()) {
                out_report.error_message = "Malformed aux_images entry in manifest.json";
                out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_INJECT_ERROR);
                return FAIL_GLB_MOD_INJECT_ERROR;
            }
            const std::string fpath = msys_path_to_utf8_01_fb(bundle_dir / msys_path_from_utf8_01_fb(rel));
            std::vector<uint8_t> img_bytes;
            if (!msys_read_binary_file_01_fb(fpath, img_bytes, io_err)) {
                out_report.error_message = "Missing aux_image file: " + fpath;
                out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_BUNDLE_MISSING);
                return FAIL_GLB_MOD_BUNDLE_MISSING;
            }
            const std::string img_sha = msys_sha256_hex_01_fb(img_bytes.data(), img_bytes.size());

            const size_t bin_idx = msys_inject_detail::ensure_bin_chunk_and_buffer(glb, root);
            if (root.find("images") == nullptr || !root.find("images")->is_array()) {
                root.set_or_replace("images", GlbJsonValue::make_array());
            }
            if (root.find("bufferViews") == nullptr || !root.find("bufferViews")->is_array()) {
                root.set_or_replace("bufferViews", GlbJsonValue::make_array());
            }

            // 同名画像を検索（万一ターゲットに同名重複があれば先頭を採用し余剰画像は後段の参照修正はしない）
            int64_t existing_img_idx = -1;
            {
                const GlbJsonValue* imgs = root.find("images");
                for (size_t i = 0U; i < imgs->arr_val.size(); ++i) {
                    const GlbJsonValue& im = imgs->arr_val[i];
                    if (im.is_object()) {
                        const GlbJsonValue* nv = im.find("name");
                        if (nv != nullptr && nv->is_string() && nv->str_val == img_name) {
                            existing_img_idx = static_cast<int64_t>(i);
                            break;
                        }
                    }
                }
            }

            uint32_t target_img_idx = 0U;
            bool need_append_bv = true;

            if (existing_img_idx >= 0) {
                target_img_idx = static_cast<uint32_t>(existing_img_idx);
                std::vector<uint8_t> cur_bytes;
                int32_t cur_bv = -1;
                std::string dummy_warn;
                if (msys_extract_detail::extract_image_bytes(
                        root, &glb.chunks[bin_idx], target_img_idx, cur_bytes, cur_bv, dummy_warn) &&
                    cur_bytes == img_bytes) {
                    // 完全一致: Chunk 1 や bufferViews を増やさず冪等に再利用
                    need_append_bv = false;
                }
            }

            if (need_append_bv) {
                auto& bin_payload = glb.chunks[bin_idx].payload;
                while ((bin_payload.size() & 3U) != 0U) {
                    bin_payload.push_back(0x00U);
                }
                const uint64_t new_off = bin_payload.size();
                bin_payload.insert(bin_payload.end(), img_bytes.begin(), img_bytes.end());
                while ((bin_payload.size() & 3U) != 0U) {
                    bin_payload.push_back(0x00U);
                }

                GlbJsonValue new_bv = GlbJsonValue::make_object();
                new_bv.set_or_replace("buffer", GlbJsonValue::make_uint(0U));
                new_bv.set_or_replace("byteOffset", GlbJsonValue::make_uint(new_off));
                new_bv.set_or_replace("byteLength", GlbJsonValue::make_uint(img_bytes.size()));

                GlbJsonValue* bvs = root.find_mut("bufferViews");
                const uint64_t new_bv_idx = bvs->arr_val.size();
                bvs->arr_val.push_back(std::move(new_bv));

                GlbJsonValue new_im = GlbJsonValue::make_object();
                new_im.set_or_replace("bufferView", GlbJsonValue::make_uint(new_bv_idx));
                new_im.set_or_replace("mimeType", GlbJsonValue::make_string(mime));
                new_im.set_or_replace("name", GlbJsonValue::make_string(img_name));
                if (const GlbJsonValue* iex = entry.find("image_extras")) {
                    new_im.set_or_replace("extras", *iex);
                }

                GlbJsonValue* imgs = root.find_mut("images");
                if (existing_img_idx >= 0) {
                    imgs->arr_val[static_cast<size_t>(existing_img_idx)] = std::move(new_im);
                    ++out_metrics.aux_images_replaced;
                } else {
                    target_img_idx = static_cast<uint32_t>(imgs->arr_val.size());
                    imgs->arr_val.push_back(std::move(new_im));
                    ++out_metrics.aux_images_injected;
                }
            } else {
                // 画像バイト列は一致しても name/mimeType/extras を同期
                GlbJsonValue* imgs = root.find_mut("images");
                GlbJsonValue& im = imgs->arr_val[target_img_idx];
                im.set_or_replace("mimeType", GlbJsonValue::make_string(mime));
                if (const GlbJsonValue* iex = entry.find("image_extras")) {
                    im.set_or_replace("extras", *iex);
                }
                ++out_metrics.aux_images_replaced;
            }

            // buffers[0].byteLength を更新
            if (GlbJsonValue* bufs = root.find_mut("buffers"); bufs != nullptr && bufs->is_array() && !bufs->arr_val.empty()) {
                bufs->arr_val[0].set_or_replace("byteLength", GlbJsonValue::make_uint(glb.chunks[bin_idx].payload.size()));
            }

            // 付帯 textures エントリの冪等登録・上書き
            if (msys_inject_detail::get_bool_or(entry, "has_texture_entry", false)) {
                if (root.find("textures") == nullptr || !root.find("textures")->is_array()) {
                    root.set_or_replace("textures", GlbJsonValue::make_array());
                }
                GlbJsonValue* texs = root.find_mut("textures");
                const std::string tex_name = msys_inject_detail::get_str_or(entry, "texture_name");
                const bool uses_webp = msys_inject_detail::get_bool_or(entry, "uses_ext_webp", false);

                int64_t found_tex = -1;
                for (size_t ti = 0U; ti < texs->arr_val.size(); ++ti) {
                    const auto& t = texs->arr_val[ti];
                    if (msys_inject_detail::texture_points_to_image(t, target_img_idx)) {
                        found_tex = static_cast<int64_t>(ti);
                        break;
                    }
                    if (!tex_name.empty()) {
                        if (const GlbJsonValue* nv = t.find("name"); nv != nullptr && nv->is_string() && nv->str_val == tex_name) {
                            found_tex = static_cast<int64_t>(ti);
                            break;
                        }
                    }
                }

                GlbJsonValue new_tex = GlbJsonValue::make_object();
                if (!tex_name.empty()) {
                    new_tex.set_or_replace("name", GlbJsonValue::make_string(tex_name));
                }
                if (const GlbJsonValue* sv = entry.find("sampler_index")) {
                    uint64_t su = 0U;
                    const GlbJsonValue* samplers = root.find("samplers");
                    if (sv->as_uint64(su) && samplers != nullptr && samplers->is_array() &&
                        static_cast<size_t>(su) < samplers->arr_val.size()) {
                        new_tex.set_or_replace("sampler", GlbJsonValue::make_uint(su));
                    }
                }
                if (uses_webp) {
                    GlbJsonValue wobj = GlbJsonValue::make_object();
                    wobj.set_or_replace("source", GlbJsonValue::make_uint(target_img_idx));
                    GlbJsonValue ext_obj = GlbJsonValue::make_object();
                    ext_obj.set_or_replace("EXT_texture_webp", std::move(wobj));
                    new_tex.set_or_replace("extensions", std::move(ext_obj));
                    msys_inject_detail::ensure_extension_used(root, "EXT_texture_webp");
                } else {
                    new_tex.set_or_replace("source", GlbJsonValue::make_uint(target_img_idx));
                }
                if (const GlbJsonValue* tex_ex = entry.find("texture_extras")) {
                    new_tex.set_or_replace("extras", *tex_ex);
                }

                if (found_tex >= 0) {
                    texs->arr_val[static_cast<size_t>(found_tex)] = std::move(new_tex);
                } else {
                    texs->arr_val.push_back(std::move(new_tex));
                }
            }

            expected_aux_images.push_back({img_name, img_sha, img_bytes.size()});
        }
    }

    // ------------------------------------------------------------------------
    // 4. Chunk 2 以降の独自バイナリチャンク移植（同タグ置換・重複禁止）
    // ------------------------------------------------------------------------
    if (const GlbJsonValue* cchunks = manifest.find("custom_chunks"); cchunks != nullptr && cchunks->is_array()) {
        for (const auto& cent : cchunks->arr_val) {
            if (!cent.is_object()) continue;
            if (!msys_inject_detail::get_bool_or(cent, "apply", true)) {
                ++out_metrics.items_skipped_apply_false;
                continue;
            }
            uint64_t type_u64 = 0U;
            const GlbJsonValue* tv = cent.find("chunk_type_u32");
            if (tv == nullptr || !tv->as_uint64(type_u64)) {
                const std::string hex_s = msys_inject_detail::get_str_or(cent, "chunk_type_hex");
                if (hex_s.empty()) {
                    out_report.error_message = "Custom chunk entry missing chunk_type_u32";
                    out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_INJECT_ERROR);
                    return FAIL_GLB_MOD_INJECT_ERROR;
                }
                type_u64 = std::strtoull(hex_s.c_str(), nullptr, 16);
            }
            const uint32_t ctype = static_cast<uint32_t>(type_u64);
            if (ctype == GLB_MOD_CHUNK_JSON_U32 || ctype == GLB_MOD_CHUNK_BIN_U32) {
                out_report.error_message = "Invalid custom chunk type (reserved JSON/BIN)";
                out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_INJECT_ERROR);
                return FAIL_GLB_MOD_INJECT_ERROR;
            }
            const std::string rel = msys_inject_detail::get_str_or(cent, "file");
            const std::string fpath = msys_path_to_utf8_01_fb(bundle_dir / msys_path_from_utf8_01_fb(rel));
            std::vector<uint8_t> cbytes;
            if (!msys_read_binary_file_01_fb(fpath, cbytes, io_err)) {
                out_report.error_message = "Missing custom chunk file: " + fpath;
                out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_BUNDLE_MISSING);
                return FAIL_GLB_MOD_BUNDLE_MISSING;
            }
            while ((cbytes.size() & 3U) != 0U) {
                cbytes.push_back(0x00U);
            }
            const std::string csha = msys_sha256_hex_01_fb(cbytes.data(), cbytes.size());

            // 既存の同タグチャンクを検索して先頭を置換、2件目以降の重複は除去
            bool replaced = false;
            for (size_t i = 2U; i < glb.chunks.size(); ) {
                if (glb.chunks[i].chunk_type == ctype) {
                    if (!replaced) {
                        glb.chunks[i].payload = cbytes;
                        replaced = true;
                        ++out_metrics.custom_chunks_replaced;
                        ++i;
                    } else {
                        glb.chunks.erase(glb.chunks.begin() + static_cast<std::ptrdiff_t>(i));
                    }
                } else {
                    ++i;
                }
            }
            if (!replaced) {
                GlbChunkRawST new_ch;
                new_ch.chunk_index = static_cast<uint32_t>(glb.chunks.size());
                new_ch.chunk_type  = ctype;
                new_ch.payload     = cbytes;
                glb.chunks.push_back(std::move(new_ch));
                ++out_metrics.custom_chunks_injected;
            }

            expected_custom_chunks.push_back({ctype, csha, cbytes.size()});
        }
    }

    // ------------------------------------------------------------------------
    // 5. Chunk 0 JSON 再シリアライズ（0x20 パディング準備）
    // ------------------------------------------------------------------------
    {
        const std::string json_compact = msys_json_serialize_01_fb(root, false);
        glb.chunks[0].payload.assign(json_compact.begin(), json_compact.end());
        while ((glb.chunks[0].payload.size() & 3U) != 0U) {
            glb.chunks[0].payload.push_back(0x20U);
        }
    }

    // 想定出力サイズ・集計値を算出
    size_t est_bytes = 12U;
    for (const auto& ch : glb.chunks) {
        est_bytes += 8U + ((ch.payload.size() + 3U) & ~size_t{3});
    }
    out_metrics.output_glb_bytes     = est_bytes;
    out_metrics.output_chunk_count   = static_cast<uint32_t>(glb.chunks.size());
    out_metrics.output_images_count  = (root.find("images") != nullptr && root.find("images")->is_array())
                                           ? static_cast<uint32_t>(root.find("images")->arr_val.size())
                                           : 0U;
    out_metrics.output_textures_count = (root.find("textures") != nullptr && root.find("textures")->is_array())
                                            ? static_cast<uint32_t>(root.find("textures")->arr_val.size())
                                            : 0U;

    if (cfg.dry_run != 0U) {
        out_metrics.dry_run_executed = 1U;
        out_metrics.warning_count    = static_cast<uint32_t>(out_report.warnings.size());
        out_metrics.diag_code        = static_cast<uint8_t>(PASS_GLB_MOD_SUCCESS);
        return PASS_GLB_MOD_SUCCESS;
    }

    // ------------------------------------------------------------------------
    // 6. ディスク書出 ＆ 自動読み戻し往復検証
    // ------------------------------------------------------------------------
    std::vector<uint8_t> written_bytes;
    const GlbModDiagCode wrc = msys_write_glb_01_fb(output_glb_str, glb, written_bytes, io_err);
    if (wrc != PASS_GLB_MOD_SUCCESS) {
        out_report.error_message = io_err;
        out_metrics.diag_code = static_cast<uint8_t>(wrc);
        return wrc;
    }

    out_metrics.output_glb_bytes   = written_bytes.size();
    out_metrics.output_glb_fnv1a64 = msys_fnv1a64_01_fb(written_bytes.data(), written_bytes.size());
    out_report.output_sha256       = msys_sha256_hex_01_fb(written_bytes.data(), written_bytes.size());

    if (cfg.verify_roundtrip != 0U) {
        GlbContainerST rt_glb;
        GlbJsonValue rt_root;
        std::string rt_err;
        if (msys_read_glb_01_fb(output_glb_str, rt_glb, rt_err) != PASS_GLB_MOD_SUCCESS ||
            msys_parse_chunk0_json_01_fb(rt_glb, rt_root, rt_err) != PASS_GLB_MOD_SUCCESS) {
            out_report.error_message = "Roundtrip verification failed on read-back: " + rt_err;
            out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_ROUNDTRIP_FAILED);
            return FAIL_GLB_MOD_ROUNDTRIP_FAILED;
        }
        if (!rt_glb.alignment_ok) {
            out_report.error_message = "Roundtrip verification failed: chunk alignment error";
            out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_ROUNDTRIP_FAILED);
            return FAIL_GLB_MOD_ROUNDTRIP_FAILED;
        }

        // 往復検証: asset.extras
        if (verify_asset_extras) {
            const GlbJsonValue* rt_asset = rt_root.find("asset");
            const GlbJsonValue* rt_ex = (rt_asset != nullptr) ? rt_asset->find("extras") : nullptr;
            if (rt_ex == nullptr || !rt_ex->equals(expected_asset_extras)) {
                out_report.error_message = "Roundtrip verification failed: asset.extras mismatch";
                out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_ROUNDTRIP_FAILED);
                return FAIL_GLB_MOD_ROUNDTRIP_FAILED;
            }
        }

        // 往復検証: node_extras
        if (!expected_node_extras.empty()) {
            const GlbJsonValue* rt_nodes = rt_root.find("nodes");
            if (rt_nodes == nullptr || !rt_nodes->is_array()) {
                out_report.error_message = "Roundtrip verification failed: missing nodes array";
                out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_ROUNDTRIP_FAILED);
                return FAIL_GLB_MOD_ROUNDTRIP_FAILED;
            }
            for (const auto& exp_n : expected_node_extras) {
                if (exp_n.node_index >= rt_nodes->arr_val.size()) {
                    out_report.error_message = "Roundtrip verification failed: node index out of range";
                    out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_ROUNDTRIP_FAILED);
                    return FAIL_GLB_MOD_ROUNDTRIP_FAILED;
                }
                const GlbJsonValue* rex = rt_nodes->arr_val[exp_n.node_index].find("extras");
                if (rex == nullptr || !rex->equals(exp_n.extras)) {
                    out_report.error_message = "Roundtrip verification failed: node extras mismatch";
                    out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_ROUNDTRIP_FAILED);
                    return FAIL_GLB_MOD_ROUNDTRIP_FAILED;
                }
            }
        }

        // 往復検証: buffers[0] & aux_images
        const GlbChunkRawST* rt_bin = msys_extract_detail::find_bin_chunk(rt_glb);
        if (rt_bin != nullptr) {
            const GlbJsonValue* rt_bufs = rt_root.find("buffers");
            uint64_t blen = 0U;
            if (rt_bufs == nullptr || !rt_bufs->is_array() || rt_bufs->arr_val.empty() ||
                rt_bufs->arr_val[0].find("byteLength") == nullptr ||
                !rt_bufs->arr_val[0].find("byteLength")->as_uint64(blen) ||
                blen != rt_bin->payload.size()) {
                out_report.error_message = "Roundtrip verification failed: buffers[0].byteLength mismatch with Chunk 1";
                out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_ROUNDTRIP_FAILED);
                return FAIL_GLB_MOD_ROUNDTRIP_FAILED;
            }
        }

        if (!expected_aux_images.empty()) {
            const GlbJsonValue* rt_imgs = rt_root.find("images");
            if (rt_imgs == nullptr || !rt_imgs->is_array()) {
                out_report.error_message = "Roundtrip verification failed: images array missing";
                out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_ROUNDTRIP_FAILED);
                return FAIL_GLB_MOD_ROUNDTRIP_FAILED;
            }
            for (const auto& exp_im : expected_aux_images) {
                uint32_t hit_cnt = 0U;
                size_t hit_idx = 0U;
                for (size_t i = 0U; i < rt_imgs->arr_val.size(); ++i) {
                    const GlbJsonValue* nv = rt_imgs->arr_val[i].find("name");
                    if (nv != nullptr && nv->is_string() && nv->str_val == exp_im.name) {
                        ++hit_cnt;
                        hit_idx = i;
                    }
                }
                if (hit_cnt != 1U) {
                    out_report.error_message =
                        "Roundtrip verification failed: expected 1 image named '" + exp_im.name +
                        "', found " + std::to_string(hit_cnt);
                    out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_ROUNDTRIP_FAILED);
                    return FAIL_GLB_MOD_ROUNDTRIP_FAILED;
                }
                std::vector<uint8_t> rt_img_bytes;
                int32_t dummy_bv = -1;
                std::string warn_s;
                if (!msys_extract_detail::extract_image_bytes(
                        rt_root, rt_bin, hit_idx, rt_img_bytes, dummy_bv, warn_s)) {
                    out_report.error_message = "Roundtrip verification failed reading image bytes: " + warn_s;
                    out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_ROUNDTRIP_FAILED);
                    return FAIL_GLB_MOD_ROUNDTRIP_FAILED;
                }
                const std::string rt_sha = msys_sha256_hex_01_fb(rt_img_bytes.data(), rt_img_bytes.size());
                if (rt_img_bytes.size() != exp_im.byte_length || rt_sha != exp_im.sha256) {
                    out_report.error_message =
                        "Roundtrip verification failed: aux_image SHA-256 mismatch for '" + exp_im.name + "'";
                    out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_ROUNDTRIP_FAILED);
                    return FAIL_GLB_MOD_ROUNDTRIP_FAILED;
                }
            }
        }

        // 往復検証: custom_chunks
        for (const auto& exp_ch : expected_custom_chunks) {
            uint32_t hit_cnt = 0U;
            size_t hit_idx = 0U;
            for (size_t i = 2U; i < rt_glb.chunks.size(); ++i) {
                if (rt_glb.chunks[i].chunk_type == exp_ch.chunk_type) {
                    ++hit_cnt;
                    hit_idx = i;
                }
            }
            if (hit_cnt != 1U) {
                out_report.error_message =
                    "Roundtrip verification failed: expected 1 custom chunk " +
                    msys_hex_u32_01_fb(exp_ch.chunk_type) + ", found " + std::to_string(hit_cnt);
                out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_ROUNDTRIP_FAILED);
                return FAIL_GLB_MOD_ROUNDTRIP_FAILED;
            }
            const auto& pl = rt_glb.chunks[hit_idx].payload;
            const std::string rsha = msys_sha256_hex_01_fb(pl.data(), pl.size());
            if (pl.size() != exp_ch.padded_length || rsha != exp_ch.sha256_padded) {
                out_report.error_message =
                    "Roundtrip verification failed: custom chunk SHA-256 mismatch for " +
                    msys_hex_u32_01_fb(exp_ch.chunk_type);
                out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_ROUNDTRIP_FAILED);
                return FAIL_GLB_MOD_ROUNDTRIP_FAILED;
            }
        }

        out_metrics.roundtrip_verified = 1U;
    }

    // レポート用チャンク一覧も最終状態に同期
    out_report.chunks.clear();
    for (const auto& ch : glb.chunks) {
        GlbChunkReportEntryST cre;
        cre.summary.fnv1a64_hash    = msys_fnv1a64_01_fb(ch.payload.data(), ch.payload.size());
        cre.summary.chunk_index     = ch.chunk_index;
        cre.summary.chunk_type      = ch.chunk_type;
        cre.summary.byte_length     = static_cast<uint32_t>(ch.payload.size());
        cre.summary.is_aligned_4b   = ((ch.payload.size() & 3U) == 0U) ? 1U : 0U;
        cre.summary.is_custom_chunk = (ch.chunk_index >= 2U) ? 1U : 0U;
        cre.type_hex                = msys_hex_u32_01_fb(ch.chunk_type);
        cre.type_ascii              = msys_chunk_tag_display_01_fb(ch.chunk_type);
        cre.sha256                  = msys_sha256_hex_01_fb(ch.payload.data(), ch.payload.size());
        out_report.chunks.push_back(std::move(cre));
    }

    out_metrics.warning_count = static_cast<uint32_t>(out_report.warnings.size());
    out_metrics.diag_code     = static_cast<uint8_t>(PASS_GLB_MOD_SUCCESS);
    return PASS_GLB_MOD_SUCCESS;
}

#endif // M_SYSTEM_FB_03_FB_GLB_META_INJECTOR_HPP
