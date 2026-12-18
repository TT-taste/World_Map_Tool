// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef PUB_PLANET_MANIFEST_08_HPP
#define PUB_PLANET_MANIFEST_08_HPP

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

// -----------------------------------------------------------------------------
// 【目的】
// H_system（外部定義参照窓口）と I_system（完成アセット2パターン統合出力層）
// および下流ゲームパッケージ間の共有データ契約を定義する。
//
// 【責務】
// 1. 10進数 planet_id_dec / P01..P16 形式の確定ファイル名を保持する PlanetManifestST。
// 2. 統合圧縮ステートバイナリ ('UST1') ヘッダー UnifiedStateHeaderST および 16-bit RLE
//    ラン定義 UnifiedRleRunST。
// 3. glTF 2.0 チャンク定数・I_system 診断コード・AssetPackagerMetricsST。
// 4. 全構造体で 8B -> 4B -> 2B -> 1B 降順自然アライメント・パディング 0 を厳守する。
// -----------------------------------------------------------------------------

inline constexpr uint32_t UNIFIED_STATE_MAGIC_U32       = 0x31545355U; // "UST1"
inline constexpr uint8_t  UNIFIED_STATE_VERSION_U8      = 1U;
inline constexpr uint8_t  UNIFIED_STATE_CODEC_RLE16_U8  = 1U;

inline constexpr uint8_t  UST_FLAG_AUDIT_PASSED         = 0x01U;
inline constexpr uint8_t  UST_FLAG_HAS_OCEAN            = 0x02U;
inline constexpr uint8_t  UST_FLAG_GAS_GIANT            = 0x04U;
inline constexpr uint8_t  UST_FLAG_EXOTIC               = 0x08U;

inline constexpr uint32_t GLB_MAGIC_U32                 = 0x46546C67U; // "glTF"
inline constexpr uint32_t GLB_VERSION_U32               = 2U;
inline constexpr uint32_t GLB_CHUNK_JSON_U32            = 0x4E4F534AU; // "JSON"
inline constexpr uint32_t GLB_CHUNK_BIN_U32             = 0x004E4942U; // "BIN\0"
inline constexpr uint32_t GLB_CHUNK_MAP_U32             = 0x0050414DU; // "MAP\0"

inline constexpr size_t   MANIFEST_NAME_BUF_LEN         = 64U;
inline constexpr size_t   MANIFEST_FILE_BUF_LEN         = 128U;
inline constexpr uint32_t UST_MAX_RLE_RUN_U32           = 65535U;

enum ManifestPackDiagCode : uint8_t {
    PASS_PACK_SUCCESS            = 0, // 全工程正常完了・往復完全一致
    FAIL_PACK_NULL_PTR           = 1, // 必須ポインタ・パス不正
    FAIL_PACK_MANIFEST_INVALID   = 2, // PlanetManifestST パラメータ不正
    FAIL_PACK_INPUT_READ_ERROR   = 3, // 入力ファイル読込失敗
    FAIL_PACK_HEADER_MISMATCH    = 4, // 入力セクタ／グラフヘッダ不整合
    FAIL_PACK_RLE_ENCODE_ERROR   = 5, // UST1 RLE 圧縮失敗
    FAIL_PACK_GLB_INVALID        = 6, // 入力 GLB フォーマット不正
    FAIL_PACK_FILE_WRITE_ERROR   = 7, // 出力書き出し・ROロック失敗
    FAIL_PACK_ROUNDTRIP_MISMATCH = 8, // ディスク読み戻し往復検証不一致
    FAIL_PACK_ARCHIVE_ERROR      = 9  // アーカイブ分離格納失敗
};

// 外部参照・ファイル名確定マニフェスト構造体 (600 Bytes / 8B -> 4B -> 2B -> 1B 降順自然アライメント)
struct PlanetManifestST {
    // 8バイト境界 (合計 8 Bytes)
    uint64_t planet_id_dec;                                 // 10進数惑星ID

    // 4バイト境界 (合計 8 Bytes)
    uint32_t planet_seed;                                   // 惑星生成シード
    uint32_t state_count;                                   // 確定ステート総数 M

    // 2バイト境界 (合計 6 Bytes)
    uint16_t celestial_num;                                 // P01..P16 番号 (1..16)
    uint16_t celestial_type;                                // 天体クラス ID (1..16)
    uint16_t reserved;                                      // 予約 (0)

    // 1バイト境界 (合計 578 Bytes)
    uint8_t  exotic_flag;                                   // 特異相放射線モード (1/0)
    uint8_t  loaded_from_external;                          // 外部CSV参照フラグ (1:外部読込, 0:既定フォールバック)
    char     planet_name[MANIFEST_NAME_BUF_LEN];            // 確定惑星名 (空白アンダースコア正規化)
    char     split_glb_filename[MANIFEST_FILE_BUF_LEN];     // (ID<dec>_P<NN>_M)_<name>_split.glb
    char     packed_glb_filename[MANIFEST_FILE_BUF_LEN];    // (ID<dec>_P<NN>_M)_<name>_packed.glb
    char     unified_state_bin_filename[MANIFEST_FILE_BUF_LEN]; // (ID<dec>_P<NN>_S)_<states>_<name>.bin
    char     border_texture_filename[MANIFEST_FILE_BUF_LEN]; // (ID<dec>_P<NN>_T)_<name>.webp
};
static_assert(offsetof(PlanetManifestST, planet_name) == 24, "PlanetManifestST alignment check");
static_assert(sizeof(PlanetManifestST) == 600, "PlanetManifestST must be strictly 600 bytes");

// 統合圧縮ステートバイナリ ('UST1') ヘッダー (32 Bytes / 8B -> 4B -> 2B -> 1B 降順自然アライメント)
struct UnifiedStateHeaderST {
    // 8バイト境界 (合計 8 Bytes)
    uint64_t planet_id_dec;   // 10進数惑星ID

    // 4バイト境界 (合計 12 Bytes)
    uint32_t magic;           // "UST1" (0x31545355)
    uint32_t planet_seed;     // 惑星生成シード
    uint32_t rle_pair_count;  // RLEランペア数 R

    // 2バイト境界 (合計 8 Bytes)
    uint16_t grid_width;      // 論理グリッド幅 W
    uint16_t grid_height;     // 論理グリッド高 H
    uint16_t state_count;     // 確定ステート総数 M
    uint16_t edge_count;      // 隣接グラフエッジ総数 E

    // 1バイト境界 (合計 4 Bytes)
    uint8_t  version;         // フォーマットバージョン (1)
    uint8_t  codec;           // 圧縮方式 (1: 16-bit RLE)
    uint8_t  celestial_type;  // 天体クラス ID (1..16)
    uint8_t  flags;           // bit0=AUDIT, bit1=HAS_OCEAN, bit2=GAS_GIANT, bit3=EXOTIC
};
static_assert(sizeof(UnifiedStateHeaderST) == 32, "UnifiedStateHeaderST must be strictly 32 bytes");

// RLE 16-bit ランエントリ (4 Bytes)
struct UnifiedRleRunST {
    uint16_t run_len;         // 連続セクタ数 (1..65535)
    uint16_t state_id;        // ステート ID (0..M-1)
};
static_assert(sizeof(UnifiedRleRunST) == 4, "UnifiedRleRunST must be strictly 4 bytes");

// I_system パッケージング・往復検証メトリクス (72 Bytes / 8B -> 4B -> 1B 降順自然アライメント)
struct AssetPackagerMetricsST {
    // 8バイト境界 (合計 48 Bytes: 8B * 6)
    uint64_t planet_id_dec;        // 10進数惑星ID
    uint64_t raw_state_bytes;      // 元 G_system (sector_states + state_graph) バイト数
    uint64_t unified_bin_bytes;    // 統合圧縮 .bin バイト数 ('UST1')
    uint64_t split_glb_bytes;      // パターン1: _split.glb バイト数
    uint64_t packed_glb_bytes;     // パターン2: _packed.glb (Chunk2 'MAP\0' 込) バイト数
    uint64_t border_tex_bytes;     // 境界オーバーレイ .webp バイト数

    // 4バイト境界 (合計 16 Bytes: 4B * 4)
    uint32_t rle_pair_count;       // RLEランペア数
    uint32_t state_count;          // 確定ステート数 M
    uint32_t edge_count;           // 無向エッジ数 E
    uint32_t elapsed_ms;           // I_system 総処理時間 (ms)

    // 1バイト境界 (合計 8 Bytes: 1B * 8)
    uint8_t  split_roundtrip_ok;   // パターン1 (.bin) 往復復元完全一致 (1/0)
    uint8_t  packed_roundtrip_ok;  // パターン2 (_packed.glb Chunk2) 往復復元完全一致 (1/0)
    uint8_t  cross_match_ok;       // パターン1・パターン2 相互＆GLB先頭2チャンク一致 (1/0)
    uint8_t  diag_code;            // ManifestPackDiagCode
    uint8_t  reserved_u8[4];       // 予約 (0)
};
static_assert(sizeof(AssetPackagerMetricsST) == 72, "AssetPackagerMetricsST must be strictly 72 bytes");

inline void sanitize_manifest_planet_name_st08(
    const char* raw_name,
    char out_buf[MANIFEST_NAME_BUF_LEN]
) noexcept {
    if (out_buf == nullptr) return;
    std::memset(out_buf, 0, MANIFEST_NAME_BUF_LEN);
    if (raw_name == nullptr || raw_name[0] == '\0') {
        std::snprintf(out_buf, MANIFEST_NAME_BUF_LEN, "Unknown");
        return;
    }
    size_t j = 0U;
    for (size_t i = 0U; raw_name[i] != '\0' && j + 1U < MANIFEST_NAME_BUF_LEN; ++i) {
        const unsigned char c = static_cast<unsigned char>(raw_name[i]);
        if (c == ' ' || c == '\t' || c == '/' || c == '\\' || c == ':' || c == '*' ||
            c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
            out_buf[j++] = '_';
        } else if (c >= 0x20U && c != 0x7FU) {
            out_buf[j++] = static_cast<char>(c);
        }
    }
    if (j == 0U) {
        std::snprintf(out_buf, MANIFEST_NAME_BUF_LEN, "Planet");
    } else {
        out_buf[j] = '\0';
    }
}

inline void format_planet_manifest_filenames_st08(PlanetManifestST& m) noexcept {
    char safe_name[MANIFEST_NAME_BUF_LEN]{};
    sanitize_manifest_planet_name_st08(m.planet_name, safe_name);
    std::memcpy(m.planet_name, safe_name, MANIFEST_NAME_BUF_LEN);

    const unsigned long long pid_ull = static_cast<unsigned long long>(m.planet_id_dec);
    const unsigned pnum = static_cast<unsigned>(m.celestial_num);
    const unsigned scnt = static_cast<unsigned>(m.state_count);

    std::snprintf(
        m.split_glb_filename,
        MANIFEST_FILE_BUF_LEN,
        "(ID%llu_P%02u_M)_%s_split.glb",
        pid_ull, pnum, safe_name
    );
    std::snprintf(
        m.packed_glb_filename,
        MANIFEST_FILE_BUF_LEN,
        "(ID%llu_P%02u_M)_%s_packed.glb",
        pid_ull, pnum, safe_name
    );
    std::snprintf(
        m.unified_state_bin_filename,
        MANIFEST_FILE_BUF_LEN,
        "(ID%llu_P%02u_S)_%u_%s.bin",
        pid_ull, pnum, scnt, safe_name
    );
    std::snprintf(
        m.border_texture_filename,
        MANIFEST_FILE_BUF_LEN,
        "(ID%llu_P%02u_T)_%s.webp",
        pid_ull, pnum, safe_name
    );
}

#endif // PUB_PLANET_MANIFEST_08_HPP
