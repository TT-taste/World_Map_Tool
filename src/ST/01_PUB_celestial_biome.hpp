// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef CELESTIAL_BIOME_ST_HPP
#define CELESTIAL_BIOME_ST_HPP

#include <cstdint>

// =============================================================================
// 0. 全体仕様書 4項: 放射線修飾フラグ (A_system / B_system 共通参照)
// =============================================================================

// 星周放射線被曝・プラズマ励起修飾フラグ (Bit 7: 0x80)
static constexpr uint8_t BIOME_FLARE_RADIATION_MASK  = 0x80;

// =============================================================================
// 1. 惑星生成用 バイオーム判定入出力構造体 (降順配置による自然アライメント)
// =============================================================================

// セル計算結果ペア (アライメント順序: 2バイト -> 1バイト)
struct CellOutputST {
    int16_t terrain_elevation_m;    // 地形生標高 (m: 海底の負標高・クレーター起伏も保持)
    uint8_t biome_id;               // 確定バイオームID (01〜126, または Bit 7: +0x80)
};

// セル局所物理場入力構造体 (60 Bytes / 降順自然アライメント完全一致)
struct CellInputST {
    // 4バイト境界 (合計 44 Bytes: 4B * 11)
    int32_t  dist_coast_m;          // 海岸線符号付き距離 (m: >=0 陸地, <0 海洋)
    int32_t  dist_ridge_m;          // 造山帯・山脈境界への距離 (m, -1=なし)
    int32_t  dist_mouth_m;          // 河川河口ノードへの距離 (m, -1=なし)
    int32_t  dist_river_m;          // 本流河川流路中心線への距離 (m, -1=なし)
    int32_t  dist_linea_m;          // 潮汐張力リネア亀裂中心線への距離 (m, -1=なし)
    int32_t  dist_rift_m;           // 地殻断裂・リフト中心線への距離 (m, -1=なし)
    int32_t  dist_scarp_m;          // 冷却収縮スラスト断崖中心線への距離 (m, -1=なし)
    int32_t  dist_vent_m;           // 火山火道・熱水/氷火山ベント母点への距離 (m, -1=なし)
    int32_t  dist_basin_m;          // 衝突盆地・クレーター母点への距離 (m, -1=なし)
    int32_t  dist_vortex_m;         // 大気暴風渦(大赤斑/大暗斑)母点への距離 (m, -1=なし)
    int32_t  dist_jet_m;            // 超音速ジェット気流・散逸テイル軸への距離 (m, -1=なし)

    // 2バイト境界 (合計 10 Bytes: 2B * 5)
    int16_t  elevation_m;           // 地形標高 (m)
    uint16_t slope_promille;        // 局所勾配 (‰)
    uint16_t dist_substellar_mrad;  // 恒星直下点大円角距離 (mrad: 0〜3142)
    uint16_t flow_accum;            // 水理DAG集水累積流量
    uint16_t tidal_stress_kpa;      // 潮汐引張応力 (kPa)

    // 1バイト境界 (合計 6 Bytes: 1B * 6) ★合計60 Bytesで4B境界完全整合
    uint8_t  temperature;           // 局所平衡温度スケール (0〜255)
    uint8_t  moisture;              // 局所大気湿度スケール (0〜255)
    uint8_t  sublimation_flux;      // 揮発分昇華フラックス強度 (0〜255)
    uint8_t  is_ice_vii_diapir;     // 高圧結晶氷(Ice VII/X)・ダイヤモンドダイアピル隆起フラグ (0/1)
    uint8_t  flare_active_flag;     // 星周放射線・プラズマ励起被曝フラグ (0/1)
    uint8_t  discharge_flux;        // 星周プラズマ放電・磁気トラップフラックス強度 (0〜255)
};
static_assert(sizeof(CellInputST) == 60, "CellInputST must be strictly 60 bytes");

// =============================================================================
// 2. 全16天体クラス別 データシート構造体 (全体仕様書 ＆ 01_FB_docs 完全準拠)
// =============================================================================

// -----------------------------------------------------------------------------
// 天体クラス 01: 温暖生命圏（地球型 / Terran）データシート [ID 01〜13: 13相]
// 基準半径比 (planet_scale): 0.800 〜 1.600
// -----------------------------------------------------------------------------
struct TerranRuleSheetST {
    // 4バイト境界 (合計 24 Bytes: 4B * 6)
    int32_t  coastal_dist_max_m;           // 沿岸帯最大沖合・水際距離 (45,000m)
    int32_t  ocean_coastal_max_dist_m;     // 沿岸浅水域最大沖合距離 (10,000m)
    int32_t  coast_band_dist_thresh_m;     // 陸側水際海岸バンド幅 (30,000m)
    int32_t  delta_mouth_dist_thresh_m;    // 河口デルタ影響半径 (95,000m)
    int32_t  cliff_ridge_dist_thresh_m;    // 急峻断崖海岸の山脈近接距離 (40,000m)
    int32_t  inland_river_half_width_m;    // 内陸大河川流路半幅 (7,500m)

    // 2バイト境界 (合計 30 Bytes: 2B * 15)
    int16_t  sea_level_elevation_m;        // 海面基準標高 (0m)
    int16_t  zero_offset_elevation_m;      // 陸地0m退避オフセット (+1m)
    int16_t  coastal_waters_min_elev_m;    // 沿岸浅水域下限水深 (-50m)
    int16_t  shelf_min_elev_m;             // 大陸棚・浅海下限水深 (-200m)
    int16_t  ocean_coastal_min_elev_m;     // 沿岸浅水域下限水深別名 (-30m)
    int16_t  ocean_shelf_min_elev_m;       // 大陸棚・浅海下限水深別名 (-200m)
    int16_t  alpine_high_elev_m;           // 造山帯高山・本峰標高閾値 (+2200m〜+2500m)
    int16_t  alpine_mid_elev_m;            // 造山帯高山・急峻中高山標高閾値 (+1200m〜+1500m)
    int16_t  delta_max_elev_m;             // 河口デルタ・湿地上限標高 (+60m)
    int16_t  beach_max_elev_m;             // 砂浜海岸上限標高 (+80m)
    uint16_t alpine_slope_thresh_pm;       // 造山帯中高山最低勾配 (220‰〜300‰)
    uint16_t delta_river_flow_min;         // 河口デルタ・大河川形成最低集水流量 (38)
    uint16_t inland_river_flow_min;        // 内陸大河川最低集水流量
    uint16_t cliff_coast_min_slope_pm;     // 急峻断崖海岸最低勾配 (160‰〜450‰)
    uint16_t beach_max_slope_pm;           // 砂浜海岸平坦度上限勾配 (75‰)

    // 1バイト境界 (合計 23 Bytes: 1B * 23)
    uint8_t  polar_sea_ice_temp_max;       // 極地海氷凍結上限温度 (0〜255)
    uint8_t  polar_ice_sheet_temp_max;     // 極地大陸氷床形成上限温度 (0〜255)
    uint8_t  desert_moisture_max;          // 風食乾燥砂漠上限湿度
    uint8_t  desert_moisture_limit;        // 風食乾燥砂漠上限湿度別名
    uint8_t  desert_temp_min;              // 風食乾燥砂漠下限温度
    uint8_t  rainforest_temp_min;          // 熱帯雨林下限温度
    uint8_t  rainforest_moisture_min;      // 熱帯雨林下限湿度
    uint8_t  rainforest_moist_min;         // 熱帯雨林下限湿度別名
    uint8_t  temperate_moisture_min;       // 温帯森林下限湿度
    uint8_t  temperate_moist_min;          // 温帯森林下限湿度別名
    uint8_t  id_abyssal_ocean;             // [ID 01] 超深海平原
    uint8_t  id_continental_shelf;         // [ID 02] 大陸棚・浅海
    uint8_t  id_coastal_waters;            // [ID 03] 沿岸浅水域
    uint8_t  id_sandy_beach_coast;         // [ID 04] 砂浜海岸
    uint8_t  id_cliff_coast;               // [ID 05] 急峻断崖海岸
    uint8_t  id_delta_wetland;             // [ID 06] 河口デルタ・湿地
    uint8_t  id_tropical_rainforest;       // [ID 07] 熱帯雨林
    uint8_t  id_temperate_forest;          // [ID 08] 温帯森林
    uint8_t  id_savanna_steppe;            // [ID 09] サバナ・温帯草原
    uint8_t  id_erg_dune_desert;           // [ID 10] 風食乾燥砂漠
    uint8_t  id_orogenic_alpine;           // [ID 11] 造山帯高山
    uint8_t  id_polar_ice_sheet;           // [ID 12] 極地大陸氷床
    uint8_t  id_polar_sea_ice;             // [ID 13] 極地海氷
};

// -----------------------------------------------------------------------------
// 天体クラス 02: 全球海洋圏（ハイセアン型 / サブノーティカ型海洋惑星）データシート [ID 14〜20: 7相]
// 基準半径比 (planet_scale): 1.200 〜 2.600
// -----------------------------------------------------------------------------
struct HyceanRuleSheetST {
    // 4バイト境界 (合計 12 Bytes: 4B * 3)
    int32_t  seamount_plume_radius_m;      // 巨大海底海山プルーム影響半径 (m)
    int32_t  thermal_rift_half_width_m;    // 海底溶岩裂罅・熱水回廊半幅 (m)
    int32_t  thermal_vent_radius_m;        // 熱水チムニー噴出孔影響半径 (m)

    // 2バイト境界 (合計 14 Bytes: 2B * 7)
    int16_t  sea_level_elevation_m;        // 海面基準標高 (0m: Z>=0m で浮遊小島)
    int16_t  zero_offset_elevation_m;      // 陸地0m退避オフセット (+1m)
    int16_t  caldera_shallows_min_elev_m;  // カルデラ礁湖・浅瀬原下限水深 (-50m)
    int16_t  seamount_plateau_min_elev_m;  // 巨大海山プラトー下限水深 (-500m)
    int16_t  thermal_rift_max_elev_m;      // 海底溶岩裂罅上限水深 (-500m 〜 -2000m)
    int16_t  ice_vii_max_depth_m;          // 高圧結晶熱氷底(Ice VII)露出水深閾値 (m)
    uint16_t nightside_substellar_min_mrad;// 夜側永久凍結氷殻開始直下点角距離 (mrad: >1570mrad = 90度超)

    // 1バイト境界 (合計 8 Bytes: 1B * 8)
    uint8_t  nightside_ice_temp_max;       // 夜側氷殻凍結上限温度 (0〜255)
    uint8_t  id_abyssal_void;              // [ID 14] 虚無超深海・ヴォイド深淵
    uint8_t  id_mega_seamount_plateau;     // [ID 15] 巨大海底海山プラトー
    uint8_t  id_caldera_shallows_lagoon;   // [ID 16] カルデラ礁湖・浅瀬原
    uint8_t  id_thermal_rift;              // [ID 17] 海底溶岩裂罅・熱水回廊
    uint8_t  id_floating_islets;           // [ID 18] 浮遊小島・火山群島水域
    uint8_t  id_ice_vii_bedrock;           // [ID 19] 高圧結晶熱氷底・Ice VII露頭
    uint8_t  id_nightside_glaciated_shell; // [ID 20] 夜側永久凍結氷殻
};

// -----------------------------------------------------------------------------
// 天体クラス 03: 潮汐破砕・内部海氷殻圏（エウロパ型 / 被覆海洋惑星）データシート [ID 21〜27: 7相]
// 基準半径比 (planet_scale): 0.150 〜 0.500
// -----------------------------------------------------------------------------
struct EuropaRuleSheetST {
    // 4バイト境界 (合計 12 Bytes: 4B * 3)
    int32_t  plume_vent_radius_m;          // クライオ水蒸気噴出孔半径 (3,000m〜5,000m)
    int32_t  linea_half_width_m;           // 潮汐張力リネア亀裂帯半幅 (15,000m)
    int32_t  basin_radius_m;               // パリンプセスト衝突断裂盆地半径 (100,000m)

    // 2バイト境界 (合計 12 Bytes: 2B * 6)
    int16_t  ocean_lead_max_elev_m;        // 内部海露出クレバス上限標高 (-500m)
    int16_t  terra_min_elev_m;             // 古代安定氷殻小大陸(暗色テラ)最低標高 (+300m)
    int16_t  chaos_min_elev_m;             // カオス破砕氷原起伏標高閾値 (+100m)
    uint16_t plume_stress_thresh_kpa;      // 水蒸気噴出孔開口引張応力閾値 (40kPa)
    uint16_t ocean_lead_stress_thresh_kpa; // 内部海露出リード開口引張応力閾値 (25kPa)
    uint16_t chaos_min_slope_pm;           // カオス破砕氷原最低急勾配閾値 (‰)

    // 1バイト境界 (合計 7 Bytes: 1B * 7)
    uint8_t  id_high_albedo_ridged_plains; // [ID 21] 高反射平滑帯状氷原
    uint8_t  id_ancient_stable_terra;      // [ID 22] 古代安定氷殻小大陸・暗色テラ
    uint8_t  id_tiger_stripe_fractures;    // [ID 23] 潮汐張力リネア亀裂帯
    uint8_t  id_exposed_ocean_lead;        // [ID 24] 内部海露出クレバス・開水面リード
    uint8_t  id_active_vapor_plume_vent;   // [ID 25] クライオ水蒸気噴出孔
    uint8_t  id_congealed_chaos_terrain;   // [ID 26] カオス破砕再凍結氷原
    uint8_t  id_impact_palimpsest_basin;   // [ID 27] パリンプセスト衝突断裂盆地
};

// -----------------------------------------------------------------------------
// 天体クラス 04: 炭化水素流体圏（タイタン型）データシート [ID 28〜34: 7相]
// 基準半径比 (planet_scale): 0.250 〜 0.600
// -----------------------------------------------------------------------------
struct TitanRuleSheetST {
    // 4バイト境界 (合計 12 Bytes: 4B * 3)
    int32_t  cryo_vent_radius_m;           // クライオ氷火山溶岩原半径 (45,000m)
    int32_t  river_half_width_m;           // 樹状メタン削開河川網半幅 (3,000m)
    int32_t  playa_basin_radius_m;         // 有機蒸発岩プラヤ盆地許容半径 (m)

    // 2バイト境界 (合計 20 Bytes: 2B * 10)
    int16_t  sea_level_elevation_m;        // 液体炭化水素海基準面標高 (0m)
    int16_t  zero_offset_elevation_m;      // 陸地0m退避オフセット (+1m)
    int16_t  bedrock_high_elev_m;          // ザナドゥ水氷基盤岩高地・本峰標高 (+800m)
    int16_t  bedrock_mid_elev_m;           // ザナドゥ水氷基盤岩高地・中高山標高 (+500m)
    int16_t  karst_min_elev_m;             // 有機迷路カルスト台地最低標高 (+200m)
    int16_t  karst_max_elev_m;             // 有機迷路カルスト台地最高標高 (+600m)
    int16_t  playa_max_elev_m;             // 有機蒸発岩・干上がり湖底プラヤ上限標高 (m)
    uint16_t river_flow_min;               // メタン河川形成最低集水流量
    uint16_t bedrock_slope_pm;             // 水氷基盤岩高地最低急勾配 (‰)
    uint16_t karst_min_slope_pm;           // 有機迷路カルスト台地最低丘陵勾配 (‰)

    // 1バイト境界 (合計 7 Bytes: 1B * 7)
    uint8_t  id_liquid_hydrocarbon_sea;    // [ID 28] 液体炭化水素海
    uint8_t  id_methane_fluvial_network;   // [ID 29] 樹状メタン削開河川網
    uint8_t  id_labyrinth_karst_plateau;   // [ID 30] 有機迷路カルスト台地
    uint8_t  id_organic_evaporite_playa;   // [ID 31] 有機蒸発岩・干上がり湖底プラヤ
    uint8_t  id_tholin_erg_dune_field;     // [ID 32] ソリン有機物砂丘列
    uint8_t  id_water_ice_bedrock_highlands;// [ID 33] 水氷基盤岩高地・ザナドゥ大陸
    uint8_t  id_cryovolcanic_outflow_plain;// [ID 34] クライオ氷火山溶岩原
};

// -----------------------------------------------------------------------------
// 天体クラス 05: 極低温揮発性氷圏（冥王星 / HD 107146 b外縁型）データシート [ID 35〜41: 7相]
// 基準半径比 (planet_scale): 0.150 〜 2.200
// -----------------------------------------------------------------------------
struct PlutoRuleSheetST {
    // 4バイト境界 (合計 8 Bytes: 4B * 2)
    int32_t  basin_radius_m;               // スプートニク巨大衝突盆地半径 (500,000m)
    int32_t  cryo_dome_radius_m;           // 巨大クライオ氷火山ドーム(ライト山)半径 (50,000m)

    // 2バイト境界 (合計 12 Bytes: 2B * 6)
    int16_t  basin_floor_max_elev_m;       // 窒素氷対流平原上限標高 (-1500m〜-500m)
    int16_t  chaos_range_min_elev_m;       // 漂流水氷山塊・縁辺カオス山系最低標高 (+200m)
    int16_t  highland_base_elev_m;         // 昇華陥没ピット原上限標高 (+500m)
    int16_t  pinnacle_min_elev_m;          // メタン昇華ブレード尖塔群最低標高 (+1500m)
    uint16_t chaos_range_min_slope_pm;     // 縁辺カオス山系最低急勾配 (‰)
    uint16_t pinnacle_slope_pm;            // メタン昇華ブレード尖塔群最低急勾配 (250‰)

    // 1バイト境界 (合計 10 Bytes: 1B * 10)
    uint8_t  pinnacle_flux_min;            // ブレード尖塔群形成最低昇華強度
    uint8_t  pit_flux_min;                 // 昇華陥没ピット形成最低昇華強度
    uint8_t  polar_snow_temp_max;          // 積層メタン霜極冠上限温度 (0〜255)
    uint8_t  id_nitrogen_ice_plains;       // [ID 35] 窒素氷対流平原・スプートニク盆地
    uint8_t  id_floating_chaos_ranges;     // [ID 36] 漂流水氷山塊・縁辺カオス山系
    uint8_t  id_penitentes_blade_spires;   // [ID 37] メタン昇華ブレード尖塔群
    uint8_t  id_sublimation_pit_field;     // [ID 38] 揮発性昇華陥没ピット原
    uint8_t  id_dark_tholin_highlands;     // [ID 39] 暗色ソリン古代水氷大陸・クトゥルフ台地
    uint8_t  id_giant_cryovolcanic_dome;   // [ID 40] 巨大クライオ氷火山ドーム
    uint8_t  id_polar_methane_snow;        // [ID 41] 積層メタン霜極冠・極域雪原
};

// -----------------------------------------------------------------------------
// 天体クラス 06: 星間孤立・暗黒地熱圏（自由浮遊惑星型 / 生体地質破砕型）データシート [ID 42〜48: 7相]
// 基準半径比 (planet_scale): 0.800 〜 2.000
// -----------------------------------------------------------------------------
struct RogueRuleSheetST {
    // 4バイト境界 (合計 16 Bytes: 4B * 4)
    int32_t  chimney_vent_radius_m;        // 深海熱水チムニー鉱塔原半径 (m)
    int32_t  fungal_reef_radius_m;         // 生体石灰化キノコ海山・発光リーフ影響半径 (m)
    int32_t  mound_vent_radius_m;          // 巨大菌糸マウンドドーム地熱ベント半径 (m)
    int32_t  mound_rift_half_width_m;      // 陸上地熱断裂オアシス半幅 (m)

    // 2バイト境界 (合計 12 Bytes: 2B * 6)
    int16_t  sea_level_elevation_m;        // 暗黒海洋基準面標高 (0m)
    int16_t  zero_offset_elevation_m;      // 陸地0m退避オフセット (+1m)
    int16_t  chimney_max_elev_m;           // 深海熱水チムニー上限水深 (-1000m)
    int16_t  fungal_seamount_min_elev_m;   // 生体キノコ海山最低水深 (-800m)
    int16_t  bio_chasm_min_elev_m;         // 巨根侵食破砕地溝・バイオクラック高地最低標高 (+800m)
    uint16_t bio_chasm_min_slope_pm;       // バイオクラック高地最低急勾配 (‰)

    // 1バイト境界 (合計 8 Bytes: 1B * 8)
    uint8_t  sea_ice_temp_max;             // 菌糸バインディング結氷殻上限温度 (0〜255)
    uint8_t  id_abyssal_dark_ocean;        // [ID 42] 漆黒超深海平原
    uint8_t  id_biomineralized_fungal_seamount; // [ID 43] 生体石灰化キノコ海山・発光バイオリーフ
    uint8_t  id_hydrothermal_chimney_field;// [ID 44] 深海熱水チムニー鉱塔原
    uint8_t  id_mycelial_bound_sea_ice;    // [ID 45] 菌糸バインディング結氷殻
    uint8_t  id_frozen_noble_gas_plain;    // [ID 46] 希ガス凝集凍結平原
    uint8_t  id_macro_mycelial_mound_dome; // [ID 47] 巨大菌糸マウンドドーム・地熱発光オアシス
    uint8_t  id_mycelial_bio_chasm_highlands; // [ID 48] 巨根侵食破砕地溝・バイオクラック高地
};

// -----------------------------------------------------------------------------
// 天体クラス 07: 寒冷乾燥・酸化鉄圏（火星型 / Martian）データシート [ID 49〜56: 8相]
// 基準半径比 (planet_scale): 0.350 〜 0.700
// -----------------------------------------------------------------------------
struct MartianRuleSheetST {
    // 4バイト境界 (合計 16 Bytes: 4B * 4)
    int32_t  shield_volcano_radius_m;      // 巨大玄武岩盾状火山ホットスポット半径 (100,000m〜300,000m)
    int32_t  rift_half_width_m;            // 巨大地溝帯・構造断裂峡谷半幅 (25,000m)
    int32_t  dry_river_half_width_m;       // 古代大洪水枯渇水路半幅 (4,000m)
    int32_t  playa_basin_radius_m;         // 塩類蒸発湖底プラヤ盆地許容半径 (300,000m)

    // 2バイト境界 (合計 12 Bytes: 2B * 6)
    int16_t  shield_volcano_min_elev_m;    // 巨大盾状火山最低標高 (+4000m)
    int16_t  highlands_min_elev_m;         // 古代衝突クレーター高地・基盤クラトン最低標高 (+1000m)
    int16_t  playa_max_elev_m;             // 蒸発湖底プラヤ上限標高 (-1000m)
    int16_t  polar_ice_max_elev_m;         // 極冠氷床上限標高 (+4000m, 超高山除外)
    uint16_t playa_max_slope_pm;           // プラヤ湖底平坦度上限勾配 (50‰)
    uint16_t dry_river_flow_min;           // 古代枯渇流路形成最低累積流量 (120)

    // 1バイト境界 (合計 10 Bytes: 1B * 10)
    uint8_t  co2_polar_temp_max;           // 積層CO2ドライアイス極冠上限温度 (0〜255)
    uint8_t  h2o_ice_temp_max;             // 露出H2O基盤水氷床・永久凍土帯上限温度 (0〜255)
    uint8_t  id_ferric_erg_dunes;          // [ID 49] 酸化鉄粉塵平野・赤色風成砂丘列
    uint8_t  id_noachian_cratered_highlands;// [ID 50] 古代衝突クレーター高地・基盤クラトン
    uint8_t  id_tectonic_rift_chasm;       // [ID 51] 巨大地溝帯・構造断裂峡谷
    uint8_t  id_ancient_outflow_channels;  // [ID 52] 古代大洪水枯渇水路・流出回廊
    uint8_t  id_evaporite_salt_playa;      // [ID 53] 塩類・硫酸塩蒸発湖底プラヤ
    uint8_t  id_basaltic_shield_volcano;   // [ID 54] 巨大玄武岩盾状火山・カルデラ山塊
    uint8_t  id_basal_h2o_ice_sheet;       // [ID 55] 露出H₂O基盤水氷床・永久凍土帯
    uint8_t  id_co2_polar_layered_deposits;// [ID 56] 積層CO₂ドライアイス極冠・スパイラル氷原
};

// -----------------------------------------------------------------------------
// 天体クラス 08: 不毛岩石・無大気衝突圏（月・通常水星型 / Mercurian）データシート [ID 57〜63: 7相]
// 基準半径比 (planet_scale): 0.200 〜 0.450
// -----------------------------------------------------------------------------
struct MercurianRuleSheetST {
    // 4バイト境界 (合計 16 Bytes: 4B * 4)
    int32_t  multi_ring_basin_radius_m;    // 多重リング衝突盆地許容半径 (400,000m)
    int32_t  ray_ejecta_outer_radius_m;    // 放射条噴出物・クレーター環山群外周半径 (m)
    int32_t  scarp_half_width_m;           // 冷却収縮スラスト断崖影響半幅 (8,000m)
    int32_t  pyro_vent_radius_m;           // 無大気火砕噴出原ベント半径 (m)

    // 2バイト境界 (合計 14 Bytes: 2B * 7)
    int16_t  highlands_min_elev_m;         // 斜長岩古代衝突高地・基盤テラ最低標高 (+1000m)
    int16_t  basin_floor_max_elev_m;       // 多重リング衝突盆地底上限標高 (-1000m)
    int16_t  cold_trap_max_elev_m;         // 極域永久影コールドトラップ上限標高 (0m)
    uint16_t scarp_min_slope_pm;           // スラスト断崖最低急勾配 (350‰)
    uint16_t rim_terrace_min_slope_pm;     // クレーター環山群テラス最低急勾配 (‰)
    uint16_t basin_floor_max_slope_pm;     // 衝突盆地底平坦度上限勾配 (60‰)
    uint16_t cold_trap_max_slope_pm;       // コールドトラップ氷床上限勾配 (80‰)

    // 1バイト境界 (合計 9 Bytes: 1B * 9)
    uint8_t  cold_trap_temp_max;           // 永久影水氷残存上限温度 (0〜255)
    uint8_t  hollow_flux_min;              // 昇華陥没ホロウ群発生最低昇華強度 (0〜255)
    uint8_t  id_mare_basalt_regolith_plains;// [ID 57] 衝突粉砕レゴリス平原・玄武岩低地
    uint8_t  id_anorthositic_cratered_highlands;// [ID 58] 斜長岩古代衝突高地・基盤テラ
    uint8_t  id_multi_ring_basin_floor;    // [ID 59] 多重リング衝突盆地底・溶融平原
    uint8_t  id_ray_system_ejecta_rim;     // [ID 60] 放射条噴出物覆域・クレーター環山群
    uint8_t  id_lobate_thrust_scarp;       // [ID 61] 冷却収縮スラスト断崖・ルペス
    uint8_t  id_sublimation_hollow_pyro_vents;// [ID 62] 昇華陥没ホロウ群・火砕噴出原
    uint8_t  id_polar_cold_trap_water_ice; // [ID 63] 極域永久影コールドトラップ水氷
};

// -----------------------------------------------------------------------------
// 天体クラス 09: 超高密度・露出金属核圏（スーパー・マーキュリー型 / 鉄惑星）データシート [ID 64〜70: 7相]
// 基準半径比 (planet_scale): 0.300 〜 0.800
// -----------------------------------------------------------------------------
struct SuperMercurianRuleSheetST {
    // 4バイト境界 (合計 16 Bytes: 4B * 4)
    int32_t  scarp_half_width_m;           // 金属衝上メガクリフ影響半幅 (12,000m)
    int32_t  thermal_rift_half_width_m;    // 昼夜熱疲労亀裂回廊半幅 (m)
    int32_t  melt_basin_radius_m;          // 金属多重リング衝突盆地許容半径 (m)
    int32_t  ductile_rim_outer_radius_m;   // 延性塑性変形クレーター環山群外周半径 (m)

    // 2バイト境界 (合計 18 Bytes: 2B * 9)
    int16_t  melt_basin_max_elev_m;        // インパクトメルト盆地底上限標高 (-2000m)
    int16_t  slag_plain_max_elev_m;        // 重金属酸化物スラグ平原上限標高 (-500m)
    int16_t  mag_regolith_max_elev_m;      // 磁気トラップ微細鉄粉レゴリス原上限標高 (0m)
    uint16_t scarp_min_slope_pm;           // 金属メガクリフ最低急勾配 (400‰)
    uint16_t thermal_terrace_min_slope_pm; // 昼夜熱破砕テラス最低勾配 (‰)
    uint16_t ductile_rim_min_slope_pm;     // 延性塑性変形クレーター環山最低勾配 (‰)
    uint16_t melt_basin_max_slope_pm;      // インパクトメルト盆地底平坦度上限勾配 (‰)
    uint16_t slag_plain_max_slope_pm;      // スラグ平原平坦度上限勾配 (50‰)
    uint16_t thermal_shock_min_mrad;       // 昼夜熱疲労帯開始直下点角距離 (mrad)

    // 1バイト境界 (合計 9 Bytes: 1B * 9)
    uint8_t  thermal_shock_temp_min;       // 昼夜熱衝撃発生下限温度 (0〜255)
    uint8_t  mag_regolith_flux_min;        // 磁気トラップ鉄粉凝集最低磁場フラックス (0〜255)
    uint8_t  id_metallic_crystalline_bedrock;// [ID 64] 高反射純鉄ニッケル基盤・フェロクラトン
    uint8_t  id_heavy_metal_slag_plains;   // [ID 65] 重金属酸化物スラグ平原・低地溶融溜まり
    uint8_t  id_metallic_thrust_megacliffs;// [ID 66] 金属衝上メガクリフ・収縮大断壁群
    uint8_t  id_metallic_impact_melt_floor;// [ID 67] 金属多重リング衝突盆地底・インパクトメルト平原
    uint8_t  id_ductile_rim_crater_complex;// [ID 68] 延性塑性変形クレーター・めくれ上がり環山群
    uint8_t  id_magnetic_iron_regolith_plains;// [ID 69] 磁気トラップ微細鉄粉レゴリス原
    uint8_t  id_thermal_shock_shattered_terraces;// [ID 70] 昼夜熱疲労破砕テラス・熱亀裂回廊
};

// -----------------------------------------------------------------------------
// 天体クラス 10: 超高温溶融惑星（マグマオーシャン型 / Lava World）データシート [ID 71〜77: 7相]
// 基準半径比 (planet_scale): 0.600 〜 1.400
// (10_FB_超高温溶融惑星.md 準拠)
// -----------------------------------------------------------------------------
struct LavaRuleSheetST {
    // 4バイト境界 (合計 20 Bytes: 4B * 5)
    int32_t  pahoehoe_margin_max_dist_m;   // 半凝固縄状パホホイ溶岩岸最大沖合距離 (m)
    int32_t  caldera_sink_radius_m;        // カルデラ陥没溶岩湖・マグマプール半径 (m)
    int32_t  lava_chasm_coast_dist_m;      // 溶岩瀑布・メガ裂罅キャニオン沿岸距離 (m)
    int32_t  pyroclastic_vent_radius_m;    // 火砕噴出孔拡散半径 (15,000m)
    int32_t  vapor_fallout_dist_thresh_m;  // 珪酸塩蒸気降雨到達距離 (60,000m)

    // 2バイト境界 (合計 16 Bytes: 2B * 8)
    int16_t  sea_level_elevation_m;        // マグマ海面基準標高 (0m)
    int16_t  zero_offset_elevation_m;      // 陸地0m退避オフセット (+1m)
    int16_t  pahoehoe_min_elev_m;          // パホホイ溶岩岸下限水深 (-100m)
    int16_t  caldera_sink_max_elev_m;      // カルデラ陥没溶岩湖上限標高 (m)
    int16_t  metal_sheath_min_elev_m;      // 難揮発性焦土・金属被膜高地最低標高 (+1000m)
    uint16_t lava_chasm_min_slope_pm;      // 溶岩瀑布キャニオン最低急勾配 (‰)
    uint16_t terminator_substellar_mrad;   // 明暗境界急冷フロント開始角距離 (1280mrad)
    uint16_t nightside_min_mrad;           // 夜側半球開始直下点角距離 (1570mrad)

    // 1バイト境界 (合計 10 Bytes: 1B * 10)
    uint8_t  vapor_condensation_temp_max;  // 珪酸塩蒸気凝結降雨上限温度 (190)
    uint8_t  vapor_condensation_temp_min;  // 珪酸塩蒸気凝結降雨下限温度 (95)
    uint8_t  id_silicate_magma_ocean;      // [ID 71] 融解珪酸塩マグマオーシャン・白熱溶融海
    uint8_t  id_pahoehoe_lava_crust_margin;// [ID 72] 半凝固パホホイ溶岩岸・薄殻マージン
    uint8_t  id_obsidian_vitrophyre_plain; // [ID 73] 急冷黒曜石ガラス砂漠・ビトロファイア平原
    uint8_t  id_pyroclastic_vent_rock_rain;// [ID 74] 珪酸塩鉱物降雨・火砕凝結フロント
    uint8_t  id_lava_chasm_cataracts;      // [ID 75] 溶岩瀑布・熱応力メガ裂罅キャニオン
    uint8_t  id_caldera_lava_sinks;        // [ID 76] カルデラ陥没溶岩湖・マグマプール群
    uint8_t  id_condensed_heavy_metal_highlands;// [ID 77] 強熱照射・難揮発性焦土台地
    uint8_t  id_basaltic_flood_plateau;    // [互換エイリアス: ID 73]
};

// -----------------------------------------------------------------------------
// 天体クラス 11: 超高圧温室・酸性惑星（金星型 / Venusian）データシート [ID 78〜84: 7相]
// 基準半径比 (planet_scale): 0.800 〜 1.200
// (11_FB_超高圧温室・酸性惑星.md 準拠)
// -----------------------------------------------------------------------------
struct VenusianRuleSheetST {
    // 4バイト境界 (合計 16 Bytes: 4B * 4)
    int32_t  pancake_dome_radius_m;        // 粘性溶岩パンケーキドーム群半径 (20,000m)
    int32_t  ejecta_flow_radius_m;         // 構造リフト峡谷・流動トラフ影響半径 (m)
    int32_t  nova_fracture_half_width_m;   // 溶岩カナリ蛇行溝・放射状断裂半幅 (m)
    int32_t  corona_ring_half_width_m;     // コロナ環状陥没帯・マントルリング群半幅 (m)

    // 2バイト境界 (合計 6 Bytes: 2B * 3)
    int16_t  metallic_frost_min_elev_m;    // 重金属硫化物蒸着峰最低標高 (+3500m)
    int16_t  tessera_min_elev_m;           // 破砕テセラ剪断高地最低標高 (+1000m)
    int16_t  ejecta_flow_max_elev_m;       // 低地溶岩被覆上限標高 (+800m)

    // 1バイト境界 (合計 7 Bytes: 1B * 7)
    uint8_t  id_dense_co2_basaltic_planitia;// [ID 78] 超臨界CO₂研磨玄武岩低平原
    uint8_t  id_corona_dynamic_complex;    // [ID 79] コロナ環状陥没帯・マントルリング群
    uint8_t  id_tessera_shear_highlands;   // [ID 80] 破砕テセラ剪断高地・大陸ブロック
    uint8_t  id_pancake_lava_dome_fields;  // [ID 81] 粘性溶岩パンケーキドーム群
    uint8_t  id_nova_radial_fracture_complex;// [ID 82] 溶岩カナリ蛇行溝・放射状ノバ断裂網
    uint8_t  id_fluidized_impact_ejecta_flows;// [ID 83] 構造リフト大峡谷・硫酸熱変成トラフ
    uint8_t  id_metallic_frost_peak;       // [ID 84] 重金属硫化物蒸着峰・マクスウェル光沢山脈
};

// -----------------------------------------------------------------------------
// 天体クラス 12: 炭素過剰・還元鉱物圏（炭素惑星型 / Carbon Planet）データシート [ID 85〜91: 7相]
// 基準半径比 (planet_scale): 0.500 〜 1.500
// (12_FB_炭素過剰・還元鉱物惑星.md 準拠)
// -----------------------------------------------------------------------------
struct CarbonRuleSheetST {
    // 4バイト境界 (合計 20 Bytes: 4B * 5)
    int32_t  tar_shoreline_max_dist_m;     // 固化アスファルト沿岸最大沖合距離 (m)
    int32_t  tar_lake_basin_radius_m;      // 内陸タール湖盆地許容半径 (200,000m)
    int32_t  river_half_width_m;           // 炭化水素樹状河川網半幅 (m)
    int32_t  tic_outcrop_radius_m;         // 炭化チタン黄金結晶露頭ベント半径 (m)
    int32_t  diamond_rim_outer_radius_m;   // 多結晶ダイヤモンド衝突変成外輪半径 (m)

    // 2バイト境界 (合計 20 Bytes: 2B * 10)
    int16_t  sea_level_elevation_m;        // ピッチタール海基準面標高 (0m)
    int16_t  tar_shoreline_min_elev_m;     // タールサンド沿岸下限水深 (-50m)
    int16_t  tar_lake_max_elev_m;          // 内陸粘性ピッチタール湖上限標高 (-200m)
    int16_t  tic_outcrop_min_elev_m;       // 炭化チタン黄金結晶露頭最低標高 (+900m)
    int16_t  diamond_bedrock_min_elev_m;   // 多結晶ダイヤモンド露出基盤最低標高 (+500m)
    int16_t  black_erg_max_elev_m;         // 炭素質コンドライト黒色砂丘列上限標高 (+800m)
    int16_t  sic_crag_high_elev_m;         // 炭化ケイ素鋭峰本峰最低標高 (+2500m)
    int16_t  sic_crag_mid_elev_m;          // 炭化ケイ素鋭峰中高山最低標高 (+1500m)
    uint16_t sic_crag_slope_thresh_pm;     // 炭化ケイ素鋭峰最低急勾配 (280‰〜350‰)
    uint16_t tar_lake_max_slope_pm;        // タール湖底平坦度上限勾配 (45‰)

    // 1バイト境界 (合計 12 Bytes: 1B * 12)
    uint8_t  river_flow_min;               // 炭化水素河川最低集水流量 (24)
    uint8_t  black_erg_moisture_max;       // ブラックエルグ形成上限湿度 (65)
    uint8_t  tar_lake_temp_min;            // タール流動化下限温度
    uint8_t  tar_lake_temp_max;            // タール熱分解上限温度
    uint8_t  id_graphite_sheet_plains;     // [ID 85] 結晶グラファイト層状平原
    uint8_t  id_silicon_carbide_crag;      // [ID 86] 炭化ケイ素巨晶鋭峰・モアッサナイト山脈
    uint8_t  id_polycrystalline_diamond_bedrock;// [ID 87] 多結晶ダイヤモンド露出基盤・カーボナードクラスト
    uint8_t  id_viscous_pitch_tar_sea;     // [ID 88] 粘性ピッチタール海・天然アスファルト湖底
    uint8_t  id_hydrocarbon_fluvial_network;// [ID 89] 炭化水素樹状河川網・タール削開水系
    uint8_t  id_titanium_carbide_outcrops; // [ID 90] 炭化チタン黄金結晶露頭・カーバイド山塊
    uint8_t  id_carbonaceous_black_erg;    // [ID 91] 炭素質コンドライト黒色砂丘列・ブラックエルグ
    uint8_t  id_asphalt_paved_shoreline;   // [互換エイリアス: ID 88]
};

// -----------------------------------------------------------------------------
// 天体クラス 13: 巨大ガス惑星圏（木星型 / Jovian）データシート [ID 94〜101: 8相]
// 基準半径比 (planet_scale): 8.000 〜 14.000
// -----------------------------------------------------------------------------
struct JovianRuleSheetST {
    // 4バイト境界 (合計 12 Bytes: 4B * 3)
    int32_t  storm_vortex_radius_m;        // 巨大反低気圧性暴風渦(大赤斑)半径 (12,000,000m)
    int32_t  lightning_chimney_radius_m;   // 深部水蒸気対流・落雷煙突半径 (150,000m)
    int32_t  jet_shear_half_width_m;       // 超音速赤道ジェットシアー半幅 (m)

    // 2バイト境界 (合計 18 Bytes: 2B * 9)
    int16_t  lightning_min_elev_m;         // 超巨大落雷煙突最低雲頂標高 (+1000m〜+5000m)
    int16_t  storm_min_elev_m;             // 大赤斑最低雲頂標高 (+300m〜+3000m)
    int16_t  belt_cloud_max_elev_m;        // 褐色ベルト上限雲頂標高 (-400m)
    int16_t  barge_max_elev_m;             // 低気圧性暗色バージ上限標高 (-800m)
    int16_t  hot_spot_max_elev_m;          // 5ミクロン熱放射窓上限標高 (-2000m)
    int16_t  zone_flat_tolerance_m;        // 白雲ゾーン平坦化許容差 (±150m)
    int16_t  sea_level_elevation_m;        // 基準面標高 (0m)
    uint16_t barge_min_slope_pm;           // 暗色バージ乱流シアー最低勾配 (‰)
    uint16_t jet_shear_min_slope_pm;       // 超音速ジェットシアー波状雲最低勾配 (‰)

    // 1バイト境界 (合計 12 Bytes: 1B * 12)
    uint8_t  polar_cyclone_temp_max;       // 極域幾何学多重サイクロン群上限温度 (緯度80度以上)
    uint8_t  lightning_moisture_min;       // 落雷煙突最低湿度 (180)
    uint8_t  belt_moisture_max;            // 褐色ベルト上限湿度 (90)
    uint8_t  hot_spot_moisture_max;        // 5ミクロン熱放射窓上限湿度 (強下降乾燥窓)
    uint8_t  id_ammonia_cloud_zone;        // [ID 94] アンモニア氷晶白雲ゾーン (Z=0m 基準面)
    uint8_t  id_ammonium_brown_belt;       // [ID 95] 硫化水素アンモニウム褐色ベルト
    uint8_t  id_supersonic_jet_shear;      // [ID 96] 超音速赤道ジェットシアー・波状乱流帯
    uint8_t  id_anticyclonic_megastorm;    // [ID 97] 巨大反低気圧性暴風渦・大赤斑
    uint8_t  id_cyclonic_filament_barge;   // [ID 98] 低気圧性フィラメント乱流・暗色バージ
    uint8_t  id_moist_convective_chimney;  // [ID 99] 深部水蒸気対流・超巨大落雷煙突
    uint8_t  id_infrared_hot_spot;         // [ID 100] 5ミクロン熱放射窓・赤外線ホットスポット
    uint8_t  id_polar_geometric_cyclones;  // [ID 101] 極域幾何学多重サイクロン群
};

// -----------------------------------------------------------------------------
// 天体クラス 14: 超高温木星圏（ウルトラ・ホット・ジュピター型 / UHJ）データシート [ID 102〜109: 8相]
// 基準半径比 (planet_scale): 10.000 〜 18.000
// -----------------------------------------------------------------------------
struct UltraHotJovianRuleSheetST {
    // 4バイト境界 (合計 8 Bytes: 4B * 2)
    int32_t  jet_half_width_m;                    // 気化金属赤道超回転ジェット半幅 (2,000,000m)
    int32_t  iron_rain_jet_width_m;               // 液体鉄降雨拡散許容半幅 (4,500,000m)

    // 2バイト境界 (合計 20 Bytes: 2B * 10)
    uint16_t substellar_peak_radius_mrad;         // 亜恒星点白熱スーパーホットスポット半径 (500mrad)
    uint16_t inversion_substellar_radius_mrad;    // 酸化チタン成層圏温度逆転層昼側半径 (1200mrad)
    uint16_t iron_rain_substellar_min_mrad;       // 夕方液体鉄降雨開始直下点角距離 (1300mrad)
    uint16_t terminator_max_mrad;                 // 明暗境界帯上限角距離 (1800mrad)
    uint16_t nightside_cloud_min_mrad;            // 夜側ケイ酸塩厚雲デッキ開始角距離 (1600mrad)
    int16_t  roche_escape_min_elev_m;             // ロッシュローブ大気散逸回廊最低比高 (+3000m〜+8000m)
    int16_t  inversion_min_elev_m;                // 酸化チタン温度逆転層最低比高 (+600m〜+3000m)
    int16_t  morning_chasm_max_elev_m;            // 朝方境界雲蒸発クリアリング上限標高 (-2000m)
    int16_t  deck_flat_tolerance_m;               // 白熱雲海平坦化許容差 (±150m)
    int16_t  sea_level_elevation_m;               // 基準面標高 (0m)

    // 1バイト境界 (合計 13 Bytes: 1B * 13)
    uint8_t  substellar_peak_temp_min;            // 亜恒星点スーパーホットスポット下限温度
    uint8_t  inversion_temp_min;                  // 酸化チタン反転層下限温度 (220)
    uint8_t  iron_rain_condensation_temp;         // 鉄凝結・相転移境界温度 (180)
    uint8_t  iron_rain_temp_min;                  // 液体鉄降雨下限凝縮温度 (80)
    uint8_t  nightside_cloud_temp_max;            // 夜側ケイ酸塩厚雲凝結上限温度
    uint8_t  id_atomic_hydrogen_deck;             // [ID 102] 熱解離原子状水素白熱雲海 (Z=0m 基準面)
    uint8_t  id_tio_inversion_veil;               // [ID 103] 酸化チタン・成層圏温度逆転層
    uint8_t  id_substellar_thermal_peak;          // [ID 104] 亜恒星点白熱スーパーホットスポット
    uint8_t  id_vaporized_metal_jet;              // [ID 105] 気化金属赤道超回転ジェット
    uint8_t  id_liquid_iron_rain_front;           // [ID 106] 液体鉄・コランダム凝結降雨フロント
    uint8_t  id_nightside_silicate_deck;          // [ID 107] 夜側ケイ酸塩・宝石反射厚雲デッキ
    uint8_t  id_morning_evaporation_chasm;        // [ID 108] 朝方境界再加熱・雲蒸発クリアリング
    uint8_t  id_roche_lobe_escape_corridor;       // [ID 109] ロッシュローブ大気散逸・プラズマ流出回廊
};

// -----------------------------------------------------------------------------
// 天体クラス 15: 巨大氷惑星圏（海王星・天王星型 / Uranian）データシート [ID 110〜117: 8相]
// 基準半径比 (planet_scale): 3.000 〜 5.500
// -----------------------------------------------------------------------------
struct UranianRuleSheetST {
    // 4バイト境界 (合計 8 Bytes: 4B * 2)
    int32_t  dark_spot_vortex_radius_m;           // 大暗斑暴風循環陥没渦半径 (4,000,000m)
    int32_t  equatorial_jet_half_width_m;         // 超音速逆行赤道ジェット気流帯半幅 (1,800,000m)

    // 2バイト境界 (合計 18 Bytes: 2B * 9)
    int16_t  cirrus_min_elev_m;                   // 高層メタン氷晶巻雲・スクーター白雲列最低比高 (+1500m〜+3000m)
    int16_t  h2s_cloud_max_elev_m;                // 硫化水素凝縮厚雲平原上限標高 (-350m〜-400m)
    int16_t  dark_spot_max_elev_m;                // 大暗斑陥没渦上限標高 (-600m〜-1000m)
    int16_t  diamond_rain_max_elev_m;             // ダイヤモンド結晶降雨遷移層上限深度 (-2000m〜-3000m)
    int16_t  supercritical_ocean_max_elev_m;      // 深部超臨界水・アンモニア流体底上限深度 (-3500m〜-6000m)
    int16_t  haze_flat_tolerance_m;               // メタン煙霧平坦化許容差 (±150m)
    int16_t  sea_level_elevation_m;               // 基準面標高 (0m)
    uint16_t equatorial_jet_min_slope_pm;         // 逆行赤道ジェット気流溝最低勾配 (200‰)
    uint16_t h2s_cloud_max_slope_pm;              // 硫化水素厚雲平原平坦度上限勾配 (60‰)

    // 1バイト境界 (合計 10 Bytes: 1B * 10)
    uint8_t  polar_collar_temp_max;               // 極域環状カラー・温和極渦上限温度 (緯度70度以上)
    uint8_t  h2s_cloud_temp_max;                  // 硫化水素凝縮雲上限温度 (55)
    uint8_t  id_photochemical_methane_haze;       // [ID 110] メタン光化学煙霧ベール (Z=0m 基準面)
    uint8_t  id_methane_cirrus_spires;            // [ID 111] 高層メタン氷晶巻雲・スクーター白雲列
    uint8_t  id_hydrogen_sulfide_cloud;           // [ID 112] 硫化水素凝縮厚雲平原
    uint8_t  id_great_dark_spot;                  // [ID 113] 大暗斑暴風循環陥没渦
    uint8_t  id_retrograde_equatorial_jet;        // [ID 114] 超音速逆行赤道ジェット気流帯
    uint8_t  id_polar_collar_vortex;              // [ID 115] 極域環状カラー・温和極渦複合体
    uint8_t  id_diamond_rain_transition;          // [ID 116] ダイヤモンド結晶降雨・熱分解遷移層
    uint8_t  id_supercritical_water_ocean;        // [ID 117] 深部超臨界水・アンモニアイオン性流体底
};

// -----------------------------------------------------------------------------
// 天体クラス 16: 大気散逸・蒸発コア圏（クトニア型 / Chthonian）データシート [ID 118〜125: 8相]
// 基準半径比 (planet_scale): 1.200 〜 3.500
// -----------------------------------------------------------------------------
struct ChthonianRuleSheetST {
    // 4バイト境界 (合計 8 Bytes: 4B * 2)
    int32_t  escape_corridor_half_width_m;        // 彗星状プラズマ流出回廊半幅 (1,500,000m)
    int32_t  hot_ice_ridge_width_m;               // 減圧相転移・熱氷巨晶尾根半幅 (20,000m)

    // 2バイト境界 (合計 32 Bytes: 2B * 16)
    int16_t  antistellar_nozzle_min_elev_m;       // 反恒星側超臨界噴出ノズル最低比高 (+1500m〜+3000m)
    int16_t  core_min_elev_m;                     // 恒星風衝撃波露出金属核最低比高 (+800m〜+2000m)
    int16_t  hot_ice_min_elev_m;                  // 減圧相転移熱氷尾根最低比高 (+400m〜+800m)
    int16_t  nightside_crust_min_elev_m;          // 夜側シャドウ凝結重金属クラスト最低標高 (+500m)
    int16_t  sputtered_plain_max_elev_m;          // 原子スパッタリング研磨平野上限標高 (+600m)
    int16_t  escape_corridor_max_elev_m;          // 彗星状プラズマ流出回廊上限標高 (-300m〜-1000m)
    int16_t  magma_sea_max_elev_m;                // 急激減圧融解マグマ海・沸騰スラグ低地上限標高 (-500m)
    int16_t  interface_flat_tolerance_m;          // 超臨界界面平坦化許容差 (±150m)
    int16_t  sea_level_elevation_m;               // 基準面標高 (0m)
    uint16_t bow_shock_substellar_radius_mrad;    // 昼側バウショック直下点許容半径 (650mrad)
    uint16_t sputtered_plain_max_mrad;            // 昼側スパッタリング研磨平野最大角距離 (1570mrad)
    uint16_t escape_substellar_min_mrad;          // 大気散逸流出開始直下点角距離 (1200mrad)
    uint16_t nightside_crust_min_mrad;            // 夜側シャドウ凝結クラスト開始角距離 (1800mrad)
    uint16_t antistellar_nozzle_min_mrad;         // 反恒星側超臨界噴出ノズル開始角距離 (2800mrad)
    uint16_t hot_ice_min_slope_pm;                // 熱氷尾根最低急勾配 (250‰)
    uint16_t sputtered_plain_max_slope_pm;        // 研磨平野平滑度上限勾配 (20‰)

    // 1バイト境界 (合計 8 Bytes: 1B * 8)
    uint8_t  id_supercritical_interface;          // [ID 118] 超臨界流体剥き出し界面 (Z=0m 基準面)
    uint8_t  id_bow_shock_exposed_core;           // [ID 119] 恒星風衝撃波直撃・露出金属岩石核
    uint8_t  id_hot_ice_ridge_complex;            // [ID 120] 減圧相転移・超高圧熱氷巨晶尾根
    uint8_t  id_hydrodynamic_escape_corridor;     // [ID 121] 流体力学的散逸・彗星状プラズマ流出回廊
    uint8_t  id_decompression_magma_sea;          // [ID 122] 急激減圧融解マグマ海・沸騰スラグ低地
    uint8_t  id_sputtered_amorphous_plains;       // [ID 123] 恒星プラズマ・原子スパッタリング研磨平野
    uint8_t  id_antistellar_escape_nozzle;        // [ID 124] 反恒星側超臨界噴出ノズル・散逸チョークポイント
    uint8_t  id_nightside_refractory_crust;       // [ID 125] 夜側シャドウ凝結・高融点重金属クラスト
};

// -----------------------------------------------------------------------------
// L17 共通特異相：パルサー風照射・超強磁場アーク放電峡谷 データシート [ID 126]
// 全体仕様書 4項-2-1: 放射線被曝はBit 7(0x80)修飾とし、プラズマ放電侵食地形のみ独立枠とする
// -----------------------------------------------------------------------------
struct ExoticRuleSheetST {
    // 4バイト境界 (合計 4 Bytes: 4B * 1)
    int32_t  discharge_arc_half_width_m; // アーク放電チャネル影響半幅 (m)

    // 2バイト境界 (合計 4 Bytes: 2B * 2)
    int16_t  discharge_canyon_max_elev_m;// 放電侵食谷上限標高 (m, 抉られた放電溝)
    uint16_t discharge_min_slope_pm;     // 放電崖最低急勾配 (‰, 誘電破壊急崖)

    // 1バイト境界 (合計 3 Bytes: 1B * 3)
    uint8_t  discharge_active_enabled;   // 特異相有効化フラグ (0=通常星系天体, 1=パルサー/強磁場星系)
    uint8_t  discharge_min_flux;         // 放電発生最低フラックス強度 (0〜255)
    uint8_t  id_arc_discharge_canyon;    // [ID 126] パルサー風照射・超強磁場アーク放電峡谷
};

// =============================================================================
// 3. 天体ルールシート共用体 (スタック排他確保 / 全16天体クラス対応)
// =============================================================================
union CelestialRuleSheetUnionST {
    TerranRuleSheetST          terran;
    HyceanRuleSheetST          hycean;
    EuropaRuleSheetST          europa;
    TitanRuleSheetST           titan;
    PlutoRuleSheetST           pluto;
    RogueRuleSheetST           rogue;
    MartianRuleSheetST         martian;
    MercurianRuleSheetST       mercurian;
    SuperMercurianRuleSheetST  super_mercurian;
    VenusianRuleSheetST        venusian;
    LavaRuleSheetST            lava;
    CarbonRuleSheetST          carbon;
    JovianRuleSheetST          jovian;
    UltraHotJovianRuleSheetST  ultra_hot_jovian;
    UranianRuleSheetST         uranian;
    ChthonianRuleSheetST       chthonian;
};

#endif // CELESTIAL_BIOME_ST_HPP
