// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef F_SYSTEM_FB_02_FB_BORDER_BINARY_EXPORTER_HPP
#define F_SYSTEM_FB_02_FB_BORDER_BINARY_EXPORTER_HPP

// ============================================================================
// F_system 境界バイナリ出力機能ブロック: 02_FB_border_binary_exporter
// 仕様書: src/F_system/01_FB_docs/02_FB_border_binary_exporter.md
// 責務:
//   - パック済み境界配列 (uint8_t[W * H * 6]) の外周辺双方向対称性自己監査
//   - output/bin/planet_border_edges.bin へのチャンクストリーム書き出し
//   - 既存 Read-Only 出力ファイルの一時解除・上書き後の OS Read-Only 再ロック
// ============================================================================

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <system_error>
#include <vector>

#ifdef _WIN32
#include <io.h>
#include <sys/stat.h>
#else
#include <sys/stat.h>
#endif

#include "../../ST/06_PUB_natural_borders.hpp"

inline constexpr size_t BORDER_BIN_STREAM_CHUNK_BYTES = 4096U;

inline bool fsys_is_valid_path_02_fb(const char* path) noexcept {
    return (path != nullptr) && (path[0] != '\0');
}

inline bool fsys_set_file_readonly_02_fb(const char* file_path, bool enable_readonly) noexcept {
    if (!fsys_is_valid_path_02_fb(file_path)) {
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

inline BorderPipelineDiagCode execute_border_binary_exporter_f02_fb(
    const NaturalBorderConfigST& cfg,
    const char* out_bin_path,
    const std::vector<uint8_t>& packed_edges,
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<int32_t>& opp_tbl,
    NaturalBorderMetricsST& metrics
) noexcept {
    if (!fsys_is_valid_path_02_fb(out_bin_path)) {
        metrics.diag_code = static_cast<uint8_t>(FAIL_BORDER_NULL_PTR);
        return FAIL_BORDER_NULL_PTR;
    }

    const size_t n = static_cast<size_t>(cfg.map_width) * static_cast<size_t>(cfg.map_height);
    const size_t expected_bytes = n * 6U;
    if (n == 0U || packed_edges.size() != expected_bytes ||
        nbr_tbl.size() != expected_bytes || opp_tbl.size() != expected_bytes) {
        metrics.diag_code = static_cast<uint8_t>(FAIL_BORDER_INVALID_DIMENSIONS);
        return FAIL_BORDER_INVALID_DIMENSIONS;
    }

    // 自己監査: パック済み外周辺ニブル (下位4bit) の双方向一致検証
    uint32_t audit_sym_err = 0U;
    for (size_t u = 0; u < n; ++u) {
        for (int32_t d = 0; d < 6; ++d) {
            const size_t idx_ud = u * 6U + static_cast<size_t>(d);
            const size_t v = static_cast<size_t>(nbr_tbl[idx_ud]);
            const int32_t od = opp_tbl[idx_ud];
            const size_t idx_vo = v * 6U + static_cast<size_t>(od);
            if (unpack_outer_edge_type_st06(packed_edges[idx_ud]) !=
                unpack_outer_edge_type_st06(packed_edges[idx_vo])) {
                ++audit_sym_err;
            }
        }
    }
    metrics.symmetry_errors = audit_sym_err;
    metrics.symmetry_verified = (audit_sym_err == 0U) ? 1U : 0U;
    if (audit_sym_err != 0U) {
        metrics.diag_code = static_cast<uint8_t>(FAIL_BORDER_SYMMETRY_ERROR);
        return FAIL_BORDER_SYMMETRY_ERROR;
    }

    std::error_code ec;
    const std::filesystem::path target_path(out_bin_path);
    const std::filesystem::path parent_dir = target_path.parent_path();
    if (!parent_dir.empty() && !std::filesystem::exists(parent_dir, ec)) {
        if (!std::filesystem::create_directories(parent_dir, ec) && ec) {
            metrics.diag_code = static_cast<uint8_t>(FAIL_BORDER_DIR_CREATE_ERROR);
            return FAIL_BORDER_DIR_CREATE_ERROR;
        }
    }

    // 既存出力ファイルが Read-Only の場合のみ、書き込み直前に解除して上書き後に再付与する
    if (std::filesystem::exists(target_path, ec) && !ec) {
        (void)fsys_set_file_readonly_02_fb(out_bin_path, false);
    }

    std::FILE* fp = std::fopen(out_bin_path, "wb");
    if (fp == nullptr) {
        metrics.diag_code = static_cast<uint8_t>(FAIL_BORDER_FILE_WRITE_ERROR);
        return FAIL_BORDER_FILE_WRITE_ERROR;
    }

    std::array<uint8_t, BORDER_BIN_STREAM_CHUNK_BYTES> chunk_buf{};
    size_t offset = 0U;
    while (offset < expected_bytes) {
        const size_t remaining = expected_bytes - offset;
        const size_t batch = (remaining < BORDER_BIN_STREAM_CHUNK_BYTES)
                                 ? remaining
                                 : BORDER_BIN_STREAM_CHUNK_BYTES;
        for (size_t i = 0; i < batch; ++i) {
            chunk_buf[i] = packed_edges[offset + i];
        }
        const size_t written = std::fwrite(chunk_buf.data(), sizeof(uint8_t), batch, fp);
        if (written != batch) {
            (void)std::fclose(fp);
            metrics.diag_code = static_cast<uint8_t>(FAIL_BORDER_FILE_WRITE_ERROR);
            return FAIL_BORDER_FILE_WRITE_ERROR;
        }
        offset += batch;
    }

    if (std::fflush(fp) != 0) {
        (void)std::fclose(fp);
        metrics.diag_code = static_cast<uint8_t>(FAIL_BORDER_FILE_WRITE_ERROR);
        return FAIL_BORDER_FILE_WRITE_ERROR;
    }
    if (std::fclose(fp) != 0) {
        metrics.diag_code = static_cast<uint8_t>(FAIL_BORDER_FILE_WRITE_ERROR);
        return FAIL_BORDER_FILE_WRITE_ERROR;
    }

    metrics.bytes_written = static_cast<uint64_t>(expected_bytes);

    if (cfg.flag_enable_readonly_lock != 0U) {
        if (!fsys_set_file_readonly_02_fb(out_bin_path, true)) {
            metrics.readonly_lock_ok = 0U;
            metrics.diag_code = static_cast<uint8_t>(FAIL_BORDER_READONLY_LOCK_ERROR);
            return FAIL_BORDER_READONLY_LOCK_ERROR;
        }
        metrics.readonly_lock_ok = 1U;
    } else {
        metrics.readonly_lock_ok = 0U;
    }

    metrics.diag_code = static_cast<uint8_t>(PASS_BORDER_SUCCESS);
    return PASS_BORDER_SUCCESS;
}

#endif // F_SYSTEM_FB_02_FB_BORDER_BINARY_EXPORTER_HPP
