// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef C_SYSTEM_FB_01_FB_MESH_BUILDER_HPP
#define C_SYSTEM_FB_01_FB_MESH_BUILDER_HPP

// ============================================================================
// C_system メッシュ構築機能ブロック: 01_FB_mesh_builder
// 仕様書: src/C_system/01_FB_docs/01_FB_mesh_builder.md
// 責務:
//   - hex_grid_coords.bin (int32[2] 行優先) および制御構造体の読込・検証
//   - hex_block_10x10.glb / hex_unit.glb 金型のインポートとローカル基準原点校正
//   - メモリ飽和を防ぐバッチ単位ループ複製 + 逐次 Join による単一メッシュ構築
//   - 完全平坦状態 (Z=0) での1回限りの Merge by Distance (remove_doubles) 溶接
//   - 後続工程向けに全セル対角交点 ("Center" 頂点グループ) を確実かつ高速に付与
// ============================================================================

#include <cstdint>
#include <string>

#include "../../ST/02_PUB_blender_pipeline.hpp"
#include "../../ST/04_PUB_output_geometry.hpp"

// ----------------------------------------------------------------------------
// C_system FB 共通定数・Python文字列エスケープヘルパー (多重定義防止ガード付き)
// ----------------------------------------------------------------------------

#ifndef C_SYSTEM_FB_COMMON_HELPERS_DEFINED
#define C_SYSTEM_FB_COMMON_HELPERS_DEFINED

inline constexpr const char* C_SYS_TERRAIN_OBJECT_NAME = "Planet_Terrain_Diorama";
inline constexpr const char* C_SYS_CENTER_VGROUP_NAME  = "Center";

inline void c_sys_append_py_escaped_path(std::string& dst, const char* raw_path) {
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

#endif // C_SYSTEM_FB_COMMON_HELPERS_DEFINED

// ----------------------------------------------------------------------------
// 機能ブロック固有 設定・パス・幾何定数構造体
// ----------------------------------------------------------------------------

struct MeshBuilderPathsST {
    const char* hex_grid_coords_bin_path = "output/bin/hex_grid_coords.bin";
    const char* hex_block_10x10_glb_path = "data/model/hex_block_10x10.glb";
    const char* hex_unit_glb_path        = "data/model/hex_unit.glb";
};

struct MeshBuilderGeometryST {
    int32_t col_step_x_m       = HEX_GRID_STEP_X_M;
    int32_t row_step_y_m       = HEX_GRID_STEP_Y_M;
    int32_t odd_col_offset_y_m = 0;
    int32_t hex_unit_width_m   = HEX_UNIT_WIDTH_M;
    int32_t block_dim_cells    = HEX_BLOCK_10X10_DIM;
    int32_t odd_row_offset_x_m = HEX_GRID_ODD_ROW_OFFSET_X_M;
    uint8_t flag_oddr_layout   = 0U;
};

inline MeshBuilderPathsST make_default_mesh_builder_paths_01_fb() noexcept {
    return MeshBuilderPathsST{};
}

inline MeshBuilderGeometryST make_default_mesh_builder_geometry_01_fb() noexcept {
    return MeshBuilderGeometryST{};
}

// ----------------------------------------------------------------------------
// 機能ブロック エントリーポイント: 01_FB_mesh_builder
// ----------------------------------------------------------------------------

inline BlenderPipelineDiagCode append_mesh_builder_script_01_fb(
    std::string& out_py_script,
    const BlenderPipelineConfigST& cfg,
    const MeshBuilderPathsST& paths = make_default_mesh_builder_paths_01_fb(),
    const MeshBuilderGeometryST& geom = make_default_mesh_builder_geometry_01_fb()
) {
    if (cfg.map_width == 0U || cfg.map_height == 0U ||
        paths.hex_grid_coords_bin_path == nullptr || paths.hex_grid_coords_bin_path[0] == '\0' ||
        paths.hex_unit_glb_path == nullptr || paths.hex_unit_glb_path[0] == '\0' ||
        geom.col_step_x_m <= 0 || geom.row_step_y_m <= 0 ||
        geom.hex_unit_width_m <= 0 || geom.block_dim_cells <= 0) {
        return FAIL_BLD_TERRAIN_SCRIPT_GEN_ERROR;
    }

    const bool is_oddr = false;
    const bool use_block_mold = false;

    const uint16_t safe_batch_size = (cfg.block_batch_size > 0U) ? cfg.block_batch_size : 64U;
    const double   cfg_merge_dist_m = static_cast<double>(cfg.merge_distance_mm) * 0.001;

    static constexpr double FLOAT32_WELD_SAFETY_RATIO = 1e-6;
    static constexpr double CENTER_DETECT_TOL_M       = 250.0;
    static constexpr double MOLD_EDGE_DETECT_EPS_M    = 100.0;

    out_py_script.reserve(out_py_script.size() + 6144U);
    out_py_script += R"PY(# ============================================================================
# [C_SYS][01_FB_mesh_builder] Continuous Flat Hex Base Mesh Construction
# ============================================================================
import bpy
import bmesh
import math
import os
import numpy as np

def _fb01_clear_scene():
    if bpy.context.mode != 'OBJECT':
        bpy.ops.object.mode_set(mode='OBJECT')
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.object.delete(use_global=False)
    for datablock_coll in (bpy.data.meshes, bpy.data.materials, bpy.data.cameras, bpy.data.lights, bpy.data.images):
        for item in list(datablock_coll):
            if item.users == 0:
                datablock_coll.remove(item)

def _fb01_import_single_mold(glb_path, mold_name):
    if not os.path.isfile(glb_path):
        raise FileNotFoundError(f"Missing GLB mold asset: {glb_path}")
    before_objs = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=glb_path)
    new_objs = [o for o in bpy.data.objects if o not in before_objs]
    mesh_objs = [o for o in new_objs if o.type == 'MESH']
    if not mesh_objs:
        raise RuntimeError(f"Imported GLB contains no MESH object: {glb_path}")
    target = mesh_objs[0]
    bpy.ops.object.select_all(action='DESELECT')
    target.select_set(True)
    bpy.context.view_layer.objects.active = target
    if target.parent is not None:
        bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM')
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    target.name = mold_name
    target.data.materials.clear()
    for extra in new_objs:
        if extra != target:
            bpy.data.objects.remove(extra, do_unlink=True)
    return target

def _fb01_import_pointy_unit_mold(glb_path, mold_name):
    if not os.path.isfile(glb_path):
        raise FileNotFoundError(f"Missing GLB mold asset: {glb_path}")
    before_objs = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=glb_path)
    new_objs = [o for o in bpy.data.objects if o not in before_objs]
    mesh_objs = [o for o in new_objs if o.type == 'MESH']
    if not mesh_objs:
        raise RuntimeError(f"Imported GLB contains no MESH object: {glb_path}")
    target = mesh_objs[0]
    bpy.ops.object.select_all(action='DESELECT')
    target.select_set(True)
    bpy.context.view_layer.objects.active = target
    if target.parent is not None:
        bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM')
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    # Transform vertices directly (glTF imports use QUATERNION rotation_mode so
    # setting rotation_euler would be ignored): rigid +90 deg Z rotation (-y, x)
    # with ZERO stretching -> exact 125,800m x 148,000m Pointy-top hex.
    v_cnt = len(target.data.vertices)
    if v_cnt == 0:
        raise RuntimeError(f"Mold object has 0 vertices: {glb_path}")
    co_arr = np.empty(v_cnt * 3, dtype=np.float64)
    target.data.vertices.foreach_get('co', co_arr)
    pts = co_arr.reshape((v_cnt, 3)).copy()
    x_orig = pts[:, 0].copy()
    y_orig = pts[:, 1].copy()
    pts[:, 0] = -y_orig
    pts[:, 1] = x_orig
    c_idx = int(np.argmin(pts[:, 0] ** 2 + pts[:, 1] ** 2))
    pts[:, 0] -= float(pts[c_idx, 0])
    pts[:, 1] -= float(pts[c_idx, 1])
    target.data.vertices.foreach_set('co', pts.astype(np.float32).ravel())
    target.data.update()
    span_x = float(pts[:, 0].max() - pts[:, 0].min())
    span_y = float(pts[:, 1].max() - pts[:, 1].min())
    if abs(span_x - 125800.0) > 10.0 or abs(span_y - 148000.0) > 10.0:
        raise RuntimeError(f"[C_SYS][01_FB] Unexpected Pointy-top mold span=({span_x:.1f}, {span_y:.1f})")
    print(f"[C_SYS][01_FB] Prepared Pointy-top mold: verts={v_cnt}, span=({span_x:.1f}m, {span_y:.1f}m)")

    target.name = mold_name
    target.data.materials.clear()
    for extra in new_objs:
        if extra != target:
            bpy.data.objects.remove(extra, do_unlink=True)
    return target

def _fb01_detect_cell0_origin(proto_obj, hex_half_w, edge_eps):
    v_cnt = len(proto_obj.data.vertices)
    if v_cnt == 0:
        raise RuntimeError(f"Mold object has 0 vertices: {proto_obj.name}")
    co_arr = np.empty(v_cnt * 3, dtype=np.float64)
    proto_obj.data.vertices.foreach_get('co', co_arr)
    pts = co_arr.reshape((v_cnt, 3))
    min_x = float(pts[:, 0].min())
    left_tip_mask = np.abs(pts[:, 0] - min_x) <= edge_eps
    origin_x = min_x + hex_half_w
    origin_y = float(pts[left_tip_mask, 1].min())
    return origin_x, origin_y

def _fb01_flush_join_batch(base_obj, batch_objs):
    if not batch_objs:
        return
    bpy.ops.object.select_all(action='DESELECT')
    base_obj.select_set(True)
    for o in batch_objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = base_obj
    bpy.ops.object.join()
    batch_objs.clear()

def _fb01_extract_mold_arrays(proto_obj):
    m = proto_obj.data
    vc = len(m.vertices)
    lc = len(m.loops)
    pc = len(m.polygons)
    v_co = np.empty(vc * 3, dtype=np.float64)
    m.vertices.foreach_get('co', v_co)
    l_v = np.empty(lc, dtype=np.int32)
    m.loops.foreach_get('vertex_index', l_v)
    p_tot = np.empty(pc, dtype=np.int32)
    m.polygons.foreach_get('loop_total', p_tot)
    return v_co.reshape((vc, 3)), l_v, p_tot

def _fb01_append_mold_instances(offsets_xy, tmpl_verts, tmpl_lv, tmpl_ptot, vert_offset):
    k_cnt = len(offsets_xy)
    if k_cnt == 0:
        return None, None, None, vert_offset
    off_arr = np.zeros((k_cnt, 3), dtype=np.float64)
    off_xy_arr = np.asarray(offsets_xy, dtype=np.float64)
    off_arr[:, 0] = off_xy_arr[:, 0]
    off_arr[:, 1] = off_xy_arr[:, 1]
    vc = tmpl_verts.shape[0]
    verts = (tmpl_verts[None, :, :] + off_arr[:, None, :]).reshape((k_cnt * vc, 3))
    base_ids = (np.arange(k_cnt, dtype=np.int32) * np.int32(vc) + np.int32(vert_offset))[:, None]
    lvs = (tmpl_lv[None, :] + base_ids).ravel()
    ptots = np.tile(tmpl_ptot, k_cnt)
    return verts, lvs, ptots, vert_offset + k_cnt * vc

def _fb01_build_oddr_block_10x10(unit_proto, step_x_m, step_y_m, odd_x_m, block_dim, batch_size):
    scene_coll = bpy.context.scene.collection
    blk_mesh = bpy.data.meshes.new("__Mold_OddrBlock10x10")
    blk_obj  = bpy.data.objects.new("__Mold_OddrBlock10x10", blk_mesh)
    scene_coll.objects.link(blk_obj)
    batch_objs = []
    for dr in range(block_dim):
        y_loc = float(block_dim - 1 - dr) * step_y_m
        x_off = odd_x_m if (dr & 1) != 0 else 0.0
        for dc in range(block_dim):
            inst = unit_proto.copy()
            inst.data = unit_proto.data
            inst.location = (float(dc) * step_x_m + x_off, y_loc, 0.0)
            scene_coll.objects.link(inst)
            batch_objs.append(inst)
            if len(batch_objs) >= batch_size:
                _fb01_flush_join_batch(blk_obj, batch_objs)
    _fb01_flush_join_batch(blk_obj, batch_objs)
    return blk_obj

def fb01_build_terrain_mesh():
    MAP_W         = )PY";
    out_py_script += std::to_string(cfg.map_width);
    out_py_script += "\n    MAP_H         = ";
    out_py_script += std::to_string(cfg.map_height);
    out_py_script += "\n    STEP_X_M      = ";
    out_py_script += std::to_string(geom.col_step_x_m);
    out_py_script += ".0\n    STEP_Y_M      = ";
    out_py_script += std::to_string(geom.row_step_y_m);
    out_py_script += ".0\n    ODD_Y_M       = ";
    out_py_script += std::to_string(geom.odd_col_offset_y_m);
    out_py_script += ".0\n    ODD_X_M       = ";
    out_py_script += std::to_string(geom.odd_row_offset_x_m);
    out_py_script += ".0\n    HEX_HALF_W_M  = ";
    out_py_script += std::to_string(static_cast<double>(geom.hex_unit_width_m) * 0.5);
    out_py_script += "\n    BLOCK_DIM     = ";
    out_py_script += std::to_string(geom.block_dim_cells);
    out_py_script += "\n    BATCH_SIZE    = ";
    out_py_script += std::to_string(safe_batch_size);
    out_py_script += "\n    CFG_MERGE_M   = ";
    out_py_script += std::to_string(cfg_merge_dist_m);
    out_py_script += "\n    WELD_SAFETY_R = ";
    out_py_script += std::to_string(FLOAT32_WELD_SAFETY_RATIO);
    out_py_script += "\n    EDGE_EPS_M    = ";
    out_py_script += std::to_string(MOLD_EDGE_DETECT_EPS_M);
    out_py_script += "\n    CENTER_TOL_M  = ";
    out_py_script += std::to_string(CENTER_DETECT_TOL_M);
    out_py_script += "\n    FLAG_ODDR     = ";
    out_py_script += (is_oddr ? "True" : "False");
    out_py_script += "\n    USE_BLOCKS    = ";
    out_py_script += (use_block_mold ? "True" : "False");
    out_py_script += "\n    TERRAIN_NAME  = \"";
    out_py_script += C_SYS_TERRAIN_OBJECT_NAME;
    out_py_script += "\"\n    CENTER_GROUP  = \"";
    out_py_script += C_SYS_CENTER_VGROUP_NAME;
    out_py_script += "\"\n    COORDS_PATH   = \"";
    c_sys_append_py_escaped_path(out_py_script, paths.hex_grid_coords_bin_path);
    out_py_script += "\"\n    UNIT_GLB_PATH = \"";
    c_sys_append_py_escaped_path(out_py_script, paths.hex_unit_glb_path);
    out_py_script += "\"\n    BLK_GLB_PATH  = \"";
    c_sys_append_py_escaped_path(
        out_py_script,
        (use_block_mold && !is_oddr) ? paths.hex_block_10x10_glb_path : ""
    );
    out_py_script += "\"\n";

    out_py_script += R"PY(
    if not os.path.isfile(COORDS_PATH):
        raise FileNotFoundError(f"Missing hex_grid_coords.bin: {COORDS_PATH}")

    coords_raw = np.fromfile(COORDS_PATH, dtype=np.int32)
    expected_ints = MAP_W * MAP_H * 2
    if coords_raw.size != expected_ints:
        raise RuntimeError(
            f"hex_grid_coords size mismatch: got {coords_raw.size}, expected {expected_ints}"
        )
    coords = coords_raw.reshape((MAP_H, MAP_W, 2))

    _fb01_clear_scene()
    scene_coll = bpy.context.scene.collection

    block_proto = None
    ux0, uy0 = 0.0, 0.0
    bx0, by0 = 0.0, 0.0
    if FLAG_ODDR:
        unit_proto = _fb01_import_pointy_unit_mold(UNIT_GLB_PATH, "__Mold_OddrUnit")
        if USE_BLOCKS and (BLOCK_DIM & 1) == 0:
            block_proto = _fb01_build_oddr_block_10x10(
                unit_proto, STEP_X_M, STEP_Y_M, ODD_X_M, BLOCK_DIM, BATCH_SIZE
            )
    else:
        unit_proto = _fb01_import_single_mold(UNIT_GLB_PATH, "__Mold_HexUnit")
        ux0, uy0 = _fb01_detect_cell0_origin(unit_proto, HEX_HALF_W_M, EDGE_EPS_M)
        if USE_BLOCKS and os.path.isfile(BLK_GLB_PATH):
            block_proto = _fb01_import_single_mold(BLK_GLB_PATH, "__Mold_HexBlock10x10")
            bx0, by0 = _fb01_detect_cell0_origin(block_proto, HEX_HALF_W_M, EDGE_EPS_M)

    base_mesh = bpy.data.meshes.new(TERRAIN_NAME)
    base_obj  = bpy.data.objects.new(TERRAIN_NAME, base_mesh)
    scene_coll.objects.link(base_obj)

    n_sim_cells = MAP_W * MAP_H
    if (not FLAG_ODDR) and (n_sim_cells > 500000):
        macro_stride = int(math.ceil(math.sqrt(float(n_sim_cells) / 140000.0)))
        MW = max(10, int(round(float(MAP_W) / float(macro_stride))) & ~1)
        MH = max(10, int(round(float(MAP_H) / float(macro_stride))) & ~1)
    else:
        macro_stride = 1
        MW = MAP_W
        MH = MAP_H

    if not FLAG_ODDR:
        if macro_stride == 1:
            unit_offsets = coords.reshape((-1, 2)).astype(np.float64)
            unit_offsets[:, 0] -= ux0
            unit_offsets[:, 1] -= uy0
        else:
            rows_grid, cols_grid = np.mgrid[0:MH, 0:MW]
            rx = cols_grid.ravel().astype(np.float64) * STEP_X_M + (rows_grid.ravel() & 1).astype(np.float64) * ODD_X_M - ux0
            ry = (float(MH - 1) - rows_grid.ravel().astype(np.float64)) * STEP_Y_M - uy0
            unit_offsets = np.column_stack((rx, ry))

        uv_a, ulv, upt = _fb01_extract_mold_arrays(unit_proto)
        all_verts, all_lv, all_pt, _ = _fb01_append_mold_instances(unit_offsets, uv_a, ulv, upt, 0)
        total_p = int(all_pt.size)
        base_mesh.vertices.add(int(all_verts.shape[0]))
        base_mesh.vertices.foreach_set('co', all_verts.astype(np.float32).ravel())
        base_mesh.loops.add(int(all_lv.size))
        base_mesh.loops.foreach_set('vertex_index', all_lv)
        base_mesh.polygons.add(total_p)
        base_mesh.polygons.foreach_set('loop_total', all_pt)
        loop_starts = np.empty(total_p, dtype=np.int32)
        loop_starts[0] = 0
        if total_p > 1:
            np.cumsum(all_pt[:-1], out=loop_starts[1:])
        base_mesh.polygons.foreach_set('loop_start', loop_starts)
        base_mesh.update()
    else:
        placed = np.zeros((MAP_H, MAP_W), dtype=bool)
        batch_objs = []
        if block_proto is not None:
            for row in range(0, MAP_H - BLOCK_DIM + 1, BLOCK_DIM):
                if (row & 1) != 0:
                    continue
                y_base = float(MAP_H - row - BLOCK_DIM) * STEP_Y_M
                for col in range(0, MAP_W - BLOCK_DIM + 1, BLOCK_DIM):
                    inst = block_proto.copy()
                    inst.data = block_proto.data
                    inst.location = (float(col) * STEP_X_M, y_base, 0.0)
                    scene_coll.objects.link(inst)
                    batch_objs.append(inst)
                    placed[row:row + BLOCK_DIM, col:col + BLOCK_DIM] = True
                    if len(batch_objs) >= BATCH_SIZE:
                        _fb01_flush_join_batch(base_obj, batch_objs)
            _fb01_flush_join_batch(base_obj, batch_objs)
        rem_rows, rem_cols = np.nonzero(~placed)
        for row_i, col_i in zip(rem_rows.tolist(), rem_cols.tolist()):
            cx = float(coords[row_i, col_i, 0])
            cy = float(coords[row_i, col_i, 1])
            inst = unit_proto.copy()
            inst.data = unit_proto.data
            inst.location = (cx, cy, 0.0)
            scene_coll.objects.link(inst)
            batch_objs.append(inst)
            placed[row_i, col_i] = True
            if len(batch_objs) >= BATCH_SIZE:
                _fb01_flush_join_batch(base_obj, batch_objs)
        _fb01_flush_join_batch(base_obj, batch_objs)

    # Release temporary molds
    for proto in (unit_proto, block_proto):
        if proto is not None:
            proto_mesh = proto.data
            bpy.data.objects.remove(proto, do_unlink=True)
            if proto_mesh is not None and proto_mesh.users == 0:
                bpy.data.meshes.remove(proto_mesh)

    # Step C: Single flat Merge-by-Distance weld & normal orientation
    max_span = max(float(MW) * STEP_X_M, float(MH) * STEP_Y_M, 1.0)
    effective_merge_m = max(CFG_MERGE_M, max_span * WELD_SAFETY_R, 1.0)

    bm = bmesh.new()
    bm.from_mesh(base_obj.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=effective_merge_m)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(base_obj.data)
    bm.free()
    base_obj.data.update()

    # Step D: Guarantee deterministic "Center" vertex group over all MW * MH centers
    v_cnt = len(base_obj.data.vertices)
    co_flat = np.empty(v_cnt * 3, dtype=np.float64)
    base_obj.data.vertices.foreach_get('co', co_flat)
    pts = co_flat.reshape((v_cnt, 3))

    inv_row_est = np.rint(pts[:, 1] / STEP_Y_M).astype(np.int64)
    row_est = (MH - 1) - inv_row_est
    odd_arr = (row_est & 1).astype(np.float64)
    col_est = np.rint((pts[:, 0] - odd_arr * ODD_X_M) / STEP_X_M).astype(np.int64)
    exp_x = col_est.astype(np.float64) * STEP_X_M + odd_arr * ODD_X_M
    exp_y = inv_row_est.astype(np.float64) * STEP_Y_M

    is_center = (
        (col_est >= 0) & (col_est < MW) &
        (row_est >= 0) & (row_est < MH) &
        (np.abs(pts[:, 0] - exp_x) <= CENTER_TOL_M) &
        (np.abs(pts[:, 1] - exp_y) <= CENTER_TOL_M)
    )
    center_indices = np.flatnonzero(is_center).tolist()
    if len(center_indices) != MW * MH:
        raise RuntimeError(f"[C_SYS][01_FB] center detection mismatch: {len(center_indices)} != {MW * MH}")
    vg = base_obj.vertex_groups.get(CENTER_GROUP) or base_obj.vertex_groups.new(name=CENTER_GROUP)
    if center_indices:
        vg.add(center_indices, 1.0, 'REPLACE')

    if macro_stride > 1:
        x0 = -(1.0 / 3.0) * STEP_X_M
        y0 = -STEP_Y_M
        scale_x = (float(MAP_W) + (1.0 / 6.0)) / (float(MW) + (1.0 / 6.0))
        scale_y = (float(MAP_H) + 1.0) / (float(MH) + 1.0)
        pts[:, 0] = x0 + (pts[:, 0] - x0) * scale_x
        pts[:, 1] = y0 + (pts[:, 1] - y0) * scale_y
        base_obj.data.vertices.foreach_set('co', pts.astype(np.float32).ravel())
        base_obj.data.update()
        base_obj["macro_stride"] = int(macro_stride)
        base_obj["macro_w"] = int(MW)
        base_obj["macro_h"] = int(MH)
        base_obj["macro_scale_x"] = float(scale_x)
        base_obj["macro_scale_y"] = float(scale_y)
    else:
        base_obj["macro_stride"] = 1

    print(f"[C_SYS][01_FB] Built flat base mesh '{TERRAIN_NAME}': verts={v_cnt}, centers={len(center_indices)}/{MW * MH}, macro_stride={macro_stride}, weld_dist={effective_merge_m:.3f}m")

fb01_build_terrain_mesh()
)PY";

    return PASS_BLD_PIPELINE_SUCCESS;
}

#endif // C_SYSTEM_FB_01_FB_MESH_BUILDER_HPP
