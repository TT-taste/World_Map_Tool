// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef CELESTIAL_IO_INPUT_FB_HPP
#define CELESTIAL_IO_INPUT_FB_HPP

#include <cstring>

#include "ST/00_PUB_celestial_physics.hpp"
#include "ST/01_PUB_celestial_biome.hpp"
#include "ST/02_PUB_blender_pipeline.hpp"
#include "ST/03_PUB_pipe.hpp"
#include "ST/04_PUB_output_geometry.hpp"
#include "ST/05_PUB_lod_pipeline.hpp"
#include "ST/06_PUB_natural_borders.hpp"
#include "ST/07_PUB_state_partition.hpp"
#include "B_system/01_SYS_output_runner.hpp"
#include "C_system/01_SYS_process_runner.hpp"
#include "E_system/01_SYS_lod_runner.hpp"
#include "F_system/01_SYS_border_runner.hpp"
#include "G_system/01_SYS_state_runner.hpp"

// =============================================================================
// 実行時入力パラメータ定義窓口 (FB_S01_L00)
// 責務:
//   - 全4層 (ST / A_system / B_system / C_system) に対する唯一の初期パラメータ注入窓口
//   - 物理設定 (CelestialSimConfigST)、全16天体ルールシート (CelestialRuleSheetUnionST)、
//     B_system 重層彩色設定、C_system Blender 3D構築/海面設定を一元管理する
// =============================================================================

// -----------------------------------------------------------------------------
// 1. 統合パイプライン制御入力 (CelestialPipelineBridgeST: main 統括設定)
// -----------------------------------------------------------------------------
inline float get_default_planet_scale_for_celestial_l00_fb(uint8_t celestial_type) noexcept {
    switch (celestial_type) {
        case 1:  return 1.00f;  // Terran
        case 2:  return 1.80f;  // Hycean
        case 3:  return 0.25f;  // Europa
        case 4:  return 0.40f;  // Titan
        case 5:  return 0.18f;  // Pluto
        case 6:  return 1.20f;  // Rogue
        case 7:  return 0.53f;  // Martian
        case 8:  return 0.38f;  // Mercurian
        case 9:  return 0.55f;  // Super-Mercurian
        case 10: return 0.80f;  // Lava
        case 11: return 0.95f;  // Venusian
        case 12: return 1.00f;  // Carbon
        case 13: return 11.21f; // Jovian
        case 14: return 12.50f; // Ultra-Hot Jovian
        case 15: return 4.00f;  // Uranian
        case 16: return 3.44f;  // Chthonian
        default: return 1.00f;
    }
}
inline int32_t init_pipeline_bridge_input_fb(CelestialPipelineBridgeST& bridge) noexcept {
    // 4バイト境界
    bridge.planet_scale                    = 1.0f;         // 天体半径比 (1.0f で基準 360x360)
    bridge.planet_seed                     = 0xABCD1234U;  // 惑星生成シード値
    bridge.timeout_limit_ms                = 120000U;      // Blender強制遮断タイムアウト (ms)
    bridge.exec_elapsed_time_ms            = 0U;
    bridge.total_cell_count                = 0U;
    // 2バイト境界
    bridge.map_width                       = 0U;           // 0で N=round(planet_scale*360) 自動適用
    bridge.map_height                      = 0U;
    bridge.merge_distance_mm               = 500U;
    bridge.block_batch_size                = 64U;
    bridge.exit_code                       = 0U;
    bridge.reserved_u16                    = 0U;
    // 1バイト境界
    bridge.celestial_type                  = 1U;           // 天体クラスID (1..16)
    bridge.flag_enable_exotic_singularity  = 0U;           // 共通特異相有効化 (0:通常, 1:パルサー [ID 126])
    bridge.flag_use_hex_block_mold         = 1U;
    bridge.flag_keep_blender_open          = 0U;
    bridge.flag_export_verification_images = 1U;
    bridge.flag_export_final_glb           = 1U;
    bridge.handshake_stage                 = static_cast<uint8_t>(BLD_STAGE_NONE);
    bridge.pipeline_status_code            = 0U;
    return 0;
}
// -----------------------------------------------------------------------------
// 2. A_system 純粋物理シミュレーションパラメータ注入 (CelestialSimConfigST)
// -----------------------------------------------------------------------------
inline int32_t init_celestial_sim_config_input_fb(
    const CelestialPipelineBridgeST& bridge,
    CelestialSimConfigST& cfg
) noexcept {
    cfg.seed32                         = bridge.planet_seed;
    cfg.planet_scale                   = bridge.planet_scale;
    cfg.axial_tilt_deg                 = 23.44f;
    cfg.stellar_insolation_w_m2        = 1361.0f;
    cfg.rotation_period_hr             = 24.0f;
    cfg.orbit_eccentricity             = 0.0167f;
    cfg.tidal_heating_w_m2             = 0.05f;
    cfg.base_surface_pressure_bar      = 1.01325f;
    cfg.greenhouse_forcing_k           = 33.0f;
    cfg.tectonic_vigor                 = 1.0f;
    cfg.initial_sea_level_m            = 0.0f;
    cfg.map_width                      = bridge.map_width;
    cfg.map_height                     = bridge.map_height;
    cfg.celestial_type                 = bridge.celestial_type;
    cfg.flag_enable_exotic_singularity = bridge.flag_enable_exotic_singularity;
    cfg.diag_code                      = static_cast<uint8_t>(CelestialSimDiagCode::OK);
    cfg.reserved_u8                    = 0U;
    switch (bridge.celestial_type) {
        case 2: // Hycean
            cfg.tidal_heating_w_m2        = 1.5f;
            cfg.base_surface_pressure_bar = 8.0f;
            cfg.greenhouse_forcing_k      = 45.0f;
            break;
        case 3: // Europa
            cfg.stellar_insolation_w_m2   = 50.0f;
            cfg.tidal_heating_w_m2        = 2.2f;
            cfg.base_surface_pressure_bar = 1e-11f;
            cfg.greenhouse_forcing_k      = 0.0f;
            break;
        case 4: // Titan
            cfg.axial_tilt_deg            = 26.73f;
            cfg.stellar_insolation_w_m2   = 15.0f;
            cfg.base_surface_pressure_bar = 1.45f;
            cfg.greenhouse_forcing_k      = 12.0f;
            break;
        case 5: // Pluto
            cfg.axial_tilt_deg            = 122.5f;
            cfg.stellar_insolation_w_m2   = 0.9f;
            cfg.base_surface_pressure_bar = 1e-5f;
            cfg.greenhouse_forcing_k      = 0.0f;
            break;
        case 6: // Rogue
            cfg.stellar_insolation_w_m2   = 0.0f;
            cfg.tidal_heating_w_m2        = 3.5f;
            cfg.base_surface_pressure_bar = 0.02f;
            cfg.greenhouse_forcing_k      = 2.0f;
            break;
        case 7: // Martian
            cfg.axial_tilt_deg            = 25.19f;
            cfg.stellar_insolation_w_m2   = 589.0f;
            cfg.base_surface_pressure_bar = 0.006f;
            cfg.greenhouse_forcing_k      = 5.0f;
            cfg.tectonic_vigor            = 0.45f;
            break;
        case 8: // Mercurian
            cfg.stellar_insolation_w_m2   = 9080.0f;
            cfg.rotation_period_hr        = 1407.6f;
            cfg.base_surface_pressure_bar = 0.0f;
            cfg.greenhouse_forcing_k      = 0.0f;
            cfg.tectonic_vigor            = 0.3f;
            break;
        case 9: // Super-Mercurian
            cfg.stellar_insolation_w_m2   = 25000.0f;
            cfg.base_surface_pressure_bar = 0.0f;
            cfg.greenhouse_forcing_k      = 0.0f;
            break;
        case 10: // Lava
            cfg.stellar_insolation_w_m2   = 120000.0f;
            cfg.tidal_heating_w_m2        = 15.0f;
            cfg.base_surface_pressure_bar = 0.1f;
            break;
        case 11: // Venusian
            cfg.axial_tilt_deg            = 177.4f;
            cfg.stellar_insolation_w_m2   = 2601.0f;
            cfg.base_surface_pressure_bar = 92.0f;
            cfg.greenhouse_forcing_k      = 500.0f;
            break;
        case 12: // Carbon
            cfg.stellar_insolation_w_m2   = 1800.0f;
            cfg.base_surface_pressure_bar = 2.4f;
            cfg.greenhouse_forcing_k      = 28.0f;
            break;
        case 13: // Jovian
            cfg.axial_tilt_deg            = 3.13f;
            cfg.stellar_insolation_w_m2   = 50.5f;
            cfg.rotation_period_hr        = 9.9f;
            cfg.base_surface_pressure_bar = 1000.0f;
            break;
        case 14: // Ultra-Hot Jovian
            cfg.stellar_insolation_w_m2   = 180000.0f;
            cfg.rotation_period_hr        = 36.0f;
            cfg.base_surface_pressure_bar = 100.0f;
            break;
        case 15: // Uranian
            cfg.axial_tilt_deg            = 28.3f;
            cfg.stellar_insolation_w_m2   = 1.5f;
            cfg.rotation_period_hr        = 16.1f;
            cfg.base_surface_pressure_bar = 1000.0f;
            break;
        case 16: // Chthonian
            cfg.stellar_insolation_w_m2   = 220000.0f;
            cfg.base_surface_pressure_bar = 0.05f;
            break;
        default: // Terran
            break;
    }
    return 0;
}
// -----------------------------------------------------------------------------
// 3. 全16天体ルールシート ＆ 特異相ルールシート唯一の初期化窓口
// -----------------------------------------------------------------------------
inline int32_t init_celestial_rule_sheet_input_fb(
    uint8_t celestial_type,
    CelestialRuleSheetUnionST& rules,
    ExoticRuleSheetST& exotic
) noexcept {
    std::memset(&rules, 0, sizeof(rules));
    exotic.discharge_arc_half_width_m  = 18000;
    exotic.discharge_canyon_max_elev_m = -200;
    exotic.discharge_min_slope_pm      = 220;
    exotic.discharge_active_enabled    = 0;
    exotic.discharge_min_flux          = 205;
    exotic.id_arc_discharge_canyon     = 126;
    switch (celestial_type) {
        case 1: {
            TerranRuleSheetST& s = rules.terran;
            s.coastal_dist_max_m         = 45000;
            s.sea_level_elevation_m      = 0;
            s.zero_offset_elevation_m    = 1;
            s.coastal_waters_min_elev_m  = -50;
            s.shelf_min_elev_m           = -200;
            s.alpine_high_elev_m         = 2200;
            s.alpine_mid_elev_m          = 1200;
            s.delta_max_elev_m           = 60;
            s.beach_max_elev_m           = 80;
            s.alpine_slope_thresh_pm     = 220;
            s.delta_river_flow_min       = 38;
            s.cliff_coast_min_slope_pm   = 160;
            s.beach_max_slope_pm         = 75;
            s.polar_sea_ice_temp_max     = 34;
            s.polar_ice_sheet_temp_max   = 42;
            s.desert_moisture_max        = 58;
            s.desert_temp_min            = 95;
            s.rainforest_temp_min        = 175;
            s.rainforest_moisture_min    = 155;
            s.temperate_moisture_min     = 105;
            s.id_abyssal_ocean           = 1;
            s.id_continental_shelf       = 2;
            s.id_coastal_waters          = 3;
            s.id_sandy_beach_coast       = 4;
            s.id_cliff_coast             = 5;
            s.id_delta_wetland           = 6;
            s.id_tropical_rainforest     = 7;
            s.id_temperate_forest        = 8;
            s.id_savanna_steppe          = 9;
            s.id_erg_dune_desert         = 10;
            s.id_orogenic_alpine         = 11;
            s.id_polar_ice_sheet         = 12;
            s.id_polar_sea_ice           = 13;
            break;
        }
        case 2: {
            HyceanRuleSheetST& s = rules.hycean;
            s.seamount_plume_radius_m       = 1780000;
            s.thermal_rift_half_width_m     = 135000;
            s.thermal_vent_radius_m         = 65000;
            s.sea_level_elevation_m         = 0;
            s.zero_offset_elevation_m       = 1;
            s.caldera_shallows_min_elev_m   = -165;
            s.seamount_plateau_min_elev_m   = -1380;
            s.thermal_rift_max_elev_m       = -1150;
            s.ice_vii_max_depth_m           = -5150;
            s.nightside_substellar_min_mrad = 2040;
            s.nightside_ice_temp_max        = 68;
            s.id_abyssal_void               = 14;
            s.id_mega_seamount_plateau      = 15;
            s.id_caldera_shallows_lagoon    = 16;
            s.id_thermal_rift               = 17;
            s.id_floating_islets            = 18;
            s.id_ice_vii_bedrock            = 19;
            s.id_nightside_glaciated_shell  = 20;
            break;
        }
        case 3: {
            EuropaRuleSheetST& s = rules.europa;
            s.plume_vent_radius_m          = 5000;
            s.linea_half_width_m           = 22000;
            s.basin_radius_m               = 115000;
            s.ocean_lead_max_elev_m        = -520;
            s.terra_min_elev_m             = 340;
            s.chaos_min_elev_m             = 100;
            s.plume_stress_thresh_kpa      = 44;
            s.ocean_lead_stress_thresh_kpa = 36;
            s.chaos_min_slope_pm           = 55;
            s.id_high_albedo_ridged_plains = 21;
            s.id_ancient_stable_terra      = 22;
            s.id_tiger_stripe_fractures    = 23;
            s.id_exposed_ocean_lead        = 24;
            s.id_active_vapor_plume_vent   = 25;
            s.id_congealed_chaos_terrain   = 26;
            s.id_impact_palimpsest_basin   = 27;
            break;
        }
        case 4: {
            TitanRuleSheetST& s = rules.titan;
            s.cryo_vent_radius_m             = 45000;
            s.river_half_width_m             = 3000;
            s.playa_basin_radius_m           = 180000;
            s.sea_level_elevation_m          = 0;
            s.zero_offset_elevation_m        = 1;
            s.bedrock_high_elev_m            = 680;
            s.bedrock_mid_elev_m             = 480;
            s.karst_min_elev_m               = 200;
            s.karst_max_elev_m               = 740;
            s.playa_max_elev_m               = 120;
            s.river_flow_min                 = 104;
            s.bedrock_slope_pm               = 115;
            s.karst_min_slope_pm             = 55;
            s.id_liquid_hydrocarbon_sea      = 28;
            s.id_methane_fluvial_network     = 29;
            s.id_labyrinth_karst_plateau     = 30;
            s.id_organic_evaporite_playa     = 31;
            s.id_tholin_erg_dune_field       = 32;
            s.id_water_ice_bedrock_highlands = 33;
            s.id_cryovolcanic_outflow_plain  = 34;
            break;
        }
        case 5: {
            PlutoRuleSheetST& s = rules.pluto;
            s.basin_radius_m           = 500000;
            s.cryo_dome_radius_m       = 50000;
            s.basin_floor_max_elev_m   = -800;
            s.chaos_range_min_elev_m   = 200;
            s.highland_base_elev_m     = 500;
            s.pinnacle_min_elev_m      = 1500;
            s.chaos_range_min_slope_pm = 140;
            s.pinnacle_slope_pm        = 250;
            s.pinnacle_flux_min        = 160;
            s.pit_flux_min             = 120;
            s.polar_snow_temp_max      = 32;
            s.id_nitrogen_ice_plains   = 35;
            s.id_floating_chaos_ranges = 36;
            s.id_penitentes_blade_spires = 37;
            s.id_sublimation_pit_field = 38;
            s.id_dark_tholin_highlands = 39;
            s.id_giant_cryovolcanic_dome = 40;
            s.id_polar_methane_snow    = 41;
            break;
        }
        case 6: {
            RogueRuleSheetST& s = rules.rogue;
            s.chimney_vent_radius_m             = 45000;
            s.fungal_reef_radius_m              = 120000;
            s.mound_vent_radius_m               = 80000;
            s.mound_rift_half_width_m           = 35000;
            s.sea_level_elevation_m             = 0;
            s.zero_offset_elevation_m           = 1;
            s.chimney_max_elev_m                = -1000;
            s.fungal_seamount_min_elev_m        = -800;
            s.bio_chasm_min_elev_m              = 800;
            s.bio_chasm_min_slope_pm            = 165;
            s.sea_ice_temp_max                  = 52;
            s.id_abyssal_dark_ocean             = 42;
            s.id_biomineralized_fungal_seamount = 43;
            s.id_hydrothermal_chimney_field     = 44;
            s.id_mycelial_bound_sea_ice         = 45;
            s.id_frozen_noble_gas_plain         = 46;
            s.id_macro_mycelial_mound_dome      = 47;
            s.id_mycelial_bio_chasm_highlands   = 48;
            break;
        }
        case 7: {
            MartianRuleSheetST& s = rules.martian;
            s.shield_volcano_radius_m        = 220000;
            s.rift_half_width_m              = 25000;
            s.dry_river_half_width_m         = 4000;
            s.playa_basin_radius_m           = 300000;
            s.shield_volcano_min_elev_m      = 4000;
            s.highlands_min_elev_m           = 1000;
            s.playa_max_elev_m               = -1000;
            s.polar_ice_max_elev_m           = 4000;
            s.playa_max_slope_pm             = 55;
            s.dry_river_flow_min             = 30;
            s.co2_polar_temp_max             = 28;
            s.h2o_ice_temp_max               = 46;
            s.id_ferric_erg_dunes            = 49;
            s.id_noachian_cratered_highlands = 50;
            s.id_tectonic_rift_chasm         = 51;
            s.id_ancient_outflow_channels    = 52;
            s.id_evaporite_salt_playa        = 53;
            s.id_basaltic_shield_volcano     = 54;
            s.id_basal_h2o_ice_sheet         = 55;
            s.id_co2_polar_layered_deposits  = 56;
            break;
        }
        case 8: {
            MercurianRuleSheetST& s = rules.mercurian;
            s.multi_ring_basin_radius_m         = 400000;
            s.ray_ejecta_outer_radius_m         = 160000;
            s.scarp_half_width_m                = 8000;
            s.pyro_vent_radius_m                = 25000;
            s.highlands_min_elev_m              = 1000;
            s.basin_floor_max_elev_m            = -1000;
            s.cold_trap_max_elev_m              = 0;
            s.scarp_min_slope_pm                = 260;
            s.rim_terrace_min_slope_pm          = 190;
            s.basin_floor_max_slope_pm          = 65;
            s.cold_trap_max_slope_pm            = 85;
            s.cold_trap_temp_max                = 32;
            s.hollow_flux_min                   = 175;
            s.id_mare_basalt_regolith_plains    = 57;
            s.id_anorthositic_cratered_highlands= 58;
            s.id_multi_ring_basin_floor         = 59;
            s.id_ray_system_ejecta_rim          = 60;
            s.id_lobate_thrust_scarp            = 61;
            s.id_sublimation_hollow_pyro_vents  = 62;
            s.id_polar_cold_trap_water_ice      = 63;
            break;
        }
        case 9: {
            SuperMercurianRuleSheetST& s = rules.super_mercurian;
            s.scarp_half_width_m                  = 12000;
            s.thermal_rift_half_width_m           = 15000;
            s.melt_basin_radius_m                 = 450000;
            s.ductile_rim_outer_radius_m          = 180000;
            s.melt_basin_max_elev_m               = -1400;
            s.slag_plain_max_elev_m               = -500;
            s.mag_regolith_max_elev_m             = 0;
            s.scarp_min_slope_pm                  = 320;
            s.thermal_terrace_min_slope_pm        = 180;
            s.ductile_rim_min_slope_pm            = 210;
            s.melt_basin_max_slope_pm             = 50;
            s.slag_plain_max_slope_pm             = 55;
            s.thermal_shock_min_mrad              = 1200;
            s.thermal_shock_temp_min              = 165;
            s.mag_regolith_flux_min               = 150;
            s.id_metallic_crystalline_bedrock     = 64;
            s.id_heavy_metal_slag_plains          = 65;
            s.id_metallic_thrust_megacliffs       = 66;
            s.id_metallic_impact_melt_floor       = 67;
            s.id_ductile_rim_crater_complex       = 68;
            s.id_magnetic_iron_regolith_plains    = 69;
            s.id_thermal_shock_shattered_terraces = 70;
            break;
        }
        case 10: {
            LavaRuleSheetST& s = rules.lava;
            s.pahoehoe_margin_max_dist_m          = 50000;
            s.caldera_sink_radius_m               = 85000;
            s.lava_chasm_coast_dist_m             = 40000;
            s.pyroclastic_vent_radius_m           = 15000;
            s.vapor_fallout_dist_thresh_m         = 60000;
            s.sea_level_elevation_m               = 0;
            s.zero_offset_elevation_m             = 1;
            s.pahoehoe_min_elev_m                 = -100;
            s.caldera_sink_max_elev_m             = -180;
            s.metal_sheath_min_elev_m             = 1000;
            s.lava_chasm_min_slope_pm             = 210;
            s.terminator_substellar_mrad          = 1280;
            s.nightside_min_mrad                  = 1570;
            s.vapor_condensation_temp_max         = 190;
            s.vapor_condensation_temp_min         = 95;
            s.id_silicate_magma_ocean             = 71;
            s.id_pahoehoe_lava_crust_margin       = 72;
            s.id_obsidian_vitrophyre_plain        = 73;
            s.id_pyroclastic_vent_rock_rain       = 74;
            s.id_lava_chasm_cataracts             = 75;
            s.id_caldera_lava_sinks               = 76;
            s.id_condensed_heavy_metal_highlands  = 77;
            s.id_basaltic_flood_plateau           = 73;
            break;
        }
        case 11: {
            VenusianRuleSheetST& s = rules.venusian;
            s.pancake_dome_radius_m             = 20000;
            s.ejecta_flow_radius_m              = 95000;
            s.nova_fracture_half_width_m        = 28000;
            s.corona_ring_half_width_m          = 45000;
            s.metallic_frost_min_elev_m         = 3500;
            s.tessera_min_elev_m                = 1000;
            s.ejecta_flow_max_elev_m            = 800;
            s.id_dense_co2_basaltic_planitia    = 78;
            s.id_corona_dynamic_complex         = 79;
            s.id_tessera_shear_highlands        = 80;
            s.id_pancake_lava_dome_fields       = 81;
            s.id_nova_radial_fracture_complex   = 82;
            s.id_fluidized_impact_ejecta_flows  = 83;
            s.id_metallic_frost_peak            = 84;
            break;
        }
        case 12: {
            CarbonRuleSheetST& s = rules.carbon;
            s.tar_shoreline_max_dist_m           = 40000;
            s.tar_lake_basin_radius_m            = 200000;
            s.river_half_width_m                 = 3500;
            s.tic_outcrop_radius_m               = 45000;
            s.diamond_rim_outer_radius_m         = 120000;
            s.sea_level_elevation_m              = 0;
            s.tar_shoreline_min_elev_m           = -50;
            s.tar_lake_max_elev_m                = -200;
            s.tic_outcrop_min_elev_m             = 900;
            s.diamond_bedrock_min_elev_m         = 500;
            s.black_erg_max_elev_m               = 800;
            s.sic_crag_high_elev_m               = 2500;
            s.sic_crag_mid_elev_m                = 1500;
            s.sic_crag_slope_thresh_pm           = 280;
            s.tar_lake_max_slope_pm              = 45;
            s.river_flow_min                     = 24;
            s.black_erg_moisture_max             = 65;
            s.tar_lake_temp_min                  = 70;
            s.tar_lake_temp_max                  = 210;
            s.id_graphite_sheet_plains           = 85;
            s.id_silicon_carbide_crag            = 86;
            s.id_polycrystalline_diamond_bedrock = 87;
            s.id_viscous_pitch_tar_sea           = 88;
            s.id_hydrocarbon_fluvial_network     = 89;
            s.id_titanium_carbide_outcrops       = 90;
            s.id_carbonaceous_black_erg          = 91;
            s.id_asphalt_paved_shoreline         = 88;
            break;
        }
        case 13: {
            JovianRuleSheetST& s = rules.jovian;
            s.storm_vortex_radius_m        = 12000000;
            s.lightning_chimney_radius_m   = 150000;
            s.jet_shear_half_width_m       = 600000;
            s.lightning_min_elev_m         = 1400;
            s.storm_min_elev_m             = 450;
            s.belt_cloud_max_elev_m        = -400;
            s.barge_max_elev_m             = -800;
            s.hot_spot_max_elev_m          = -2000;
            s.zone_flat_tolerance_m        = 150;
            s.sea_level_elevation_m        = 0;
            s.barge_min_slope_pm           = 85;
            s.jet_shear_min_slope_pm       = 95;
            s.polar_cyclone_temp_max       = 42;
            s.lightning_moisture_min       = 180;
            s.belt_moisture_max            = 90;
            s.hot_spot_moisture_max        = 35;
            s.id_ammonia_cloud_zone        = 94;
            s.id_ammonium_brown_belt       = 95;
            s.id_supersonic_jet_shear      = 96;
            s.id_anticyclonic_megastorm    = 97;
            s.id_cyclonic_filament_barge   = 98;
            s.id_moist_convective_chimney  = 99;
            s.id_infrared_hot_spot         = 100;
            s.id_polar_geometric_cyclones  = 101;
            break;
        }
        case 14: {
            UltraHotJovianRuleSheetST& s = rules.ultra_hot_jovian;
            s.jet_half_width_m                 = 2000000;
            s.iron_rain_jet_width_m            = 4500000;
            s.substellar_peak_radius_mrad      = 500;
            s.inversion_substellar_radius_mrad = 1200;
            s.iron_rain_substellar_min_mrad    = 1300;
            s.terminator_max_mrad              = 1800;
            s.nightside_cloud_min_mrad         = 1600;
            s.roche_escape_min_elev_m          = 3500;
            s.inversion_min_elev_m             = 650;
            s.morning_chasm_max_elev_m         = -2000;
            s.deck_flat_tolerance_m            = 150;
            s.sea_level_elevation_m            = 0;
            s.substellar_peak_temp_min         = 230;
            s.inversion_temp_min               = 195;
            s.iron_rain_condensation_temp      = 175;
            s.iron_rain_temp_min               = 80;
            s.nightside_cloud_temp_max         = 95;
            s.id_atomic_hydrogen_deck          = 102;
            s.id_tio_inversion_veil            = 103;
            s.id_substellar_thermal_peak       = 104;
            s.id_vaporized_metal_jet           = 105;
            s.id_liquid_iron_rain_front        = 106;
            s.id_nightside_silicate_deck       = 107;
            s.id_morning_evaporation_chasm     = 108;
            s.id_roche_lobe_escape_corridor    = 109;
            break;
        }
        case 15: {
            UranianRuleSheetST& s = rules.uranian;
            s.dark_spot_vortex_radius_m      = 4000000;
            s.equatorial_jet_half_width_m    = 1800000;
            s.cirrus_min_elev_m              = 1500;
            s.h2s_cloud_max_elev_m           = -380;
            s.dark_spot_max_elev_m           = -750;
            s.diamond_rain_max_elev_m        = -2200;
            s.supercritical_ocean_max_elev_m = -3800;
            s.haze_flat_tolerance_m          = 150;
            s.sea_level_elevation_m          = 0;
            s.equatorial_jet_min_slope_pm    = 140;
            s.h2s_cloud_max_slope_pm         = 65;
            s.polar_collar_temp_max          = 38;
            s.h2s_cloud_temp_max             = 58;
            s.id_photochemical_methane_haze  = 110;
            s.id_methane_cirrus_spires       = 111;
            s.id_hydrogen_sulfide_cloud      = 112;
            s.id_great_dark_spot             = 113;
            s.id_retrograde_equatorial_jet   = 114;
            s.id_polar_collar_vortex         = 115;
            s.id_diamond_rain_transition     = 116;
            s.id_supercritical_water_ocean   = 117;
            break;
        }
        case 16: {
            ChthonianRuleSheetST& s = rules.chthonian;
            s.escape_corridor_half_width_m     = 1500000;
            s.hot_ice_ridge_width_m            = 20000;
            s.antistellar_nozzle_min_elev_m    = 1500;
            s.core_min_elev_m                  = 800;
            s.hot_ice_min_elev_m               = 400;
            s.nightside_crust_min_elev_m       = 500;
            s.sputtered_plain_max_elev_m       = 600;
            s.escape_corridor_max_elev_m       = -300;
            s.magma_sea_max_elev_m             = -500;
            s.interface_flat_tolerance_m       = 150;
            s.sea_level_elevation_m            = 0;
            s.bow_shock_substellar_radius_mrad = 650;
            s.sputtered_plain_max_mrad         = 1570;
            s.escape_substellar_min_mrad       = 1200;
            s.nightside_crust_min_mrad         = 1800;
            s.antistellar_nozzle_min_mrad      = 2800;
            s.hot_ice_min_slope_pm             = 250;
            s.sputtered_plain_max_slope_pm     = 25;
            s.id_supercritical_interface       = 118;
            s.id_bow_shock_exposed_core        = 119;
            s.id_hot_ice_ridge_complex         = 120;
            s.id_hydrodynamic_escape_corridor  = 121;
            s.id_decompression_magma_sea       = 122;
            s.id_sputtered_amorphous_plains    = 123;
            s.id_antistellar_escape_nozzle     = 124;
            s.id_nightside_refractory_crust    = 125;
            break;
        }
        default:
            return -1;
    }
    return 0;
}
// -----------------------------------------------------------------------------
// 4. B_system 出力ファイルパス設定
// -----------------------------------------------------------------------------
inline int32_t init_celestial_io_output_sheet_fb(CelestialIoOutputSheetST& sheet) noexcept {
    sheet.hex_grid_coords_bin_path = "output/bin/hex_grid_coords.bin";
    sheet.coords_bin_path          = "output/bin/planet_coords.bin";
    sheet.biome_master_bin_path    = "output/bin/planet_biome_master.bin";
    sheet.river_edges_bin_path     = "output/bin/planet_river_edges.bin";
    sheet.planet_texture_webp_path = "output/img/planet_texture.webp";
    return 0;
}
// -----------------------------------------------------------------------------
// 5. B_system 天体クラス別 重層彩色テクスチャ合成パラメータ入力
// -----------------------------------------------------------------------------
inline int32_t init_b_system_output_input_fb(
    uint8_t celestial_type,
    RawBinHexGeometryST& hex_geom,
    CelTexConfigSheetST& tex_cfg,
    CelestialIoOutputSheetST& io_sheet
) noexcept {
    init_celestial_io_output_sheet_fb(io_sheet);
    hex_geom = make_default_raw_bin_hex_geometry_02_fb();
    hex_geom.col_step_x_m       = HEX_GRID_STEP_X_M;
    hex_geom.row_step_y_m       = HEX_GRID_STEP_Y_M;
    hex_geom.odd_row_offset_x_m = HEX_GRID_ODD_ROW_OFFSET_X_M;
    tex_cfg = make_default_celestial_texture_config_01_fb();
    tex_cfg.sea_level_m                    = 0;
    tex_cfg.relief_scale_m                 = 4000;
    tex_cfg.shading_strength_permille      = (celestial_type >= 1U && celestial_type <= 4U) ? 0 : 720;
    tex_cfg.slope_darken_permille          = 350;
    tex_cfg.sublimation_boost_permille     = (celestial_type == 3U) ? 820 : ((celestial_type == 2U) ? 780 : ((celestial_type == 4U) ? 740 : 400));
    tex_cfg.volcanic_glow_permille         = (celestial_type == 2U) ? 880 : 680;
    tex_cfg.biome_noise_amp_permille       = (celestial_type == 2U) ? 32 : ((celestial_type == 3U || celestial_type == 4U) ? 24 : 16);
    tex_cfg.river_carve_blend_permille     = 860;
    tex_cfg.tex_subpixel_scale             = 12U;
    tex_cfg.subpixel_warp_permille         = (celestial_type == 2U) ? 620U : ((celestial_type == 4U) ? 560U : ((celestial_type == 3U) ? 540U : 520U));
    tex_cfg.subpixel_micro_relief_permille = (celestial_type == 2U || celestial_type == 4U) ? 720U : ((celestial_type == 3U) ? 700U : 540U);
    tex_cfg.coastline_sharpness_permille   = (celestial_type >= 2U && celestial_type <= 4U) ? 920U : 870U;
    tex_cfg.river_width_permille           = (celestial_type == 4U) ? 105U : 115U;
    tex_cfg.river_roughness_u8             = (celestial_type == 1U || celestial_type == 2U || celestial_type == 4U) ? 74 : 104;
    tex_cfg.ocean_roughness_u8             = (celestial_type == 2U || celestial_type == 4U) ? 228 : ((celestial_type == 3U) ? 84 : 96);
    tex_cfg.flare_roughness_u8             = 88;
    tex_cfg.volcanic_glow_min_u8           = (celestial_type == 1U) ? 210U : (celestial_type == 2U ? 148U : 120U);
    tex_cfg.sublimation_min_u8             = 96;
    // 天体クラス別レイヤー演出最適化 (誤赤点・疑似白濁の抑制)
    tex_cfg.flag_enable_bioclimatic_tint   = (celestial_type == 1U) ? 1U : 0U;
    tex_cfg.flag_enable_beer_lambert_ocean =
        (celestial_type == 1U || celestial_type == 2U || celestial_type == 4U ||
         celestial_type == 6U || celestial_type == 12U) ? 1U : 0U;
    tex_cfg.flag_enable_volcanic_glow =
        (celestial_type == 1U || celestial_type == 2U || celestial_type == 6U ||
         celestial_type == 10U || celestial_type == 11U || celestial_type == 14U ||
         celestial_type == 16U) ? 1U : 0U;
    if (celestial_type == 1U) {
        tex_cfg.river_tint_rgb[0] = 34; tex_cfg.river_tint_rgb[1] = 64; tex_cfg.river_tint_rgb[2] = 96;
        tex_cfg.shadow_tint_rgb[0] = 28; tex_cfg.shadow_tint_rgb[1] = 30; tex_cfg.shadow_tint_rgb[2] = 38;
    } else if (celestial_type == 2U) {
        tex_cfg.volcanic_glow_rgb[0] = 255; tex_cfg.volcanic_glow_rgb[1] = 118; tex_cfg.volcanic_glow_rgb[2] = 38;
    } else if (celestial_type == 4U) {
        tex_cfg.river_tint_rgb[0] = 22; tex_cfg.river_tint_rgb[1] = 42; tex_cfg.river_tint_rgb[2] = 48;
    } else if (celestial_type == 7U) {
        tex_cfg.sea_level_m = -2200;
        tex_cfg.river_tint_rgb[0] = 128; tex_cfg.river_tint_rgb[1] = 72; tex_cfg.river_tint_rgb[2] = 48;
    } else if (celestial_type == 10U) {
        tex_cfg.volcanic_glow_min_u8 = 48;
        tex_cfg.river_tint_rgb[0] = 255; tex_cfg.river_tint_rgb[1] = 110; tex_cfg.river_tint_rgb[2] = 28;
    } else if (celestial_type == 11U) {
        tex_cfg.sea_level_m = -600;
        tex_cfg.river_tint_rgb[0] = 224; tex_cfg.river_tint_rgb[1] = 114; tex_cfg.river_tint_rgb[2] = 36;
    } else if (celestial_type == 12U) {
        tex_cfg.river_tint_rgb[0] = 36; tex_cfg.river_tint_rgb[1] = 88; tex_cfg.river_tint_rgb[2] = 112;
    }
    return 0;
}
// -----------------------------------------------------------------------------
// 6. C_system 天体クラス別 Blender 3D構築・海面プレーン・レンダリング入力
// -----------------------------------------------------------------------------
inline int32_t init_c_system_process_input_fb(
    uint8_t celestial_type,
    ProcessRunnerConfigST& runner_cfg,
    const CelestialIoOutputSheetST& io_sheet,
    uint16_t tex_subpixel_scale = 12U,
    uint16_t map_width = 0U,
    uint16_t map_height = 0U
) noexcept {
    runner_cfg = make_default_process_runner_config_01_sys();
    runner_cfg.blender_bin_path                    = "app/blender/blender.exe";
    runner_cfg.temp_script_path                    = "scratch/build_terrain.py";
    runner_cfg.mesh_paths.hex_grid_coords_bin_path = io_sheet.hex_grid_coords_bin_path;
    runner_cfg.mesh_paths.hex_unit_glb_path        = "data/model/hex_unit.glb";
    runner_cfg.mesh_paths.hex_block_10x10_glb_path = "data/model/hex_block_10x10.glb";
    runner_cfg.disp_cfg.coords_bin_path            = io_sheet.coords_bin_path;
    runner_cfg.disp_cfg.z_scale_multiplier         = 35.0;
    runner_cfg.mat_cfg.webp_texture_path           = io_sheet.planet_texture_webp_path;
    runner_cfg.mat_cfg.surface_specular_ior        = 0.14;
    runner_cfg.mat_cfg.tex_subpixel_scale          = tex_subpixel_scale;
    runner_cfg.mat_cfg.flag_closest_filter         = 0U;
    runner_cfg.dio_cfg.verification_png_path       = "output/img/planet_diorama_preview.png";
    runner_cfg.dio_cfg.closeup_png_path            = "output/img/planet_diorama_closeup.png";
    runner_cfg.dio_cfg.final_glb_path              = "output/glb/planet_diorama.glb";
    runner_cfg.dio_cfg.crust_roughness             = 0.86;
    runner_cfg.dio_cfg.min_crust_thickness_m       = 150000.0;
    runner_cfg.dio_cfg.crust_thickness_span_ratio  = 0.025;
    runner_cfg.dio_cfg.render_res_x                = 1920U;
    runner_cfg.dio_cfg.render_res_y                = 1080U;
    runner_cfg.dio_cfg.cam_lens_mm                 = 35.0;
    runner_cfg.dio_cfg.cam_elevation_deg           = 54.0;
    runner_cfg.dio_cfg.cam_azimuth_deg             = -8.0;
    runner_cfg.dio_cfg.cam_distance_factor         = 1.12;
    runner_cfg.dio_cfg.flag_enable_closeup_png     = 1U;
    runner_cfg.dio_cfg.closeup_cam_lens_mm         = 48.0;
    runner_cfg.dio_cfg.closeup_cam_elevation_deg   = 44.0;
    runner_cfg.dio_cfg.closeup_cam_azimuth_deg     = -10.0;
    runner_cfg.dio_cfg.closeup_dist_scale          = 0.22;
    runner_cfg.dio_cfg.key_sun_energy              = 4.2;
    runner_cfg.dio_cfg.fill_sun_energy             = 1.5;
    // 液相海面を持つ天体 (1:Terran, 2:Hycean, 4:Titan, 6:Rogue, 10:Lava, 12:Carbon) のみ半透明海面を有効化
    runner_cfg.dio_cfg.ocean_level_m               = 0.0;
    runner_cfg.dio_cfg.ocean_z_scale_multiplier    = runner_cfg.disp_cfg.z_scale_multiplier;
    runner_cfg.dio_cfg.flag_enable_ocean_plane     = 0U;
    runner_cfg.dio_cfg.flag_enable_pedestal        = 0U;
    runner_cfg.dio_cfg.flag_enable_ocean_skirt     = 0U;
    // 全16天体および既定クラスを 平頂・行千鳥 (Flat-Topped Doubled-Row, 222km x 62.9km, 3.521:1) 単一仕様へ統一
    if (map_width > 0U && map_height > 0U) {
        (void)bsys_resolve_output_tex_dims_01_sys(
            map_width,
            map_height,
            celestial_type,
            tex_subpixel_scale,
            runner_cfg.mat_cfg.tex_width_override,
            runner_cfg.mat_cfg.tex_height_override
        );
    }
    runner_cfg.dio_cfg.flag_single_webp_glb = 1U;
    switch (celestial_type) {
        case 1: // Terran H2O Ocean (Flat-Topped odd-q 148x125.8km + 実3D起伏 80x + 単一WebP GLB + マット海面)
            runner_cfg.disp_cfg.z_scale_multiplier         = 80.0;
            runner_cfg.mat_cfg.surface_specular_ior        = 0.14;
            runner_cfg.dio_cfg.flag_single_webp_glb        = 1U;
            runner_cfg.dio_cfg.cam_lens_mm                 = 35.0;
            runner_cfg.dio_cfg.cam_elevation_deg           = 48.0;
            runner_cfg.dio_cfg.cam_azimuth_deg             = -35.0;
            runner_cfg.dio_cfg.cam_distance_factor         = 1.15;
            runner_cfg.dio_cfg.closeup_cam_lens_mm         = 48.0;
            runner_cfg.dio_cfg.closeup_cam_elevation_deg   = 44.0;
            runner_cfg.dio_cfg.closeup_cam_azimuth_deg     = -20.0;
            runner_cfg.dio_cfg.closeup_dist_scale          = 0.30;
            runner_cfg.dio_cfg.key_sun_energy              = 4.2;
            runner_cfg.dio_cfg.fill_sun_energy             = 1.0;
            runner_cfg.dio_cfg.flag_enable_ocean_plane     = 1U;
            runner_cfg.dio_cfg.ocean_color_rgba[0] = 0.012;
            runner_cfg.dio_cfg.ocean_color_rgba[1] = 0.036;
            runner_cfg.dio_cfg.ocean_color_rgba[2] = 0.082;
            runner_cfg.dio_cfg.ocean_color_rgba[3] = 0.56;
            runner_cfg.dio_cfg.ocean_roughness     = 0.42;
            runner_cfg.dio_cfg.ocean_specular_ior  = 0.16;
            break;
        case 2: // Hycean Deep Ocean (Flat-Topped odd-q 148x125.8km + 実3D起伏 65x + 単一WebP GLB + 半透明サファイア海面)
            runner_cfg.disp_cfg.z_scale_multiplier         = 84.0;
            runner_cfg.mat_cfg.surface_specular_ior        = 0.14;
            runner_cfg.dio_cfg.flag_single_webp_glb        = 1U;
            runner_cfg.dio_cfg.cam_lens_mm                 = 35.0;
            runner_cfg.dio_cfg.cam_elevation_deg           = 48.0;
            runner_cfg.dio_cfg.cam_azimuth_deg             = -35.0;
            runner_cfg.dio_cfg.cam_distance_factor         = 1.15;
            runner_cfg.dio_cfg.closeup_cam_lens_mm         = 48.0;
            runner_cfg.dio_cfg.closeup_cam_elevation_deg   = 44.0;
            runner_cfg.dio_cfg.closeup_cam_azimuth_deg     = -20.0;
            runner_cfg.dio_cfg.closeup_dist_scale          = 0.30;
            runner_cfg.dio_cfg.key_sun_energy              = 4.6;
            runner_cfg.dio_cfg.fill_sun_energy             = 0.85;
            runner_cfg.dio_cfg.flag_enable_ocean_plane     = 1U;
            runner_cfg.dio_cfg.ocean_color_rgba[0] = 0.002;
            runner_cfg.dio_cfg.ocean_color_rgba[1] = 0.015;
            runner_cfg.dio_cfg.ocean_color_rgba[2] = 0.042;
            runner_cfg.dio_cfg.ocean_color_rgba[3] = 0.16;
            runner_cfg.dio_cfg.ocean_roughness     = 0.22;
            runner_cfg.dio_cfg.ocean_specular_ior  = 0.10;
            break;
        case 3: // Europa Subsurface Ice Shell (Flat-Topped odd-q 148x125.8km + 実3D起伏 78x + 単一WebP GLB)
            runner_cfg.disp_cfg.z_scale_multiplier         = 78.0;
            runner_cfg.mat_cfg.surface_specular_ior        = 0.16;
            runner_cfg.dio_cfg.flag_single_webp_glb        = 1U;
            runner_cfg.dio_cfg.cam_lens_mm                 = 35.0;
            runner_cfg.dio_cfg.cam_elevation_deg           = 48.0;
            runner_cfg.dio_cfg.cam_azimuth_deg             = -35.0;
            runner_cfg.dio_cfg.cam_distance_factor         = 1.15;
            runner_cfg.dio_cfg.closeup_cam_lens_mm         = 48.0;
            runner_cfg.dio_cfg.closeup_cam_elevation_deg   = 44.0;
            runner_cfg.dio_cfg.closeup_cam_azimuth_deg     = -20.0;
            runner_cfg.dio_cfg.closeup_dist_scale          = 0.28;
            runner_cfg.dio_cfg.key_sun_energy              = 4.3;
            runner_cfg.dio_cfg.fill_sun_energy             = 1.05;
            runner_cfg.dio_cfg.flag_enable_ocean_plane     = 0U;
            break;
        case 4: // Titan Liquid Methane Sea (Flat-Topped odd-q 148x125.8km + 実3D起伏 76x + 単一WebP GLB + 半透明透明メタン海面)
            runner_cfg.disp_cfg.z_scale_multiplier         = 86.0;
            runner_cfg.mat_cfg.surface_specular_ior        = 0.14;
            runner_cfg.dio_cfg.flag_single_webp_glb        = 1U;
            runner_cfg.dio_cfg.cam_lens_mm                 = 35.0;
            runner_cfg.dio_cfg.cam_elevation_deg           = 48.0;
            runner_cfg.dio_cfg.cam_azimuth_deg             = -35.0;
            runner_cfg.dio_cfg.cam_distance_factor         = 1.15;
            runner_cfg.dio_cfg.closeup_cam_lens_mm         = 48.0;
            runner_cfg.dio_cfg.closeup_cam_elevation_deg   = 44.0;
            runner_cfg.dio_cfg.closeup_cam_azimuth_deg     = -20.0;
            runner_cfg.dio_cfg.closeup_dist_scale          = 0.28;
            runner_cfg.dio_cfg.key_sun_energy              = 4.4;
            runner_cfg.dio_cfg.fill_sun_energy             = 0.95;
            runner_cfg.dio_cfg.flag_enable_ocean_plane     = 1U;
            runner_cfg.dio_cfg.ocean_color_rgba[0] = 0.032;
            runner_cfg.dio_cfg.ocean_color_rgba[1] = 0.064;
            runner_cfg.dio_cfg.ocean_color_rgba[2] = 0.072;
            runner_cfg.dio_cfg.ocean_color_rgba[3] = 0.24;
            runner_cfg.dio_cfg.ocean_roughness     = 0.24;
            runner_cfg.dio_cfg.ocean_specular_ior  = 0.12;
            break;
        case 5: // Pluto Cryogenic Volatile Ice (Flat-Topped odd-q 148x125.8km + 実3D起伏 60x + 単一WebP GLB)
            runner_cfg.disp_cfg.z_scale_multiplier         = 60.0;
            runner_cfg.mat_cfg.surface_specular_ior        = 0.14;
            runner_cfg.dio_cfg.flag_single_webp_glb        = 1U;
            runner_cfg.dio_cfg.cam_lens_mm                 = 35.0;
            runner_cfg.dio_cfg.cam_elevation_deg           = 48.0;
            runner_cfg.dio_cfg.cam_azimuth_deg             = -35.0;
            runner_cfg.dio_cfg.cam_distance_factor         = 1.15;
            runner_cfg.dio_cfg.closeup_cam_lens_mm         = 48.0;
            runner_cfg.dio_cfg.closeup_cam_elevation_deg   = 44.0;
            runner_cfg.dio_cfg.closeup_cam_azimuth_deg     = -20.0;
            runner_cfg.dio_cfg.closeup_dist_scale          = 0.28;
            runner_cfg.dio_cfg.key_sun_energy              = 4.4;
            runner_cfg.dio_cfg.fill_sun_energy             = 0.95;
            runner_cfg.dio_cfg.flag_enable_ocean_plane     = 0U;
            break;
        case 6: // Rogue Dark Geothermal Ocean (Flat-Topped odd-q 148x125.8km + 実3D起伏 62x + 単一WebP GLB)
            runner_cfg.disp_cfg.z_scale_multiplier         = 62.0;
            runner_cfg.mat_cfg.surface_specular_ior        = 0.14;
            runner_cfg.dio_cfg.flag_single_webp_glb        = 1U;
            runner_cfg.dio_cfg.cam_lens_mm                 = 35.0;
            runner_cfg.dio_cfg.cam_elevation_deg           = 48.0;
            runner_cfg.dio_cfg.cam_azimuth_deg             = -35.0;
            runner_cfg.dio_cfg.cam_distance_factor         = 1.15;
            runner_cfg.dio_cfg.closeup_cam_lens_mm         = 48.0;
            runner_cfg.dio_cfg.closeup_cam_elevation_deg   = 44.0;
            runner_cfg.dio_cfg.closeup_cam_azimuth_deg     = -20.0;
            runner_cfg.dio_cfg.closeup_dist_scale          = 0.26;
            runner_cfg.dio_cfg.key_sun_energy              = 4.2;
            runner_cfg.dio_cfg.fill_sun_energy             = 1.00;
            runner_cfg.dio_cfg.flag_enable_ocean_plane     = 1U;
            runner_cfg.dio_cfg.ocean_color_rgba[0]         = 0.006;
            runner_cfg.dio_cfg.ocean_color_rgba[1]         = 0.018;
            runner_cfg.dio_cfg.ocean_color_rgba[2]         = 0.044;
            runner_cfg.dio_cfg.ocean_color_rgba[3]         = 0.22;
            runner_cfg.dio_cfg.ocean_roughness             = 0.22;
            runner_cfg.dio_cfg.ocean_specular_ior          = 0.12;
            break;
        case 7: // Martian Ferric Crustal Dichotomy (Flat-Topped odd-q 148x125.8km + 実3D起伏 34x + 単一WebP GLB)
            runner_cfg.disp_cfg.z_scale_multiplier         = 34.0;
            runner_cfg.mat_cfg.surface_specular_ior        = 0.14;
            runner_cfg.dio_cfg.flag_single_webp_glb        = 1U;
            runner_cfg.dio_cfg.cam_lens_mm                 = 35.0;
            runner_cfg.dio_cfg.cam_elevation_deg           = 48.0;
            runner_cfg.dio_cfg.cam_azimuth_deg             = -35.0;
            runner_cfg.dio_cfg.cam_distance_factor         = 1.15;
            runner_cfg.dio_cfg.closeup_cam_lens_mm         = 48.0;
            runner_cfg.dio_cfg.closeup_cam_elevation_deg   = 44.0;
            runner_cfg.dio_cfg.closeup_cam_azimuth_deg     = -20.0;
            runner_cfg.dio_cfg.closeup_dist_scale          = 0.26;
            runner_cfg.dio_cfg.key_sun_energy              = 4.6;
            runner_cfg.dio_cfg.fill_sun_energy             = 0.90;
            runner_cfg.dio_cfg.flag_enable_ocean_plane     = 0U;
            break;
        case 8: // Mercurian Airless Cratered Terra & Basalt Mare (Flat-Topped odd-q 148x125.8km + 実3D起伏 42x + 単一WebP GLB)
            runner_cfg.disp_cfg.z_scale_multiplier         = 42.0;
            runner_cfg.mat_cfg.surface_specular_ior        = 0.14;
            runner_cfg.dio_cfg.flag_single_webp_glb        = 1U;
            runner_cfg.dio_cfg.cam_lens_mm                 = 35.0;
            runner_cfg.dio_cfg.cam_elevation_deg           = 48.0;
            runner_cfg.dio_cfg.cam_azimuth_deg             = -35.0;
            runner_cfg.dio_cfg.cam_distance_factor         = 1.15;
            runner_cfg.dio_cfg.closeup_cam_lens_mm         = 48.0;
            runner_cfg.dio_cfg.closeup_cam_elevation_deg   = 44.0;
            runner_cfg.dio_cfg.closeup_cam_azimuth_deg     = -20.0;
            runner_cfg.dio_cfg.closeup_dist_scale          = 0.26;
            runner_cfg.dio_cfg.key_sun_energy              = 4.6;
            runner_cfg.dio_cfg.fill_sun_energy             = 0.85;
            runner_cfg.dio_cfg.flag_enable_ocean_plane     = 0U;
            break;
        case 9: // Super-Mercurian Exposed Fe-Ni Core (Flat-Topped odd-q 148x125.8km + 実3D起伏 40x + 単一WebP GLB)
            runner_cfg.disp_cfg.z_scale_multiplier         = 40.0;
            runner_cfg.mat_cfg.surface_specular_ior        = 0.28;
            runner_cfg.dio_cfg.flag_single_webp_glb        = 1U;
            runner_cfg.dio_cfg.cam_lens_mm                 = 35.0;
            runner_cfg.dio_cfg.cam_elevation_deg           = 48.0;
            runner_cfg.dio_cfg.cam_azimuth_deg             = -35.0;
            runner_cfg.dio_cfg.cam_distance_factor         = 1.15;
            runner_cfg.dio_cfg.closeup_cam_lens_mm         = 48.0;
            runner_cfg.dio_cfg.closeup_cam_elevation_deg   = 44.0;
            runner_cfg.dio_cfg.closeup_cam_azimuth_deg     = -20.0;
            runner_cfg.dio_cfg.closeup_dist_scale          = 0.26;
            runner_cfg.dio_cfg.key_sun_energy              = 4.6;
            runner_cfg.dio_cfg.fill_sun_energy             = 0.90;
            runner_cfg.dio_cfg.flag_enable_ocean_plane     = 0U;
            break;
        case 10: // Lava Magma Ocean (Flat-Topped odd-q 148x125.8km + 実3D起伏 38x + 半透明溶岩海プレーン + 単一WebP GLB)
            runner_cfg.disp_cfg.z_scale_multiplier         = 38.0;
            runner_cfg.mat_cfg.surface_specular_ior        = 0.20;
            runner_cfg.dio_cfg.flag_single_webp_glb        = 1U;
            runner_cfg.dio_cfg.cam_lens_mm                 = 35.0;
            runner_cfg.dio_cfg.cam_elevation_deg           = 48.0;
            runner_cfg.dio_cfg.cam_azimuth_deg             = -35.0;
            runner_cfg.dio_cfg.cam_distance_factor         = 1.15;
            runner_cfg.dio_cfg.closeup_cam_lens_mm         = 48.0;
            runner_cfg.dio_cfg.closeup_cam_elevation_deg   = 44.0;
            runner_cfg.dio_cfg.closeup_cam_azimuth_deg     = -20.0;
            runner_cfg.dio_cfg.closeup_dist_scale          = 0.26;
            runner_cfg.dio_cfg.key_sun_energy              = 4.4;
            runner_cfg.dio_cfg.fill_sun_energy             = 0.85;
            runner_cfg.dio_cfg.flag_enable_ocean_plane     = 1U;
            runner_cfg.dio_cfg.ocean_color_rgba[0]         = 0.92;
            runner_cfg.dio_cfg.ocean_color_rgba[1]         = 0.24;
            runner_cfg.dio_cfg.ocean_color_rgba[2]         = 0.03;
            runner_cfg.dio_cfg.ocean_color_rgba[3]         = 0.16;
            runner_cfg.dio_cfg.ocean_roughness             = 0.16;
            runner_cfg.dio_cfg.ocean_specular_ior          = 0.14;
            break;
        case 11: // Venusian Greenhouse Acid World (Flat-Topped odd-q 148x125.8km + 実3D起伏 36x + 単一WebP GLB)
            runner_cfg.disp_cfg.z_scale_multiplier         = 36.0;
            runner_cfg.mat_cfg.surface_specular_ior        = 0.16;
            runner_cfg.dio_cfg.flag_single_webp_glb        = 1U;
            runner_cfg.dio_cfg.cam_lens_mm                 = 35.0;
            runner_cfg.dio_cfg.cam_elevation_deg           = 48.0;
            runner_cfg.dio_cfg.cam_azimuth_deg             = -35.0;
            runner_cfg.dio_cfg.cam_distance_factor         = 1.15;
            runner_cfg.dio_cfg.closeup_cam_lens_mm         = 48.0;
            runner_cfg.dio_cfg.closeup_cam_elevation_deg   = 44.0;
            runner_cfg.dio_cfg.closeup_cam_azimuth_deg     = -20.0;
            runner_cfg.dio_cfg.closeup_dist_scale          = 0.26;
            runner_cfg.dio_cfg.key_sun_energy              = 4.5;
            runner_cfg.dio_cfg.fill_sun_energy             = 0.90;
            runner_cfg.dio_cfg.flag_enable_ocean_plane     = 0U;
            break;
        case 12: // Carbon Viscous Pitch Tar Sea (Flat-Topped odd-q 148x125.8km + 実3D起伏 36x + 透明ピットタール海 + 単一WebP GLB)
            runner_cfg.disp_cfg.z_scale_multiplier         = 36.0;
            runner_cfg.mat_cfg.surface_specular_ior        = 0.22;
            runner_cfg.dio_cfg.flag_single_webp_glb        = 1U;
            runner_cfg.dio_cfg.cam_lens_mm                 = 35.0;
            runner_cfg.dio_cfg.cam_elevation_deg           = 48.0;
            runner_cfg.dio_cfg.cam_azimuth_deg             = -35.0;
            runner_cfg.dio_cfg.cam_distance_factor         = 1.15;
            runner_cfg.dio_cfg.closeup_cam_lens_mm         = 48.0;
            runner_cfg.dio_cfg.closeup_cam_elevation_deg   = 44.0;
            runner_cfg.dio_cfg.closeup_cam_azimuth_deg     = -20.0;
            runner_cfg.dio_cfg.closeup_dist_scale          = 0.26;
            runner_cfg.dio_cfg.key_sun_energy              = 4.6;
            runner_cfg.dio_cfg.fill_sun_energy             = 0.95;
            runner_cfg.dio_cfg.flag_enable_ocean_plane     = 1U;
            runner_cfg.dio_cfg.ocean_color_rgba[0]         = 0.03;
            runner_cfg.dio_cfg.ocean_color_rgba[1]         = 0.035;
            runner_cfg.dio_cfg.ocean_color_rgba[2]         = 0.05;
            runner_cfg.dio_cfg.ocean_color_rgba[3]         = 0.34;
            runner_cfg.dio_cfg.ocean_roughness             = 0.10;
            runner_cfg.dio_cfg.ocean_specular_ior          = 0.22;
            break;
        case 13: // Jovian Gas Giant (Flat-Topped odd-q 148x125.8km + 実3D起伏 26x + 単一WebP GLB)
            runner_cfg.disp_cfg.z_scale_multiplier         = 26.0;
            runner_cfg.mat_cfg.surface_specular_ior        = 0.14;
            runner_cfg.dio_cfg.flag_single_webp_glb        = 1U;
            runner_cfg.dio_cfg.cam_lens_mm                 = 35.0;
            runner_cfg.dio_cfg.cam_elevation_deg           = 48.0;
            runner_cfg.dio_cfg.cam_azimuth_deg             = -35.0;
            runner_cfg.dio_cfg.cam_distance_factor         = 1.15;
            runner_cfg.dio_cfg.closeup_cam_lens_mm         = 48.0;
            runner_cfg.dio_cfg.closeup_cam_elevation_deg   = 44.0;
            runner_cfg.dio_cfg.closeup_cam_azimuth_deg     = -20.0;
            runner_cfg.dio_cfg.closeup_dist_scale          = 0.26;
            runner_cfg.dio_cfg.key_sun_energy              = 4.4;
            runner_cfg.dio_cfg.fill_sun_energy             = 0.90;
            runner_cfg.dio_cfg.flag_enable_ocean_plane     = 0U;
            break;
        case 14: // Ultra-Hot Jovian (Flat-Topped odd-q 148x125.8km + 実3D起伏 26x + 単一WebP GLB)
            runner_cfg.disp_cfg.z_scale_multiplier         = 26.0;
            runner_cfg.mat_cfg.surface_specular_ior        = 0.14;
            runner_cfg.dio_cfg.flag_single_webp_glb        = 1U;
            runner_cfg.dio_cfg.cam_lens_mm                 = 35.0;
            runner_cfg.dio_cfg.cam_elevation_deg           = 48.0;
            runner_cfg.dio_cfg.cam_azimuth_deg             = -35.0;
            runner_cfg.dio_cfg.cam_distance_factor         = 1.15;
            runner_cfg.dio_cfg.closeup_cam_lens_mm         = 48.0;
            runner_cfg.dio_cfg.closeup_cam_elevation_deg   = 44.0;
            runner_cfg.dio_cfg.closeup_cam_azimuth_deg     = -20.0;
            runner_cfg.dio_cfg.closeup_dist_scale          = 0.26;
            runner_cfg.dio_cfg.key_sun_energy              = 4.4;
            runner_cfg.dio_cfg.fill_sun_energy             = 0.90;
            runner_cfg.dio_cfg.flag_enable_ocean_plane     = 0U;
            break;
        case 15: // Uranian (Flat-Topped odd-q 148x125.8km + 実3D起伏 26x + 単一WebP GLB)
            runner_cfg.disp_cfg.z_scale_multiplier         = 26.0;
            runner_cfg.mat_cfg.surface_specular_ior        = 0.14;
            runner_cfg.dio_cfg.flag_single_webp_glb        = 1U;
            runner_cfg.dio_cfg.cam_lens_mm                 = 35.0;
            runner_cfg.dio_cfg.cam_elevation_deg           = 48.0;
            runner_cfg.dio_cfg.cam_azimuth_deg             = -35.0;
            runner_cfg.dio_cfg.cam_distance_factor         = 1.15;
            runner_cfg.dio_cfg.closeup_cam_lens_mm         = 48.0;
            runner_cfg.dio_cfg.closeup_cam_elevation_deg   = 44.0;
            runner_cfg.dio_cfg.closeup_cam_azimuth_deg     = -20.0;
            runner_cfg.dio_cfg.closeup_dist_scale          = 0.26;
            runner_cfg.dio_cfg.key_sun_energy              = 4.2;
            runner_cfg.dio_cfg.fill_sun_energy             = 0.95;
            runner_cfg.dio_cfg.flag_enable_ocean_plane     = 0U;
            break;
        case 16: // Chthonian (Flat-Topped odd-q 148x125.8km + 実3D起伏 34x + 単一WebP GLB)
            runner_cfg.disp_cfg.z_scale_multiplier         = 34.0;
            runner_cfg.mat_cfg.surface_specular_ior        = 0.20;
            runner_cfg.dio_cfg.flag_single_webp_glb        = 1U;
            runner_cfg.dio_cfg.cam_lens_mm                 = 35.0;
            runner_cfg.dio_cfg.cam_elevation_deg           = 48.0;
            runner_cfg.dio_cfg.cam_azimuth_deg             = -35.0;
            runner_cfg.dio_cfg.cam_distance_factor         = 1.15;
            runner_cfg.dio_cfg.closeup_cam_lens_mm         = 48.0;
            runner_cfg.dio_cfg.closeup_cam_elevation_deg   = 44.0;
            runner_cfg.dio_cfg.closeup_cam_azimuth_deg     = -20.0;
            runner_cfg.dio_cfg.closeup_dist_scale          = 0.26;
            runner_cfg.dio_cfg.key_sun_energy              = 4.6;
            runner_cfg.dio_cfg.fill_sun_energy             = 0.85;
            runner_cfg.dio_cfg.flag_enable_ocean_plane     = 0U;
            break;
        default:
            runner_cfg.dio_cfg.flag_enable_ocean_plane = 0U;
            break;
    }
    runner_cfg.dio_cfg.ocean_z_scale_multiplier = runner_cfg.disp_cfg.z_scale_multiplier;
    // 横長 3.521:1 ジオラマ盤面が全16天体で過不足なく収まる共通カメラフレーミングを統一適用
    runner_cfg.dio_cfg.cam_lens_mm               = 35.0;
    runner_cfg.dio_cfg.cam_elevation_deg         = 54.0;
    runner_cfg.dio_cfg.cam_azimuth_deg           = -8.0;
    runner_cfg.dio_cfg.cam_distance_factor       = 1.12;
    runner_cfg.dio_cfg.closeup_cam_lens_mm       = 48.0;
    runner_cfg.dio_cfg.closeup_cam_elevation_deg = 44.0;
    runner_cfg.dio_cfg.closeup_cam_azimuth_deg   = -10.0;
    runner_cfg.dio_cfg.closeup_dist_scale        = 0.22;
    return 0;
}

// -----------------------------------------------------------------------------
// 7. E_system ゲームエンジン・大量惑星VRAM向け純粋スケールダウン＆Draco入力
// -----------------------------------------------------------------------------
inline int32_t init_e_system_lod_input_fb(
    const CelestialPipelineBridgeST& bridge,
    LodPipelineConfigST& lod_cfg,
    LodRunnerPathsST& lod_paths
) noexcept {
    static constexpr double REF_EARTH_WIDTH_M =
        (static_cast<double>(HEX_SCALE_MULTIPLIER) + (1.0 / 6.0)) *
        static_cast<double>(HEX_GRID_STEP_X_M);

    lod_cfg = LodPipelineConfigST{};
    lod_cfg.planet_scale               = (bridge.planet_scale > 0.0f) ? bridge.planet_scale : 1.0f;
    lod_cfg.ref_earth_width_m          = static_cast<float>(REF_EARTH_WIDTH_M);
    lod_cfg.target_earth_width_u       = 200.0f;
    lod_cfg.curve_alpha                = 0.50f;
    lod_cfg.decimate_planar_angle_deg  = 1.0f;
    lod_cfg.decimate_max_qem_error     = 0.05f;
    lod_cfg.timeout_limit_ms           = 600000U;
    lod_cfg.exec_elapsed_time_ms       = 0U;
    lod_cfg.planet_seed                = bridge.planet_seed;
    lod_cfg.decimate_target_tris       = 155000U;
    lod_cfg.decimate_ocean_target_tris = 0U;
    lod_cfg.max_tex_dim_px             = 4096U;
    lod_cfg.map_width                  = bridge.map_width;
    lod_cfg.map_height                 = bridge.map_height;
    lod_cfg.exit_code                  = 0U;
    lod_cfg.celestial_type             = bridge.celestial_type;
    lod_cfg.webp_quality               = 88U;
    lod_cfg.draco_compression_level    = 6U;
    lod_cfg.draco_pos_quant_bits       = 14U;
    lod_cfg.draco_normal_quant_bits    = 10U;
    lod_cfg.draco_uv_quant_bits        = 12U;
    lod_cfg.flag_enable_draco          = 0U;
    lod_cfg.flag_export_preview_png    = 1U;
    lod_cfg.flag_export_closeup_png    = 1U;
    lod_cfg.flag_export_metrics_txt    = 1U;
    lod_cfg.flag_enable_decimate       = 1U;
    lod_cfg.flag_strip_ocean_skirt     = 1U;
    lod_cfg.flag_lock_f_borders        = 1U;
    lod_cfg.flag_lock_g_borders        = 1U;
    lod_cfg.stage                      = static_cast<uint8_t>(LOD_STAGE_NONE);
    lod_cfg.diag_code                  = static_cast<uint8_t>(PASS_LOD_SUCCESS);

    lod_paths = make_default_lod_runner_paths_01_sys();

    // C_system と天体別カメラ画角・太陽照明設定を一元同期する
    CelestialIoOutputSheetST tmp_io{};
    init_celestial_io_output_sheet_fb(tmp_io);
    ProcessRunnerConfigST tmp_c{};
    init_c_system_process_input_fb(bridge.celestial_type, tmp_c, tmp_io);
    lod_paths.render_cfg.cam_lens_mm               = tmp_c.dio_cfg.cam_lens_mm;
    lod_paths.render_cfg.cam_elevation_deg         = tmp_c.dio_cfg.cam_elevation_deg;
    lod_paths.render_cfg.cam_azimuth_deg           = tmp_c.dio_cfg.cam_azimuth_deg;
    lod_paths.render_cfg.cam_distance_factor       = tmp_c.dio_cfg.cam_distance_factor;
    lod_paths.render_cfg.closeup_cam_lens_mm       = tmp_c.dio_cfg.closeup_cam_lens_mm;
    lod_paths.render_cfg.closeup_cam_elevation_deg = tmp_c.dio_cfg.closeup_cam_elevation_deg;
    lod_paths.render_cfg.closeup_cam_azimuth_deg   = tmp_c.dio_cfg.closeup_cam_azimuth_deg;
    lod_paths.render_cfg.closeup_dist_scale        = tmp_c.dio_cfg.closeup_dist_scale;
    lod_paths.render_cfg.key_sun_energy            = tmp_c.dio_cfg.key_sun_energy;
    lod_paths.render_cfg.fill_sun_energy           = tmp_c.dio_cfg.fill_sun_energy;
    lod_paths.render_cfg.render_res_x              = tmp_c.dio_cfg.render_res_x;
    lod_paths.render_cfg.render_res_y              = tmp_c.dio_cfg.render_res_y;
    return 0;
}

// -----------------------------------------------------------------------------
// 8. F_system 6セクタ非六角形分割・全8種自然境界線抽出パラメータ入力
// -----------------------------------------------------------------------------
inline int32_t init_f_system_border_input_fb(
    const CelestialPipelineBridgeST& bridge,
    const CelestialIoOutputSheetST& io_sheet,
    NaturalBorderConfigST& cfg,
    BorderRunnerPathsST& paths
) noexcept {
    cfg = NaturalBorderConfigST{};
    cfg.map_width  = bridge.map_width;
    cfg.map_height = bridge.map_height;
    cfg.celestial_type = bridge.celestial_type;

    cfg.valley_msf_opp_wall_weight  = 0.5f;
    cfg.escarpment_back_slope_ratio = 0.40f;
    cfg.major_river_min_accum       = 25U;
    cfg.ridge_min_basin_cells       = 100U;
    cfg.ridge_outlet_mode_max_sinks = 3U;
    cfg.bottleneck_min_half_cells   = 50U;

    cfg.valley_min_drop_m          = 500;
    cfg.valley_opp_wall_min_m      = 50;
    cfg.valley_tpi1_max_m          = -80;
    cfg.valley_tpi2_max_m          = -150;
    cfg.valley_min_cluster_cells   = 4U;
    cfg.escarpment_min_drop_m      = 500;
    cfg.escarpment_tpi1_shoulder_m = 40;
    cfg.escarpment_tpi1_foot_m     = -40;
    cfg.ridge_opp_drop_min_m       = 50;
    cfg.ridge_tpi1_min_m           = 40;
    cfg.ridge_min_elev_m           = 400;
    cfg.sea_level_m                = 0;

    cfg.major_river_min_strahler    = 3U;
    cfg.valley_whisker_max_len      = 2U;
    cfg.flag_enable_major_river     = 1U;
    cfg.flag_enable_deep_valley     = 1U;
    cfg.flag_enable_escarpment      = 1U;
    cfg.flag_enable_ridge           = 1U;
    cfg.flag_enable_bottleneck      = 1U;
    cfg.flag_enable_readonly_lock   = 1U;
    cfg.flag_compute_sector_metrics = 1U;
    cfg.flag_has_rivers             = 0U;

    auto add_ocean = [&](uint8_t b) {
        set_biome_mask_bit_st06(cfg.ocean_biome_mask_lo, cfg.ocean_biome_mask_hi, b);
        set_biome_mask_bit_st06(cfg.valley_exclude_mask_lo, cfg.valley_exclude_mask_hi, b);
        set_biome_mask_bit_st06(cfg.sink_biome_mask_lo, cfg.sink_biome_mask_hi, b);
    };
    auto add_vex = [&](uint8_t b) {
        set_biome_mask_bit_st06(cfg.valley_exclude_mask_lo, cfg.valley_exclude_mask_hi, b);
    };
    auto add_sink = [&](uint8_t b) {
        set_biome_mask_bit_st06(cfg.sink_biome_mask_lo, cfg.sink_biome_mask_hi, b);
    };
    auto add_areal = [&](uint8_t b) {
        set_biome_mask_bit_st06(cfg.ridge_biome_mask_lo, cfg.ridge_biome_mask_hi, b);
        set_biome_mask_bit_st06(cfg.bottleneck_biome_mask_lo, cfg.bottleneck_biome_mask_hi, b);
    };

    switch (bridge.celestial_type) {
        case 1: // Terran
            add_ocean(1U); add_ocean(2U); add_ocean(3U); add_ocean(13U);
            add_vex(5U); add_vex(6U); add_vex(11U); add_vex(12U);
            set_biome_mask_bit_st06(cfg.ridge_biome_mask_lo, cfg.ridge_biome_mask_hi, 4U);
            add_areal(7U); add_areal(8U); add_areal(9U); add_areal(10U);
            cfg.flag_has_rivers = 1U;
            break;
        case 2: // Hycean
            add_ocean(14U); add_ocean(15U); add_ocean(16U); add_ocean(20U);
            add_areal(17U); add_areal(18U); add_areal(19U);
            cfg.flag_has_rivers = 1U;
            break;
        case 3: // Europa
            add_ocean(24U);
            add_vex(21U); add_vex(23U); add_vex(25U);
            add_areal(22U); add_areal(26U); add_areal(27U);
            cfg.ridge_min_elev_m = -32000;
            cfg.flag_enable_major_river = 0U;
            break;
        case 4: // Titan
            add_ocean(28U);
            add_vex(29U); add_vex(34U);
            add_areal(30U); add_areal(31U); add_areal(32U); add_areal(33U);
            cfg.flag_has_rivers = 1U;
            cfg.ridge_min_elev_m = -32000;
            break;
        case 5: // Pluto
            add_vex(37U); add_vex(40U); add_vex(41U);
            add_sink(35U); add_sink(38U);
            add_areal(36U); add_areal(39U);
            cfg.ridge_min_elev_m = -32000;
            cfg.flag_enable_major_river = 0U;
            break;
        case 6: // Rogue
            add_ocean(42U); add_ocean(45U);
            add_vex(44U); add_vex(48U);
            add_areal(43U); add_areal(46U); add_areal(47U);
            cfg.flag_has_rivers = 1U;
            cfg.ridge_min_elev_m = -32000;
            break;
        case 7: // Martian
            add_vex(51U); add_vex(52U); add_vex(54U); add_vex(55U); add_vex(56U);
            add_sink(51U); add_sink(52U); add_sink(53U);
            add_areal(49U); add_areal(50U);
            cfg.ridge_min_elev_m     = -32000;
            cfg.ridge_opp_drop_min_m = 30;
            cfg.ridge_tpi1_min_m     = 25;
            cfg.flag_has_rivers         = 0U;
            cfg.flag_enable_major_river = 0U;
            break;
        case 8: // Mercurian
            add_vex(61U); add_vex(63U);
            add_sink(59U); add_sink(62U);
            add_areal(57U); add_areal(58U); add_areal(60U);
            cfg.ridge_min_elev_m = -32000;
            cfg.flag_enable_major_river = 0U;
            break;
        case 9: // Super-Mercurian
            add_vex(66U); add_vex(68U);
            add_sink(67U);
            add_areal(64U); add_areal(65U); add_areal(69U); add_areal(70U);
            cfg.ridge_min_elev_m = -32000;
            cfg.flag_enable_major_river = 0U;
            break;
        case 10: // Lava
            add_ocean(71U);
            add_vex(75U); add_vex(76U);
            add_areal(72U); add_areal(73U); add_areal(74U); add_areal(77U);
            cfg.flag_has_rivers = 1U;
            cfg.ridge_min_elev_m = -32000;
            break;
        case 11: // Venusian
            add_vex(81U); add_vex(82U); add_vex(83U); add_vex(84U);
            add_sink(78U); add_sink(83U);
            add_areal(79U); add_areal(80U);
            cfg.sea_level_m = -600;
            cfg.flag_has_rivers = 1U;
            cfg.ridge_min_elev_m = -32000;
            break;
        case 12: // Carbon
            add_ocean(88U);
            add_vex(86U); add_vex(89U);
            add_areal(85U); add_areal(87U); add_areal(90U); add_areal(91U);
            cfg.flag_has_rivers = 1U;
            cfg.ridge_min_elev_m = -32000;
            break;
        default: // Gas / Ice Giants / Chthonian (13..16)
            cfg.flag_enable_major_river = 0U;
            cfg.flag_enable_deep_valley = 0U;
            cfg.flag_enable_escarpment  = 0U;
            cfg.flag_enable_ridge       = 0U;
            cfg.flag_enable_bottleneck  = 0U;
            break;
    }

    paths = make_default_border_runner_paths_01_sys();
    paths.biome_master_bin_path = io_sheet.biome_master_bin_path;
    paths.coords_bin_path       = io_sheet.coords_bin_path;
    paths.river_edges_bin_path  = io_sheet.river_edges_bin_path;
    paths.border_edges_bin_path = "output/bin/planet_border_edges.bin";
    return 0;
}

// -----------------------------------------------------------------------------
// 9. G_system プロシージャル・ステート分割層 パラメータ入力
// -----------------------------------------------------------------------------
inline int32_t init_g_system_state_input_fb(
    const CelestialPipelineBridgeST& bridge,
    const CelestialIoOutputSheetST& io_sheet,
    const NaturalBorderConfigST& border_cfg,
    const BorderRunnerPathsST& border_paths,
    StatePartitionConfigST& cfg,
    StateRunnerPathsST& paths,
    uint16_t tex_subpixel_scale = 12U
) {
    cfg = StatePartitionConfigST{};

    // 海洋判定マスクは F_system と単一真実源として同期
    cfg.ocean_biome_mask_lo = border_cfg.ocean_biome_mask_lo;
    cfg.ocean_biome_mask_hi = border_cfg.ocean_biome_mask_hi;

    cfg.planet_seed                 = bridge.planet_seed;
    cfg.exotic_flag                 = bridge.flag_enable_exotic_singularity;
    cfg.planet_id                   = compute_planet_id_st07(bridge.celestial_type, bridge.planet_seed, cfg.exotic_flag);
    cfg.bypass_target_states        = 1000U;
    cfg.core_ratio_slender_thresh   = 0.15f;
    cfg.slender_land_contact_min    = 0.30f;
    cfg.noise_amplitude             = 0.28f;
    cfg.noise_freq_oct0             = 8.0f;
    cfg.noise_freq_oct1             = 17.0f;
    cfg.noise_freq_oct2             = 33.0f;
    cfg.noise_weight_oct0           = 0.55f;
    cfg.noise_weight_oct1           = 0.30f;
    cfg.noise_weight_oct2           = 0.15f;

    cfg.stage_target_habitable_cells[0]   = 120.0f;
    cfg.stage_target_habitable_cells[1]   = 55.0f;
    cfg.stage_target_habitable_cells[2]   = 32.0f;
    cfg.stage_target_harsh_cells[0]       = 240.0f;
    cfg.stage_target_harsh_cells[1]       = 110.0f;
    cfg.stage_target_harsh_cells[2]       = 64.0f;
    cfg.stage_target_coastal_sea_cells[0] = 300.0f;
    cfg.stage_target_coastal_sea_cells[1] = 150.0f;
    cfg.stage_target_coastal_sea_cells[2] = 90.0f;
    cfg.stage_target_open_ocean_cells[0]  = 1800.0f;
    cfg.stage_target_open_ocean_cells[1]  = 1100.0f;
    cfg.stage_target_open_ocean_cells[2]  = 750.0f;

    static constexpr float kSeedPen[9]   = { 0.0f, 1.0e9f, 0.0f,  0.2f, 5.0f,  4.5f,  4.0f, 3.5f, 3.0f };
    static constexpr float kAssignPen[9] = { 0.0f, 1.0e9f, 0.35f, 0.6f, 14.0f, 12.0f, 9.0f, 7.0f, 5.0f };
    // 二重境界スナップ用重み: 0:NONE=1.0, 2:BIOME=0.90, 3:RAD=0.85 に対して 4:RIVER=0.15..7:RIDGE=0.30 と低く抑え、
    // 自然境界に平行な1セル薄帯を反対側へスナップさせる
    static constexpr float kSnapWeights[9] = { 1.00f, 0.0f, 0.90f, 0.85f, 0.15f, 0.20f, 0.25f, 0.30f, 0.45f };
    for (size_t i = 0U; i < 9U; ++i) {
        cfg.seed_rel_penalty[i]      = kSeedPen[i];
        cfg.assign_rel_penalty[i]    = kAssignPen[i];
        cfg.snap_affinity_weights[i] = kSnapWeights[i];
    }
    cfg.gas_giant_biome_penalty    = 0.15f;
    cfg.snap_plain_margin          = 1.15f;
    cfg.snap_natural_margin        = 1.01f;
    cfg.overlay_hw_coast_px        = 1.60f;
    cfg.overlay_hw_strong_state_px = 1.50f;
    cfg.overlay_hw_plain_state_px  = 1.25f;
    cfg.overlay_hw_sea_state_px    = 1.05f;
    cfg.overlay_hw_internal_nat_px = 0.90f;
    cfg.overlay_aa_px              = 0.75f;
    cfg.min_polar_cos_weight       = 0.08f;

    cfg.cycle_target_area[0]          = cfg.stage_target_habitable_cells[0];
    cfg.cycle_target_area[1]          = cfg.stage_target_habitable_cells[1];
    cfg.cycle_target_area[2]          = cfg.stage_target_habitable_cells[2];
    cfg.cycle_min_merge_area[0]       = 14.0f;
    cfg.cycle_min_merge_area[1]       = 12.0f;
    cfg.cycle_min_merge_area[2]       = 10.0f;
    cfg.cycle_sea_min_merge_area[0]   = 36.0f;
    cfg.cycle_sea_min_merge_area[1]   = 28.0f;
    cfg.cycle_sea_min_merge_area[2]   = 20.0f;
    cfg.slender_aspect_merge_thresh   = 3.6f;
    cfg.slender_compact_merge_thresh  = 0.42f;
    cfg.bts_min_split_sph_area        = 8.0f;
    cfg.bts_internal_barrier_penalty  = 50.0f;
    cfg.bts_minor_seed_scale_min      = 0.45f;
    cfg.merge_max_combined_ratio      = 2.2f;

    cfg.map_width                     = bridge.map_width;
    cfg.map_height                    = bridge.map_height;
    cfg.minor_island_max_cells        = 25U;
    cfg.coastal_islet_max_cells       = 3U;
    cfg.archipelago_max_island_cells  = 18U;
    cfg.slender_max_cells             = 180U;
    cfg.micro_land_min_sectors        = 24U; // 4 cells
    cfg.speckle_land_min_sectors      = 60U; // 10 cells
    cfg.micro_sea_min_sectors         = 72U; // 12 cells
    cfg.state_map_width               = 2400U;
    cfg.state_map_height              = 700U;
    cfg.bypass_threshold_percent      = 95U;
    cfg.tex_subpixel_scale            = (tex_subpixel_scale > 0U) ? tex_subpixel_scale : 12U;
    cfg.border_overlay_width          = 0U;  // B_system式で自動算出 (360x360x12 -> 7606)
    cfg.border_overlay_height         = 0U;  // B_system式で自動算出 (360x360x12 -> 2160)
    cfg.archipelago_max_total_cells   = 45U;
    cfg.archipelago_max_span_cells    = 16U;
    cfg.post_slender_max_cells        = 45U;
    cfg.bts_max_splits_per_cycle      = 600U;
    cfg.bts_max_passes                = 8U;

    cfg.celestial_type                  = bridge.celestial_type;
    cfg.coastal_sea_offshore_rings      = 6U;
    cfg.coastal_islet_max_sea_hops      = 1U;
    cfg.archipelago_max_sea_hops        = 4U;
    cfg.lloyd_iterations                = 2U;
    cfg.noise_waves_per_octave          = 10U;
    cfg.flag_enable_readonly_lock       = 1U;
    cfg.flag_strict_self_audit          = 1U;
    cfg.flag_enable_slender_absorb      = 1U;
    cfg.flag_enable_meander_noise       = 1U;
    cfg.flag_export_state_map_png       = 1U;
    cfg.flag_enable_archipelago_grouping= 1U;
    cfg.flag_soft_biome_for_gas_giant   = (bridge.celestial_type >= 13U) ? 1U : 0U;
    cfg.flag_enable_border_snap         = 1U;
    cfg.border_snap_max_passes          = 6U;
    cfg.flag_export_border_overlay_webp = 1U;
    cfg.overlay_r_strong_u8             = 255U;
    cfg.overlay_r_normal_u8             = 128U;
    cfg.overlay_g_water_chasm_u8        = 255U;
    cfg.overlay_g_cliff_ridge_u8        = 192U;
    cfg.overlay_b_coast_u8              = 255U;
    cfg.overlay_b_territorial_u8        = 160U;
    cfg.overlay_b_sea_zone_u8           = 96U;
    cfg.flag_enable_spherical_correction = 1U;
    cfg.split_merge_cycles              = 3U;
    cfg.boundary_spike_smooth_len       = 2U;
    cfg.flag_enable_homogeneous_borders = 1U;
    cfg.flag_enable_cliff_unlock        = 1U;
    cfg.cliff_unlock_max_passes         = 16U;

    auto add_rim = [&](uint8_t b) {
        set_state_biome_mask_bit_st07(cfg.coastal_rim_mask_lo, cfg.coastal_rim_mask_hi, b);
    };
    auto add_hab = [&](uint8_t b) {
        set_state_biome_mask_bit_st07(cfg.habitable_biome_mask_lo, cfg.habitable_biome_mask_hi, b);
    };
    auto add_harsh = [&](uint8_t b) {
        set_state_biome_mask_bit_st07(cfg.harsh_biome_mask_lo, cfg.harsh_biome_mask_hi, b);
    };
    auto add_polar = [&](uint8_t b) {
        set_state_biome_mask_bit_st07(cfg.polar_biome_mask_lo, cfg.polar_biome_mask_hi, b);
    };

    switch (bridge.celestial_type) {
        case 1: // Terran
            add_rim(4U); add_rim(5U); add_rim(6U);
            add_hab(4U); add_hab(5U); add_hab(6U); add_hab(7U); add_hab(8U); add_hab(9U);
            add_harsh(10U); add_harsh(11U);
            add_polar(12U);
            break;
        case 2: // Hycean
            add_hab(17U); add_hab(18U); add_hab(19U);
            break;
        case 3: // Europa
            add_hab(22U); add_hab(25U); add_hab(26U); add_hab(27U);
            add_harsh(21U); add_harsh(23U);
            break;
        case 4: // Titan
            add_rim(29U);
            add_hab(29U); add_hab(30U); add_hab(31U); add_hab(34U);
            add_harsh(32U); add_harsh(33U);
            break;
        case 5: // Pluto
            add_hab(36U); add_hab(38U); add_hab(40U);
            add_harsh(35U); add_harsh(37U); add_harsh(39U);
            add_polar(41U);
            break;
        case 6: // Rogue
            add_rim(43U);
            add_hab(43U); add_hab(44U); add_hab(47U);
            add_harsh(48U);
            add_polar(46U);
            break;
        case 7: // Martian
            add_hab(51U); add_hab(52U); add_hab(53U); add_hab(54U);
            add_harsh(49U); add_harsh(50U);
            add_polar(55U); add_polar(56U);
            break;
        case 8: // Mercurian
            add_hab(59U); add_hab(60U); add_hab(61U); add_hab(62U);
            add_harsh(57U); add_harsh(58U);
            add_polar(63U);
            break;
        case 9: // Super-Mercurian
            add_hab(66U); add_hab(67U); add_hab(68U); add_hab(70U);
            add_harsh(64U); add_harsh(65U); add_harsh(69U);
            break;
        case 10: // Lava
            add_rim(72U);
            add_hab(72U); add_hab(74U); add_hab(75U); add_hab(76U);
            add_harsh(73U); add_harsh(77U);
            break;
        case 11: // Venusian
            add_hab(79U); add_hab(81U); add_hab(82U); add_hab(83U); add_hab(84U);
            add_harsh(78U); add_harsh(80U);
            break;
        case 12: // Carbon
            add_rim(87U);
            add_hab(86U); add_hab(89U); add_hab(90U);
            add_harsh(85U); add_harsh(87U); add_harsh(91U);
            break;
        default: // Gas / Ice Giants / Chthonian (13..16)
            add_hab(97U); add_hab(99U); add_hab(104U); add_hab(113U); add_hab(120U); add_hab(124U);
            add_polar(101U); add_polar(115U); add_polar(125U);
            break;
    }

    char pid_hex[9]{};
    format_planet_id_hex_st07(cfg.planet_id, pid_hex);

    paths = make_default_state_runner_paths_01_sys();
    paths.biome_master_bin_path    = io_sheet.biome_master_bin_path;
    paths.border_edges_bin_path    = border_paths.border_edges_bin_path;
    paths.sector_states_bin_path   = std::string("output/bin/planet_") + pid_hex + "_sector_states.bin";
    paths.state_graph_bin_path     = std::string("output/bin/planet_") + pid_hex + "_state_graph.bin";
    paths.state_map_png_path       = "output/img/planet_state_map.png";
    paths.border_overlay_webp_path = "output/img/planet_border_overlay.webp";
    return 0;
}
#endif // CELESTIAL_IO_INPUT_FB_HPP
