// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef PUB_NATURAL_BORDERS_06_HPP
#define PUB_NATURAL_BORDERS_06_HPP

#include <cstdint>

// -----------------------------------------------------------------------------
// 【目的】
// B_system が出力する純粋バイナリ群 (planet_biome_master.bin / planet_coords.bin /
// planet_river_edges.bin) を読み取り専用入力として参照し、6セクタ非六角形分割
// （1セル＝6凧形セクタ S_0..S_5）に基づく全8種自然境界エッジバイナリ
// (output/bin/planet_border_edges.bin) を生成する F_system の共有契約構造体。
//
// 【責務】
// 1. 優先順位付き境界種別 ID (0..8) および診断コードを定義する。
// 2. 1セルあたり6方向×1バイトのパック形式 (下位4bit=外周辺, 上位4bit=中心線スポーク)
//    の純粋パック／アンパック関数および 128bit バイオームマスク補助関数を提供する。
// 3. 降順自然アライメント (8B -> 4B -> 2B -> 1B) を厳守し、パディング0バイトを維持する。
// -----------------------------------------------------------------------------

enum class BorderEdgeType : uint8_t {
    NONE        = 0, // 境界なし
    LAND_SEA    = 1, // 海陸絶対境界 (外周辺)
    BIOME       = 2, // 異種ベースバイオーム境界 (外周辺)
    RADIATION   = 3, // 放射線・プラズマ被曝 Bit 7 (0x80) 境界 (外周辺)
    MAJOR_RIVER = 4, // 大河中心線 (内部スポーク C -> M_d)
    DEEP_VALLEY = 5, // 深谷中心線 (内部スポーク C -> M_d)
    ESCARPMENT  = 6, // 片落ち大断崖 (外周辺)
    RIDGE       = 7, // 中低山脈の分水嶺尾根 (外周辺)
    BOTTLENECK  = 8  // 幅1〜2セルの狭隘くびれ (外周辺)
};

enum BorderPipelineDiagCode : uint8_t {
    PASS_BORDER_SUCCESS             = 0, // 全工程正常完了
    FAIL_BORDER_NULL_PTR            = 1, // 必須ポインタ・パス不正
    FAIL_BORDER_INVALID_DIMENSIONS  = 2, // グリッド寸法・パラメータ不正
    FAIL_BORDER_INPUT_MISSING       = 3, // 入力バイナリ不在またはサイズ不整合
    FAIL_BORDER_INPUT_READ_ERROR    = 4, // 入力バイナリ読み込み失敗
    FAIL_BORDER_SYMMETRY_ERROR      = 5, // 外周辺双方向対称性監査エラー
    FAIL_BORDER_DIR_CREATE_ERROR    = 6, // 出力ディレクトリ作成失敗
    FAIL_BORDER_FILE_WRITE_ERROR    = 7, // 出力バイナリ書き出し失敗
    FAIL_BORDER_READONLY_LOCK_ERROR = 8  // 読み取り専用ロック付与失敗
};

inline constexpr uint8_t pack_border_edge_byte_st06(
    BorderEdgeType outer,
    BorderEdgeType spoke
) noexcept {
    const uint8_t o = static_cast<uint8_t>(outer) & 0x0FU;
    const uint8_t s = static_cast<uint8_t>(spoke) & 0x0FU;
    return static_cast<uint8_t>(o | (s << 4U));
}

inline constexpr BorderEdgeType unpack_outer_edge_type_st06(uint8_t packed) noexcept {
    return static_cast<BorderEdgeType>(packed & 0x0FU);
}

inline constexpr BorderEdgeType unpack_spoke_edge_type_st06(uint8_t packed) noexcept {
    return static_cast<BorderEdgeType>((packed >> 4U) & 0x0FU);
}

inline constexpr void set_biome_mask_bit_st06(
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

inline constexpr bool test_biome_mask_bit_st06(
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

// 自然境界抽出パイプライン制御構造体 (144 Bytes / 降順自然アライメント完全一致)
struct NaturalBorderConfigST {
    // 8バイト境界 (合計 80 Bytes: 8B * 10 = ID 0..127 用 128bit ビットマスク5組)
    uint64_t ocean_biome_mask_lo;        // 海洋・海氷判定マスク (ID 0..63)
    uint64_t ocean_biome_mask_hi;        // 海洋・海氷判定マスク (ID 64..127)
    uint64_t valley_exclude_mask_lo;     // 深谷・片落ち断崖 除外マスク (ID 0..63)
    uint64_t valley_exclude_mask_hi;     // 深谷・片落ち断崖 除外マスク (ID 64..127)
    uint64_t sink_biome_mask_lo;         // 分水嶺D6流し先シンク マスク (ID 0..63)
    uint64_t sink_biome_mask_hi;         // 分水嶺D6流し先シンク マスク (ID 64..127)
    uint64_t ridge_biome_mask_lo;        // 分水嶺尾根抽出対象 マスク (ID 0..63)
    uint64_t ridge_biome_mask_hi;        // 分水嶺尾根抽出対象 マスク (ID 64..127)
    uint64_t bottleneck_biome_mask_lo;   // くびれ抽出対象マスク (ID 0..63)
    uint64_t bottleneck_biome_mask_hi;   // くびれ抽出対象マスク (ID 64..127)

    // 4バイト境界 (合計 24 Bytes: 4B * 6)
    float    valley_msf_opp_wall_weight; // Kruskal MSF コスト重み: (e_u + e_v) - w * (opp_u + opp_v)
    float    escarpment_back_slope_ratio;// 片落ち断崖 背面/前面平坦率上限 (例: 0.40f)
    uint32_t major_river_min_accum;      // 本流大河 上流集水セル最小数 (例: 25U)
    uint32_t ridge_min_basin_cells;      // 分水嶺 大流域最小セル数 (例: 100U)
    uint32_t ridge_outlet_mode_max_sinks;// シンク連結成分数がこの値以下なら個別海岸出口を使用 (例: 3U)
    uint32_t bottleneck_min_half_cells;  // くびれ切断後に両側へ残す最小セル数 (例: 50U)

    // 2バイト境界 (合計 28 Bytes: 2B * 14)
    uint16_t map_width;                  // 論理グリッド幅 W
    uint16_t map_height;                 // 論理グリッド高 H
    int16_t  valley_min_drop_m;          // 深谷 最小周囲落差 (m, 例: 500)
    int16_t  valley_opp_wall_min_m;      // 深谷 対向両壁トラフ最小高さ (m, 例: 50)
    int16_t  valley_tpi1_max_m;          // 深谷 1環凹み上限 TPI (m, 例: -80)
    int16_t  valley_tpi2_max_m;          // 深谷 2環凹み上限 TPI (m, 例: -150)
    uint16_t valley_min_cluster_cells;   // 深谷 最小連続セル数 (< この値＝孤立ピット除外, 例: 4U)
    int16_t  escarpment_min_drop_m;      // 片落ち断崖 最小隣接落差 (m, 例: 500)
    int16_t  escarpment_tpi1_shoulder_m; // 片落ち断崖 高台肩 最小 TPI1 (m, 例: 40)
    int16_t  escarpment_tpi1_foot_m;     // 片落ち断崖 崖下 最大 TPI1 (m, 例: -40)
    int16_t  ridge_opp_drop_min_m;       // 分水嶺尾根 対向両側低下最小値 (m, 例: 50 / 火星30)
    int16_t  ridge_tpi1_min_m;           // 分水嶺尾根 1環凸度最小値 (m, 例: 40 / 火星25)
    int16_t  ridge_min_elev_m;           // 分水嶺尾根 最低標高 (m, 例: 400 / 火星-32000)
    int16_t  sea_level_m;                // 河口海到達判定の基準標高 (m, 例: 0)

    // 1バイト境界 (合計 12 Bytes: 1B * 12)
    uint8_t  celestial_type;             // 天体クラスID (1..16)
    uint8_t  major_river_min_strahler;   // 本流大河 Strahler 次数最小値 (例: 3U)
    uint8_t  valley_whisker_max_len;     // 深谷MSF 行き止まり短枝の最大剪定長 (例: 2U)
    uint8_t  flag_enable_major_river;    // 4: 大河中心線抽出有効 (1/0)
    uint8_t  flag_enable_deep_valley;    // 5: 深谷中心線抽出有効 (1/0)
    uint8_t  flag_enable_escarpment;     // 6: 片落ち断崖抽出有効 (1/0)
    uint8_t  flag_enable_ridge;          // 7: 分水嶺尾根抽出有効 (1/0)
    uint8_t  flag_enable_bottleneck;     // 8: くびれ抽出有効 (1/0)
    uint8_t  flag_enable_readonly_lock;  // 出力ファイル ReadOnly ロック有効 (1/0)
    uint8_t  flag_compute_sector_metrics;// 6セクタ区画・分割セル集計有効 (1/0)
    uint8_t  flag_has_rivers;            // 河川バイナリ参照有効 (1/0)
    uint8_t  reserved_u8;                // 予約パディング (0)
};
static_assert(sizeof(NaturalBorderConfigST) == 144, "NaturalBorderConfigST must be strictly 144 bytes");

// 自然境界抽出・バイナリ出力メトリクス構造体 (104 Bytes / 降順自然アライメント完全一致)
struct NaturalBorderMetricsST {
    // 8バイト境界 (合計 8 Bytes: 8B * 1)
    uint64_t bytes_written;              // 書き出し実バイト数 (W * H * 6)

    // 4バイト境界 (合計 92 Bytes: 4B * 23)
    uint32_t count_land_sea_outer;       // 1: 海陸境界 無向エッジ数
    uint32_t count_biome_outer;          // 2: 異種バイオーム 無向エッジ数
    uint32_t count_radiation_outer;      // 3: 放射線Bit7 無向エッジ数
    uint32_t count_major_river_spokes;   // 4: 大河 内部スポーク数 (有向セルx方向)
    uint32_t count_major_river_links;    // 4: 大河 セル間双方向リンク数
    uint32_t count_deep_valley_spokes;   // 5: 深谷 内部スポーク数 (有向セルx方向)
    uint32_t count_deep_valley_links;    // 5: 深谷 セル間双方向リンク数
    uint32_t count_valley_pits_discarded;// 深谷 除外された孤立ピット(<=3セル)群数
    uint32_t count_valley_whiskers_pruned;// 深谷 剪定された短ヒゲ枝エッジ数
    uint32_t count_escarpment_outer;     // 6: 片落ち断崖 無向エッジ数
    uint32_t count_ridge_outer;          // 7: 分水嶺尾根 無向エッジ数
    uint32_t count_ridge_major_basins;   // 分水嶺 大流域(>=ridge_min_basin_cells)数
    uint32_t count_bottleneck_outer;     // 8: くびれ 無向エッジ数
    uint32_t count_bottleneck_w1_necks;  // くびれ 検出された幅1箇所数
    uint32_t count_bottleneck_w2_necks;  // くびれ 検出された幅2箇所数
    uint32_t total_regions;              // 6セクタ統合後の総区画数
    uint32_t land_regions;               // うち 陸域区画数
    uint32_t ocean_regions;              // うち 海域・海氷区画数
    uint32_t split_cells_total;          // 非六角形に分割されたセル総数
    uint32_t split_cells_2piece;         // 2分割されたセル数 (半六角形)
    uint32_t split_cells_3plus;          // 3分割以上されたセル数 (合流・分岐点)
    uint32_t symmetry_errors;            // 外周辺 双方向対称性エラー数 (期待値 0)
    uint32_t elapsed_ms;                 // F_system 総処理時間 (ms)

    // 1バイト境界 (合計 4 Bytes: 1B * 4)
    uint8_t  readonly_lock_ok;           // Read-Only 属性付与結果 (1: 成功)
    uint8_t  symmetry_verified;          // 外周辺対称性 100% 検証済 (1: 合格)
    uint8_t  diag_code;                  // BorderPipelineDiagCode
    uint8_t  reserved_u8;                // 予約 (0)
};
static_assert(sizeof(NaturalBorderMetricsST) == 104, "NaturalBorderMetricsST must be strictly 104 bytes");

#endif // PUB_NATURAL_BORDERS_06_HPP
