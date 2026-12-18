// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef PUB_GLB_MOD_PATCHER_11_HPP
#define PUB_GLB_MOD_PATCHER_11_HPP

#include <cstdint>

// -----------------------------------------------------------------------------
// 【目的】
// M_system（GLB 非3Dメタデータ抽出・改変・上書き移植システム）の共有データ契約を定義する。
// 編集前 GLB から Chunk 0 JSON の asset.extras・ノード extras・補助画像
// （Tex_State_ID_Map 等）・Chunk 2 以降の独自バイナリチャンクを抽出/編集/移植し、
// 人間および AI エージェントが同一インターフェースで安全・冪等に運用できるようにする。
//
// 【責務】
// 1. 全 POD 構造体で 8B -> 4B -> 2B -> 1B 降順自然アライメント・パディング 0 バイトを厳守し、
//    static_assert でバイナリレイアウト不変性を保証する。
// 2. 分類済み診断コード（終了コード直結）および設定/集計構造体を固定する。
// -----------------------------------------------------------------------------

inline constexpr uint32_t GLB_MOD_MAGIC_U32            = 0x46546C67U; // "glTF"
inline constexpr uint32_t GLB_MOD_VERSION_U32          = 2U;
inline constexpr uint32_t GLB_MOD_CHUNK_JSON_U32       = 0x4E4F534AU; // "JSON"
inline constexpr uint32_t GLB_MOD_CHUNK_BIN_U32        = 0x004E4942U; // "BIN\0"
inline constexpr uint32_t GLB_MOD_MANIFEST_VERSION_U32 = 1U;

enum GlbModCommandKind : uint8_t {
    GLB_MOD_CMD_NONE    = 0U,
    GLB_MOD_CMD_EXTRACT = 1U,
    GLB_MOD_CMD_INJECT  = 2U,
    GLB_MOD_CMD_INSPECT = 3U
};

enum GlbModDiagCode : uint8_t {
    PASS_GLB_MOD_SUCCESS          = 0U,
    FAIL_GLB_MOD_INVALID_ARGS     = 1U,
    FAIL_GLB_MOD_IO_ERROR         = 2U,
    FAIL_GLB_MOD_GLB_CORRUPT      = 3U,
    FAIL_GLB_MOD_JSON_SYNTAX      = 4U,
    FAIL_GLB_MOD_BUNDLE_MISSING   = 5U,
    FAIL_GLB_MOD_INJECT_ERROR     = 6U,
    FAIL_GLB_MOD_ROUNDTRIP_FAILED = 7U
};

// GLB チャンクサマリ POD 構造体 (32 Bytes / 8B -> 4B -> 1B 降順自然アライメント・パディング 0)
struct GlbModChunkSummaryST {
    // 8バイト境界 (合計 16 Bytes: 8B * 2)
    uint64_t fnv1a64_hash;
    uint64_t byte_offset;

    // 4バイト境界 (合計 12 Bytes: 4B * 3)
    uint32_t chunk_index;
    uint32_t chunk_type;
    uint32_t byte_length;

    // 1バイト境界 (合計 4 Bytes: 1B * 4)
    uint8_t  is_aligned_4b;
    uint8_t  is_custom_chunk;
    uint8_t  reserved_u8[2];
};
static_assert(sizeof(GlbModChunkSummaryST) == 32, "GlbModChunkSummaryST must be strictly 32 bytes");

// 3D メッシュ・UV 指紋 POD 構造体 (40 Bytes / 8B -> 4B -> 1B 降順自然アライメント・パディング 0)
struct GlbModMeshFingerprintST {
    // 8バイト境界 (合計 16 Bytes: 8B * 2)
    uint64_t total_vertex_count;
    uint64_t total_index_count;

    // 4バイト境界 (合計 20 Bytes: 4B * 5)
    uint32_t mesh_count;
    uint32_t primitive_count;
    uint32_t node_count;
    uint32_t texcoord_primitive_count;
    uint32_t draco_primitive_count;

    // 1バイト境界 (合計 4 Bytes: 1B * 4)
    uint8_t  has_draco_extension;
    uint8_t  has_texcoord_0;
    uint8_t  reserved_u8[2];
};
static_assert(sizeof(GlbModMeshFingerprintST) == 40, "GlbModMeshFingerprintST must be strictly 40 bytes");

// M_system 実行設定 POD 構造体 (1040 Bytes / 4B -> 1B 降順自然アライメント・パディング 0)
struct GlbModConfigST {
    // 4バイト境界 (合計 8 Bytes: 4B * 2)
    uint32_t flags;
    uint32_t reserved_u32;

    // 1バイト境界 (合計 1032 Bytes: 8B + 256B * 4)
    uint8_t  command_kind;
    uint8_t  dry_run;
    uint8_t  merge_asset_extras;
    uint8_t  verify_roundtrip;
    uint8_t  reserved_u8[4];
    char     input_glb_path[256];
    char     bundle_dir_path[256];
    char     output_glb_path[256];
    char     json_report_path[256];
};
static_assert(sizeof(GlbModConfigST) == 1040, "GlbModConfigST must be strictly 1040 bytes");

// M_system 定量評価・結果集計 POD 構造体 (112 Bytes / 8B -> 4B -> 1B 降順自然アライメント・パディング 0)
struct GlbModMetricsST {
    // 8バイト境界 (合計 32 Bytes: 8B * 4)
    uint64_t input_glb_bytes;
    uint64_t output_glb_bytes;
    uint64_t input_glb_fnv1a64;
    uint64_t output_glb_fnv1a64;

    // 4バイト境界 (合計 72 Bytes: 4B * 18)
    uint32_t input_chunk_count;
    uint32_t output_chunk_count;
    uint32_t custom_chunks_extracted;
    uint32_t custom_chunks_injected;
    uint32_t custom_chunks_replaced;
    uint32_t aux_images_extracted;
    uint32_t aux_images_injected;
    uint32_t aux_images_replaced;
    uint32_t node_extras_extracted;
    uint32_t node_extras_applied;
    uint32_t node_extras_missing;
    uint32_t items_skipped_apply_false;
    uint32_t warning_count;
    uint32_t elapsed_ms;
    uint32_t input_images_count;
    uint32_t output_images_count;
    uint32_t input_textures_count;
    uint32_t output_textures_count;

    // 1バイト境界 (合計 8 Bytes: 1B * 8)
    uint8_t  diag_code;
    uint8_t  asset_extras_extracted;
    uint8_t  asset_extras_applied;
    uint8_t  alignment_ok;
    uint8_t  draco_present;
    uint8_t  roundtrip_verified;
    uint8_t  geometry_diff_warning;
    uint8_t  dry_run_executed;
};
static_assert(sizeof(GlbModMetricsST) == 112, "GlbModMetricsST must be strictly 112 bytes");

#endif // PUB_GLB_MOD_PATCHER_11_HPP
