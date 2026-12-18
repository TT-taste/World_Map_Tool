// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef M_SYSTEM_FB_01_FB_GLB_CONTAINER_IO_HPP
#define M_SYSTEM_FB_01_FB_GLB_CONTAINER_IO_HPP

// ============================================================================
// M_system 機能ブロック 01: GLB コンテナ I/O・軽量厳密 JSON・ハッシュ・指紋解析
// 仕様書: src/M_system/01_FB_docs/01_FB_glb_container_io.md
// 責務:
//   - 外部ライブラリ非依存（C++23 標準のみ）で RFC 8259 準拠の軽量 JSON DOM /
//     パーサー / 無劣化シリアライザ（数値原文保持・エスケープ完全保持）を提供する。
//   - glTF 2.0 GLB コンテナの 12B ヘッダおよび任意チャンク列を 4 バイト境界規約
//     （JSON は 0x20、BIN/カスタムは 0x00）付きで厳格に検証・読込・書出する。
//   - SHA-256 / FNV-1a64 ハッシュ、メッシュ指紋、PBR 直接紐付き画像集合を抽出する。
// ============================================================================

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "../../ST/11_PUB_glb_mod_patcher.hpp"

// ----------------------------------------------------------------------------
// 1. UTF-8 パス変換 ＆ 安全ファイル I/O
// ----------------------------------------------------------------------------
inline std::filesystem::path msys_path_from_utf8_01_fb(const std::string& utf8_path) {
    if (utf8_path.empty()) {
        return std::filesystem::path();
    }
    const std::u8string u8(reinterpret_cast<const char8_t*>(utf8_path.data()), utf8_path.size());
    return std::filesystem::path(u8);
}

inline std::string msys_path_to_utf8_01_fb(const std::filesystem::path& p) {
    const std::u8string u8 = p.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

inline bool msys_read_binary_file_01_fb(
    const std::string& utf8_path,
    std::vector<uint8_t>& out_bytes,
    std::string& out_err
) {
    out_bytes.clear();
    if (utf8_path.empty()) {
        out_err = "Empty file path";
        return false;
    }
    const std::filesystem::path p = msys_path_from_utf8_01_fb(utf8_path);
    std::error_code ec;
    if (!std::filesystem::exists(p, ec) || !std::filesystem::is_regular_file(p, ec)) {
        out_err = "File not found: " + utf8_path;
        return false;
    }
    const uintmax_t sz = std::filesystem::file_size(p, ec);
    if (ec) {
        out_err = "Failed to query file size: " + utf8_path;
        return false;
    }
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs.is_open()) {
        out_err = "Failed to open file for reading: " + utf8_path;
        return false;
    }
    out_bytes.resize(static_cast<size_t>(sz));
    if (sz > 0U) {
        ifs.read(reinterpret_cast<char*>(out_bytes.data()), static_cast<std::streamsize>(sz));
        if (!ifs) {
            out_bytes.clear();
            out_err = "Failed to read file bytes: " + utf8_path;
            return false;
        }
    }
    return true;
}

inline bool msys_write_binary_file_01_fb(
    const std::string& utf8_path,
    const uint8_t* data,
    size_t size,
    std::string& out_err
) {
    if (utf8_path.empty()) {
        out_err = "Empty output file path";
        return false;
    }
    const std::filesystem::path p = msys_path_from_utf8_01_fb(utf8_path);
    std::error_code ec;
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path(), ec);
        if (ec) {
            out_err = "Failed to create parent directory for: " + utf8_path;
            return false;
        }
    }
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        out_err = "Failed to open file for writing: " + utf8_path;
        return false;
    }
    if (size > 0U && data != nullptr) {
        ofs.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
    }
    ofs.flush();
    if (!ofs) {
        out_err = "Failed while writing file: " + utf8_path;
        return false;
    }
    return true;
}

inline bool msys_write_text_file_01_fb(
    const std::string& utf8_path,
    const std::string& text,
    std::string& out_err
) {
    return msys_write_binary_file_01_fb(
        utf8_path,
        reinterpret_cast<const uint8_t*>(text.data()),
        text.size(),
        out_err
    );
}

inline bool msys_read_text_file_01_fb(
    const std::string& utf8_path,
    std::string& out_text,
    std::string& out_err
) {
    std::vector<uint8_t> raw;
    if (!msys_read_binary_file_01_fb(utf8_path, raw, out_err)) {
        return false;
    }
    // UTF-8 BOM が含まれる場合のみ安全に除去
    size_t start = 0U;
    if (raw.size() >= 3U && raw[0] == 0xEFU && raw[1] == 0xBBU && raw[2] == 0xBFU) {
        start = 3U;
    }
    out_text.assign(reinterpret_cast<const char*>(raw.data() + start), raw.size() - start);
    return true;
}

// ----------------------------------------------------------------------------
// 2. リトルエンディアン読書き・FNV-1a64・FIPS 180-4 SHA-256
// ----------------------------------------------------------------------------
inline uint32_t msys_read_u32_le_01_fb(const uint8_t* p) noexcept {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8U) |
           (static_cast<uint32_t>(p[2]) << 16U) |
           (static_cast<uint32_t>(p[3]) << 24U);
}

inline void msys_write_u32_le_01_fb(uint8_t* p, uint32_t v) noexcept {
    p[0] = static_cast<uint8_t>(v & 0xFFU);
    p[1] = static_cast<uint8_t>((v >> 8U) & 0xFFU);
    p[2] = static_cast<uint8_t>((v >> 16U) & 0xFFU);
    p[3] = static_cast<uint8_t>((v >> 24U) & 0xFFU);
}

inline uint64_t msys_fnv1a64_01_fb(const uint8_t* data, size_t size) noexcept {
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0U; i < size; ++i) {
        h ^= static_cast<uint64_t>(data[i]);
        h *= 1099511628211ULL;
    }
    return h;
}

inline std::string msys_sha256_hex_01_fb(const uint8_t* data, size_t size) {
    static constexpr uint32_t kRoundK[64] = {
        0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
        0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
        0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
        0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
        0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
        0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
        0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
        0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U
    };
    auto rotr = [](uint32_t x, uint32_t n) noexcept -> uint32_t {
        return (x >> n) | (x << (32U - n));
    };

    std::array<uint32_t, 8> h = {
        0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
        0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U
    };

    const uint64_t bit_len = static_cast<uint64_t>(size) * 8ULL;
    const size_t rem = (size + 1U) % 64U;
    const size_t pad_zeros = (rem <= 56U) ? (56U - rem) : (120U - rem);
    const size_t padded_size = size + 1U + pad_zeros + 8U;

    auto byte_at = [&](size_t idx) noexcept -> uint8_t {
        if (idx < size) {
            return data[idx];
        }
        if (idx == size) {
            return 0x80U;
        }
        if (idx < padded_size - 8U) {
            return 0x00U;
        }
        const size_t shift = (padded_size - 1U - idx) * 8U;
        return static_cast<uint8_t>((bit_len >> shift) & 0xFFULL);
    };

    uint32_t w[64]{};
    for (size_t blk = 0U; blk < padded_size; blk += 64U) {
        for (size_t t = 0U; t < 16U; ++t) {
            const size_t p = blk + t * 4U;
            w[t] = (static_cast<uint32_t>(byte_at(p + 0U)) << 24U) |
                   (static_cast<uint32_t>(byte_at(p + 1U)) << 16U) |
                   (static_cast<uint32_t>(byte_at(p + 2U)) << 8U) |
                   static_cast<uint32_t>(byte_at(p + 3U));
        }
        for (size_t t = 16U; t < 64U; ++t) {
            const uint32_t s0 = rotr(w[t - 15U], 7U) ^ rotr(w[t - 15U], 18U) ^ (w[t - 15U] >> 3U);
            const uint32_t s1 = rotr(w[t - 2U], 17U) ^ rotr(w[t - 2U], 19U) ^ (w[t - 2U] >> 10U);
            w[t] = w[t - 16U] + s0 + w[t - 7U] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
        uint32_t e = h[4], f = h[5], g = h[6], hv = h[7];
        for (size_t t = 0U; t < 64U; ++t) {
            const uint32_t S1 = rotr(e, 6U) ^ rotr(e, 11U) ^ rotr(e, 25U);
            const uint32_t ch = (e & f) ^ ((~e) & g);
            const uint32_t temp1 = hv + S1 + ch + kRoundK[t] + w[t];
            const uint32_t S0 = rotr(a, 2U) ^ rotr(a, 13U) ^ rotr(a, 22U);
            const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const uint32_t temp2 = S0 + maj;
            hv = g;
            g = f;
            f = e;
            e = d + temp1;
            d = c;
            c = b;
            b = a;
            a = temp1 + temp2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
        h[4] += e; h[5] += f; h[6] += g; h[7] += hv;
    }

    static constexpr char kHex[] = "0123456789abcdef";
    std::string out(64U, '0');
    for (size_t i = 0U; i < 8U; ++i) {
        for (size_t j = 0U; j < 8U; ++j) {
            out[i * 8U + j] = kHex[(h[i] >> ((7U - j) * 4U)) & 0xFU];
        }
    }
    return out;
}

inline std::string msys_hex_u32_01_fb(uint32_t v) {
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "0x%08X", v);
    return std::string(buf);
}

inline std::string msys_hex_u64_01_fb(uint64_t v) {
    char buf[24]{};
    std::snprintf(buf, sizeof(buf), "0x%016llX", static_cast<unsigned long long>(v));
    return std::string(buf);
}

inline std::string msys_chunk_tag_safe_01_fb(uint32_t type_u32) {
    std::string tag;
    for (int i = 0; i < 4; ++i) {
        const unsigned char c = static_cast<unsigned char>((type_u32 >> (i * 8)) & 0xFFU);
        if (c == 0U) {
            continue;
        }
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '_' || c == '-') {
            tag.push_back(static_cast<char>(c));
        } else {
            char buf[8]{};
            std::snprintf(buf, sizeof(buf), "_%02X", static_cast<unsigned int>(c));
            tag += buf;
        }
    }
    if (tag.empty()) {
        tag = "CHUNK";
    }
    return tag;
}

inline std::string msys_chunk_tag_display_01_fb(uint32_t type_u32) {
    std::string out;
    for (int i = 0; i < 4; ++i) {
        const unsigned char c = static_cast<unsigned char>((type_u32 >> (i * 8)) & 0xFFU);
        if (c == 0U) {
            out += "\\0";
        } else if (c >= 0x20U && c < 0x7FU) {
            out.push_back(static_cast<char>(c));
        } else {
            char buf[8]{};
            std::snprintf(buf, sizeof(buf), "\\x%02X", static_cast<unsigned int>(c));
            out += buf;
        }
    }
    return out;
}

// ----------------------------------------------------------------------------
// 3. 軽量厳密 JSON DOM / RFC 8259 パーサー / 無劣化シリアライザ
// ----------------------------------------------------------------------------
struct GlbJsonValue {
    enum class Kind : uint8_t {
        Null = 0,
        Bool,
        Number,
        String,
        Array,
        Object
    };

    Kind kind = Kind::Null;
    bool bool_val = false;
    std::string raw_num = "0";
    std::string str_val;
    std::vector<GlbJsonValue> arr_val;
    std::vector<std::pair<std::string, GlbJsonValue>> obj_val;

    static GlbJsonValue make_null() {
        return GlbJsonValue{};
    }
    static GlbJsonValue make_bool(bool b) {
        GlbJsonValue v;
        v.kind = Kind::Bool;
        v.bool_val = b;
        return v;
    }
    static GlbJsonValue make_int(int64_t n) {
        GlbJsonValue v;
        v.kind = Kind::Number;
        v.raw_num = std::to_string(n);
        return v;
    }
    static GlbJsonValue make_uint(uint64_t n) {
        GlbJsonValue v;
        v.kind = Kind::Number;
        v.raw_num = std::to_string(n);
        return v;
    }
    static GlbJsonValue make_double(double d) {
        GlbJsonValue v;
        v.kind = Kind::Number;
        if (!std::isfinite(d)) {
            v.raw_num = "0";
            return v;
        }
        char buf[64]{};
        const auto res = std::to_chars(buf, buf + sizeof(buf), d);
        if (res.ec == std::errc{}) {
            v.raw_num.assign(buf, res.ptr);
        } else {
            std::snprintf(buf, sizeof(buf), "%.17g", d);
            v.raw_num = buf;
        }
        return v;
    }
    static GlbJsonValue make_string(std::string s) {
        GlbJsonValue v;
        v.kind = Kind::String;
        v.str_val = std::move(s);
        return v;
    }
    static GlbJsonValue make_array() {
        GlbJsonValue v;
        v.kind = Kind::Array;
        return v;
    }
    static GlbJsonValue make_object() {
        GlbJsonValue v;
        v.kind = Kind::Object;
        return v;
    }

    bool is_null() const noexcept { return kind == Kind::Null; }
    bool is_bool() const noexcept { return kind == Kind::Bool; }
    bool is_number() const noexcept { return kind == Kind::Number; }
    bool is_string() const noexcept { return kind == Kind::String; }
    bool is_array() const noexcept { return kind == Kind::Array; }
    bool is_object() const noexcept { return kind == Kind::Object; }

    bool as_int64(int64_t& out) const noexcept {
        if (kind != Kind::Number || raw_num.empty()) return false;
        const char* b = raw_num.data();
        const char* e = b + raw_num.size();
        int64_t tmp = 0;
        const auto r = std::from_chars(b, e, tmp);
        if (r.ec == std::errc{} && r.ptr == e) {
            out = tmp;
            return true;
        }
        double d = 0.0;
        if (!as_double(d) || !std::isfinite(d)) return false;
        if (std::floor(d) != d) return false;
        out = static_cast<int64_t>(d);
        return true;
    }

    bool as_uint64(uint64_t& out) const noexcept {
        int64_t sv = 0;
        if (as_int64(sv) && sv >= 0) {
            out = static_cast<uint64_t>(sv);
            return true;
        }
        if (kind != Kind::Number || raw_num.empty()) return false;
        uint64_t uv = 0;
        const char* b = raw_num.data();
        const char* e = b + raw_num.size();
        const auto r = std::from_chars(b, e, uv);
        if (r.ec == std::errc{} && r.ptr == e) {
            out = uv;
            return true;
        }
        return false;
    }

    bool as_double(double& out) const noexcept {
        if (kind != Kind::Number || raw_num.empty()) return false;
        char* endp = nullptr;
        const double d = std::strtod(raw_num.c_str(), &endp);
        if (endp == raw_num.c_str() || *endp != '\0') {
            return false;
        }
        out = d;
        return true;
    }

    const GlbJsonValue* find(const std::string& key) const noexcept {
        if (kind != Kind::Object) return nullptr;
        for (const auto& kv : obj_val) {
            if (kv.first == key) {
                return &kv.second;
            }
        }
        return nullptr;
    }

    GlbJsonValue* find_mut(const std::string& key) noexcept {
        if (kind != Kind::Object) return nullptr;
        for (auto& kv : obj_val) {
            if (kv.first == key) {
                return &kv.second;
            }
        }
        return nullptr;
    }

    GlbJsonValue& set_or_replace(const std::string& key, GlbJsonValue val) {
        if (kind != Kind::Object) {
            kind = Kind::Object;
            obj_val.clear();
        }
        for (auto& kv : obj_val) {
            if (kv.first == key) {
                kv.second = std::move(val);
                return kv.second;
            }
        }
        obj_val.emplace_back(key, std::move(val));
        return obj_val.back().second;
    }

    bool erase_key(const std::string& key) {
        if (kind != Kind::Object) return false;
        for (size_t i = 0U; i < obj_val.size(); ++i) {
            if (obj_val[i].first == key) {
                obj_val.erase(obj_val.begin() + static_cast<std::ptrdiff_t>(i));
                return true;
            }
        }
        return false;
    }

    bool equals(const GlbJsonValue& other) const noexcept {
        if (kind != other.kind) return false;
        switch (kind) {
            case Kind::Null:   return true;
            case Kind::Bool:   return bool_val == other.bool_val;
            case Kind::String: return str_val == other.str_val;
            case Kind::Number: {
                if (raw_num == other.raw_num) return true;
                double a = 0.0, b = 0.0;
                if (as_double(a) && other.as_double(b)) {
                    return a == b;
                }
                return false;
            }
            case Kind::Array: {
                if (arr_val.size() != other.arr_val.size()) return false;
                for (size_t i = 0U; i < arr_val.size(); ++i) {
                    if (!arr_val[i].equals(other.arr_val[i])) return false;
                }
                return true;
            }
            case Kind::Object: {
                if (obj_val.size() != other.obj_val.size()) return false;
                for (const auto& kv : obj_val) {
                    const GlbJsonValue* rhs = other.find(kv.first);
                    if (rhs == nullptr || !kv.second.equals(*rhs)) return false;
                }
                return true;
            }
        }
        return false;
    }
};

namespace msys_json_detail {

struct Parser {
    const std::string& src;
    size_t pos = 0U;
    size_t line = 1U;
    size_t col = 1U;
    std::string err;

    bool set_error(const std::string& msg) {
        if (err.empty()) {
            char buf[64]{};
            std::snprintf(buf, sizeof(buf), " (line %zu, col %zu)", line, col);
            err = msg + buf;
        }
        return false;
    }

    void advance() noexcept {
        if (pos < src.size()) {
            if (src[pos] == '\n') {
                ++line;
                col = 1U;
            } else {
                ++col;
            }
            ++pos;
        }
    }

    void skip_ws() noexcept {
        while (pos < src.size()) {
            const char c = src[pos];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                advance();
            } else {
                break;
            }
        }
    }

    static bool append_utf8(uint32_t cp, std::string& dst) {
        if (cp <= 0x7FU) {
            dst.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FFU) {
            dst.push_back(static_cast<char>(0xC0U | (cp >> 6U)));
            dst.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
        } else if (cp <= 0xFFFFU) {
            dst.push_back(static_cast<char>(0xE0U | (cp >> 12U)));
            dst.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
            dst.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
        } else if (cp <= 0x10FFFFU) {
            dst.push_back(static_cast<char>(0xF0U | (cp >> 18U)));
            dst.push_back(static_cast<char>(0x80U | ((cp >> 12U) & 0x3FU)));
            dst.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
            dst.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
        } else {
            return false;
        }
        return true;
    }

    bool parse_hex4(uint32_t& out_u16) {
        uint32_t v = 0U;
        for (int i = 0; i < 4; ++i) {
            if (pos >= src.size()) return set_error("Truncated \\uXXXX escape");
            const char c = src[pos];
            advance();
            v <<= 4U;
            if (c >= '0' && c <= '9') v |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<uint32_t>(10 + (c - 'a'));
            else if (c >= 'A' && c <= 'F') v |= static_cast<uint32_t>(10 + (c - 'A'));
            else return set_error("Invalid hex digit in \\uXXXX escape");
        }
        out_u16 = v;
        return true;
    }

    bool parse_string(std::string& out) {
        if (pos >= src.size() || src[pos] != '"') return set_error("Expected '\"'");
        advance();
        out.clear();
        while (pos < src.size()) {
            const unsigned char uc = static_cast<unsigned char>(src[pos]);
            if (uc == '"') {
                advance();
                return true;
            }
            if (uc < 0x20U) {
                return set_error("Unescaped control character in JSON string");
            }
            if (uc == '\\') {
                advance();
                if (pos >= src.size()) return set_error("Unterminated escape sequence");
                const char esc = src[pos];
                advance();
                switch (esc) {
                    case '"':  out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/'); break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    case 'u': {
                        uint32_t hi = 0U;
                        if (!parse_hex4(hi)) return false;
                        if (hi >= 0xD800U && hi <= 0xDBFFU) {
                            if (pos + 2U <= src.size() && src[pos] == '\\' && src[pos + 1U] == 'u') {
                                advance();
                                advance();
                                uint32_t lo = 0U;
                                if (!parse_hex4(lo)) return false;
                                if (lo < 0xDC00U || lo > 0xDFFFU) {
                                    return set_error("Invalid low surrogate pair");
                                }
                                const uint32_t cp = 0x10000U + (((hi - 0xD800U) << 10U) | (lo - 0xDC00U));
                                append_utf8(cp, out);
                            } else {
                                return set_error("Lone high surrogate in JSON string");
                            }
                        } else if (hi >= 0xDC00U && hi <= 0xDFFFU) {
                            return set_error("Unexpected low surrogate in JSON string");
                        } else {
                            append_utf8(hi, out);
                        }
                        break;
                    }
                    default:
                        return set_error("Invalid escape sequence in JSON string");
                }
            } else {
                out.push_back(static_cast<char>(uc));
                advance();
            }
        }
        return set_error("Unterminated JSON string");
    }

    bool parse_number(GlbJsonValue& out) {
        const size_t start = pos;
        if (pos < src.size() && src[pos] == '-') {
            advance();
        }
        if (pos >= src.size()) return set_error("Invalid JSON number");
        if (src[pos] == '0') {
            advance();
            if (pos < src.size() && src[pos] >= '0' && src[pos] <= '9') {
                return set_error("Leading zero in JSON number");
            }
        } else if (src[pos] >= '1' && src[pos] <= '9') {
            while (pos < src.size() && src[pos] >= '0' && src[pos] <= '9') {
                advance();
            }
        } else {
            return set_error("Expected digit in JSON number");
        }
        if (pos < src.size() && src[pos] == '.') {
            advance();
            if (pos >= src.size() || src[pos] < '0' || src[pos] > '9') {
                return set_error("Expected fraction digit in JSON number");
            }
            while (pos < src.size() && src[pos] >= '0' && src[pos] <= '9') {
                advance();
            }
        }
        if (pos < src.size() && (src[pos] == 'e' || src[pos] == 'E')) {
            advance();
            if (pos < src.size() && (src[pos] == '+' || src[pos] == '-')) {
                advance();
            }
            if (pos >= src.size() || src[pos] < '0' || src[pos] > '9') {
                return set_error("Expected exponent digit in JSON number");
            }
            while (pos < src.size() && src[pos] >= '0' && src[pos] <= '9') {
                advance();
            }
        }
        out.kind = GlbJsonValue::Kind::Number;
        out.raw_num = src.substr(start, pos - start);
        return true;
    }

    bool parse_value(GlbJsonValue& out, int depth) {
        if (depth > 256) return set_error("JSON nesting depth exceeded 256");
        skip_ws();
        if (pos >= src.size()) return set_error("Unexpected end of JSON input");
        const char c = src[pos];
        if (c == '"') {
            out = GlbJsonValue{};
            out.kind = GlbJsonValue::Kind::String;
            return parse_string(out.str_val);
        }
        if (c == '{') {
            advance();
            skip_ws();
            out = GlbJsonValue::make_object();
            if (pos < src.size() && src[pos] == '}') {
                advance();
                return true;
            }
            while (true) {
                skip_ws();
                std::string k;
                if (!parse_string(k)) return false;
                skip_ws();
                if (pos >= src.size() || src[pos] != ':') return set_error("Expected ':' after object key");
                advance();
                GlbJsonValue val;
                if (!parse_value(val, depth + 1)) return false;
                out.set_or_replace(k, std::move(val));
                skip_ws();
                if (pos >= src.size()) return set_error("Unterminated JSON object");
                if (src[pos] == '}') {
                    advance();
                    return true;
                }
                if (src[pos] != ',') return set_error("Expected ',' or '}' in JSON object");
                advance();
            }
        }
        if (c == '[') {
            advance();
            skip_ws();
            out = GlbJsonValue::make_array();
            if (pos < src.size() && src[pos] == ']') {
                advance();
                return true;
            }
            while (true) {
                GlbJsonValue elem;
                if (!parse_value(elem, depth + 1)) return false;
                out.arr_val.push_back(std::move(elem));
                skip_ws();
                if (pos >= src.size()) return set_error("Unterminated JSON array");
                if (src[pos] == ']') {
                    advance();
                    return true;
                }
                if (src[pos] != ',') return set_error("Expected ',' or ']' in JSON array");
                advance();
            }
        }
        if (c == 't') {
            if (src.compare(pos, 4U, "true") == 0) {
                for (int i = 0; i < 4; ++i) advance();
                out = GlbJsonValue::make_bool(true);
                return true;
            }
            return set_error("Invalid literal starting with 't'");
        }
        if (c == 'f') {
            if (src.compare(pos, 5U, "false") == 0) {
                for (int i = 0; i < 5; ++i) advance();
                out = GlbJsonValue::make_bool(false);
                return true;
            }
            return set_error("Invalid literal starting with 'f'");
        }
        if (c == 'n') {
            if (src.compare(pos, 4U, "null") == 0) {
                for (int i = 0; i < 4; ++i) advance();
                out = GlbJsonValue::make_null();
                return true;
            }
            return set_error("Invalid literal starting with 'n'");
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            out = GlbJsonValue{};
            return parse_number(out);
        }
        return set_error("Unexpected token in JSON");
    }
};

inline void serialize_string(const std::string& s, std::string& dst) {
    dst.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"':  dst += "\\\""; break;
            case '\\': dst += "\\\\"; break;
            case '\b': dst += "\\b"; break;
            case '\f': dst += "\\f"; break;
            case '\n': dst += "\\n"; break;
            case '\r': dst += "\\r"; break;
            case '\t': dst += "\\t"; break;
            default:
                if (c < 0x20U) {
                    char buf[8]{};
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned int>(c));
                    dst += buf;
                } else {
                    dst.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    dst.push_back('"');
}

inline void serialize_impl(const GlbJsonValue& v, bool pretty, int indent, std::string& dst) {
    auto write_indent = [&](int lvl) {
        dst.append(static_cast<size_t>(lvl * 2), ' ');
    };
    switch (v.kind) {
        case GlbJsonValue::Kind::Null:
            dst += "null";
            break;
        case GlbJsonValue::Kind::Bool:
            dst += (v.bool_val ? "true" : "false");
            break;
        case GlbJsonValue::Kind::Number:
            dst += (v.raw_num.empty() ? "0" : v.raw_num);
            break;
        case GlbJsonValue::Kind::String:
            serialize_string(v.str_val, dst);
            break;
        case GlbJsonValue::Kind::Array: {
            if (v.arr_val.empty()) {
                dst += "[]";
                break;
            }
            dst.push_back('[');
            if (pretty) dst.push_back('\n');
            for (size_t i = 0U; i < v.arr_val.size(); ++i) {
                if (pretty) write_indent(indent + 1);
                serialize_impl(v.arr_val[i], pretty, indent + 1, dst);
                if (i + 1U < v.arr_val.size()) dst.push_back(',');
                if (pretty) dst.push_back('\n');
            }
            if (pretty) write_indent(indent);
            dst.push_back(']');
            break;
        }
        case GlbJsonValue::Kind::Object: {
            if (v.obj_val.empty()) {
                dst += "{}";
                break;
            }
            dst.push_back('{');
            if (pretty) dst.push_back('\n');
            for (size_t i = 0U; i < v.obj_val.size(); ++i) {
                if (pretty) write_indent(indent + 1);
                serialize_string(v.obj_val[i].first, dst);
                dst.push_back(':');
                if (pretty) dst.push_back(' ');
                serialize_impl(v.obj_val[i].second, pretty, indent + 1, dst);
                if (i + 1U < v.obj_val.size()) dst.push_back(',');
                if (pretty) dst.push_back('\n');
            }
            if (pretty) write_indent(indent);
            dst.push_back('}');
            break;
        }
    }
}

} // namespace msys_json_detail

inline bool msys_json_parse_01_fb(
    const std::string& text,
    GlbJsonValue& out_val,
    std::string& out_err
) {
    out_err.clear();
    msys_json_detail::Parser p{text, 0U, 1U, 1U, {}};
    if (!p.parse_value(out_val, 0)) {
        out_err = p.err;
        return false;
    }
    p.skip_ws();
    if (p.pos != text.size()) {
        p.set_error("Trailing data after root JSON value");
        out_err = p.err;
        return false;
    }
    return true;
}

inline std::string msys_json_serialize_01_fb(const GlbJsonValue& val, bool pretty) {
    std::string out;
    out.reserve(1024U);
    msys_json_detail::serialize_impl(val, pretty, 0, out);
    if (pretty) {
        out.push_back('\n');
    }
    return out;
}

// ----------------------------------------------------------------------------
// 4. GLB コンテナ構造体・読込・書出
// ----------------------------------------------------------------------------
struct GlbChunkRawST {
    uint32_t             chunk_index = 0U;
    uint32_t             chunk_type  = 0U;
    uint64_t             file_offset = 0ULL;
    std::vector<uint8_t> payload;
};

struct GlbContainerST {
    uint32_t                   version = GLB_MOD_VERSION_U32;
    uint64_t                   total_file_bytes = 0ULL;
    uint64_t                   file_fnv1a64 = 0ULL;
    std::string                file_sha256;
    bool                       alignment_ok = false;
    std::vector<GlbChunkRawST> chunks;
};

inline GlbModDiagCode msys_read_glb_01_fb(
    const std::string& utf8_path,
    GlbContainerST& out_glb,
    std::string& out_err
) {
    out_glb = GlbContainerST{};
    std::vector<uint8_t> raw;
    if (!msys_read_binary_file_01_fb(utf8_path, raw, out_err)) {
        return FAIL_GLB_MOD_IO_ERROR;
    }
    if (raw.size() < 20U) {
        out_err = "GLB file is smaller than 20 bytes: " + utf8_path;
        return FAIL_GLB_MOD_GLB_CORRUPT;
    }
    const uint32_t magic     = msys_read_u32_le_01_fb(raw.data() + 0U);
    const uint32_t version   = msys_read_u32_le_01_fb(raw.data() + 4U);
    const uint32_t total_len = msys_read_u32_le_01_fb(raw.data() + 8U);
    if (magic != GLB_MOD_MAGIC_U32 || version != GLB_MOD_VERSION_U32 ||
        static_cast<size_t>(total_len) != raw.size()) {
        out_err = "Invalid GLB header (magic/version/length mismatch): " + utf8_path;
        return FAIL_GLB_MOD_GLB_CORRUPT;
    }

    out_glb.version          = version;
    out_glb.total_file_bytes = raw.size();
    out_glb.file_fnv1a64     = msys_fnv1a64_01_fb(raw.data(), raw.size());
    out_glb.file_sha256      = msys_sha256_hex_01_fb(raw.data(), raw.size());
    out_glb.alignment_ok     = true;

    size_t off = 12U;
    uint32_t idx = 0U;
    while (off < raw.size()) {
        if (off + 8U > raw.size()) {
            out_glb.alignment_ok = false;
            out_err = "Truncated GLB chunk header at offset " + std::to_string(off);
            return FAIL_GLB_MOD_GLB_CORRUPT;
        }
        const uint32_t clen  = msys_read_u32_le_01_fb(raw.data() + off);
        const uint32_t ctype = msys_read_u32_le_01_fb(raw.data() + off + 4U);
        if ((clen & 3U) != 0U || off + 8U + static_cast<size_t>(clen) > raw.size()) {
            out_glb.alignment_ok = false;
            out_err = "Unaligned or out-of-bounds GLB chunk at index " + std::to_string(idx);
            return FAIL_GLB_MOD_GLB_CORRUPT;
        }
        if (idx == 0U && ctype != GLB_MOD_CHUNK_JSON_U32) {
            out_err = "Chunk 0 must be JSON in GLB";
            return FAIL_GLB_MOD_GLB_CORRUPT;
        }
        GlbChunkRawST ch;
        ch.chunk_index = idx;
        ch.chunk_type  = ctype;
        ch.file_offset = off;
        ch.payload.assign(
            raw.begin() + static_cast<std::ptrdiff_t>(off + 8U),
            raw.begin() + static_cast<std::ptrdiff_t>(off + 8U + static_cast<size_t>(clen))
        );
        out_glb.chunks.push_back(std::move(ch));
        off += 8U + static_cast<size_t>(clen);
        ++idx;
    }

    if (out_glb.chunks.empty()) {
        out_err = "GLB contains no chunks";
        return FAIL_GLB_MOD_GLB_CORRUPT;
    }
    return PASS_GLB_MOD_SUCCESS;
}

inline GlbModDiagCode msys_parse_chunk0_json_01_fb(
    const GlbContainerST& glb,
    GlbJsonValue& out_root,
    std::string& out_err
) {
    if (glb.chunks.empty() || glb.chunks[0].chunk_type != GLB_MOD_CHUNK_JSON_U32) {
        out_err = "Missing JSON chunk 0";
        return FAIL_GLB_MOD_GLB_CORRUPT;
    }
    const auto& p = glb.chunks[0].payload;
    size_t len = p.size();
    while (len > 0U && (p[len - 1U] == 0x20U || p[len - 1U] == 0x00U)) {
        --len;
    }
    const std::string json_str(reinterpret_cast<const char*>(p.data()), len);
    if (!msys_json_parse_01_fb(json_str, out_root, out_err)) {
        return FAIL_GLB_MOD_JSON_SYNTAX;
    }
    if (!out_root.is_object()) {
        out_err = "Chunk 0 root JSON value is not an object";
        return FAIL_GLB_MOD_JSON_SYNTAX;
    }
    return PASS_GLB_MOD_SUCCESS;
}

inline GlbModDiagCode msys_write_glb_01_fb(
    const std::string& utf8_path,
    const GlbContainerST& glb,
    std::vector<uint8_t>& out_written_bytes,
    std::string& out_err
) {
    out_written_bytes.clear();
    if (glb.chunks.empty() || glb.chunks[0].chunk_type != GLB_MOD_CHUNK_JSON_U32) {
        out_err = "Cannot write GLB without Chunk 0 JSON";
        return FAIL_GLB_MOD_INJECT_ERROR;
    }

    size_t total_size = 12U;
    for (size_t i = 0U; i < glb.chunks.size(); ++i) {
        const size_t raw_len = glb.chunks[i].payload.size();
        const size_t padded  = (raw_len + 3U) & ~size_t{3};
        total_size += 8U + padded;
        if (total_size > 0xFFFFFFFFULL) {
            out_err = "Output GLB exceeds 4 GiB limit";
            return FAIL_GLB_MOD_INJECT_ERROR;
        }
    }

    out_written_bytes.reserve(total_size);
    uint8_t hdr[12]{};
    msys_write_u32_le_01_fb(hdr + 0U, GLB_MOD_MAGIC_U32);
    msys_write_u32_le_01_fb(hdr + 4U, GLB_MOD_VERSION_U32);
    msys_write_u32_le_01_fb(hdr + 8U, static_cast<uint32_t>(total_size));
    out_written_bytes.insert(out_written_bytes.end(), hdr, hdr + 12U);

    for (size_t i = 0U; i < glb.chunks.size(); ++i) {
        const auto& ch = glb.chunks[i];
        const size_t raw_len = ch.payload.size();
        const size_t padded  = (raw_len + 3U) & ~size_t{3};
        uint8_t chdr[8]{};
        msys_write_u32_le_01_fb(chdr + 0U, static_cast<uint32_t>(padded));
        msys_write_u32_le_01_fb(chdr + 4U, ch.chunk_type);
        out_written_bytes.insert(out_written_bytes.end(), chdr, chdr + 8U);
        out_written_bytes.insert(out_written_bytes.end(), ch.payload.begin(), ch.payload.end());
        const uint8_t pad_byte = (ch.chunk_type == GLB_MOD_CHUNK_JSON_U32) ? 0x20U : 0x00U;
        for (size_t p = raw_len; p < padded; ++p) {
            out_written_bytes.push_back(pad_byte);
        }
    }

    if (!msys_write_binary_file_01_fb(utf8_path, out_written_bytes.data(), out_written_bytes.size(), out_err)) {
        return FAIL_GLB_MOD_IO_ERROR;
    }
    return PASS_GLB_MOD_SUCCESS;
}

// ----------------------------------------------------------------------------
// 5. PBR 紐付き画像集合抽出 ＆ メッシュ・UV 指紋解析
// ----------------------------------------------------------------------------
namespace msys_gltf_detail {

inline bool contains_ci(const std::string& hay, const char* needle) noexcept {
    const size_t nlen = std::strlen(needle);
    if (nlen == 0U || hay.size() < nlen) return false;
    for (size_t i = 0U; i + nlen <= hay.size(); ++i) {
        bool ok = true;
        for (size_t j = 0U; j < nlen; ++j) {
            unsigned char ca = static_cast<unsigned char>(hay[i + j]);
            unsigned char cb = static_cast<unsigned char>(needle[j]);
            if (ca >= 'A' && ca <= 'Z') ca = static_cast<unsigned char>(ca - 'A' + 'a');
            if (cb >= 'A' && cb <= 'Z') cb = static_cast<unsigned char>(cb - 'A' + 'a');
            if (ca != cb) {
                ok = false;
                break;
            }
        }
        if (ok) return true;
    }
    return false;
}

inline void collect_tex_indices_recursive(
    const GlbJsonValue& val,
    bool parent_is_texture_ref,
    std::set<uint32_t>& out_tex_indices
) {
    if (val.is_object()) {
        if (parent_is_texture_ref) {
            const GlbJsonValue* idx_v = val.find("index");
            uint64_t uv = 0U;
            if (idx_v != nullptr && idx_v->as_uint64(uv)) {
                out_tex_indices.insert(static_cast<uint32_t>(uv));
            }
        }
        for (const auto& kv : val.obj_val) {
            const bool is_tex_key = contains_ci(kv.first, "texture");
            collect_tex_indices_recursive(kv.second, is_tex_key, out_tex_indices);
        }
    } else if (val.is_array()) {
        for (const auto& el : val.arr_val) {
            collect_tex_indices_recursive(el, parent_is_texture_ref, out_tex_indices);
        }
    }
}

inline void collect_texture_image_sources(
    const GlbJsonValue& tex_obj,
    std::set<uint32_t>& out_img_indices
) {
    if (!tex_obj.is_object()) return;
    const GlbJsonValue* src_v = tex_obj.find("source");
    uint64_t uv = 0U;
    if (src_v != nullptr && src_v->as_uint64(uv)) {
        out_img_indices.insert(static_cast<uint32_t>(uv));
    }
    const GlbJsonValue* ext_v = tex_obj.find("extensions");
    if (ext_v != nullptr && ext_v->is_object()) {
        for (const auto& kv : ext_v->obj_val) {
            if (kv.second.is_object()) {
                const GlbJsonValue* esrc = kv.second.find("source");
                uint64_t euv = 0U;
                if (esrc != nullptr && esrc->as_uint64(euv)) {
                    out_img_indices.insert(static_cast<uint32_t>(euv));
                }
            }
        }
    }
}

} // namespace msys_gltf_detail

inline std::set<uint32_t> msys_collect_pbr_bound_images_01_fb(const GlbJsonValue& root) {
    std::set<uint32_t> pbr_tex_indices;
    const GlbJsonValue* mats = root.find("materials");
    if (mats != nullptr && mats->is_array()) {
        for (const auto& mat : mats->arr_val) {
            msys_gltf_detail::collect_tex_indices_recursive(mat, false, pbr_tex_indices);
        }
    }
    std::set<uint32_t> pbr_img_indices;
    const GlbJsonValue* texs = root.find("textures");
    if (texs != nullptr && texs->is_array()) {
        for (uint32_t t_idx : pbr_tex_indices) {
            if (static_cast<size_t>(t_idx) < texs->arr_val.size()) {
                msys_gltf_detail::collect_texture_image_sources(texs->arr_val[t_idx], pbr_img_indices);
            }
        }
    }
    return pbr_img_indices;
}

inline GlbModMeshFingerprintST msys_extract_mesh_fingerprint_01_fb(const GlbJsonValue& root) {
    GlbModMeshFingerprintST fp{};
    const GlbJsonValue* nodes = root.find("nodes");
    if (nodes != nullptr && nodes->is_array()) {
        fp.node_count = static_cast<uint32_t>(nodes->arr_val.size());
    }
    const GlbJsonValue* ext_used = root.find("extensionsUsed");
    if (ext_used != nullptr && ext_used->is_array()) {
        for (const auto& e : ext_used->arr_val) {
            if (e.is_string() && e.str_val == "KHR_draco_mesh_compression") {
                fp.has_draco_extension = 1U;
                break;
            }
        }
    }
    const GlbJsonValue* accessors = root.find("accessors");
    const GlbJsonValue* meshes    = root.find("meshes");
    if (meshes != nullptr && meshes->is_array()) {
        fp.mesh_count = static_cast<uint32_t>(meshes->arr_val.size());
        for (const auto& m : meshes->arr_val) {
            const GlbJsonValue* prims = m.find("primitives");
            if (prims == nullptr || !prims->is_array()) continue;
            for (const auto& pr : prims->arr_val) {
                ++fp.primitive_count;
                uint64_t pos_cnt = 0U;
                const GlbJsonValue* attrs = pr.find("attributes");
                if (attrs != nullptr && attrs->is_object()) {
                    const GlbJsonValue* pos_acc_idx = attrs->find("POSITION");
                    uint64_t idx_u = 0U;
                    if (pos_acc_idx != nullptr && pos_acc_idx->as_uint64(idx_u) &&
                        accessors != nullptr && accessors->is_array() &&
                        static_cast<size_t>(idx_u) < accessors->arr_val.size()) {
                        const GlbJsonValue* cnt_v = accessors->arr_val[static_cast<size_t>(idx_u)].find("count");
                        if (cnt_v != nullptr && cnt_v->as_uint64(pos_cnt)) {
                            fp.total_vertex_count += pos_cnt;
                        }
                    }
                    if (attrs->find("TEXCOORD_0") != nullptr) {
                        ++fp.texcoord_primitive_count;
                        fp.has_texcoord_0 = 1U;
                    }
                }
                const GlbJsonValue* idx_acc = pr.find("indices");
                uint64_t i_idx = 0U;
                if (idx_acc != nullptr && idx_acc->as_uint64(i_idx) &&
                    accessors != nullptr && accessors->is_array() &&
                    static_cast<size_t>(i_idx) < accessors->arr_val.size()) {
                    uint64_t icnt = 0U;
                    const GlbJsonValue* cnt_v = accessors->arr_val[static_cast<size_t>(i_idx)].find("count");
                    if (cnt_v != nullptr && cnt_v->as_uint64(icnt)) {
                        fp.total_index_count += icnt;
                    }
                } else {
                    fp.total_index_count += pos_cnt;
                }
                const GlbJsonValue* pext = pr.find("extensions");
                if (pext != nullptr && pext->find("KHR_draco_mesh_compression") != nullptr) {
                    ++fp.draco_primitive_count;
                    fp.has_draco_extension = 1U;
                }
            }
        }
    }
    return fp;
}

// ----------------------------------------------------------------------------
// 6. 構造化レポート・詳細記述構造体（inspect / extract / inject 共有）
// ----------------------------------------------------------------------------
struct GlbChunkReportEntryST {
    GlbModChunkSummaryST summary{};
    std::string          type_hex;
    std::string          type_ascii;
    std::string          sha256;
};

struct GlbImageReportEntryST {
    uint32_t    image_index    = 0U;
    int32_t     buffer_view    = -1;
    uint32_t    byte_length    = 0U;
    bool        is_pbr_bound   = false;
    bool        is_aux_candidate = false;
    std::string name;
    std::string mime_type;
    std::string sha256;
};

struct GlbModReportST {
    std::string                        command_name;
    std::string                        error_message;
    std::vector<std::string>           warnings;
    std::vector<GlbChunkReportEntryST> chunks;
    std::vector<GlbImageReportEntryST> images;
    std::vector<std::string>           asset_extras_keys;
    std::vector<std::string>           node_extras_names;
    std::vector<std::string>           extensions_used;
    GlbModMeshFingerprintST            mesh_fingerprint{};
    std::string                        input_sha256;
    std::string                        output_sha256;
    std::string                        asset_version;
    std::string                        asset_generator;
};

#endif // M_SYSTEM_FB_01_FB_GLB_CONTAINER_IO_HPP
