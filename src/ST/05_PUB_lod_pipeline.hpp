// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef PUB_LOD_PIPELINE_05_HPP
#define PUB_LOD_PIPELINE_05_HPP

#include <cmath>
#include <cstdint>

// -----------------------------------------------------------------------------
// 【目的】
// 実寸大システム (A_system 〜 C_system: 1単位 = 1m) から完全分離された独立レイヤー
// E_system (ゲームエンジン・大量惑星VRAM載置向け純粋スケールダウン＆Draco圧縮層) の
// 制御契約構造体・診断コード・メトリクスレポート構造体および非線形スケール数理関数を定義する。
//
// 【責務】
// 1. 空間サイズ非線形スケールダウン (べき乗則: L_out(s) = U0 * s^alpha,
//    実効倍率 k(s) = L_out(s) / actual_width_m)、テクスチャ縮小上限、
//    縮小後俯瞰・クローズアップ検証画像出力、Draco圧縮設定を単一POD構造体へ集約する。
// 2. 降順自然アライメント (8B -> 4B -> 2B -> 1B) を厳守し、パディングギャップを0に維持する。
// 3. ポリゴン削減 (Decimate) は行わず、実寸メッシュのトポロジーを100%無改変で保持する。
// -----------------------------------------------------------------------------

enum LodPipelineStage : uint8_t {
    LOD_STAGE_NONE             = 0, // 未実行
    LOD_STAGE_INPUT_VALIDATED  = 1, // Phase 01: Blender実行ファイル・入力実寸GLB・パラメータ検証完了
    LOD_STAGE_SCRIPT_EMITTED   = 2, // Phase 02: 01_FB〜03_FB 直列結合スクリプト書き出し完了
    LOD_STAGE_PROCESS_FINISHED = 3, // Phase 03: 外部Blenderサブプロセス実行完了
    LOD_STAGE_OUTPUT_VERIFIED  = 4  // Phase 04: スケールダウン済みGLB・PNG・メトリクス検証完了
};

enum LodPipelineDiagCode : uint8_t {
    PASS_LOD_SUCCESS             = 0, // 全工程正常完了
    FAIL_LOD_BINARY_NOT_FOUND    = 1, // blender.exe 物理不在
    FAIL_LOD_INPUT_GLB_MISSING   = 2, // 入力実寸GLB不在または0バイト
    FAIL_LOD_INVALID_PARAMS      = 3, // パラメータ不整合 (scale / alpha / 解像度等)
    FAIL_LOD_SCRIPT_GEN_ERROR    = 4, // E_systemスクリプト生成・書き出し失敗
    FAIL_LOD_PROCESS_CRASH       = 5, // Blenderサブプロセス異常終了
    FAIL_LOD_TIMEOUT_EXCEEDED    = 6, // 許容実行時間超過
    FAIL_LOD_OUTPUT_VERIFY_ERROR = 7  // 出力LOD GLB / PNG / メトリクス検証失敗
};

// スケールダウン・境界保護ポリゴン削減変換パイプライン制御構造体 (68 Bytes / 降順自然アライメント完全一致)
struct LodPipelineConfigST {
    // 4バイト境界 (合計 44 Bytes: 4B * 11)
    float    planet_scale;               // 天体半径比 s (地球 = 1.0f)
    float    ref_earth_width_m;          // 地球基準実寸幅 L0 (m: 360*222000 + 37000 = 79,957,000.0f)
    float    target_earth_width_u;       // 地球基準目標3D幅 U0 (エンジン単位: 既定 200.0f)
    float    curve_alpha;                // 非線形減速カーブ指数 alpha in (0, 1) (既定 0.50f)
    float    decimate_planar_angle_deg;  // 平坦面統合角度目安 (度: 既定 1.0f)
    float    decimate_max_qem_error;     // 境界外QEM誤差許容上限 (正規化単位: 既定 0.05f)
    uint32_t timeout_limit_ms;           // プロセス強制遮断タイムアウト (ms: 既定 600000U)
    uint32_t exec_elapsed_time_ms;       // 実処理所要時間 (ms, 出力)
    uint32_t planet_seed;                // 対象惑星シード値
    uint32_t decimate_target_tris;       // 地形目標三角形数 (既定 155000U)
    uint32_t decimate_ocean_target_tris; // 海面目標三角形数 (0=境界維持下での最大圧縮)

    // 2バイト境界 (合計 8 Bytes: 2B * 4)
    uint16_t max_tex_dim_px;             // 埋め込みWebP長辺上限 (px: 既定 4096U)
    uint16_t map_width;                  // 論理グリッド幅 W
    uint16_t map_height;                 // 論理グリッド高 H
    uint16_t exit_code;                  // OSプロセス終了コード (出力)

    // 1バイト境界 (合計 16 Bytes: 1B * 16)
    uint8_t  celestial_type;             // 天体クラスID (1〜16)
    uint8_t  webp_quality;               // 縮小WebP品質 (1〜100, 既定 88)
    uint8_t  draco_compression_level;    // Draco圧縮レベル (0〜10, 既定 6)
    uint8_t  draco_pos_quant_bits;       // Draco頂点座標量子化ビット数 (既定 14)
    uint8_t  draco_normal_quant_bits;    // Draco法線量子化ビット数 (既定 10)
    uint8_t  draco_uv_quant_bits;        // Draco UV座標量子化ビット数 (既定 12)
    uint8_t  flag_enable_draco;          // Dracoメッシュ圧縮有効フラグ (既定 0: Godotネイティブ直読)
    uint8_t  flag_export_preview_png;    // スケールダウン後俯瞰PNG出力フラグ (1: 出力, 0: 省略)
    uint8_t  flag_export_closeup_png;    // スケールダウン後クローズアップPNG出力フラグ (1: 出力, 0: 省略)
    uint8_t  flag_export_metrics_txt;    // 変換前後比較メトリクスTXT出力フラグ (1: 出力)
    uint8_t  flag_enable_decimate;       // 境界保護ポリゴン削減有効フラグ (1: 有効, 0: 維持)
    uint8_t  flag_strip_ocean_skirt;     // 海面外周側面スカート削除フラグ (1: 完全単層シート化)
    uint8_t  flag_lock_f_borders;        // F_system 自然境界エッジ・頂点保護ロック (1: 有効)
    uint8_t  flag_lock_g_borders;        // G_system ステート国境エッジ・頂点保護ロック (1: 有効)
    uint8_t  stage;                      // 到達段階 (LodPipelineStage, 出力)
    uint8_t  diag_code;                  // 診断コード (LodPipelineDiagCode, 出力)
};
static_assert(sizeof(LodPipelineConfigST) == 68, "LodPipelineConfigST must be strictly 68 bytes");

// 変換前後比較・VRAM推定・境界保護監査メトリクス構造体 (168 Bytes / 降順自然アライメント完全一致)
struct LodMetricsReportST {
    // 8バイト境界 (合計 96 Bytes: 8B * 12)
    double   before_bbox_x;
    double   before_bbox_y;
    double   before_bbox_z;
    double   after_bbox_x;
    double   after_bbox_y;
    double   after_bbox_z;
    double   applied_scale_k;
    double   audit_max_locked_disp;
    uint64_t before_glb_bytes;
    uint64_t after_glb_bytes;
    uint64_t before_vram_est_bytes;
    uint64_t after_vram_est_bytes;

    // 4バイト境界 (合計 60 Bytes: 4B * 15)
    uint32_t before_verts;
    uint32_t before_tris;
    uint32_t after_verts;
    uint32_t after_tris;
    uint32_t before_ocean_tris;
    uint32_t after_ocean_tris;
    uint32_t audit_non_manifold_edges;
    uint32_t audit_boundary_edges;
    uint32_t audit_boundary_loops;
    uint32_t audit_duplicate_faces;
    uint32_t terrain_material_count;
    uint32_t audit_locked_verts;
    uint32_t audit_locked_edges;
    uint32_t ocean_skirt_faces_removed;
    uint32_t decimate_elapsed_ms;

    // 2バイト境界 (合計 8 Bytes: 2B * 4)
    uint16_t before_tex_w;
    uint16_t before_tex_h;
    uint16_t after_tex_w;
    uint16_t after_tex_h;

    // 1バイト境界 (合計 4 Bytes: 1B * 4)
    uint8_t  draco_verified;
    uint8_t  single_webp_verified;
    uint8_t  open_sheet_verified;
    uint8_t  diag_code;
};
static_assert(sizeof(LodMetricsReportST) == 168, "LodMetricsReportST must be strictly 168 bytes");

inline bool is_valid_lod_pipeline_params_st05(const LodPipelineConfigST& cfg) noexcept {
    return std::isfinite(cfg.planet_scale) && cfg.planet_scale > 0.0f &&
           std::isfinite(cfg.ref_earth_width_m) && cfg.ref_earth_width_m > 0.0f &&
           std::isfinite(cfg.target_earth_width_u) && cfg.target_earth_width_u > 0.0f &&
           std::isfinite(cfg.curve_alpha) && cfg.curve_alpha > 0.0f && cfg.curve_alpha < 1.0f &&
           std::isfinite(cfg.decimate_planar_angle_deg) && cfg.decimate_planar_angle_deg >= 0.0f &&
           std::isfinite(cfg.decimate_max_qem_error) && cfg.decimate_max_qem_error >= 0.0f &&
           cfg.max_tex_dim_px >= 16U &&
           cfg.webp_quality >= 1U && cfg.webp_quality <= 100U &&
           cfg.draco_compression_level <= 10U;
}

// 非線形スケール出力目標3D幅: L_out(s) = U0 * s^alpha
inline double compute_lod_target_width_u_st05(const LodPipelineConfigST& cfg) noexcept {
    if (!is_valid_lod_pipeline_params_st05(cfg)) {
        return 0.0;
    }
    const double s     = static_cast<double>(cfg.planet_scale);
    const double u0    = static_cast<double>(cfg.target_earth_width_u);
    const double alpha = static_cast<double>(cfg.curve_alpha);
    return u0 * std::pow(s, alpha);
}

// 地球実寸基準に対する理論非線形倍率: k_ref(s) = (U0 / L0) * s^(alpha - 1)
inline double compute_lod_scale_factor_st05(const LodPipelineConfigST& cfg) noexcept {
    if (!is_valid_lod_pipeline_params_st05(cfg)) {
        return 0.0;
    }
    const double s     = static_cast<double>(cfg.planet_scale);
    const double l0    = static_cast<double>(cfg.ref_earth_width_m);
    const double u0    = static_cast<double>(cfg.target_earth_width_u);
    const double alpha = static_cast<double>(cfg.curve_alpha);
    const double k0    = u0 / l0;
    return k0 * std::pow(s, alpha - 1.0);
}

// 実測入力幅 actual_width_m を直接 L_out(s) へ正規化する非線形等方倍率 (大小逆転防止):
// k_eff = L_out(s) / actual_width_m
inline double compute_lod_scale_factor_for_width_st05(
    const LodPipelineConfigST& cfg,
    double actual_width_m
) noexcept {
    if (!std::isfinite(actual_width_m) || actual_width_m <= 0.0) {
        return compute_lod_scale_factor_st05(cfg);
    }
    const double target_u = compute_lod_target_width_u_st05(cfg);
    return (target_u > 0.0) ? (target_u / actual_width_m) : 0.0;
}

#endif // PUB_LOD_PIPELINE_05_HPP
