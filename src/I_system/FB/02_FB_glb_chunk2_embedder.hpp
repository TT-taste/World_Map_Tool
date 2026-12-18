// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef I_SYSTEM_FB_02_FB_GLB_CHUNK2_EMBEDDER_HPP
#define I_SYSTEM_FB_02_FB_GLB_CHUNK2_EMBEDDER_HPP

// ============================================================================
// I_system glTF 2.0 Chunk 2 埋め込み機能ブロック: 02_FB_glb_chunk2_embedder
// 仕様書: src/I_system/01_FB_docs/02_FB_glb_chunk2_embedder.md
// 責務:
//   - 入力 GLB の 12B ヘッダおよび Chunk 0 ('JSON') / Chunk 1 ('BIN\0') の厳格検証。
//   - 純粋 GLB 末尾へ glTF 2.0 準拠カスタムチャンク Chunk 2 ('MAP\0' = 0x0050414D)
//     として 'UST1' 統合圧縮バイナリを 4 バイト境界アライメントで埋め込み、全体長を更新する。
//   - 読み戻した _packed.glb から Chunk 2 ペイロードと先頭純粋チャンク列を分離抽出する。
// ============================================================================

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "../../ST/08_PUB_planet_manifest.hpp"

inline uint32_t isys_read_u32_le_02_fb(const uint8_t* p) noexcept {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8U) |
           (static_cast<uint32_t>(p[2]) << 16U) |
           (static_cast<uint32_t>(p[3]) << 24U);
}

inline void isys_write_u32_le_02_fb(uint8_t* p, uint32_t v) noexcept {
    p[0] = static_cast<uint8_t>(v & 0xFFU);
    p[1] = static_cast<uint8_t>((v >> 8U) & 0xFFU);
    p[2] = static_cast<uint8_t>((v >> 16U) & 0xFFU);
    p[3] = static_cast<uint8_t>((v >> 24U) & 0xFFU);
}

inline ManifestPackDiagCode isys_validate_and_strip_base_glb_02_fb(
    const std::vector<uint8_t>& raw_glb,
    std::vector<uint8_t>& out_pure_glb
) {
    constexpr size_t kGlbHeaderBytes = 12U;
    constexpr size_t kChunkHdrBytes  = 8U;

    if (raw_glb.size() < kGlbHeaderBytes + kChunkHdrBytes) {
        return FAIL_PACK_GLB_INVALID;
    }
    const uint32_t magic      = isys_read_u32_le_02_fb(raw_glb.data() + 0U);
    const uint32_t version    = isys_read_u32_le_02_fb(raw_glb.data() + 4U);
    const uint32_t total_len  = isys_read_u32_le_02_fb(raw_glb.data() + 8U);
    if (magic != GLB_MAGIC_U32 || version != GLB_VERSION_U32 ||
        static_cast<size_t>(total_len) != raw_glb.size()) {
        return FAIL_PACK_GLB_INVALID;
    }

    size_t off = kGlbHeaderBytes;
    bool has_json = false;
    uint32_t chunk_idx = 0U;
    out_pure_glb.clear();
    out_pure_glb.insert(out_pure_glb.end(), raw_glb.begin(), raw_glb.begin() + kGlbHeaderBytes);

    while (off < raw_glb.size()) {
        if (off + kChunkHdrBytes > raw_glb.size()) {
            return FAIL_PACK_GLB_INVALID;
        }
        const uint32_t clen  = isys_read_u32_le_02_fb(raw_glb.data() + off);
        const uint32_t ctype = isys_read_u32_le_02_fb(raw_glb.data() + off + 4U);
        if ((clen & 3U) != 0U || off + kChunkHdrBytes + static_cast<size_t>(clen) > raw_glb.size()) {
            return FAIL_PACK_GLB_INVALID;
        }
        if (chunk_idx == 0U) {
            if (ctype != GLB_CHUNK_JSON_U32) return FAIL_PACK_GLB_INVALID;
            has_json = true;
        }
        const size_t next_off = off + kChunkHdrBytes + static_cast<size_t>(clen);
        if (ctype != GLB_CHUNK_MAP_U32) {
            out_pure_glb.insert(
                out_pure_glb.end(),
                raw_glb.begin() + static_cast<std::ptrdiff_t>(off),
                raw_glb.begin() + static_cast<std::ptrdiff_t>(next_off)
            );
        }
        off = next_off;
        ++chunk_idx;
    }

    if (!has_json || off != raw_glb.size()) {
        return FAIL_PACK_GLB_INVALID;
    }
    isys_write_u32_le_02_fb(out_pure_glb.data() + 8U, static_cast<uint32_t>(out_pure_glb.size()));
    return PASS_PACK_SUCCESS;
}

inline ManifestPackDiagCode isys_embed_glb_chunk2_map_02_fb(
    const std::vector<uint8_t>& pure_glb,
    const std::vector<uint8_t>& map_payload,
    std::vector<uint8_t>& out_packed_glb
) {
    constexpr size_t kGlbHeaderBytes = 12U;
    constexpr size_t kChunkHdrBytes  = 8U;

    if (pure_glb.size() < kGlbHeaderBytes + kChunkHdrBytes || map_payload.empty()) {
        return FAIL_PACK_GLB_INVALID;
    }
    const size_t padded_len = (map_payload.size() + 3U) & ~size_t{3};
    const size_t new_total  = pure_glb.size() + kChunkHdrBytes + padded_len;
    if (new_total > 0xFFFFFFFFULL) {
        return FAIL_PACK_GLB_INVALID;
    }

    out_packed_glb.clear();
    out_packed_glb.reserve(new_total);
    out_packed_glb.insert(out_packed_glb.end(), pure_glb.begin(), pure_glb.end());

    uint8_t chdr[8]{};
    isys_write_u32_le_02_fb(chdr + 0U, static_cast<uint32_t>(padded_len));
    isys_write_u32_le_02_fb(chdr + 4U, GLB_CHUNK_MAP_U32);
    out_packed_glb.insert(out_packed_glb.end(), chdr, chdr + 8U);
    out_packed_glb.insert(out_packed_glb.end(), map_payload.begin(), map_payload.end());
    for (size_t i = map_payload.size(); i < padded_len; ++i) {
        out_packed_glb.push_back(0U);
    }

    isys_write_u32_le_02_fb(out_packed_glb.data() + 8U, static_cast<uint32_t>(out_packed_glb.size()));
    return PASS_PACK_SUCCESS;
}

inline ManifestPackDiagCode isys_extract_glb_chunk2_map_02_fb(
    const std::vector<uint8_t>& packed_glb,
    std::vector<uint8_t>& out_pure_prefix_glb,
    std::vector<uint8_t>& out_map_payload
) {
    constexpr size_t kGlbHeaderBytes = 12U;
    constexpr size_t kChunkHdrBytes  = 8U;

    if (packed_glb.size() < kGlbHeaderBytes + kChunkHdrBytes) {
        return FAIL_PACK_ROUNDTRIP_MISMATCH;
    }
    const uint32_t magic     = isys_read_u32_le_02_fb(packed_glb.data() + 0U);
    const uint32_t version   = isys_read_u32_le_02_fb(packed_glb.data() + 4U);
    const uint32_t total_len = isys_read_u32_le_02_fb(packed_glb.data() + 8U);
    if (magic != GLB_MAGIC_U32 || version != GLB_VERSION_U32 ||
        static_cast<size_t>(total_len) != packed_glb.size()) {
        return FAIL_PACK_ROUNDTRIP_MISMATCH;
    }

    size_t off = kGlbHeaderBytes;
    uint32_t chunk_idx = 0U;
    uint32_t map_chunk_count = 0U;
    out_pure_prefix_glb.clear();
    out_pure_prefix_glb.insert(out_pure_prefix_glb.end(), packed_glb.begin(), packed_glb.begin() + kGlbHeaderBytes);
    out_map_payload.clear();

    while (off < packed_glb.size()) {
        if (off + kChunkHdrBytes > packed_glb.size()) {
            return FAIL_PACK_ROUNDTRIP_MISMATCH;
        }
        const uint32_t clen  = isys_read_u32_le_02_fb(packed_glb.data() + off);
        const uint32_t ctype = isys_read_u32_le_02_fb(packed_glb.data() + off + 4U);
        if ((clen & 3U) != 0U || off + kChunkHdrBytes + static_cast<size_t>(clen) > packed_glb.size()) {
            return FAIL_PACK_ROUNDTRIP_MISMATCH;
        }
        if (chunk_idx == 0U && ctype != GLB_CHUNK_JSON_U32) {
            return FAIL_PACK_ROUNDTRIP_MISMATCH;
        }
        const size_t next_off = off + kChunkHdrBytes + static_cast<size_t>(clen);
        if (ctype == GLB_CHUNK_MAP_U32) {
            ++map_chunk_count;
            out_map_payload.insert(
                out_map_payload.end(),
                packed_glb.begin() + static_cast<std::ptrdiff_t>(off + kChunkHdrBytes),
                packed_glb.begin() + static_cast<std::ptrdiff_t>(next_off)
            );
        } else {
            out_pure_prefix_glb.insert(
                out_pure_prefix_glb.end(),
                packed_glb.begin() + static_cast<std::ptrdiff_t>(off),
                packed_glb.begin() + static_cast<std::ptrdiff_t>(next_off)
            );
        }
        off = next_off;
        ++chunk_idx;
    }

    if (off != packed_glb.size() || map_chunk_count != 1U || out_map_payload.size() < sizeof(UnifiedStateHeaderST)) {
        return FAIL_PACK_ROUNDTRIP_MISMATCH;
    }

    // Chunk 2 末尾に 0..3 バイトの 4B パディングがある場合、UST1 実サイズへトリムして整合検証
    UnifiedStateHeaderST ust_hdr{};
    std::memcpy(&ust_hdr, out_map_payload.data(), sizeof(UnifiedStateHeaderST));
    const size_t exact_ust_bytes = sizeof(UnifiedStateHeaderST) +
                                   static_cast<size_t>(ust_hdr.state_count) * sizeof(StateRecordST) +
                                   static_cast<size_t>(ust_hdr.edge_count) * sizeof(StateEdgeST) +
                                   static_cast<size_t>(ust_hdr.rle_pair_count) * sizeof(UnifiedRleRunST);
    if (exact_ust_bytes > out_map_payload.size() ||
        out_map_payload.size() - exact_ust_bytes >= 4U) {
        return FAIL_PACK_ROUNDTRIP_MISMATCH;
    }
    out_map_payload.resize(exact_ust_bytes);

    isys_write_u32_le_02_fb(
        out_pure_prefix_glb.data() + 8U,
        static_cast<uint32_t>(out_pure_prefix_glb.size())
    );
    return PASS_PACK_SUCCESS;
}

#endif // I_SYSTEM_FB_02_FB_GLB_CHUNK2_EMBEDDER_HPP
