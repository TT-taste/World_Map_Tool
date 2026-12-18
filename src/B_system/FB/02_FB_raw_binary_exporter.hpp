// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef B_SYSTEM_FB_02_FB_RAW_BINARY_EXPORTER_HPP
#define B_SYSTEM_FB_02_FB_RAW_BINARY_EXPORTER_HPP

// ============================================================================
// B_system バイナリ出力機能ブロック: 02_FB_raw_binary_exporter
// 仕様書: src/B_system/01_FB_docs/02_FB_raw_binary_exporter.md
// 責務:
//   - 惑星スケール設定に基づく盤面論理解像度 (N = round(scale * 360), W=2N, H=N) 導出
//   - 六角形平面座標バイナリ (hex_grid_coords.bin) の行優先生成・出力
//   - 生標高バイナリ (planet_coords.bin) の海面クランプなし100%無加工出力
//   - バイオーム確定IDバイナリ (planet_biome_master.bin) の出力およびOSレベル読み取り専用ロック付与
//   - 河川エッジマスクバイナリ (planet_river_edges.bin) の出力 (指定時)
// ============================================================================

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <system_error>

#ifdef _WIN32
#include <io.h>
#include <sys/stat.h>
#else
#include <sys/stat.h>
#endif

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/04_PUB_output_geometry.hpp"

// ----------------------------------------------------------------------------
// 診断コード・データシート・設定構造体
// ----------------------------------------------------------------------------

enum RawBinExportDiagCode : uint8_t {
    PASS_RAW_BIN_SUCCESS             = 0,
    FAIL_RAW_BIN_NULL_PTR            = 1,
    FAIL_RAW_BIN_INVALID_DIMENSIONS  = 2,
    FAIL_RAW_BIN_INVALID_GEOMETRY    = 3,
    FAIL_RAW_BIN_INVALID_SCALE_PARAM = 4,
    FAIL_RAW_BIN_DIR_CREATE_ERROR    = 5,
    FAIL_RAW_BIN_FILE_OPEN_ERROR     = 6,
    FAIL_RAW_BIN_FILE_WRITE_ERROR    = 7,
    FAIL_RAW_BIN_READONLY_LOCK_ERROR = 8
};

struct RawBinScaleParamST {
    float   planet_scale     = 1.0f;
    int32_t scale_multiplier = HEX_SCALE_MULTIPLIER;
};

struct RawBinHexGeometryST {
    int32_t col_step_x_m        = HEX_GRID_STEP_X_M;
    int32_t row_step_y_m        = HEX_GRID_STEP_Y_M;
    int32_t odd_row_offset_x_m  = HEX_GRID_ODD_ROW_OFFSET_X_M;
};

struct RawBinExportReportST {
    uint64_t hex_coords_bytes   = 0;
    uint64_t elevation_bytes    = 0;
    uint64_t biome_master_bytes = 0;
    uint64_t river_edges_bytes  = 0;
    uint16_t resolved_width     = 0;
    uint16_t resolved_height    = 0;
    uint8_t  biome_readonly_ok  = 0;
    uint8_t  diag_code          = PASS_RAW_BIN_SUCCESS;
};

// ----------------------------------------------------------------------------
// 内部定数・純粋ヘルパー関数群 (ヘッダーオンリー inline 実装)
// ----------------------------------------------------------------------------

inline constexpr size_t RAW_BIN_STREAM_CHUNK_ELEMS = 1024U;
inline constexpr uint16_t RAW_BIN_MAX_UINT16_HALF  = std::numeric_limits<uint16_t>::max() / 2U;

// odd-q 6近傍インデクサ (ST/04 単一の正へ委譲)
inline int32_t bsys_oddq_neighbor_02_fb(int32_t col, int32_t row, int32_t dir, int32_t width, int32_t height) noexcept {
    return hex_oddq_neighbor_index_st04(col, row, dir, width, height);
}

inline bool is_polar_ice_biome_02_fb(uint8_t celestial_type, uint8_t raw_biome_id) noexcept {
    const uint8_t b = raw_biome_id & 0x7FU;
    if (celestial_type == 1U) {
        return (b == 12U || b == 13U); // Terran 極地氷床 / 極地海氷
    }
    if (celestial_type == 2U) {
        return (b == 20U);             // Hycean 夜側永久凍結氷殻 / 流氷
    }
    return false;
}

inline bool is_river_bearing_celestial_02_fb(uint8_t celestial_type) noexcept {
    switch (celestial_type) {
        case 1:  // Terran
        case 2:  // Hycean
        case 4:  // Titan
        case 6:  // Rogue
        case 7:  // Martian (Ancient Outflow)
        case 10: // Lava (Silicate Magma Canali)
        case 11: // Venusian (Thermal Canali)
        case 12: // Carbon (Hydrocarbon Fluvial)
            return true;
        default:
            return false;
    }
}

// 連続水理物理場 (flow_accum, downslope_index) から 100%双方向対称 odd-q 6bit河川エッジマスクを構築
inline void build_oddq_river_edge_mask_02_fb(
    const CelestialPhysicalFieldViewST& field,
    uint8_t celestial_type,
    uint8_t* out_river_edge_mask
) noexcept {
    if (out_river_edge_mask == nullptr || field.width == 0U || field.height == 0U) {
        return;
    }

    const int32_t w = static_cast<int32_t>(field.width);
    const int32_t h = static_cast<int32_t>(field.height);
    const size_t total = static_cast<size_t>(w) * static_cast<size_t>(h);

    for (size_t i = 0; i < total; ++i) {
        out_river_edge_mask[i] = 0U;
    }

    if (!is_river_bearing_celestial_02_fb(celestial_type)) {
        return;
    }
    if (field.elevation_m == nullptr || field.flow_accum == nullptr || field.downslope_index == nullptr) {
        return;
    }

    const auto connect_oddq_edge = [w, h, out_river_edge_mask](size_t u, int32_t v) noexcept -> bool {
        const int32_t uc = static_cast<int32_t>(u % static_cast<size_t>(w));
        const int32_t ur = static_cast<int32_t>(u / static_cast<size_t>(w));
        int32_t d_uv = -1;
        for (int32_t d = 0; d < 6; ++d) {
            if (bsys_oddq_neighbor_02_fb(uc, ur, d, w, h) == v) {
                d_uv = d;
                break;
            }
        }
        if (d_uv < 0) {
            return false;
        }
        const int32_t vr = v / w;
        const int32_t vc = v % w;
        int32_t opp_d = hex_oddq_opposite_dir_st04(d_uv);
        if (bsys_oddq_neighbor_02_fb(vc, vr, opp_d, w, h) != static_cast<int32_t>(u)) {
            opp_d = -1;
            for (int32_t d2 = 0; d2 < 6; ++d2) {
                if (bsys_oddq_neighbor_02_fb(vc, vr, d2, w, h) == static_cast<int32_t>(u)) {
                    opp_d = d2;
                    break;
                }
            }
        }
        if (opp_d < 0) {
            return false;
        }
        out_river_edge_mask[u] |= static_cast<uint8_t>(1U << static_cast<uint32_t>(d_uv));
        out_river_edge_mask[static_cast<size_t>(v)] |= static_cast<uint8_t>(1U << static_cast<uint32_t>(opp_d));
        return true;
    };

    const auto is_oddq_adjacent = [w, h](int32_t a, int32_t b) noexcept -> bool {
        const int32_t ac = a % w;
        const int32_t ar = a / w;
        for (int32_t d = 0; d < 6; ++d) {
            if (bsys_oddq_neighbor_02_fb(ac, ar, d, w, h) == b) {
                return true;
            }
        }
        return false;
    };

    const float flow_min = std::max(1.0f, field.hydrology_flow_threshold);
    const int16_t base_z = field.hydrology_base_level_m;

    for (int32_t r = 0; r < h; ++r) {
        for (int32_t c = 0; c < w; ++c) {
            const size_t u = static_cast<size_t>(r) * static_cast<size_t>(w) + static_cast<size_t>(c);
            if (field.elevation_m[u] <= base_z || field.flow_accum[u] < flow_min) {
                continue;
            }
            if (field.biome_id != nullptr && is_polar_ice_biome_02_fb(celestial_type, field.biome_id[u])) {
                continue;
            }

            bool connected = false;
            const int32_t v = field.downslope_index[u];
            if (v >= 0 && static_cast<size_t>(v) < total && static_cast<size_t>(v) != u &&
                (field.biome_id == nullptr || !is_polar_ice_biome_02_fb(celestial_type, field.biome_id[static_cast<size_t>(v)]))) {
                // 1. A_system の球面最急流下先 v が odd-q 直接隣接なら直結
                connected = connect_oddq_edge(u, v);
                if (!connected) {
                    // 2. Moore-8 斜め流下等で odd-q 非直接隣接の場合は共通中間セル m を介して連続射影
                    int32_t best_m = -1;
                    int16_t best_m_z = 32700;
                    float   best_m_flow = -1.0f;
                    for (int32_t d = 0; d < 6; ++d) {
                        const int32_t m = bsys_oddq_neighbor_02_fb(c, r, d, w, h);
                        if (m < 0 || static_cast<size_t>(m) == u || m == v) {
                            continue;
                        }
                        if (field.biome_id != nullptr &&
                            is_polar_ice_biome_02_fb(celestial_type, field.biome_id[static_cast<size_t>(m)])) {
                            continue;
                        }
                        if (!is_oddq_adjacent(m, v)) {
                            continue;
                        }
                        const int16_t mz = field.elevation_m[static_cast<size_t>(m)];
                        const float   mf = field.flow_accum[static_cast<size_t>(m)];
                        if (mz < best_m_z || (mz == best_m_z && mf > best_m_flow)) {
                            best_m = m;
                            best_m_z = mz;
                            best_m_flow = mf;
                        }
                    }
                    if (best_m >= 0) {
                        const bool c1 = connect_oddq_edge(u, best_m);
                        const bool c2 = connect_oddq_edge(static_cast<size_t>(best_m), v);
                        connected = c1 || c2;
                    }
                }
            }

            if (!connected) {
                // 3. フォールバック: 非極氷の最低標高 (同値は高流量優先) odd-q 隣接セルへ射影
                int32_t best_nb = -1;
                int16_t best_nb_z = field.elevation_m[u];
                float   best_nb_flow = -1.0f;
                for (int32_t d = 0; d < 6; ++d) {
                    const int32_t nb = bsys_oddq_neighbor_02_fb(c, r, d, w, h);
                    if (nb < 0 || static_cast<size_t>(nb) == u) {
                        continue;
                    }
                    if (field.biome_id != nullptr &&
                        is_polar_ice_biome_02_fb(celestial_type, field.biome_id[static_cast<size_t>(nb)])) {
                        continue;
                    }
                    const int16_t nz = field.elevation_m[static_cast<size_t>(nb)];
                    const float   nf = field.flow_accum[static_cast<size_t>(nb)];
                    if (nz <= field.elevation_m[u] &&
                        (best_nb < 0 || nz < best_nb_z || (nz == best_nb_z && nf > best_nb_flow))) {
                        best_nb = nb;
                        best_nb_z = nz;
                        best_nb_flow = nf;
                    }
                }
                if (best_nb >= 0) {
                    (void)connect_oddq_edge(u, best_nb);
                }
            }
        }
    }
}

inline RawBinHexGeometryST make_default_raw_bin_hex_geometry_02_fb() noexcept {
    RawBinHexGeometryST geom{};
    geom.col_step_x_m       = HEX_GRID_STEP_X_M;
    geom.row_step_y_m       = HEX_GRID_STEP_Y_M;
    geom.odd_row_offset_x_m = HEX_GRID_ODD_ROW_OFFSET_X_M;
    return geom;
}

inline RawBinExportDiagCode derive_planet_grid_dimensions_02_fb(
    const RawBinScaleParamST& scale_param,
    uint16_t& out_width,
    uint16_t& out_height
) noexcept {
    out_width  = 0;
    out_height = 0;

    if (!std::isfinite(scale_param.planet_scale) ||
        scale_param.planet_scale <= 0.0f ||
        scale_param.scale_multiplier <= 0) {
        return FAIL_RAW_BIN_INVALID_SCALE_PARAM;
    }

    int32_t even_dim = 0;
    if (scale_param.scale_multiplier == HEX_SCALE_MULTIPLIER) {
        even_dim = compute_planet_grid_dim_st04(scale_param.planet_scale);
    } else {
        const double scaled_n = std::round(
            static_cast<double>(scale_param.planet_scale) *
            static_cast<double>(scale_param.scale_multiplier)
        );
        if (!std::isfinite(scaled_n) || scaled_n < 1.0) {
            return FAIL_RAW_BIN_INVALID_DIMENSIONS;
        }
        even_dim = std::clamp<int32_t>((static_cast<int32_t>(scaled_n) / 2) * 2, HEX_MIN_GRID_DIM, HEX_MAX_GRID_DIM);
    }

    const uint16_t n = static_cast<uint16_t>(even_dim);
    out_height = n;
    out_width  = n;
    return PASS_RAW_BIN_SUCCESS;
}

inline bool is_valid_c_path_02_fb(const char* path) noexcept {
    return (path != nullptr) && (path[0] != '\0');
}

inline RawBinExportDiagCode ensure_parent_directory_02_fb(const char* file_path) noexcept {
    if (!is_valid_c_path_02_fb(file_path)) {
        return FAIL_RAW_BIN_NULL_PTR;
    }
    std::error_code ec;
    const std::filesystem::path target_path(file_path);
    const std::filesystem::path parent_dir = target_path.parent_path();
    if (!parent_dir.empty() && !std::filesystem::exists(parent_dir, ec)) {
        if (!std::filesystem::create_directories(parent_dir, ec) && ec) {
            return FAIL_RAW_BIN_DIR_CREATE_ERROR;
        }
    }
    return PASS_RAW_BIN_SUCCESS;
}

inline bool set_file_readonly_state_02_fb(const char* file_path, bool enable_readonly) noexcept {
    if (!is_valid_c_path_02_fb(file_path)) {
        return false;
    }
#ifdef _WIN32
    const int mode = enable_readonly ? _S_IREAD : (_S_IREAD | _S_IWRITE);
    return (_chmod(file_path, mode) == 0);
#else
    const mode_t mode = enable_readonly ? (S_IRUSR | S_IRGRP | S_IROTH)
                                        : (S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH);
    return (chmod(file_path, mode) == 0);
#endif
}

template <typename ElemT>
inline RawBinExportDiagCode stream_array_to_binary_file_02_fb(
    const char* file_path,
    const ElemT* data,
    size_t elem_count,
    bool unlock_existing_before_write,
    uint64_t& out_bytes_written
) noexcept {
    out_bytes_written = 0;
    if (!is_valid_c_path_02_fb(file_path) || data == nullptr) {
        return FAIL_RAW_BIN_NULL_PTR;
    }

    const RawBinExportDiagCode dir_rc = ensure_parent_directory_02_fb(file_path);
    if (dir_rc != PASS_RAW_BIN_SUCCESS) {
        return dir_rc;
    }

    if (unlock_existing_before_write) {
        std::error_code ec;
        if (std::filesystem::exists(file_path, ec)) {
            (void)set_file_readonly_state_02_fb(file_path, false);
        }
    }

    std::FILE* fp = std::fopen(file_path, "wb");
    if (fp == nullptr) {
        return FAIL_RAW_BIN_FILE_OPEN_ERROR;
    }

    std::array<ElemT, RAW_BIN_STREAM_CHUNK_ELEMS> chunk_buf{};
    size_t offset = 0;
    while (offset < elem_count) {
        const size_t remaining = elem_count - offset;
        const size_t batch = (remaining < RAW_BIN_STREAM_CHUNK_ELEMS)
                                 ? remaining
                                 : RAW_BIN_STREAM_CHUNK_ELEMS;
        for (size_t i = 0; i < batch; ++i) {
            chunk_buf[i] = data[offset + i];
        }
        const size_t written = std::fwrite(chunk_buf.data(), sizeof(ElemT), batch, fp);
        if (written != batch) {
            (void)std::fclose(fp);
            return FAIL_RAW_BIN_FILE_WRITE_ERROR;
        }
        offset += batch;
    }

    if (std::fflush(fp) != 0) {
        (void)std::fclose(fp);
        return FAIL_RAW_BIN_FILE_WRITE_ERROR;
    }
    if (std::fclose(fp) != 0) {
        return FAIL_RAW_BIN_FILE_WRITE_ERROR;
    }

    out_bytes_written = static_cast<uint64_t>(elem_count) * static_cast<uint64_t>(sizeof(ElemT));
    return PASS_RAW_BIN_SUCCESS;
}

inline RawBinExportDiagCode stream_hex_grid_coords_02_fb(
    const char* file_path,
    uint16_t width,
    uint16_t height,
    const RawBinHexGeometryST& geom,
    uint64_t& out_bytes_written
) noexcept {
    out_bytes_written = 0;
    if (!is_valid_c_path_02_fb(file_path)) {
        return FAIL_RAW_BIN_NULL_PTR;
    }

    const RawBinExportDiagCode dir_rc = ensure_parent_directory_02_fb(file_path);
    if (dir_rc != PASS_RAW_BIN_SUCCESS) {
        return dir_rc;
    }

    std::FILE* fp = std::fopen(file_path, "wb");
    if (fp == nullptr) {
        return FAIL_RAW_BIN_FILE_OPEN_ERROR;
    }

    std::array<HexGridCoordST, RAW_BIN_STREAM_CHUNK_ELEMS> chunk_buf{};
    size_t chunk_len = 0;

    auto flush_chunk = [&]() noexcept -> bool {
        if (chunk_len == 0) {
            return true;
        }
        const size_t written = std::fwrite(
            chunk_buf.data(), sizeof(HexGridCoordST), chunk_len, fp
        );
        if (written != chunk_len) {
            return false;
        }
        out_bytes_written += static_cast<uint64_t>(chunk_len) * sizeof(HexGridCoordST);
        chunk_len = 0;
        return true;
    };

    // 行優先 (Row-Major: row=0 が北極側 +Y最大、row=height-1 が南極側 Y=0、奇数行で +X 千鳥)
    for (uint16_t row = 0; row < height; ++row) {
        const int32_t inv_row    = static_cast<int32_t>(height - 1U - row);
        const int32_t base_y     = inv_row * geom.row_step_y_m;
        const int32_t odd_offset = ((row & 1U) != 0U) ? geom.odd_row_offset_x_m : 0;
        for (uint16_t col = 0; col < width; ++col) {
            chunk_buf[chunk_len].pos_x = static_cast<int32_t>(col) * geom.col_step_x_m + odd_offset;
            chunk_buf[chunk_len].pos_y = base_y;
            ++chunk_len;
            if (chunk_len == RAW_BIN_STREAM_CHUNK_ELEMS) {
                if (!flush_chunk()) {
                    (void)std::fclose(fp);
                    return FAIL_RAW_BIN_FILE_WRITE_ERROR;
                }
            }
        }
    }

    if (!flush_chunk()) {
        (void)std::fclose(fp);
        return FAIL_RAW_BIN_FILE_WRITE_ERROR;
    }
    if (std::fflush(fp) != 0) {
        (void)std::fclose(fp);
        return FAIL_RAW_BIN_FILE_WRITE_ERROR;
    }
    if (std::fclose(fp) != 0) {
        return FAIL_RAW_BIN_FILE_WRITE_ERROR;
    }

    return PASS_RAW_BIN_SUCCESS;
}

// ----------------------------------------------------------------------------
// 機能ブロック エントリーポイント: 02_FB_raw_binary_exporter
// ----------------------------------------------------------------------------

inline RawBinExportDiagCode execute_raw_binary_exporter_02_fb(
    uint16_t width,
    uint16_t height,
    const int16_t* raw_elevation_m,
    const uint8_t* biome_id_array,
    const uint8_t* river_edge_mask_array,
    const RawBinHexGeometryST& geom,
    const CelestialIoOutputSheetST& io_sheet,
    RawBinExportReportST* out_report = nullptr
) noexcept {
    RawBinExportReportST local_report{};
    local_report.resolved_width  = width;
    local_report.resolved_height = height;

    auto finish_with = [&](RawBinExportDiagCode code) noexcept -> RawBinExportDiagCode {
        local_report.diag_code = static_cast<uint8_t>(code);
        if (out_report != nullptr) {
            *out_report = local_report;
        }
        return code;
    };

    // 1. 事前境界・ポインタ検証
    if (width == 0 || height == 0) {
        return finish_with(FAIL_RAW_BIN_INVALID_DIMENSIONS);
    }
    if (geom.col_step_x_m <= 0 || geom.row_step_y_m <= 0 || geom.odd_row_offset_x_m < 0) {
        return finish_with(FAIL_RAW_BIN_INVALID_GEOMETRY);
    }
    if (raw_elevation_m == nullptr || biome_id_array == nullptr ||
        !is_valid_c_path_02_fb(io_sheet.hex_grid_coords_bin_path) ||
        !is_valid_c_path_02_fb(io_sheet.coords_bin_path) ||
        !is_valid_c_path_02_fb(io_sheet.biome_master_bin_path)) {
        return finish_with(FAIL_RAW_BIN_NULL_PTR);
    }
    if (river_edge_mask_array != nullptr && !is_valid_c_path_02_fb(io_sheet.river_edges_bin_path)) {
        return finish_with(FAIL_RAW_BIN_NULL_PTR);
    }

    const size_t total_cells = static_cast<size_t>(width) * static_cast<size_t>(height);

    // 2. 六角形平面座標バイナリ出力 (hex_grid_coords.bin)
    RawBinExportDiagCode rc = stream_hex_grid_coords_02_fb(
        io_sheet.hex_grid_coords_bin_path,
        width,
        height,
        geom,
        local_report.hex_coords_bytes
    );
    if (rc != PASS_RAW_BIN_SUCCESS) {
        return finish_with(rc);
    }

    // 3. 生標高バイナリ出力 (planet_coords.bin) - 海面基準クランプ一切禁止
    rc = stream_array_to_binary_file_02_fb<int16_t>(
        io_sheet.coords_bin_path,
        raw_elevation_m,
        total_cells,
        false,
        local_report.elevation_bytes
    );
    if (rc != PASS_RAW_BIN_SUCCESS) {
        return finish_with(rc);
    }

    // 4. バイオーム確定IDバイナリ出力 (planet_biome_master.bin) + OS読み取り専用ロック
    rc = stream_array_to_binary_file_02_fb<uint8_t>(
        io_sheet.biome_master_bin_path,
        biome_id_array,
        total_cells,
        true,
        local_report.biome_master_bytes
    );
    if (rc != PASS_RAW_BIN_SUCCESS) {
        return finish_with(rc);
    }

    if (!set_file_readonly_state_02_fb(io_sheet.biome_master_bin_path, true)) {
        return finish_with(FAIL_RAW_BIN_READONLY_LOCK_ERROR);
    }
    local_report.biome_readonly_ok = 1;

    // 5. 河川エッジマスクバイナリ出力 (planet_river_edges.bin)
    if (river_edge_mask_array != nullptr && is_valid_c_path_02_fb(io_sheet.river_edges_bin_path)) {
        rc = stream_array_to_binary_file_02_fb<uint8_t>(
            io_sheet.river_edges_bin_path,
            river_edge_mask_array,
            total_cells,
            false,
            local_report.river_edges_bytes
        );
        if (rc != PASS_RAW_BIN_SUCCESS) {
            return finish_with(rc);
        }
    }

    return finish_with(PASS_RAW_BIN_SUCCESS);
}

#endif // B_SYSTEM_FB_02_FB_RAW_BINARY_EXPORTER_HPP
