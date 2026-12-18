// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef C_SYSTEM_FB_04_FB_DIORAMA_EXPORT_HPP
#define C_SYSTEM_FB_04_FB_DIORAMA_EXPORT_HPP

// ============================================================================
// C_system ジオラマソリッド化および出力機能ブロック: 04_FB_diorama_export
// 仕様書: src/C_system/01_FB_docs/04_FB_diorama_export.md
// 責務:
//   - 地殻断面用暗色マテリアル (Mat_Diorama_Crust) を構築しスロット1へ登録
//   - 地形外周境界エッジを基準底面高度 (base_z) まで垂直押し出し
//   - 四隅矩形補間ではなく押し出し下端の閉じた境界エッジループを直接面張り充填し
//     六角形段差と完全一致する隙間なしジオラマソリッドへ変換
//   - 独立した海面プレーンオブジェクトを一切生成せず海底起伏を露出保持
//   - 検証画像出力フラグ有効時にバウンディング寸法基準で動的カメラ・ライト配置しPNG撮影
//   - 本番GLB出力フラグ有効時に完成ジオラマメッシュを選択限定でGLBエクスポート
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
// 機能ブロック固有 ジオラマ定数カタログ構造体
// ----------------------------------------------------------------------------

struct DioramaExportConfigST {
    const char* crust_material_name        = "Mat_Diorama_Crust";
    const char* ocean_material_name        = "Mat_Planet_Ocean_Surface";
    const char* verification_png_path      = "output/img/planet_diorama_preview.png";
    const char* closeup_png_path           = "output/img/planet_diorama_closeup.png";
    const char* final_glb_path             = "output/glb/planet_diorama.glb";
    double      crust_color_rgba[4]        = {0.065, 0.060, 0.058, 1.0};
    double      crust_roughness            = 0.86;
    double      min_crust_thickness_m      = 150000.0;
    double      crust_thickness_span_ratio = 0.025;
    double      ocean_level_m              = 0.0;
    double      ocean_z_scale_multiplier   = 35.0;
    double      ocean_color_rgba[4]        = {0.06, 0.28, 0.52, 0.58};
    double      ocean_roughness            = 0.08;
    double      ocean_ior                  = 1.333;
    double      ocean_specular_ior         = 0.55;
    double      cam_lens_mm                = 35.0;
    double      cam_elevation_deg          = 54.0;
    double      cam_azimuth_deg            = -8.0;
    double      cam_distance_factor        = 1.12;
    double      closeup_cam_lens_mm        = 48.0;
    double      closeup_cam_elevation_deg  = 44.0;
    double      closeup_cam_azimuth_deg    = -10.0;
    double      closeup_dist_scale         = 0.22;
    double      key_sun_energy             = 4.5;
    double      fill_sun_energy            = 1.4;
    int32_t     col_step_x_m               = HEX_GRID_STEP_X_M;
    int32_t     row_step_y_m               = HEX_GRID_STEP_Y_M;
    int32_t     odd_col_offset_y_m         = 0;
    int32_t     odd_row_offset_x_m         = HEX_GRID_ODD_ROW_OFFSET_X_M;
    uint16_t    render_res_x               = 1920U;
    uint16_t    render_res_y               = 1080U;
    uint8_t     flag_enable_ocean_plane    = 1U;
    uint8_t     flag_enable_closeup_png    = 1U;
    uint8_t     flag_oddr_layout           = 0U;
    uint8_t     flag_single_webp_glb       = 0U;
    uint8_t     flag_enable_pedestal       = 0U;
    uint8_t     flag_enable_ocean_skirt    = 0U;
};

inline DioramaExportConfigST make_default_diorama_export_config_04_fb() noexcept {
    return DioramaExportConfigST{};
}

// ----------------------------------------------------------------------------
// 機能ブロック エントリーポイント: 04_FB_diorama_export
// ----------------------------------------------------------------------------

inline BlenderPipelineDiagCode append_diorama_export_script_04_fb(
    std::string& out_py_script,
    const BlenderPipelineConfigST& cfg,
    const DioramaExportConfigST& dio_cfg = make_default_diorama_export_config_04_fb()
) {
    if (cfg.map_width == 0U || cfg.map_height == 0U ||
        dio_cfg.crust_material_name == nullptr || dio_cfg.crust_material_name[0] == '\0' ||
        dio_cfg.col_step_x_m <= 0 || dio_cfg.row_step_y_m <= 0 ||
        !std::isfinite(dio_cfg.ocean_specular_ior) ||
        !std::isfinite(dio_cfg.crust_roughness) ||
        !std::isfinite(dio_cfg.min_crust_thickness_m) || dio_cfg.min_crust_thickness_m <= 0.0 ||
        !std::isfinite(dio_cfg.crust_thickness_span_ratio) || dio_cfg.crust_thickness_span_ratio < 0.0 ||
        !std::isfinite(dio_cfg.cam_lens_mm) || dio_cfg.cam_lens_mm <= 0.0 ||
        !std::isfinite(dio_cfg.cam_distance_factor) || dio_cfg.cam_distance_factor <= 0.0 ||
        !std::isfinite(dio_cfg.closeup_cam_lens_mm) || dio_cfg.closeup_cam_lens_mm <= 0.0 ||
        !std::isfinite(dio_cfg.closeup_cam_elevation_deg) || !std::isfinite(dio_cfg.closeup_cam_azimuth_deg) ||
        !std::isfinite(dio_cfg.closeup_dist_scale) || dio_cfg.closeup_dist_scale <= 0.0 ||
        dio_cfg.render_res_x == 0U || dio_cfg.render_res_y == 0U) {
        return FAIL_BLD_TERRAIN_SCRIPT_GEN_ERROR;
    }

    if (cfg.flag_export_verification_images != 0U &&
        (dio_cfg.verification_png_path == nullptr || dio_cfg.verification_png_path[0] == '\0')) {
        return FAIL_BLD_TERRAIN_SCRIPT_GEN_ERROR;
    }

    if (cfg.flag_export_verification_images != 0U && dio_cfg.flag_enable_closeup_png != 0U &&
        (dio_cfg.closeup_png_path == nullptr || dio_cfg.closeup_png_path[0] == '\0')) {
        return FAIL_BLD_TERRAIN_SCRIPT_GEN_ERROR;
    }

    if (cfg.flag_export_final_glb != 0U &&
        (dio_cfg.final_glb_path == nullptr || dio_cfg.final_glb_path[0] == '\0')) {
        return FAIL_BLD_TERRAIN_SCRIPT_GEN_ERROR;
    }

    out_py_script.reserve(out_py_script.size() + 14336U);
    out_py_script += R"PY(# ============================================================================
# [C_SYS][04_FB_diorama_export] Crust Solidification, Preview Render & GLB Export
# ============================================================================
import bpy
import bmesh
import json
import math
import os
import struct
import numpy as np
from mathutils import Vector

def _fb04_build_crust_material(mat_name, rgba, roughness):
    mat = bpy.data.materials.get(mat_name)
    if mat is None:
        mat = bpy.data.materials.new(name=mat_name)
    if bpy.app.version < (5, 0, 0):
        mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out_node  = nt.nodes.new('ShaderNodeOutputMaterial')
    bsdf_node = nt.nodes.new('ShaderNodeBsdfPrincipled')
    bsdf_node.inputs['Base Color'].default_value = rgba
    bsdf_node.inputs['Roughness'].default_value  = roughness
    if 'Specular IOR Level' in bsdf_node.inputs:
        bsdf_node.inputs['Specular IOR Level'].default_value = 0.08
    elif 'Specular' in bsdf_node.inputs:
        bsdf_node.inputs['Specular'].default_value = 0.08
    nt.links.new(bsdf_node.outputs['BSDF'], out_node.inputs['Surface'])
    return mat

def _fb04_build_ocean_material(mat_name, rgba, roughness, ior_val, spec_ior=0.55, use_blended=False):
    mat = bpy.data.materials.get(mat_name)
    if mat is None:
        mat = bpy.data.materials.new(name=mat_name)
    if bpy.app.version < (5, 0, 0):
        mat.use_nodes = True
    if use_blended:
        if hasattr(mat, 'surface_render_method'):
            mat.surface_render_method = 'BLENDED'
        elif hasattr(mat, 'blend_method'):
            mat.blend_method = 'BLEND'
    nt = mat.node_tree
    nt.nodes.clear()
    out_node  = nt.nodes.new('ShaderNodeOutputMaterial')
    bsdf_node = nt.nodes.new('ShaderNodeBsdfPrincipled')
    bsdf_node.inputs['Base Color'].default_value = (rgba[0], rgba[1], rgba[2], 1.0)
    bsdf_node.inputs['Roughness'].default_value  = roughness
    if 'IOR' in bsdf_node.inputs:
        bsdf_node.inputs['IOR'].default_value = ior_val
    if 'Alpha' in bsdf_node.inputs:
        bsdf_node.inputs['Alpha'].default_value = rgba[3]
    if 'Specular IOR Level' in bsdf_node.inputs:
        bsdf_node.inputs['Specular IOR Level'].default_value = spec_ior
    elif 'Specular' in bsdf_node.inputs:
        bsdf_node.inputs['Specular'].default_value = spec_ior
    nt.links.new(bsdf_node.outputs['BSDF'], out_node.inputs['Surface'])
    return mat

def _fb04_extract_closed_loops_from_edges(edge_list):
    vert_adj = {}
    for e in edge_list:
        v0, v1 = e.verts[0], e.verts[1]
        vert_adj.setdefault(v0, []).append(v1)
        vert_adj.setdefault(v1, []).append(v0)

    visited = set()
    loops = []
    for start_v in vert_adj.keys():
        if start_v in visited:
            continue
        ring = [start_v]
        visited.add(start_v)
        prev_v = None
        curr_v = start_v
        while True:
            nbrs = vert_adj.get(curr_v, [])
            next_v = None
            for cand in nbrs:
                if cand != prev_v and cand not in visited:
                    next_v = cand
                    break
            if next_v is None:
                break
            ring.append(next_v)
            visited.add(next_v)
            prev_v = curr_v
            curr_v = next_v
        if len(ring) >= 3:
            loops.append(ring)
    return loops

def _fb04_select_render_engine(scene):
    enum_keys = list(bpy.types.RenderSettings.bl_rna.properties['engine'].enum_items.keys())
    for candidate in ('BLENDER_EEVEE_NEXT', 'BLENDER_EEVEE', 'CYCLES'):
        if candidate in enum_keys:
            scene.render.engine = candidate
            return

def _fb04_compute_world_bbox(terrain_obj):
    bbox_corners = [terrain_obj.matrix_world @ Vector(c) for c in terrain_obj.bound_box]
    min_co = Vector((min(v.x for v in bbox_corners), min(v.y for v in bbox_corners), min(v.z for v in bbox_corners)))
    max_co = Vector((max(v.x for v in bbox_corners), max(v.y for v in bbox_corners), max(v.z for v in bbox_corners)))
    center = (min_co + max_co) * 0.5
    diag   = max((max_co - min_co).length, 1.0)
    return min_co, max_co, center, diag

def _fb04_find_largest_continent_target(
    terrain_obj, pts, map_w, map_h, step_x, step_y, odd_y, center_group_name, ocean_z, fallback_center,
    odd_x=0.0, flag_oddr=False, cel_type=1
):
    vg = terrain_obj.vertex_groups.get(center_group_name)
    if vg is None or map_w <= 0 or map_h <= 0 or pts.shape[0] == 0:
        return fallback_center.copy(), {
            'mode': 'bbox_fallback',
            'comp_cells': 0,
            'total_candidates': 0,
            'span_x': 0.0,
            'span_y': 0.0,
        }

    vg_idx = vg.index
    center_indices_list = [v.index for v in terrain_obj.data.vertices if any(g.group == vg_idx for g in v.groups)]
    if not center_indices_list:
        return fallback_center.copy(), {
            'mode': 'bbox_fallback',
            'comp_cells': 0,
            'total_candidates': 0,
            'span_x': 0.0,
            'span_y': 0.0,
        }

    c_idx = np.asarray(center_indices_list, dtype=np.int64)
    c_pts = pts[c_idx]
    cx = c_pts[:, 0]
    cy = c_pts[:, 1]
    cz = c_pts[:, 2]

    macro_stride = int(terrain_obj.get("macro_stride", 1))
    if macro_stride > 1:
        gw = int(terrain_obj.get("macro_w", map_w))
        gh = int(terrain_obj.get("macro_h", map_h))
        sx = float(terrain_obj.get("macro_scale_x", 1.0))
        sy = float(terrain_obj.get("macro_scale_y", 1.0))
        x0 = -(1.0 / 3.0) * step_x
        y0 = -step_y
        ucx = x0 + (cx - x0) / sx
        ucy = y0 + (cy - y0) / sy
        inv_rows = np.clip(np.rint(ucy / step_y).astype(np.int64), 0, gh - 1)
        rows = (gh - 1) - inv_rows
        odds = (rows & 1).astype(np.float64)
        cols = np.clip(np.rint((ucx - odds * odd_x) / step_x).astype(np.int64), 0, gw - 1)
        bfs_w = gw
        bfs_h = gh
    else:
        inv_rows = np.clip(np.rint(cy / step_y).astype(np.int64), 0, map_h - 1)
        rows = (map_h - 1) - inv_rows
        odds = (rows & 1).astype(np.float64)
        cols = np.clip(np.rint((cx - odds * odd_x) / step_x).astype(np.int64), 0, map_w - 1)
        bfs_w = map_w
        bfs_h = map_h
    lin_idx = rows * bfs_w + cols

    n_cells = bfs_w * bfs_h
    valid = [False] * n_cells
    grid_x = [0.0] * n_cells
    grid_y = [0.0] * n_cells
    grid_z = [-1.0e30] * n_cells
    for k, lx, ly, lz in zip(lin_idx.tolist(), cx.tolist(), cy.tolist(), cz.tolist()):
        if not valid[k] or lz > grid_z[k]:
            valid[k] = True
            grid_x[k] = lx
            grid_y[k] = ly
            grid_z[k] = lz

    sea_thresh = float(ocean_z) + 1.0e-3
    polar_margin = max(2, int(bfs_h * 0.08))
    cand_indices = []
    mode = 'scenic_continent'
    if cel_type == 3:
        mid_all = [
            i for i in range(n_cells)
            if valid[i] and polar_margin <= (i // bfs_w) < (bfs_h - polar_margin)
        ]
        if mid_all:
            sorted_z = sorted((grid_z[i] for i in mid_all), reverse=True)
            cut_idx = min(len(sorted_z) - 1, max(0, len(sorted_z) // 8))
            thresh_e = sorted_z[cut_idx]
            cand_indices = [i for i in mid_all if grid_z[i] >= thresh_e]
            mode = 'europa_terra_closeup'
    elif cel_type == 4:
        titan_margin = max(2, int(bfs_h * 0.14))
        mid_all = [
            i for i in range(n_cells)
            if valid[i] and grid_z[i] > sea_thresh and titan_margin <= (i // bfs_w) < (bfs_h - titan_margin)
        ]
        if mid_all:
            sorted_z = sorted((grid_z[i] for i in mid_all), reverse=True)
            cut_idx = min(len(sorted_z) - 1, max(0, len(sorted_z) // 5))
            thresh_e = sorted_z[cut_idx]
            cand_indices = [i for i in mid_all if grid_z[i] >= thresh_e]
            mode = 'titan_xanadu_closeup'
    elif cel_type == 5:
        pluto_margin = max(2, int(bfs_h * 0.14))
        mid_all = [
            i for i in range(n_cells)
            if valid[i] and grid_z[i] > sea_thresh and pluto_margin <= (i // bfs_w) < (bfs_h - pluto_margin)
        ]
        if mid_all:
            sorted_z = sorted((grid_z[i] for i in mid_all), reverse=True)
            cut_idx = min(len(sorted_z) - 1, max(0, len(sorted_z) // 7))
            thresh_e = sorted_z[cut_idx]
            cand_indices = [i for i in mid_all if grid_z[i] >= thresh_e]
            mode = 'pluto_sputnik_closeup'
    elif cel_type == 6:
        rogue_margin = max(2, int(bfs_h * 0.14))
        mid_oases = [
            i for i in range(n_cells)
            if valid[i] and grid_z[i] > sea_thresh and rogue_margin <= (i // bfs_w) < (bfs_h - rogue_margin)
        ]
        if mid_oases:
            sorted_z = sorted((grid_z[i] for i in mid_oases), reverse=True)
            cut_idx = min(len(sorted_z) - 1, max(0, len(sorted_z) // 6))
            thresh_e = sorted_z[cut_idx]
            cand_indices = [i for i in mid_oases if grid_z[i] >= thresh_e]
            mode = 'rogue_oasis_closeup'
    elif cel_type == 7:
        martian_margin = max(2, int(bfs_h * 0.16))
        mid_tharsis = [
            i for i in range(n_cells)
            if valid[i] and martian_margin <= (i // bfs_w) < (bfs_h - martian_margin)
        ]
        if mid_tharsis:
            sorted_z = sorted((grid_z[i] for i in mid_tharsis), reverse=True)
            cut_idx = min(len(sorted_z) - 1, max(0, len(sorted_z) // 8))
            thresh_e = sorted_z[cut_idx]
            cand_indices = [i for i in mid_tharsis if grid_z[i] >= thresh_e]
            mode = 'martian_tharsis_closeup'
    elif cel_type == 8:
        merc_margin = max(2, int(bfs_h * 0.16))
        mid_merc = [
            i for i in range(n_cells)
            if valid[i] and merc_margin <= (i // bfs_w) < (bfs_h - merc_margin)
        ]
        if mid_merc:
            sorted_z = sorted((grid_z[i] for i in mid_merc), reverse=True)
            cut_idx = min(len(sorted_z) - 1, max(0, len(sorted_z) // 7))
            thresh_e = sorted_z[cut_idx]
            cand_indices = [i for i in mid_merc if grid_z[i] >= thresh_e]
            mode = 'mercurian_ray_closeup'
    elif cel_type == 9:
        sm_margin = max(2, int(bfs_h * 0.16))
        mid_sm = [
            i for i in range(n_cells)
            if valid[i] and sm_margin <= (i // bfs_w) < (bfs_h - sm_margin)
        ]
        if mid_sm:
            sorted_z = sorted((grid_z[i] for i in mid_sm), reverse=True)
            cut_idx = min(len(sorted_z) - 1, max(0, len(sorted_z) // 7))
            thresh_e = sorted_z[cut_idx]
            cand_indices = [i for i in mid_sm if grid_z[i] >= thresh_e]
            mode = 'super_mercurian_megacliff_closeup'
    elif cel_type == 10:
        lv_margin = max(2, int(bfs_h * 0.16))
        near_lava_coast = [
            i for i in range(n_cells)
            if valid[i] and grid_z[i] > sea_thresh
            and lv_margin <= (i // bfs_w) < (bfs_h - lv_margin)
            and abs(grid_z[i] - sea_thresh) <= 55000.0
        ]
        if near_lava_coast:
            cand_indices = near_lava_coast
            mode = 'lava_coast_cataract_closeup'
    elif cel_type == 11:
        vn_margin = max(2, int(bfs_h * 0.16))
        mid_vn = [
            i for i in range(n_cells)
            if valid[i] and vn_margin <= (i // bfs_w) < (bfs_h - vn_margin)
        ]
        if mid_vn:
            sorted_z = sorted((grid_z[i] for i in mid_vn), reverse=True)
            cut_idx = min(len(sorted_z) - 1, max(0, len(sorted_z) // 6))
            thresh_e = sorted_z[cut_idx]
            cand_indices = [i for i in mid_vn if grid_z[i] >= thresh_e]
            mode = 'venusian_tessera_corona_closeup'
    elif cel_type == 12:
        cb_margin = max(2, int(bfs_h * 0.16))
        near_tar_shore = [
            i for i in range(n_cells)
            if valid[i] and grid_z[i] > sea_thresh
            and cb_margin <= (i // bfs_w) < (bfs_h - cb_margin)
            and abs(grid_z[i] - sea_thresh) <= 55000.0
        ]
        if near_tar_shore:
            cand_indices = near_tar_shore
            mode = 'carbon_sic_tar_shore_closeup'
    elif cel_type == 13:
        jv_margin = max(2, int(bfs_h * 0.16))
        mid_jv = [
            i for i in range(n_cells)
            if valid[i] and jv_margin <= (i // bfs_w) < (bfs_h - jv_margin)
        ]
        if mid_jv:
            sorted_z = sorted((grid_z[i] for i in mid_jv), reverse=True)
            cut_idx = min(len(sorted_z) - 1, max(0, len(sorted_z) // 8))
            thresh_e = sorted_z[cut_idx]
            cand_indices = [i for i in mid_jv if grid_z[i] >= thresh_e]
            mode = 'jovian_megastorm_closeup'
    elif cel_type == 14:
        uhj_margin = max(2, int(bfs_h * 0.16))
        mid_uhj = [
            i for i in range(n_cells)
            if valid[i] and uhj_margin <= (i // bfs_w) < (bfs_h - uhj_margin)
        ]
        if mid_uhj:
            sorted_z = sorted((grid_z[i] for i in mid_uhj), reverse=True)
            cut_idx = min(len(sorted_z) - 1, max(0, len(sorted_z) // 6))
            thresh_e = sorted_z[cut_idx]
            cand_indices = [i for i in mid_uhj if grid_z[i] >= thresh_e]
            mode = 'uhj_substellar_terminator_closeup'
    elif cel_type == 15:
        ur_margin = max(2, int(bfs_h * 0.18))
        mid_ur = [
            i for i in range(n_cells)
            if valid[i] and ur_margin <= (i // bfs_w) < (bfs_h - ur_margin)
        ]
        if mid_ur:
            sorted_z = sorted((grid_z[i] for i in mid_ur), reverse=True)
            cut_idx = min(len(sorted_z) - 1, max(0, len(sorted_z) // 8))
            thresh_e = sorted_z[cut_idx]
            cand_indices = [i for i in mid_ur if grid_z[i] >= thresh_e]
            mode = 'uranian_cirrus_vortex_closeup'
    elif cel_type == 16:
        ch_margin = max(2, int(bfs_h * 0.16))
        mid_ch = [
            i for i in range(n_cells)
            if valid[i] and ch_margin <= (i // bfs_w) < (bfs_h - ch_margin)
        ]
        if mid_ch:
            sorted_z = sorted((grid_z[i] for i in mid_ch), reverse=True)
            cut_idx = min(len(sorted_z) - 1, max(0, len(sorted_z) // 7))
            thresh_e = sorted_z[cut_idx]
            cand_indices = [i for i in mid_ch if grid_z[i] >= thresh_e]
            mode = 'chthonian_core_ridge_closeup'
    if not cand_indices and bfs_h > polar_margin * 2 + 4:
        for i in range(n_cells):
            if valid[i] and grid_z[i] > sea_thresh:
                r_i = i // bfs_w
                if polar_margin <= r_i < (bfs_h - polar_margin):
                    cand_indices.append(i)
    if not cand_indices:
        cand_indices = [i for i in range(n_cells) if valid[i] and grid_z[i] > sea_thresh]
        mode = 'largest_continent'
    if not cand_indices:
        valid_indices = [i for i in range(n_cells) if valid[i]]
        if not valid_indices:
            return fallback_center.copy(), {
                'mode': 'bbox_fallback',
                'comp_cells': 0,
                'total_candidates': 0,
                'span_x': 0.0,
                'span_y': 0.0,
            }
        valid_indices.sort(key=lambda i: grid_z[i], reverse=True)
        top_n = max(1, len(valid_indices) // 7)
        cand_indices = valid_indices[:top_n]
        mode = 'highland_fallback'

    is_cand = bytearray(n_cells)
    for i in cand_indices:
        is_cand[i] = 1

    visited = bytearray(n_cells)
    best_comp = []
    best_score = -1.0e30
    best_stats = (0.0, False)

    for start_idx in cand_indices:
        if visited[start_idx]:
            continue
        visited[start_idx] = 1
        stack = [start_idx]
        comp = []
        z_sum = 0.0
        z_sq_sum = 0.0
        touches_edge = False
        while stack:
            cur = stack.pop()
            comp.append(cur)
            zv = grid_z[cur]
            z_sum += zv
            z_sq_sum += zv * zv
            r, c = divmod(cur, bfs_w)
            if c <= 2 or c >= (bfs_w - 3):
                touches_edge = True
            if (r & 1) == 0:
                nbrs = (
                    (c, r - 2), (c, r - 1), (c, r + 1),
                    (c, r + 2), (c - 1, r + 1), (c - 1, r - 1),
                )
            else:
                nbrs = (
                    (c, r - 2), (c + 1, r - 1), (c + 1, r + 1),
                    (c, r + 2), (c, r + 1), (c, r - 1),
                )
            for nc, nr in nbrs:
                if 0 <= nc < bfs_w and 0 <= nr < bfs_h:
                    nidx = nr * bfs_w + nc
                    if is_cand[nidx] and not visited[nidx]:
                        visited[nidx] = 1
                        stack.append(nidx)
        n_c = float(len(comp))
        mean_zc = z_sum / max(n_c, 1.0)
        var_z = max(0.0, (z_sq_sum / max(n_c, 1.0)) - mean_zc * mean_zc)
        std_z = math.sqrt(var_z)
        size_factor = n_c if len(comp) >= 20 else (n_c * 0.25)
        relief_bonus = 1.0 + 2.0 * min(std_z / 50000.0, 2.0)
        if cel_type == 2:
            mean_col = sum(i % bfs_w for i in comp) / max(n_c, 1.0)
            in_dayside = (0.22 * bfs_w <= mean_col <= 0.78 * bfs_w)
            day_weight = 1000.0 if in_dayside else 0.001
            edge_weight = 0.002 if touches_edge else day_weight
        elif cel_type == 3:
            edge_weight = 0.25 if touches_edge else 1.0
        elif cel_type == 4:
            edge_weight = 0.22 if touches_edge else 1.0
        elif cel_type == 5:
            edge_weight = 0.20 if touches_edge else 1.0
        elif cel_type == 6:
            edge_weight = 0.22 if touches_edge else 1.0
        elif cel_type == 7:
            edge_weight = 0.20 if touches_edge else 1.0
        elif cel_type == 8:
            edge_weight = 0.20 if touches_edge else 1.0
        elif cel_type == 9:
            edge_weight = 0.20 if touches_edge else 1.0
        elif cel_type == 10:
            edge_weight = 0.20 if touches_edge else 1.0
        elif cel_type == 11:
            edge_weight = 0.20 if touches_edge else 1.0
        elif cel_type == 12:
            edge_weight = 0.20 if touches_edge else 1.0
        elif cel_type == 13:
            edge_weight = 0.20 if touches_edge else 1.0
        elif cel_type == 14:
            edge_weight = 0.20 if touches_edge else 1.0
        elif cel_type == 15:
            edge_weight = 0.20 if touches_edge else 1.0
        elif cel_type == 16:
            edge_weight = 0.20 if touches_edge else 1.0
        else:
            edge_weight = 0.62 if touches_edge else 1.0
        score = size_factor * relief_bonus * edge_weight
        if score > best_score:
            best_comp = comp
            best_score = score
            best_stats = (std_z, touches_edge)

    if not best_comp:
        return fallback_center.copy(), {
            'mode': 'bbox_fallback',
            'comp_cells': 0,
            'total_candidates': len(cand_indices),
            'span_x': 0.0,
            'span_y': 0.0,
        }

    cnt = float(len(best_comp))
    xs = [grid_x[i] for i in best_comp]
    ys = [grid_y[i] for i in best_comp]
    zs = [grid_z[i] for i in best_comp]
    mean_local = Vector((sum(xs) / cnt, sum(ys) / cnt, sum(zs) / cnt))
    target_world = terrain_obj.matrix_world @ mean_local
    return target_world, {
        'mode': mode,
        'comp_cells': len(best_comp),
        'total_candidates': len(cand_indices),
        'span_x': max(xs) - min(xs),
        'span_y': max(ys) - min(ys),
    }

def _fb04_render_camera_png(
    png_path, target_pos, dist, lens_mm, elev_deg, azim_deg, res_x, res_y, key_energy, fill_energy, clip_diag
):
    scene = bpy.context.scene
    _fb04_select_render_engine(scene)
    scene.render.resolution_x = res_x
    scene.render.resolution_y = res_y
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = 'PNG'
    scene.render.image_settings.color_mode = 'RGBA'

    elev_rad = math.radians(elev_deg)
    azim_rad = math.radians(azim_deg)
    cam_pos = target_pos + Vector((
        dist * math.cos(elev_rad) * math.sin(azim_rad),
        -dist * math.cos(elev_rad) * math.cos(azim_rad),
        dist * math.sin(elev_rad)
    ))

    target_empty = bpy.data.objects.new('__Temp_CamTarget', None)
    target_empty.location = target_pos
    scene.collection.objects.link(target_empty)

    cam_data = bpy.data.cameras.new('__Temp_VerifyCam')
    cam_data.lens       = lens_mm
    cam_data.clip_start = max(1.0, min(clip_diag, dist) * 1e-4)
    cam_data.clip_end   = max(clip_diag, dist) * 12.0
    cam_obj = bpy.data.objects.new('__Temp_VerifyCam', cam_data)
    cam_obj.location = cam_pos
    scene.collection.objects.link(cam_obj)

    track = cam_obj.constraints.new(type='TRACK_TO')
    track.target     = target_empty
    track.track_axis = 'TRACK_NEGATIVE_Z'
    track.up_axis    = 'UP_Y'

    key_data = bpy.data.lights.new('__Temp_KeySun', type='SUN')
    key_data.energy = key_energy
    key_data.color  = (1.0, 0.96, 0.91)
    key_data.angle  = math.radians(2.2)
    key_obj = bpy.data.objects.new('__Temp_KeySun', key_data)
    key_obj.rotation_euler = (math.radians(54.0), 0.0, math.radians(-130.0))
    scene.collection.objects.link(key_obj)

    fill_data = bpy.data.lights.new('__Temp_FillSun', type='SUN')
    fill_data.energy = fill_energy
    fill_data.color  = (0.78, 0.88, 1.0)
    fill_data.angle  = math.radians(12.0)
    fill_obj = bpy.data.objects.new('__Temp_FillSun', fill_data)
    fill_obj.rotation_euler = (math.radians(60.0), 0.0, math.radians(50.0))
    scene.collection.objects.link(fill_obj)

    if scene.world is None:
        scene.world = bpy.data.worlds.new('__Temp_World')
    if bpy.app.version < (5, 0, 0):
        scene.world.use_nodes = True
    bg = scene.world.node_tree.nodes.get('Background')
    if bg is not None:
        bg.inputs[0].default_value = (0.015, 0.020, 0.030, 1.0)
        bg.inputs[1].default_value = 0.55

    abs_png = os.path.abspath(png_path)
    png_dir = os.path.dirname(abs_png)
    if png_dir:
        os.makedirs(png_dir, exist_ok=True)

    prev_cam = scene.camera
    scene.camera = cam_obj
    scene.render.filepath = abs_png
    bpy.ops.render.render(write_still=True)
    scene.camera = prev_cam

    # Clean up temporary verification objects
    for obj_rm in (cam_obj, target_empty, key_obj, fill_obj):
        data_ref = obj_rm.data
        bpy.data.objects.remove(obj_rm, do_unlink=True)
        if isinstance(data_ref, bpy.types.Camera) and data_ref.users == 0:
            bpy.data.cameras.remove(data_ref)
        elif isinstance(data_ref, bpy.types.Light) and data_ref.users == 0:
            bpy.data.lights.remove(data_ref)

def _fb04_render_verification_png(terrain_obj, png_path, cfg_dict):
    _, _, center, diag = _fb04_compute_world_bbox(terrain_obj)
    dist = diag * cfg_dict['dist_factor']
    _fb04_render_camera_png(
        png_path, center, dist,
        cfg_dict['lens_mm'], cfg_dict['elev_deg'], cfg_dict['azim_deg'],
        cfg_dict['res_x'], cfg_dict['res_y'],
        cfg_dict['key_energy'], cfg_dict['fill_energy'], diag
    )
    return dist, diag

def _fb04_render_closeup_png(terrain_obj, png_path, target_pos, overview_dist, scene_diag, render_cfg, closeup_cfg):
    closeup_dist = overview_dist * closeup_cfg['dist_scale']
    _fb04_render_camera_png(
        png_path, target_pos, closeup_dist,
        closeup_cfg['lens_mm'], closeup_cfg['elev_deg'], closeup_cfg['azim_deg'],
        render_cfg['res_x'], render_cfg['res_y'],
        render_cfg['key_energy'], render_cfg['fill_energy'], scene_diag
    )
    return closeup_dist

def fb04_solidify_and_export():
    TERRAIN_NAME  = ")PY";
    c_sys_append_py_escaped_path(out_py_script, C_SYS_TERRAIN_OBJECT_NAME);
    out_py_script += "\"\n    CRUST_MAT     = \"";
    c_sys_append_py_escaped_path(out_py_script, dio_cfg.crust_material_name);
    out_py_script += "\"\n    CRUST_RGBA    = (";
    out_py_script += std::to_string(dio_cfg.crust_color_rgba[0]);
    out_py_script += ", ";
    out_py_script += std::to_string(dio_cfg.crust_color_rgba[1]);
    out_py_script += ", ";
    out_py_script += std::to_string(dio_cfg.crust_color_rgba[2]);
    out_py_script += ", ";
    out_py_script += std::to_string(dio_cfg.crust_color_rgba[3]);
    out_py_script += ")\n    CRUST_ROUGH   = ";
    out_py_script += std::to_string(dio_cfg.crust_roughness);
    out_py_script += "\n    MIN_THICK_M   = ";
    out_py_script += std::to_string(dio_cfg.min_crust_thickness_m);
    out_py_script += "\n    SPAN_RATIO    = ";
    out_py_script += std::to_string(dio_cfg.crust_thickness_span_ratio);
    out_py_script += "\n    FLAG_PNG      = ";
    out_py_script += ((cfg.flag_export_verification_images != 0U) ? "True" : "False");
    out_py_script += "\n    FLAG_GLB      = ";
    out_py_script += ((cfg.flag_export_final_glb != 0U) ? "True" : "False");
    out_py_script += "\n    PNG_PATH      = \"";
    c_sys_append_py_escaped_path(
        out_py_script,
        (cfg.flag_export_verification_images != 0U) ? dio_cfg.verification_png_path : ""
    );
    out_py_script += "\"\n    GLB_PATH      = \"";
    c_sys_append_py_escaped_path(
        out_py_script,
        (cfg.flag_export_final_glb != 0U) ? dio_cfg.final_glb_path : ""
    );
    out_py_script += "\"\n    FLAG_OCEAN    = ";
    out_py_script += ((dio_cfg.flag_enable_ocean_plane != 0U) ? "True" : "False");
    out_py_script += "\n    OCEAN_NAME    = \"Planet_Ocean_Surface\"\n    OCEAN_MAT     = \"";
    c_sys_append_py_escaped_path(out_py_script, dio_cfg.ocean_material_name);
    out_py_script += "\"\n    OCEAN_LEVEL_Z = ";
    out_py_script += std::to_string(dio_cfg.ocean_level_m * dio_cfg.ocean_z_scale_multiplier);
    out_py_script += "\n    OCEAN_RGBA    = (";
    out_py_script += std::to_string(dio_cfg.ocean_color_rgba[0]);
    out_py_script += ", ";
    out_py_script += std::to_string(dio_cfg.ocean_color_rgba[1]);
    out_py_script += ", ";
    out_py_script += std::to_string(dio_cfg.ocean_color_rgba[2]);
    out_py_script += ", ";
    out_py_script += std::to_string(dio_cfg.ocean_color_rgba[3]);
    out_py_script += ")\n    OCEAN_ROUGH   = ";
    out_py_script += std::to_string(dio_cfg.ocean_roughness);
    out_py_script += "\n    OCEAN_IOR     = ";
    out_py_script += std::to_string(dio_cfg.ocean_ior);
    out_py_script += "\n    OCEAN_SPEC_IOR= ";
    out_py_script += std::to_string(dio_cfg.ocean_specular_ior);
    out_py_script += "\n    RENDER_CFG    = {\n"
                     "        'res_x': ";
    out_py_script += std::to_string(dio_cfg.render_res_x);
    out_py_script += ",\n        'res_y': ";
    out_py_script += std::to_string(dio_cfg.render_res_y);
    out_py_script += ",\n        'lens_mm': ";
    out_py_script += std::to_string(dio_cfg.cam_lens_mm);
    out_py_script += ",\n        'elev_deg': ";
    out_py_script += std::to_string(dio_cfg.cam_elevation_deg);
    out_py_script += ",\n        'azim_deg': ";
    out_py_script += std::to_string(dio_cfg.cam_azimuth_deg);
    out_py_script += ",\n        'dist_factor': ";
    out_py_script += std::to_string(dio_cfg.cam_distance_factor);
    out_py_script += ",\n        'key_energy': ";
    out_py_script += std::to_string(dio_cfg.key_sun_energy);
    out_py_script += ",\n        'fill_energy': ";
    out_py_script += std::to_string(dio_cfg.fill_sun_energy);
    out_py_script += "\n    }\n";
    out_py_script += "    MAP_W         = ";
    out_py_script += std::to_string(cfg.map_width);
    out_py_script += "\n    MAP_H         = ";
    out_py_script += std::to_string(cfg.map_height);
    out_py_script += "\n    CEL_TYPE      = ";
    out_py_script += std::to_string(static_cast<unsigned>(cfg.celestial_type));
    out_py_script += "\n    STEP_X_M      = ";
    out_py_script += std::to_string(dio_cfg.col_step_x_m);
    out_py_script += ".0\n    STEP_Y_M      = ";
    out_py_script += std::to_string(dio_cfg.row_step_y_m);
    out_py_script += ".0\n    ODD_Y_M       = ";
    out_py_script += std::to_string(dio_cfg.odd_col_offset_y_m);
    out_py_script += ".0\n    ODD_X_M       = ";
    out_py_script += std::to_string(dio_cfg.odd_row_offset_x_m);
    out_py_script += ".0\n    FLAG_ODDR     = ";
    out_py_script += ((dio_cfg.flag_oddr_layout != 0U) ? "True" : "False");
    out_py_script += "\n    FLAG_SINGLE_WEBP = ";
    out_py_script += ((dio_cfg.flag_single_webp_glb != 0U) ? "True" : "False");
    out_py_script += "\n    FLAG_PEDESTAL = ";
    out_py_script += ((dio_cfg.flag_enable_pedestal != 0U) ? "True" : "False");
    out_py_script += "\n    FLAG_OCEAN_SKIRT = ";
    out_py_script += ((dio_cfg.flag_enable_ocean_skirt != 0U) ? "True" : "False");
    out_py_script += "\n    CENTER_GROUP  = \"";
    c_sys_append_py_escaped_path(out_py_script, C_SYS_CENTER_VGROUP_NAME);
    out_py_script += "\"\n    FLAG_CLOSEUP  = ";
    out_py_script += ((cfg.flag_export_verification_images != 0U && dio_cfg.flag_enable_closeup_png != 0U) ? "True" : "False");
    out_py_script += "\n    CLOSEUP_PATH  = \"";
    c_sys_append_py_escaped_path(
        out_py_script,
        (cfg.flag_export_verification_images != 0U && dio_cfg.flag_enable_closeup_png != 0U)
            ? dio_cfg.closeup_png_path
            : ""
    );
    out_py_script += "\"\n    CLOSEUP_CFG   = {\n"
                     "        'lens_mm': ";
    out_py_script += std::to_string(dio_cfg.closeup_cam_lens_mm);
    out_py_script += ",\n        'elev_deg': ";
    out_py_script += std::to_string(dio_cfg.closeup_cam_elevation_deg);
    out_py_script += ",\n        'azim_deg': ";
    out_py_script += std::to_string(dio_cfg.closeup_cam_azimuth_deg);
    out_py_script += ",\n        'dist_scale': ";
    out_py_script += std::to_string(dio_cfg.closeup_dist_scale);
    out_py_script += "\n    }\n";

    out_py_script += R"PY(
    terrain_obj = bpy.data.objects.get(TERRAIN_NAME)
    if terrain_obj is None or terrain_obj.type != 'MESH':
        raise RuntimeError(f"Textured terrain object not found: {TERRAIN_NAME}")

    mesh = terrain_obj.data
    v_cnt = len(mesh.vertices)
    if v_cnt == 0:
        raise RuntimeError(f"Terrain mesh has 0 vertices: {TERRAIN_NAME}")

    co_flat = np.empty(v_cnt * 3, dtype=np.float64)
    mesh.vertices.foreach_get('co', co_flat)
    pts = co_flat.reshape((v_cnt, 3))
    xy_span_x = float(pts[:, 0].max() - pts[:, 0].min())
    xy_span_y = float(pts[:, 1].max() - pts[:, 1].min())
    xy_diag = math.hypot(xy_span_x, xy_span_y)
    min_z = float(pts[:, 2].min())

    closeup_target = None
    closeup_stats = None
    if FLAG_PNG and FLAG_CLOSEUP and CLOSEUP_PATH:
        _, _, bbox_center_w, _ = _fb04_compute_world_bbox(terrain_obj)
        closeup_target, closeup_stats = _fb04_find_largest_continent_target(
            terrain_obj, pts, MAP_W, MAP_H, STEP_X_M, STEP_Y_M, ODD_Y_M,
            CENTER_GROUP, OCEAN_LEVEL_Z, bbox_center_w, ODD_X_M, FLAG_ODDR, CEL_TYPE
        )

    def _fb04_audit_mesh_topology(bm_in):
        nm_edges = sum(1 for e in bm_in.edges if len(e.link_faces) > 2 or len(e.link_faces) == 0)
        b_edges = [e for e in bm_in.edges if len(e.link_faces) == 1]
        b_adj = {}
        for e in b_edges:
            v0, v1 = e.verts[0], e.verts[1]
            b_adj.setdefault(v0, []).append(v1)
            b_adj.setdefault(v1, []).append(v0)
        pinch_verts = sum(1 for nbrs in b_adj.values() if len(nbrs) != 2)
        visited_b = set()
        loop_cnt = 0
        for sv in b_adj.keys():
            if sv in visited_b:
                continue
            loop_cnt += 1
            st = [sv]
            visited_b.add(sv)
            while st:
                cv = st.pop()
                for nv in b_adj.get(cv, ()):
                    if nv not in visited_b:
                        visited_b.add(nv)
                        st.append(nv)
        face_sigs = {frozenset(v.index for v in f.verts) for f in bm_in.faces}
        dup_faces = len(bm_in.faces) - len(face_sigs)
        return nm_edges, len(b_edges), loop_cnt, pinch_verts, dup_faces

    side_faces = []
    bottom_face_count = 0
    base_z = min_z
    if FLAG_PEDESTAL:
        # 1. Register dark matte crust material in slot 1 (preserving slot 0 terrain surface)
        crust_mat = _fb04_build_crust_material(CRUST_MAT, CRUST_RGBA, CRUST_ROUGH)
        while len(mesh.materials) < 1:
            mesh.materials.append(None)
        if len(mesh.materials) == 1:
            mesh.materials.append(crust_mat)
        else:
            mesh.materials[1] = crust_mat

        # 2. Compute dynamic pedestal base_z strictly deeper than deepest seabed trench
        crust_thickness = max(MIN_THICK_M, xy_diag * SPAN_RATIO)
        base_z = min_z - crust_thickness

        # 3. Extrude boundary edges down to base_z and fill closed bottom edge loop directly
        bm = bmesh.new()
        bm.from_mesh(mesh)
        bm.verts.ensure_lookup_table()
        bm.edges.ensure_lookup_table()
        bm.faces.ensure_lookup_table()

        boundary_edges = [e for e in bm.edges if e.is_boundary]
        if not boundary_edges:
            bm.free()
            raise RuntimeError("No outer boundary edges found for diorama extrusion")

        ret = bmesh.ops.extrude_edge_only(bm, edges=boundary_edges)
        extruded_verts = [g for g in ret['geom'] if isinstance(g, bmesh.types.BMVert)]
        side_faces     = [g for g in ret['geom'] if isinstance(g, bmesh.types.BMFace)]
        extruded_set   = set(extruded_verts)

        for v in extruded_verts:
            v.co.z = base_z

        bottom_edges = [
            g for g in ret['geom']
            if isinstance(g, bmesh.types.BMEdge) and (g.verts[0] in extruded_set) and (g.verts[1] in extruded_set)
        ]

        uv_layer = bm.loops.layers.uv.active
        for f in side_faces:
            f.material_index = 1
            f.smooth = False
            if uv_layer is not None:
                for loop in f.loops:
                    loop[uv_layer].uv = (0.0, 0.0)

        # Close bottom perimeter directly along staggered hex loop (no 4-corner rectangle)
        bottom_loops = _fb04_extract_closed_loops_from_edges(bottom_edges)
        bottom_faces = []
        for ring in bottom_loops:
            try:
                bf = bm.faces.new(ring)
                bottom_faces.append(bf)
            except ValueError:
                cap_res = bmesh.ops.contextual_create(bm, geom=ring)
                for item in cap_res.get('faces', []):
                    bottom_faces.append(item)

        for bf in bottom_faces:
            bf.material_index = 1
            bf.smooth = False
            if uv_layer is not None:
                for loop in bf.loops:
                    loop[uv_layer].uv = (0.0, 0.0)

        if bottom_faces:
            tri_res = bmesh.ops.triangulate(bm, faces=bottom_faces, quad_method='BEAUTY', ngon_method='BEAUTY')
            bottom_tris = tri_res.get('faces', bottom_faces)
        else:
            bottom_tris = []
        for bf in bottom_tris:
            bf.material_index = 1
            bf.smooth = False
            if uv_layer is not None:
                for loop in bf.loops:
                    loop[uv_layer].uv = (0.0, 0.0)
        bottom_face_count = len(bottom_tris)

        # Recalculate outward normals over the complete gap-free solid mesh
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        audit_nm, audit_be, audit_bl, audit_pinch, audit_dup = _fb04_audit_mesh_topology(bm)
        bm.to_mesh(mesh)
        bm.free()
        mesh.update()
    else:
        # Open-sheet mode: preserve top-surface mesh 100% untouched (read-only audit only)
        bm_audit = bmesh.new()
        try:
            bm_audit.from_mesh(mesh)
            bm_audit.verts.ensure_lookup_table()
            bm_audit.edges.ensure_lookup_table()
            bm_audit.faces.ensure_lookup_table()
            audit_nm, audit_be, audit_bl, audit_pinch, audit_dup = _fb04_audit_mesh_topology(bm_audit)
            bad_mat_polys = sum(1 for f in bm_audit.faces if f.material_index != 0)
        finally:
            bm_audit.free()
        if (audit_nm != 0 or audit_dup != 0 or audit_bl != 1 or audit_pinch != 0 or
                audit_be <= 0 or len(mesh.materials) != 1 or bad_mat_polys != 0):
            raise RuntimeError(
                f"[C_SYS][04_FB] Open-sheet integrity failed: non_manifold={audit_nm}, "
                f"dup_faces={audit_dup}, boundary_loops={audit_bl}, pinch={audit_pinch}, "
                f"boundary_edges={audit_be}, materials={len(mesh.materials)}, bad_mat_polys={bad_mat_polys}"
            )

    # 3.5 Semi-transparent Ocean Surface (only for fluid-bearing celestials)
    ocean_obj = None
    ocean_created = False
    if FLAG_OCEAN:
        bm_top = bmesh.new()
        bm_top.from_mesh(bpy.data.meshes.get(mesh.name))
        # Use pre-extrude silhouette (all faces whose material_index == 0)
        crust_faces = [f for f in bm_top.faces if f.material_index != 0]
        if crust_faces:
            bmesh.ops.delete(bm_top, geom=crust_faces, context='FACES')
        unused_verts = [v for v in bm_top.verts if not v.link_faces]
        if unused_verts:
            bmesh.ops.delete(bm_top, geom=unused_verts, context='VERTS')
        bm_top.verts.ensure_lookup_table()
        bm_top.edges.ensure_lookup_table()
        bm_top.faces.ensure_lookup_table()

        ocean_z = float(OCEAN_LEVEL_Z) - 0.5
        rim_layer = bm_top.edges.layers.int.new('__rim_edge')
        for e in bm_top.edges:
            e[rim_layer] = 1 if e.is_boundary else 0

        # Prune strictly inland vertices/faces far above sea level to keep ocean mesh clean
        inland_faces = [f for f in bm_top.faces if all(v.co.z > ocean_z + 500.0 for v in f.verts)]
        if inland_faces:
            bmesh.ops.delete(bm_top, geom=inland_faces, context='FACES')
        unused_verts = [v for v in bm_top.verts if not v.link_faces]
        if unused_verts:
            bmesh.ops.delete(bm_top, geom=unused_verts, context='VERTS')
        bm_top.verts.ensure_lookup_table()
        bm_top.edges.ensure_lookup_table()
        bm_top.faces.ensure_lookup_table()

        orig_z = {v.index: float(v.co.z) for v in bm_top.verts}
        ocean_bound_edges = [e for e in bm_top.edges if e[rim_layer] == 1]

        for v in bm_top.verts:
            v.co.z = ocean_z

        if FLAG_OCEAN_SKIRT:
            bot_vmap = {}
            for e in ocean_bound_edges:
                v0, v1 = e.verts[0], e.verts[1]
                z0 = orig_z.get(v0.index, ocean_z)
                z1 = orig_z.get(v1.index, ocean_z)
                sub0 = (z0 < ocean_z - 5.0)
                sub1 = (z1 < ocean_z - 5.0)
                if not (sub0 or sub1):
                    continue
                if sub0 and v0.index not in bot_vmap:
                    bot_vmap[v0.index] = bm_top.verts.new((v0.co.x, v0.co.y, z0))
                if sub1 and v1.index not in bot_vmap:
                    bot_vmap[v1.index] = bm_top.verts.new((v1.co.x, v1.co.y, z1))
                if sub0 and sub1:
                    try:
                        bm_top.faces.new((v0, v1, bot_vmap[v1.index], bot_vmap[v0.index]))
                    except ValueError:
                        pass
                elif sub0:
                    try:
                        bm_top.faces.new((v0, v1, bot_vmap[v0.index]))
                    except ValueError:
                        pass
                else:
                    try:
                        bm_top.faces.new((v0, v1, bot_vmap[v1.index]))
                    except ValueError:
                        pass

        bmesh.ops.remove_doubles(bm_top, verts=bm_top.verts, dist=1.0)
        if FLAG_OCEAN_SKIRT:
            bmesh.ops.recalc_face_normals(bm_top, faces=bm_top.faces)
            for f in bm_top.faces:
                is_top = all(abs(v.co.z - ocean_z) < 0.05 for v in f.verts)
                if is_top and f.normal.z < 0.0:
                    f.normal_flip()
        else:
            bm_top.normal_update()
            for f in bm_top.faces:
                if f.normal.z < 0.0:
                    f.normal_flip()
            ocean_nm = sum(1 for e in bm_top.edges if len(e.link_faces) > 2 or len(e.link_faces) == 0)
            if ocean_nm != 0:
                bm_top.free()
                raise RuntimeError(f"[C_SYS][04_FB] Ocean open-sheet non-manifold edges detected: {ocean_nm}")
        ocean_mesh = bpy.data.meshes.new(OCEAN_NAME)
        bm_top.to_mesh(ocean_mesh)
        bm_top.free()
        ocean_mesh.validate(verbose=False)
        ocean_mesh.polygons.foreach_set('use_smooth', [True] * len(ocean_mesh.polygons))
        ocean_mesh.update()

        ocean_mat = _fb04_build_ocean_material(OCEAN_MAT, OCEAN_RGBA, OCEAN_ROUGH, OCEAN_IOR, OCEAN_SPEC_IOR, use_blended=(CEL_TYPE in (2, 4, 6)))
        ocean_mesh.materials.append(ocean_mat)
        ocean_obj = bpy.data.objects.new(OCEAN_NAME, ocean_mesh)
        linked = False
        for coll in terrain_obj.users_collection:
            coll.objects.link(ocean_obj)
            linked = True
        if not linked:
            bpy.context.scene.collection.objects.link(ocean_obj)
        ocean_created = True

    # 4. Verification overhead perspective PNG render
    if FLAG_PNG:
        overview_dist, scene_diag = _fb04_render_verification_png(terrain_obj, PNG_PATH, RENDER_CFG)
        print(f"[C_SYS][04_FB] Rendered verification PNG: {os.path.abspath(PNG_PATH)}")
        if FLAG_CLOSEUP and CLOSEUP_PATH and closeup_target is not None:
            closeup_dist = _fb04_render_closeup_png(
                terrain_obj, CLOSEUP_PATH, closeup_target,
                overview_dist, scene_diag, RENDER_CFG, CLOSEUP_CFG
            )
            print(
                f"[C_SYS][04_FB] Rendered closeup PNG: {os.path.abspath(CLOSEUP_PATH)} "
                f"(mode={closeup_stats['mode']}, cells={closeup_stats['comp_cells']}/{closeup_stats['total_candidates']}, "
                f"dist={closeup_dist:.0f}m, target=({closeup_target.x:.1f}, {closeup_target.y:.1f}, {closeup_target.z:.1f}), "
                f"span=({closeup_stats['span_x'] / 1000.0:.0f}km x {closeup_stats['span_y'] / 1000.0:.0f}km))"
            )

    # 5. Production binary glTF (.glb) export (selection-only for clean artifact)
    if FLAG_GLB:
        abs_glb = os.path.abspath(GLB_PATH)
        glb_dir = os.path.dirname(abs_glb)
        if glb_dir:
            os.makedirs(glb_dir, exist_ok=True)
        terrain_mat = mesh.materials[0] if len(mesh.materials) > 0 else None
        saved_rough_links = []
        saved_rough_val = None
        rough_in = None
        if FLAG_SINGLE_WEBP and terrain_mat is not None and terrain_mat.node_tree is not None:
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

            allowed_props = set(bpy.ops.export_scene.gltf.get_rna_type().properties.keys())
            export_kwargs = {
                'filepath': abs_glb,
                'export_format': 'GLB',
                'use_selection': True,
                'export_materials': 'EXPORT',
                'export_normals': True,
            }
            if FLAG_SINGLE_WEBP:
                export_kwargs['export_image_format'] = 'WEBP'
            filtered_kwargs = {k: v for k, v in export_kwargs.items() if k in allowed_props}
            bpy.ops.export_scene.gltf(**filtered_kwargs)
        finally:
            if terrain_mat is not None and terrain_mat.node_tree is not None and rough_in is not None:
                for from_sock, to_sock in saved_rough_links:
                    terrain_mat.node_tree.links.new(from_sock, to_sock)
                if saved_rough_val is not None:
                    rough_in.default_value = saved_rough_val

        if FLAG_SINGLE_WEBP:
            with open(abs_glb, 'rb') as f_glb:
                magic, _, glb_len = struct.unpack('<4sII', f_glb.read(12))
                if magic != b'glTF':
                    raise RuntimeError(f"[C_SYS][04_FB] Invalid glTF binary: {abs_glb}")
                jlen, jtype = struct.unpack('<I4s', f_glb.read(8))
                if jtype != b'JSON':
                    raise RuntimeError(f"[C_SYS][04_FB] Missing JSON chunk in GLB: {abs_glb}")
                g = json.loads(f_glb.read(jlen))
            imgs = g.get('images', [])
            mimes = [im.get('mimeType', '?') for im in imgs]
            if len(imgs) != 1 or imgs[0].get('mimeType') != 'image/webp':
                raise RuntimeError(f"[C_SYS][04_FB] Single-WebP GLB contract violated: images={len(imgs)}, mimes={mimes}")
            print(f"[C_SYS][04_FB] Verified Single-WebP GLB: {abs_glb} ({glb_len} bytes, images=1, mime={mimes[0]})")
        else:
            print(f"[C_SYS][04_FB] Exported diorama GLB: {abs_glb}")

    print(
        f"[C_SYS][04_FB] Diorama complete: pedestal_enabled={FLAG_PEDESTAL}, ocean_skirt_enabled={FLAG_OCEAN_SKIRT}, "
        f"materials={len(mesh.materials)}, non_manifold={audit_nm}, boundary_edges={audit_be}, "
        f"boundary_loops={audit_bl}, duplicate_faces={audit_dup}, side_faces={len(side_faces)}, "
        f"bottom_faces={bottom_face_count}, ocean_plane_created={ocean_created}, base_z={base_z:.1f}m"
    )

fb04_solidify_and_export()
)PY";

    return PASS_BLD_PIPELINE_SUCCESS;
}

#endif // C_SYSTEM_FB_04_FB_DIORAMA_EXPORT_HPP
