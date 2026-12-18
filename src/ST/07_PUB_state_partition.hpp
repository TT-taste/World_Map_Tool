// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef PUB_STATE_PARTITION_07_HPP
#define PUB_STATE_PARTITION_07_HPP

#include <cstdint>

// -----------------------------------------------------------------------------
// 【目的】
// F_system が出力する自然境界エッジバイナリ (planet_border_edges.bin) および
// B_system が出力するバイオームバイナリ (planet_biome_master.bin) を読み取り専用入力として
// 参照し、段階的ステップアップ細分化＋バイパス方式 (Stage 0 -> Stage 1 -> Stage 2 -> Stage 3)
// により G_system の出力バイナリ 2 種 (planet_sector_states.bin / planet_state_graph.bin)
// および色分けステートマップ PNG (planet_state_map.png) を生成する共有契約構造体。
//
// 【責務】
// 1. ステート隣接エッジ種別・領域フラグ・診断コードを定義する。
// 2. 降順自然アライメント (8B -> 4B -> 2B -> 1B / パディング 0B) を厳守し、
//    static_assert でバイナリ構造体レイアウトの不変性を保証する。
// -----------------------------------------------------------------------------

inline constexpr uint32_t SECTOR_STATES_MAGIC_U32    = 0x31545353U; // "SST1"
inline constexpr uint32_t STATE_GRAPH_MAGIC_U32      = 0x31545347U; // "GST1"
inline constexpr uint32_t STATE_BINARY_VERSION_U32   = 2U;
inline constexpr uint32_t STATE_GRAPH_VERSION_U32    = STATE_BINARY_VERSION_U32;
inline constexpr uint16_t STATE_SECTORS_PER_CELL_U16 = 6U;
inline constexpr uint16_t INVALID_STATE_ID_U16       = 0xFFFFU;

inline constexpr uint8_t STATE_HEADER_FLAG_AUDIT_PASSED = 0x01U;
inline constexpr uint8_t STATE_HEADER_FLAG_HAS_OCEAN    = 0x02U;
inline constexpr uint8_t STATE_HEADER_FLAG_GAS_GIANT    = 0x04U;

inline constexpr uint8_t STATE_DOMAIN_OCEAN             = 0x01U;
inline constexpr uint8_t STATE_DOMAIN_COASTAL_SEA       = 0x02U;
inline constexpr uint8_t STATE_DOMAIN_ISLAND            = 0x04U;
inline constexpr uint8_t STATE_DOMAIN_ARCHIPELAGO       = 0x08U;
inline constexpr uint8_t STATE_DOMAIN_HAS_COASTAL_ISLET = 0x10U;

inline constexpr uint8_t STATE_EDGE_FLAG_LAND_PASSABLE = 0x01U;
inline constexpr uint8_t STATE_EDGE_FLAG_NEEDS_BRIDGE  = 0x02U;
inline constexpr uint8_t STATE_EDGE_FLAG_CLIFF_BLOCKED = 0x04U;
inline constexpr uint8_t STATE_EDGE_FLAG_NAVAL         = 0x08U;

enum class StatePrimaryEdgeType : uint8_t {
    OPEN_LAND          = 0, // 平地・バイオーム・放射線越境可
    LAND_SEA_COAST     = 1, // 海陸沿岸接点
    SEA_TO_SEA         = 2, // 海域間航路接続
    BRIDGE_MAJOR_RIVER = 4, // 大河境界 (要架橋)
    BRIDGE_DEEP_VALLEY = 5, // 深谷境界 (要架橋)
    BLOCKED_ESCARPMENT = 6, // 片落ち断崖 (遮断)
    MOUNTAIN_RIDGE     = 7, // 分水嶺尾根 (山地国境)
    BOTTLENECK_CHOKE   = 8  // 狭隘くびれ (要衝峠)
};

enum StatePipelineDiagCode : uint8_t {
    PASS_STATE_SUCCESS             = 0,  // 全工程正常完了
    FAIL_STATE_NULL_PTR            = 1,  // 必須ポインタ・パス不正
    FAIL_STATE_INVALID_DIMENSIONS  = 2,  // グリッド寸法・パラメータ不正
    FAIL_STATE_INPUT_MISSING       = 3,  // 入力バイナリ不在・サイズ不整合
    FAIL_STATE_AUDIT_MIX_ERROR     = 4,  // 海陸混在監査エラー
    FAIL_STATE_AUDIT_DISCONNECTED  = 5,  // 非連結ステート監査エラー
    FAIL_STATE_AUDIT_FLAT_SPLIT    = 6,  // 平地誤分割セル監査エラー
    FAIL_STATE_AUDIT_ZERO_INTACT   = 7,  // 完全六角形 0 セル陸ステート監査エラー
    FAIL_STATE_DIR_CREATE_ERROR    = 8,  // 出力ディレクトリ作成失敗
    FAIL_STATE_FILE_WRITE_ERROR    = 9,  // 出力バイナリ書き出し失敗
    FAIL_STATE_READONLY_LOCK_ERROR = 10, // 読み取り専用ロック付与失敗
    FAIL_STATE_MAP_RENDER_ERROR    = 11, // ステートマップ PNG 生成・出力失敗
    FAIL_STATE_OVERLAY_EXPORT_ERROR= 12, // 3Dオーバーレイ WebP 生成・出力失敗
    FAIL_STATE_ROUNDTRIP_MISMATCH  = 13  // 出力バイナリ往復(Read-Back)検証失敗
};

inline constexpr uint32_t compute_planet_id_st07(
    uint8_t celestial_type,
    uint32_t planet_seed,
    uint8_t exotic_flag
) noexcept {
    uint32_t h = 0x811C9DC5U;
    auto mix_u8 = [&](uint8_t v) noexcept {
        h ^= static_cast<uint32_t>(v);
        h *= 0x01000193U;
    };
    mix_u8(celestial_type);
    mix_u8(exotic_flag);
    mix_u8(static_cast<uint8_t>(planet_seed & 0xFFU));
    mix_u8(static_cast<uint8_t>((planet_seed >> 8U) & 0xFFU));
    mix_u8(static_cast<uint8_t>((planet_seed >> 16U) & 0xFFU));
    mix_u8(static_cast<uint8_t>((planet_seed >> 24U) & 0xFFU));
    h ^= (h >> 16U);
    h *= 0x85EBCA6BU;
    h ^= (h >> 13U);
    h *= 0xC2B2AE35U;
    h ^= (h >> 16U);
    return (h != 0U) ? h : 1U;
}

inline void format_planet_id_hex_st07(
    uint32_t planet_id,
    char out_buf[9]
) noexcept {
    static constexpr char kHex[] = "0123456789ABCDEF";
    for (int i = 0; i < 8; ++i) {
        const unsigned shift = static_cast<unsigned>((7 - i) * 4);
        out_buf[i] = kHex[(planet_id >> shift) & 0xFU];
    }
    out_buf[8] = '\0';
}

inline constexpr void set_state_biome_mask_bit_st07(
    uint64_t& mask_lo,
    uint64_t& mask_hi,
    uint8_t raw_biome_id
) noexcept {
    const uint8_t b = raw_biome_id & 0x7FU;
    if (b < 64U) {
        mask_lo |= (uint64_t{1} << static_cast<unsigned>(b));
    } else {
        mask_hi |= (uint64_t{1} << static_cast<unsigned>(b - 64U));
    }
}

inline constexpr bool test_state_biome_mask_bit_st07(
    uint64_t mask_lo,
    uint64_t mask_hi,
    uint8_t raw_biome_id
) noexcept {
    const uint8_t b = raw_biome_id & 0x7FU;
    if (b < 64U) {
        return ((mask_lo >> static_cast<unsigned>(b)) & uint64_t{1}) != 0ULL;
    }
    return ((mask_hi >> static_cast<unsigned>(b - 64U)) & uint64_t{1}) != 0ULL;
}

// planet_<planet_id>_sector_states.bin ヘッダ (32 Bytes / 4B -> 2B -> 1B 降順自然アライメント)
struct SectorStatesHeaderST {
    // 4バイト境界 (合計 16 Bytes: 4B * 4)
    uint32_t magic;            // "SST1" (0x31545353)
    uint32_t version;          // フォーマットバージョン (2)
    uint32_t planet_id;        // 一意惑星ID (compute_planet_id_st07)
    uint32_t planet_seed;      // 惑星生成シード

    // 2バイト境界 (合計 12 Bytes: 2B * 6)
    uint16_t celestial_type;   // 天体クラス ID (1..16)
    uint16_t grid_width;       // 論理グリッド幅 W
    uint16_t grid_height;      // 論理グリッド高 H
    uint16_t sectors_per_cell; // 1セルあたりセクタ数 (6)
    uint16_t state_count;      // 確定ステート総数 M
    uint16_t edge_count;       // 予約 (0)

    // 1バイト境界 (合計 4 Bytes: 1B * 4)
    uint8_t  exotic_flag;      // 特異相放射線モード (1/0)
    uint8_t  flags;            // bit0=AUDIT_PASSED, bit1=HAS_OCEAN, bit2=GAS_GIANT
    uint8_t  reserved_u8[2];   // 予約 (0)
};
static_assert(sizeof(SectorStatesHeaderST) == 32, "SectorStatesHeaderST must be strictly 32 bytes");

// planet_<planet_id>_state_graph.bin ヘッダ (32 Bytes / 4B -> 2B -> 1B 降順自然アライメント)
struct StateGraphHeaderST {
    // 4バイト境界 (合計 16 Bytes: 4B * 4)
    uint32_t magic;            // "GST1" (0x31545347)
    uint32_t version;          // フォーマットバージョン (2)
    uint32_t planet_id;        // 一意惑星ID (compute_planet_id_st07)
    uint32_t planet_seed;      // 惑星生成シード

    // 2バイト境界 (合計 12 Bytes: 2B * 6)
    uint16_t celestial_type;   // 天体クラス ID (1..16)
    uint16_t grid_width;       // 論理グリッド幅 W
    uint16_t grid_height;      // 論理グリッド高 H
    uint16_t sectors_per_cell; // 1セルあたりセクタ数 (6)
    uint16_t state_count;      // 確定ステート総数 M
    uint16_t edge_count;       // 無向隣接エッジ総数 E

    // 1バイト境界 (合計 4 Bytes: 1B * 4)
    uint8_t  exotic_flag;      // 特異相放射線モード (1/0)
    uint8_t  flags;            // bit0=AUDIT_PASSED, bit1=HAS_OCEAN, bit2=GAS_GIANT
    uint8_t  reserved_u8[2];   // 予約 (0)
};
static_assert(sizeof(StateGraphHeaderST) == 32, "StateGraphHeaderST must be strictly 32 bytes");

// ステート属性レコード (32 Bytes / 4B -> 2B -> 1B 降順自然アライメント)
struct StateRecordST {
    // 4バイト境界 (合計 20 Bytes: 4B * 5)
    float    centroid_x;          // 3D 単位球重心 X
    float    centroid_y;          // 3D 単位球重心 Y
    float    centroid_z;          // 3D 単位球重心 Z
    uint32_t area_sectors;        // 総面積 (セクタ数: 1セル=6セクタ)
    uint32_t representative_cell; // 首都・都市配置候補の代表セル u

    // 2バイト境界 (合計 8 Bytes: 2B * 4)
    uint16_t state_id;            // ステート ID (0..M-1)
    uint16_t intact_hex_count;    // 非分割の完全六角形セル数 (都市建設候補数)
    uint16_t split_hex_count;     // 大河/深谷により他ステートと共有する半割りセル数
    uint16_t adj_degree;          // 隣接ステート数 (次数)

    // 1バイト境界 (合計 4 Bytes: 1B * 4)
    uint8_t  dominant_biome;      // 最頻ベースバイオーム ID (0..127)
    uint8_t  domain_flags;        // bit0=OCEAN, bit1=COASTAL_SEA, bit2=ISLAND, bit3=ARCHIPELAGO, bit4=COASTAL_ISLET
    uint8_t  urban_tier_hint;     // 居住適地ヒント (0:過酷/極地, 1:海, 2:標準/岩石, 3:居住適地)
    uint8_t  reserved_u8;         // 予約 (0)
};
static_assert(sizeof(StateRecordST) == 32, "StateRecordST must be strictly 32 bytes");

// ステート間無向隣接グラフエッジ (16 Bytes / 2B -> 1B 降順自然アライメント)
struct StateEdgeST {
    // 2バイト境界 (合計 14 Bytes: 2B * 7)
    uint16_t state_a;            // 側A ステート ID (state_a < state_b)
    uint16_t state_b;            // 側B ステート ID
    uint16_t total_contact_len;  // 共有セクタ辺総数
    uint16_t river_contact_len;  // 4_MAJOR_RIVER 接触数 (要架橋判定)
    uint16_t valley_contact_len; // 5_DEEP_VALLEY 接触数 (要架橋判定)
    uint16_t cliff_ridge_len;    // 6_ESCARPMENT + 7_RIDGE 接触数
    uint16_t bottleneck_len;     // 8_BOTTLENECK 接触数

    // 1バイト境界 (合計 2 Bytes: 1B * 2)
    uint8_t  primary_edge_type;  // StatePrimaryEdgeType
    uint8_t  crossable_flags;    // bit0=陸路, bit1=要架橋, bit2=断崖遮断, bit3=航路
};
static_assert(sizeof(StateEdgeST) == 16, "StateEdgeST must be strictly 16 bytes");

// 段階的ステート分割パイプライン制御構造体 (456 Bytes / 8B -> 4B -> 2B -> 1B 降順自然アライメント)
struct StatePartitionConfigST {
    // 8バイト境界 (合計 80 Bytes: 8B * 10 = ID 0..127 用 128bit ビットマスク5組)
    uint64_t ocean_biome_mask_lo;             // 海域判定マスク (ID 0..63)
    uint64_t ocean_biome_mask_hi;             // 海域判定マスク (ID 64..127)
    uint64_t coastal_rim_mask_lo;             // 沿岸帯バイオームマスク (砂浜/崖海岸/デルタ等)
    uint64_t coastal_rim_mask_hi;             // 沿岸帯バイオームマスク (ID 64..127)
    uint64_t habitable_biome_mask_lo;         // 居住適地バイオームマスク (精密分割対象)
    uint64_t habitable_biome_mask_hi;         // 居住適地バイオームマスク (ID 64..127)
    uint64_t harsh_biome_mask_lo;             // 過酷・大区画バイオームマスク
    uint64_t harsh_biome_mask_hi;             // 過酷・大区画バイオームマスク (ID 64..127)
    uint64_t polar_biome_mask_lo;             // 極地氷床・寒帯マスク
    uint64_t polar_biome_mask_hi;             // 極地氷床・寒帯マスク (ID 64..127)

    // 4バイト境界 (合計 304 Bytes: 4B * 76)
    uint32_t planet_seed;                     // 揺らぎ生成用決定論的シード
    uint32_t planet_id;                       // 一意惑星ID (compute_planet_id_st07)
    uint32_t bypass_target_states;            // 段階分割バイパス目安ステート数 (既定 1000, 0=全完走)
    float    core_ratio_slender_thresh;       // 細長ミミズ帯 内部コア率上限 (例: 0.15f)
    float    slender_land_contact_min;        // 細長ミミズ帯 最低陸地接触比 (半島保護, 例: 0.30f)
    float    noise_amplitude;                 // 平地 bt==0 エッジ揺らぎ振幅 (例: 0.28f)
    float    noise_freq_oct0;                 // 球面ノイズ オクターブ0 周波数 (例: 8.0f)
    float    noise_freq_oct1;                 // 球面ノイズ オクターブ1 周波数 (例: 17.0f)
    float    noise_freq_oct2;                 // 球面ノイズ オクターブ2 周波数 (例: 33.0f)
    float    noise_weight_oct0;               // 球面ノイズ オクターブ0 重み (例: 0.55f)
    float    noise_weight_oct1;               // 球面ノイズ オクターブ1 重み (例: 0.30f)
    float    noise_weight_oct2;               // 球面ノイズ オクターブ2 重み (例: 0.15f)
    float    stage_target_habitable_cells[3]; // Stage 1/2/3 居住適地 基準面積 (セル: {120, 55, 32})
    float    stage_target_harsh_cells[3];     // Stage 1/2/3 過酷・極地・標準 基準面積 ({240, 110, 64})
    float    stage_target_coastal_sea_cells[3];// Stage 1/2/3 領海 基準面積 ({300, 150, 90})
    float    stage_target_open_ocean_cells[3];// Stage 1/2/3 外洋 基準面積 ({1800, 1100, 750})
    float    seed_rel_penalty[9];             // 最遠点シード選出時の境界種別別 比例ペナルティ倍率
    float    assign_rel_penalty[9];           // Voronoi/Lloyd 割当時の境界種別別 比例ペナルティ倍率
    float    gas_giant_biome_penalty;         // 気相巨星(ID13..16) の 2_BIOME 越境緩和ペナルティ (例: 0.15f)
    float    snap_affinity_weights[9];        // 二重境界スナップ・平滑化用の境界種別別 親和度重み (bt=0..8)
    float    snap_plain_margin;               // 平地1セル突起・沿岸薄帯スナップ判定倍率 (例: 1.15f)
    float    snap_natural_margin;             // 4/5/6/7 自然境界隣接時の平行二重線スナップ倍率 (例: 1.01f)
    float    overlay_hw_coast_px;             // 3Dオーバーレイ 海岸線(1) 半線幅 px (2160p基準, 例: 1.60f)
    float    overlay_hw_strong_state_px;      // 3Dオーバーレイ 天然境界吸着国境 半線幅 px (例: 1.50f)
    float    overlay_hw_plain_state_px;       // 3Dオーバーレイ 通常州境 半線幅 px (例: 1.25f)
    float    overlay_hw_sea_state_px;         // 3Dオーバーレイ 領海・海区境 半線幅 px (例: 1.05f)
    float    overlay_hw_internal_nat_px;      // 3Dオーバーレイ ステート内部天然障害線 半線幅 px (例: 0.90f)
    float    overlay_aa_px;                   // 3Dオーバーレイ アンチエイリアス幅 px (例: 0.75f)
    float    min_polar_cos_weight;            // cos(lat) 球面重み・移動コスト極地下限 (例: 0.08f)
    float    cycle_target_area[3];            // 分割->合併サイクル別 居住適地基準球面面積 ({120, 55, 32})
    float    cycle_min_merge_area[3];         // 分割->合併サイクル別 陸合併下限球面面積 ({14, 12, 10})
    float    cycle_sea_min_merge_area[3];     // 分割->合併サイクル別 海合併下限球面面積 ({36, 28, 20})
    float    slender_aspect_merge_thresh;     // 細長ステート吸収/二分割対象 アスペクト比下限 (例: 3.6f)
    float    slender_compact_merge_thresh;    // 低コンパクト細長ステート吸収対象 コンパクト度上限 (例: 0.42f)
    float    bts_min_split_sph_area;          // 境界遷移点分割を優先許可する最小球面面積 (例: 8.0f)
    float    bts_internal_barrier_penalty;    // 境界遷移点分割の内部自然境界回避ペナルティ (例: 50.0f)
    float    bts_minor_seed_scale_min;        // 境界遷移点分割の少数派シード距離補正下限 (例: 0.45f)
    float    merge_max_combined_ratio;        // 合併先許容最大面積倍率 (例: 2.2f * 目標面積)

    // 2バイト境界 (合計 40 Bytes: 2B * 20)
    uint16_t map_width;                       // 論理グリッド幅 W (例: 360)
    uint16_t map_height;                      // 論理グリッド高 H (例: 360)
    uint16_t minor_island_max_cells;          // 領海リングを生成しない小島上限セル数 (例: 25)
    uint16_t coastal_islet_max_cells;         // 対岸陸地へ編入する本土近接極小島上限 (例: 3)
    uint16_t archipelago_max_island_cells;    // 諸島ステートへグループ化する小島上限 (例: 18)
    uint16_t slender_max_cells;               // 細長ミミズ帯 保護対象外最大セル上限 (例: 180)
    uint16_t micro_land_min_sectors;          // 陸極小区画 最小セクタ数 (例: 24 = 4セル)
    uint16_t speckle_land_min_sectors;        // 内陸極小バイオーム斑 最小セクタ数 (例: 60 = 10セル)
    uint16_t micro_sea_min_sectors;           // 海極小区画 最小セクタ数 (例: 72 = 12セル)
    uint16_t state_map_width;                 // 色分けステートマップ出力幅 px (例: 2400)
    uint16_t state_map_height;                // 色分けステートマップ出力高 px (例: 700)
    uint16_t bypass_threshold_percent;        // バイパス発火割合 % (例: 95 -> target * 95 / 100)
    uint16_t tex_subpixel_scale;              // 連動サブピクセルテクスチャ倍率 (例: 12 -> 7606x2160)
    uint16_t border_overlay_width;            // オーバーレイ幅 px (0=B_system式自動計算, 例: 0 or 4096)
    uint16_t border_overlay_height;           // オーバーレイ高 px (0=B_system式自動計算, 例: 0 or 1164)
    uint16_t archipelago_max_total_cells;     // 諸島ステート1個あたり合計セル数上限 (例: 45)
    uint16_t archipelago_max_span_cells;      // 諸島ステート内の最大空間差し渡し距離上限(セル換算, 例: 16)
    uint16_t post_slender_max_cells;          // 分割後ミミズ帯クリーンアップ上限セル数 (例: 45)
    uint16_t bts_max_splits_per_cycle;        // 1サイクルあたりの境界遷移点分割上限 (例: 600)
    uint16_t bts_max_passes;                  // 境界遷移点分割のサイクル内最大反復パス数 (例: 4)

    // 1バイト境界 (合計 32 Bytes: 1B * 32)
    uint8_t  celestial_type;                  // 天体クラス ID (1..16)
    uint8_t  exotic_flag;                     // 特異相放射線モード (1/0)
    uint8_t  coastal_sea_offshore_rings;      // 主要陸塊からの領海範囲 (ホップ数, 例: 6)
    uint8_t  coastal_islet_max_sea_hops;      // 対岸編入する海セル距離上限 (例: 1)
    uint8_t  archipelago_max_sea_hops;        // 諸島連結する海セル距離上限 (例: 4)
    uint8_t  lloyd_iterations;                // 球面メディアン Lloyd 反復回数 (例: 2)
    uint8_t  noise_waves_per_octave;          // 球面ノイズ 各オクターブ波数 (例: 10)
    uint8_t  flag_enable_readonly_lock;       // 出力バイナリ Read-Only ロック有効 (1/0)
    uint8_t  flag_strict_self_audit;          // 書き出し前後の完全自己監査有効 (1/0)
    uint8_t  flag_enable_slender_absorb;      // 細長ミミズ帯吸収有効 (1/0)
    uint8_t  flag_enable_meander_noise;       // 平地 Voronoi 揺らぎ有効 (1/0)
    uint8_t  flag_export_state_map_png;       // 色分けステートマップ PNG 出力有効 (1/0)
    uint8_t  flag_enable_archipelago_grouping;// 諸島グループ化有効 (1/0)
    uint8_t  flag_soft_biome_for_gas_giant;   // 気相巨星 帯状バイオーム緩和有効 (1/0)
    uint8_t  flag_enable_border_snap;         // 二重境界スナップ・平滑化有効 (1/0)
    uint8_t  border_snap_max_passes;          // スナップ・平滑化最大反復パス数 (例: 6)
    uint8_t  flag_export_border_overlay_webp; // 3Dオーバーレイ WebP 出力有効 (1/0)
    uint8_t  overlay_r_strong_u8;             // R値: 天然境界吸着国境 (例: 255 = 1.0)
    uint8_t  overlay_r_normal_u8;             // R値: 通常州境 (例: 128 = 0.5)
    uint8_t  overlay_g_water_chasm_u8;        // G値: 大河(4)/深谷(5) (例: 255)
    uint8_t  overlay_g_cliff_ridge_u8;        // G値: 断崖(6)/尾根(7) (例: 192)
    uint8_t  overlay_b_coast_u8;              // B値: 海陸海岸線(1) (例: 255)
    uint8_t  overlay_b_territorial_u8;        // B値: 領海/外洋境界 (例: 160)
    uint8_t  overlay_b_sea_zone_u8;           // B値: 領海間ステート境 (例: 96)
    uint8_t  flag_enable_spherical_correction;// cos(lat) 球面面積・異方性距離補正有効 (1/0)
    uint8_t  split_merge_cycles;              // 分割->合併->境界遷移分割 反復回数 (既定 3)
    uint8_t  boundary_spike_smooth_len;       // 両端同種に挟まれた微小混入境界の正規化長上限 (既定 2)
    uint8_t  flag_enable_homogeneous_borders; // 単一種別境界保証フェーズ有効 (1/0)
    uint8_t  flag_enable_cliff_unlock;        // 断崖全周囲封鎖(ClfLk)ステートの救済合併有効 (1/0)
    uint8_t  cliff_unlock_max_passes;         // 断崖封鎖救済合併 最大反復パス数 (既定 16)
    uint8_t  reserved_u8[2];                  // 予約 (0)
};
static_assert(sizeof(StatePartitionConfigST) == 456, "StatePartitionConfigST must be strictly 456 bytes");

// ステート分割・バイナリ出力メトリクス構造体 (216 Bytes / 8B -> 4B -> 2B -> 1B 降順自然アライメント)
struct StatePartitionMetricsST {
    // 8バイト境界 (合計 32 Bytes: 8B * 4)
    uint64_t sector_states_bytes_written;     // planet_<planet_id>_sector_states.bin 書き出しバイト数
    uint64_t state_graph_bytes_written;       // planet_<planet_id>_state_graph.bin 書き出しバイト数
    uint64_t state_map_png_bytes_written;     // planet_state_map.png 書き出しバイト数
    uint64_t border_overlay_webp_bytes_written;// planet_border_overlay.webp 書き出しバイト数

    // 4バイト境界 (合計 168 Bytes: 4B * 42)
    uint32_t planet_id;                       // 確定出力惑星ID (compute_planet_id_st07)
    uint32_t supernode_count;                 // Stage 0 セル内スーパーノード総数
    uint32_t initial_regions;                 // Stage 0 初期自然区画総数
    uint32_t stage0_states;                   // Stage 0 終了時ステート数 (島嶼整理後)
    uint32_t stage1_states;                   // Stage 1 終了時ステート数 (広域分割)
    uint32_t stage2_states;                   // Stage 2 終了時ステート数 (中域分割)
    uint32_t stage3_states;                   // Stage 3 終了時ステート数 (HoI4準拠精密分割)
    uint32_t absorbed_land_micro;             // 陸極小区画吸収件数
    uint32_t absorbed_slender_ribbons;        // 細長ミミズ帯吸収件数
    uint32_t absorbed_inland_speckles;        // 内陸極小バイオーム斑吸収件数
    uint32_t absorbed_sea_micro;              // 海極小区画吸収件数
    uint32_t annexed_coastal_islets;          // 本土対岸編入された極小島数
    uint32_t archipelago_states;              // 形成された諸島ステート数
    uint32_t archipelago_islands_grouped;     // 諸島へ統合された小島総数
    uint32_t post_slender_absorbed;           // 分割後ミミズ帯クリーンアップ吸収数
    uint32_t border_snap_flips;               // 二重境界スナップ・平滑化フリップ数
    uint32_t overlay_unique_segments;         // オーバーレイ一意描画線分数 (二重線なし)
    uint32_t total_states;                    // 最終確定総ステート数
    uint32_t land_states;                     // 最終 陸ステート数
    uint32_t sea_states;                      // 最終 海ステート数
    uint32_t coastal_sea_states;              // 最終 領海ステート数
    uint32_t open_ocean_states;               // 最終 外洋ステート数
    uint32_t isolated_island_states;          // 独立維持された単独島嶼ステート数
    uint32_t total_graph_edges;               // 無向ステート隣接エッジ総数 E
    uint32_t land_land_edges;                 // 陸-陸 エッジ数
    uint32_t land_sea_edges;                  // 海陸沿岸エッジ数
    uint32_t sea_sea_edges;                   // 海-海 航路エッジ数
    uint32_t intact_land_hexes;               // 都市建設候補となる陸完全六角形総数
    uint32_t split_cells_total;               // 大河/深谷により半割りされたセル総数
    uint32_t non_spoke_split_cells;           // 平地誤分割セル数 (期待値 0)
    uint32_t land_sea_mix_errors;             // 海陸混在エラー数 (期待値 0)
    uint32_t disconnected_states;             // 非連結ステート数 (期待値 0)
    uint32_t zero_intact_land_states;         // 完全六角形 0 個の陸ステート数 (期待値 0)
    uint32_t elapsed_ms;                      // G_system 総処理時間 (ms)
    uint32_t cycle_states[3];                 // Cycle 1..3 終了時ステート数推移
    uint32_t mixed_border_edge_pairs;         // 異種混合境界を持つ陸-陸ステートペア数 (期待値 0)
    uint32_t spike_smoothed_edges;            // 作業境界で正規化された微小混入エッジ数
    uint32_t homogeneous_merges;              // 単一種別保証付き合併件数
    uint32_t transition_splits;               // 境界遷移点分割件数
    uint32_t cliff_unlock_merges;             // 断崖封鎖救済合併件数

    // 2バイト境界 (合計 4 Bytes: 2B * 2)
    uint16_t border_overlay_width;            // オーバーレイ WebP 出力幅 px
    uint16_t border_overlay_height;           // オーバーレイ WebP 出力高 px

    // 1バイト境界 (合計 12 Bytes: 1B * 12)
    uint8_t  bypassed_from_stage;             // 0=完走, 1=Stage1からバイパス, 2=Stage2から, 3=Stage3から
    uint8_t  readonly_lock_ok;                // Read-Only 属性付与成功 (1: 成功)
    uint8_t  audit_passed;                    // 全4項目自己監査合格 (1: 合格)
    uint8_t  roundtrip_verified;              // 書き出し後の往復読み戻し検証合格 (1: 合格)
    uint8_t  diag_code;                       // StatePipelineDiagCode
    uint8_t  reserved_u8[7];                  // 予約 (0)
};
static_assert(sizeof(StatePartitionMetricsST) == 216, "StatePartitionMetricsST must be strictly 216 bytes");

#endif // PUB_STATE_PARTITION_07_HPP
