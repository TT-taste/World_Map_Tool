// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef E_SYSTEM_FB_03_FB_DRACO_EXPORT_HPP
#define E_SYSTEM_FB_03_FB_DRACO_EXPORT_HPP

// ============================================================================
// E_system Draco圧縮出力＆VRAMメトリクス算出機能ブロック: 03_FB_draco_export
// 仕様書: src/E_system/01_FB_docs/03_FB_draco_export.md
// 責務:
//   - 【ステップ 3】テクスチャ＆空間スケールダウンと検証撮影が完了した地形＋海面オブジェクトを
//     Draco メッシュ圧縮＋単一 WebP 埋込の GLB としてエクスポートする (ポリゴン数 100% 無改変)
//   - 出力 GLB のバイナリチャンク (KHR_draco_mesh_compression / 単一WebP / 縮小実解像度)
//     およびポリゴン非改変性を機械検証し、変換前後比較＆10,000惑星推定VRAMレポートを保存する
// ============================================================================

#include <cstdint>
#include <string>

#include "../../ST/05_PUB_lod_pipeline.hpp"

#ifndef E_SYSTEM_FB_COMMON_HELPERS_DEFINED
#define E_SYSTEM_FB_COMMON_HELPERS_DEFINED

#include <cstdio>
inline void e_sys_append_py_escaped_path(std::string& dst, const char* raw_path) {
    if (raw_path == nullptr) {
        return;
    }
    for (const char* p = raw_path; *p != '\0'; ++p) {
        const char ch = *p;
        if (ch == '\\') {
            dst.push_back('/');
        } else if (ch == '\'' || ch == '\"') {
            dst.push_back('\\');
            dst.push_back(ch);
        } else {
            dst.push_back(ch);
        }
    }
}

inline std::string e_sys_format_f64(double val) {
    char buf[64]{};
    std::snprintf(buf, sizeof(buf), "%.12g", val);
    return std::string(buf);
}

#endif // E_SYSTEM_FB_COMMON_HELPERS_DEFINED

struct DracoExportPathsST {
    const char* output_lod_glb_path     = "output/glb/planet_diorama_lod.glb";
    const char* output_metrics_txt_path = "output/glb/lod_metrics.txt";
    const char* output_scaled_webp_path = "output/img/planet_texture_lod.webp";
};

inline DracoExportPathsST make_default_draco_export_paths_e03_fb() noexcept {
    return DracoExportPathsST{};
}

inline LodPipelineDiagCode append_draco_export_script_e03_fb(
    std::string& out_py_script,
    const LodPipelineConfigST& cfg,
    const DracoExportPathsST& paths = make_default_draco_export_paths_e03_fb()
) {
    if (!is_valid_lod_pipeline_params_st05(cfg) ||
        paths.output_lod_glb_path == nullptr || paths.output_lod_glb_path[0] == '\0' ||
        (cfg.flag_export_metrics_txt != 0U &&
         (paths.output_metrics_txt_path == nullptr || paths.output_metrics_txt_path[0] == '\0'))) {
        return FAIL_LOD_INVALID_PARAMS;
    }

    out_py_script.reserve(out_py_script.size() + 6144U);
    out_py_script += R"PY(# ============================================================================
# [E_SYS][03_FB_draco_export] Draco GLB Export, Binary Audit & VRAM Metrics
# ============================================================================
import bpy
import json
import os
import struct

def _e03_parse_webp_dims(raw):
    if len(raw) < 30 or raw[0:4] != b'RIFF' or raw[8:12] != b'WEBP':
        return 0, 0
    pos = 12
    while pos + 8 <= len(raw):
        tag = raw[pos:pos + 4]
        sz = struct.unpack_from('<I', raw, pos + 4)[0]
        pay = raw[pos + 8:pos + 8 + sz]
        if tag == b'VP8X' and len(pay) >= 10:
            w = 1 + (pay[4] | (pay[5] << 8) | (pay[6] << 16))
            h = 1 + (pay[7] | (pay[8] << 8) | (pay[9] << 16))
            return w, h
        if tag == b'VP8L' and len(pay) >= 5 and pay[0] == 0x2F:
            b1, b2, b3, b4 = pay[1], pay[2], pay[3], pay[4]
            w = 1 + (((b2 & 0x3F) << 8) | b1)
            h = 1 + (((b4 & 0x0F) << 10) | (b3 << 2) | ((b2 & 0xC0) >> 6))
            return w, h
        if tag == b'VP8 ' and len(pay) >= 10:
            w = struct.unpack_from('<H', pay, 6)[0] & 0x3FFF
            h = struct.unpack_from('<H', pay, 8)[0] & 0x3FFF
            return w, h
        pos += 8 + sz + (sz & 1)
    return 0, 0

def _e03_estimate_vram_bytes(tex_w, tex_h, verts, tris, ocean_verts, ocean_tris, compressed_bc7=False):
    bpp = 1 if compressed_bc7 else 4
    # Mipmap 込み (+1/3) のテクスチャ VRAM 推定
    tex_vram = int(round(float(max(1, tex_w) * max(1, tex_h) * bpp) * (4.0 / 3.0)))
    # 頂点バッファ (Pos+Norm+UV+Color = 32B) + インデックスバッファ (2B/4B * 3)
    t_idx = 6 if verts <= 65535 else 12
    o_idx = 6 if ocean_verts <= 65535 else 12
    mesh_vram = verts * 32 + tris * t_idx + ocean_verts * 32 + ocean_tris * o_idx
    return int(tex_vram + mesh_vram)

def fb_e03_export_draco_and_report(state):
    OUT_GLB_PATH   = ")PY";
    e_sys_append_py_escaped_path(out_py_script, paths.output_lod_glb_path);
    out_py_script += "\"\n    OUT_TXT_PATH   = \"";
    e_sys_append_py_escaped_path(out_py_script, paths.output_metrics_txt_path);
    out_py_script += "\"\n    OUT_WEBP_PATH  = \"";
    e_sys_append_py_escaped_path(out_py_script, paths.output_scaled_webp_path);
    out_py_script += "\"\n    FLAG_METRICS   = ";
    out_py_script += ((cfg.flag_export_metrics_txt != 0U) ? "True" : "False");
    out_py_script += "\n    FLAG_DECIMATE  = ";
    out_py_script += ((cfg.flag_enable_decimate != 0U) ? "True" : "False");
    out_py_script += "\n    FLAG_DRACO     = ";
    out_py_script += ((cfg.flag_enable_draco != 0U) ? "True" : "False");
    out_py_script += "\n    WEBP_QUALITY   = ";
    out_py_script += std::to_string(cfg.webp_quality);
    out_py_script += "\n    DRACO_LEVEL    = ";
    out_py_script += std::to_string(cfg.draco_compression_level);
    out_py_script += "\n    DRACO_POS_BITS = ";
    out_py_script += std::to_string(cfg.draco_pos_quant_bits);
    out_py_script += "\n    DRACO_NRM_BITS = ";
    out_py_script += std::to_string(cfg.draco_normal_quant_bits);
    out_py_script += "\n    DRACO_UV_BITS  = ";
    out_py_script += std::to_string(cfg.draco_uv_quant_bits);
    out_py_script += "\n";

    out_py_script += R"PY(
    terrain_obj = state['terrain_obj']
    ocean_obj = state['ocean_obj']

    if FLAG_DECIMATE:
        if state['after_tris'] <= 0 or state['after_tris'] > state['before_tris']:
            raise RuntimeError(
                f"[E_SYS][03_FB] Decimated polygon range invalid: terrain ({state['before_verts']},{state['before_tris']}) -> ({state['after_verts']},{state['after_tris']})"
            )
        if state['before_ocean_tris'] > 0 and state['after_ocean_tris'] > state['before_ocean_tris']:
            raise RuntimeError(
                f"[E_SYS][03_FB] Ocean decimated tris exceeded input: {state['before_ocean_tris']} -> {state['after_ocean_tris']}"
            )
        if float(state.get('audit_max_locked_disp', 0.0)) > 1.0e-6:
            raise RuntimeError(
                f"[E_SYS][03_FB] Locked boundary vertex displacement detected: {state.get('audit_max_locked_disp', 0.0)}"
            )
    else:
        if state['after_verts'] != state['before_verts'] or state['after_tris'] != state['before_tris']:
            raise RuntimeError(
                f"[E_SYS][03_FB] Polygon preservation violated: terrain ({state['before_verts']},{state['before_tris']}) -> ({state['after_verts']},{state['after_tris']})"
            )
        if state['after_ocean_tris'] != state['before_ocean_tris']:
            raise RuntimeError(
                f"[E_SYS][03_FB] Ocean polygon preservation violated: {state['before_ocean_tris']} -> {state['after_ocean_tris']}"
            )
    if state.get('open_sheet_verified', 0) != 1:
        raise RuntimeError(
            f"[E_SYS][03_FB] Open-sheet verification failed before export: {state.get('open_sheet_verified', 0)}"
        )

    abs_glb = os.path.abspath(OUT_GLB_PATH)
    if os.path.dirname(abs_glb):
        os.makedirs(os.path.dirname(abs_glb), exist_ok=True)

    # C_system と同じく、単一WebP規約を維持するため一時的に Roughness リンクを退避して出力
    terrain_mat = terrain_obj.data.materials[0] if len(terrain_obj.data.materials) > 0 else None
    saved_rough_links = []
    saved_rough_val = None
    rough_in = None
    if terrain_mat is not None and terrain_mat.node_tree is not None:
        for nd in terrain_mat.node_tree.nodes:
            if nd.type == 'BSDF_PRINCIPLED' and 'Roughness' in nd.inputs:
                rough_in = nd.inputs['Roughness']
                saved_rough_val = float(rough_in.default_value)
                for lk in list(rough_in.links):
                    saved_rough_links.append((lk.from_socket, lk.to_socket))
                    terrain_mat.node_tree.links.remove(lk)
                rough_in.default_value = 0.85
                break

    try:
        bpy.ops.object.select_all(action='DESELECT')
        terrain_obj.select_set(True)
        if ocean_obj is not None:
            ocean_obj.select_set(True)
        bpy.context.view_layer.objects.active = terrain_obj

        allowed = set(bpy.ops.export_scene.gltf.get_rna_type().properties.keys())
        kw = {
            'filepath': abs_glb,
            'export_format': 'GLB',
            'use_selection': True,
            'export_materials': 'EXPORT',
            'export_normals': True,
            'export_unused_images': False,
            'export_image_format': 'WEBP',
            'export_image_quality': int(WEBP_QUALITY),
        }
        if FLAG_DRACO:
            kw['export_draco_mesh_compression_enable'] = True
            kw['export_draco_mesh_compression_level'] = int(DRACO_LEVEL)
            kw['export_draco_position_quantization'] = int(DRACO_POS_BITS)
            kw['export_draco_normal_quantization'] = int(DRACO_NRM_BITS)
            kw['export_draco_texcoord_quantization'] = int(DRACO_UV_BITS)
        bpy.ops.export_scene.gltf(**{k: v for k, v in kw.items() if k in allowed})
    finally:
        if terrain_mat is not None and terrain_mat.node_tree is not None and rough_in is not None:
            for from_sock, to_sock in saved_rough_links:
                terrain_mat.node_tree.links.new(from_sock, to_sock)
            if saved_rough_val is not None:
                rough_in.default_value = saved_rough_val

    # 出力GLBバイナリ監査 (Draco有効化・単一WebP・縮小後解像度一致)
    with open(abs_glb, 'rb') as f_glb:
        magic, _, after_glb_bytes = struct.unpack('<4sII', f_glb.read(12))
        if magic != b'glTF':
            raise RuntimeError(f"[E_SYS][03_FB] Invalid output GLB: {abs_glb}")
        jlen, jtype = struct.unpack('<I4s', f_glb.read(8))
        if jtype != b'JSON':
            raise RuntimeError(f"[E_SYS][03_FB] Missing JSON chunk: {abs_glb}")
        gltf_json = json.loads(f_glb.read(jlen))
        blen, btype = struct.unpack('<I4s', f_glb.read(8))
        bin_chunk = f_glb.read(blen) if btype == b'BIN\x00' else b''

    ext_used = gltf_json.get('extensionsUsed', [])
    has_draco_ext = ('KHR_draco_mesh_compression' in ext_used)
    has_draco_prim = any(
        'KHR_draco_mesh_compression' in prim.get('extensions', {})
        for mesh_d in gltf_json.get('meshes', [])
        for prim in mesh_d.get('primitives', [])
    )
    draco_verified = 1 if (has_draco_ext and has_draco_prim) else 0
    if FLAG_DRACO and draco_verified == 0:
        raise RuntimeError(f"[E_SYS][03_FB] Draco compression requested but absent in GLB: {abs_glb}")

    # 単層オープンシート GLB バイナリ検証 (Terrain 1プリミティブ / Ocean 水平シート限定)
    accessors = gltf_json.get('accessors', [])
    terrain_mesh_json = next(
        (m for m in gltf_json.get('meshes', []) if m.get('name') == terrain_obj.name),
        None
    )
    if terrain_mesh_json is None:
        terrain_mesh_json = next(
            (m for m in gltf_json.get('meshes', []) if 'Terrain' in m.get('name', '')),
            None
        )
    if terrain_mesh_json is None or len(terrain_mesh_json.get('primitives', [])) != 1:
        prim_cnt = len(terrain_mesh_json.get('primitives', [])) if terrain_mesh_json is not None else -1
        raise RuntimeError(
            f"[E_SYS][03_FB] Open-sheet GLB terrain primitive count must be 1, got {prim_cnt}"
        )
    if ocean_obj is not None:
        ocean_mesh_json = next(
            (m for m in gltf_json.get('meshes', []) if m.get('name') == ocean_obj.name),
            None
        )
        if ocean_mesh_json is None:
            ocean_mesh_json = next(
                (m for m in gltf_json.get('meshes', []) if 'Ocean' in m.get('name', '')),
                None
            )
        if ocean_mesh_json is None:
            raise RuntimeError(f"[E_SYS][03_FB] Ocean mesh missing in exported GLB: {ocean_obj.name}")
        for prim in ocean_mesh_json.get('primitives', []):
            pos_idx = prim.get('attributes', {}).get('POSITION')
            if pos_idx is None or pos_idx >= len(accessors):
                raise RuntimeError("[E_SYS][03_FB] Ocean primitive missing POSITION accessor")
            acc = accessors[pos_idx]
            mn = acc.get('min')
            mx = acc.get('max')
            if not mn or not mx or len(mn) < 3 or len(mx) < 3:
                raise RuntimeError("[E_SYS][03_FB] Ocean POSITION accessor missing min/max bounds")
            y_span = abs(float(mx[1]) - float(mn[1]))
            if y_span > 1.0e-4:
                raise RuntimeError(
                    f"[E_SYS][03_FB] Ocean surface is not a flat horizontal sheet (glTF Y span={y_span:.6e})"
                )

    imgs = gltf_json.get('images', [])
    single_webp_verified = 1 if (len(imgs) == 1 and imgs[0].get('mimeType') == 'image/webp') else 0
    if state['after_tex_w'] > 0 and single_webp_verified == 0:
        raise RuntimeError(f"[E_SYS][03_FB] Single-WebP contract violated: images={len(imgs)}")

    abs_webp_written = ""
    if single_webp_verified == 1:
        bv_idx = imgs[0].get('bufferView')
        bv = gltf_json['bufferViews'][bv_idx]
        off = int(bv.get('byteOffset', 0))
        ln = int(bv['byteLength'])
        webp_bytes = bin_chunk[off:off + ln]
        emb_w, emb_h = _e03_parse_webp_dims(webp_bytes)
        if emb_w != state['after_tex_w'] or emb_h != state['after_tex_h']:
            raise RuntimeError(
                f"[E_SYS][03_FB] Embedded WebP size mismatch: got {emb_w}x{emb_h}, expected {state['after_tex_w']}x{state['after_tex_h']}"
            )
        if OUT_WEBP_PATH:
            abs_webp = os.path.abspath(OUT_WEBP_PATH)
            if os.path.dirname(abs_webp):
                os.makedirs(os.path.dirname(abs_webp), exist_ok=True)
            with open(abs_webp, 'wb') as f_webp:
                f_webp.write(webp_bytes)
            abs_webp_written = abs_webp

    before_vram_rgba8 = _e03_estimate_vram_bytes(
        state['before_tex_w'], state['before_tex_h'],
        state['before_verts'], state['before_tris'],
        state['before_ocean_verts'], state['before_ocean_tris'],
        compressed_bc7=False
    )
    after_vram_rgba8 = _e03_estimate_vram_bytes(
        state['after_tex_w'], state['after_tex_h'],
        state['after_verts'], state['after_tris'],
        state['after_ocean_verts'], state['after_ocean_tris'],
        compressed_bc7=False
    )
    after_vram_bc7 = _e03_estimate_vram_bytes(
        state['after_tex_w'], state['after_tex_h'],
        state['after_verts'], state['after_tris'],
        state['after_ocean_verts'], state['after_ocean_tris'],
        compressed_bc7=True
    )

    if FLAG_METRICS and OUT_TXT_PATH:
        abs_txt = os.path.abspath(OUT_TXT_PATH)
        if os.path.dirname(abs_txt):
            os.makedirs(os.path.dirname(abs_txt), exist_ok=True)
        bb = state['before_bbox']
        ab = state['after_bbox']
        with open(abs_txt, 'w', encoding='utf-8') as f_txt:
            f_txt.write(f"input_glb={state['input_glb_path']}\n")
            f_txt.write(f"output_glb={abs_glb}\n")
            if abs_webp_written:
                f_txt.write(f"output_webp={abs_webp_written}\n")
            f_txt.write(f"polygon_reduction_enabled={1 if FLAG_DECIMATE else 0}\n")
            f_txt.write(f"applied_scale_k={state['scale_k']:.12e}\n")
            f_txt.write(f"before_bbox_x={bb[0]:.3f}\n")
            f_txt.write(f"before_bbox_y={bb[1]:.3f}\n")
            f_txt.write(f"before_bbox_z={bb[2]:.3f}\n")
            f_txt.write(f"after_bbox_x={ab[0]:.4f}\n")
            f_txt.write(f"after_bbox_y={ab[1]:.4f}\n")
            f_txt.write(f"after_bbox_z={ab[2]:.4f}\n")
            f_txt.write(f"before_tex_w={state['before_tex_w']}\n")
            f_txt.write(f"before_tex_h={state['before_tex_h']}\n")
            f_txt.write(f"after_tex_w={state['after_tex_w']}\n")
            f_txt.write(f"after_tex_h={state['after_tex_h']}\n")
            f_txt.write(f"before_verts={state['before_verts']}\n")
            f_txt.write(f"before_tris={state['before_tris']}\n")
            f_txt.write(f"after_verts={state['after_verts']}\n")
            f_txt.write(f"after_tris={state['after_tris']}\n")
            f_txt.write(f"before_ocean_tris={state['before_ocean_tris']}\n")
            f_txt.write(f"after_ocean_tris={state['after_ocean_tris']}\n")
            f_txt.write(f"before_glb_bytes={state['before_glb_bytes']}\n")
            f_txt.write(f"after_glb_bytes={after_glb_bytes}\n")
            f_txt.write(f"before_vram_est_bytes={before_vram_rgba8}\n")
            f_txt.write(f"after_vram_est_bytes={after_vram_rgba8}\n")
            f_txt.write(f"after_vram_bc7_bytes={after_vram_bc7}\n")
            f_txt.write(f"vram_10k_before_rgba8_gb={before_vram_rgba8 * 10000.0 / (1024.0 ** 3):.2f}\n")
            f_txt.write(f"vram_10k_after_rgba8_gb={after_vram_rgba8 * 10000.0 / (1024.0 ** 3):.2f}\n")
            f_txt.write(f"vram_10k_after_bc7_gb={after_vram_bc7 * 10000.0 / (1024.0 ** 3):.2f}\n")
            f_txt.write(f"draco_verified={draco_verified}\n")
            f_txt.write(f"single_webp_verified={single_webp_verified}\n")
            f_txt.write("mesh_topology_mode=open_sheet\n")
            f_txt.write(f"terrain_material_count={state['terrain_material_count']}\n")
            f_txt.write(f"audit_non_manifold_edges={state['audit_non_manifold_edges']}\n")
            f_txt.write(f"audit_boundary_edges={state['audit_boundary_edges']}\n")
            f_txt.write(f"audit_boundary_loops={state['audit_boundary_loops']}\n")
            f_txt.write(f"audit_duplicate_faces={state['audit_duplicate_faces']}\n")
            f_txt.write(f"audit_locked_verts={state.get('audit_locked_verts', 0)}\n")
            f_txt.write(f"audit_locked_edges={state.get('audit_locked_edges', 0)}\n")
            f_txt.write(f"audit_max_locked_disp={state.get('audit_max_locked_disp', 0.0):.6e}\n")
            f_txt.write(f"ocean_skirt_faces_removed={state.get('ocean_skirt_faces_removed', 0)}\n")
            f_txt.write(f"decimate_elapsed_ms={state.get('decimate_elapsed_ms', 0)}\n")
            f_txt.write(f"open_sheet_verified={state['open_sheet_verified']}\n")

    print(
        f"[E_SYS][03_FB] Scaled GLB exported: {abs_glb} ({after_glb_bytes / (1024.0 * 1024.0):.3f} MB <- {state['before_glb_bytes'] / (1024.0 * 1024.0):.3f} MB), "
        f"Tris={state['before_tris']}->{state['after_tris']}, Ocean={state['before_ocean_tris']}->{state['after_ocean_tris']}, "
        f"VRAM RGBA8: {after_vram_rgba8 / (1024.0 * 1024.0):.2f} MB (BC7: {after_vram_bc7 / (1024.0 * 1024.0):.2f} MB), "
        f"Draco={draco_verified}, SingleWebP={single_webp_verified}"
    )

fb_e03_export_draco_and_report(E_LOD_STATE)
)PY";

    return PASS_LOD_SUCCESS;
}

#endif // E_SYSTEM_FB_03_FB_DRACO_EXPORT_HPP
