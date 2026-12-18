// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef C_SYSTEM_FB_02_FB_ELEVATION_DISPLACE_HPP
#define C_SYSTEM_FB_02_FB_ELEVATION_DISPLACE_HPP

// ============================================================================
// C_system 頂点標高変位機能ブロック: 02_FB_elevation_displace
// 仕様書: src/C_system/01_FB_docs/02_FB_elevation_displace.md
// 責務:
//   - 前工程の溶接済み単一ベース板メッシュと生標高バイナリ (planet_coords.bin) を取得
//   - 海面基準クランプ・平坦化を行わず負標高 (海底クレーター/海溝) を100%保持
//   - "Center" 頂点群の平面XY座標から不変幾何定数を用いて (col, row) を逆算
//   - 中心頂点へ生標高Z変位を直撃適用し、外周共有頂点群をエッジ接続する周辺中心頂点の
//     平均標高Zへ追従変位させて連続斜面を形成
//   - 立体地形表面の法線再計算およびスムーズシェーディング適用
// ============================================================================

#include <cmath>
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
// 機能ブロック固有 設定・幾何定数構造体
// ----------------------------------------------------------------------------

struct ElevationDisplaceConfigST {
    const char* coords_bin_path    = "output/bin/planet_coords.bin";
    double      z_scale_multiplier = 35.0; // Relief vertical exaggeration in meter space
    int32_t     col_step_x_m       = HEX_GRID_STEP_X_M;
    int32_t     row_step_y_m       = HEX_GRID_STEP_Y_M;
    int32_t     odd_col_offset_y_m = 0;
    int32_t     odd_row_offset_x_m = HEX_GRID_ODD_ROW_OFFSET_X_M;
    uint8_t     flag_oddr_layout   = 0U;
};

inline ElevationDisplaceConfigST make_default_elevation_displace_config_02_fb() noexcept {
    return ElevationDisplaceConfigST{};
}

// ----------------------------------------------------------------------------
// 機能ブロック エントリーポイント: 02_FB_elevation_displace
// ----------------------------------------------------------------------------

inline BlenderPipelineDiagCode append_elevation_displace_script_02_fb(
    std::string& out_py_script,
    const BlenderPipelineConfigST& cfg,
    const ElevationDisplaceConfigST& disp_cfg = make_default_elevation_displace_config_02_fb()
) {
    if (cfg.map_width == 0U || cfg.map_height == 0U ||
        disp_cfg.coords_bin_path == nullptr || disp_cfg.coords_bin_path[0] == '\0' ||
        disp_cfg.col_step_x_m <= 0 || disp_cfg.row_step_y_m <= 0 ||
        !std::isfinite(disp_cfg.z_scale_multiplier) || disp_cfg.z_scale_multiplier <= 0.0) {
        return FAIL_BLD_TERRAIN_SCRIPT_GEN_ERROR;
    }

    out_py_script.reserve(out_py_script.size() + 3584U);
    out_py_script += R"PY(# ============================================================================
# [C_SYS][02_FB_elevation_displace] Raw Elevation Center & Slope Displacement
# ============================================================================
import bpy
import bmesh
import os
import numpy as np

def fb02_displace_elevation():
    MAP_W        = )PY";
    out_py_script += std::to_string(cfg.map_width);
    out_py_script += "\n    MAP_H        = ";
    out_py_script += std::to_string(cfg.map_height);
    out_py_script += "\n    STEP_X_M     = ";
    out_py_script += std::to_string(disp_cfg.col_step_x_m);
    out_py_script += ".0\n    STEP_Y_M     = ";
    out_py_script += std::to_string(disp_cfg.row_step_y_m);
    out_py_script += ".0\n    ODD_Y_M      = ";
    out_py_script += std::to_string(disp_cfg.odd_col_offset_y_m);
    out_py_script += ".0\n    ODD_X_M      = ";
    out_py_script += std::to_string(disp_cfg.odd_row_offset_x_m);
    out_py_script += ".0\n    FLAG_ODDR    = ";
    out_py_script += ((disp_cfg.flag_oddr_layout != 0U) ? "True" : "False");
    out_py_script += "\n    Z_SCALE      = ";
    out_py_script += std::to_string(disp_cfg.z_scale_multiplier);
    out_py_script += "\n    TERRAIN_NAME = \"";
    out_py_script += C_SYS_TERRAIN_OBJECT_NAME;
    out_py_script += "\"\n    CENTER_GROUP = \"";
    out_py_script += C_SYS_CENTER_VGROUP_NAME;
    out_py_script += "\"\n    ELEV_PATH    = \"";
    c_sys_append_py_escaped_path(out_py_script, disp_cfg.coords_bin_path);
    out_py_script += "\"\n";

    out_py_script += R"PY(
    terrain_obj = bpy.data.objects.get(TERRAIN_NAME)
    if terrain_obj is None or terrain_obj.type != 'MESH':
        raise RuntimeError(f"Base terrain object not found: {TERRAIN_NAME}")
    if not os.path.isfile(ELEV_PATH):
        raise FileNotFoundError(f"Missing planet_coords.bin: {ELEV_PATH}")

    elev_raw = np.fromfile(ELEV_PATH, dtype=np.int16)
    expected_cells = MAP_W * MAP_H
    if elev_raw.size != expected_cells:
        raise RuntimeError(
            f"planet_coords size mismatch: got {elev_raw.size}, expected {expected_cells}"
        )
    # 100% 生標高保持 (海面基準クランプ禁止)
    elev_z = elev_raw.astype(np.float64) * Z_SCALE

    vg = terrain_obj.vertex_groups.get(CENTER_GROUP)
    if vg is None:
        raise RuntimeError(f"Required vertex group '{CENTER_GROUP}' missing on {TERRAIN_NAME}")
    vg_idx = vg.index

    mesh = terrain_obj.data
    v_cnt = len(mesh.vertices)
    if v_cnt == 0:
        raise RuntimeError(f"Terrain mesh has 0 vertices: {TERRAIN_NAME}")

    co_flat = np.empty(v_cnt * 3, dtype=np.float64)
    mesh.vertices.foreach_get('co', co_flat)
    pts = co_flat.reshape((v_cnt, 3))

    center_indices_list = [v.index for v in mesh.vertices if any(g.group == vg_idx for g in v.groups)]
    if not center_indices_list:
        raise RuntimeError(f"Vertex group '{CENTER_GROUP}' has 0 vertices")
    center_indices = np.asarray(center_indices_list, dtype=np.int64)

    # Step A: Reverse-map Center XY -> (col, row=H-1-inv_row), flat-top row-stagger
    cx = pts[center_indices, 0]
    cy = pts[center_indices, 1]
    inv_rows = np.clip(np.rint(cy / STEP_Y_M).astype(np.int64), 0, MAP_H - 1)
    rows = (MAP_H - 1) - inv_rows
    odds = (rows & 1).astype(np.float64)
    cols = np.clip(np.rint((cx - odds * ODD_X_M) / STEP_X_M).astype(np.int64), 0, MAP_W - 1)
    cell_linear_idx = rows * MAP_W + cols
    pts[center_indices, 2] = elev_z[cell_linear_idx]

    # Step B: Shared perimeter vertices track the mean Z of edge-connected Center neighbors
    is_center = np.zeros(v_cnt, dtype=bool)
    is_center[center_indices] = True

    e_cnt = len(mesh.edges)
    edge_verts = np.empty(e_cnt * 2, dtype=np.int32)
    mesh.edges.foreach_get('vertices', edge_verts)
    edges = edge_verts.reshape((e_cnt, 2))
    eu = edges[:, 0]
    ev = edges[:, 1]

    u_c = is_center[eu]
    v_c = is_center[ev]
    mask_u_to_v = u_c & (~v_c)
    mask_v_to_u = v_c & (~u_c)

    sum_z = np.zeros(v_cnt, dtype=np.float64)
    cnt_z = np.zeros(v_cnt, dtype=np.int32)
    np.add.at(sum_z, ev[mask_u_to_v], pts[eu[mask_u_to_v], 2])
    np.add.at(cnt_z, ev[mask_u_to_v], 1)
    np.add.at(sum_z, eu[mask_v_to_u], pts[ev[mask_v_to_u], 2])
    np.add.at(cnt_z, eu[mask_v_to_u], 1)

    perim_mask = (~is_center) & (cnt_z > 0)
    pts[perim_mask, 2] = sum_z[perim_mask] / cnt_z[perim_mask]

    mesh.vertices.foreach_set('co', pts.astype(np.float32).ravel())

    # Step C: Recalculate surface normals and enable smooth shading
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()

    poly_cnt = len(mesh.polygons)
    if poly_cnt > 0:
        mesh.polygons.foreach_set('use_smooth', [True] * poly_cnt)
    mesh.update()

    print(
        f"[C_SYS][02_FB] Displaced {center_indices.size} centers & {int(np.count_nonzero(perim_mask))} perimeter verts "
        f"(z_range=[{float(pts[:, 2].min()):.1f}, {float(pts[:, 2].max()):.1f}]m)"
    )

fb02_displace_elevation()
)PY";

    return PASS_BLD_PIPELINE_SUCCESS;
}

#endif // C_SYSTEM_FB_02_FB_ELEVATION_DISPLACE_HPP
