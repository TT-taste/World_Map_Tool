// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef E_SYSTEM_FB_02_FB_LOD_RENDER_PREVIEW_HPP
#define E_SYSTEM_FB_02_FB_LOD_RENDER_PREVIEW_HPP

// ============================================================================
// E_system スケールダウン後俯瞰＆クローズアップ検証撮影機能ブロック: 02_FB_lod_render_preview
// 仕様書: src/E_system/01_FB_docs/02_FB_lod_render_preview.md
// 責務:
//   - 【ステップ 2】01_FB でテクスチャ＆空間スケールダウン完了済みのモデルに対し、
//     C_system (04_FB_diorama_export) と同等仕様の俯瞰 PNG (planet_diorama_lod_preview.png)
//     およびクローズアップ PNG (planet_diorama_lod_closeup.png) をレンダリング出力する
//   - 縮小後 BBox 寸法 (数10〜数100単位) に比例したカメラ距離・クリップ範囲・太陽光照明を設定し、
//     クリップ切れや照明破綻なく全16天体の視覚検証を可能にする
//   - 撮影用カメラ・ライトは撮影完了後ただちにシーンから削除し、後段 GLB へ混入させない
// ============================================================================

#include <cmath>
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

struct LodRenderConfigST {
    const char* output_preview_png_path   = "output/img/planet_diorama_lod_preview.png";
    const char* output_closeup_png_path   = "output/img/planet_diorama_lod_closeup.png";
    double      cam_lens_mm               = 35.0;
    double      cam_elevation_deg         = 54.0;
    double      cam_azimuth_deg           = -8.0;
    double      cam_distance_factor       = 1.12;
    double      closeup_cam_lens_mm       = 48.0;
    double      closeup_cam_elevation_deg = 44.0;
    double      closeup_cam_azimuth_deg   = -10.0;
    double      closeup_dist_scale        = 0.22;
    double      key_sun_energy            = 4.4;
    double      fill_sun_energy           = 0.95;
    uint16_t    render_res_x              = 1920U;
    uint16_t    render_res_y              = 1080U;
};

inline LodRenderConfigST make_default_lod_render_config_e02_fb() noexcept {
    return LodRenderConfigST{};
}

inline LodPipelineDiagCode append_lod_render_preview_script_e02_fb(
    std::string& out_py_script,
    const LodPipelineConfigST& cfg,
    const LodRenderConfigST& render_cfg = make_default_lod_render_config_e02_fb()
) {
    if (!is_valid_lod_pipeline_params_st05(cfg) ||
        render_cfg.render_res_x == 0U || render_cfg.render_res_y == 0U ||
        !std::isfinite(render_cfg.cam_lens_mm) || render_cfg.cam_lens_mm <= 0.0 ||
        !std::isfinite(render_cfg.cam_distance_factor) || render_cfg.cam_distance_factor <= 0.0 ||
        !std::isfinite(render_cfg.closeup_cam_lens_mm) || render_cfg.closeup_cam_lens_mm <= 0.0 ||
        !std::isfinite(render_cfg.closeup_dist_scale) || render_cfg.closeup_dist_scale <= 0.0 ||
        (cfg.flag_export_preview_png != 0U &&
         (render_cfg.output_preview_png_path == nullptr || render_cfg.output_preview_png_path[0] == '\0')) ||
        (cfg.flag_export_closeup_png != 0U &&
         (render_cfg.output_closeup_png_path == nullptr || render_cfg.output_closeup_png_path[0] == '\0'))) {
        return FAIL_LOD_INVALID_PARAMS;
    }

    out_py_script.reserve(out_py_script.size() + 12288U);
    out_py_script += R"PY(# ============================================================================
# [E_SYS][02_FB_lod_render_preview] Scaled-Down Overview & Scenic Closeup Render
# ============================================================================
import bpy
import math
import os
import numpy as np
from mathutils import Vector

def _e02_select_render_engine(scene):
    enum_keys = list(bpy.types.RenderSettings.bl_rna.properties['engine'].enum_items.keys())
    for cand in ('BLENDER_EEVEE_NEXT', 'BLENDER_EEVEE', 'CYCLES'):
        if cand in enum_keys:
            scene.render.engine = cand
            return

def _e02_compute_world_bbox(terrain_obj):
    corners = [terrain_obj.matrix_world @ Vector(c) for c in terrain_obj.bound_box]
    min_co = Vector((min(v.x for v in corners), min(v.y for v in corners), min(v.z for v in corners)))
    max_co = Vector((max(v.x for v in corners), max(v.y for v in corners), max(v.z for v in corners)))
    center = (min_co + max_co) * 0.5
    diag = max((max_co - min_co).length, 1.0)
    return min_co, max_co, center, diag

def _e02_find_scenic_closeup_target(terrain_obj, cel_type, ocean_z_scaled, scale_k, fallback_center, scene_diag):
    mesh = terrain_obj.data
    vcnt = len(mesh.vertices)
    if vcnt == 0:
        return fallback_center.copy(), {'mode': 'bbox_fallback', 'comp_cells': 0, 'total_candidates': 0}

    co_flat = np.empty(vcnt * 3, dtype=np.float64)
    mesh.vertices.foreach_get('co', co_flat)
    pts = co_flat.reshape((vcnt, 3))

    # GLBインポート時はVertexGroupが失われるため、地表スロット(material_index==0)のポリゴン頂点を抽出
    mat0_polys = [p for p in mesh.polygons if p.material_index == 0]
    if mat0_polys:
        top_vidx = np.fromiter(
            {vi for p in mat0_polys for vi in p.vertices},
            dtype=np.int64
        )
        t_pts = pts[top_vidx]
    else:
        t_pts = pts

    if t_pts.shape[0] == 0:
        return fallback_center.copy(), {'mode': 'bbox_fallback', 'comp_cells': 0, 'total_candidates': 0}

    xs = t_pts[:, 0]
    ys = t_pts[:, 1]
    zs = t_pts[:, 2]
    min_x, max_x = float(np.min(xs)), float(np.max(xs))
    min_y, max_y = float(np.min(ys)), float(np.max(ys))
    span_x = max(max_x - min_x, 1e-6)
    span_y = max(max_y - min_y, 1e-6)

    bfs_h = 60
    bfs_w = max(60, min(240, int(round(bfs_h * (span_x / span_y)))))
    cols = np.clip(np.rint(((xs - min_x) / span_x) * (bfs_w - 1)).astype(np.int64), 0, bfs_w - 1)
    inv_rows = np.clip(np.rint(((ys - min_y) / span_y) * (bfs_h - 1)).astype(np.int64), 0, bfs_h - 1)
    rows = (bfs_h - 1) - inv_rows
    lin_idx = rows * bfs_w + cols

    n_cells = bfs_w * bfs_h
    valid = [False] * n_cells
    grid_x = [0.0] * n_cells
    grid_y = [0.0] * n_cells
    grid_z = [-1.0e30] * n_cells
    for lx, px_v, py_v, pz_v in zip(lin_idx.tolist(), xs.tolist(), ys.tolist(), zs.tolist()):
        if not valid[lx] or pz_v > grid_z[lx]:
            valid[lx] = True
            grid_x[lx] = px_v
            grid_y[lx] = py_v
            grid_z[lx] = pz_v

    sea_base = float(ocean_z_scaled) if ocean_z_scaled is not None else 0.0
    sea_thresh = sea_base + max(1.0e-5, scene_diag * 1.0e-5)
    polar_margin = max(2, int(bfs_h * 0.08))
    cand_indices = []
    mode = 'scenic_continent'

    def _top_fraction(margin_ratio, denom, require_above_sea=False):
        m = max(2, int(bfs_h * margin_ratio))
        sub = [
            i for i in range(n_cells)
            if valid[i] and m <= (i // bfs_w) < (bfs_h - m) and (not require_above_sea or grid_z[i] > sea_thresh)
        ]
        if not sub:
            return []
        sz = sorted((grid_z[i] for i in sub), reverse=True)
        cut = sz[min(len(sz) - 1, max(0, len(sz) // denom))]
        return [i for i in sub if grid_z[i] >= cut]

    if cel_type == 3:
        cand_indices, mode = _top_fraction(0.08, 8), 'europa_terra_closeup'
    elif cel_type == 4:
        cand_indices, mode = _top_fraction(0.14, 5, True), 'titan_xanadu_closeup'
    elif cel_type == 5:
        cand_indices, mode = _top_fraction(0.14, 7, True), 'pluto_sputnik_closeup'
    elif cel_type == 6:
        cand_indices, mode = _top_fraction(0.14, 6, True), 'rogue_oasis_closeup'
    elif cel_type == 7:
        cand_indices, mode = _top_fraction(0.16, 8), 'martian_tharsis_closeup'
    elif cel_type == 8:
        cand_indices, mode = _top_fraction(0.16, 7), 'mercurian_ray_closeup'
    elif cel_type == 9:
        cand_indices, mode = _top_fraction(0.16, 7), 'super_mercurian_megacliff_closeup'
    elif cel_type in (10, 12):
        sh_margin = max(2, int(bfs_h * 0.16))
        shore_band = max(1.0e-4, 55000.0 * scale_k)
        near_shore = [
            i for i in range(n_cells)
            if valid[i] and grid_z[i] > sea_thresh
            and sh_margin <= (i // bfs_w) < (bfs_h - sh_margin)
            and abs(grid_z[i] - sea_thresh) <= shore_band
        ]
        if near_shore:
            cand_indices = near_shore
            mode = 'lava_coast_cataract_closeup' if cel_type == 10 else 'carbon_sic_tar_shore_closeup'
    elif cel_type == 11:
        cand_indices, mode = _top_fraction(0.16, 6), 'venusian_tessera_corona_closeup'
    elif cel_type == 13:
        cand_indices, mode = _top_fraction(0.16, 8), 'jovian_megastorm_closeup'
    elif cel_type == 14:
        cand_indices, mode = _top_fraction(0.16, 6), 'uhj_substellar_terminator_closeup'
    elif cel_type == 15:
        cand_indices, mode = _top_fraction(0.18, 8), 'uranian_cirrus_vortex_closeup'
    elif cel_type == 16:
        cand_indices, mode = _top_fraction(0.16, 7), 'chthonian_core_ridge_closeup'

    if not cand_indices:
        cand_indices = [
            i for i in range(n_cells)
            if valid[i] and grid_z[i] > sea_thresh and polar_margin <= (i // bfs_w) < (bfs_h - polar_margin)
        ]
    if not cand_indices:
        cand_indices = [i for i in range(n_cells) if valid[i] and grid_z[i] > sea_thresh]
        mode = 'largest_continent'
    if not cand_indices:
        cand_indices = _top_fraction(0.05, 7, False)
        mode = 'highland_fallback'
    if not cand_indices:
        return fallback_center.copy(), {'mode': 'bbox_fallback', 'comp_cells': 0, 'total_candidates': 0}

    is_cand = bytearray(n_cells)
    for i in cand_indices:
        is_cand[i] = 1
    visited = bytearray(n_cells)
    best_comp = []
    best_score = -1.0e30
    z_relief_norm = max(1.0e-4, 50000.0 * scale_k)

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
            for dc, dr in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nc, nr = c + dc, r + dr
                if 0 <= nc < bfs_w and 0 <= nr < bfs_h:
                    nidx = nr * bfs_w + nc
                    if is_cand[nidx] and not visited[nidx]:
                        visited[nidx] = 1
                        stack.append(nidx)
        n_c = float(len(comp))
        mean_zc = z_sum / max(n_c, 1.0)
        std_z = math.sqrt(max(0.0, (z_sq_sum / max(n_c, 1.0)) - mean_zc * mean_zc))
        size_factor = n_c if len(comp) >= 8 else (n_c * 0.25)
        relief_bonus = 1.0 + 2.0 * min(std_z / z_relief_norm, 2.0)
        if cel_type == 2:
            mean_col = sum(i % bfs_w for i in comp) / max(n_c, 1.0)
            day_w = 1000.0 if (0.22 * bfs_w <= mean_col <= 0.78 * bfs_w) else 0.001
            edge_w = 0.002 if touches_edge else day_w
        elif cel_type >= 3:
            edge_w = 0.22 if touches_edge else 1.0
        else:
            edge_w = 0.62 if touches_edge else 1.0
        score = size_factor * relief_bonus * edge_w
        if score > best_score:
            best_score = score
            best_comp = comp

    if not best_comp:
        return fallback_center.copy(), {'mode': 'bbox_fallback', 'comp_cells': 0, 'total_candidates': len(cand_indices)}

    cnt = float(len(best_comp))
    mean_local = Vector((
        sum(grid_x[i] for i in best_comp) / cnt,
        sum(grid_y[i] for i in best_comp) / cnt,
        sum(grid_z[i] for i in best_comp) / cnt,
    ))
    return terrain_obj.matrix_world @ mean_local, {
        'mode': mode,
        'comp_cells': len(best_comp),
        'total_candidates': len(cand_indices),
    }

def _e02_render_camera_png(
    png_path, target_pos, dist, lens_mm, elev_deg, azim_deg, res_x, res_y, key_energy, fill_energy, clip_diag
):
    scene = bpy.context.scene
    _e02_select_render_engine(scene)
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
        dist * math.sin(elev_rad),
    ))

    target_empty = bpy.data.objects.new('__Temp_LOD_Target', None)
    target_empty.location = target_pos
    scene.collection.objects.link(target_empty)

    cam_data = bpy.data.cameras.new('__Temp_LOD_Cam')
    cam_data.lens = lens_mm
    cam_data.clip_start = max(1.0e-3, min(clip_diag, dist) * 1.0e-4)
    cam_data.clip_end = max(100.0, max(clip_diag, dist) * 20.0)
    cam_obj = bpy.data.objects.new('__Temp_LOD_Cam', cam_data)
    cam_obj.location = cam_pos
    scene.collection.objects.link(cam_obj)

    track = cam_obj.constraints.new(type='TRACK_TO')
    track.target = target_empty
    track.track_axis = 'TRACK_NEGATIVE_Z'
    track.up_axis = 'UP_Y'

    key_data = bpy.data.lights.new('__Temp_LOD_KeySun', type='SUN')
    key_data.energy = key_energy
    key_data.color = (1.0, 0.96, 0.91)
    key_data.angle = math.radians(2.2)
    key_obj = bpy.data.objects.new('__Temp_LOD_KeySun', key_data)
    key_obj.rotation_euler = (math.radians(54.0), 0.0, math.radians(-130.0))
    scene.collection.objects.link(key_obj)

    fill_data = bpy.data.lights.new('__Temp_LOD_FillSun', type='SUN')
    fill_data.energy = fill_energy
    fill_data.color = (0.78, 0.88, 1.0)
    fill_data.angle = math.radians(12.0)
    fill_obj = bpy.data.objects.new('__Temp_LOD_FillSun', fill_data)
    fill_obj.rotation_euler = (math.radians(60.0), 0.0, math.radians(50.0))
    scene.collection.objects.link(fill_obj)

    if scene.world is None:
        scene.world = bpy.data.worlds.new('__Temp_LOD_World')
    if bpy.app.version < (5, 0, 0):
        scene.world.use_nodes = True
    bg = scene.world.node_tree.nodes.get('Background')
    if bg is not None:
        bg.inputs[0].default_value = (0.015, 0.020, 0.030, 1.0)
        bg.inputs[1].default_value = 0.55

    abs_png = os.path.abspath(png_path)
    if os.path.dirname(abs_png):
        os.makedirs(os.path.dirname(abs_png), exist_ok=True)
    prev_cam = scene.camera
    scene.camera = cam_obj
    scene.render.filepath = abs_png
    bpy.ops.render.render(write_still=True)
    scene.camera = prev_cam

    for obj_rm in (cam_obj, target_empty, key_obj, fill_obj):
        dref = obj_rm.data
        bpy.data.objects.remove(obj_rm, do_unlink=True)
        if isinstance(dref, bpy.types.Camera) and dref.users == 0:
            bpy.data.cameras.remove(dref)
        elif isinstance(dref, bpy.types.Light) and dref.users == 0:
            bpy.data.lights.remove(dref)

def fb_e02_render_lod_views(state):
    FLAG_PREVIEW = )PY";
    out_py_script += ((cfg.flag_export_preview_png != 0U) ? "True" : "False");
    out_py_script += "\n    FLAG_CLOSEUP = ";
    out_py_script += ((cfg.flag_export_closeup_png != 0U) ? "True" : "False");
    out_py_script += "\n    PREVIEW_PATH = \"";
    e_sys_append_py_escaped_path(out_py_script, (cfg.flag_export_preview_png != 0U) ? render_cfg.output_preview_png_path : "");
    out_py_script += "\"\n    CLOSEUP_PATH = \"";
    e_sys_append_py_escaped_path(out_py_script, (cfg.flag_export_closeup_png != 0U) ? render_cfg.output_closeup_png_path : "");
    out_py_script += "\"\n    CEL_TYPE     = ";
    out_py_script += std::to_string(static_cast<unsigned>(cfg.celestial_type));
    out_py_script += "\n    RES_X        = ";
    out_py_script += std::to_string(render_cfg.render_res_x);
    out_py_script += "\n    RES_Y        = ";
    out_py_script += std::to_string(render_cfg.render_res_y);
    out_py_script += "\n    OV_LENS_MM   = ";
    out_py_script += e_sys_format_f64(render_cfg.cam_lens_mm);
    out_py_script += "\n    OV_ELEV_DEG  = ";
    out_py_script += e_sys_format_f64(render_cfg.cam_elevation_deg);
    out_py_script += "\n    OV_AZIM_DEG  = ";
    out_py_script += e_sys_format_f64(render_cfg.cam_azimuth_deg);
    out_py_script += "\n    OV_DIST_FAC  = ";
    out_py_script += e_sys_format_f64(render_cfg.cam_distance_factor);
    out_py_script += "\n    CU_LENS_MM   = ";
    out_py_script += e_sys_format_f64(render_cfg.closeup_cam_lens_mm);
    out_py_script += "\n    CU_ELEV_DEG  = ";
    out_py_script += e_sys_format_f64(render_cfg.closeup_cam_elevation_deg);
    out_py_script += "\n    CU_AZIM_DEG  = ";
    out_py_script += e_sys_format_f64(render_cfg.closeup_cam_azimuth_deg);
    out_py_script += "\n    CU_DIST_FAC  = ";
    out_py_script += e_sys_format_f64(render_cfg.closeup_dist_scale);
    out_py_script += "\n    KEY_ENERGY   = ";
    out_py_script += e_sys_format_f64(render_cfg.key_sun_energy);
    out_py_script += "\n    FILL_ENERGY  = ";
    out_py_script += e_sys_format_f64(render_cfg.fill_sun_energy);
    out_py_script += "\n";

    out_py_script += R"PY(
    if not (FLAG_PREVIEW or FLAG_CLOSEUP):
        return

    terrain_obj = state['terrain_obj']
    _, _, center, scene_diag = _e02_compute_world_bbox(terrain_obj)
    overview_dist = scene_diag * OV_DIST_FAC

    if FLAG_PREVIEW and PREVIEW_PATH:
        _e02_render_camera_png(
            PREVIEW_PATH, center, overview_dist,
            OV_LENS_MM, OV_ELEV_DEG, OV_AZIM_DEG,
            RES_X, RES_Y, KEY_ENERGY, FILL_ENERGY, scene_diag
        )
        print(f"[E_SYS][02_FB] Rendered LOD preview PNG: {os.path.abspath(PREVIEW_PATH)} (dist={overview_dist:.2f}u, diag={scene_diag:.2f}u)")

    if FLAG_CLOSEUP and CLOSEUP_PATH:
        target_pos, cu_stats = _e02_find_scenic_closeup_target(
            terrain_obj, CEL_TYPE, state['ocean_z_scaled'], state['scale_k'], center, scene_diag
        )
        closeup_dist = overview_dist * CU_DIST_FAC
        _e02_render_camera_png(
            CLOSEUP_PATH, target_pos, closeup_dist,
            CU_LENS_MM, CU_ELEV_DEG, CU_AZIM_DEG,
            RES_X, RES_Y, KEY_ENERGY, FILL_ENERGY, scene_diag
        )
        print(
            f"[E_SYS][02_FB] Rendered LOD closeup PNG: {os.path.abspath(CLOSEUP_PATH)} "
            f"(mode={cu_stats['mode']}, cells={cu_stats['comp_cells']}/{cu_stats['total_candidates']}, "
            f"dist={closeup_dist:.2f}u, target=({target_pos.x:.2f}, {target_pos.y:.2f}, {target_pos.z:.2f}))"
        )

fb_e02_render_lod_views(E_LOD_STATE)
)PY";

    return PASS_LOD_SUCCESS;
}

#endif // E_SYSTEM_FB_02_FB_LOD_RENDER_PREVIEW_HPP
