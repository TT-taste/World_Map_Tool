// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef H_SYSTEM_FB_01_FB_DATA_MANIFEST_LOADER_HPP
#define H_SYSTEM_FB_01_FB_DATA_MANIFEST_LOADER_HPP

// ============================================================================
// H_system 外部定義ファイル参照機能ブロック: 01_FB_data_manifest_loader
// 仕様書: src/H_system/01_FB_docs/01_FB_data_manifest_loader.md
// 責務:
//   - data/ フォルダ内の外部定義 CSV (既定: data/planet_manifest.csv) が存在すれば
//     planet_id_dec, celestial_num, celestial_type, planet_name, planet_seed, exotic_flag
//     を読み込んで PlanetManifestST へ格納する。
//   - 外部ファイル不在または該当行なしの場合は現行デフォルト値へフォールバックする。
//   - 確定パラメータから 10 進数 ID / P01..P16 形式の出力ファイル名 4 種を生成する。
// ============================================================================

#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "../../ST/07_PUB_state_partition.hpp"
#include "../../ST/08_PUB_planet_manifest.hpp"

struct ExternalManifestQueryST {
    const char* csv_path             = "data/planet_manifest.csv";
    const char* default_planet_name  = "Terran";
    uint32_t    default_planet_seed  = 0xABCD1234U;
    uint32_t    default_state_count  = 0U;
    uint16_t    default_celestial_id = 1U;
    uint8_t     default_exotic_flag  = 0U;
};

inline std::string hsys_trim_ascii_01_fb(const std::string& s) {
    size_t b = 0U;
    while (b < s.size() && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) {
        ++b;
    }
    size_t e = s.size();
    while (e > b && (s[e - 1U] == ' ' || s[e - 1U] == '\t' || s[e - 1U] == '\r' || s[e - 1U] == '\n')) {
        --e;
    }
    return s.substr(b, e - b);
}

inline bool hsys_parse_u64_01_fb(const std::string& tok, uint64_t& out_v) noexcept {
    if (tok.empty() || tok[0] == '-') return false;
    errno = 0;
    char* endp = nullptr;
    const unsigned long long v = std::strtoull(tok.c_str(), &endp, 0);
    if (errno == ERANGE || endp == tok.c_str() || (endp != nullptr && *endp != '\0')) {
        return false;
    }
    out_v = static_cast<uint64_t>(v);
    return true;
}

inline ManifestPackDiagCode hsys_load_external_manifest_01_fb(
    const ExternalManifestQueryST& query,
    PlanetManifestST& out_manifest
) {
    out_manifest = PlanetManifestST{};
    if (query.default_celestial_id < 1U || query.default_celestial_id > 16U) {
        return FAIL_PACK_MANIFEST_INVALID;
    }

    // 既定フォールバック値で初期化 (シードから算出した 10進数 planet_id_dec)
    const uint32_t def_pid32 = compute_planet_id_st07(
        static_cast<uint8_t>(query.default_celestial_id),
        query.default_planet_seed,
        query.default_exotic_flag
    );
    out_manifest.planet_id_dec        = static_cast<uint64_t>(def_pid32);
    out_manifest.planet_seed          = query.default_planet_seed;
    out_manifest.state_count          = query.default_state_count;
    out_manifest.celestial_num        = query.default_celestial_id;
    out_manifest.celestial_type       = query.default_celestial_id;
    out_manifest.reserved             = 0U;
    out_manifest.exotic_flag          = (query.default_exotic_flag != 0U) ? 1U : 0U;
    out_manifest.loaded_from_external = 0U;
    sanitize_manifest_planet_name_st08(query.default_planet_name, out_manifest.planet_name);

    // 外部 CSV 参照 (存在しない場合は無エラーでフォールバック維持)
    if (query.csv_path != nullptr && query.csv_path[0] != '\0') {
        std::error_code ec;
        const std::filesystem::path csv_p(query.csv_path);
        if (std::filesystem::exists(csv_p, ec) && std::filesystem::is_regular_file(csv_p, ec) && !ec) {
            std::ifstream ifs(csv_p);
            if (ifs.is_open()) {
                std::string line;
                bool first_line = true;
                while (std::getline(ifs, line)) {
                    if (first_line) {
                        first_line = false;
                        if (line.size() >= 3U &&
                            static_cast<unsigned char>(line[0]) == 0xEFU &&
                            static_cast<unsigned char>(line[1]) == 0xBBU &&
                            static_cast<unsigned char>(line[2]) == 0xBFU) {
                            line.erase(0U, 3U);
                        }
                    }
                    const std::string trimmed = hsys_trim_ascii_01_fb(line);
                    if (trimmed.empty() || trimmed[0] == '#') continue;

                    std::vector<std::string> cols;
                    std::stringstream ss(trimmed);
                    std::string cell;
                    while (std::getline(ss, cell, ',')) {
                        cols.push_back(hsys_trim_ascii_01_fb(cell));
                    }
                    if (cols.size() < 6U) continue;
                    // ヘッダ行スキップ
                    if (!std::isdigit(static_cast<unsigned char>(cols[0][0]))) continue;

                    uint64_t ext_pid = 0ULL, ext_num = 0ULL, ext_type = 0ULL, ext_seed = 0ULL, ext_ex = 0ULL;
                    if (!hsys_parse_u64_01_fb(cols[0], ext_pid) ||
                        !hsys_parse_u64_01_fb(cols[1], ext_num) ||
                        !hsys_parse_u64_01_fb(cols[2], ext_type) ||
                        !hsys_parse_u64_01_fb(cols[4], ext_seed) ||
                        !hsys_parse_u64_01_fb(cols[5], ext_ex)) {
                        continue;
                    }
                    const uint8_t ext_ex_u8 = (ext_ex != 0ULL) ? 1U : 0U;
                    if (ext_type == static_cast<uint64_t>(query.default_celestial_id) &&
                        ext_ex_u8 == out_manifest.exotic_flag &&
                        ext_pid > 0ULL && ext_num > 0ULL && ext_num <= 65535ULL) {
                        out_manifest.planet_id_dec        = ext_pid;
                        out_manifest.celestial_num        = static_cast<uint16_t>(ext_num);
                        out_manifest.celestial_type       = static_cast<uint16_t>(ext_type);
                        out_manifest.planet_seed          = static_cast<uint32_t>(ext_seed);
                        out_manifest.exotic_flag          = ext_ex_u8;
                        out_manifest.loaded_from_external = 1U;
                        if (!cols[3].empty()) {
                            sanitize_manifest_planet_name_st08(cols[3].c_str(), out_manifest.planet_name);
                        }
                        break;
                    }
                }
            }
        }
    }

    format_planet_manifest_filenames_st08(out_manifest);
    return PASS_PACK_SUCCESS;
}

#endif // H_SYSTEM_FB_01_FB_DATA_MANIFEST_LOADER_HPP
