// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef ASYS_S03_P01_CELESTIAL_PIPELINE_HPP
#define ASYS_S03_P01_CELESTIAL_PIPELINE_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../ST/00_PUB_celestial_physics.hpp"
#include "../ST/01_PUB_celestial_biome.hpp"

// L00: 歴史シミュレータ物理境界フィルタ ＆ 3時代地質オーバーライド (純粋計算)
#include "FB/(FB_S01_L00_P01)_celestial_history_filter.hpp"
#include "FB/(FB_S01_L00_P02)_history_epoch_override.hpp"

// L01: 温暖生命惑星 (Terran: ID 01〜13)
#include "FB/(FB_S01_L01_P01)_crust_topology.hpp"
#include "FB/(FB_S01_L01_P02)_atmospheric_climate.hpp"
#include "FB/(FB_S01_L01_P03)_hydrology_erosion.hpp"

// L02: 全球海洋惑星 (Hycean: ID 14〜20)
#include "FB/(FB_S01_L02_P01)_abyssal_ice_vii.hpp"
#include "FB/(FB_S01_L02_P02)_tidal_superrotation.hpp"
#include "FB/(FB_S01_L02_P03)_plume_hydrothermal.hpp"

// L03: 潮汐破砕・内部海氷殻惑星 (Europa: ID 21〜27)
#include "FB/(FB_S01_L03_P01)_ice_shell_regio.hpp"
#include "FB/(FB_S01_L03_P02)_tidal_cycloid_linea.hpp"
#include "FB/(FB_S01_L03_P03)_chaos_cryovent.hpp"

// L04: 炭化水素流体惑星 (Titan: ID 28〜34)
#include "FB/(FB_S01_L04_P01)_water_ice_craton.hpp"
#include "FB/(FB_S01_L04_P02)_polar_sea_tholin_dunes.hpp"
#include "FB/(FB_S01_L04_P03)_methane_fluvial_cryovolcano.hpp"

// L05: 極低温揮発性氷惑星 (Pluto: ID 35〜41)
#include "FB/(FB_S01_L05_P01)_water_ice_cthulhu.hpp"
#include "FB/(FB_S01_L05_P02)_sputnik_nitrogen_convection.hpp"
#include "FB/(FB_S01_L05_P03)_sublimation_tartarus_cryovolcano.hpp"

// L06: 星間孤立・暗黒地熱惑星 (Rogue: ID 42〜48)
#include "FB/(FB_S01_L06_P01)_atmospheric_collapse_abyss.hpp"
#include "FB/(FB_S01_L06_P02)_hydrothermal_fungal_seamount.hpp"
#include "FB/(FB_S01_L06_P03)_biogeomorphic_root_tectonics.hpp"

// L07: 寒冷乾燥・酸化鉄惑星 (Martian: ID 49〜56)
#include "FB/(FB_S01_L07_P01)_crustal_dichotomy_shield.hpp"
#include "FB/(FB_S01_L07_P02)_valles_rift_outflow_dag.hpp"
#include "FB/(FB_S01_L07_P03)_aeolian_rust_asymmetric_poles.hpp"

// L08: 不毛岩石・無大気衝突惑星 (Mercurian: ID 57〜63)
#include "FB/(FB_S01_L08_P01)_anorthosite_terra_multiring.hpp"
#include "FB/(FB_S01_L08_P02)_basalt_mare_contraction_rupes.hpp"
#include "FB/(FB_S01_L08_P03)_copernican_rays_hollows_shadow.hpp"

// L09: 超高密度・露出金属核惑星 (Super-Mercurian: ID 64〜70)
#include "FB/(FB_S01_L09_P01)_exposed_core_viscous_relaxation.hpp"
#include "FB/(FB_S01_L09_P02)_mega_rupes_impact_melt.hpp"
#include "FB/(FB_S01_L09_P03)_cusp_sputtering_thermal_chasm.hpp"

// L10: 超高温溶融惑星 (Magma Ocean / Lava: ID 71〜77)
#include "FB/(FB_S01_L10_P01)_substellar_magma_ocean.hpp"
#include "FB/(FB_S01_L10_P02)_silicate_rain_obsidian.hpp"
#include "FB/(FB_S01_L10_P03)_mega_chasm_lava_cataract.hpp"

// L11: 超高圧温室・酸性惑星 (Venusian: ID 78〜84)
#include "FB/(FB_S01_L11_P01)_polyphase_tessera_craton.hpp"
#include "FB/(FB_S01_L11_P02)_resurfacing_canali_corona.hpp"
#include "FB/(FB_S01_L11_P03)_chasma_supercritical_snowline.hpp"

// L12: 炭素過剰・還元鉱物惑星 (Carbon: ID 85〜91)
#include "FB/(FB_S01_L12_P01)_graphite_sic_diamond_exhumation.hpp"
#include "FB/(FB_S01_L12_P02)_hydrocarbon_dag_tar_tic.hpp"
#include "FB/(FB_S01_L12_P03)_carbide_saltation_black_erg.hpp"

// L13: 巨大ガス惑星 (Jovian: ID 94〜101)
#include "FB/(FB_S01_L13_P01)_taylor_column_zones_belts.hpp"
#include "FB/(FB_S01_L13_P02)_kelvin_shear_grs_barge.hpp"
#include "FB/(FB_S01_L13_P03)_superbolt_hotspot_polar_crystal.hpp"

// L14: 超高温木星 (Ultra Hot Jovian: ID 102〜109)
#include "FB/(FB_S01_L14_P01)_h_minus_photosphere_hotspot.hpp"
#include "FB/(FB_S01_L14_P02)_mhd_drag_jet_tio_inversion.hpp"
#include "FB/(FB_S01_L14_P03)_iron_rain_clearing_roche_escape.hpp"

// L15: 巨大氷惑星 (Uranian: ID 110〜117)
#include "FB/(FB_S01_L15_P01)_internal_heat_retrograde_methane.hpp"
#include "FB/(FB_S01_L15_P02)_dark_spot_scooter_polar_collar.hpp"
#include "FB/(FB_S01_L15_P03)_diamond_rain_supercritical_ocean.hpp"

// L16: 大気散逸・蒸発コア惑星 (Chthonian: ID 118〜125)
#include "FB/(FB_S01_L16_P01)_bow_shock_core_decompression_magma.hpp"
#include "FB/(FB_S01_L16_P02)_flash_steam_coriolis_l2_nozzle.hpp"
#include "FB/(FB_S01_L16_P03)_solar_sputtering_nightside_mirror.hpp"

// =============================================================================
// A_system 統括パイプライン純粋オーケストレーター (ASYS_S03_P01)
// 責務:
//   - ゼロI/O・ゼロヒープ・3D非依存・設定非保有の純粋惑星物理計算
//   - CelestialSimConfigST と外部注入 CelestialRuleSheetUnionST / ExoticRuleSheetST を受け取り、
//     非所有 SoA 物理場 (CelestialPhysicalFieldViewST) を充填する
// =============================================================================
inline CelestialSimDiagCode execute_celestial_pipeline_s03_p01_fb(
    CelestialSimConfigST& cfg,
    const CelestialRuleSheetUnionST& rules,
    const ExoticRuleSheetST& exotic,
    CelestialPhysicalFieldViewST& field
) noexcept {
    if (cfg.map_width == 0U || cfg.map_height == 0U) {
        cfg.diag_code = static_cast<uint8_t>(CelestialSimDiagCode::ERR_INVALID_GRID);
        return CelestialSimDiagCode::ERR_INVALID_GRID;
    }

    if (cfg.celestial_type < 1U || cfg.celestial_type > 16U) {
        cfg.diag_code = static_cast<uint8_t>(CelestialSimDiagCode::ERR_INVALID_TYPE);
        return CelestialSimDiagCode::ERR_INVALID_TYPE;
    }

    if (field.nx == nullptr || field.ny == nullptr || field.nz == nullptr ||
        field.lat_mrad == nullptr || field.lon_mrad == nullptr || field.substellar_mrad == nullptr ||
        field.temp_k == nullptr || field.humidity == nullptr || field.flow_accum == nullptr ||
        field.bedrock_m == nullptr || field.sediment_m == nullptr || field.thermal_flux == nullptr ||
        field.radiation_dose == nullptr || field.elevation_m == nullptr || field.slope_permille == nullptr ||
        field.tidal_stress_kpa == nullptr || field.aux_metric_m == nullptr || field.coastal_dist_m == nullptr ||
        field.biome_id == nullptr || field.temperature_u8 == nullptr || field.moisture_u8 == nullptr ||
        field.volcanic_u8 == nullptr || field.sublimation_u8 == nullptr || field.radiation_u8 == nullptr ||
        field.downslope_index == nullptr || field.downslope_dir == nullptr ||
        field.scratch_order_u32 == nullptr || field.scratch_aux_u32 == nullptr || field.scratch_elev_i16 == nullptr ||
        field.scratch_f32_0 == nullptr || field.scratch_f32_1 == nullptr ||
        field.scratch_f32_2 == nullptr || field.scratch_f32_3 == nullptr ||
        field.scratch_u8_0 == nullptr || field.scratch_u8_1 == nullptr ||
        field.scratch_u8_2 == nullptr || field.scratch_u8_3 == nullptr) {
        cfg.diag_code = static_cast<uint8_t>(CelestialSimDiagCode::ERR_NULL_FIELD_PTR);
        return CelestialSimDiagCode::ERR_NULL_FIELD_PTR;
    }

    // 1. [L00-P01]: 非所有物理場初期化 ＆ 物理境界歴史フィルタ
    init_celestial_physical_fields_l00_fb(cfg, field);

    CelestialHistoryPlanST history_plan{};
    evaluate_celestial_history_filter_s01_l00_p01_fb(cfg, history_plan);

    // 2. [L01〜L16]: 外部注入ルールシートによる 3幕直列物理シミュレーション
    switch (cfg.celestial_type) {
        case 1:
            execute_terran_crust_topology_s01_l01_p01_fb(rules.terran, cfg, field);
            execute_terran_atmospheric_climate_s01_l01_p02_fb(rules.terran, cfg, field);
            execute_terran_hydrology_erosion_s01_l01_p03_fb(rules.terran, field);
            break;
        case 2:
            execute_hycean_abyssal_ice_vii_s01_l02_p01_fb(rules.hycean, field);
            execute_hycean_tidal_superrotation_s01_l02_p02_fb(rules.hycean, field);
            execute_hycean_plume_hydrothermal_s01_l02_p03_fb(rules.hycean, field);
            break;
        case 3:
            execute_europa_ice_shell_regio_s01_l03_p01_fb(rules.europa, field);
            execute_europa_tidal_cycloid_linea_s01_l03_p02_fb(rules.europa, field);
            execute_europa_chaos_cryovent_s01_l03_p03_fb(rules.europa, field);
            break;
        case 4:
            execute_titan_water_ice_craton_s01_l04_p01_fb(rules.titan, field);
            execute_titan_polar_sea_tholin_dunes_s01_l04_p02_fb(rules.titan, field);
            execute_titan_methane_fluvial_cryovolcano_s01_l04_p03_fb(rules.titan, field);
            break;
        case 5:
            execute_pluto_water_ice_cthulhu_s01_l05_p01_fb(rules.pluto, field);
            execute_pluto_sputnik_nitrogen_convection_s01_l05_p02_fb(rules.pluto, field);
            execute_pluto_sublimation_tartarus_cryovolcano_s01_l05_p03_fb(rules.pluto, field);
            break;
        case 6:
            execute_rogue_atmospheric_collapse_abyss_s01_l06_p01_fb(rules.rogue, field);
            execute_rogue_hydrothermal_fungal_seamount_s01_l06_p02_fb(rules.rogue, field);
            execute_rogue_biogeomorphic_root_tectonics_s01_l06_p03_fb(rules.rogue, field);
            break;
        case 7:
            execute_martian_crustal_dichotomy_shield_s01_l07_p01_fb(rules.martian, field);
            execute_martian_valles_rift_outflow_dag_s01_l07_p02_fb(rules.martian, field);
            execute_martian_aeolian_rust_asymmetric_poles_s01_l07_p03_fb(rules.martian, field);
            break;
        case 8:
            execute_mercurian_anorthosite_terra_multiring_s01_l08_p01_fb(rules.mercurian, field);
            execute_mercurian_basalt_mare_contraction_rupes_s01_l08_p02_fb(rules.mercurian, field);
            execute_mercurian_copernican_rays_hollows_shadow_s01_l08_p03_fb(rules.mercurian, field);
            break;
        case 9:
            execute_super_mercurian_exposed_core_viscous_relaxation_s01_l09_p01_fb(rules.super_mercurian, field);
            execute_super_mercurian_mega_rupes_impact_melt_s01_l09_p02_fb(rules.super_mercurian, field);
            execute_super_mercurian_cusp_sputtering_thermal_chasm_s01_l09_p03_fb(rules.super_mercurian, field);
            break;
        case 10:
            execute_lava_substellar_magma_ocean_s01_l10_p01_fb(rules.lava, field);
            execute_lava_silicate_rain_obsidian_s01_l10_p02_fb(rules.lava, field);
            execute_lava_mega_chasm_lava_cataract_s01_l10_p03_fb(rules.lava, field);
            break;
        case 11:
            execute_venusian_polyphase_tessera_craton_s01_l11_p01_fb(rules.venusian, field);
            execute_venusian_resurfacing_canali_corona_s01_l11_p02_fb(rules.venusian, field);
            execute_venusian_chasma_supercritical_snowline_s01_l11_p03_fb(rules.venusian, field);
            break;
        case 12:
            execute_carbon_graphite_sic_diamond_exhumation_s01_l12_p01_fb(rules.carbon, field);
            execute_carbon_hydrocarbon_dag_tar_tic_s01_l12_p02_fb(rules.carbon, field);
            execute_carbon_carbide_saltation_black_erg_s01_l12_p03_fb(rules.carbon, field);
            break;
        case 13:
            execute_jovian_taylor_column_zones_belts_s01_l13_p01_fb(rules.jovian, field);
            execute_jovian_kelvin_shear_grs_barge_s01_l13_p02_fb(rules.jovian, field);
            execute_jovian_superbolt_hotspot_polar_crystal_s01_l13_p03_fb(rules.jovian, field);
            break;
        case 14:
            execute_uhj_h_minus_photosphere_hotspot_s01_l14_p01_fb(rules.ultra_hot_jovian, field);
            execute_uhj_mhd_drag_jet_tio_inversion_s01_l14_p02_fb(rules.ultra_hot_jovian, field);
            execute_uhj_iron_rain_clearing_roche_escape_s01_l14_p03_fb(rules.ultra_hot_jovian, field);
            break;
        case 15:
            execute_uranian_internal_heat_retrograde_methane_s01_l15_p01_fb(rules.uranian, field);
            execute_uranian_dark_spot_scooter_polar_collar_s01_l15_p02_fb(rules.uranian, field);
            execute_uranian_diamond_rain_supercritical_ocean_s01_l15_p03_fb(rules.uranian, field);
            break;
        case 16:
            execute_chthonian_bow_shock_core_decompression_magma_s01_l16_p01_fb(rules.chthonian, field);
            execute_chthonian_flash_steam_coriolis_l2_nozzle_s01_l16_p02_fb(rules.chthonian, field);
            execute_chthonian_solar_sputtering_nightside_mirror_s01_l16_p03_fb(rules.chthonian, field);
            break;
        default:
            cfg.diag_code = static_cast<uint8_t>(CelestialSimDiagCode::ERR_INVALID_TYPE);
            return CelestialSimDiagCode::ERR_INVALID_TYPE;
    }

    // 3. [L00-P02]: 歴史イベント3時代オーバーライド ＆ 特異放電・放射線帯適用
    apply_history_epoch_override_s01_l00_p02_fb(cfg, history_plan, exotic, field);

    cfg.diag_code = static_cast<uint8_t>(CelestialSimDiagCode::OK);
    return CelestialSimDiagCode::OK;
}

#endif // ASYS_S03_P01_CELESTIAL_PIPELINE_HPP
