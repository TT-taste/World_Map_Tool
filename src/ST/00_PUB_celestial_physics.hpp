// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef PUB_CELESTIAL_PHYSICS_00_HPP
#define PUB_CELESTIAL_PHYSICS_00_HPP

#include <cstdint>

// =============================================================================
// 0. 診断コード (A_system 純粋物理シミュレーション層用)
// =============================================================================
enum class CelestialSimDiagCode : uint8_t {
    OK                  = 0,
    ERR_NULL_FIELD_PTR  = 1,
    ERR_INVALID_GRID    = 2,
    ERR_INVALID_TYPE    = 3,
    ERR_SIM_STEP_FAILED = 4
};

// =============================================================================
// 1. 純粋物理シミュレーション入力パラメータ構造体 (52 Bytes / 降順自然アライメント)
//    ※ 3D構築・タイムアウト・I/O関連フィールドは一切含まない
// =============================================================================
struct CelestialSimConfigST {
    // 4バイト境界 (合計 44 Bytes: 4B * 11)
    uint32_t seed32;                          // 決定論的乱数シード値
    float    planet_scale;                    // 天体半径比 (地球=1.000f, N=round(planet_scale*360))
    float    axial_tilt_deg;                  // 自転軸傾斜角 (deg: 地球=23.44f)
    float    stellar_insolation_w_m2;         // 主星放射照度 (W/m^2: 地球=1361.0f)
    float    rotation_period_hr;              // 自転周期 (時間: 地球=24.0f)
    float    orbit_eccentricity;              // 公転離心率 (0.0f .. 0.99f)
    float    tidal_heating_w_m2;              // 内部潮汐加熱フラックス (W/m^2)
    float    base_surface_pressure_bar;       // 基準表層気圧 (bar: 地球=1.01325f)
    float    greenhouse_forcing_k;            // 温室効果寄与温度 (K: 地球=33.0f)
    float    tectonic_vigor;                  // 地殻運動・造山活動強度係数 (1.0f=標準)
    float    initial_sea_level_m;             // 基準液面・海面基準標高 (m: 0.0f)

    // 2バイト境界 (合計 4 Bytes: 2B * 2)
    uint16_t map_width;                       // グリッド横幅 W
    uint16_t map_height;                      // グリッド縦幅 H

    // 1バイト境界 (合計 4 Bytes: 1B * 4 -> 合計 52 Bytes)
    uint8_t  celestial_type;                  // 天体クラスID (1..16)
    uint8_t  flag_enable_exotic_singularity;  // 共通特異相有効化フラグ (0:通常, 1:パルサー/強磁場)
    uint8_t  diag_code;                       // 診断結果 (CelestialSimDiagCode)
    uint8_t  reserved_u8;                     // アライメント調整予約領域 (0固定)
};
static_assert(sizeof(CelestialSimConfigST) == 52, "CelestialSimConfigST must be strictly 52 bytes");

// =============================================================================
// 2. 地質時代・進化段階制御計画構造体 (L00_P01/L00_P02 歴史フィルタ用)
// =============================================================================
struct HistoryEpochPlanST {
    // 2バイト境界 (6 Bytes: 2B * 3)
    uint16_t intensity_permille;              // イベント強度 (0..1000 permille)
    int16_t  param_offset_a;                  // 介入オフセットA
    int16_t  param_offset_b;                  // 介入オフセットB

    // 1バイト境界 (2 Bytes -> 合計 8 Bytes)
    uint8_t  epoch_event_type;                // [0:None, 1:LHB巨大衝突, 2:全球凍結, 3:LIP洪水玄武岩, 4:大気散逸, 5:TPW, 6:軌道共鳴潮汐]
    uint8_t  target_act_phase;                // 介入対象幕 (1..3)
};
static_assert(sizeof(HistoryEpochPlanST) == 8, "HistoryEpochPlanST must be strictly 8 bytes");

struct CelestialHistoryPlanST {
    // 複合配列 (24 Bytes: 3 * 8B)
    HistoryEpochPlanST epochs[3];             // 時代順イベントスロット (Ancient -> Middle -> Recent)

    // 4バイト境界 (8 Bytes)
    float    total_energy_budget;             // 惑星総熱量・活動度バイアス
    uint32_t effective_seed32;                // 時代導出済み有効シード

    // 2バイト境界 (2 Bytes)
    uint16_t reserved_pad;                    // アライメント調整 (0固定)

    // 1バイト境界 (2 Bytes -> 合計 36 Bytes)
    uint8_t  is_pristine_boring;              // 1: 歴史イベントなし (90%通常惑星), 0: 歴史介入あり
    uint8_t  active_epoch_count;              // 有効フェーズ数 (0..3)
};
static_assert(sizeof(CelestialHistoryPlanST) == 36, "CelestialHistoryPlanST must be strictly 36 bytes");

// =============================================================================
// 3. 非所有 SoA 物理場ビュー構造体 (A_system ⇔ main ⇔ B_system)
//    ※ std::vector や動的確保を排し、呼び出し元が確保した連続バッファのみを参照
// =============================================================================
struct CelestialPhysicalFieldViewST {
    // ポインタ領域 (29 pointers: 座標6 + 連続物理7 + 地形整数5 + 強度ID6 + DAG作業用5)
    float*    nx;                             // 単位球面X座標 (-1..1)
    float*    ny;                             // 単位球面Y座標 (-1..1, 北極=+1)
    float*    nz;                             // 単位球面Z座標 (-1..1)
    int16_t*  lat_mrad;                       // 緯度 (-1571..+1571 mrad, row=0:北極+)
    int16_t*  lon_mrad;                       // 経度 (-3142..+3142 mrad)
    uint16_t* substellar_mrad;                // 恒星直下点大円角距離 (0..3142 mrad)

    float*    temp_k;                         // 物理温度場 (K)
    float*    humidity;                       // 物理湿度・揮発分飽和度 [0..1]
    float*    flow_accum;                     // 水理DAG累積集水流量 (m^3/s相当正規化量)
    float*    bedrock_m;                      // 基盤岩層厚・露頭深度 (m)
    float*    sediment_m;                     // 堆積層厚 (m)
    float*    thermal_flux;                   // 地熱・内部熱流束
    float*    radiation_dose;                 // 星周放射線被曝線量

    int16_t*  elevation_m;                    // 確定生標高 (m: 海底負標高を含む)
    uint16_t* slope_permille;                 // 局所最急勾配 (‰)
    uint16_t* tidal_stress_kpa;               // 潮汐引張・剪断応力 (kPa)
    int32_t*  aux_metric_m;                   // 補助距離/盆地半径メトリクス (m)
    int32_t*  coastal_dist_m;                 // 海岸・境界距離 (m)

    uint8_t*  biome_id;                       // 確定バイオームID (Bits 0..6: ID, Bit 7: 0x80)
    uint8_t*  temperature_u8;                 // 温度正規化値 (0..255)
    uint8_t*  moisture_u8;                    // 湿度・揮発物質量正規化値 (0..255)
    uint8_t*  volcanic_u8;                    // 火山・溶岩・プルーム活性強度 [0..255]
    uint8_t*  sublimation_u8;                 // 昇華・霜氷・凝結強度 [0..255]
    uint8_t*  radiation_u8;                   // 放射線帯・オーロラ放電強度 [0..255]

    // 非所有ワークバッファ (A_system のゼロヒープ制約保証)
    int32_t*  downslope_index;                // 最急降下流出先インデックス (-1=終端, total_cells)
    uint8_t*  downslope_dir;                  // 最急降下球面論理近傍方向 (0..7, 255=なし, total_cells)
    uint32_t* scratch_order_u32;              // トポロジカル走査FIFOキュー作業領域 (total_cells)
    uint32_t* scratch_aux_u32;                // DAG入次数・補助作業領域 (total_cells)
    int16_t*  scratch_elev_i16;               // Planchon-Darboux ピット埋め作業標高 (total_cells)
    float*    scratch_f32_0;                  // 汎用float作業領域0 (L11〜L16 ゼロヒープ化用, total_cells)
    float*    scratch_f32_1;                  // 汎用float作業領域1 (L11〜L16 ゼロヒープ化用, total_cells)
    float*    scratch_f32_2;                  // 汎用float作業領域2 (L11〜L16 ゼロヒープ化用, total_cells)
    float*    scratch_f32_3;                  // 汎用float作業領域3 (L11〜L16 ゼロヒープ化用, total_cells)
    uint8_t*  scratch_u8_0;                   // 汎用uint8作業領域0 (L11〜L16 ゼロヒープ化用, total_cells)
    uint8_t*  scratch_u8_1;                   // 汎用uint8作業領域1 (L11〜L16 ゼロヒープ化用, total_cells)
    uint8_t*  scratch_u8_2;                   // 汎用uint8作業領域2 (L11〜L16 ゼロヒープ化用, total_cells)
    uint8_t*  scratch_u8_3;                   // 汎用uint8作業領域3 (L11〜L16 ゼロヒープ化用, total_cells)

    // 8バイトスカラー境界 (8 Bytes)
    uint64_t  seed;                           // 拡張64bit乱数シード

    // 4バイトスカラー境界 (16 Bytes: 4B * 4)
    uint32_t  total_cells;                    // 総セル数 (width * height)
    float     planet_scale;                   // 惑星半径比
    float     hydrology_flow_threshold;       // 本流河川抽出閾値 (A_system算出 / B_system参照)
    float     slope_reference_run_m;          // 実格子整合勾配基準水平距離 (m)

    // 2バイトスカラー境界 (8 Bytes: 2B * 4 -> スカラー合計 32 Bytes)
    int16_t   hydrology_base_level_m;         // 水理基準面標高 (海面=0m 等)
    uint16_t  width;                          // グリッド幅 W
    uint16_t  height;                         // グリッド高さ H
    uint16_t  reserved_u16;                   // アライメント調整 (0固定)
};
static_assert(sizeof(CelestialPhysicalFieldViewST) == 37 * sizeof(void*) + 32,
              "CelestialPhysicalFieldViewST must maintain natural alignment");

#endif // PUB_CELESTIAL_PHYSICS_00_HPP
