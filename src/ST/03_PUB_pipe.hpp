// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef PUB_PIPE_03_HPP
#define PUB_PIPE_03_HPP

#include "01_PUB_celestial_biome.hpp"

// =============================================================================
// システム間データ受け渡し用 汎用構造体 (40 Bytes / 降順自然アライメント完全一致)
// main -> B_system (01_SYS_output_runner) -> C_system (01_SYS_process_runner)
// 間を橋渡しする制御ブリッジ (N = round(planet_scale * 360), W = H = N)
// =============================================================================
struct CelestialPipelineBridgeST {
    // 4バイト境界 (合計 20 Bytes: 4B * 5)
    float    planet_scale;                     // 天体半径比 (地球=1.000f, N = round(planet_scale * 360))
    uint32_t planet_seed;                      // 生成対象惑星シード値
    uint32_t timeout_limit_ms;                 // Blenderプロセス遮断タイムアウト (ms)
    uint32_t exec_elapsed_time_ms;             // Blender実処理所要時間 (ms)
    uint32_t total_cell_count;                 // 総セル数 (TOTAL_CELLS = map_width * map_height)

    // 2バイト境界 (合計 12 Bytes: 2B * 6)
    uint16_t map_width;                        // 横方向セル数 W (= N)
    uint16_t map_height;                       // 縦方向セル数 H (= N)
    uint16_t merge_distance_mm;                // Merge by Distance 結合閾値 (mm: 500 = 0.5m, < 1000mm)
    uint16_t block_batch_size;                 // ブロック金型一括配置バッチサイズ (例: 64)
    uint16_t exit_code;                        // プロセス終了コード (0: 正常)
    uint16_t reserved_u16;                     // アライメント調整用予約領域 (0固定)

    // 1バイト境界 (合計 8 Bytes: 1B * 8 -> パディング0Bで40B完全一致)
    uint8_t  celestial_type;                   // 天体クラスID (1〜16)
    uint8_t  flag_enable_exotic_singularity;   // 共通特異相有効化フラグ (0:通常星系, 1:パルサー/強磁場星系)
    uint8_t  flag_use_hex_block_mold;          // 10×10ブロック金型 (hex_block_10x10.glb) 使用フラグ (1:有効)
    uint8_t  flag_keep_blender_open;           // GUI起動維持フラグ (1: 表示維持, 0: ヘッドレス)
    uint8_t  flag_export_verification_images;  // 検証用俯瞰PNG出力フラグ (1: 出力)
    uint8_t  flag_export_final_glb;            // 本番GLB出力フラグ (1: GLBエクスポート実行)
    uint8_t  handshake_stage;                  // C_system到達段階 (BlenderHandshakeStage: 0〜4)
    uint8_t  pipeline_status_code;             // パイプライン診断コード (0: 正常完了)
};
static_assert(sizeof(CelestialPipelineBridgeST) == 40, "CelestialPipelineBridgeST must be strictly 40 bytes");

#endif // PUB_PIPE_03_HPP
