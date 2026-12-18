// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef M_SYSTEM_FB_02_FB_GLB_META_EXTRACTOR_HPP
#define M_SYSTEM_FB_02_FB_GLB_META_EXTRACTOR_HPP

// ============================================================================
// M_system 機能ブロック 02: GLB 診断 (inspect) および非 3D メタデータ抽出 (extract)
// 仕様書: src/M_system/01_FB_docs/02_FB_glb_meta_extractor.md
// 責務:
//   - inspect: GLB のヘッダ・全チャンク・asset.extras・nodes.extras・images/textures・
//     Draco 有無・4B 整列整合性・メッシュ指紋を解析して GlbModReportST へ出力する。
//   - extract: asset.extras (chunk0_extras.json)、ノード extras (node_extras.json)、
//     PBR 非紐付きまたは Tex_State_ID_Map 等の補助画像 (aux_images/*)、
//     Chunk 2 以降の独自バイナリチャンク (chunks/*) および manifest.json を抽出する。
// ============================================================================

#include <cstdio>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "01_FB_glb_container_io.hpp"

namespace msys_extract_detail {

inline std::string sanitize_filename(const std::string& raw, const std::string& fallback) {
    std::string out;
    out.reserve(raw.size());
    for (unsigned char c : raw) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.') {
            out.push_back(static_cast<char>(c));
        } else if (c >= 0x80U) {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('_');
        }
    }
    while (!out.empty() && (out.back() == '.' || out.back() == ' ')) {
        out.pop_back();
    }
    if (out.empty()) {
        return fallback;
    }
    return out;
}

inline std::string ext_from_mime(const std::string& mime) {
    if (mime == "image/png") return ".png";
    if (mime == "image/webp") return ".webp";
    if (mime == "image/jpeg" || mime == "image/jpg") return ".jpg";
    if (mime == "image/ktx2") return ".ktx2";
    return ".bin";
}

inline bool is_aux_image_candidate(
    uint32_t image_idx,
    const std::string& image_name,
    const std::set<uint32_t>& pbr_bound
) noexcept {
    if (msys_gltf_detail::contains_ci(image_name, "Tex_State_ID_Map") ||
        msys_gltf_detail::contains_ci(image_name, "State_ID_Map")) {
        return true;
    }
    return pbr_bound.find(image_idx) == pbr_bound.end();
}

inline const GlbChunkRawST* find_bin_chunk(const GlbContainerST& glb) noexcept {
    for (size_t i = 1U; i < glb.chunks.size(); ++i) {
        if (glb.chunks[i].chunk_type == GLB_MOD_CHUNK_BIN_U32) {
            return &glb.chunks[i];
        }
    }
    return nullptr;
}

inline bool extract_image_bytes(
    const GlbJsonValue& root,
    const GlbChunkRawST* bin_chunk,
    size_t img_idx,
    std::vector<uint8_t>& out_bytes,
    int32_t& out_bv_idx,
    std::string& out_warn
) {
    out_bytes.clear();
    out_bv_idx = -1;
    out_warn.clear();

    const GlbJsonValue* images = root.find("images");
    if (images == nullptr || !images->is_array() || img_idx >= images->arr_val.size()) {
        return false;
    }
    const GlbJsonValue& img_obj = images->arr_val[img_idx];
    const GlbJsonValue* bv_v = img_obj.find("bufferView");
    uint64_t bv_u = 0U;
    if (bv_v == nullptr || !bv_v->as_uint64(bv_u)) {
        const GlbJsonValue* uri_v = img_obj.find("uri");
        if (uri_v != nullptr && uri_v->is_string()) {
            out_warn = "Image #" + std::to_string(img_idx) + " uses external URI instead of bufferView: " + uri_v->str_val;
        }
        return false;
    }
    out_bv_idx = static_cast<int32_t>(bv_u);
    const GlbJsonValue* bvs = root.find("bufferViews");
    if (bvs == nullptr || !bvs->is_array() || static_cast<size_t>(bv_u) >= bvs->arr_val.size()) {
        out_warn = "Image #" + std::to_string(img_idx) + " references invalid bufferView index " + std::to_string(bv_u);
        return false;
    }
    if (bin_chunk == nullptr) {
        out_warn = "Image #" + std::to_string(img_idx) + " references bufferView but GLB has no BIN chunk";
        return false;
    }
    const GlbJsonValue& bv_obj = bvs->arr_val[static_cast<size_t>(bv_u)];
    uint64_t byte_off = 0U;
    uint64_t byte_len = 0U;
    if (const GlbJsonValue* ov = bv_obj.find("byteOffset")) {
        if (!ov->as_uint64(byte_off)) {
            out_warn = "Invalid byteOffset on bufferView " + std::to_string(bv_u);
            return false;
        }
    }
    const GlbJsonValue* lv = bv_obj.find("byteLength");
    if (lv == nullptr || !lv->as_uint64(byte_len)) {
        out_warn = "Missing byteLength on bufferView " + std::to_string(bv_u);
        return false;
    }
    if (byte_off > bin_chunk->payload.size() || byte_len > bin_chunk->payload.size() - byte_off) {
        out_warn = "bufferView " + std::to_string(bv_u) + " exceeds Chunk 1 BIN bounds";
        return false;
    }
    out_bytes.assign(
        bin_chunk->payload.begin() + static_cast<std::ptrdiff_t>(byte_off),
        bin_chunk->payload.begin() + static_cast<std::ptrdiff_t>(byte_off + byte_len)
    );
    return true;
}

inline void find_texture_for_image(
    const GlbJsonValue& root,
    uint32_t img_idx,
    bool& out_found,
    std::string& out_tex_name,
    bool& out_uses_ext_webp,
    bool& out_has_sampler,
    uint32_t& out_sampler_idx,
    GlbJsonValue& out_tex_extras
) {
    out_found = false;
    out_tex_name.clear();
    out_uses_ext_webp = false;
    out_has_sampler = false;
    out_sampler_idx = 0U;
    out_tex_extras = GlbJsonValue::make_null();

    const GlbJsonValue* texs = root.find("textures");
    if (texs == nullptr || !texs->is_array()) return;

    for (size_t i = 0U; i < texs->arr_val.size(); ++i) {
        const GlbJsonValue& t = texs->arr_val[i];
        if (!t.is_object()) continue;
        bool matched = false;
        uint64_t uv = 0U;
        if (const GlbJsonValue* sv = t.find("source")) {
            if (sv->as_uint64(uv) && uv == static_cast<uint64_t>(img_idx)) {
                matched = true;
            }
        }
        if (const GlbJsonValue* ext = t.find("extensions")) {
            if (const GlbJsonValue* webp_ext = ext->find("EXT_texture_webp")) {
                if (const GlbJsonValue* es = webp_ext->find("source")) {
                    if (es->as_uint64(uv) && uv == static_cast<uint64_t>(img_idx)) {
                        matched = true;
                        out_uses_ext_webp = true;
                    }
                }
            }
        }
        if (matched) {
            out_found = true;
            if (const GlbJsonValue* nv = t.find("name"); nv != nullptr && nv->is_string()) {
                out_tex_name = nv->str_val;
            }
            if (const GlbJsonValue* smv = t.find("sampler")) {
                uint64_t suv = 0U;
                if (smv->as_uint64(suv)) {
                    out_has_sampler = true;
                    out_sampler_idx = static_cast<uint32_t>(suv);
                }
            }
            if (const GlbJsonValue* exv = t.find("extras")) {
                out_tex_extras = *exv;
            }
            return;
        }
    }
}

inline GlbModDiagCode analyze_glb_common(
    const std::string& input_glb_path,
    GlbContainerST& out_glb,
    GlbJsonValue& out_root,
    GlbModMetricsST& out_metrics,
    GlbModReportST& out_report
) {
    out_metrics = GlbModMetricsST{};
    out_report  = GlbModReportST{};

    std::string err;
    GlbModDiagCode rc = msys_read_glb_01_fb(input_glb_path, out_glb, err);
    if (rc != PASS_GLB_MOD_SUCCESS) {
        out_report.error_message = err;
        out_metrics.diag_code = static_cast<uint8_t>(rc);
        return rc;
    }

    rc = msys_parse_chunk0_json_01_fb(out_glb, out_root, err);
    if (rc != PASS_GLB_MOD_SUCCESS) {
        out_report.error_message = err;
        out_metrics.diag_code = static_cast<uint8_t>(rc);
        return rc;
    }

    out_metrics.input_glb_bytes   = out_glb.total_file_bytes;
    out_metrics.input_glb_fnv1a64 = out_glb.file_fnv1a64;
    out_metrics.input_chunk_count = static_cast<uint32_t>(out_glb.chunks.size());
    out_metrics.alignment_ok      = out_glb.alignment_ok ? 1U : 0U;
    out_report.input_sha256       = out_glb.file_sha256;

    for (const auto& ch : out_glb.chunks) {
        GlbChunkReportEntryST cre;
        cre.summary.fnv1a64_hash    = msys_fnv1a64_01_fb(ch.payload.data(), ch.payload.size());
        cre.summary.byte_offset     = ch.file_offset;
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

    if (const GlbJsonValue* asset = out_root.find("asset"); asset != nullptr && asset->is_object()) {
        if (const GlbJsonValue* ver = asset->find("version"); ver != nullptr && ver->is_string()) {
            out_report.asset_version = ver->str_val;
        }
        if (const GlbJsonValue* gen = asset->find("generator"); gen != nullptr && gen->is_string()) {
            out_report.asset_generator = gen->str_val;
        }
        if (const GlbJsonValue* ex = asset->find("extras")) {
            out_metrics.asset_extras_extracted = 1U;
            if (ex->is_object()) {
                for (const auto& kv : ex->obj_val) {
                    out_report.asset_extras_keys.push_back(kv.first);
                }
            }
        }
    }

    if (const GlbJsonValue* nodes = out_root.find("nodes"); nodes != nullptr && nodes->is_array()) {
        for (size_t i = 0U; i < nodes->arr_val.size(); ++i) {
            const auto& n = nodes->arr_val[i];
            if (!n.is_object()) continue;
            if (n.find("extras") != nullptr) {
                ++out_metrics.node_extras_extracted;
                if (const GlbJsonValue* nv = n.find("name"); nv != nullptr && nv->is_string() && !nv->str_val.empty()) {
                    out_report.node_extras_names.push_back(nv->str_val);
                } else {
                    out_report.node_extras_names.push_back("node_" + std::to_string(i));
                }
            }
        }
    }

    if (const GlbJsonValue* ext_used = out_root.find("extensionsUsed"); ext_used != nullptr && ext_used->is_array()) {
        for (const auto& e : ext_used->arr_val) {
            if (e.is_string()) {
                out_report.extensions_used.push_back(e.str_val);
            }
        }
    }

    out_report.mesh_fingerprint = msys_extract_mesh_fingerprint_01_fb(out_root);
    out_metrics.draco_present   = out_report.mesh_fingerprint.has_draco_extension;

    const std::set<uint32_t> pbr_bound = msys_collect_pbr_bound_images_01_fb(out_root);
    const GlbChunkRawST* bin_chunk = find_bin_chunk(out_glb);

    if (const GlbJsonValue* texs = out_root.find("textures"); texs != nullptr && texs->is_array()) {
        out_metrics.input_textures_count = static_cast<uint32_t>(texs->arr_val.size());
    }

    if (const GlbJsonValue* imgs = out_root.find("images"); imgs != nullptr && imgs->is_array()) {
        out_metrics.input_images_count = static_cast<uint32_t>(imgs->arr_val.size());
        for (size_t i = 0U; i < imgs->arr_val.size(); ++i) {
            const auto& im = imgs->arr_val[i];
            if (!im.is_object()) continue;
            GlbImageReportEntryST ire;
            ire.image_index = static_cast<uint32_t>(i);
            if (const GlbJsonValue* nv = im.find("name"); nv != nullptr && nv->is_string()) {
                ire.name = nv->str_val;
            }
            if (const GlbJsonValue* mv = im.find("mimeType"); mv != nullptr && mv->is_string()) {
                ire.mime_type = mv->str_val;
            }
            ire.is_pbr_bound     = (pbr_bound.find(static_cast<uint32_t>(i)) != pbr_bound.end());
            ire.is_aux_candidate = is_aux_image_candidate(static_cast<uint32_t>(i), ire.name, pbr_bound);

            std::vector<uint8_t> img_bytes;
            std::string img_warn;
            if (extract_image_bytes(out_glb.chunks.empty() ? GlbJsonValue{} : out_root, bin_chunk, i, img_bytes, ire.buffer_view, img_warn)) {
                ire.byte_length = static_cast<uint32_t>(img_bytes.size());
                ire.sha256      = msys_sha256_hex_01_fb(img_bytes.data(), img_bytes.size());
            } else if (!img_warn.empty()) {
                out_report.warnings.push_back(img_warn);
            }
            out_report.images.push_back(std::move(ire));
        }
    }

    out_metrics.warning_count = static_cast<uint32_t>(out_report.warnings.size());
    out_metrics.diag_code     = static_cast<uint8_t>(PASS_GLB_MOD_SUCCESS);
    return PASS_GLB_MOD_SUCCESS;
}

} // namespace msys_extract_detail

inline GlbModDiagCode msys_inspect_glb_02_fb(
    const GlbModConfigST& cfg,
    GlbModMetricsST& out_metrics,
    GlbModReportST& out_report
) {
    GlbContainerST glb;
    GlbJsonValue root;
    const GlbModDiagCode rc = msys_extract_detail::analyze_glb_common(
        cfg.input_glb_path, glb, root, out_metrics, out_report
    );
    out_report.command_name = "inspect";
    return rc;
}

inline GlbModDiagCode msys_extract_glb_bundle_02_fb(
    const GlbModConfigST& cfg,
    GlbModMetricsST& out_metrics,
    GlbModReportST& out_report
) {
    GlbContainerST glb;
    GlbJsonValue root;
    const GlbModDiagCode rc = msys_extract_detail::analyze_glb_common(
        cfg.input_glb_path, glb, root, out_metrics, out_report
    );
    out_report.command_name = "extract";
    if (rc != PASS_GLB_MOD_SUCCESS) {
        return rc;
    }

    const std::string bundle_dir_str(cfg.bundle_dir_path);
    if (bundle_dir_str.empty()) {
        out_report.error_message = "Missing --out <bundle_dir>";
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_INVALID_ARGS);
        return FAIL_GLB_MOD_INVALID_ARGS;
    }

    const std::filesystem::path bundle_dir = msys_path_from_utf8_01_fb(bundle_dir_str);
    std::error_code ec;
    std::filesystem::create_directories(bundle_dir, ec);
    if (ec) {
        out_report.error_message = "Failed to create bundle directory: " + bundle_dir_str;
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_IO_ERROR);
        return FAIL_GLB_MOD_IO_ERROR;
    }

    // 1. manifest.json 骨格構築
    GlbJsonValue manifest = GlbJsonValue::make_object();
    manifest.set_or_replace("manifest_version", GlbJsonValue::make_uint(GLB_MOD_MANIFEST_VERSION_U32));

    GlbJsonValue src_meta = GlbJsonValue::make_object();
    const std::filesystem::path in_p = msys_path_from_utf8_01_fb(cfg.input_glb_path);
    src_meta.set_or_replace("file_name", GlbJsonValue::make_string(msys_path_to_utf8_01_fb(in_p.filename())));
    src_meta.set_or_replace("byte_length", GlbJsonValue::make_uint(glb.total_file_bytes));
    src_meta.set_or_replace("fnv1a64_hex", GlbJsonValue::make_string(msys_hex_u64_01_fb(glb.file_fnv1a64)));
    src_meta.set_or_replace("sha256", GlbJsonValue::make_string(glb.file_sha256));

    GlbJsonValue fp_obj = GlbJsonValue::make_object();
    const auto& fp = out_report.mesh_fingerprint;
    fp_obj.set_or_replace("mesh_count", GlbJsonValue::make_uint(fp.mesh_count));
    fp_obj.set_or_replace("primitive_count", GlbJsonValue::make_uint(fp.primitive_count));
    fp_obj.set_or_replace("node_count", GlbJsonValue::make_uint(fp.node_count));
    fp_obj.set_or_replace("total_vertex_count", GlbJsonValue::make_uint(fp.total_vertex_count));
    fp_obj.set_or_replace("total_index_count", GlbJsonValue::make_uint(fp.total_index_count));
    fp_obj.set_or_replace("texcoord_primitive_count", GlbJsonValue::make_uint(fp.texcoord_primitive_count));
    fp_obj.set_or_replace("draco_primitive_count", GlbJsonValue::make_uint(fp.draco_primitive_count));
    fp_obj.set_or_replace("has_draco_extension", GlbJsonValue::make_bool(fp.has_draco_extension != 0U));
    fp_obj.set_or_replace("has_texcoord_0", GlbJsonValue::make_bool(fp.has_texcoord_0 != 0U));
    src_meta.set_or_replace("mesh_fingerprint", std::move(fp_obj));
    manifest.set_or_replace("source_glb", std::move(src_meta));

    // 2. Chunk 0 asset.extras -> chunk0_extras.json
    GlbJsonValue asset_ex_meta = GlbJsonValue::make_object();
    const GlbJsonValue* asset_obj = root.find("asset");
    const GlbJsonValue* asset_extras = (asset_obj != nullptr) ? asset_obj->find("extras") : nullptr;
    if (asset_extras != nullptr) {
        const std::string extras_txt = msys_json_serialize_01_fb(*asset_extras, true);
        const std::string out_path = msys_path_to_utf8_01_fb(bundle_dir / "chunk0_extras.json");
        std::string io_err;
        if (!msys_write_text_file_01_fb(out_path, extras_txt, io_err)) {
            out_report.error_message = io_err;
            out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_IO_ERROR);
            return FAIL_GLB_MOD_IO_ERROR;
        }
        const uint8_t* ptr = reinterpret_cast<const uint8_t*>(extras_txt.data());
        asset_ex_meta.set_or_replace("present", GlbJsonValue::make_bool(true));
        asset_ex_meta.set_or_replace("apply", GlbJsonValue::make_bool(true));
        asset_ex_meta.set_or_replace("mode", GlbJsonValue::make_string("replace"));
        asset_ex_meta.set_or_replace("file", GlbJsonValue::make_string("chunk0_extras.json"));
        asset_ex_meta.set_or_replace("byte_length", GlbJsonValue::make_uint(extras_txt.size()));
        asset_ex_meta.set_or_replace("sha256", GlbJsonValue::make_string(msys_sha256_hex_01_fb(ptr, extras_txt.size())));
    } else {
        asset_ex_meta.set_or_replace("present", GlbJsonValue::make_bool(false));
        asset_ex_meta.set_or_replace("apply", GlbJsonValue::make_bool(false));
    }
    manifest.set_or_replace("asset_extras", std::move(asset_ex_meta));

    // 3. nodes[*].extras -> node_extras.json (存在する場合のみ)
    GlbJsonValue node_ex_meta = GlbJsonValue::make_object();
    GlbJsonValue node_ex_root = GlbJsonValue::make_object();
    GlbJsonValue node_ex_arr  = GlbJsonValue::make_array();
    if (const GlbJsonValue* nodes = root.find("nodes"); nodes != nullptr && nodes->is_array()) {
        for (size_t i = 0U; i < nodes->arr_val.size(); ++i) {
            const auto& n = nodes->arr_val[i];
            if (!n.is_object()) continue;
            const GlbJsonValue* nex = n.find("extras");
            if (nex == nullptr) continue;

            std::string nname;
            if (const GlbJsonValue* nv = n.find("name"); nv != nullptr && nv->is_string() && !nv->str_val.empty()) {
                nname = nv->str_val;
            } else {
                nname = "node_" + std::to_string(i);
                out_report.warnings.push_back(
                    "Node #" + std::to_string(i) + " has extras without a name; recorded as '" + nname + "'"
                );
            }
            GlbJsonValue item = GlbJsonValue::make_object();
            item.set_or_replace("name", GlbJsonValue::make_string(nname));
            item.set_or_replace("source_index", GlbJsonValue::make_uint(i));
            item.set_or_replace("extras", *nex);
            node_ex_arr.arr_val.push_back(std::move(item));
        }
    }
    if (!node_ex_arr.arr_val.empty()) {
        const size_t ncnt = node_ex_arr.arr_val.size();
        node_ex_root.set_or_replace("nodes", std::move(node_ex_arr));
        const std::string ntxt = msys_json_serialize_01_fb(node_ex_root, true);
        const std::string out_path = msys_path_to_utf8_01_fb(bundle_dir / "node_extras.json");
        std::string io_err;
        if (!msys_write_text_file_01_fb(out_path, ntxt, io_err)) {
            out_report.error_message = io_err;
            out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_IO_ERROR);
            return FAIL_GLB_MOD_IO_ERROR;
        }
        const uint8_t* ptr = reinterpret_cast<const uint8_t*>(ntxt.data());
        node_ex_meta.set_or_replace("present", GlbJsonValue::make_bool(true));
        node_ex_meta.set_or_replace("apply", GlbJsonValue::make_bool(true));
        node_ex_meta.set_or_replace("count", GlbJsonValue::make_uint(ncnt));
        node_ex_meta.set_or_replace("file", GlbJsonValue::make_string("node_extras.json"));
        node_ex_meta.set_or_replace("byte_length", GlbJsonValue::make_uint(ntxt.size()));
        node_ex_meta.set_or_replace("sha256", GlbJsonValue::make_string(msys_sha256_hex_01_fb(ptr, ntxt.size())));
    } else {
        node_ex_meta.set_or_replace("present", GlbJsonValue::make_bool(false));
        node_ex_meta.set_or_replace("apply", GlbJsonValue::make_bool(false));
        node_ex_meta.set_or_replace("count", GlbJsonValue::make_uint(0U));
    }
    manifest.set_or_replace("node_extras", std::move(node_ex_meta));

    // 4. aux_images/*.png (PBR 非紐付きまたは Tex_State_ID_Map 等を無加工抽出)
    GlbJsonValue aux_arr = GlbJsonValue::make_array();
    const GlbChunkRawST* bin_chunk = msys_extract_detail::find_bin_chunk(glb);
    const std::set<uint32_t> pbr_bound = msys_collect_pbr_bound_images_01_fb(root);
    std::set<std::string> used_aux_filenames;

    if (const GlbJsonValue* imgs = root.find("images"); imgs != nullptr && imgs->is_array()) {
        for (size_t i = 0U; i < imgs->arr_val.size(); ++i) {
            const auto& im = imgs->arr_val[i];
            if (!im.is_object()) continue;
            std::string im_name;
            if (const GlbJsonValue* nv = im.find("name"); nv != nullptr && nv->is_string()) {
                im_name = nv->str_val;
            }
            if (!msys_extract_detail::is_aux_image_candidate(static_cast<uint32_t>(i), im_name, pbr_bound)) {
                continue;
            }

            std::string mime = "image/png";
            if (const GlbJsonValue* mv = im.find("mimeType"); mv != nullptr && mv->is_string() && !mv->str_val.empty()) {
                mime = mv->str_val;
            }
            std::vector<uint8_t> img_bytes;
            int32_t bv_idx = -1;
            std::string warn_msg;
            if (!msys_extract_detail::extract_image_bytes(root, bin_chunk, i, img_bytes, bv_idx, warn_msg)) {
                if (!warn_msg.empty()) out_report.warnings.push_back(warn_msg);
                continue;
            }

            const std::string fallback_stem = "aux_image_" + std::to_string(i);
            std::string stem = msys_extract_detail::sanitize_filename(im_name, fallback_stem);
            const std::string ext = msys_extract_detail::ext_from_mime(mime);
            // 既に同拡張子が付いていれば二重付与しない
            if (stem.size() >= ext.size() &&
                stem.compare(stem.size() - ext.size(), ext.size(), ext) == 0) {
                stem.resize(stem.size() - ext.size());
            }
            std::string file_rel = "aux_images/" + stem + ext;
            if (used_aux_filenames.find(file_rel) != used_aux_filenames.end()) {
                file_rel = "aux_images/" + stem + "_" + std::to_string(i) + ext;
            }
            used_aux_filenames.insert(file_rel);

            const std::string full_out = msys_path_to_utf8_01_fb(bundle_dir / msys_path_from_utf8_01_fb(file_rel));
            std::string io_err;
            if (!msys_write_binary_file_01_fb(full_out, img_bytes.data(), img_bytes.size(), io_err)) {
                out_report.error_message = io_err;
                out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_IO_ERROR);
                return FAIL_GLB_MOD_IO_ERROR;
            }

            bool has_tex = false, uses_webp = false, has_sampler = false;
            uint32_t sampler_idx = 0U;
            std::string tex_name;
            GlbJsonValue tex_extras;
            msys_extract_detail::find_texture_for_image(
                root, static_cast<uint32_t>(i),
                has_tex, tex_name, uses_webp, has_sampler, sampler_idx, tex_extras
            );

            GlbJsonValue entry = GlbJsonValue::make_object();
            entry.set_or_replace("apply", GlbJsonValue::make_bool(true));
            entry.set_or_replace("source_image_index", GlbJsonValue::make_uint(i));
            entry.set_or_replace("name", GlbJsonValue::make_string(im_name.empty() ? fallback_stem : im_name));
            entry.set_or_replace("mime_type", GlbJsonValue::make_string(mime));
            entry.set_or_replace("file", GlbJsonValue::make_string(file_rel));
            entry.set_or_replace("byte_length", GlbJsonValue::make_uint(img_bytes.size()));
            entry.set_or_replace("fnv1a64_hex", GlbJsonValue::make_string(msys_hex_u64_01_fb(msys_fnv1a64_01_fb(img_bytes.data(), img_bytes.size()))));
            entry.set_or_replace("sha256", GlbJsonValue::make_string(msys_sha256_hex_01_fb(img_bytes.data(), img_bytes.size())));
            if (const GlbJsonValue* iex = im.find("extras")) {
                entry.set_or_replace("image_extras", *iex);
            }
            entry.set_or_replace("has_texture_entry", GlbJsonValue::make_bool(has_tex));
            if (has_tex) {
                if (!tex_name.empty()) {
                    entry.set_or_replace("texture_name", GlbJsonValue::make_string(tex_name));
                }
                entry.set_or_replace("uses_ext_webp", GlbJsonValue::make_bool(uses_webp));
                if (has_sampler) {
                    entry.set_or_replace("sampler_index", GlbJsonValue::make_uint(sampler_idx));
                }
                if (!tex_extras.is_null()) {
                    entry.set_or_replace("texture_extras", std::move(tex_extras));
                }
            }
            aux_arr.arr_val.push_back(std::move(entry));
            ++out_metrics.aux_images_extracted;
        }
    }
    manifest.set_or_replace("aux_images", std::move(aux_arr));

    // 5. Chunk 2 以降の独自バイナリチャンク -> chunks/chunk_<NN>_<TAG>.bin
    GlbJsonValue chunks_arr = GlbJsonValue::make_array();
    for (size_t i = 2U; i < glb.chunks.size(); ++i) {
        const auto& ch = glb.chunks[i];
        char idx_buf[16]{};
        std::snprintf(idx_buf, sizeof(idx_buf), "%02u", static_cast<unsigned int>(ch.chunk_index));
        const std::string tag_safe = msys_chunk_tag_safe_01_fb(ch.chunk_type);
        const std::string file_rel = std::string("chunks/chunk_") + idx_buf + "_" + tag_safe + ".bin";
        const std::string full_out = msys_path_to_utf8_01_fb(bundle_dir / msys_path_from_utf8_01_fb(file_rel));
        std::string io_err;
        if (!msys_write_binary_file_01_fb(full_out, ch.payload.data(), ch.payload.size(), io_err)) {
            out_report.error_message = io_err;
            out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_IO_ERROR);
            return FAIL_GLB_MOD_IO_ERROR;
        }

        GlbJsonValue cent = GlbJsonValue::make_object();
        cent.set_or_replace("apply", GlbJsonValue::make_bool(true));
        cent.set_or_replace("chunk_index", GlbJsonValue::make_uint(ch.chunk_index));
        cent.set_or_replace("chunk_type_u32", GlbJsonValue::make_uint(ch.chunk_type));
        cent.set_or_replace("chunk_type_hex", GlbJsonValue::make_string(msys_hex_u32_01_fb(ch.chunk_type)));
        cent.set_or_replace("chunk_type_ascii", GlbJsonValue::make_string(msys_chunk_tag_display_01_fb(ch.chunk_type)));
        cent.set_or_replace("file", GlbJsonValue::make_string(file_rel));
        cent.set_or_replace("byte_length", GlbJsonValue::make_uint(ch.payload.size()));
        cent.set_or_replace("fnv1a64_hex", GlbJsonValue::make_string(msys_hex_u64_01_fb(msys_fnv1a64_01_fb(ch.payload.data(), ch.payload.size()))));
        cent.set_or_replace("sha256", GlbJsonValue::make_string(msys_sha256_hex_01_fb(ch.payload.data(), ch.payload.size())));
        chunks_arr.arr_val.push_back(std::move(cent));
        ++out_metrics.custom_chunks_extracted;
    }
    manifest.set_or_replace("custom_chunks", std::move(chunks_arr));

    // 6. manifest.json 書出
    const std::string manifest_txt = msys_json_serialize_01_fb(manifest, true);
    const std::string manifest_out = msys_path_to_utf8_01_fb(bundle_dir / "manifest.json");
    std::string io_err;
    if (!msys_write_text_file_01_fb(manifest_out, manifest_txt, io_err)) {
        out_report.error_message = io_err;
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_IO_ERROR);
        return FAIL_GLB_MOD_IO_ERROR;
    }

    out_metrics.warning_count = static_cast<uint32_t>(out_report.warnings.size());
    out_metrics.diag_code     = static_cast<uint8_t>(PASS_GLB_MOD_SUCCESS);
    return PASS_GLB_MOD_SUCCESS;
}

#endif // M_SYSTEM_FB_02_FB_GLB_META_EXTRACTOR_HPP
