// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef E_SYSTEM_FB_01_FB_SPATIAL_TEX_SCALEDOWN_HPP
#define E_SYSTEM_FB_01_FB_SPATIAL_TEX_SCALEDOWN_HPP

// ============================================================================
// E_system テクスチャ＆空間スケールダウン機能ブロック: 01_FB_spatial_tex_scaledown
// 仕様書: src/E_system/01_FB_docs/01_FB_spatial_tex_scaledown.md
// 責務:
//   - 実寸大システム (C_system) 出力 GLB を無破壊でインポートし、変換前メトリクスを取得
//   - 【ステップ 1A】埋め込みテクスチャを指定上限解像度 (例: 2048px / 1024px / 512px) へ縮小
//     (16K 超巨星テクスチャでも OOM を起こさず Blender C 側でリサイズ後に新規 Image へ置換)
//   - 【ステップ 1B】累乗則目標幅 L_out(s) = U0 * s^alpha および実測入力幅 before_bbox_x から
//     実効倍率 k_eff = L_out(s) / before_bbox_x を算出し、全16天体で大小逆転なく
//     地形・海面の X/Y/Z 頂点座標を等方スケーリングする (ポリゴン削減は一切行わない)
// ============================================================================

#include <cstdio>
#include <string>

#include "../../ST/05_PUB_lod_pipeline.hpp"

#ifndef E_SYSTEM_FB_COMMON_HELPERS_DEFINED
#define E_SYSTEM_FB_COMMON_HELPERS_DEFINED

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

struct SpatialTexScaledownPathsST {
    const char* input_glb_path = "output/glb/planet_diorama.glb";
};

struct DecimateBaselineST {
    uint64_t orig_glb_bytes            = 0ULL;
    uint32_t orig_verts                = 0U;
    uint32_t orig_tris                 = 0U;
    uint32_t orig_ocean_verts          = 0U;
    uint32_t orig_ocean_tris           = 0U;
    uint32_t audit_locked_verts        = 0U;
    uint32_t audit_locked_edges        = 0U;
    uint32_t ocean_skirt_faces_removed = 0U;
    uint32_t decimate_elapsed_ms       = 0U;
    double   audit_max_locked_disp     = 0.0;
    uint8_t  has_baseline              = 0U;
};

inline SpatialTexScaledownPathsST make_default_spatial_tex_scaledown_paths_e01_fb() noexcept {
    return SpatialTexScaledownPathsST{};
}

inline LodPipelineDiagCode append_spatial_tex_scaledown_script_e01_fb(
    std::string& out_py_script,
    const LodPipelineConfigST& cfg,
    const SpatialTexScaledownPathsST& paths = make_default_spatial_tex_scaledown_paths_e01_fb(),
    const DecimateBaselineST& baseline = DecimateBaselineST{}
) {
    if (!is_valid_lod_pipeline_params_st05(cfg) ||
        paths.input_glb_path == nullptr || paths.input_glb_path[0] == '\0') {
        return FAIL_LOD_INVALID_PARAMS;
    }

    const double target_width_u   = compute_lod_target_width_u_st05(cfg);
    const double scale_k_fallback = compute_lod_scale_factor_st05(cfg);
    if (!(target_width_u > 0.0) || !std::isfinite(target_width_u) ||
        !(scale_k_fallback > 0.0) || !std::isfinite(scale_k_fallback)) {
        return FAIL_LOD_INVALID_PARAMS;
    }

    out_py_script.reserve(out_py_script.size() + 8192U);
    out_py_script += R"PY(# ============================================================================
# [E_SYS][01_FB_spatial_tex_scaledown] Real-Scale GLB Import, Texture & Nonlinear Scale-Down
# ============================================================================
import bpy
import bmesh
import math
import os
import struct
import numpy as np
from mathutils import Vector

def _e01_tri_count(mesh_data):
    return int(sum(max(1, len(p.vertices) - 2) for p in mesh_data.polygons))

def _e01_world_bbox_dims(obj):
    corners = [obj.matrix_world @ Vector(c) for c in obj.bound_box]
    dx = max(v.x for v in corners) - min(v.x for v in corners)
    dy = max(v.y for v in corners) - min(v.y for v in corners)
    dz = max(v.z for v in corners) - min(v.z for v in corners)
    return float(dx), float(dy), float(dz)

def _e01_apply_clean_world_transform(obj):
    if obj is None or obj.type != 'MESH':
        return
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    if obj.parent is not None:
        bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM')
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

def _e01_collect_material_images(mesh_obj):
    found = []
    seen = set()
    if mesh_obj is None or mesh_obj.data is None:
        return found
    for mat in mesh_obj.data.materials:
        if mat is None or mat.node_tree is None:
            continue
        for nd in mat.node_tree.nodes:
            if nd.type == 'TEX_IMAGE' and nd.image is not None:
                im = nd.image
                if im.name not in seen:
                    seen.add(im.name)
                found.append((nd, im))
    return found

def _e01_downscale_image_inplace_nodes(node_pairs, max_dim_px):
    before_w = 0
    before_h = 0
    after_w = 0
    after_h = 0
    remapped = {}
    old_to_remove = []

    for nd, img in node_pairs:
        if img.name in remapped:
            new_img, ow, oh, nw, nh = remapped[img.name]
            nd.image = new_img
            if before_w == 0:
                before_w, before_h, after_w, after_h = ow, oh, nw, nh
            continue

        ow = int(img.size[0])
        oh = int(img.size[1])
        if ow <= 0 or oh <= 0:
            img.reload()
            ow = int(img.size[0])
            oh = int(img.size[1])
        if before_w == 0:
            before_w, before_h = ow, oh

        cur_max = max(ow, oh)
        if cur_max > max_dim_px and cur_max > 0:
            ratio = float(max_dim_px) / float(cur_max)
            nw = max(16, int(round(ow * ratio / 2.0)) * 2)
            nh = max(16, int(round(oh * ratio / 2.0)) * 2)
            nw = min(nw, max_dim_px)
            nh = min(nh, max_dim_px)

            # C側で直接リサイズし、巨大16Kテクスチャの全ピクセルPython展開を回避する
            img.scale(nw, nh)
            px_cnt = nw * nh * 4
            buf = np.empty(px_cnt, dtype=np.float32)
            img.pixels.foreach_get(buf)

            new_img = bpy.data.images.new(name=f"{img.name}_lod_{nw}x{nh}", width=nw, height=nh, alpha=True)
            new_img.alpha_mode = 'CHANNEL_PACKED'
            try:
                new_img.colorspace_settings.name = img.colorspace_settings.name
            except Exception:
                pass
            new_img.pixels.foreach_set(buf)
            new_img.update()
            new_img.pack()

            nd.image = new_img
            remapped[img.name] = (new_img, ow, oh, nw, nh)
            old_to_remove.append(img)
            if after_w == 0:
                after_w, after_h = nw, nh
        else:
            nw, nh = ow, oh
            remapped[img.name] = (img, ow, oh, nw, nh)
            if after_w == 0:
                after_w, after_h = nw, nh

    for old_im in old_to_remove:
        if old_im.users == 0:
            bpy.data.images.remove(old_im)

    return before_w, before_h, after_w, after_h

def fb_e01_import_and_scaledown():
    INPUT_GLB_PATH   = ")PY";
    e_sys_append_py_escaped_path(out_py_script, paths.input_glb_path);
    out_py_script += "\"\n    MAX_TEX_DIM_PX   = ";
    out_py_script += std::to_string(cfg.max_tex_dim_px);
    out_py_script += "\n    PLANET_SCALE     = ";
    out_py_script += e_sys_format_f64(static_cast<double>(cfg.planet_scale));
    out_py_script += "\n    TARGET_WIDTH_U   = ";
    out_py_script += e_sys_format_f64(target_width_u);
    out_py_script += "\n    SCALE_K_FALLBACK = ";
    out_py_script += e_sys_format_f64(scale_k_fallback);
    out_py_script += "\n    CURVE_ALPHA      = ";
    out_py_script += e_sys_format_f64(static_cast<double>(cfg.curve_alpha));
    out_py_script += "\n    FLAG_DECIMATE    = ";
    out_py_script += ((cfg.flag_enable_decimate != 0U) ? "True" : "False");
    out_py_script += "\n    FLAG_STRIP_SKIRT = ";
    out_py_script += ((cfg.flag_strip_ocean_skirt != 0U) ? "True" : "False");
    out_py_script += "\n    HAS_BASELINE     = ";
    out_py_script += ((baseline.has_baseline != 0U) ? "True" : "False");
    out_py_script += "\n    BASE_GLB_BYTES   = ";
    out_py_script += std::to_string(baseline.orig_glb_bytes);
    out_py_script += "\n    BASE_VERTS       = ";
    out_py_script += std::to_string(baseline.orig_verts);
    out_py_script += "\n    BASE_TRIS        = ";
    out_py_script += std::to_string(baseline.orig_tris);
    out_py_script += "\n    BASE_OCEAN_VERTS = ";
    out_py_script += std::to_string(baseline.orig_ocean_verts);
    out_py_script += "\n    BASE_OCEAN_TRIS  = ";
    out_py_script += std::to_string(baseline.orig_ocean_tris);
    out_py_script += "\n    AUDIT_LOCK_VERTS = ";
    out_py_script += std::to_string(baseline.audit_locked_verts);
    out_py_script += "\n    AUDIT_LOCK_EDGES = ";
    out_py_script += std::to_string(baseline.audit_locked_edges);
    out_py_script += "\n    AUDIT_SKIRT_REM  = ";
    out_py_script += std::to_string(baseline.ocean_skirt_faces_removed);
    out_py_script += "\n    DEC_ELAPSED_MS   = ";
    out_py_script += std::to_string(baseline.decimate_elapsed_ms);
    out_py_script += "\n    AUDIT_MAX_DISP   = ";
    out_py_script += e_sys_format_f64(baseline.audit_max_locked_disp);
    out_py_script += "\n";

    out_py_script += R"PY(
    abs_in = os.path.abspath(INPUT_GLB_PATH)
    if not os.path.isfile(abs_in):
        raise FileNotFoundError(f"[E_SYS][01_FB] Missing input real-scale GLB: {abs_in}")

    before_glb_bytes = BASE_GLB_BYTES if (HAS_BASELINE and BASE_GLB_BYTES > 0) else os.path.getsize(abs_in)
    bpy.ops.wm.read_factory_settings(use_empty=True)

    import_kwargs = {
        'filepath': abs_in,
        'import_pack_images': True,
        'import_webp_texture': True,
    }
    allowed_in = set(bpy.ops.import_scene.gltf.get_rna_type().properties.keys())
    bpy.ops.import_scene.gltf(**{k: v for k, v in import_kwargs.items() if k in allowed_in})

    mesh_objs = [o for o in bpy.data.objects if o.type == 'MESH']
    if not mesh_objs:
        raise RuntimeError(f"[E_SYS][01_FB] No MESH objects found in GLB: {abs_in}")

    terrain_obj = bpy.data.objects.get('Planet_Terrain_Diorama')
    if terrain_obj is None or terrain_obj.type != 'MESH':
        terrain_obj = max(mesh_objs, key=lambda o: len(o.data.polygons))
    ocean_obj = bpy.data.objects.get('Planet_Ocean_Surface')
    if ocean_obj is not None and (ocean_obj.type != 'MESH' or ocean_obj == terrain_obj):
        ocean_obj = None

    _e01_apply_clean_world_transform(terrain_obj)
    if ocean_obj is not None:
        _e01_apply_clean_world_transform(ocean_obj)

    before_bbox = _e01_world_bbox_dims(terrain_obj)
    cur_verts = int(len(terrain_obj.data.vertices))
    cur_tris = _e01_tri_count(terrain_obj.data)
    cur_ocean_verts = int(len(ocean_obj.data.vertices)) if ocean_obj is not None else 0
    cur_ocean_tris = _e01_tri_count(ocean_obj.data) if ocean_obj is not None else 0

    before_verts = int(BASE_VERTS) if (HAS_BASELINE and BASE_VERTS > 0) else cur_verts
    before_tris = int(BASE_TRIS) if (HAS_BASELINE and BASE_TRIS > 0) else cur_tris
    before_ocean_verts = int(BASE_OCEAN_VERTS) if (HAS_BASELINE and BASE_OCEAN_VERTS > 0) else cur_ocean_verts
    before_ocean_tris = int(BASE_OCEAN_TRIS) if (HAS_BASELINE and BASE_OCEAN_TRIS > 0) else cur_ocean_tris
    after_verts = cur_verts
    after_tris = cur_tris
    after_ocean_verts = cur_ocean_verts
    after_ocean_tris = cur_ocean_tris

    # 実測入力幅 before_bbox[0] を直接 L_out(s) = U0 * s^alpha へ正規化し大小逆転を防ぐ
    scale_k = (TARGET_WIDTH_U / before_bbox[0]) if before_bbox[0] > 0.0 else SCALE_K_FALLBACK

    # ステップ1A: 埋め込みテクスチャを規定上限へスケールダウン
    node_imgs = _e01_collect_material_images(terrain_obj)
    before_tex_w, before_tex_h, after_tex_w, after_tex_h = _e01_downscale_image_inplace_nodes(
        node_imgs, MAX_TEX_DIM_PX
    )

    # ステップ1B: 非線形スケール倍率 k_eff による等方空間縮小 (X, Y, Z / ポリゴン完全無改変)
    for target_obj in (terrain_obj, ocean_obj):
        if target_obj is None:
            continue
        mesh = target_obj.data
        vcnt = len(mesh.vertices)
        if vcnt > 0:
            co = np.empty(vcnt * 3, dtype=np.float64)
            mesh.vertices.foreach_get('co', co)
            co *= scale_k
            mesh.vertices.foreach_set('co', co)
            mesh.update()
        target_obj.location = (0.0, 0.0, 0.0)
        target_obj.rotation_euler = (0.0, 0.0, 0.0)
        target_obj.scale = (1.0, 1.0, 1.0)

    bpy.context.view_layer.update()
    after_bbox = _e01_world_bbox_dims(terrain_obj)

    ocean_z_scaled = None
    if ocean_obj is not None and len(ocean_obj.data.vertices) > 0:
        oco = np.empty(len(ocean_obj.data.vertices) * 3, dtype=np.float64)
        ocean_obj.data.vertices.foreach_get('co', oco)
        oz = oco[2::3]
        ocean_z_scaled = float(np.max(oz))

    # 単層オープンシート健全性監査 (読み取り専用BMesh、to_mesh不使用)
    bm_audit = bmesh.new()
    try:
        bm_audit.from_mesh(terrain_obj.data)
        bm_audit.verts.ensure_lookup_table()
        bm_audit.edges.ensure_lookup_table()
        bm_audit.faces.ensure_lookup_table()
        audit_non_manifold_edges = sum(
            1 for e in bm_audit.edges if len(e.link_faces) > 2 or len(e.link_faces) == 0
        )
        b_edges = [e for e in bm_audit.edges if len(e.link_faces) == 1]
        audit_boundary_edges = len(b_edges)
        b_adj = {}
        for e in b_edges:
            v0, v1 = e.verts[0], e.verts[1]
            b_adj.setdefault(v0, []).append(v1)
            b_adj.setdefault(v1, []).append(v0)
        boundary_pinch_verts = sum(1 for nbrs in b_adj.values() if len(nbrs) != 2)
        visited_b = set()
        audit_boundary_loops = 0
        for sv in b_adj.keys():
            if sv in visited_b:
                continue
            audit_boundary_loops += 1
            st = [sv]
            visited_b.add(sv)
            while st:
                cv = st.pop()
                for nv in b_adj.get(cv, ()):
                    if nv not in visited_b:
                        visited_b.add(nv)
                        st.append(nv)
        face_sigs = {frozenset(v.index for v in f.verts) for f in bm_audit.faces}
        audit_duplicate_faces = len(bm_audit.faces) - len(face_sigs)
        bad_mat_polys = sum(1 for f in bm_audit.faces if f.material_index != 0)
    finally:
        bm_audit.free()

    terrain_material_count = int(len(terrain_obj.data.materials))
    open_sheet_verified = 1 if (
        audit_non_manifold_edges == 0 and
        audit_duplicate_faces == 0 and
        audit_boundary_loops == 1 and
        boundary_pinch_verts == 0 and
        audit_boundary_edges > 0 and
        terrain_material_count == 1 and
        bad_mat_polys == 0
    ) else 0
    if open_sheet_verified != 1:
        raise RuntimeError(
            f"[E_SYS][01_FB] Open-sheet audit failed: non_manifold={audit_non_manifold_edges}, "
            f"dup_faces={audit_duplicate_faces}, boundary_loops={audit_boundary_loops}, "
            f"pinch={boundary_pinch_verts}, boundary_edges={audit_boundary_edges}, "
            f"materials={terrain_material_count}, bad_mat_polys={bad_mat_polys}"
        )

    print(
        f"[E_SYS][01_FB] Scale-Down complete: k={scale_k:.6e} (s={PLANET_SCALE:.3f}, alpha={CURVE_ALPHA:.2f}, target_x={TARGET_WIDTH_U:.2f}u), "
        f"bbox {before_bbox[0]:.0f}x{before_bbox[1]:.0f}x{before_bbox[2]:.0f}m -> "
        f"{after_bbox[0]:.2f}x{after_bbox[1]:.2f}x{after_bbox[2]:.2f}u, "
        f"tex {before_tex_w}x{before_tex_h} -> {after_tex_w}x{after_tex_h}, tris {before_tris}->{after_tris}, "
        f"open_sheet(mat={terrain_material_count}, nm={audit_non_manifold_edges}, be={audit_boundary_edges}, loops={audit_boundary_loops}, dup={audit_duplicate_faces})"
    )

    return {
        'input_glb_path': abs_in,
        'terrain_obj': terrain_obj,
        'ocean_obj': ocean_obj,
        'scale_k': float(scale_k),
        'ocean_z_scaled': ocean_z_scaled,
        'before_glb_bytes': int(before_glb_bytes),
        'before_bbox': before_bbox,
        'after_bbox': after_bbox,
        'before_verts': before_verts,
        'before_tris': before_tris,
        'after_verts': after_verts,
        'after_tris': after_tris,
        'before_ocean_verts': before_ocean_verts,
        'before_ocean_tris': before_ocean_tris,
        'after_ocean_verts': after_ocean_verts,
        'after_ocean_tris': after_ocean_tris,
        'before_tex_w': before_tex_w,
        'before_tex_h': before_tex_h,
        'after_tex_w': after_tex_w,
        'after_tex_h': after_tex_h,
        'audit_non_manifold_edges': int(audit_non_manifold_edges),
        'audit_boundary_edges': int(audit_boundary_edges),
        'audit_boundary_loops': int(audit_boundary_loops),
        'audit_duplicate_faces': int(audit_duplicate_faces),
        'terrain_material_count': int(terrain_material_count),
        'open_sheet_verified': int(open_sheet_verified),
        'decimate_enabled': 1 if FLAG_DECIMATE else 0,
        'audit_locked_verts': int(AUDIT_LOCK_VERTS),
        'audit_locked_edges': int(AUDIT_LOCK_EDGES),
        'audit_max_locked_disp': float(AUDIT_MAX_DISP),
        'ocean_skirt_faces_removed': int(AUDIT_SKIRT_REM),
        'decimate_elapsed_ms': int(DEC_ELAPSED_MS),
    }

E_LOD_STATE = fb_e01_import_and_scaledown()
)PY";

    return PASS_LOD_SUCCESS;
}

#endif // E_SYSTEM_FB_01_FB_SPATIAL_TEX_SCALEDOWN_HPP
