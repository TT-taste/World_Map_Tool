// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef B_SYSTEM_01_SYS_OUTPUT_RUNNER_HPP
#define B_SYSTEM_01_SYS_OUTPUT_RUNNER_HPP

// ============================================================================
// B_system 出力統括システムヘッダー: 01_SYS_output_runner
// 仕様書: src/B_system/02_SYS_docs/01_SYS_output_runner.md
// 責務:
//   - A_system に依存せず、ST/00 CelestialPhysicalFieldViewST のみを読み取り参照で受領
//   - フェーズ01: 盤面寸法・必須ポインタ・RGBA作業バッファ・SoA容量の事前境界検証
//   - フェーズ02: 02_FB_raw_binary_exporter による odd-q 6bit河川エッジ変換、
//                 RAWバイナリ4種出力および Read-Only ロック付与
//   - フェーズ03: 01_FB_celestial_texture_compositor による4相重層彩色・WebP出力統括
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "../ST/00_PUB_celestial_physics.hpp"
#include "../ST/01_PUB_celestial_biome.hpp"
#include "../ST/04_PUB_output_geometry.hpp"
#include "FB/01_FB_celestial_texture_compositor.hpp"
#include "FB/02_FB_raw_binary_exporter.hpp"
#include "FB/04_FB_terran_albedo_compositor.hpp"
#include "FB/05_FB_hycean_albedo_compositor.hpp"
#include "FB/06_FB_europa_albedo_compositor.hpp"
#include "FB/07_FB_titan_albedo_compositor.hpp"
#include "FB/08_FB_pluto_albedo_compositor.hpp"
#include "FB/09_FB_rogue_albedo_compositor.hpp"
#include "FB/10_FB_martian_albedo_compositor.hpp"
#include "FB/11_FB_mercurian_albedo_compositor.hpp"
#include "FB/12_FB_super_mercurian_albedo_compositor.hpp"
#include "FB/13_FB_lava_albedo_compositor.hpp"
#include "FB/14_FB_venusian_albedo_compositor.hpp"
#include "FB/15_FB_carbon_albedo_compositor.hpp"
#include "FB/16_FB_jovian_albedo_compositor.hpp"
#include "FB/17_FB_ultra_hot_jovian_albedo_compositor.hpp"
#include "FB/18_FB_uranian_albedo_compositor.hpp"
#include "FB/19_FB_chthonian_albedo_compositor.hpp"

// ----------------------------------------------------------------------------
// 出力統括 診断ステータスコード・実行レポート構造体
// ----------------------------------------------------------------------------

enum BSystemOutputDiagCode : uint8_t {
    PASS_BSYS_OUT_SUCCESS            = 0, // 全出力工程正常完了
    FAIL_BSYS_OUT_INVALID_DIMENSIONS = 1, // 盤面寸法不正 (0またはVP8L上限超過)
    FAIL_BSYS_OUT_NULL_PTR           = 2, // 必須入力配列または出力パス文字列がNULL/空
    FAIL_BSYS_OUT_RGBA_BUFFER_SIZE   = 3, // 事前確保済みRGBA作業バッファ容量不足
    FAIL_BSYS_OUT_SOA_CAPACITY       = 4, // 物理場ビュー保持セル数不足
    FAIL_BSYS_OUT_RAW_BIN_FAILED     = 5, // 02_FB_raw_binary_exporter 実行失敗
    FAIL_BSYS_OUT_TEX_COMP_FAILED    = 6  // 01_FB_celestial_texture_compositor 実行失敗
};

struct BSystemOutputReportST {
    RawBinExportReportST    raw_bin_report{};
    CelTexCompositeReportST tex_comp_report{};
    uint64_t                total_cells        = 0;
    uint16_t                width              = 0;
    uint16_t                height             = 0;
    uint8_t                 diag_code          = PASS_BSYS_OUT_SUCCESS;
    uint8_t                 raw_bin_diag_code  = PASS_RAW_BIN_SUCCESS;
    uint8_t                 tex_comp_diag_code = PASS_CEL_TEX_SUCCESS;
    uint8_t                 reserved_u8        = 0;
};

// ----------------------------------------------------------------------------
// 内部検証ヘルパー
// ----------------------------------------------------------------------------

inline bool bsys_is_valid_c_path_01_sys(const char* path) noexcept {
    return (path != nullptr) && (path[0] != '\0');
}

inline bool bsys_resolve_output_tex_dims_01_sys(
    uint16_t width,
    uint16_t height,
    uint8_t celestial_type,
    uint16_t tex_scale,
    uint16_t& out_tex_w,
    uint16_t& out_tex_h
) noexcept {
    (void)celestial_type;
    out_tex_w = 0U;
    out_tex_h = 0U;
    if (width == 0U || height == 0U || tex_scale == 0U) {
        return false;
    }

    // 平頂・行千鳥盤面の物理外接アスペクト比 (360x360 時 約 3.52126 : 1) に合わせた横長解像度を算定
    const double span_x_m =
        (static_cast<double>(width) + (1.0 / 6.0)) * static_cast<double>(HEX_GRID_STEP_X_M);
    const double span_y_m =
        (static_cast<double>(height) + 1.0) * static_cast<double>(HEX_GRID_STEP_Y_M);
    const double aspect = span_x_m / std::max(1.0, span_y_m);

    // 縦解像度を (H * tex_scale * 0.5) 基準 (360 x 12 -> 2160px) とし、横解像度を 7606px へ設定 (総画素 ~16.4M px)
    double raw_h = std::max(16.0, std::round(static_cast<double>(height) * static_cast<double>(tex_scale) * 0.5));
    double raw_w = std::max(16.0, std::round(raw_h * aspect));
    const double max_allowed = static_cast<double>(CEL_TEX_MAX_VP8L_DIM - 1U);
    if (raw_w > max_allowed || raw_h > max_allowed) {
        const double shrink = max_allowed / std::max(raw_w, raw_h);
        raw_w *= shrink;
        raw_h *= shrink;
    }

    uint32_t iw = static_cast<uint32_t>(std::lround(raw_w / 2.0)) * 2U;
    uint32_t ih = static_cast<uint32_t>(std::lround(raw_h / 2.0)) * 2U;
    iw = std::clamp<uint32_t>(iw, 16U, static_cast<uint32_t>(CEL_TEX_MAX_VP8L_DIM - 1U));
    ih = std::clamp<uint32_t>(ih, 16U, static_cast<uint32_t>(CEL_TEX_MAX_VP8L_DIM - 1U));
    out_tex_w = static_cast<uint16_t>(iw);
    out_tex_h = static_cast<uint16_t>(ih);
    return true;
}

// ----------------------------------------------------------------------------
// B_system 出力統括エントリーポイント: 01_SYS_output_runner
// ----------------------------------------------------------------------------

inline BSystemOutputDiagCode execute_output_runner_01_sys(
    uint16_t width,
    uint16_t height,
    uint8_t celestial_type,
    const RawBinHexGeometryST& hex_geom,
    const CelestialPhysicalFieldViewST& field,
    const CelTexConfigSheetST& tex_cfg,
    const CelTexBiomePaletteST& tex_palette,
    std::vector<uint8_t>& inout_river_edge_mask,
    std::vector<uint8_t>& inout_rgba_buffer,
    const CelestialIoOutputSheetST& io_sheet,
    BSystemOutputReportST* out_report = nullptr
) {
    BSystemOutputReportST local_report{};
    local_report.width  = width;
    local_report.height = height;

    auto finish_with = [&](BSystemOutputDiagCode code) noexcept -> BSystemOutputDiagCode {
        local_report.diag_code = static_cast<uint8_t>(code);
        if (out_report != nullptr) {
            *out_report = local_report;
        }
        return code;
    };

    // ========================================================================
    // フェーズ01: 入力データおよびバッファ事前検証 (Pre-flight Buffer Validation)
    // ========================================================================
    uint16_t tex_w = 0U;
    uint16_t tex_h = 0U;
    if (!bsys_resolve_output_tex_dims_01_sys(
            width, height, celestial_type, tex_cfg.tex_subpixel_scale, tex_w, tex_h)) {
        return finish_with(FAIL_BSYS_OUT_INVALID_DIMENSIONS);
    }
    const uint64_t tex_w_u64 = static_cast<uint64_t>(tex_w);
    const uint64_t tex_h_u64 = static_cast<uint64_t>(tex_h);

    const uint64_t total_cells_u64 =
        static_cast<uint64_t>(width) * static_cast<uint64_t>(height);
    const size_t total_cells = static_cast<size_t>(total_cells_u64);
    local_report.total_cells = total_cells_u64;

    if (field.elevation_m == nullptr || field.biome_id == nullptr ||
        field.temperature_u8 == nullptr || field.moisture_u8 == nullptr ||
        field.volcanic_u8 == nullptr || field.sublimation_u8 == nullptr ||
        field.slope_permille == nullptr || field.flow_accum == nullptr ||
        field.downslope_index == nullptr || field.downslope_dir == nullptr ||
        !bsys_is_valid_c_path_01_sys(io_sheet.hex_grid_coords_bin_path) ||
        !bsys_is_valid_c_path_01_sys(io_sheet.coords_bin_path) ||
        !bsys_is_valid_c_path_01_sys(io_sheet.biome_master_bin_path) ||
        !bsys_is_valid_c_path_01_sys(io_sheet.river_edges_bin_path) ||
        !bsys_is_valid_c_path_01_sys(io_sheet.planet_texture_webp_path)) {
        return finish_with(FAIL_BSYS_OUT_NULL_PTR);
    }

    if (static_cast<uint64_t>(field.total_cells) < total_cells_u64) {
        return finish_with(FAIL_BSYS_OUT_SOA_CAPACITY);
    }

    if (inout_river_edge_mask.size() < total_cells) {
        inout_river_edge_mask.assign(total_cells, 0U);
    }

    const size_t required_rgba_bytes =
        static_cast<size_t>(tex_w_u64 * tex_h_u64) * CEL_TEX_RGBA_STRIDE;
    if (inout_rgba_buffer.data() == nullptr ||
        inout_rgba_buffer.size() < required_rgba_bytes) {
        return finish_with(FAIL_BSYS_OUT_RGBA_BUFFER_SIZE);
    }

    // ========================================================================
    // フェーズ02: 河川エッジ変換 ＆ RAWバイナリ4種一括出力・ReadOnlyロック
    //             (全天体 A_system odd-q DAG -> odd-q 6bit対称変換)
    // ========================================================================
    build_oddq_river_edge_mask_02_fb(
        field,
        celestial_type,
        inout_river_edge_mask.data()
    );
    const RawBinExportDiagCode bin_rc = execute_raw_binary_exporter_02_fb(
        width,
        height,
        field.elevation_m,
        field.biome_id,
        inout_river_edge_mask.data(),
        hex_geom,
        io_sheet,
        &local_report.raw_bin_report
    );
    local_report.raw_bin_diag_code = static_cast<uint8_t>(bin_rc);
    if (bin_rc != PASS_RAW_BIN_SUCCESS) {
        return finish_with(FAIL_BSYS_OUT_RAW_BIN_FAILED);
    }

    // ========================================================================
    // フェーズ03: 重層彩色テクスチャ合成およびWebP出力統括 (Texture Dispatch)
    // ========================================================================
    CelTexDiagCode tex_rc = PASS_CEL_TEX_SUCCESS;
    if (celestial_type == 1U) {
        tex_rc = execute_terran_albedo_compositor_oddq_04_fb(
            width,
            height,
            tex_w,
            tex_h,
            field.elevation_m,
            field.biome_id,
            inout_river_edge_mask.data(),
            field,
            tex_cfg,
            tex_palette,
            inout_rgba_buffer,
            io_sheet.planet_texture_webp_path,
            &local_report.tex_comp_report
        );
    } else if (celestial_type == 2U) {
        tex_rc = execute_hycean_albedo_compositor_oddq_05_fb(
            width,
            height,
            tex_w,
            tex_h,
            field.elevation_m,
            field.biome_id,
            inout_river_edge_mask.data(),
            field,
            tex_cfg,
            tex_palette,
            inout_rgba_buffer,
            io_sheet.planet_texture_webp_path,
            &local_report.tex_comp_report
        );
    } else if (celestial_type == 3U) {
        tex_rc = execute_europa_albedo_compositor_oddq_06_fb(
            width,
            height,
            tex_w,
            tex_h,
            field.elevation_m,
            field.biome_id,
            inout_river_edge_mask.data(),
            field,
            tex_cfg,
            tex_palette,
            inout_rgba_buffer,
            io_sheet.planet_texture_webp_path,
            &local_report.tex_comp_report
        );
    } else if (celestial_type == 4U) {
        tex_rc = execute_titan_albedo_compositor_oddq_07_fb(
            width,
            height,
            tex_w,
            tex_h,
            field.elevation_m,
            field.biome_id,
            inout_river_edge_mask.data(),
            field,
            tex_cfg,
            tex_palette,
            inout_rgba_buffer,
            io_sheet.planet_texture_webp_path,
            &local_report.tex_comp_report
        );
    } else if (celestial_type == 5U) {
        tex_rc = execute_pluto_albedo_compositor_oddq_08_fb(
            width,
            height,
            tex_w,
            tex_h,
            field.elevation_m,
            field.biome_id,
            inout_river_edge_mask.data(),
            field,
            tex_cfg,
            tex_palette,
            inout_rgba_buffer,
            io_sheet.planet_texture_webp_path,
            &local_report.tex_comp_report
        );
    } else if (celestial_type == 6U) {
        tex_rc = execute_rogue_albedo_compositor_oddq_09_fb(
            width,
            height,
            tex_w,
            tex_h,
            field.elevation_m,
            field.biome_id,
            inout_river_edge_mask.data(),
            field,
            tex_cfg,
            tex_palette,
            inout_rgba_buffer,
            io_sheet.planet_texture_webp_path,
            &local_report.tex_comp_report
        );
    } else if (celestial_type == 7U) {
        tex_rc = execute_martian_albedo_compositor_oddq_10_fb(
            width,
            height,
            tex_w,
            tex_h,
            field.elevation_m,
            field.biome_id,
            inout_river_edge_mask.data(),
            field,
            tex_cfg,
            tex_palette,
            inout_rgba_buffer,
            io_sheet.planet_texture_webp_path,
            &local_report.tex_comp_report
        );
    } else if (celestial_type == 8U) {
        tex_rc = execute_mercurian_albedo_compositor_oddq_11_fb(
            width,
            height,
            tex_w,
            tex_h,
            field.elevation_m,
            field.biome_id,
            inout_river_edge_mask.data(),
            field,
            tex_cfg,
            tex_palette,
            inout_rgba_buffer,
            io_sheet.planet_texture_webp_path,
            &local_report.tex_comp_report
        );
    } else if (celestial_type == 9U) {
        tex_rc = execute_super_mercurian_albedo_compositor_oddq_12_fb(
            width,
            height,
            tex_w,
            tex_h,
            field.elevation_m,
            field.biome_id,
            inout_river_edge_mask.data(),
            field,
            tex_cfg,
            tex_palette,
            inout_rgba_buffer,
            io_sheet.planet_texture_webp_path,
            &local_report.tex_comp_report
        );
    } else if (celestial_type == 10U) {
        tex_rc = execute_lava_albedo_compositor_oddq_13_fb(
            width,
            height,
            tex_w,
            tex_h,
            field.elevation_m,
            field.biome_id,
            inout_river_edge_mask.data(),
            field,
            tex_cfg,
            tex_palette,
            inout_rgba_buffer,
            io_sheet.planet_texture_webp_path,
            &local_report.tex_comp_report
        );
    } else if (celestial_type == 11U) {
        tex_rc = execute_venusian_albedo_compositor_oddq_14_fb(
            width,
            height,
            tex_w,
            tex_h,
            field.elevation_m,
            field.biome_id,
            inout_river_edge_mask.data(),
            field,
            tex_cfg,
            tex_palette,
            inout_rgba_buffer,
            io_sheet.planet_texture_webp_path,
            &local_report.tex_comp_report
        );
    } else if (celestial_type == 12U) {
        tex_rc = execute_carbon_albedo_compositor_oddq_15_fb(
            width,
            height,
            tex_w,
            tex_h,
            field.elevation_m,
            field.biome_id,
            inout_river_edge_mask.data(),
            field,
            tex_cfg,
            tex_palette,
            inout_rgba_buffer,
            io_sheet.planet_texture_webp_path,
            &local_report.tex_comp_report
        );
    } else if (celestial_type == 13U) {
        tex_rc = execute_jovian_albedo_compositor_oddq_16_fb(
            width,
            height,
            tex_w,
            tex_h,
            field.elevation_m,
            field.biome_id,
            inout_river_edge_mask.data(),
            field,
            tex_cfg,
            tex_palette,
            inout_rgba_buffer,
            io_sheet.planet_texture_webp_path,
            &local_report.tex_comp_report
        );
    } else if (celestial_type == 14U) {
        tex_rc = execute_ultra_hot_jovian_albedo_compositor_oddq_17_fb(
            width,
            height,
            tex_w,
            tex_h,
            field.elevation_m,
            field.biome_id,
            inout_river_edge_mask.data(),
            field,
            tex_cfg,
            tex_palette,
            inout_rgba_buffer,
            io_sheet.planet_texture_webp_path,
            &local_report.tex_comp_report
        );
    } else if (celestial_type == 15U) {
        tex_rc = execute_uranian_albedo_compositor_oddq_18_fb(
            width,
            height,
            tex_w,
            tex_h,
            field.elevation_m,
            field.biome_id,
            inout_river_edge_mask.data(),
            field,
            tex_cfg,
            tex_palette,
            inout_rgba_buffer,
            io_sheet.planet_texture_webp_path,
            &local_report.tex_comp_report
        );
    } else if (celestial_type == 16U) {
        tex_rc = execute_chthonian_albedo_compositor_oddq_19_fb(
            width,
            height,
            tex_w,
            tex_h,
            field.elevation_m,
            field.biome_id,
            inout_river_edge_mask.data(),
            field,
            tex_cfg,
            tex_palette,
            inout_rgba_buffer,
            io_sheet.planet_texture_webp_path,
            &local_report.tex_comp_report
        );
    } else {
        tex_rc = execute_celestial_texture_compositor_01_fb(
            width,
            height,
            field.elevation_m,
            field.biome_id,
            inout_river_edge_mask.data(),
            field,
            tex_cfg,
            tex_palette,
            inout_rgba_buffer,
            io_sheet.planet_texture_webp_path,
            &local_report.tex_comp_report
        );
    }
    local_report.tex_comp_diag_code = static_cast<uint8_t>(tex_rc);
    if (tex_rc != PASS_CEL_TEX_SUCCESS) {
        return finish_with(FAIL_BSYS_OUT_TEX_COMP_FAILED);
    }

    return finish_with(PASS_BSYS_OUT_SUCCESS);
}

// 標準幾何・標準カラーパレット・標準設定データシートを用いる簡易呼び出しオーバーロード
inline BSystemOutputDiagCode execute_output_runner_01_sys(
    uint16_t width,
    uint16_t height,
    uint8_t celestial_type,
    const CelestialPhysicalFieldViewST& field,
    std::vector<uint8_t>& inout_river_edge_mask,
    std::vector<uint8_t>& inout_rgba_buffer,
    const CelestialIoOutputSheetST& io_sheet = CelestialIoOutputSheetST{},
    BSystemOutputReportST* out_report = nullptr
) {
    const RawBinHexGeometryST  default_geom    = make_default_raw_bin_hex_geometry_02_fb();
    const CelTexConfigSheetST  default_tex_cfg = make_default_celestial_texture_config_01_fb();
    const CelTexBiomePaletteST default_palette =
        (celestial_type == 1U) ? make_terran_albedo_palette_04_fb()
      : (celestial_type == 2U) ? make_hycean_albedo_palette_05_fb()
      : (celestial_type == 3U) ? make_europa_albedo_palette_06_fb()
      : (celestial_type == 4U) ? make_titan_albedo_palette_07_fb()
      : (celestial_type == 5U) ? make_pluto_albedo_palette_08_fb()
      : (celestial_type == 6U) ? make_rogue_albedo_palette_09_fb()
      : (celestial_type == 7U) ? make_martian_albedo_palette_10_fb()
      : (celestial_type == 8U) ? make_mercurian_albedo_palette_11_fb()
      : (celestial_type == 9U) ? make_super_mercurian_albedo_palette_12_fb()
      : (celestial_type == 10U)? make_lava_albedo_palette_13_fb()
      : (celestial_type == 11U)? make_venusian_albedo_palette_14_fb()
      : (celestial_type == 12U)? make_carbon_albedo_palette_15_fb()
      : (celestial_type == 13U)? make_jovian_albedo_palette_16_fb()
      : (celestial_type == 14U)? make_ultra_hot_jovian_albedo_palette_17_fb()
      : (celestial_type == 15U)? make_uranian_albedo_palette_18_fb()
      : (celestial_type == 16U)? make_chthonian_albedo_palette_19_fb()
                               : make_default_celestial_texture_palette_01_fb();

    return execute_output_runner_01_sys(
        width,
        height,
        celestial_type,
        default_geom,
        field,
        default_tex_cfg,
        default_palette,
        inout_river_edge_mask,
        inout_rgba_buffer,
        io_sheet,
        out_report
    );
}

#endif // B_SYSTEM_01_SYS_OUTPUT_RUNNER_HPP
