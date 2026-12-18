// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef D_SYSTEM_03_FB_3D_EVAL_RENDER_PASSES_HPP
#define D_SYSTEM_03_FB_3D_EVAL_RENDER_PASSES_HPP

// ============================================================================
// D_system 3Dモデル実測・評価レンダリングスイート: 03_FB_3D_eval_render_passes
// 責務:
//   - C_system (01_FB..04_FB) が構築した実体 3D メッシュ (Planet_Terrain_Diorama)
//     および海面オブジェクト (Planet_Ocean_Surface) に基づく定量評価レポート
//     (eval_3d_metrics.txt) の算出・保存
//   - 実 3D メッシュ頂点Z・真法線・面属性を用いた 5 種の診断レンダリング出力:
//       1) Heightmap (実 3D Z 段彩 + 500m 等高線 + 0m 海岸線)
//       2) Biome ID Color-Coded (離散高コントラスト色分け)
//       3) 3D Real-Mesh Slope & Cliff (True Normal 傾斜角ヒートマップ)
//       4) 3D Matte Clay Relief (無彩色クレイ陰影)
//       5) 3D Hydrology & Coastline (河川エッジ・デルタ・断崖可視化)
// ============================================================================

#include <cmath>
#include <cstdint>
#include <string>

#include "../ST/02_PUB_blender_pipeline.hpp"
#include "../ST/04_PUB_output_geometry.hpp"
#include "../C_system/FB/03_FB_material_texture.hpp"

// ----------------------------------------------------------------------------
// 設定構造体
// ----------------------------------------------------------------------------

struct Eval3DRenderConfigST {
    const char* eval_dir_path            = "output/World_Map_Tool_output/latest_eval/eval";
    const char* metrics_txt_path         = "output/World_Map_Tool_output/latest_eval/eval_3d_metrics.txt";
    const char* biome_bin_path           = "output/World_Map_Tool_output/latest_eval/bin/planet_biome_master.bin";
    const char* river_bin_path           = "output/World_Map_Tool_output/latest_eval/bin/planet_river_edges.bin";
    const char* coords_bin_path          = "output/World_Map_Tool_output/latest_eval/bin/planet_coords.bin";
    const char* final_glb_path           = nullptr;
    double      z_scale_multiplier       = 35.0;
    double      ocean_level_m            = 0.0;
    int32_t     col_step_x_m             = HEX_GRID_STEP_X_M;
    int32_t     row_step_y_m             = HEX_GRID_STEP_Y_M;
    int32_t     odd_col_offset_y_m       = 0;
    int32_t     odd_row_offset_x_m       = HEX_GRID_ODD_ROW_OFFSET_X_M;
    double      overview_lens_mm         = 35.0;
    double      overview_elevation_deg   = 54.0;
    double      overview_azimuth_deg     = -8.0;
    double      overview_distance_factor = 1.12;
    double      closeup_lens_mm          = 48.0;
    double      closeup_elevation_deg    = 44.0;
    double      closeup_azimuth_deg      = -10.0;
    double      closeup_dist_scale       = 0.22;
    double      key_sun_energy           = 4.2;
    double      fill_sun_energy          = 1.5;
    uint16_t    ortho_res_px             = 1600U;
    uint16_t    closeup_res_w            = 1920U;
    uint16_t    closeup_res_h            = 1080U;
    uint8_t     flag_enable_closeup      = 1U;
    uint8_t     celestial_type           = 1U;
    uint8_t     flag_oddr_layout         = 0U;
    uint8_t     reserved_u8              = 0U;
};

inline Eval3DRenderConfigST make_default_eval_3d_render_config_d03_fb() noexcept {
    return Eval3DRenderConfigST{};
}

// ----------------------------------------------------------------------------
// Python スクリプト生成エントリーポイント
// ----------------------------------------------------------------------------

inline BlenderPipelineDiagCode append_3d_eval_passes_script_d03_fb(
    std::string& out_py_script,
    const BlenderPipelineConfigST& cfg,
    const Eval3DRenderConfigST& eval_cfg = make_default_eval_3d_render_config_d03_fb()
) {
    if (cfg.map_width == 0U || cfg.map_height == 0U ||
        eval_cfg.eval_dir_path == nullptr || eval_cfg.eval_dir_path[0] == '\0' ||
        eval_cfg.metrics_txt_path == nullptr || eval_cfg.metrics_txt_path[0] == '\0' ||
        eval_cfg.biome_bin_path == nullptr || eval_cfg.biome_bin_path[0] == '\0' ||
        eval_cfg.coords_bin_path == nullptr || eval_cfg.coords_bin_path[0] == '\0' ||
        !std::isfinite(eval_cfg.z_scale_multiplier) || eval_cfg.z_scale_multiplier <= 0.0 ||
        eval_cfg.col_step_x_m <= 0 || eval_cfg.row_step_y_m <= 0 ||
        eval_cfg.ortho_res_px == 0U || eval_cfg.closeup_res_w == 0U || eval_cfg.closeup_res_h == 0U) {
        return FAIL_BLD_TERRAIN_SCRIPT_GEN_ERROR;
    }

    out_py_script.reserve(out_py_script.size() + 20480U);
    out_py_script += R"PY(# ============================================================================
# [D_SYS][03_FB_3d_eval_render_passes] Real 3D Model Metrics & Multi-Pass Evaluation
# ============================================================================
import bpy
import bmesh
import json
import math
import os
import struct
import colorsys
import numpy as np
from mathutils import Vector

_D03_TERRAN_BIOME_PALETTE = {
    1:  ("Abyssal_Ocean",           "#0B1D51"),
    2:  ("Continental_Shelf",       "#1E6091"),
    3:  ("Coastal_Waters",          "#38B6FF"),
    4:  ("Sandy_Beach_Coast",       "#F6E58D"),
    5:  ("Cliff_Coast",             "#FF3B30"),
    6:  ("Delta_Wetland",           "#2ECC71"),
    7:  ("Tropical_Rainforest",     "#0B6623"),
    8:  ("Temperate_Forest",        "#6AB04C"),
    9:  ("Savanna_Steppe",          "#D4AC0D"),
    10: ("Erg_Dune_Desert",         "#E67E22"),
    11: ("Orogenic_Alpine",         "#8E44AD"),
    12: ("Polar_Ice_Sheet",         "#FFFFFF"),
    13: ("Polar_Sea_Ice",           "#A8E6CF"),
    14: ("Abyssal_Void",            "#081838"),
    15: ("Mega_Seamount_Plateau",   "#1F7A8C"),
    16: ("Caldera_Shallows_Lagoon", "#2EC4B6"),
    17: ("Thermal_Rift",            "#FF4D29"),
    18: ("Floating_Islets",         "#70E000"),
    19: ("Ice_VII_Bedrock",         "#5E60CE"),
    20: ("Nightside_Glaciated",     "#EAF4FC"),
    21: ("High_Albedo_Plains",      "#D8E4F0"),
    22: ("Ancient_Stable_Terra",    "#8C6239"),
    23: ("Tiger_Stripe_Linea",      "#E05A2B"),
    24: ("Exposed_Ocean_Lead",      "#0B2C5E"),
    25: ("Cryo_Vapor_Plume",        "#38F2FF"),
    26: ("Congealed_Chaos_Ice",     "#C88A55"),
    27: ("Palimpsest_Basin",        "#9B59B6"),
    28: ("Liquid_Hydrocarbon_Sea",  "#143844"),
    29: ("Methane_Fluvial_Net",     "#1FA6B8"),
    30: ("Labyrinth_Karst",         "#C48A3B"),
    31: ("Evaporite_Playa",         "#F2E8C6"),
    32: ("Tholin_Erg_Dunes",        "#7A4B2A"),
    33: ("Xanadu_Ice_Highlands",    "#D8CFC0"),
    34: ("Cryovolcanic_Outflow",    "#7EC8E3"),
    35: ("Sputnik_Nitrogen_Ice",    "#EAE2D6"),
    36: ("Al_Idrisi_Chaos_Montes",  "#CBD4DE"),
    37: ("Tartarus_Blade_Spires",   "#D98A7C"),
    38: ("Sublimation_Pit_Field",   "#C29B70"),
    39: ("Cthulhu_Tholin_Highland", "#6E2C22"),
    40: ("Wright_Mons_Cryovolcano", "#9B59B6"),
    41: ("Polar_Methane_Snow",      "#FFFFFF"),
    42: ("Frozen_Sea_Crust",        "#0E2233"),
    43: ("Fungal_Reef_Seamount",    "#14948C"),
    44: ("Thermal_Chimney_Vent",    "#FF7A1A"),
    45: ("Abyssal_Sea_Ice",         "#A4D8EB"),
    46: ("Noble_Gas_Frost_Plain",   "#C6CED8"),
    47: ("Geothermal_Mound_Oasis",  "#8E44AD"),
    48: ("Bio_Chasm_Highlands",     "#493B52"),
    49: ("Ferric_Erg_Dunes",        "#B85C38"),
    50: ("Noachian_Highlands",      "#8E482E"),
    51: ("Valles_Rift_Chasm",       "#5C2824"),
    52: ("Ancient_Outflow_Channel", "#C48A5A"),
    53: ("Evaporite_Salt_Playa",    "#E8DAC6"),
    54: ("Basaltic_Shield_Volcano", "#4A2E2B"),
    55: ("Basal_H2O_Ice_Sheet",     "#AEBAC4"),
    56: ("CO2_Polar_Deposits",      "#F2F2F5"),
    57: ("Mare_Basalt_Regolith",    "#42444D"),
    58: ("Anorthosite_Terra",       "#B2B0AC"),
    59: ("MultiRing_Basin_Floor",   "#5E6069"),
    60: ("Ray_Ejecta_Complex",      "#ECECEE"),
    61: ("Lobate_Thrust_Scarp",     "#98969C"),
    62: ("Sublimation_Hollows",     "#8ADAF0"),
    63: ("Polar_Cold_Trap_Ice",     "#D6F0FF"),
    64: ("FeNi_Craton_Bedrock",     "#AAB0BA"),
    65: ("HeavyMetal_Slag_Plains",  "#3E3A38"),
    66: ("Metallic_Thrust_Cliff",   "#D4DAE4"),
    67: ("Impact_Melt_Basin",       "#58687E"),
    68: ("Ductile_Rim_Crater",      "#E2E4EC"),
    69: ("Magnetic_Iron_Regolith",  "#5A6270"),
    70: ("Thermal_Shock_Terrace",   "#B87E58"),
    71: ("Silicate_Magma_Ocean",    "#EC6214"),
    72: ("Pahoehoe_Lava_Margin",    "#5A2A1A"),
    73: ("Obsidian_Vitrophyre",     "#2E293D"),
    74: ("Pyroclastic_Rock_Rain",   "#9E5A38"),
    75: ("Lava_Chasm_Cataracts",    "#F09428"),
    76: ("Caldera_Lava_Sinks",      "#FFAE36"),
    77: ("Refractory_Metal_High",   "#9A8C80"),
    78: ("Dense_CO2_Planitia",      "#6A4E36"),
    79: ("Corona_Dynamic_Complex",  "#C4783A"),
    80: ("Tessera_Shear_Highlands", "#B88C5A"),
    81: ("Pancake_Lava_Domes",      "#543C32"),
    82: ("Nova_Radial_Fracture",    "#D86228"),
    83: ("Fluidized_Chasma_Rift",   "#C49840"),
    84: ("Metallic_Frost_Peak",     "#DAE0EC"),
    85: ("Graphite_Sheet_Plains",   "#5C6470"),
    86: ("Silicon_Carbide_Crag",    "#487874"),
    87: ("Polycrystalline_Diamond", "#B8CBE0"),
    88: ("Viscous_Pitch_Tar_Sea",   "#1C1E28"),
    89: ("Hydrocarbon_Fluvial_Net", "#2E4E5A"),
    90: ("Titanium_Carbide_Outcrop","#D4A842"),
    91: ("Carbonaceous_Black_Erg",  "#2C2A32"),
    94: ("Ammonia_Cloud_Zone",      "#E8DCC4"),
    95: ("Ammonium_Brown_Belt",     "#9E5C3A"),
    96: ("Supersonic_Jet_Shear",    "#A69C92"),
    97: ("Anticyclonic_Megastorm",  "#D0542A"),
    98: ("Cyclonic_Filament_Barge", "#584642"),
    99: ("Moist_Convective_Chimney","#EEF6FE"),
    100:("Infrared_Hot_Spot",       "#1E2438"),
    101:("Polar_Geometric_Cyclones","#5E8EBA"),
    102:("Atomic_Hydrogen_Deck",    "#E89444"),
    103:("TiO_Inversion_Veil",      "#DE5E6A"),
    104:("Substellar_Thermal_Peak", "#FCE08A"),
    105:("Vaporized_Metal_Jet",     "#EAA836"),
    106:("Liquid_Iron_Rain_Front",  "#A83450"),
    107:("Nightside_Silicate_Deck", "#364076"),
    108:("Morning_Evaporation_Chasm","#D8501A"),
    109:("Roche_Lobe_Escape_Plume", "#DEC8FC"),
    110:("Photochemical_Methane_Haze","#4AA8DC"),
    111:("Methane_Cirrus_Spires",    "#EEF7FF"),
    112:("Hydrogen_Sulfide_Cloud",   "#70BED8"),
    113:("Great_Dark_Spot",          "#1E3D7A"),
    114:("Retrograde_Equatorial_Jet","#3478B8"),
    115:("Polar_Collar_Vortex",      "#98D6E4"),
    116:("Diamond_Rain_Transition",  "#182654"),
    117:("Supercritical_Water_Ocean","#0E1838"),
    118:("Supercritical_Interface",  "#4E6884"),
    119:("Bow_Shock_Exposed_Core",   "#E89852"),
    120:("Hot_Ice_Ridge_Complex",    "#9AD8EC"),
    121:("Hydrodynamic_Escape_Corridor","#2C3A64"),
    122:("Decompression_Magma_Sea",  "#C8461E"),
    123:("Sputtered_Amorphous_Plains","#3A404A"),
    124:("Antistellar_Escape_Nozzle","#D6F4FF"),
    125:("Nightside_Refractory_Crust","#645448"),
    126:("Pulsar_Exotic",           "#FF00FF"),
}

def _d03_hex_to_srgb_tuple(hex_str):
    h = hex_str.lstrip('#')
    return (int(h[0:2], 16) / 255.0, int(h[2:4], 16) / 255.0, int(h[4:6], 16) / 255.0)

def _d03_srgb_to_linear_chan(c):
    if c <= 0.04045:
        return c / 12.92
    return ((c + 0.055) / 1.055) ** 2.4

def _d03_srgb_to_linear_rgba(r, g, b, a=1.0):
    return (_d03_srgb_to_linear_chan(r), _d03_srgb_to_linear_chan(g), _d03_srgb_to_linear_chan(b), float(a))

def _d03_biome_entry(bid):
    base_id = int(bid) & 0x7F
    is_rad = (int(bid) & 0x80) != 0
    if base_id in _D03_TERRAN_BIOME_PALETTE:
        name, hex_c = _D03_TERRAN_BIOME_PALETTE[base_id]
        sr, sg, sb = _d03_hex_to_srgb_tuple(hex_c)
    else:
        hue = ((base_id * 37) % 360) / 360.0
        sat = 0.72 + 0.20 * ((base_id % 3) / 2.0)
        val = 0.65 + 0.28 * (((base_id // 3) % 3) / 2.0)
        sr, sg, sb = colorsys.hsv_to_rgb(hue, sat, val)
        hex_c = f"#{int(round(sr * 255)):02X}{int(round(sg * 255)):02X}{int(round(sb * 255)):02X}"
        name = f"Biome_{base_id:03d}"
    if is_rad:
        name = name + "+RadFlare"
        sr = min(1.0, sr * 0.65 + 0.35)
        sg = sg * 0.55
        sb = min(1.0, sb * 0.75 + 0.25)
        hex_c = f"#{int(round(sr * 255)):02X}{int(round(sg * 255)):02X}{int(round(sb * 255)):02X}"
    return name, hex_c, _d03_srgb_to_linear_rgba(sr, sg, sb, 1.0)

def _d03_build_oddq_neighbors(map_w, map_h):
    cols = np.arange(map_w, dtype=np.int32)[None, :]
    rows = np.arange(map_h, dtype=np.int32)[:, None]
    is_odd = (rows & 1) != 0
    even_dx  = ( 0,  0,  0,  0, -1, -1)
    even_dy  = (-2, -1, +1, +2, +1, -1)
    odd_dx   = ( 0, +1, +1,  0,  0,  0)
    odd_dy   = (-2, -1, +1, +2, +1, -1)
    polar_dx = ( 0, +1, +1,  0, -1, -1)
    nbrs = np.empty((6, map_h, map_w), dtype=np.int32)
    half_w = map_w // 2
    for d in range(6):
        dx = np.where(is_odd, odd_dx[d], even_dx[d])
        dy = np.where(is_odd, odd_dy[d], even_dy[d])
        nr = rows + dy
        wrap_low  = nr < 0
        wrap_high = nr >= map_h
        wrap_pole = wrap_low | wrap_high
        nr_ref = np.where(wrap_low, -1 - nr, np.where(wrap_high, 2 * map_h - 1 - nr, nr))
        nr_ref = np.clip(nr_ref, 0, map_h - 1)
        nc = np.where(wrap_pole, (cols + polar_dx[d] + half_w) % map_w, (cols + dx) % map_w)
        nbrs[d] = nr_ref * map_w + nc
    return nbrs

def _d03_build_oddr_neighbors(map_w, map_h):
    return _d03_build_oddq_neighbors(map_w, map_h)

def _d03_count_continents_and_rivers(elev_raw, river_mask, nbrs, map_w, map_h):
    n_cells = map_w * map_h
    is_land = (elev_raw > 0)
    nbr_flat = nbrs.reshape(6, n_cells)
    visited = np.zeros(n_cells, dtype=np.uint8)
    comp_sizes = []
    midlat_stepping = []
    midlat_medium = []
    midlat_oversized = []
    land_idx = np.flatnonzero(is_land)
    for start in land_idx.tolist():
        if visited[start]:
            continue
        visited[start] = 1
        stack = [start]
        cnt = 0
        row_sum = 0
        max_e = -32768
        comp_cells = []
        while stack:
            cur = stack.pop()
            cnt += 1
            row_sum += (cur // map_w)
            ev = int(elev_raw[cur])
            if ev > max_e:
                max_e = ev
            comp_cells.append(cur)
            for d in range(6):
                nb = int(nbr_flat[d, cur])
                if is_land[nb] and not visited[nb]:
                    visited[nb] = 1
                    stack.append(nb)
        comp_sizes.append(cnt)
        if cnt >= 4:
            mean_row = float(row_sum) / float(cnt)
            mean_lat = 90.0 - 180.0 * ((mean_row + 0.5) / float(max(1, map_h)))
            if abs(mean_lat) < 70.0:
                if 4 <= cnt <= 119:
                    midlat_stepping.append((cnt, max_e, comp_cells))
                elif 120 <= cnt <= 280:
                    midlat_medium.append((cnt, max_e, comp_cells))
                elif 281 <= cnt <= 2500:
                    midlat_oversized.append((cnt, max_e, comp_cells))
    comp_sizes.sort(reverse=True)
    midlat_stepping.sort(reverse=True, key=lambda x: x[0])
    midlat_medium.sort(reverse=True, key=lambda x: x[0])
    midlat_oversized.sort(reverse=True, key=lambda x: x[0])
    river_cells = 0
    river_bit_sum = 0
    if river_mask is not None and river_mask.size == n_cells:
        bits = (river_mask & 0x3F)
        active = bits > 0
        river_cells = int(active.sum())
        pop = np.zeros(64, dtype=np.int32)
        for v in range(64):
            pop[v] = bin(v).count('1')
        river_bit_sum = int(pop[bits].sum())
    return comp_sizes, midlat_stepping, midlat_medium, midlat_oversized, river_cells, river_bit_sum

def _d03_select_render_engine(scene):
    enum_keys = list(bpy.types.RenderSettings.bl_rna.properties['engine'].enum_items.keys())
    for candidate in ('BLENDER_EEVEE_NEXT', 'BLENDER_EEVEE', 'CYCLES'):
        if candidate in enum_keys:
            scene.render.engine = candidate
            return

def _d03_create_mat(name):
    mat = bpy.data.materials.get(name)
    if mat is None:
        mat = bpy.data.materials.new(name=name)
    if bpy.app.version < (5, 0, 0):
        mat.use_nodes = True
    mat.node_tree.nodes.clear()
    return mat

def _d03_build_heightmap_material(mat_name, ocean_z, z_scale):
    mat = _d03_create_mat(mat_name)
    nt = mat.node_tree
    out_n = nt.nodes.new('ShaderNodeOutputMaterial')
    emi_n = nt.nodes.new('ShaderNodeEmission')
    emi_n.inputs['Strength'].default_value = 1.0

    geom_n = nt.nodes.new('ShaderNodeNewGeometry')
    sep_n  = nt.nodes.new('ShaderNodeSeparateXYZ')
    nt.links.new(geom_n.outputs['Position'], sep_n.inputs['Vector'])

    # Convert world Z -> physical meters relative to sea level
    sub_sea = nt.nodes.new('ShaderNodeMath')
    sub_sea.operation = 'SUBTRACT'
    sub_sea.inputs[1].default_value = float(ocean_z)
    nt.links.new(sep_n.outputs['Z'], sub_sea.inputs[0])

    to_m = nt.nodes.new('ShaderNodeMath')
    to_m.operation = 'DIVIDE'
    to_m.inputs[1].default_value = float(z_scale)
    nt.links.new(sub_sea.outputs['Value'], to_m.inputs[0])

    # Normalize [-6000m .. +4500m] -> [0.0 .. 1.0] (sea level 0m sits cleanly at t = 6000/10500 = 0.57143)
    norm_add = nt.nodes.new('ShaderNodeMath')
    norm_add.operation = 'ADD'
    norm_add.inputs[1].default_value = 6000.0
    nt.links.new(to_m.outputs['Value'], norm_add.inputs[0])

    norm_div = nt.nodes.new('ShaderNodeMath')
    norm_div.operation = 'DIVIDE'
    norm_div.use_clamp = True
    norm_div.inputs[1].default_value = 10500.0
    nt.links.new(norm_add.outputs['Value'], norm_div.inputs[0])

    ramp = nt.nodes.new('ShaderNodeValToRGB')
    cr = ramp.color_ramp
    cr.interpolation = 'LINEAR'
    stops = [
        (0.0000, _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#050F2C"))), # -6000m
        (0.3333, _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#0D3B66"))), # -2500m
        (0.5524, _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#1D70A2"))), #  -200m
        (0.5705, _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#48CAE4"))), #   -10m
        (0.5716, _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#1B6B46"))), #    +2m
        (0.6095, _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#52B788"))), #  +400m
        (0.6857, _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#E9C46A"))), # +1200m
        (0.7810, _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#A45A32"))), # +2200m
        (0.8952, _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#9E9895"))), # +3400m
        (1.0000, _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#FFFFFF"))), # +4500m
    ]
    while len(cr.elements) > 2:
        cr.elements.remove(cr.elements[-1])
    cr.elements[0].position, cr.elements[0].color = stops[0]
    cr.elements[1].position, cr.elements[1].color = stops[-1]
    for pos, col in stops[1:-1]:
        el = cr.elements.new(pos)
        el.color = col
    nt.links.new(norm_div.outputs['Value'], ramp.inputs['Fac'])

    # 500m contour lines + 0m shoreline ink line
    c_div = nt.nodes.new('ShaderNodeMath')
    c_div.operation = 'DIVIDE'
    c_div.inputs[1].default_value = 500.0
    nt.links.new(to_m.outputs['Value'], c_div.inputs[0])

    c_frac = nt.nodes.new('ShaderNodeMath')
    c_frac.operation = 'FRACT'
    nt.links.new(c_div.outputs['Value'], c_frac.inputs[0])

    c_sub = nt.nodes.new('ShaderNodeMath')
    c_sub.operation = 'SUBTRACT'
    c_sub.inputs[1].default_value = 0.5
    nt.links.new(c_frac.outputs['Value'], c_sub.inputs[0])

    c_abs = nt.nodes.new('ShaderNodeMath')
    c_abs.operation = 'ABSOLUTE'
    nt.links.new(c_sub.outputs['Value'], c_abs.inputs[0])

    c_line = nt.nodes.new('ShaderNodeMath')
    c_line.operation = 'GREATER_THAN'
    c_line.inputs[1].default_value = 0.465
    nt.links.new(c_abs.outputs['Value'], c_line.inputs[0])

    z_abs = nt.nodes.new('ShaderNodeMath')
    z_abs.operation = 'ABSOLUTE'
    nt.links.new(to_m.outputs['Value'], z_abs.inputs[0])

    coast_line = nt.nodes.new('ShaderNodeMath')
    coast_line.operation = 'LESS_THAN'
    coast_line.inputs[1].default_value = 28.0
    nt.links.new(z_abs.outputs['Value'], coast_line.inputs[0])

    c_mix = nt.nodes.new('ShaderNodeMath')
    c_mix.operation = 'MULTIPLY'
    c_mix.inputs[1].default_value = 0.42
    nt.links.new(c_line.outputs['Value'], c_mix.inputs[0])

    line_fac = nt.nodes.new('ShaderNodeMath')
    line_fac.operation = 'MAXIMUM'
    nt.links.new(c_mix.outputs['Value'], line_fac.inputs[0])
    nt.links.new(coast_line.outputs['Value'], line_fac.inputs[1])

    mix_col = nt.nodes.new('ShaderNodeMix')
    mix_col.data_type = 'RGBA'
    mix_col.inputs[7].default_value = (0.015, 0.015, 0.018, 1.0)
    nt.links.new(line_fac.outputs['Value'], mix_col.inputs[0])
    nt.links.new(ramp.outputs['Color'], mix_col.inputs[6])

    nt.links.new(mix_col.outputs[2], emi_n.inputs['Color'])
    nt.links.new(emi_n.outputs['Emission'], out_n.inputs['Surface'])
    return mat

def _d03_build_attr_emission_material(mat_name, attr_name, shaded=False):
    mat = _d03_create_mat(mat_name)
    nt = mat.node_tree
    out_n  = nt.nodes.new('ShaderNodeOutputMaterial')
    emi_n  = nt.nodes.new('ShaderNodeEmission')
    attr_n = nt.nodes.new('ShaderNodeAttribute')
    attr_n.attribute_name = attr_name
    nt.links.new(attr_n.outputs['Color'], emi_n.inputs['Color'])

    if shaded:
        geom_n = nt.nodes.new('ShaderNodeNewGeometry')
        vdot_n = nt.nodes.new('ShaderNodeVectorMath')
        vdot_n.operation = 'DOT_PRODUCT'
        vdot_n.inputs[1].default_value = (-0.52, 0.48, 0.706)
        nt.links.new(geom_n.outputs['Normal'], vdot_n.inputs[0])

        mul_n = nt.nodes.new('ShaderNodeMath')
        mul_n.operation = 'MULTIPLY'
        mul_n.use_clamp = True
        nt.links.new(vdot_n.outputs['Value'], mul_n.inputs[0])
        mul_n.inputs[1].default_value = 0.24

        add_n = nt.nodes.new('ShaderNodeMath')
        add_n.operation = 'ADD'
        add_n.inputs[1].default_value = 0.84
        nt.links.new(mul_n.outputs['Value'], add_n.inputs[0])
        nt.links.new(add_n.outputs['Value'], emi_n.inputs['Strength'])
    else:
        emi_n.inputs['Strength'].default_value = 1.0

    nt.links.new(emi_n.outputs['Emission'], out_n.inputs['Surface'])
    return mat

def _d03_build_slope_material(mat_name):
    mat = _d03_create_mat(mat_name)
    nt = mat.node_tree
    out_n  = nt.nodes.new('ShaderNodeOutputMaterial')
    emi_n  = nt.nodes.new('ShaderNodeEmission')
    emi_n.inputs['Strength'].default_value = 1.0

    geom_n = nt.nodes.new('ShaderNodeNewGeometry')
    sep_n  = nt.nodes.new('ShaderNodeSeparateXYZ')
    nt.links.new(geom_n.outputs['True Normal'], sep_n.inputs['Vector'])

    abs_n = nt.nodes.new('ShaderNodeMath')
    abs_n.operation = 'ABSOLUTE'
    abs_n.use_clamp = True
    nt.links.new(sep_n.outputs['Z'], abs_n.inputs[0])

    acos_n = nt.nodes.new('ShaderNodeMath')
    acos_n.operation = 'ARCCOSINE'
    nt.links.new(abs_n.outputs['Value'], acos_n.inputs[0])

    # Normalize 0..90 deg (0..pi/2 rad) -> 0..1
    norm_n = nt.nodes.new('ShaderNodeMath')
    norm_n.operation = 'MULTIPLY'
    norm_n.use_clamp = True
    norm_n.inputs[1].default_value = 2.0 / math.pi
    nt.links.new(acos_n.outputs['Value'], norm_n.inputs[0])

    ramp = nt.nodes.new('ShaderNodeValToRGB')
    cr = ramp.color_ramp
    cr.interpolation = 'LINEAR'
    stops = [
        (0.0000, _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#0B162C"))), #  0 deg
        (0.0556, _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#1C6E7D"))), #  5 deg
        (0.1667, _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#F4D35E"))), # 15 deg
        (0.3111, _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#EE6C4D"))), # 28 deg
        (0.4444, _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#E01E37"))), # 40 deg
        (0.7500, _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#FF00A8"))), # 67.5 deg+
    ]
    while len(cr.elements) > 2:
        cr.elements.remove(cr.elements[-1])
    cr.elements[0].position, cr.elements[0].color = stops[0]
    cr.elements[1].position, cr.elements[1].color = stops[-1]
    for pos, col in stops[1:-1]:
        el = cr.elements.new(pos)
        el.color = col
    nt.links.new(norm_n.outputs['Value'], ramp.inputs['Fac'])

    nt.links.new(ramp.outputs['Color'], emi_n.inputs['Color'])
    nt.links.new(emi_n.outputs['Emission'], out_n.inputs['Surface'])
    return mat

def _d03_build_clay_material(mat_name):
    mat = _d03_create_mat(mat_name)
    nt = mat.node_tree
    out_n  = nt.nodes.new('ShaderNodeOutputMaterial')
    bsdf_n = nt.nodes.new('ShaderNodeBsdfPrincipled')
    bsdf_n.inputs['Base Color'].default_value = (0.58, 0.58, 0.60, 1.0)
    bsdf_n.inputs['Roughness'].default_value  = 0.84
    if 'Specular IOR Level' in bsdf_n.inputs:
        bsdf_n.inputs['Specular IOR Level'].default_value = 0.10
    elif 'Specular' in bsdf_n.inputs:
        bsdf_n.inputs['Specular'].default_value = 0.10
    nt.links.new(bsdf_n.outputs['BSDF'], out_n.inputs['Surface'])
    return mat

def _d03_render_ortho(path, center_xy, max_z, span_x, span_y, diag, res_px):
    scene = bpy.context.scene
    aspect = float(span_x) / max(1.0, float(span_y))
    if aspect >= 1.0:
        out_w = max(2048, int(res_px))
        out_h = max(256, int(round(float(out_w) / aspect)))
        ortho_scale = float(span_x) * 1.03
    else:
        out_h = max(1600, int(res_px))
        out_w = max(256, int(round(float(out_h) * aspect)))
        ortho_scale = float(span_y) * 1.03
    scene.render.resolution_x = out_w
    scene.render.resolution_y = out_h
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = 'PNG'
    scene.render.image_settings.color_mode = 'RGBA'

    cam_data = bpy.data.cameras.new('__D03_OrthoCam')
    cam_data.type = 'ORTHO'
    cam_data.ortho_scale = ortho_scale
    cam_z = max_z + diag * 0.6
    cam_data.clip_start = max(100.0, diag * 1e-4)
    cam_data.clip_end   = diag * 10.0

    cam_obj = bpy.data.objects.new('__D03_OrthoCam', cam_data)
    cam_obj.location = (center_xy[0], center_xy[1], cam_z)
    cam_obj.rotation_euler = (0.0, 0.0, 0.0)
    scene.collection.objects.link(cam_obj)

    prev_cam = scene.camera
    scene.camera = cam_obj
    scene.render.filepath = os.path.abspath(path)
    bpy.ops.render.render(write_still=True)
    scene.camera = prev_cam

    bpy.data.objects.remove(cam_obj, do_unlink=True)
    if cam_data.users == 0:
        bpy.data.cameras.remove(cam_data)

def _d03_render_persp(path, target_pos, dist, lens_mm, elev_deg, azim_deg, res_w, res_h, diag):
    scene = bpy.context.scene
    scene.render.resolution_x = res_w
    scene.render.resolution_y = res_h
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

    target_empty = bpy.data.objects.new('__D03_PerspTarget', None)
    target_empty.location = target_pos
    scene.collection.objects.link(target_empty)

    cam_data = bpy.data.cameras.new('__D03_PerspCam')
    cam_data.lens       = lens_mm
    cam_data.clip_start = max(1.0, min(diag, dist) * 1e-4)
    cam_data.clip_end   = max(diag, dist) * 12.0
    cam_obj = bpy.data.objects.new('__D03_PerspCam', cam_data)
    cam_obj.location = cam_pos
    scene.collection.objects.link(cam_obj)

    track = cam_obj.constraints.new(type='TRACK_TO')
    track.target     = target_empty
    track.track_axis = 'TRACK_NEGATIVE_Z'
    track.up_axis    = 'UP_Y'

    prev_cam = scene.camera
    scene.camera = cam_obj
    scene.render.filepath = os.path.abspath(path)
    bpy.ops.render.render(write_still=True)
    scene.camera = prev_cam

    for obj_rm in (cam_obj, target_empty):
        dref = obj_rm.data
        bpy.data.objects.remove(obj_rm, do_unlink=True)
        if isinstance(dref, bpy.types.Camera) and dref.users == 0:
            bpy.data.cameras.remove(dref)

def d03_run_3d_eval_suite():
    TERRAIN_NAME  = ")PY";
    c_sys_append_py_escaped_path(out_py_script, C_SYS_TERRAIN_OBJECT_NAME);
    out_py_script += "\"\n    CENTER_GROUP  = \"";
    c_sys_append_py_escaped_path(out_py_script, C_SYS_CENTER_VGROUP_NAME);
    out_py_script += "\"\n    EVAL_DIR      = \"";
    c_sys_append_py_escaped_path(out_py_script, eval_cfg.eval_dir_path);
    out_py_script += "\"\n    METRICS_PATH  = \"";
    c_sys_append_py_escaped_path(out_py_script, eval_cfg.metrics_txt_path);
    out_py_script += "\"\n    BIOME_PATH    = \"";
    c_sys_append_py_escaped_path(out_py_script, eval_cfg.biome_bin_path);
    out_py_script += "\"\n    RIVER_PATH    = \"";
    c_sys_append_py_escaped_path(out_py_script, eval_cfg.river_bin_path != nullptr ? eval_cfg.river_bin_path : "");
    out_py_script += "\"\n    COORDS_PATH   = \"";
    c_sys_append_py_escaped_path(out_py_script, eval_cfg.coords_bin_path);
    out_py_script += "\"\n    GLB_PATH      = \"";
    c_sys_append_py_escaped_path(out_py_script, eval_cfg.final_glb_path != nullptr ? eval_cfg.final_glb_path : "");
    out_py_script += "\"\n    MAP_W         = ";
    out_py_script += std::to_string(cfg.map_width);
    out_py_script += "\n    MAP_H         = ";
    out_py_script += std::to_string(cfg.map_height);
    out_py_script += "\n    STEP_X_M      = ";
    out_py_script += std::to_string(eval_cfg.col_step_x_m);
    out_py_script += ".0\n    STEP_Y_M      = ";
    out_py_script += std::to_string(eval_cfg.row_step_y_m);
    out_py_script += ".0\n    ODD_Y_M       = ";
    out_py_script += std::to_string(eval_cfg.odd_col_offset_y_m);
    out_py_script += ".0\n    ODD_X_M       = ";
    out_py_script += std::to_string(eval_cfg.odd_row_offset_x_m);
    out_py_script += ".0\n    FLAG_ODDR     = ";
    out_py_script += ((eval_cfg.flag_oddr_layout != 0U) ? "True" : "False");
    out_py_script += "\n    Z_SCALE       = ";
    out_py_script += std::to_string(eval_cfg.z_scale_multiplier);
    out_py_script += "\n    OCEAN_LEVEL_Z = ";
    out_py_script += std::to_string(eval_cfg.ocean_level_m * eval_cfg.z_scale_multiplier);
    out_py_script += "\n    OV_LENS       = ";
    out_py_script += std::to_string(eval_cfg.overview_lens_mm);
    out_py_script += "\n    OV_ELEV       = ";
    out_py_script += std::to_string(eval_cfg.overview_elevation_deg);
    out_py_script += "\n    OV_AZIM       = ";
    out_py_script += std::to_string(eval_cfg.overview_azimuth_deg);
    out_py_script += "\n    OV_DFAC       = ";
    out_py_script += std::to_string(eval_cfg.overview_distance_factor);
    out_py_script += "\n    CU_ENABLE     = ";
    out_py_script += ((eval_cfg.flag_enable_closeup != 0U) ? "True" : "False");
    out_py_script += "\n    CU_LENS       = ";
    out_py_script += std::to_string(eval_cfg.closeup_lens_mm);
    out_py_script += "\n    CU_ELEV       = ";
    out_py_script += std::to_string(eval_cfg.closeup_elevation_deg);
    out_py_script += "\n    CU_AZIM       = ";
    out_py_script += std::to_string(eval_cfg.closeup_azimuth_deg);
    out_py_script += "\n    CU_DSCALE     = ";
    out_py_script += std::to_string(eval_cfg.closeup_dist_scale);
    out_py_script += "\n    KEY_ENERGY    = ";
    out_py_script += std::to_string(eval_cfg.key_sun_energy);
    out_py_script += "\n    FILL_ENERGY   = ";
    out_py_script += std::to_string(eval_cfg.fill_sun_energy);
    out_py_script += "\n    ORTHO_PX      = ";
    out_py_script += std::to_string(eval_cfg.ortho_res_px);
    out_py_script += "\n    CU_RES_W      = ";
    out_py_script += std::to_string(eval_cfg.closeup_res_w);
    out_py_script += "\n    CU_RES_H      = ";
    out_py_script += std::to_string(eval_cfg.closeup_res_h);
    out_py_script += "\n    CEL_TYPE      = ";
    out_py_script += std::to_string(static_cast<unsigned>(eval_cfg.celestial_type));
    out_py_script += "\n    PLANET_SEED   = ";
    out_py_script += std::to_string(cfg.planet_seed);
    out_py_script += "\n";

    out_py_script += R"PY(
    terrain_obj = bpy.data.objects.get(TERRAIN_NAME)
    if terrain_obj is None or terrain_obj.type != 'MESH':
        raise RuntimeError(f"[D03] Terrain object missing: {TERRAIN_NAME}")
    ocean_obj = bpy.data.objects.get('Planet_Ocean_Surface')

    os.makedirs(os.path.abspath(EVAL_DIR), exist_ok=True)
    m_dir = os.path.dirname(os.path.abspath(METRICS_PATH))
    if m_dir:
        os.makedirs(m_dir, exist_ok=True)

    n_cells = MAP_W * MAP_H
    biome_arr = np.fromfile(BIOME_PATH, dtype=np.uint8)
    elev_raw  = np.fromfile(COORDS_PATH, dtype=np.int16)
    if biome_arr.size != n_cells or elev_raw.size != n_cells:
        raise RuntimeError(f"[D03] Binary size mismatch: biome={biome_arr.size}, elev={elev_raw.size}, expected={n_cells}")
    river_arr = None
    if RIVER_PATH and os.path.isfile(RIVER_PATH):
        river_tmp = np.fromfile(RIVER_PATH, dtype=np.uint8)
        if river_tmp.size == n_cells:
            river_arr = river_tmp

    mesh = terrain_obj.data
    v_cnt = len(mesh.vertices)
    p_cnt = len(mesh.polygons)
    l_cnt = len(mesh.loops)

    co_flat = np.empty(v_cnt * 3, dtype=np.float64)
    mesh.vertices.foreach_get('co', co_flat)
    pts = co_flat.reshape((v_cnt, 3))

    mat_idx = np.empty(p_cnt, dtype=np.int32)
    mesh.polygons.foreach_get('material_index', mat_idx)
    top_mask = (mat_idx == 0)

    centers_flat = np.empty(p_cnt * 3, dtype=np.float64)
    mesh.polygons.foreach_get('center', centers_flat)
    poly_centers = centers_flat.reshape((p_cnt, 3))

    normals_flat = np.empty(p_cnt * 3, dtype=np.float64)
    mesh.polygons.foreach_get('normal', normals_flat)
    poly_normals = normals_flat.reshape((p_cnt, 3))

    # Map every top polygon strictly to its owning cell (col, row)
    tc = poly_centers[top_mask]
    cx = tc[:, 0]
    cy = tc[:, 1]
    ir0 = np.clip(np.rint(cy / STEP_Y_M).astype(np.int64), 0, MAP_H - 1)
    best_d2 = np.full(cx.shape[0], 1e30, dtype=np.float64)
    best_col = np.zeros(cx.shape[0], dtype=np.int64)
    best_row = np.zeros(cx.shape[0], dtype=np.int64)
    for dr in (-2, -1, 0, 1, 2):
        ir = np.clip(ir0 + dr, 0, MAP_H - 1)
        rr = (MAP_H - 1) - ir
        odd = (rr & 1).astype(np.float64)
        cc = np.clip(np.rint((cx - odd * ODD_X_M) / STEP_X_M).astype(np.int64), 0, MAP_W - 1)
        gx = cc.astype(np.float64) * STEP_X_M + odd * ODD_X_M
        gy = ir.astype(np.float64) * STEP_Y_M
        d2 = (cx - gx) ** 2 + (cy - gy) ** 2
        better = d2 < best_d2
        best_d2 = np.where(better, d2, best_d2)
        best_col = np.where(better, cc, best_col)
        best_row = np.where(better, rr, best_row)
    top_rows = best_row
    top_lin  = top_rows * MAP_W + best_col

    # 1. Build discrete color lookup tables (stored as Linear RGBA for exact Standard-mode render)
    biome_lut = np.zeros((256, 4), dtype=np.float32)
    for bid_i in range(256):
        _, _, rgba_lin = _d03_biome_entry(bid_i)
        biome_lut[bid_i] = rgba_lin

    poly_biome_rgba = np.empty((p_cnt, 4), dtype=np.float32)
    poly_biome_rgba[:] = (0.015, 0.015, 0.018, 1.0)
    poly_biome_rgba[top_mask] = biome_lut[biome_arr[top_lin]]

    # Hydrology & coastal cliff color table mapped directly onto top_lin polygons (avoids n_cells x 4 alloc)
    c_deep  = _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#0A1628"))
    c_shelf = _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#1B4965"))
    c_land  = _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#3A3D42"))
    c_cliff = _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#E63946"))
    c_delta = _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#2ECC71"))
    c_riv1  = _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#00C8FF"))
    c_riv2  = _d03_srgb_to_linear_rgba(*_d03_hex_to_srgb_tuple("#B8FAFF"))

    base_biomes = (biome_arr & 0x7F)
    top_elev = elev_raw[top_lin]
    top_bio  = base_biomes[top_lin]
    top_h = np.empty((top_lin.size, 4), dtype=np.float32)
    top_h[:] = c_land
    top_h[top_elev <= 0] = c_deep
    top_h[(top_elev <= 0) & (top_elev >= -200)] = c_shelf
    if CEL_TYPE == 1:
        top_h[top_bio == 5] = c_cliff
        top_h[top_bio == 6] = c_delta
    if river_arr is not None:
        pop = np.zeros(64, dtype=np.int32)
        for vv in range(64):
            pop[vv] = bin(vv).count('1')
        r_deg_top = pop[(river_arr[top_lin] & 0x3F)]
        top_h[r_deg_top == 1] = c_riv1
        top_h[r_deg_top >= 2] = c_riv2

    poly_hydro_rgba = np.empty((p_cnt, 4), dtype=np.float32)
    poly_hydro_rgba[:] = (0.015, 0.015, 0.018, 1.0)
    poly_hydro_rgba[top_mask] = top_h

    # Map polygon colors -> loop corners cleanly in NumPy
    loop_starts = np.empty(p_cnt, dtype=np.int32)
    loop_totals = np.empty(p_cnt, dtype=np.int32)
    mesh.polygons.foreach_get('loop_start', loop_starts)
    mesh.polygons.foreach_get('loop_total', loop_totals)
    is_contig = (p_cnt == 0) or (loop_starts[0] == 0 and np.array_equal(loop_starts[1:], loop_starts[:-1] + loop_totals[:-1]))
    if is_contig:
        loop_poly_idx = np.repeat(np.arange(p_cnt, dtype=np.int32), loop_totals)
    else:
        loop_poly_idx = np.empty(l_cnt, dtype=np.int32)
        for pi in range(p_cnt):
            s = int(loop_starts[pi])
            t = int(loop_totals[pi])
            loop_poly_idx[s:s + t] = pi

    for attr_name, poly_src in (('EvalBiomeColor', poly_biome_rgba), ('EvalHydroColor', poly_hydro_rgba)):
        existing = mesh.color_attributes.get(attr_name)
        if existing is not None:
            mesh.color_attributes.remove(existing)
        ca = mesh.color_attributes.new(name=attr_name, type='FLOAT_COLOR', domain='CORNER')
        ca.data.foreach_set('color', poly_src[loop_poly_idx].ravel())
    mesh.update()

    # 2. Measure real 3D geometry & topology metrics
    bm_chk = bmesh.new()
    try:
        bm_chk.from_mesh(mesh)
        bm_chk.verts.ensure_lookup_table()
        bm_chk.edges.ensure_lookup_table()
        bm_chk.faces.ensure_lookup_table()
        non_manifold_edges = sum(
            1 for e in bm_chk.edges if len(e.link_faces) > 2 or len(e.link_faces) == 0
        )
        b_edges_chk = [e for e in bm_chk.edges if len(e.link_faces) == 1]
        boundary_edges = len(b_edges_chk)
        b_adj_chk = {}
        for e in b_edges_chk:
            v0, v1 = e.verts[0], e.verts[1]
            b_adj_chk.setdefault(v0, []).append(v1)
            b_adj_chk.setdefault(v1, []).append(v0)
        boundary_pinch_verts = sum(1 for nbrs in b_adj_chk.values() if len(nbrs) != 2)
        visited_chk = set()
        boundary_loops = 0
        for sv in b_adj_chk.keys():
            if sv in visited_chk:
                continue
            boundary_loops += 1
            st = [sv]
            visited_chk.add(sv)
            while st:
                cv = st.pop()
                for nv in b_adj_chk.get(cv, ()):
                    if nv not in visited_chk:
                        visited_chk.add(nv)
                        st.append(nv)
        internal_holes = max(0, boundary_loops - 1)
        duplicate_faces = len(bm_chk.faces) - len({frozenset(v.index for v in f.verts) for f in bm_chk.faces})
    finally:
        bm_chk.free()

    top_normals_z = np.clip(np.abs(poly_normals[top_mask, 2]), 0.0, 1.0)
    slope_all_deg = np.degrees(np.arccos(top_normals_z))
    land_poly_mask = (elev_raw[top_lin] > 0)
    slope_land_deg = slope_all_deg[land_poly_mask] if np.any(land_poly_mask) else np.zeros(1, dtype=np.float64)

    macro_stride = int(terrain_obj.get("macro_stride", 1))
    eval_stride = int(math.ceil(math.sqrt(float(n_cells) / 400000.0))) if n_cells > 1000000 else 1
    elev_2d_full = elev_raw.reshape(MAP_H, MAP_W)
    elev_2d = elev_2d_full[::eval_stride, ::eval_stride]
    SH, SW = elev_2d.shape
    s_elev_1d = elev_2d.ravel()
    s_biome_1d = base_biomes.reshape(MAP_H, MAP_W)[::eval_stride, ::eval_stride].ravel()
    s_river_1d = river_arr.reshape(MAP_H, MAP_W)[::eval_stride, ::eval_stride].ravel() if river_arr is not None else None

    nbrs = _d03_build_oddr_neighbors(SW, SH) if FLAG_ODDR else _d03_build_oddq_neighbors(SW, SH)
    nbr_elev = s_elev_1d[nbrs] # (6, SH, SW)
    coast_mask_2d = (elev_2d > 0) & np.any(nbr_elev <= 0, axis=0)
    coast_flat_mask = coast_mask_2d.ravel()
    s_area = eval_stride * eval_stride
    coast_cell_count = int(coast_flat_mask.sum()) * s_area

    # Map per-cell max 3D slope across polygons belonging to that cell
    cell_max_slope_deg = np.zeros(n_cells, dtype=np.float64)
    np.maximum.at(cell_max_slope_deg, top_lin, slope_all_deg)
    if eval_stride == 1 and macro_stride == 1:
        coast_slopes = cell_max_slope_deg[coast_flat_mask] if coast_cell_count > 0 else np.zeros(1, dtype=np.float64)
    else:
        top_sr = np.clip((top_lin // MAP_W) // eval_stride, 0, SH - 1)
        top_sc = np.clip((top_lin % MAP_W) // eval_stride, 0, SW - 1)
        c_top = slope_all_deg[coast_mask_2d[top_sr, top_sc]]
        coast_slopes = c_top if c_top.size > 0 else np.zeros(1, dtype=np.float64)
    coast_steep_30_cnt = int((coast_slopes > 30.0).sum()) if coast_cell_count > 0 and coast_slopes.size > 0 else 0
    coast_cliff_id_cnt = int(((s_biome_1d == 5) & coast_flat_mask).sum()) * s_area if coast_cell_count > 0 else 0

    nbr_max = np.max(nbr_elev, axis=0)
    nbr_mean = np.mean(nbr_elev.astype(np.float64), axis=0)
    spike_mask = (elev_2d > nbr_max) & ((elev_2d.astype(np.float64) - nbr_mean) > 1200.0)
    spike_count = int(spike_mask.sum())

    # Horizontal climate band discontinuity score (polar 8% excluded)
    polar_m = max(2, int(SH * 0.08))
    biome_2d = s_biome_1d.reshape(SH, SW)
    row_band_scores = []
    min_row_land = max(10, SW // 20)
    for sr in range(polar_m + 1, max(polar_m + 1, SH - polar_m)):
        both_land = (elev_2d[sr] > 0) & (elev_2d[sr - 1] > 0)
        cnt_bl = int(both_land.sum())
        if cnt_bl >= min_row_land:
            r_orig = min(MAP_H - 1, sr * eval_stride)
            mm = float(np.mean(biome_2d[sr, both_land] != biome_2d[sr - 1, both_land])) * 100.0
            lat_deg = 90.0 - 180.0 * ((r_orig + 0.5) / float(MAP_H))
            row_band_scores.append((mm, r_orig, lat_deg, cnt_bl * eval_stride))
    row_band_scores.sort(reverse=True, key=lambda x: x[0])

    comp_sizes_s, midlat_stepping, midlat_medium, midlat_oversized, _, _ = _d03_count_continents_and_rivers(
        s_elev_1d, s_river_1d, nbrs, SW, SH
    )
    comp_sizes = [sz * s_area for sz in comp_sizes_s]
    if river_arr is not None:
        r_bits_full = (river_arr & 0x3F)
        river_cell_cnt = int((r_bits_full > 0).sum())
        pop64 = np.array([bin(vv).count('1') for vv in range(64)], dtype=np.int64)
        river_bit_sum = int(pop64[r_bits_full].sum())
    else:
        river_cell_cnt = 0
        river_bit_sum = 0
    polar_ice_river_cnt = int((((base_biomes == 12) | (base_biomes == 13) | ((CEL_TYPE == 2) & (base_biomes == 20))) & ((river_arr & 0x3F) > 0)).sum()) if river_arr is not None else 0
    land_cell_cnt = int((elev_raw > 0).sum())
    shelf_cell_cnt = int(((elev_raw <= 0) & (elev_raw >= -200)).sum())
    alpine_cell_cnt = int((elev_raw >= 2200).sum())
    top_z_m = (pts[:, 2] - OCEAN_LEVEL_Z) / Z_SCALE

    def _pcts(arr):
        return (
            float(np.min(arr)), float(np.max(arr)), float(np.mean(arr)),
            float(np.percentile(arr, 10)), float(np.percentile(arr, 50)),
            float(np.percentile(arr, 90)), float(np.percentile(arr, 95)),
            float(np.percentile(arr, 99)),
        )

    all_s = _pcts(slope_all_deg)
    land_s = _pcts(slope_land_deg)
    h_b0 = float(np.mean(slope_land_deg < 5.0) * 100.0)
    h_b1 = float(np.mean((slope_land_deg >= 5.0) & (slope_land_deg < 15.0)) * 100.0)
    h_b2 = float(np.mean((slope_land_deg >= 15.0) & (slope_land_deg < 30.0)) * 100.0)
    h_b3 = float(np.mean((slope_land_deg >= 30.0) & (slope_land_deg < 45.0)) * 100.0)
    h_b4 = float(np.mean(slope_land_deg >= 45.0) * 100.0)

    ocean_v_cnt = len(ocean_obj.data.vertices) if (ocean_obj is not None and ocean_obj.type == 'MESH') else 0
    ocean_valid = ocean_obj.data.validate(verbose=False) if (ocean_obj is not None and ocean_obj.type == 'MESH') else False

    lines = []
    lines.append("================================================================================")
    lines.append(" Real 3D Model Quantitative Evaluation Report (eval_3d_metrics.txt)")
    lines.append("================================================================================")
    lines.append(f"Celestial Type    : {CEL_TYPE}")
    lines.append(f"Seed              : 0x{PLANET_SEED:08X} ({PLANET_SEED})")
    lines.append(f"Grid Dimensions   : {MAP_W} x {MAP_H} ({n_cells} cells), Z_SCALE={Z_SCALE:.1f}x")
    lines.append("Grid Layout       : Flat-Topped Row-Stagger (148.0x125.8km, pitch 222.0x62.9km, odd-row X+111.0km)")
    if macro_stride > 1 or eval_stride > 1:
        lines.append(f"Stride Scaling    : Mesh Macro Stride={macro_stride}, Eval Sampling Stride={eval_stride}")
    lines.append("")
    lines.append("[1. 3D Mesh Integrity]")
    lines.append(f"Terrain Object    : {TERRAIN_NAME}")
    lines.append(f"Mesh Mode         : {'Open-Sheet (Single Layer)' if (len(mesh.materials) == 1 and int(top_mask.sum()) == p_cnt) else 'Diorama-Solid'}")
    lines.append(f"Materials         : {len(mesh.materials)}")
    lines.append(f"Total Vertices    : {v_cnt}")
    lines.append(f"Total Faces       : {p_cnt} (TopSurface={int(top_mask.sum())}, Pedestal={p_cnt - int(top_mask.sum())})")
    lines.append(f"Non-Manifold Edges: {non_manifold_edges}")
    lines.append(f"Boundary Edges    : {boundary_edges} (Loops={boundary_loops}, InternalHoles={internal_holes}, PinchVerts={boundary_pinch_verts})")
    lines.append(f"Duplicate Faces   : {duplicate_faces}")
    lines.append(f"Ocean Object      : {'Present' if ocean_obj is not None else 'Absent'} (verts={ocean_v_cnt}, had_invalid_fix={ocean_valid})")
    lines.append("")
    lines.append("[2. Real 3D Polygon True-Normal Slope Distribution (Z_SCALE-space)]")
    lines.append(f"All Top Polys     : mean={all_s[2]:.2f} deg, P90={all_s[5]:.2f}, P95={all_s[6]:.2f}, P99={all_s[7]:.2f}, max={all_s[1]:.2f}")
    lines.append(f"Land Top Polys    : mean={land_s[2]:.2f} deg, P50={land_s[4]:.2f}, P90={land_s[5]:.2f}, P95={land_s[6]:.2f}, P99={land_s[7]:.2f}, max={land_s[1]:.2f}")
    lines.append(f"Land Slope Hist   : <5°={h_b0:.2f}% | 5-15°={h_b1:.2f}% | 15-30°={h_b2:.2f}% | 30-45°={h_b3:.2f}% | >45°={h_b4:.2f}%")
    lines.append("")
    lines.append("[3. Coastline Cliff & Terrain Spike Indicators]")
    lines.append(f"Coast Land Cells  : {coast_cell_count}")
    if coast_cell_count > 0 and coast_slopes.size > 0:
        lines.append(f"Coast Max-3D-Slope: mean={float(np.mean(coast_slopes)):.2f} deg, P90={float(np.percentile(coast_slopes, 90)):.2f} deg")
        lines.append(f"Coast Cliff >30°  : {coast_steep_30_cnt} ({coast_steep_30_cnt * 100.0 / max(1, int(coast_slopes.size)):.2f}% of coast polys)")
        lines.append(f"Coast Cliff Biome : {coast_cliff_id_cnt} ({coast_cliff_id_cnt * 100.0 / coast_cell_count:.2f}% of coast cells)")
    lines.append(f"Isolated Spikes   : {spike_count} cells (>1200m above 6-nbr mean & higher than all nbrs)")
    lines.append("")
    lines.append("[4. Elevation Statistics (meters)]")
    lines.append(f"Raw Elev (m)      : min={int(elev_raw.min())}, p10={float(np.percentile(elev_raw, 10)):.1f}, p50={float(np.percentile(elev_raw, 50)):.1f}, mean={float(np.mean(elev_raw)):.1f}, p90={float(np.percentile(elev_raw, 90)):.1f}, p99={float(np.percentile(elev_raw, 99)):.1f}, max={int(elev_raw.max())}")
    lines.append(f"Mesh 3D Z /Scale  : min={float(top_z_m.min()):.1f}, max={float(top_z_m.max()):.1f}")
    lines.append(f"Land (>0m)        : {land_cell_cnt} ({land_cell_cnt * 100.0 / n_cells:.2f}%)")
    lines.append(f"Shelf (-200..0m)  : {shelf_cell_cnt} ({shelf_cell_cnt * 100.0 / n_cells:.2f}%)")
    lines.append(f"Alpine (>=2200m)  : {alpine_cell_cnt} ({alpine_cell_cnt * 100.0 / n_cells:.2f}%)")
    lines.append("")
    lines.append("[5. Biome Area Breakdown (Color Legend -> EvalBiomeColor)]")
    lines.append(f"{'ID':>4} {'Name':<24} {'Color':<8} {'Cells':>9} {'Global%':>8} {'Land%':>8}")
    uniq_ids, uniq_cnts = np.unique(biome_arr, return_counts=True)
    for bid_v, cnt_v in zip(uniq_ids.tolist(), uniq_cnts.tolist()):
        bname, bhex, _ = _d03_biome_entry(bid_v)
        g_pct = cnt_v * 100.0 / n_cells
        l_mask_cnt = int(((biome_arr == bid_v) & (elev_raw > 0)).sum())
        l_pct = (l_mask_cnt * 100.0 / land_cell_cnt) if land_cell_cnt > 0 else 0.0
        lines.append(f"{bid_v:4d} {bname:<24} {bhex:<8} {cnt_v:9d} {g_pct:7.2f}% {l_pct:7.2f}%")
    lines.append("")
    lines.append("[6. Latitude Row Climate Discontinuity Top-5 (Horizontal Band Indicator)]")
    if row_band_scores:
        avg_mm = sum(x[0] for x in row_band_scores) / len(row_band_scores)
        lines.append(f"Mean Row Mismatch : {avg_mm:.2f}% (over {len(row_band_scores)} mid-latitude rows)")
        for mm, r_idx, lat_d, cnt_bl in row_band_scores[:5]:
            lines.append(f"  Row {r_idx:3d} (lat {lat_d:+6.1f} deg, land_pairs={cnt_bl:3d}): {mm:5.2f}% mismatch vs row-1")
    else:
        lines.append("Mean Row Mismatch : N/A (insufficient mid-latitude land rows)")
    lines.append("")
    lines.append("[7. Continents & Hydrology Summary]")
    lines.append(f"Land Components   : {len(comp_sizes)} total, {sum(1 for s in comp_sizes if s >= 20)} (>=20 cells)")
    if comp_sizes:
        top3 = ", ".join(f"{s} ({s * 100.0 / max(1, land_cell_cnt):.1f}%)" for s in comp_sizes[:3])
        lines.append(f"Largest Continents: {top3}")
    step_top8 = ", ".join(f"{sz}(max={me}m)" for sz, me, _ in midlat_stepping[:8]) if midlat_stepping else "none"
    med_str   = ", ".join(f"{sz}(max={me}m)" for sz, me, _ in midlat_medium[:5]) if midlat_medium else "none"
    over_str  = ", ".join(f"{sz}(max={me}m)" for sz, me, _ in midlat_oversized[:5]) if midlat_oversized else "none"
    lines.append(f"Stepping-Stone Islands (4..119 cells, |lat|<70°) : {len(midlat_stepping)} -> [{step_top8}]")
    lines.append(f"Medium Island Nations (120..280 cells, |lat|<70°): {len(midlat_medium)} -> [{med_str}]")
    lines.append(f"Oversized Islands (281..2500 cells, |lat|<70°)   : {len(midlat_oversized)} -> [{over_str}]")
    lines.append(f"River Edge Cells  : {river_cell_cnt} ({river_cell_cnt * 100.0 / max(1, land_cell_cnt):.2f}% of land), active_dir_flags={river_bit_sum}, approx_segments={river_bit_sum // 2}")
    lines.append(f"Polar Ice River Cells: {polar_ice_river_cnt} (must be 0 on Polar_Ice_Sheet/Polar_Sea_Ice)")
    # 3. Compute camera geometry early for board aspect & metrics reporting
    if '_fb04_compute_world_bbox' in globals():
        min_co, max_co, bbox_center, scene_diag = _fb04_compute_world_bbox(terrain_obj)
    else:
        corners = [terrain_obj.matrix_world @ Vector(c) for c in terrain_obj.bound_box]
        min_co = Vector((min(v.x for v in corners), min(v.y for v in corners), min(v.z for v in corners)))
        max_co = Vector((max(v.x for v in corners), max(v.y for v in corners), max(v.z for v in corners)))
        bbox_center = (min_co + max_co) * 0.5
        scene_diag = max((max_co - min_co).length, 1.0)
    span_x = max(1.0, float(max_co.x - min_co.x))
    span_y = max(1.0, float(max_co.y - min_co.y))
    overview_dist = scene_diag * OV_DFAC

    lines.append("")
    lines.append("[8. Game-Board Aspect & GLB Single-WebP Audit]")
    lines.append(f"Board Span (km)   : {span_x / 1000.0:.1f} x {span_y / 1000.0:.1f}")
    lines.append(f"Aspect Ratio (W:H): {span_x / span_y:.3f} : 1")
    row_lats = 90.0 - 180.0 * ((np.arange(MAP_H, dtype=np.float64) + 0.5) / float(MAP_H))
    sp_mask = (row_lats < -75.0)
    np_mask = (row_lats > 75.0)
    if np.any(sp_mask):
        sp_elev = elev_2d_full[sp_mask]
        lines.append(f"South Pole (<-75°): land_pct={(sp_elev > 0).mean() * 100.0:.1f}%, mean={sp_elev.mean():.1f}m, max={int(sp_elev.max())}m")
    if np.any(np_mask):
        np_elev = elev_2d_full[np_mask]
        lines.append(f"North Pole (>+75°): land_pct={(np_elev > 0).mean() * 100.0:.1f}%, mean={np_elev.mean():.1f}m, max={int(np_elev.max())}m")
    psi_mask = (base_biomes == 13)
    psi_cnt = int(psi_mask.sum())
    if psi_cnt > 0:
        psi_e = elev_raw[psi_mask]
        lines.append(f"Polar_Sea_Ice     : {psi_cnt} cells [{int(psi_e.min())}m..{int(psi_e.max())}m]")
    else:
        lines.append("Polar_Sea_Ice     : 0 cells")
    if GLB_PATH and os.path.isfile(GLB_PATH):
        with open(os.path.abspath(GLB_PATH), 'rb') as f_glb:
            magic, _, glb_len = struct.unpack('<4sII', f_glb.read(12))
            jlen, jtype = struct.unpack('<I4s', f_glb.read(8))
            g = json.loads(f_glb.read(jlen)) if (magic == b'glTF' and jtype == b'JSON') else {}
        imgs = g.get('images', [])
        mimes = [im.get('mimeType', '?') for im in imgs]
        png_cnt = sum(1 for m in mimes if 'png' in m.lower())
        webp_cnt = sum(1 for m in mimes if 'webp' in m.lower())
        single_ok = (len(imgs) == 1 and webp_cnt == 1 and png_cnt == 0)
        lines.append(f"GLB Bytes         : {glb_len}")
        lines.append(f"Embedded Images   : {len(imgs)} (MIME Types={mimes}, PNG Count={png_cnt})")
        lines.append(f"Single-WebP Check : {'PASS' if single_ok else 'FAIL'}")
    else:
        lines.append("Single-WebP Check : SKIPPED (no GLB)")

    lines.append("================================================================================")

    with open(os.path.abspath(METRICS_PATH), 'w', encoding='utf-8') as f_met:
        f_met.write("\n".join(lines) + "\n")

    closeup_target = None
    closeup_dist = overview_dist * CU_DSCALE
    if CU_ENABLE and '_fb04_find_largest_continent_target' in globals():
        closeup_target, _ = _fb04_find_largest_continent_target(
            terrain_obj, pts, MAP_W, MAP_H, STEP_X_M, STEP_Y_M, ODD_Y_M,
            CENTER_GROUP, OCEAN_LEVEL_Z, bbox_center, ODD_X_M, FLAG_ODDR, CEL_TYPE
        )
    elif CU_ENABLE:
        closeup_target = bbox_center.copy()

    # 4. Snapshot scene state & execute 5 diagnostic 3D shader passes
    scene = bpy.context.scene
    _d03_select_render_engine(scene)
    orig_mat0 = mesh.materials[0] if len(mesh.materials) > 0 else None
    orig_view_tx = scene.view_settings.view_transform
    orig_look = scene.view_settings.look
    orig_exposure = scene.view_settings.exposure
    orig_ocean_hide = ocean_obj.hide_render if ocean_obj is not None else None
    bg_node = scene.world.node_tree.nodes.get('Background') if (scene.world and scene.world.node_tree) else None
    orig_bg_col = tuple(bg_node.inputs[0].default_value) if bg_node is not None else None
    orig_bg_str = float(bg_node.inputs[1].default_value) if bg_node is not None else None

    if len(mesh.materials) == 0:
        mesh.materials.append(None)

    created_mats = []
    rendered_paths = []
    try:
        mat_height = _d03_build_heightmap_material('__D03_EvalHeightmap', OCEAN_LEVEL_Z, Z_SCALE)
        mat_biome  = _d03_build_attr_emission_material('__D03_EvalBiome', 'EvalBiomeColor', shaded=False)
        mat_slope  = _d03_build_slope_material('__D03_EvalSlope')
        mat_clay   = _d03_build_clay_material('__D03_EvalClay')
        mat_hydro  = _d03_build_attr_emission_material('__D03_EvalHydro', 'EvalHydroColor', shaded=True)
        created_mats = [mat_height, mat_biome, mat_slope, mat_clay, mat_hydro]

        def _set_emission_scene():
            if ocean_obj is not None:
                ocean_obj.hide_render = True
            try:
                scene.view_settings.view_transform = 'Standard'
            except Exception:
                pass
            try:
                scene.view_settings.look = 'None'
            except Exception:
                pass
            scene.view_settings.exposure = 0.0
            if bg_node is not None:
                bg_node.inputs[0].default_value = (0.010, 0.012, 0.016, 1.0)
                bg_node.inputs[1].default_value = 0.50

        emission_passes = [
            ('heightmap', mat_height),
            ('biome',     mat_biome),
            ('slope',     mat_slope),
            ('hydrology', mat_hydro),
        ]
        _set_emission_scene()
        for tag, eval_mat in emission_passes:
            mesh.materials[0] = eval_mat
            mesh.update()
            ortho_out = os.path.join(EVAL_DIR, f"eval_3d_{tag}_ortho.png")
            _d03_render_ortho(ortho_out, (bbox_center.x, bbox_center.y), max_co.z, span_x, span_y, scene_diag, ORTHO_PX)
            rendered_paths.append(ortho_out)
            if CU_ENABLE and closeup_target is not None:
                cu_out = os.path.join(EVAL_DIR, f"eval_3d_{tag}_closeup.png")
                _d03_render_persp(cu_out, closeup_target, closeup_dist, CU_LENS, CU_ELEV, CU_AZIM, CU_RES_W, CU_RES_H, scene_diag)
                rendered_paths.append(cu_out)

        # Pass 4: Matte Clay Relief (preserve ocean surface & add NW/SE lights under AgX)
        if ocean_obj is not None:
            ocean_obj.hide_render = False
        try:
            scene.view_settings.view_transform = orig_view_tx
        except Exception:
            pass
        try:
            scene.view_settings.look = orig_look
        except Exception:
            pass
        scene.view_settings.exposure = orig_exposure
        if bg_node is not None:
            bg_node.inputs[0].default_value = (0.018, 0.022, 0.032, 1.0)
            bg_node.inputs[1].default_value = 0.55

        key_d = bpy.data.lights.new('__D03_KeySun', type='SUN')
        key_d.energy = KEY_ENERGY
        key_d.color  = (1.0, 0.96, 0.91)
        key_d.angle  = math.radians(2.2)
        key_o = bpy.data.objects.new('__D03_KeySun', key_d)
        key_o.rotation_euler = (math.radians(54.0), 0.0, math.radians(-130.0))
        scene.collection.objects.link(key_o)

        fill_d = bpy.data.lights.new('__D03_FillSun', type='SUN')
        fill_d.energy = FILL_ENERGY
        fill_d.color  = (0.78, 0.88, 1.0)
        fill_d.angle  = math.radians(12.0)
        fill_o = bpy.data.objects.new('__D03_FillSun', fill_d)
        fill_o.rotation_euler = (math.radians(60.0), 0.0, math.radians(50.0))
        scene.collection.objects.link(fill_o)

        try:
            mesh.materials[0] = mat_clay
            mesh.update()
            clay_ov = os.path.join(EVAL_DIR, "eval_3d_clay_overview.png")
            _d03_render_persp(clay_ov, bbox_center, overview_dist, OV_LENS, OV_ELEV, OV_AZIM, CU_RES_W, CU_RES_H, scene_diag)
            rendered_paths.append(clay_ov)
            if CU_ENABLE and closeup_target is not None:
                clay_cu = os.path.join(EVAL_DIR, "eval_3d_clay_closeup.png")
                _d03_render_persp(clay_cu, closeup_target, closeup_dist, CU_LENS, CU_ELEV, CU_AZIM, CU_RES_W, CU_RES_H, scene_diag)
                rendered_paths.append(clay_cu)

            # Pass 5 & 6: Real-textured overview, HoI4 tactical, dynamic sun lighting, low coast relief, polar/edge, surface zoom & islands (AgX)
            mesh.materials[0] = orig_mat0
            mesh.update()

            shaded_ortho_out = os.path.join(EVAL_DIR, "eval_3d_shaded_ortho.png")
            _d03_render_ortho(shaded_ortho_out, (bbox_center.x, bbox_center.y), max_co.z, span_x, span_y, scene_diag, ORTHO_PX)
            rendered_paths.append(shaded_ortho_out)

            def _d03_grid_cr_to_xy(cols_arr, rows_arr):
                c_f = np.asarray(cols_arr, dtype=np.float64)
                r_i = np.rint(np.asarray(rows_arr, dtype=np.float64)).astype(np.int64)
                ir_f = float(MAP_H - 1) - np.asarray(rows_arr, dtype=np.float64)
                if FLAG_ODDR:
                    return (c_f + ((r_i & 1).astype(np.float64) * 0.5)) * STEP_X_M, ir_f * STEP_Y_M
                c_i = np.rint(c_f).astype(np.int64)
                return c_f * STEP_X_M, (ir_f + ((c_i & 1).astype(np.float64) * 0.5)) * STEP_Y_M

            def _d03_cells_center_cr(cell_indices):
                ca = np.asarray(cell_indices, dtype=np.int64)
                rs = (ca // SW) * eval_stride
                cs = (ca % SW) * eval_stride
                c0 = int(cs[0])
                dc = ((cs - c0 + MAP_W // 2) % MAP_W) - (MAP_W // 2)
                mean_c = (float(c0) + float(np.mean(dc))) % float(MAP_W)
                mean_r = float(np.mean(rs))
                return mean_c, mean_r

            def _d03_cells_target_vec(cell_indices):
                ca = np.asarray(cell_indices, dtype=np.int64)
                mean_c, mean_r = _d03_cells_center_cr(ca)
                orig_ca = np.clip((ca // SW) * eval_stride, 0, MAP_H - 1) * MAP_W + np.clip((ca % SW) * eval_stride, 0, MAP_W - 1)
                mean_z = float(np.mean(elev_raw[orig_ca])) * Z_SCALE
                gx, gy = _d03_grid_cr_to_xy(mean_c, mean_r)
                return Vector((float(gx), float(gy), mean_z))

            anchor_cu = closeup_target if closeup_target is not None else bbox_center
            all_rows = np.repeat(np.arange(0, MAP_H, eval_stride, dtype=np.int64), SW)
            all_cols = np.tile(np.arange(0, MAP_W, eval_stride, dtype=np.int64), SH)
            s_elev_cand = s_elev_1d
            s_bio_cand = s_biome_1d
            s_max_slope_1d = cell_max_slope_deg.reshape(MAP_H, MAP_W)[::eval_stride, ::eval_stride].ravel() if eval_stride > 1 else cell_max_slope_deg
            mid_mask = (np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 62.0) & (s_elev_cand >= 60) & (s_elev_cand <= 1100)
            if CEL_TYPE == 2:
                zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 62.0) & ((s_bio_cand == 18) | (s_bio_cand == 16)))
            elif CEL_TYPE == 3:
                zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 62.0) & ((s_bio_cand == 24) | (s_bio_cand == 25)))
                if zoom_cands.size == 0:
                    zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 62.0) & (s_bio_cand == 23))
            elif CEL_TYPE == 4:
                zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 62.0) & ((s_bio_cand == 30) | (s_bio_cand == 29) | (s_bio_cand == 34)))
                if zoom_cands.size == 0:
                    zoom_cands = np.flatnonzero(mid_mask & (s_bio_cand == 32))
            elif CEL_TYPE == 5:
                zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 62.0) & (s_bio_cand == 36))
                if zoom_cands.size == 0:
                    zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 62.0) & (s_bio_cand == 35))
            elif CEL_TYPE == 6:
                zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 62.0) & (s_bio_cand == 47))
                if zoom_cands.size == 0:
                    zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 62.0) & (s_bio_cand == 43))
                if zoom_cands.size == 0:
                    zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 62.0) & (s_bio_cand == 48))
            elif CEL_TYPE == 7:
                zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & (s_bio_cand == 51))
                if zoom_cands.size == 0:
                    zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & (s_bio_cand == 54))
                if zoom_cands.size == 0:
                    zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & (s_bio_cand == 52))
            elif CEL_TYPE == 8:
                zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & (s_bio_cand == 60))
                if zoom_cands.size == 0:
                    zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & (s_bio_cand == 61))
                if zoom_cands.size == 0:
                    zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & (s_bio_cand == 62))
            elif CEL_TYPE == 9:
                zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & ((s_bio_cand == 66) | (s_bio_cand == 68)))
                if zoom_cands.size == 0:
                    zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & (s_bio_cand == 70))
            elif CEL_TYPE == 10:
                zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & (s_elev_cand >= 40) & ((s_bio_cand == 75) | (s_bio_cand == 76)))
                if zoom_cands.size == 0:
                    zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & (s_elev_cand >= 40) & ((s_bio_cand == 74) | (s_bio_cand == 72)))
            elif CEL_TYPE == 11:
                zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & ((s_bio_cand == 79) | (s_bio_cand == 81) | (s_bio_cand == 84)))
                if zoom_cands.size == 0:
                    zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & (s_bio_cand == 80))
            elif CEL_TYPE == 12:
                zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & (s_elev_cand >= 100) & ((s_bio_cand == 87) | (s_bio_cand == 90)))
                if zoom_cands.size == 0:
                    zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & (s_bio_cand == 86))
            elif CEL_TYPE == 13:
                zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & ((s_bio_cand == 97) | (s_bio_cand == 99) | (s_bio_cand == 100)))
                if zoom_cands.size == 0:
                    zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & (s_bio_cand == 96))
            elif CEL_TYPE == 14:
                zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & ((s_bio_cand == 104) | (s_bio_cand == 106) | (s_bio_cand == 108)))
                if zoom_cands.size == 0:
                    zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & (s_bio_cand == 105))
            elif CEL_TYPE == 15:
                zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & ((s_bio_cand == 113) | (s_bio_cand == 111) | (s_bio_cand == 116) | (s_bio_cand == 117)))
                if zoom_cands.size == 0:
                    zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & (s_bio_cand == 114))
            elif CEL_TYPE == 16:
                zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & ((s_bio_cand == 119) | (s_bio_cand == 120) | (s_bio_cand == 122) | (s_bio_cand == 124)))
                if zoom_cands.size == 0:
                    zoom_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 58.0) & (s_bio_cand == 123))
            else:
                zoom_cands = np.flatnonzero(mid_mask & (s_bio_cand == 8))
                if zoom_cands.size == 0:
                    zoom_cands = np.flatnonzero(mid_mask & ((s_bio_cand == 7) | (s_bio_cand == 9)))
            if zoom_cands.size > 0:
                zc_r = all_rows[zoom_cands]
                zc_c = all_cols[zoom_cands]
                zx, zy = _d03_grid_cr_to_xy(zc_c, zc_r)
                d2_z = (zx - float(anchor_cu.x)) ** 2 + (zy - float(anchor_cu.y)) ** 2
                best_k = int(np.argmin(d2_z))
                z_lin = int(zoom_cands[best_k])
                surface_zoom_target = Vector((float(zx[best_k]), float(zy[best_k]), float(s_elev_cand[z_lin]) * Z_SCALE))
            else:
                surface_zoom_target = anchor_cu.copy()

            island_dist = overview_dist * 0.28
            if CEL_TYPE == 3:
                ch_cands = np.flatnonzero((np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 55.0) & ((s_bio_cand == 26) | (s_bio_cand == 27)))
                if ch_cands.size > 0:
                    ch_r = all_rows[ch_cands]
                    ch_c = all_cols[ch_cands]
                    in_int = (ch_c > MAP_W * 0.16) & (ch_c < MAP_W * 0.84)
                    if np.any(in_int):
                        ch_cands = ch_cands[in_int]
                        ch_r = all_rows[ch_cands]
                        ch_c = all_cols[ch_cands]
                    cx_a, cy_a = _d03_grid_cr_to_xy(ch_c, ch_r)
                    d2_c = (cx_a - float(anchor_cu.x)) ** 2 + (cy_a - float(anchor_cu.y)) ** 2
                    best_ci = int(np.argmin(d2_c))
                    island_target = Vector((float(cx_a[best_ci]), float(cy_a[best_ci]), float(s_elev_cand[int(ch_cands[best_ci])]) * Z_SCALE))
                    island_dist = overview_dist * 0.24
                else:
                    island_target = anchor_cu.copy()
            elif CEL_TYPE == 4:
                ti_cands = np.flatnonzero((s_bio_cand == 31) | ((s_bio_cand == 28) & (np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) > 52.0)))
                if ti_cands.size > 0:
                    ti_r = all_rows[ti_cands]
                    ti_c = all_cols[ti_cands]
                    in_int = (ti_c > MAP_W * 0.14) & (ti_c < MAP_W * 0.86)
                    if np.any(in_int):
                        ti_cands = ti_cands[in_int]
                        ti_r = all_rows[ti_cands]
                        ti_c = all_cols[ti_cands]
                    tx_a, ty_a = _d03_grid_cr_to_xy(ti_c, ti_r)
                    d2_t = (tx_a - float(anchor_cu.x)) ** 2 + (ty_a - float(anchor_cu.y)) ** 2
                    best_ti = int(np.argmin(d2_t))
                    island_target = Vector((float(tx_a[best_ti]), float(ty_a[best_ti]), max(0.0, float(s_elev_cand[int(ti_cands[best_ti])])) * Z_SCALE))
                    island_dist = overview_dist * 0.26
                else:
                    island_target = anchor_cu.copy()
            elif CEL_TYPE == 5:
                pl_cands = np.flatnonzero((s_bio_cand == 40) | (s_bio_cand == 37))
                if pl_cands.size > 0:
                    pl_r = all_rows[pl_cands]
                    pl_c = all_cols[pl_cands]
                    in_int = (pl_c > MAP_W * 0.14) & (pl_c < MAP_W * 0.86)
                    if np.any(in_int):
                        pl_cands = pl_cands[in_int]
                        pl_r = all_rows[pl_cands]
                        pl_c = all_cols[pl_cands]
                    px_a, py_a = _d03_grid_cr_to_xy(pl_c, pl_r)
                    dome_only = np.flatnonzero(s_bio_cand[pl_cands] == 40)
                    if dome_only.size > 0:
                        best_pi = int(dome_only[len(dome_only) // 2])
                    else:
                        d2_p = (px_a - float(anchor_cu.x)) ** 2 + (py_a - float(anchor_cu.y)) ** 2
                        best_pi = int(np.argmin(d2_p))
                    island_target = Vector((float(px_a[best_pi]), float(py_a[best_pi]), max(0.0, float(s_elev_cand[int(pl_cands[best_pi])])) * Z_SCALE))
                    island_dist = overview_dist * 0.25
                else:
                    island_target = anchor_cu.copy()
            elif CEL_TYPE == 6:
                rg_cands = np.flatnonzero((s_bio_cand == 47) | (s_bio_cand == 43))
                if rg_cands.size > 0:
                    rg_r = all_rows[rg_cands]
                    rg_c = all_cols[rg_cands]
                    in_int = (rg_c > MAP_W * 0.14) & (rg_c < MAP_W * 0.86)
                    if np.any(in_int):
                        rg_cands = rg_cands[in_int]
                        rg_r = all_rows[rg_cands]
                        rg_c = all_cols[rg_cands]
                    rx_a, ry_a = _d03_grid_cr_to_xy(rg_c, rg_r)
                    mound_only = np.flatnonzero(s_bio_cand[rg_cands] == 47)
                    if mound_only.size > 0:
                        best_ri = int(mound_only[len(mound_only) // 2])
                    else:
                        d2_r = (rx_a - float(anchor_cu.x)) ** 2 + (ry_a - float(anchor_cu.y)) ** 2
                        best_ri = int(np.argmin(d2_r))
                    island_target = Vector((float(rx_a[best_ri]), float(ry_a[best_ri]), max(0.0, float(s_elev_cand[int(rg_cands[best_ri])])) * Z_SCALE))
                    island_dist = overview_dist * 0.25
                else:
                    island_target = anchor_cu.copy()
            elif CEL_TYPE == 7:
                ma_cands = np.flatnonzero((s_bio_cand == 54) | (s_bio_cand == 51) | (s_bio_cand == 53))
                if ma_cands.size > 0:
                    ma_r = all_rows[ma_cands]
                    ma_c = all_cols[ma_cands]
                    in_int = (ma_c > MAP_W * 0.14) & (ma_c < MAP_W * 0.86)
                    if np.any(in_int):
                        ma_cands = ma_cands[in_int]
                        ma_r = all_rows[ma_cands]
                        ma_c = all_cols[ma_cands]
                    mx_a, my_a = _d03_grid_cr_to_xy(ma_c, ma_r)
                    sh_only = np.flatnonzero(s_bio_cand[ma_cands] == 54)
                    if sh_only.size > 0:
                        best_mi = int(sh_only[len(sh_only) // 2])
                    else:
                        d2_m = (mx_a - float(anchor_cu.x)) ** 2 + (my_a - float(anchor_cu.y)) ** 2
                        best_mi = int(np.argmin(d2_m))
                    island_target = Vector((float(mx_a[best_mi]), float(my_a[best_mi]), max(0.0, float(s_elev_cand[int(ma_cands[best_mi])])) * Z_SCALE))
                    island_dist = overview_dist * 0.26
                else:
                    island_target = anchor_cu.copy()
            elif CEL_TYPE == 8:
                me_cands = np.flatnonzero((s_bio_cand == 59) | (s_bio_cand == 60) | (s_bio_cand == 62))
                if me_cands.size > 0:
                    me_r = all_rows[me_cands]
                    me_c = all_cols[me_cands]
                    in_int = (me_c > MAP_W * 0.14) & (me_c < MAP_W * 0.86)
                    if np.any(in_int):
                        me_cands = me_cands[in_int]
                        me_r = all_rows[me_cands]
                        me_c = all_cols[me_cands]
                    ex_a, ey_a = _d03_grid_cr_to_xy(me_c, me_r)
                    ray_only = np.flatnonzero(s_bio_cand[me_cands] == 60)
                    if ray_only.size > 0:
                        best_ei = int(ray_only[len(ray_only) // 2])
                    else:
                        d2_e = (ex_a - float(anchor_cu.x)) ** 2 + (ey_a - float(anchor_cu.y)) ** 2
                        best_ei = int(np.argmin(d2_e))
                    island_target = Vector((float(ex_a[best_ei]), float(ey_a[best_ei]), max(0.0, float(s_elev_cand[int(me_cands[best_ei])])) * Z_SCALE))
                    island_dist = overview_dist * 0.26
                else:
                    island_target = anchor_cu.copy()
            elif CEL_TYPE == 9:
                sm_cands = np.flatnonzero((s_bio_cand == 66) | (s_bio_cand == 67) | (s_bio_cand == 70))
                if sm_cands.size > 0:
                    sm_r = all_rows[sm_cands]
                    sm_c = all_cols[sm_cands]
                    in_int = (sm_c > MAP_W * 0.14) & (sm_c < MAP_W * 0.86)
                    if np.any(in_int):
                        sm_cands = sm_cands[in_int]
                        sm_r = all_rows[sm_cands]
                        sm_c = all_cols[sm_cands]
                    sx_a, sy_a = _d03_grid_cr_to_xy(sm_c, sm_r)
                    mega_only = np.flatnonzero(s_bio_cand[sm_cands] == 66)
                    if mega_only.size > 0:
                        best_si = int(mega_only[len(mega_only) // 2])
                    else:
                        d2_s = (sx_a - float(anchor_cu.x)) ** 2 + (sy_a - float(anchor_cu.y)) ** 2
                        best_si = int(np.argmin(d2_s))
                    island_target = Vector((float(sx_a[best_si]), float(sy_a[best_si]), max(0.0, float(s_elev_cand[int(sm_cands[best_si])])) * Z_SCALE))
                    island_dist = overview_dist * 0.26
                else:
                    island_target = anchor_cu.copy()
            elif CEL_TYPE == 10:
                lv_cands = np.flatnonzero((s_bio_cand == 72) | (s_bio_cand == 75) | (s_bio_cand == 76))
                if lv_cands.size > 0:
                    lv_r = all_rows[lv_cands]
                    lv_c = all_cols[lv_cands]
                    in_int = (lv_c > MAP_W * 0.14) & (lv_c < MAP_W * 0.86)
                    if np.any(in_int):
                        lv_cands = lv_cands[in_int]
                        lv_r = all_rows[lv_cands]
                        lv_c = all_cols[lv_cands]
                    lx_a, ly_a = _d03_grid_cr_to_xy(lv_c, lv_r)
                    cat_only = np.flatnonzero((s_bio_cand[lv_cands] == 75) | (s_bio_cand[lv_cands] == 76))
                    if cat_only.size > 0:
                        best_li = int(cat_only[len(cat_only) // 2])
                    else:
                        d2_l = (lx_a - float(anchor_cu.x)) ** 2 + (ly_a - float(anchor_cu.y)) ** 2
                        best_li = int(np.argmin(d2_l))
                    island_target = Vector((float(lx_a[best_li]), float(ly_a[best_li]), max(0.0, float(s_elev_cand[int(lv_cands[best_li])])) * Z_SCALE))
                    island_dist = overview_dist * 0.26
                else:
                    island_target = anchor_cu.copy()
            elif CEL_TYPE == 11:
                vn_cands = np.flatnonzero((s_bio_cand == 79) | (s_bio_cand == 81) | (s_bio_cand == 83) | (s_bio_cand == 84))
                if vn_cands.size > 0:
                    vn_r = all_rows[vn_cands]
                    vn_c = all_cols[vn_cands]
                    in_int = (vn_c > MAP_W * 0.14) & (vn_c < MAP_W * 0.86)
                    if np.any(in_int):
                        vn_cands = vn_cands[in_int]
                        vn_r = all_rows[vn_cands]
                        vn_c = all_cols[vn_cands]
                    vx_a, vy_a = _d03_grid_cr_to_xy(vn_c, vn_r)
                    core_only = np.flatnonzero((s_bio_cand[vn_cands] == 79) | (s_bio_cand[vn_cands] == 81))
                    if core_only.size > 0:
                        best_vi = int(core_only[len(core_only) // 2])
                    else:
                        d2_v = (vx_a - float(anchor_cu.x)) ** 2 + (vy_a - float(anchor_cu.y)) ** 2
                        best_vi = int(np.argmin(d2_v))
                    island_target = Vector((float(vx_a[best_vi]), float(vy_a[best_vi]), max(0.0, float(s_elev_cand[int(vn_cands[best_vi])])) * Z_SCALE))
                    island_dist = overview_dist * 0.26
                else:
                    island_target = anchor_cu.copy()
            elif CEL_TYPE == 12:
                cb_cands = np.flatnonzero((s_bio_cand == 87) | (s_bio_cand == 90) | (s_bio_cand == 86))
                if cb_cands.size > 0:
                    cb_r = all_rows[cb_cands]
                    cb_c = all_cols[cb_cands]
                    in_int = (cb_c > MAP_W * 0.14) & (cb_c < MAP_W * 0.86)
                    if np.any(in_int):
                        cb_cands = cb_cands[in_int]
                        cb_r = all_rows[cb_cands]
                        cb_c = all_cols[cb_cands]
                    cx_b, cy_b = _d03_grid_cr_to_xy(cb_c, cb_r)
                    gold_only = np.flatnonzero(s_bio_cand[cb_cands] == 90)
                    if gold_only.size > 0:
                        best_bi = int(gold_only[len(gold_only) // 2])
                    else:
                        d2_b = (cx_b - float(anchor_cu.x)) ** 2 + (cy_b - float(anchor_cu.y)) ** 2
                        best_bi = int(np.argmin(d2_b))
                    island_target = Vector((float(cx_b[best_bi]), float(cy_b[best_bi]), max(0.0, float(s_elev_cand[int(cb_cands[best_bi])])) * Z_SCALE))
                    island_dist = overview_dist * 0.26
                else:
                    island_target = anchor_cu.copy()
            elif CEL_TYPE == 13:
                jv_cands = np.flatnonzero((s_bio_cand == 97) | (s_bio_cand == 99) | (s_bio_cand == 100))
                if jv_cands.size > 0:
                    jv_r = all_rows[jv_cands]
                    jv_c = all_cols[jv_cands]
                    in_int = (jv_c > MAP_W * 0.14) & (jv_c < MAP_W * 0.86)
                    if np.any(in_int):
                        jv_cands = jv_cands[in_int]
                        jv_r = all_rows[jv_cands]
                        jv_c = all_cols[jv_cands]
                    jx_a, jy_a = _d03_grid_cr_to_xy(jv_c, jv_r)
                    grs_only = np.flatnonzero(s_bio_cand[jv_cands] == 97)
                    if grs_only.size > 0:
                        best_ji = int(grs_only[len(grs_only) // 2])
                    else:
                        d2_j = (jx_a - float(anchor_cu.x)) ** 2 + (jy_a - float(anchor_cu.y)) ** 2
                        best_ji = int(np.argmin(d2_j))
                    island_target = Vector((float(jx_a[best_ji]), float(jy_a[best_ji]), max(0.0, float(s_elev_cand[int(jv_cands[best_ji])])) * Z_SCALE))
                    island_dist = overview_dist * 0.26
                else:
                    island_target = anchor_cu.copy()
            elif CEL_TYPE == 14:
                uh_cands = np.flatnonzero((s_bio_cand == 104) | (s_bio_cand == 106) | (s_bio_cand == 108) | (s_bio_cand == 109))
                if uh_cands.size > 0:
                    uh_r = all_rows[uh_cands]
                    uh_c = all_cols[uh_cands]
                    in_int = (uh_c > MAP_W * 0.14) & (uh_c < MAP_W * 0.86)
                    if np.any(in_int):
                        uh_cands = uh_cands[in_int]
                        uh_r = all_rows[uh_cands]
                        uh_c = all_cols[uh_cands]
                    ux_a, uy_a = _d03_grid_cr_to_xy(uh_c, uh_r)
                    peak_only = np.flatnonzero((s_bio_cand[uh_cands] == 104) | (s_bio_cand[uh_cands] == 106))
                    if peak_only.size > 0:
                        best_ui = int(peak_only[len(peak_only) // 2])
                    else:
                        d2_u = (ux_a - float(anchor_cu.x)) ** 2 + (uy_a - float(anchor_cu.y)) ** 2
                        best_ui = int(np.argmin(d2_u))
                    island_target = Vector((float(ux_a[best_ui]), float(uy_a[best_ui]), max(0.0, float(s_elev_cand[int(uh_cands[best_ui])])) * Z_SCALE))
                    island_dist = overview_dist * 0.26
                else:
                    island_target = anchor_cu.copy()
            elif CEL_TYPE == 15:
                ur_cands = np.flatnonzero((s_bio_cand == 113) | (s_bio_cand == 111) | (s_bio_cand == 116) | (s_bio_cand == 117))
                if ur_cands.size > 0:
                    ur_r = all_rows[ur_cands]
                    ur_c = all_cols[ur_cands]
                    in_int = (ur_c > MAP_W * 0.14) & (ur_c < MAP_W * 0.86)
                    if np.any(in_int):
                        ur_cands = ur_cands[in_int]
                        ur_r = all_rows[ur_cands]
                        ur_c = all_cols[ur_cands]
                    ux_a, uy_a = _d03_grid_cr_to_xy(ur_c, ur_r)
                    gds_only = np.flatnonzero((s_bio_cand[ur_cands] == 113) | (s_bio_cand[ur_cands] == 117))
                    if gds_only.size > 0:
                        best_ui = int(gds_only[len(gds_only) // 2])
                    else:
                        d2_u = (ux_a - float(anchor_cu.x)) ** 2 + (uy_a - float(anchor_cu.y)) ** 2
                        best_ui = int(np.argmin(d2_u))
                    island_target = Vector((float(ux_a[best_ui]), float(uy_a[best_ui]), max(0.0, float(s_elev_cand[int(ur_cands[best_ui])])) * Z_SCALE))
                    island_dist = overview_dist * 0.26
                else:
                    island_target = anchor_cu.copy()
            elif CEL_TYPE == 16:
                ch_cands = np.flatnonzero((s_bio_cand == 119) | (s_bio_cand == 120) | (s_bio_cand == 122) | (s_bio_cand == 124))
                if ch_cands.size > 0:
                    ch_r = all_rows[ch_cands]
                    ch_c = all_cols[ch_cands]
                    in_int = (ch_c > MAP_W * 0.14) & (ch_c < MAP_W * 0.86)
                    if np.any(in_int):
                        ch_cands = ch_cands[in_int]
                        ch_r = all_rows[ch_cands]
                        ch_c = all_cols[ch_cands]
                    cx_a, cy_a = _d03_grid_cr_to_xy(ch_c, ch_r)
                    core_only = np.flatnonzero((s_bio_cand[ch_cands] == 119) | (s_bio_cand[ch_cands] == 120))
                    if core_only.size > 0:
                        best_ci = int(core_only[len(core_only) // 2])
                    else:
                        d2_c = (cx_a - float(anchor_cu.x)) ** 2 + (cy_a - float(anchor_cu.y)) ** 2
                        best_ci = int(np.argmin(d2_c))
                    island_target = Vector((float(cx_a[best_ci]), float(cy_a[best_ci]), max(0.0, float(s_elev_cand[int(ch_cands[best_ci])])) * Z_SCALE))
                    island_dist = overview_dist * 0.26
                else:
                    island_target = anchor_cu.copy()
            elif midlat_medium:
                island_target = _d03_cells_target_vec(midlat_medium[0][2])
                island_dist = overview_dist * 0.30
            elif midlat_stepping:
                strat_centers = [_d03_cells_center_cr(c[2]) for c in midlat_stepping]
                cand_idxs = [idx_s for idx_s, c in enumerate(midlat_stepping) if 10 <= c[0] <= 119]
                if not cand_idxs:
                    cand_idxs = list(range(len(midlat_stepping)))
                best_s_idx = cand_idxs[0]
                best_s_score = (-1, -1)
                for idx_s in cand_idxs:
                    mc_i, mr_i = strat_centers[idx_s]
                    nbr_isl_cnt = 0
                    for idx_j, (mc_j, mr_j) in enumerate(strat_centers):
                        if idx_j == idx_s:
                            continue
                        dx_g = abs(mc_i - mc_j)
                        dx_g = min(dx_g, float(MAP_W) - dx_g)
                        dy_g = mr_i - mr_j
                        if math.hypot(dx_g, dy_g) <= 32.0:
                            nbr_isl_cnt += 1
                    sc_tuple = (nbr_isl_cnt, midlat_stepping[idx_s][0])
                    if sc_tuple > best_s_score:
                        best_s_score = sc_tuple
                        best_s_idx = idx_s
                island_target = _d03_cells_target_vec(midlat_stepping[best_s_idx][2])
            elif midlat_oversized:
                island_target = _d03_cells_target_vec(midlat_oversized[0][2])
                island_dist = overview_dist * 0.32
            else:
                island_target = anchor_cu.copy()

            if CU_ENABLE:
                hoi4_out = os.path.join(EVAL_DIR, "eval_3d_hoi4_tactical_view.png")
                _d03_render_persp(hoi4_out, anchor_cu, overview_dist * 0.25, 50.0, 56.0, 0.0, CU_RES_W, CU_RES_H, scene_diag)
                rendered_paths.append(hoi4_out)

                orig_fill_hide = fill_o.hide_render
                orig_key_rot = tuple(key_o.rotation_euler)
                orig_key_energy = float(key_d.energy)
                orig_key_angle = float(key_d.angle)
                orig_bg_lit_str = float(bg_node.inputs[1].default_value) if bg_node is not None else None
                try:
                    fill_o.hide_render = True
                    key_d.energy = 5.2
                    key_d.angle = math.radians(1.5)
                    if bg_node is not None:
                        bg_node.inputs[1].default_value = 0.18

                    key_o.rotation_euler = (math.radians(66.0), 0.0, math.radians(-135.0))
                    sun_nw_out = os.path.join(EVAL_DIR, "eval_3d_sun_nw.png")
                    _d03_render_persp(sun_nw_out, anchor_cu, overview_dist * 0.25, 50.0, 56.0, 0.0, CU_RES_W, CU_RES_H, scene_diag)
                    rendered_paths.append(sun_nw_out)

                    key_o.rotation_euler = (math.radians(66.0), 0.0, math.radians(45.0))
                    sun_se_out = os.path.join(EVAL_DIR, "eval_3d_sun_se.png")
                    _d03_render_persp(sun_se_out, anchor_cu, overview_dist * 0.25, 50.0, 56.0, 0.0, CU_RES_W, CU_RES_H, scene_diag)
                    rendered_paths.append(sun_se_out)
                finally:
                    fill_o.hide_render = orig_fill_hide
                    key_o.rotation_euler = orig_key_rot
                    key_d.energy = orig_key_energy
                    key_d.angle = orig_key_angle
                    if bg_node is not None and orig_bg_lit_str is not None:
                        bg_node.inputs[1].default_value = orig_bg_lit_str

                mid_lat_mask = (np.abs(90.0 - 180.0 * ((all_rows + 0.5) / float(MAP_H))) < 62.0)
                cm_cands = np.flatnonzero(coast_flat_mask & (s_max_slope_1d >= 8.0) & mid_lat_mask)
                if cm_cands.size == 0:
                    cm_cands = np.flatnonzero(coast_flat_mask & mid_lat_mask)
                if cm_cands.size == 0:
                    cm_cands = np.flatnonzero((s_elev_cand >= 400) & (s_max_slope_1d >= 10.0) & mid_lat_mask)
                if cm_cands.size > 0:
                    cm_r = all_rows[cm_cands]
                    cm_c = all_cols[cm_cands]
                    cm_x, cm_y = _d03_grid_cr_to_xy(cm_c, cm_r)
                    d2_cm = (cm_x - float(anchor_cu.x)) ** 2 + (cm_y - float(anchor_cu.y)) ** 2
                    best_cm = int(np.argmin(d2_cm))
                    cm_lin = int(cm_cands[best_cm])
                    coast_mtn_target = Vector((float(cm_x[best_cm]), float(cm_y[best_cm]), max(0.0, float(s_elev_cand[cm_lin])) * Z_SCALE))
                else:
                    coast_mtn_target = anchor_cu.copy()
                coast_out = os.path.join(EVAL_DIR, "eval_3d_coast_mountain_low.png")
                _d03_render_persp(coast_out, coast_mtn_target, overview_dist * 0.16, 50.0, 20.0, -15.0, CU_RES_W, CU_RES_H, scene_diag)
                rendered_paths.append(coast_out)

                polar_target = Vector((bbox_center.x, min_co.y + span_y * 0.06, OCEAN_LEVEL_Z))
                polar_out = os.path.join(EVAL_DIR, "eval_3d_polar_edge_check.png")
                _d03_render_persp(polar_out, polar_target, overview_dist * 0.24, 45.0, 32.0, -22.0, CU_RES_W, CU_RES_H, scene_diag)
                rendered_paths.append(polar_out)

            zoom_out = os.path.join(EVAL_DIR, "eval_3d_surface_zoom.png")
            _d03_render_persp(zoom_out, surface_zoom_target, overview_dist * 0.11, 50.0, 22.0, CU_AZIM, CU_RES_W, CU_RES_H, scene_diag)
            rendered_paths.append(zoom_out)
            isl_out = os.path.join(EVAL_DIR, "eval_3d_islands_overview.png")
            _d03_render_persp(isl_out, island_target, island_dist, 50.0, 28.0, CU_AZIM, CU_RES_W, CU_RES_H, scene_diag)
            rendered_paths.append(isl_out)
        finally:
            for l_obj, l_data in ((key_o, key_d), (fill_o, fill_d)):
                bpy.data.objects.remove(l_obj, do_unlink=True)
                if l_data.users == 0:
                    bpy.data.lights.remove(l_data)
    finally:
        mesh.materials[0] = orig_mat0
        mesh.update()
        if ocean_obj is not None and orig_ocean_hide is not None:
            ocean_obj.hide_render = orig_ocean_hide
        try:
            scene.view_settings.view_transform = orig_view_tx
        except Exception:
            pass
        try:
            scene.view_settings.look = orig_look
        except Exception:
            pass
        scene.view_settings.exposure = orig_exposure
        if bg_node is not None and orig_bg_col is not None and orig_bg_str is not None:
            bg_node.inputs[0].default_value = orig_bg_col
            bg_node.inputs[1].default_value = orig_bg_str
        for cm in created_mats:
            if cm is not None and cm.users == 0:
                bpy.data.materials.remove(cm)

    print(f"[D_SYS][03_FB] Saved metrics -> {os.path.abspath(METRICS_PATH)} & {len(rendered_paths)} 3D eval PNGs -> {os.path.abspath(EVAL_DIR)}")

d03_run_3d_eval_suite()
)PY";

    return PASS_BLD_PIPELINE_SUCCESS;
}

#endif // D_SYSTEM_03_FB_3D_EVAL_RENDER_PASSES_HPP
