// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef PUB_BLENDER_PIPELINE_HPP
#define PUB_BLENDER_PIPELINE_HPP

#include <cstdint>

// -----------------------------------------------------------------------------
// 【目的】
// C++側 C_system (01_SYS_process_runner および 01_FB〜04_FB) から外部Blender実行環境
// (app/blender/blender.exe) を操作し、B_system出力資産 (hex_grid_coords.bin /
// planet_coords.bin / planet_texture.webp) と金型GLB (hex_unit.glb / hex_block_10x10.glb)
// に基づく連続板メッシュ構築・中心頂点生標高変位・WebP PBRマテリアル直結・
// ジオラマ台座ソリッド化・検証PNG/本番GLB出力を制御する構造体と診断コードを定義する。
//
// 【責務】
// 1. プロセス実行設定、金型バッチ設定、進行段階、出力要求を単一構造体へ集約する。
// 2. 降順自然アライメント (4B -> 2B -> 1B) を厳格に順守し、パディングギャップを0に維持する。
// 3. 廃止された海面Decimate角度や監査JSON生成・プローブ実行の古いメンバを持たない。
// -----------------------------------------------------------------------------

// C_system パイプライン到達段階 (01_SYS_process_runner 準拠)
enum BlenderHandshakeStage : uint8_t {
    BLD_STAGE_NONE             = 0, // 未実行
    BLD_STAGE_ASSETS_VALIDATED = 1, // Phase 01: Blender実行ファイル・金型GLB・B_system出力資産検証完了
    BLD_STAGE_SCRIPT_EMITTED   = 2, // Phase 02: 01_FB〜04_FB 直列結合スクリプト書き出し完了
    BLD_STAGE_PROCESS_FINISHED = 3, // Phase 03: 外部Blenderサブプロセス実行完了
    BLD_STAGE_OUTPUT_VERIFIED  = 4  // Phase 04: 検証用PNG / 本番GLB 成果物生成検証完了
};

// Blenderパイプライン実行制御レコード (32 Bytes / 降順自然アライメント完全一致)
struct BlenderPipelineConfigST {
    // 4バイト境界 (合計 12 Bytes: 4B * 3)
    uint32_t timeout_limit_ms;                 // プロセス強制遮断タイムアウト閾値 (ms, 0=無制限)
    uint32_t exec_elapsed_time_ms;             // プロセス実処理所要時間 (ms)
    uint32_t planet_seed;                      // 生成対象惑星シード値 (GLB命名・再現性照合用)

    // 2バイト境界 (合計 12 Bytes: 2B * 6)
    uint16_t map_width;                        // 横方向セル数 W (= N = round(planet_scale * 360))
    uint16_t map_height;                       // 縦方向セル数 H (= N = round(planet_scale * 360))
    uint16_t merge_distance_mm;                // 境界頂点結合閾値 (mm: 500 = 0.5m, < 1000mm)
    uint16_t block_batch_size;                 // ブロック金型一括配置バッチサイズ (例: 64)
    uint16_t exit_code;                        // OSプロセス終了コード (0: 正常終了)
    uint16_t reserved_u16;                     // アライメント調整用予約領域 (0固定)

    // 1バイト境界 (合計 8 Bytes: 1B * 8)
    uint8_t  celestial_type;                   // 天体クラスID (1〜16)
    uint8_t  handshake_stage;                  // 到達完了段階 (BlenderHandshakeStage)
    uint8_t  flag_use_hex_block_mold;          // 10×10ブロック金型 (hex_block_10x10.glb) 優先使用フラグ (1: 有効)
    uint8_t  flag_keep_blender_open;           // GUI起動維持フラグ (1: 3Dビュー表示維持, 0: ヘッドレス即時終了)
    uint8_t  flag_export_verification_images;  // 検証用俯瞰PNG出力フラグ (1: 出力)
    uint8_t  flag_export_final_glb;            // 本番GLB出力フラグ (1: GLBエクスポート実行)
    uint8_t  flag_handshake_verified;          // 成果物生成検証パスフラグ (1: 合格, 0: 未検証/失敗)
    uint8_t  pipeline_diag_code;               // パイプライン診断コード (BlenderPipelineDiagCode)
};
static_assert(sizeof(BlenderPipelineConfigST) == 32, "BlenderPipelineConfigST must be strictly 32 bytes");

// Blenderパイプライン診断コード定義 (01_SYS_process_runner 準拠)
enum BlenderPipelineDiagCode : uint8_t {
    PASS_BLD_PIPELINE_SUCCESS         = 0, // 全行程正常完了
    FAIL_BLD_BINARY_NOT_FOUND         = 1, // blender.exe または必須金型GLB物理不在
    FAIL_BLD_INPUT_ASSET_MISSING      = 2, // B_system出力資産 (bin / webp) 不在または0バイト
    FAIL_BLD_TERRAIN_SCRIPT_GEN_ERROR = 3, // 地形構築スクリプト生成・書き出し失敗
    FAIL_BLD_PROCESS_CRASH            = 4, // Blenderサブプロセス異常終了
    FAIL_BLD_TIMEOUT_EXCEEDED         = 5, // 許容実行時間超過
    FAIL_BLD_OUTPUT_VERIFY_ERROR      = 6  // 期待出力成果物 (PNG / GLB) 生成検証失敗
};

#endif // PUB_BLENDER_PIPELINE_HPP
