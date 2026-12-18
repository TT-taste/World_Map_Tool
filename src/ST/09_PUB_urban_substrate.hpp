// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef PUB_URBAN_SUBSTRATE_09_HPP
#define PUB_URBAN_SUBSTRATE_09_HPP

#include <cstddef>
#include <cstdint>
#include <cstdio>

// -----------------------------------------------------------------------------
// 【目的】
// J_system（表示層向け・ステート都市配置の共通規格システム）の出力バイナリフォーマット
// 'USB2'（Urban Substrate Common Spec v2）および制御・評価メトリクス構造体を定義する。
// 特定文明の建物・道路配置ベイクは含まず、ゲーム表示層（Godot）が任意の文明ロジックを
// 自律実行するための以下 3 データのみを格納する：
//   1. StateUrbanSpecST[M] : ステート単位の空間アンカー・最大内接円・PCA主軸・整地統計
//   2. StatePortalSpecST[E]: G_system StateEdgeST と 1:1 対応する境界ゲート座標・法線・種別
//   3. 720x360x4ch 環境ルックアップ場 (R_hard, C_grade, Hydro_Guide, Resource_Potential)
//
// 【責務】
// 1. 全構造体で 8B -> 4B -> 2B -> 1B 降順自然アライメント・パディング 0 バイトを厳守し、
//    static_assert でバイナリレイアウトの不変性を保証する。
// 2. マジックナンバー直書きを禁止し、全閾値・マスク・解像度を UrbanSubstrateConfigST
//    へ集約する。
// -----------------------------------------------------------------------------

inline constexpr uint32_t URBAN_SUBSTRATE_MAGIC_U32      = 0x32425355U; // "USB2"
inline constexpr uint32_t URBAN_SUBSTRATE_VERSION_U32    = 2U;
inline constexpr uint32_t URBAN_FIELD_WIDTH_DEFAULT      = 720U;
inline constexpr uint32_t URBAN_FIELD_HEIGHT_DEFAULT     = 360U;
inline constexpr uint32_t URBAN_FIELD_CHANNELS_U32       = 4U;
inline constexpr uint32_t URBAN_DIAG_IMG_WIDTH_DEFAULT   = 1440U;
inline constexpr uint32_t URBAN_DIAG_IMG_HEIGHT_DEFAULT  = 900U;
inline constexpr uint8_t  URBAN_FIELD_CODEC_ZLIB_SUB_U8  = 2U; // RFC 1950 Zlib/Deflate + 行 Sub フィルタ
inline constexpr size_t   URBAN_FILENAME_BUF_LEN         = 128U;

// UrbanCommonHeaderST::flags
inline constexpr uint16_t URBAN_HDR_FLAG_ZLIB_SUB_FILTER = 0x0001U;
inline constexpr uint16_t URBAN_HDR_FLAG_HAS_OCEAN       = 0x0002U;
inline constexpr uint16_t URBAN_HDR_FLAG_GAS_GIANT       = 0x0004U;
inline constexpr uint16_t URBAN_HDR_FLAG_EXOTIC          = 0x0008U;

// StateUrbanSpecST::shape_class
enum class UrbanShapeClass : uint8_t {
    COMPACT            = 0, // コンパクト陸域 (丸型/方型)
    ELONGATED          = 1, // 縦長・横長の回廊型陸域
    COASTAL_STRIP      = 2, // 沿岸沿いの細長回廊・半島帯
    ISLAND_ARCHIPELAGO = 3, // 単独小島または群島・諸島
    SEA_BASIN          = 4  // 領海・外洋海域ステート
};

// StatePortalSpecST::portal_kind
enum class UrbanPortalKind : uint8_t {
    LAND_ROAD      = 0, // 陸路接続 (平地・バイオーム・尾根・狭隘峠)
    RIVER_CROSSING = 1, // 大河・深谷 渡河/架橋点
    COASTAL_PORT   = 2, // 港湾海岸ゲート・海域間航路接点
    CLIFF_BLOCKED  = 3  // 片落ち大断崖 (通常直通不可・特殊トンネル等用)
};

// StateUrbanSpecST::flags
inline constexpr uint8_t URBAN_STATE_FLAG_WRAPS_U        = 0x01U; // UV バウンディングボックスが日付変更線 (u=0/1) を跨ぐ
inline constexpr uint8_t URBAN_STATE_FLAG_HAS_COAST      = 0x02U; // coast_tangent_angle が有効 (>=0)
inline constexpr uint8_t URBAN_STATE_FLAG_HAS_RIVER      = 0x04U; // river_perp_angle が有効 (>=0)
inline constexpr uint8_t URBAN_STATE_FLAG_IS_ISLAND      = 0x08U; // 孤立小島
inline constexpr uint8_t URBAN_STATE_FLAG_IS_ARCHIPELAGO = 0x10U; // 諸島ステート
inline constexpr uint8_t URBAN_STATE_FLAG_HAS_RADIATION  = 0x20U; // Bit7 放射線帯を含む
inline constexpr uint8_t URBAN_STATE_FLAG_IS_COASTAL_SEA = 0x40U; // 沿岸領海フラグ

// StatePortalSpecST::flags
inline constexpr uint16_t URBAN_PORTAL_FLAG_PASSABLE         = 0x0001U; // 陸路通行可能
inline constexpr uint16_t URBAN_PORTAL_FLAG_NEEDS_BRIDGE     = 0x0002U; // 大河・深谷架橋が必要
inline constexpr uint16_t URBAN_PORTAL_FLAG_CLIFF_BLOCKED    = 0x0004U; // 断崖遮断
inline constexpr uint16_t URBAN_PORTAL_FLAG_NAVAL            = 0x0008U; // 海域関与 (沿岸港湾または海域間)
inline constexpr uint16_t URBAN_PORTAL_FLAG_FALLBACK_MIDPOINT= 0x0010U; // 非接触諸島等による中心線中点フォールバック
inline constexpr uint16_t URBAN_PORTAL_FLAG_VALLEY_CROSSING  = 0x0020U; // 深谷渡河点

enum UrbanSubstrateDiagCode : uint8_t {
    PASS_URBAN_SUCCESS          = 0, // 全工程正常完了・往復完全一致
    FAIL_URBAN_NULL_PTR         = 1, // 必須ポインタ・パス不正
    FAIL_URBAN_INVALID_CONFIG   = 2, // Config 寸法・パラメータ不正
    FAIL_URBAN_INPUT_READ_ERROR = 3, // 入力ファイル読込・サイズ検証失敗
    FAIL_URBAN_UST_INVALID      = 4, // 'UST1' ヘッダ・RLE 展開不正
    FAIL_URBAN_FIELD_ERROR      = 5, // 4ch 環境場構築・Deflate圧縮失敗
    FAIL_URBAN_SPEC_BUILD_ERROR = 6, // StateUrbanSpec / StatePortalSpec 抽出失敗
    FAIL_URBAN_EXPORT_ERROR     = 7, // 'USB2' 書き出し・ROロック・往復一致失敗
    FAIL_URBAN_QA_EXPORT_ERROR  = 8  // QA メトリクス / 診断 PNG 出力失敗
};

// 'USB2' ヘッダ (48 Bytes / 8B -> 4B -> 2B 降順自然アライメント・パディング 0)
struct UrbanCommonHeaderST {
    // 8バイト境界 (合計 8 Bytes)
    uint64_t planet_id_dec;          // 10進数惑星ID

    // 4バイト境界 (合計 36 Bytes: 4B * 9)
    uint32_t magic;                  // "USB2" (0x32425355)
    uint32_t version;                // フォーマットバージョン (2)
    uint32_t state_count;            // StateUrbanSpecST 件数 M ('UST1' と一致)
    uint32_t portal_count;           // StatePortalSpecST 件数 E ('UST1' StateEdgeST と 1:1)
    uint32_t field_width;            // 連続環境場幅 (既定 720)
    uint32_t field_height;           // 連続環境場高 (既定 360)
    uint32_t compressed_field_bytes; // Zlib/Deflate 圧縮済み 4ch 環境場ペイロードバイト数
    uint32_t raw_field_bytes;        // 非圧縮 4ch 環境場生バイト数 (4 * field_width * field_height)
    uint32_t reserved_u32;           // 予約 (codec ID 等; 既定 URBAN_FIELD_CODEC_ZLIB_SUB_U8)

    // 2バイト境界 (合計 4 Bytes: 2B * 2)
    uint16_t celestial_num;          // 天体番号 (1..16 -> P01..P16)
    uint16_t flags;                  // URBAN_HDR_FLAG_*
};
static_assert(sizeof(UrbanCommonHeaderST) == 48, "UrbanCommonHeaderST must be strictly 48 bytes");

// ステート別都市配置共通規格 (64 Bytes / 4B -> 2B -> 1B 降順自然アライメント・パディング 0)
struct StateUrbanSpecST {
    // 4バイト境界 (合計 56 Bytes: 4B * 14)
    float pole_u;                // 最大内接円中心 U ([0, 1); 国境・海にはみ出さない安全配置中心)
    float pole_v;                // 最大内接円中心 V ([0, 1); 北=0, 南=1)
    float incircle_radius_norm;  // 最大内接円半径 (field_height 正規化: r_px / FH)
    float u_min;                 // 周期アンラップ済み UV バウンディングボックス左端 ([0, 1))
    float v_min;                 // UV バウンディングボックス上端 ([0, 1])
    float u_max;                 // 周期アンラップ済み UV バウンディングボックス右端 (跨ぎ時 > 1.0)
    float v_max;                 // UV バウンディングボックス下端 ([0, 1])
    float major_axis_angle;      // 2D 主成分軸角 (rad, [0, PI))
    float elongation;            // 2D 主成分軸扁平度 (>= 1.0f)
    float flat_area_ratio;       // ステート内の平坦地率 (c_grade <= flat_grade_threshold, 0..1)
    float mean_grade_cost;       // 丘/山切り開き平均整地コスト (1.0..25.0)
    float coast_tangent_angle;   // 代表的な沿岸平行角 (rad, [0, PI); 無し時 -1.0f)
    float river_perp_angle;      // 代表的な河川垂直角 (rad, [0, PI); 無し時 -1.0f)
    float mean_resource_score;   // 平均資源適性 (0.5 * (bio + mineral), 0..1)

    // 2バイト境界 (合計 4 Bytes: 2B * 2)
    int16_t  base_elevation_m;   // ステート基準標高 (m)
    uint16_t state_id;           // 対応ステート ID (0..M-1)

    // 1バイト境界 (合計 4 Bytes: 1B * 4)
    uint8_t  is_sea;             // 海域ステートか (1/0)
    uint8_t  shape_class;        // UrbanShapeClass
    uint8_t  portal_degree;      // 接続境界ゲート数 (飽和 255)
    uint8_t  flags;              // URBAN_STATE_FLAG_*
};
static_assert(sizeof(StateUrbanSpecST) == 64, "StateUrbanSpecST must be strictly 64 bytes");

// ステート間境界ゲート共通規格 (24 Bytes / 4B -> 2B -> 1B 降順自然アライメント・パディング 0)
struct StatePortalSpecST {
    // 4バイト境界 (合計 16 Bytes: 4B * 4)
    float    gate_u;             // 境界線上の代表接続ゲート U ([0, 1))
    float    gate_v;             // 境界線上の代表接続ゲート V ([0, 1))
    float    gate_normal_angle;  // state_a -> state_b 向き法線角 (rad, [-PI, PI))
    uint32_t edge_index;         // G_system StateEdgeST 配列インデックス (0..E-1)

    // 2バイト境界 (合計 6 Bytes: 2B * 3)
    uint16_t state_a;            // 側 A ステート ID (state_a < state_b)
    uint16_t state_b;            // 側 B ステート ID
    uint16_t flags;              // URBAN_PORTAL_FLAG_*

    // 1バイト境界 (合計 2 Bytes: 1B * 2)
    uint8_t  portal_kind;        // UrbanPortalKind (0:陸路, 1:大河渡河, 2:港湾海岸, 3:急崖/遮断)
    uint8_t  border_type;        // G_system StatePrimaryEdgeType 原値
};
static_assert(sizeof(StatePortalSpecST) == 24, "StatePortalSpecST must be strictly 24 bytes");

// -----------------------------------------------------------------------------
// 純粋インラインヘルパー
// -----------------------------------------------------------------------------
inline constexpr void set_urban_biome_mask_bit_st09(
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

inline constexpr bool test_urban_biome_mask_bit_st09(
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

inline void format_urban_substrate_filename_st09(
    uint64_t planet_id_dec,
    uint16_t celestial_num,
    const char* planet_name,
    char out_buf[URBAN_FILENAME_BUF_LEN]
) noexcept {
    if (out_buf == nullptr) return;
    char safe_name[64]{};
    if (planet_name == nullptr || planet_name[0] == '\0') {
        std::snprintf(safe_name, sizeof(safe_name), "Unknown");
    } else {
        size_t j = 0U;
        for (size_t i = 0U; planet_name[i] != '\0' && j + 1U < sizeof(safe_name); ++i) {
            const unsigned char c = static_cast<unsigned char>(planet_name[i]);
            if (c == ' ' || c == '\t' || c == '/' || c == '\\' || c == ':' || c == '*' ||
                c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
                safe_name[j++] = '_';
            } else if (c >= 0x20U && c != 0x7FU) {
                safe_name[j++] = static_cast<char>(c);
            }
        }
        if (j == 0U) std::snprintf(safe_name, sizeof(safe_name), "Planet");
    }
    std::snprintf(
        out_buf,
        URBAN_FILENAME_BUF_LEN,
        "(ID%llu_P%02u_U)_%s.bin",
        static_cast<unsigned long long>(planet_id_dec),
        static_cast<unsigned>(celestial_num),
        safe_name
    );
}

// -----------------------------------------------------------------------------
// J_system 制御パラメータ構造体 (208 Bytes / 8B -> 4B -> 2B -> 1B 降順自然アライメント・パディング 0)
// -----------------------------------------------------------------------------
struct UrbanSubstrateConfigST {
    // 8バイト境界 (合計 96 Bytes: 8B * 12)
    uint64_t ocean_biome_mask_lo;        // 海洋・液海・タール海判定マスク (ID 0..63)
    uint64_t ocean_biome_mask_hi;        // 海洋・液海・タール海判定マスク (ID 64..127)
    uint64_t coastal_rim_mask_lo;        // 沿岸帯バイオームマスク
    uint64_t coastal_rim_mask_hi;        // 沿岸帯バイオームマスク (64..127)
    uint64_t habitable_biome_mask_lo;    // 生命肥沃・居住適地マスク
    uint64_t habitable_biome_mask_hi;    // 生命肥沃・居住適地マスク (64..127)
    uint64_t mineral_rich_mask_lo;       // 鉱物・地熱・火山・金属基盤マスク
    uint64_t mineral_rich_mask_hi;       // 鉱物・地熱・火山・金属基盤マスク (64..127)
    uint64_t polar_ice_mask_lo;          // 極地氷床・帯水氷縁マスク
    uint64_t polar_ice_mask_hi;          // 極地氷床・帯水氷縁マスク (64..127)
    uint64_t harsh_biome_mask_lo;        // 過酷・高地岩盤マスク
    uint64_t harsh_biome_mask_hi;        // 過酷・高地岩盤マスク (64..127)

    // 4バイト境界 (合計 96 Bytes: 4B * 24)
    uint32_t planet_seed;                // 決定論的生成シード
    uint32_t field_width;                // 連続環境場幅 FW (既定 720)
    uint32_t field_height;               // 連続環境場高 FH (既定 360)
    uint32_t diag_img_width;             // QA 診断 PNG 幅 (既定 1440)
    uint32_t diag_img_height;            // QA 診断 PNG 高 (既定 900)
    float    r_hard_max_px;              // Ch0 R_hard 距離正規化上限 (px; 既定 24.0f)
    float    hydro_decay_px;             // Ch2 Hydro_Guide 減衰距離 (px; 既定 18.0f)
    float    hydro_guide_sample_max_px;  // ステート水理代表角抽出の最大有効距離 (px; 既定 22.0f)
    float    grade_flat_cost;            // 平地切開基準コスト (既定 1.0f)
    float    grade_max_cost;             // 急峻高山上限コスト (既定 25.0f)
    float    grade_slope_scale;          // 勾配寄与係数
    float    grade_elev_scale;           // 絶対標高寄与係数
    float    grade_rock_hardness_harsh;  // 過酷岩盤硬度加算
    float    grade_rock_hardness_polar;  // 氷床・極冠硬度加算
    float    grade_rock_hardness_mineral;// 鉱脈・玄武岩硬度加算
    float    grade_cliff_boost;          // 6_ESCARPMENT / 5_DEEP_VALLEY 近接コスト加算
    float    grade_ridge_boost;          // 7_RIDGE 近接コスト加算
    float    flat_grade_threshold;       // flat_area_ratio の平坦地認定上限コスト (既定 3.5f)
    float    elongated_threshold;        // shape_class 細長ステート認定扁平度閾値 (既定 2.2f)
    float    max_elongation_clamp;       // PCA 扁平度クランプ上限 (既定 20.0f)
    float    portal_grade_weight;        // ポータル選出時の整地コスト正規化重み (既定 0.015f)
    float    radiation_bio_penalty;      // Bit7 放射線帯の生命肥沃度ペナルティ
    float    radiation_min_bonus;        // Bit7 放射線帯の鉱物・エネルギーボーナス
    float    grid_xy_aspect;             // 環境場 X / Y 異方性比 (0=実寸ピッチ自動算出)

    // 2バイト境界 (合計 8 Bytes: 2B * 4)
    uint16_t map_width;                  // 論理六角形グリッド幅 W (360)
    uint16_t map_height;                 // 論理六角形グリッド高 H (360)
    uint16_t celestial_num;              // P01..P16 番号 (1..16)
    int16_t  sea_level_m;                // 海面基準標高 (m)

    // 1バイト境界 (合計 8 Bytes: 1B * 8)
    uint8_t  celestial_type;             // 天体クラス ID (1..16)
    uint8_t  exotic_flag;                // 特異相放射線モード (1/0)
    uint8_t  is_gas_giant;               // 気相巨星系フラグ (ID 13..16)
    uint8_t  has_ocean;                  // 海洋保有フラグ (1/0)
    uint8_t  flag_export_qa_diagnostics; // qa/ メトリクス＆PNG 出力有効 (1/0)
    uint8_t  flag_strict_roundtrip;      // 書き出し後の厳格 Read-Back 一致検証 (1/0)
    uint8_t  flag_enable_readonly_lock;  // 'USB2' バイナリ Read-Only 付与有効 (1/0)
    uint8_t  reserved_u8;                // 予約パディング (0)
};
static_assert(sizeof(UrbanSubstrateConfigST) == 208, "UrbanSubstrateConfigST must be strictly 208 bytes");

// -----------------------------------------------------------------------------
// J_system 定量評価・出力メトリクス構造体 (128 Bytes / 8B -> 4B -> 2B -> 1B・パディング 0)
// -----------------------------------------------------------------------------
struct UrbanSubstrateMetricsST {
    // 8バイト境界 (合計 24 Bytes: 8B * 3)
    uint64_t planet_id_dec;           // 10進数惑星ID
    uint64_t usb_bin_bytes;           // 出力 'USB2' バイナリ実サイズ (Bytes)
    uint64_t spec_map_png_bytes;      // QA 共通規格診断 PNG サイズ (Bytes)

    // 4バイト境界 (合計 96 Bytes: 4B * 24)
    uint32_t raw_field_bytes;         // 4ch 環境場 生サイズ (FW * FH * 4 Bytes)
    uint32_t compressed_field_bytes;  // 4ch 環境場 Zlib/Deflate 圧縮後サイズ (Bytes)
    uint32_t state_count;             // StateUrbanSpecST 総数
    uint32_t land_state_count;        // 陸域ステート数
    uint32_t sea_state_count;         // 海域ステート数
    uint32_t portal_count;            // StatePortalSpecST 総数
    uint32_t portal_kind_counts[4];   // UrbanPortalKind(0..3) 別件数
    uint32_t shape_class_counts[5];   // UrbanShapeClass(0..4) 別件数
    uint32_t fallback_portal_count;   // フォールバック中点となったポータル数
    uint32_t elapsed_ms;              // J_system 総処理時間 (ms)
    uint32_t field_width;             // 環境場幅
    uint32_t field_height;            // 環境場高
    float    mean_incircle_norm;      // 陸ステート最大内接円半径平均 (FH 正規化)
    float    median_incircle_norm;    // 陸ステート最大内接円半径中央値 (FH 正規化)
    float    max_incircle_norm;       // 陸ステート最大内接円半径最大値 (FH 正規化)
    float    mean_flat_area_ratio;    // 陸ステート平均平坦率
    float    mean_grade_cost;         // 陸ステート平均整地コスト

    // 2バイト境界 (合計 4 Bytes: 2B * 2)
    uint16_t celestial_num;           // 天体番号 P01..P16
    uint16_t reserved_u16;            // 予約 (0)

    // 1バイト境界 (合計 4 Bytes: 1B * 4)
    uint8_t  diag_code;               // UrbanSubstrateDiagCode
    uint8_t  roundtrip_ok;            // 'USB2' 往復復元完全一致 (1/0)
    uint8_t  readonly_lock_ok;        // 'USB2' Read-Only ロック付与成功 (1/0)
    uint8_t  reserved_u8;             // 予約 (0)
};
static_assert(sizeof(UrbanSubstrateMetricsST) == 128, "UrbanSubstrateMetricsST must be strictly 128 bytes");

#endif // PUB_URBAN_SUBSTRATE_09_HPP
