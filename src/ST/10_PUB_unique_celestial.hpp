// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef PUB_UNIQUE_CELESTIAL_10_HPP
#define PUB_UNIQUE_CELESTIAL_10_HPP

#include <cstdint>

// -----------------------------------------------------------------------------
// 【目的】
// U_system（固有天体・実測マスターパイプラインシステム）向けの共有データ契約を定義する。
// 1:1 マスター変換済み RAW バイナリ読込、地球主要海峡・地峡トポロジー検証、
// 決定論的地形差分パッチ適用、アンカー/構造物予約、および固定ステートコンパイルを
// ゼロヒープ契約（非所有ワークスペース経由）で連携する。
//
// 【責務】
// 1. 全 POD 構造体で 8B -> 4B -> 2B -> 1B 降順自然アライメント・パディング 0 バイトを厳守し、
//    static_assert でバイナリレイアウト不変性を保証する。
// 2. 既存 ST/00..09 および A..J システムとは疎結合を保ち、U_system 入出力境界を固定する。
// -----------------------------------------------------------------------------

inline constexpr uint16_t UNIQUE_INVALID_STATE_ID_U16  = 0xFFFFU;
inline constexpr uint16_t UNIQUE_INVALID_PORTAL_ID_U16 = 0xFFFFU;
inline constexpr uint32_t UNIQUE_CHOKEPOINT_COUNT_U32  = 17U;
inline constexpr uint32_t UNIQUE_ANCHOR_MAGIC_U32      = 0x314F4155U; // "UAO1"

enum UniqueGeoPatchOp : uint8_t {
    UNIQUE_PATCH_NONE      = 0x00U,
    UNIQUE_PATCH_ELEV_SET  = 0x01U,
    UNIQUE_PATCH_ELEV_ADD  = 0x02U,
    UNIQUE_PATCH_BIOME_SET = 0x04U,
    UNIQUE_PATCH_RIVER_SET = 0x08U
};

enum UniqueGeoPatchShape : uint8_t {
    UNIQUE_SHAPE_CELL     = 0U,
    UNIQUE_SHAPE_BOX      = 1U,
    UNIQUE_SHAPE_HEX_DISK = 2U
};

enum UniqueGeoPatchCond : uint8_t {
    UNIQUE_COND_ALWAYS    = 0U,
    UNIQUE_COND_LAND_ONLY = 1U,
    UNIQUE_COND_SEA_ONLY  = 2U
};

enum UniqueAnchorTargetKind : uint8_t {
    UNIQUE_ANCHOR_STATE  = 0U,
    UNIQUE_ANCHOR_PORTAL = 1U
};

enum UniqueAnchorStructureKind : uint8_t {
    UNIQUE_STRUCT_NONE          = 0U,
    UNIQUE_STRUCT_CAPITAL_CITY  = 1U,
    UNIQUE_STRUCT_STRAIT_BRIDGE = 2U,
    UNIQUE_STRUCT_CANAL_LOCK    = 3U,
    UNIQUE_STRUCT_MEGA_DAM      = 4U,
    UNIQUE_STRUCT_SPACEPORT     = 5U
};

enum UniqueChokepointId : uint8_t {
    UNIQUE_CP_GIBRALTAR     = 0U,
    UNIQUE_CP_DOVER         = 1U,
    UNIQUE_CP_BOSPHORUS     = 2U,
    UNIQUE_CP_HORMUZ        = 3U,
    UNIQUE_CP_MALACCA       = 4U,
    UNIQUE_CP_SUNDA         = 5U,
    UNIQUE_CP_TSUGARU       = 6U,
    UNIQUE_CP_TSUSHIMA      = 7U,
    UNIQUE_CP_BERING        = 8U,
    UNIQUE_CP_SUEZ          = 9U,
    UNIQUE_CP_PANAMA        = 10U,
    UNIQUE_CP_MAGELLAN      = 11U,
    UNIQUE_CP_TAIWAN        = 12U,
    UNIQUE_CP_BAB_EL_MANDEB = 13U,
    UNIQUE_CP_LOMBOK        = 14U,
    UNIQUE_CP_ORESUND       = 15U,
    UNIQUE_CP_SETO_INLAND   = 16U
};

enum UniqueCelestialDiagCode : uint8_t {
    PASS_UNIQUE_SUCCESS             = 0U,
    FAIL_UNIQUE_NULL_PTR            = 1U,
    FAIL_UNIQUE_INVALID_DIMENSIONS  = 2U,
    FAIL_UNIQUE_INPUT_READ_ERROR    = 3U,
    FAIL_UNIQUE_CHOKEPOINT_FAILED   = 4U,
    FAIL_UNIQUE_PATCH_INVALID       = 5U,
    FAIL_UNIQUE_ANCHOR_INVALID      = 6U,
    FAIL_UNIQUE_FIXED_STATE_INVALID = 7U,
    FAIL_UNIQUE_EXPORT_ERROR        = 8U,
    FAIL_UNIQUE_USB2_ERROR          = 9U,
    FAIL_UNIQUE_SCULPT_ERROR        = 10U
};

enum UniqueVertexSculptOp : uint8_t {
    UNIQUE_SCULPT_NONE             = 0U,
    UNIQUE_SCULPT_PIN_PEAK         = 1U,
    UNIQUE_SCULPT_SMOOTH_ZONE      = 2U,
    UNIQUE_SCULPT_SLOPE_LIMIT      = 3U,
    UNIQUE_SCULPT_TAPER_ARCTIC_RIM = 4U
};

// U_system 制御パラメータ構造体 (552 Bytes / 4B -> 2B -> 1B 降順自然アライメント・パディング 0)
struct UniqueCelestialConfigST {
    // 4バイト境界 (合計 24 Bytes: 4B * 6)
    uint32_t planet_seed;
    uint32_t planet_id;
    uint32_t patch_count;
    uint32_t anchor_override_count;
    uint32_t max_chokepoint_bfs_hops;
    uint32_t sculpt_record_count;

    // 2バイト境界 (合計 8 Bytes: 2B * 4)
    uint16_t map_width;
    uint16_t map_height;
    uint16_t celestial_num;
    int16_t  sea_level_m;

    // 1バイト境界 (合計 520 Bytes: 8B + 256B + 256B)
    uint8_t  celestial_type;
    uint8_t  exotic_flag;
    uint8_t  use_fixed_states;
    uint8_t  verify_chokepoints;
    uint8_t  apply_geo_patches;
    uint8_t  apply_anchor_overrides;
    uint8_t  export_fixed_state_bins;
    uint8_t  export_usb2;
    char     raw_dir[256];
    char     master_dir[256];
};
static_assert(sizeof(UniqueCelestialConfigST) == 552, "UniqueCelestialConfigST must be strictly 552 bytes");

// 決定論的地形差分パッチレコード (24 Bytes / 4B -> 2B -> 1B 降順自然アライメント・パディング 0)
struct UniqueGeoPatchRecordST {
    // 4バイト境界 (合計 4 Bytes)
    int32_t  elev_value_m;

    // 2バイト境界 (合計 12 Bytes: 2B * 6)
    uint16_t col_start;
    uint16_t row_start;
    uint16_t col_end;
    uint16_t row_end;
    uint16_t radius_cells;
    int16_t  elev_delta_m;

    // 1バイト境界 (合計 8 Bytes: 1B * 8)
    uint8_t  patch_op;
    uint8_t  shape_kind;
    uint8_t  condition_kind;
    uint8_t  biome_id;
    uint8_t  river_mask;
    uint8_t  reserved_u8[3];
};
static_assert(sizeof(UniqueGeoPatchRecordST) == 24, "UniqueGeoPatchRecordST must be strictly 24 bytes");

// ステート/アンカー・境界ゲート特別構造物予約レコード (32 Bytes / 4B -> 2B -> 1B 降順自然アライメント・パディング 0)
struct UniqueAnchorOverrideST {
    // 4バイト境界 (合計 12 Bytes: 4B * 3)
    float    target_u;
    float    target_v;
    uint32_t custom_param;

    // 2バイト境界 (合計 12 Bytes: 2B * 6)
    uint16_t target_state_id;
    uint16_t target_portal_id;
    uint16_t col;
    uint16_t row;
    uint16_t urban_preset_id;
    uint16_t reserved_u16;

    // 1バイト境界 (合計 8 Bytes: 1B * 8)
    uint8_t  target_kind;
    uint8_t  structure_kind;
    uint8_t  priority;
    uint8_t  is_validated;
    uint8_t  reserved_u8[4];
};
static_assert(sizeof(UniqueAnchorOverrideST) == 32, "UniqueAnchorOverrideST must be strictly 32 bytes");

// Blender bmesh 頂点単位スカルプト仕様レコード (32 Bytes / 4B -> 1B 降順自然アライメント・パディング 0)
struct UniqueVertexSculptRecordST {
    // 4バイト境界 (合計 28 Bytes: 4B * 7)
    float    lon_deg;
    float    lat_deg;
    float    radius_deg;
    float    target_elev_m;
    float    max_slope_deg;
    float    strength;
    uint32_t iterations;

    // 1バイト境界 (合計 4 Bytes: 1B * 4)
    uint8_t  op_kind;
    uint8_t  domain_mask;   // 0=All, 1=LandOnly, 2=SeaOnly, 3=CoastalLand
    uint8_t  preserve_peaks;
    uint8_t  reserved_u8;
};
static_assert(sizeof(UniqueVertexSculptRecordST) == 32, "UniqueVertexSculptRecordST must be strictly 32 bytes");

// U_system 定量評価・検証メトリクス構造体 (120 Bytes / 8B -> 4B -> 2B -> 1B 降順自然アライメント・パディング 0)
struct UniqueCelestialMetricsST {
    // 8バイト境界 (合計 16 Bytes: 8B * 2)
    uint64_t total_cells;
    uint64_t usb2_bin_bytes;

    // 4バイト境界 (合計 92 Bytes: 4B * 23)
    uint32_t land_cells;
    uint32_t sea_cells;
    uint32_t river_cells;
    uint32_t river_edges;
    uint32_t chokepoint_pass_mask;
    uint32_t chokepoint_fail_mask;
    uint32_t chokepoints_checked;
    uint32_t chokepoints_passed;
    uint32_t patches_applied;
    uint32_t anchors_validated;
    uint32_t fixed_state_count;
    uint32_t fixed_edge_count;
    uint32_t fixed_mix_errors;
    uint32_t fixed_disconnected_states;
    uint32_t usb2_field_bytes;
    uint32_t usb2_state_count;
    uint32_t usb2_portal_count;
    uint32_t usb2_overrides_applied;
    uint32_t sculpt_records_applied;
    uint32_t lod_tris_after;
    uint32_t elapsed_ms;
    int32_t  elev_min_m;
    int32_t  elev_max_m;

    // 2バイト境界 (合計 4 Bytes: 2B * 2)
    uint16_t grid_width;
    uint16_t grid_height;

    // 1バイト境界 (合計 8 Bytes: 1B * 8)
    uint8_t  diag_code;
    uint8_t  raw_loaded_ok;
    uint8_t  fixed_states_loaded;
    uint8_t  fixed_bins_exported;
    uint8_t  usb2_exported;
    uint8_t  usb2_roundtrip_ok;
    uint8_t  reserved_u8[2];
};
static_assert(sizeof(UniqueCelestialMetricsST) == 120, "UniqueCelestialMetricsST must be strictly 120 bytes");

// 非所有ワークスペースビュー (U_system ゼロヒープ契約: 全配列を呼出元が確保)
struct UniqueCelestialWorkspaceST {
    int16_t*                elev_m;
    uint8_t*                biome_id;
    uint8_t*                river_edges;
    uint16_t*               fixed_cell_states;
    uint16_t*               compiled_sector_states;
    const UniqueGeoPatchRecordST* patches;
    UniqueAnchorOverrideST* anchors;
    void*                   compiled_state_records; // StateRecordST* (capacity = max_states)
    void*                   compiled_state_edges;   // StateEdgeST*   (capacity = max_edges)
    uint32_t*               bfs_queue_u32;          // capacity >= total_cells
    uint32_t*               bfs_stamp_u32;          // capacity >= total_cells
    uint8_t*                scratch_u8;             // capacity >= total_cells
    uint32_t                cell_capacity;
    uint32_t                max_state_records;
    uint32_t                max_state_edges;
    uint32_t                reserved_u32;
};

#endif // PUB_UNIQUE_CELESTIAL_10_HPP
