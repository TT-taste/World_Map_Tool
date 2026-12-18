// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef I_SYSTEM_FB_01_FB_UNIFIED_STATE_PACKER_HPP
#define I_SYSTEM_FB_01_FB_UNIFIED_STATE_PACKER_HPP

// ============================================================================
// I_system 統合圧縮ステートバイナリ機能ブロック: 01_FB_unified_state_packer
// 仕様書: src/I_system/01_FB_docs/01_FB_unified_state_packer.md
// 責務:
//   - G_system の sector_states.bin ('SST1') と state_graph.bin ('GST1') を読み込み、
//     両ヘッダの完全一致を検証した上で 1 本の統合圧縮バイナリ ('UST1') を構築する。
//   - 16-bit RLE (run_len, state_id) による全 777,600 セクタ配列の無劣化圧縮・解凍復元。
//   - 日本語パス安全な std::filesystem::path ベースのファイル読込／ReadOnly制御書込。
// ============================================================================

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <vector>

#include "../../ST/07_PUB_state_partition.hpp"
#include "../../ST/08_PUB_planet_manifest.hpp"

inline bool isys_read_file_bytes_01_fb(
    const std::filesystem::path& p,
    std::vector<uint8_t>& out_bytes
) noexcept {
    std::error_code ec;
    if (!std::filesystem::exists(p, ec) || ec) return false;
    const uintmax_t fsz = std::filesystem::file_size(p, ec);
    if (ec || fsz == 0ULL) return false;
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs.is_open()) return false;
    out_bytes.resize(static_cast<size_t>(fsz));
    ifs.read(reinterpret_cast<char*>(out_bytes.data()), static_cast<std::streamsize>(fsz));
    return static_cast<bool>(ifs) && static_cast<uintmax_t>(ifs.gcount()) == fsz;
}

inline bool isys_write_file_bytes_ro_01_fb(
    const std::filesystem::path& p,
    const uint8_t* data,
    size_t byte_len,
    bool enable_readonly
) noexcept {
    if (data == nullptr || byte_len == 0U) return false;
    std::error_code ec;
    if (!p.parent_path().empty()) {
        std::filesystem::create_directories(p.parent_path(), ec);
        if (ec) return false;
    }
    if (std::filesystem::exists(p, ec)) {
        std::filesystem::permissions(
            p,
            std::filesystem::perms::owner_write,
            std::filesystem::perm_options::add,
            ec
        );
    }
    {
        std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) return false;
        ofs.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(byte_len));
        ofs.flush();
        if (!ofs.good()) return false;
    }
    if (enable_readonly) {
        std::filesystem::permissions(
            p,
            std::filesystem::perms::owner_write | std::filesystem::perms::group_write | std::filesystem::perms::others_write,
            std::filesystem::perm_options::remove,
            ec
        );
        if (ec) return false;
    }
    return true;
}

inline ManifestPackDiagCode isys_load_g_system_pair_01_fb(
    const std::filesystem::path& sec_bin_path,
    const std::filesystem::path& grp_bin_path,
    SectorStatesHeaderST& out_sec_hdr,
    StateGraphHeaderST& out_grp_hdr,
    std::vector<uint16_t>& out_sector_states,
    std::vector<StateRecordST>& out_records,
    std::vector<StateEdgeST>& out_edges,
    uint64_t& out_raw_bytes
) {
    std::vector<uint8_t> sec_raw, grp_raw;
    if (!isys_read_file_bytes_01_fb(sec_bin_path, sec_raw) ||
        !isys_read_file_bytes_01_fb(grp_bin_path, grp_raw)) {
        return FAIL_PACK_INPUT_READ_ERROR;
    }
    if (sec_raw.size() < sizeof(SectorStatesHeaderST) ||
        grp_raw.size() < sizeof(StateGraphHeaderST)) {
        return FAIL_PACK_HEADER_MISMATCH;
    }
    std::memcpy(&out_sec_hdr, sec_raw.data(), sizeof(SectorStatesHeaderST));
    std::memcpy(&out_grp_hdr, grp_raw.data(), sizeof(StateGraphHeaderST));

    if (out_sec_hdr.magic != SECTOR_STATES_MAGIC_U32 ||
        out_sec_hdr.version != STATE_BINARY_VERSION_U32 ||
        out_grp_hdr.magic != STATE_GRAPH_MAGIC_U32 ||
        out_grp_hdr.version != STATE_BINARY_VERSION_U32 ||
        out_sec_hdr.sectors_per_cell != STATE_SECTORS_PER_CELL_U16 ||
        out_grp_hdr.sectors_per_cell != STATE_SECTORS_PER_CELL_U16 ||
        out_sec_hdr.grid_width == 0U || out_sec_hdr.grid_height == 0U ||
        out_sec_hdr.state_count == 0U) {
        return FAIL_PACK_HEADER_MISMATCH;
    }
    if (out_sec_hdr.planet_id != out_grp_hdr.planet_id ||
        out_sec_hdr.planet_seed != out_grp_hdr.planet_seed ||
        out_sec_hdr.celestial_type != out_grp_hdr.celestial_type ||
        out_sec_hdr.grid_width != out_grp_hdr.grid_width ||
        out_sec_hdr.grid_height != out_grp_hdr.grid_height ||
        out_sec_hdr.state_count != out_grp_hdr.state_count ||
        out_sec_hdr.exotic_flag != out_grp_hdr.exotic_flag) {
        return FAIL_PACK_HEADER_MISMATCH;
    }

    const size_t n_sec = static_cast<size_t>(out_sec_hdr.grid_width) *
                         static_cast<size_t>(out_sec_hdr.grid_height) *
                         static_cast<size_t>(STATE_SECTORS_PER_CELL_U16);
    if (sec_raw.size() != sizeof(SectorStatesHeaderST) + n_sec * sizeof(uint16_t)) {
        return FAIL_PACK_HEADER_MISMATCH;
    }
    const size_t rec_bytes = static_cast<size_t>(out_grp_hdr.state_count) * sizeof(StateRecordST);
    const size_t edg_bytes = static_cast<size_t>(out_grp_hdr.edge_count) * sizeof(StateEdgeST);
    if (grp_raw.size() != sizeof(StateGraphHeaderST) + rec_bytes + edg_bytes) {
        return FAIL_PACK_HEADER_MISMATCH;
    }

    out_sector_states.resize(n_sec);
    std::memcpy(out_sector_states.data(), sec_raw.data() + sizeof(SectorStatesHeaderST), n_sec * sizeof(uint16_t));
    for (const uint16_t sid : out_sector_states) {
        if (sid >= out_sec_hdr.state_count) {
            return FAIL_PACK_HEADER_MISMATCH;
        }
    }

    out_records.resize(out_grp_hdr.state_count);
    out_edges.resize(out_grp_hdr.edge_count);
    if (rec_bytes > 0U) {
        std::memcpy(out_records.data(), grp_raw.data() + sizeof(StateGraphHeaderST), rec_bytes);
    }
    if (edg_bytes > 0U) {
        std::memcpy(out_edges.data(), grp_raw.data() + sizeof(StateGraphHeaderST) + rec_bytes, edg_bytes);
    }
    for (size_t i = 0U; i < out_records.size(); ++i) {
        if (out_records[i].state_id != static_cast<uint16_t>(i)) {
            return FAIL_PACK_HEADER_MISMATCH;
        }
    }
    for (const StateEdgeST& e : out_edges) {
        if (e.state_a >= e.state_b || e.state_b >= out_grp_hdr.state_count) {
            return FAIL_PACK_HEADER_MISMATCH;
        }
    }

    out_raw_bytes = static_cast<uint64_t>(sec_raw.size() + grp_raw.size());
    return PASS_PACK_SUCCESS;
}

inline ManifestPackDiagCode isys_pack_unified_state_01_fb(
    const PlanetManifestST& manifest,
    const SectorStatesHeaderST& sec_hdr,
    const StateGraphHeaderST& grp_hdr,
    const std::vector<uint16_t>& sector_states,
    const std::vector<StateRecordST>& records,
    const std::vector<StateEdgeST>& edges,
    std::vector<uint8_t>& out_ust_bytes,
    UnifiedStateHeaderST& out_ust_hdr
) {
    const size_t n_sec = static_cast<size_t>(grp_hdr.grid_width) *
                         static_cast<size_t>(grp_hdr.grid_height) *
                         static_cast<size_t>(STATE_SECTORS_PER_CELL_U16);
    if (n_sec == 0U || sector_states.size() != n_sec ||
        records.size() != static_cast<size_t>(grp_hdr.state_count) ||
        edges.size() != static_cast<size_t>(grp_hdr.edge_count)) {
        return FAIL_PACK_RLE_ENCODE_ERROR;
    }

    std::vector<UnifiedRleRunST> runs;
    runs.reserve(n_sec / 4U + 64U);
    size_t idx = 0U;
    while (idx < n_sec) {
        const uint16_t sid = sector_states[idx];
        uint32_t run = 1U;
        while (idx + run < n_sec &&
               sector_states[idx + run] == sid &&
               run < UST_MAX_RLE_RUN_U32) {
            ++run;
        }
        runs.push_back(UnifiedRleRunST{static_cast<uint16_t>(run), sid});
        idx += run;
    }
    if (runs.empty()) {
        return FAIL_PACK_RLE_ENCODE_ERROR;
    }

    uint8_t ust_flags = 0U;
    if ((sec_hdr.flags & STATE_HEADER_FLAG_AUDIT_PASSED) != 0U) ust_flags |= UST_FLAG_AUDIT_PASSED;
    if ((sec_hdr.flags & STATE_HEADER_FLAG_HAS_OCEAN) != 0U)    ust_flags |= UST_FLAG_HAS_OCEAN;
    if ((sec_hdr.flags & STATE_HEADER_FLAG_GAS_GIANT) != 0U)    ust_flags |= UST_FLAG_GAS_GIANT;
    if (grp_hdr.exotic_flag != 0U || manifest.exotic_flag != 0U) ust_flags |= UST_FLAG_EXOTIC;

    out_ust_hdr = UnifiedStateHeaderST{};
    out_ust_hdr.planet_id_dec  = manifest.planet_id_dec;
    out_ust_hdr.magic          = UNIFIED_STATE_MAGIC_U32;
    out_ust_hdr.planet_seed    = grp_hdr.planet_seed;
    out_ust_hdr.rle_pair_count = static_cast<uint32_t>(runs.size());
    out_ust_hdr.grid_width     = grp_hdr.grid_width;
    out_ust_hdr.grid_height    = grp_hdr.grid_height;
    out_ust_hdr.state_count    = grp_hdr.state_count;
    out_ust_hdr.edge_count     = grp_hdr.edge_count;
    out_ust_hdr.version        = UNIFIED_STATE_VERSION_U8;
    out_ust_hdr.codec          = UNIFIED_STATE_CODEC_RLE16_U8;
    out_ust_hdr.celestial_type = static_cast<uint8_t>(grp_hdr.celestial_type);
    out_ust_hdr.flags          = ust_flags;

    const size_t hdr_bytes = sizeof(UnifiedStateHeaderST);
    const size_t rec_bytes = records.size() * sizeof(StateRecordST);
    const size_t edg_bytes = edges.size() * sizeof(StateEdgeST);
    const size_t rle_bytes = runs.size() * sizeof(UnifiedRleRunST);
    out_ust_bytes.resize(hdr_bytes + rec_bytes + edg_bytes + rle_bytes);

    std::memcpy(out_ust_bytes.data(), &out_ust_hdr, hdr_bytes);
    if (rec_bytes > 0U) {
        std::memcpy(out_ust_bytes.data() + hdr_bytes, records.data(), rec_bytes);
    }
    if (edg_bytes > 0U) {
        std::memcpy(out_ust_bytes.data() + hdr_bytes + rec_bytes, edges.data(), edg_bytes);
    }
    std::memcpy(out_ust_bytes.data() + hdr_bytes + rec_bytes + edg_bytes, runs.data(), rle_bytes);
    return PASS_PACK_SUCCESS;
}

inline ManifestPackDiagCode isys_unpack_unified_state_01_fb(
    const std::vector<uint8_t>& ust_bytes,
    UnifiedStateHeaderST& out_hdr,
    std::vector<StateRecordST>& out_records,
    std::vector<StateEdgeST>& out_edges,
    std::vector<uint16_t>& out_sector_states
) {
    if (ust_bytes.size() < sizeof(UnifiedStateHeaderST)) {
        return FAIL_PACK_ROUNDTRIP_MISMATCH;
    }
    std::memcpy(&out_hdr, ust_bytes.data(), sizeof(UnifiedStateHeaderST));
    if (out_hdr.magic != UNIFIED_STATE_MAGIC_U32 ||
        out_hdr.version != UNIFIED_STATE_VERSION_U8 ||
        out_hdr.codec != UNIFIED_STATE_CODEC_RLE16_U8 ||
        out_hdr.grid_width == 0U || out_hdr.grid_height == 0U ||
        out_hdr.state_count == 0U || out_hdr.rle_pair_count == 0U) {
        return FAIL_PACK_ROUNDTRIP_MISMATCH;
    }

    const size_t hdr_bytes = sizeof(UnifiedStateHeaderST);
    const size_t rec_bytes = static_cast<size_t>(out_hdr.state_count) * sizeof(StateRecordST);
    const size_t edg_bytes = static_cast<size_t>(out_hdr.edge_count) * sizeof(StateEdgeST);
    const size_t rle_bytes = static_cast<size_t>(out_hdr.rle_pair_count) * sizeof(UnifiedRleRunST);
    if (ust_bytes.size() != hdr_bytes + rec_bytes + edg_bytes + rle_bytes) {
        return FAIL_PACK_ROUNDTRIP_MISMATCH;
    }

    out_records.resize(out_hdr.state_count);
    out_edges.resize(out_hdr.edge_count);
    std::vector<UnifiedRleRunST> runs(out_hdr.rle_pair_count);
    if (rec_bytes > 0U) {
        std::memcpy(out_records.data(), ust_bytes.data() + hdr_bytes, rec_bytes);
    }
    if (edg_bytes > 0U) {
        std::memcpy(out_edges.data(), ust_bytes.data() + hdr_bytes + rec_bytes, edg_bytes);
    }
    std::memcpy(runs.data(), ust_bytes.data() + hdr_bytes + rec_bytes + edg_bytes, rle_bytes);

    const size_t expected_sec = static_cast<size_t>(out_hdr.grid_width) *
                                static_cast<size_t>(out_hdr.grid_height) *
                                static_cast<size_t>(STATE_SECTORS_PER_CELL_U16);
    out_sector_states.clear();
    out_sector_states.reserve(expected_sec);
    for (const UnifiedRleRunST& r : runs) {
        if (r.run_len == 0U || r.state_id >= out_hdr.state_count) {
            return FAIL_PACK_ROUNDTRIP_MISMATCH;
        }
        if (out_sector_states.size() + static_cast<size_t>(r.run_len) > expected_sec) {
            return FAIL_PACK_ROUNDTRIP_MISMATCH;
        }
        out_sector_states.insert(out_sector_states.end(), static_cast<size_t>(r.run_len), r.state_id);
    }
    if (out_sector_states.size() != expected_sec) {
        return FAIL_PACK_ROUNDTRIP_MISMATCH;
    }
    return PASS_PACK_SUCCESS;
}

#endif // I_SYSTEM_FB_01_FB_UNIFIED_STATE_PACKER_HPP
