// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef C_SYSTEM_FB_03_FB_MATERIAL_TEXTURE_HPP
#define C_SYSTEM_FB_03_FB_MATERIAL_TEXTURE_HPP

// ============================================================================
// C_system マテリアルおよびテクスチャ直結機能ブロック: 03_FB_material_texture
// 仕様書: src/C_system/01_FB_docs/03_FB_material_texture.md
// 責務:
//   - B_system 生成の完成WebPテクスチャ画像を一切の色彩再計算なくそのまま消費
//   - 不変幾何定数・盤面寸法に基づき各六角形セル中心がテクスチャピクセル中心と
//     1対1で一致する奇数列表層オフセット補正付き連続平面UV座標を展開
//   - Principled BSDF の Base Color へ Color、Roughness へ Alpha (CHANNEL_PACKED) を直結
//   - 構築したマテリアルを地形メッシュ表面スロット0へ割り当て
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
// 機能ブロック固有 設定・定数構造体
// ----------------------------------------------------------------------------

struct MaterialTextureConfigST {
    const char* webp_texture_path      = "output/img/planet_texture.webp";
    const char* material_name          = "Mat_Planet_Terrain";
    const char* uv_layer_name          = "UVMap";
    int32_t     col_step_x_m           = HEX_GRID_STEP_X_M;
    int32_t     row_step_y_m           = HEX_GRID_STEP_Y_M;
    int32_t     odd_col_offset_y_m     = 0;
    int32_t     odd_row_offset_x_m     = HEX_GRID_ODD_ROW_OFFSET_X_M;
    double      surface_specular_ior   = 0.35;
    uint16_t    tex_subpixel_scale     = 12U;
    uint16_t    tex_width_override     = 0U;
    uint16_t    tex_height_override    = 0U;
    uint8_t     flag_closest_filter    = 0;
    uint8_t     flag_oddr_layout       = 0;
};

inline MaterialTextureConfigST make_default_material_texture_config_03_fb() noexcept {
    return MaterialTextureConfigST{};
}

// ----------------------------------------------------------------------------
// 機能ブロック エントリーポイント: 03_FB_material_texture
// ----------------------------------------------------------------------------

inline BlenderPipelineDiagCode append_material_texture_script_03_fb(
    std::string& out_py_script,
    const BlenderPipelineConfigST& cfg,
    const MaterialTextureConfigST& mat_cfg = make_default_material_texture_config_03_fb()
) {
    if (cfg.map_width == 0U || cfg.map_height == 0U ||
        mat_cfg.tex_subpixel_scale == 0U ||
        mat_cfg.webp_texture_path == nullptr || mat_cfg.webp_texture_path[0] == '\0' ||
        mat_cfg.material_name == nullptr || mat_cfg.material_name[0] == '\0' ||
        mat_cfg.uv_layer_name == nullptr || mat_cfg.uv_layer_name[0] == '\0' ||
        mat_cfg.col_step_x_m <= 0 || mat_cfg.row_step_y_m <= 0) {
        return FAIL_BLD_TERRAIN_SCRIPT_GEN_ERROR;
    }

    out_py_script.reserve(out_py_script.size() + 4096U);
    out_py_script += R"PY(# ============================================================================
# [C_SYS][03_FB_material_texture] 1:1 Hex-Center UV & WebP PBR Material Wiring
# ============================================================================
import bpy
import os
import numpy as np

def fb03_bind_material_texture():
    MAP_W         = )PY";
    out_py_script += std::to_string(cfg.map_width);
    out_py_script += "\n    MAP_H         = ";
    out_py_script += std::to_string(cfg.map_height);
    out_py_script += "\n    TEX_SCALE     = ";
    out_py_script += std::to_string(mat_cfg.tex_subpixel_scale);
    out_py_script += "\n    STEP_X_M      = ";
    out_py_script += std::to_string(mat_cfg.col_step_x_m);
    out_py_script += ".0\n    STEP_Y_M      = ";
    out_py_script += std::to_string(mat_cfg.row_step_y_m);
    out_py_script += ".0\n    ODD_Y_M       = ";
    out_py_script += std::to_string(mat_cfg.odd_col_offset_y_m);
    out_py_script += ".0\n    ODD_X_M       = ";
    out_py_script += std::to_string(mat_cfg.odd_row_offset_x_m);
    out_py_script += ".0\n    FLAG_ODDR     = ";
    out_py_script += ((mat_cfg.flag_oddr_layout != 0U) ? "True" : "False");
    out_py_script += "\n    TEX_W_OVERRIDE= ";
    out_py_script += std::to_string(mat_cfg.tex_width_override);
    out_py_script += "\n    TEX_H_OVERRIDE= ";
    out_py_script += std::to_string(mat_cfg.tex_height_override);
    out_py_script += "\n    SPECULAR_VAL  = ";
    out_py_script += std::to_string(mat_cfg.surface_specular_ior);
    out_py_script += "\n    TEX_FILTER    = \"";
    out_py_script += ((mat_cfg.flag_closest_filter != 0U) ? "Closest" : "Linear");
    out_py_script += "\"\n    TERRAIN_NAME  = \"";
    out_py_script += C_SYS_TERRAIN_OBJECT_NAME;
    out_py_script += "\"\n    MAT_NAME      = \"";
    c_sys_append_py_escaped_path(out_py_script, mat_cfg.material_name);
    out_py_script += "\"\n    UV_NAME       = \"";
    c_sys_append_py_escaped_path(out_py_script, mat_cfg.uv_layer_name);
    out_py_script += "\"\n    WEBP_PATH     = \"";
    c_sys_append_py_escaped_path(out_py_script, mat_cfg.webp_texture_path);
    out_py_script += "\"\n";

    out_py_script += R"PY(
    terrain_obj = bpy.data.objects.get(TERRAIN_NAME)
    if terrain_obj is None or terrain_obj.type != 'MESH':
        raise RuntimeError(f"Displaced terrain object not found: {TERRAIN_NAME}")
    if not os.path.isfile(WEBP_PATH):
        raise FileNotFoundError(f"Missing finished WebP texture: {WEBP_PATH}")

    mesh = terrain_obj.data
    v_cnt = len(mesh.vertices)
    l_cnt = len(mesh.loops)
    if v_cnt == 0 or l_cnt == 0:
        raise RuntimeError(f"Terrain mesh geometry empty: {TERRAIN_NAME}")

    # Step A: Vectorized planar UV projection (distortion-free 4K mode or legacy 1x1)
    co_flat = np.empty(v_cnt * 3, dtype=np.float64)
    mesh.vertices.foreach_get('co', co_flat)
    pts = co_flat.reshape((v_cnt, 3))

    vert_uv = np.empty((v_cnt, 2), dtype=np.float32)
    vert_uv[:, 0] = (pts[:, 0] / STEP_X_M + (1.0 / 3.0)) / (float(MAP_W) + (1.0 / 6.0))
    vert_uv[:, 1] = (pts[:, 1] / STEP_Y_M + 1.0) / (float(MAP_H) + 1.0)
    uv_mode = "planar_flat_row_stagger"

    loop_verts = np.empty(l_cnt, dtype=np.int32)
    mesh.loops.foreach_get('vertex_index', loop_verts)
    loop_uvs = vert_uv[loop_verts].ravel()

    uv_layer = mesh.uv_layers.get(UV_NAME) or mesh.uv_layers.new(name=UV_NAME)
    mesh.uv_layers.active = uv_layer
    uv_layer.data.foreach_set('uv', loop_uvs)

    # Step B: Load finished WebP without modifying pixel colors & preserve Roughness in Alpha
    abs_webp = os.path.abspath(WEBP_PATH)
    img = bpy.data.images.load(abs_webp, check_existing=True)
    if img.size[0] == 0 or img.size[1] == 0:
        img.reload()
    exp_w = TEX_W_OVERRIDE if TEX_W_OVERRIDE > 0 else (MAP_W * TEX_SCALE)
    exp_h = TEX_H_OVERRIDE if TEX_H_OVERRIDE > 0 else (MAP_H * TEX_SCALE)
    if int(img.size[0]) != exp_w or int(img.size[1]) != exp_h:
        raise RuntimeError(
            f"WebP resolution mismatch: got {int(img.size[0])}x{int(img.size[1])}, expected {exp_w}x{exp_h}"
        )
    img.alpha_mode = 'CHANNEL_PACKED'
    try:
        img.colorspace_settings.name = 'sRGB'
    except Exception:
        pass

    # Step C: Build Principled BSDF shader wiring RGB -> Base Color, Alpha -> Roughness
    mat = bpy.data.materials.get(MAT_NAME)
    if mat is None:
        mat = bpy.data.materials.new(name=MAT_NAME)
    if bpy.app.version < (5, 0, 0):
        mat.use_nodes = True

    nt = mat.node_tree
    nt.nodes.clear()

    out_node  = nt.nodes.new('ShaderNodeOutputMaterial')
    bsdf_node = nt.nodes.new('ShaderNodeBsdfPrincipled')
    tex_node  = nt.nodes.new('ShaderNodeTexImage')
    uv_node   = nt.nodes.new('ShaderNodeUVMap')

    uv_node.location   = (-640.0, 0.0)
    tex_node.location  = (-360.0, 0.0)
    bsdf_node.location = (0.0, 0.0)
    out_node.location  = (320.0, 0.0)

    uv_node.uv_map = uv_layer.name
    tex_node.image = img
    tex_node.extension = 'EXTEND'
    tex_node.interpolation = TEX_FILTER

    if 'Specular IOR Level' in bsdf_node.inputs:
        bsdf_node.inputs['Specular IOR Level'].default_value = SPECULAR_VAL
    elif 'Specular' in bsdf_node.inputs:
        bsdf_node.inputs['Specular'].default_value = SPECULAR_VAL

    nt.links.new(uv_node.outputs['UV'],       tex_node.inputs['Vector'])
    nt.links.new(tex_node.outputs['Color'],   bsdf_node.inputs['Base Color'])
    nt.links.new(tex_node.outputs['Alpha'],   bsdf_node.inputs['Roughness'])
    nt.links.new(bsdf_node.outputs['BSDF'],   out_node.inputs['Surface'])

    # Step D: Assign to material slot 0
    mesh.materials.clear()
    mesh.materials.append(mat)
    poly_cnt = len(mesh.polygons)
    if poly_cnt > 0:
        mesh.polygons.foreach_set('material_index', [0] * poly_cnt)
    mesh.update()

    print(
        f"[C_SYS][03_FB] Bound WebP '{os.path.basename(abs_webp)}' "
        f"({img.size[0]}x{img.size[1]}, scale={TEX_SCALE}x, uv={uv_mode}) "
        f"-> BaseColor + Alpha->Roughness on {MAT_NAME}"
    )

fb03_bind_material_texture()
)PY";

    return PASS_BLD_PIPELINE_SUCCESS;
}

#endif // C_SYSTEM_FB_03_FB_MATERIAL_TEXTURE_HPP
