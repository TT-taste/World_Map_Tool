// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef I_SYSTEM_01_SYS_ASSET_PACKAGER_RUNNER_HPP
#define I_SYSTEM_01_SYS_ASSET_PACKAGER_RUNNER_HPP

// ============================================================================
// I_system 完成アセット統合統括システム: 01_SYS_asset_packager_runner
// 仕様書: src/I_system/02_SYS_docs/01_SYS_asset_packager_runner.md
// 責務:
//   - PlanetManifestST と G_system / E_system 出力を受け取り、以下2パターンを出力する:
//       パターン1: 純粋GLB (_split.glb) ＋ 'UST1' 統合圧縮ステートバイナリ (.bin)
//       パターン2: Chunk 2 ('MAP\0') 埋め込み単一GLB (_packed.glb)
//     あわせて境界オーバーレイテクスチャ ((ID..._T)_<惑星名>.webp) を同梱出力する。
//   - 書き出し後に両パターンをディスクから読み戻し、全777,600セクタ state_id・
//     StateRecordST・StateEdgeST の 100% 往復完全一致を監査する。
// ============================================================================

#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "../ST/07_PUB_state_partition.hpp"
#include "../ST/08_PUB_planet_manifest.hpp"
#include "FB/01_FB_unified_state_packer.hpp"
#include "FB/02_FB_glb_chunk2_embedder.hpp"

struct AssetPackagerPathsST {
    std::string input_glb_path                 = "";
    std::string input_sector_states_bin_path   = "";
    std::string input_state_graph_bin_path     = "";
    std::string input_border_overlay_webp_path = "";
    std::string output_game_dir                = "output/package";
    uint8_t     enable_readonly_lock           = 1U;
    uint8_t     reserved_u8[7]                 = {};
};

inline bool isys_verify_vectors_equal_01_sys(
    const SectorStatesHeaderST& sec_hdr,
    const StateGraphHeaderST& grp_hdr,
    const PlanetManifestST& manifest,
    const std::vector<uint16_t>& orig_sec,
    const std::vector<StateRecordST>& orig_rec,
    const std::vector<StateEdgeST>& orig_edg,
    const UnifiedStateHeaderST& dec_hdr,
    const std::vector<StateRecordST>& dec_rec,
    const std::vector<StateEdgeST>& dec_edg,
    const std::vector<uint16_t>& dec_sec
) noexcept {
    if (dec_hdr.planet_id_dec != manifest.planet_id_dec ||
        dec_hdr.planet_seed != grp_hdr.planet_seed ||
        dec_hdr.grid_width != grp_hdr.grid_width ||
        dec_hdr.grid_height != grp_hdr.grid_height ||
        dec_hdr.state_count != grp_hdr.state_count ||
        dec_hdr.edge_count != grp_hdr.edge_count ||
        dec_hdr.celestial_type != static_cast<uint8_t>(sec_hdr.celestial_type)) {
        return false;
    }
    if (dec_sec.size() != orig_sec.size() ||
        dec_rec.size() != orig_rec.size() ||
        dec_edg.size() != orig_edg.size()) {
        return false;
    }
    if (!dec_sec.empty() &&
        std::memcmp(dec_sec.data(), orig_sec.data(), orig_sec.size() * sizeof(uint16_t)) != 0) {
        return false;
    }
    if (!dec_rec.empty() &&
        std::memcmp(dec_rec.data(), orig_rec.data(), orig_rec.size() * sizeof(StateRecordST)) != 0) {
        return false;
    }
    if (!dec_edg.empty() &&
        std::memcmp(dec_edg.data(), orig_edg.data(), orig_edg.size() * sizeof(StateEdgeST)) != 0) {
        return false;
    }
    return true;
}

inline ManifestPackDiagCode execute_asset_packager_runner_01_sys(
    const PlanetManifestST& manifest,
    const AssetPackagerPathsST& paths,
    AssetPackagerMetricsST& out_metrics
) {
    out_metrics = AssetPackagerMetricsST{};
    const auto t0 = std::chrono::steady_clock::now();

    if (paths.input_glb_path.empty() || paths.input_sector_states_bin_path.empty() ||
        paths.input_state_graph_bin_path.empty() || paths.output_game_dir.empty()) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_PACK_NULL_PTR);
        return FAIL_PACK_NULL_PTR;
    }
    if (manifest.planet_id_dec == 0ULL || manifest.celestial_num == 0U ||
        manifest.split_glb_filename[0] == '\0' || manifest.packed_glb_filename[0] == '\0' ||
        manifest.unified_state_bin_filename[0] == '\0') {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_PACK_MANIFEST_INVALID);
        return FAIL_PACK_MANIFEST_INVALID;
    }

    // 1. G_system バイナリ読込 ＆ 'UST1' 統合圧縮バッファ生成
    SectorStatesHeaderST sec_hdr{};
    StateGraphHeaderST   grp_hdr{};
    std::vector<uint16_t>      orig_sector_states;
    std::vector<StateRecordST> orig_records;
    std::vector<StateEdgeST>   orig_edges;
    uint64_t raw_bytes = 0ULL;

    const ManifestPackDiagCode ld_rc = isys_load_g_system_pair_01_fb(
        std::filesystem::path(paths.input_sector_states_bin_path),
        std::filesystem::path(paths.input_state_graph_bin_path),
        sec_hdr, grp_hdr, orig_sector_states, orig_records, orig_edges, raw_bytes
    );
    if (ld_rc != PASS_PACK_SUCCESS) {
        out_metrics.diag_code = static_cast<uint8_t>(ld_rc);
        return ld_rc;
    }
    if (manifest.state_count != static_cast<uint32_t>(grp_hdr.state_count)) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_PACK_HEADER_MISMATCH);
        return FAIL_PACK_HEADER_MISMATCH;
    }

    std::vector<uint8_t> ust_bytes;
    UnifiedStateHeaderST ust_hdr{};
    const ManifestPackDiagCode pk_rc = isys_pack_unified_state_01_fb(
        manifest, sec_hdr, grp_hdr, orig_sector_states, orig_records, orig_edges, ust_bytes, ust_hdr
    );
    if (pk_rc != PASS_PACK_SUCCESS) {
        out_metrics.diag_code = static_cast<uint8_t>(pk_rc);
        return pk_rc;
    }

    // 2. 入力 GLB 読込・純粋化検証 ＆ Chunk 2 ('MAP\0') 埋め込み構築
    std::vector<uint8_t> raw_glb, pure_glb, packed_glb;
    if (!isys_read_file_bytes_01_fb(std::filesystem::path(paths.input_glb_path), raw_glb)) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_PACK_INPUT_READ_ERROR);
        return FAIL_PACK_INPUT_READ_ERROR;
    }
    const ManifestPackDiagCode st_rc = isys_validate_and_strip_base_glb_02_fb(raw_glb, pure_glb);
    if (st_rc != PASS_PACK_SUCCESS) {
        out_metrics.diag_code = static_cast<uint8_t>(st_rc);
        return st_rc;
    }
    const ManifestPackDiagCode em_rc = isys_embed_glb_chunk2_map_02_fb(pure_glb, ust_bytes, packed_glb);
    if (em_rc != PASS_PACK_SUCCESS) {
        out_metrics.diag_code = static_cast<uint8_t>(em_rc);
        return em_rc;
    }

    // 3. パターン1 + パターン2 + 境界オーバーレイテクスチャの書き出し
    const std::filesystem::path out_dir(paths.output_game_dir);
    const std::filesystem::path split_glb_out  = out_dir / manifest.split_glb_filename;
    const std::filesystem::path ust_bin_out    = out_dir / manifest.unified_state_bin_filename;
    const std::filesystem::path packed_glb_out = out_dir / manifest.packed_glb_filename;
    const bool lock_ro = (paths.enable_readonly_lock != 0U);

    if (!isys_write_file_bytes_ro_01_fb(split_glb_out, pure_glb.data(), pure_glb.size(), lock_ro) ||
        !isys_write_file_bytes_ro_01_fb(ust_bin_out, ust_bytes.data(), ust_bytes.size(), lock_ro) ||
        !isys_write_file_bytes_ro_01_fb(packed_glb_out, packed_glb.data(), packed_glb.size(), lock_ro)) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_PACK_FILE_WRITE_ERROR);
        return FAIL_PACK_FILE_WRITE_ERROR;
    }

    uint64_t border_tex_bytes = 0ULL;
    if (!paths.input_border_overlay_webp_path.empty() && manifest.border_texture_filename[0] != '\0') {
        std::vector<uint8_t> webp_bytes;
        const std::filesystem::path ov_src(paths.input_border_overlay_webp_path);
        if (!isys_read_file_bytes_01_fb(ov_src, webp_bytes)) {
            out_metrics.diag_code = static_cast<uint8_t>(FAIL_PACK_INPUT_READ_ERROR);
            return FAIL_PACK_INPUT_READ_ERROR;
        }
        const std::filesystem::path ov_dst = out_dir / manifest.border_texture_filename;
        if (!isys_write_file_bytes_ro_01_fb(ov_dst, webp_bytes.data(), webp_bytes.size(), lock_ro)) {
            out_metrics.diag_code = static_cast<uint8_t>(FAIL_PACK_FILE_WRITE_ERROR);
            return FAIL_PACK_FILE_WRITE_ERROR;
        }
        border_tex_bytes = static_cast<uint64_t>(webp_bytes.size());
    }

    // 4. ディスク Read-Back 往復完全一致監査 (パターン1 vs パターン2 vs 元 G_system)
    std::vector<uint8_t> rd_split_glb, rd_ust_bin, rd_packed_glb, rd_prefix_glb, rd_chunk2_ust;
    if (!isys_read_file_bytes_01_fb(split_glb_out, rd_split_glb) ||
        !isys_read_file_bytes_01_fb(ust_bin_out, rd_ust_bin) ||
        !isys_read_file_bytes_01_fb(packed_glb_out, rd_packed_glb)) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_PACK_ROUNDTRIP_MISMATCH);
        return FAIL_PACK_ROUNDTRIP_MISMATCH;
    }

    UnifiedStateHeaderST dec_s_hdr{}, dec_p_hdr{};
    std::vector<StateRecordST> dec_s_rec, dec_p_rec;
    std::vector<StateEdgeST>   dec_s_edg, dec_p_edg;
    std::vector<uint16_t>      dec_s_sec, dec_p_sec;

    if (isys_unpack_unified_state_01_fb(rd_ust_bin, dec_s_hdr, dec_s_rec, dec_s_edg, dec_s_sec) != PASS_PACK_SUCCESS ||
        !isys_verify_vectors_equal_01_sys(
            sec_hdr, grp_hdr, manifest, orig_sector_states, orig_records, orig_edges,
            dec_s_hdr, dec_s_rec, dec_s_edg, dec_s_sec)) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_PACK_ROUNDTRIP_MISMATCH);
        return FAIL_PACK_ROUNDTRIP_MISMATCH;
    }

    if (isys_extract_glb_chunk2_map_02_fb(rd_packed_glb, rd_prefix_glb, rd_chunk2_ust) != PASS_PACK_SUCCESS ||
        isys_unpack_unified_state_01_fb(rd_chunk2_ust, dec_p_hdr, dec_p_rec, dec_p_edg, dec_p_sec) != PASS_PACK_SUCCESS ||
        !isys_verify_vectors_equal_01_sys(
            sec_hdr, grp_hdr, manifest, orig_sector_states, orig_records, orig_edges,
            dec_p_hdr, dec_p_rec, dec_p_edg, dec_p_sec)) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_PACK_ROUNDTRIP_MISMATCH);
        return FAIL_PACK_ROUNDTRIP_MISMATCH;
    }

    if (rd_prefix_glb.size() != rd_split_glb.size() ||
        std::memcmp(rd_prefix_glb.data(), rd_split_glb.data(), rd_split_glb.size()) != 0 ||
        rd_chunk2_ust.size() != rd_ust_bin.size() ||
        std::memcmp(rd_chunk2_ust.data(), rd_ust_bin.data(), rd_ust_bin.size()) != 0) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_PACK_ROUNDTRIP_MISMATCH);
        return FAIL_PACK_ROUNDTRIP_MISMATCH;
    }

    const auto t1 = std::chrono::steady_clock::now();
    out_metrics.planet_id_dec       = manifest.planet_id_dec;
    out_metrics.raw_state_bytes     = raw_bytes;
    out_metrics.unified_bin_bytes   = static_cast<uint64_t>(rd_ust_bin.size());
    out_metrics.split_glb_bytes     = static_cast<uint64_t>(rd_split_glb.size());
    out_metrics.packed_glb_bytes    = static_cast<uint64_t>(rd_packed_glb.size());
    out_metrics.border_tex_bytes    = border_tex_bytes;
    out_metrics.rle_pair_count      = ust_hdr.rle_pair_count;
    out_metrics.state_count         = static_cast<uint32_t>(grp_hdr.state_count);
    out_metrics.edge_count          = static_cast<uint32_t>(grp_hdr.edge_count);
    out_metrics.elapsed_ms          = static_cast<uint32_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count()
    );
    out_metrics.split_roundtrip_ok  = 1U;
    out_metrics.packed_roundtrip_ok = 1U;
    out_metrics.cross_match_ok      = 1U;
    out_metrics.diag_code           = static_cast<uint8_t>(PASS_PACK_SUCCESS);
    return PASS_PACK_SUCCESS;
}

#endif // I_SYSTEM_01_SYS_ASSET_PACKAGER_RUNNER_HPP
