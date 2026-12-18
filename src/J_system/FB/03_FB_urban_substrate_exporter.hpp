// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef J_SYSTEM_FB_03_FB_URBAN_SUBSTRATE_EXPORTER_HPP
#define J_SYSTEM_FB_03_FB_URBAN_SUBSTRATE_EXPORTER_HPP

// ============================================================================
// J_system 都市配置共通規格バイナリ＆評価出力機能ブロック: 03_FB_urban_substrate_exporter
// 仕様書: src/J_system/01_FB_docs/03_FB_urban_substrate_exporter.md
// 責務:
//   - game/(ID<10進数ID>_P<2桁番号>_U)_<惑星名>.bin ('USB2') のチャンク書き出し、
//     OS Read-Only 属性付与、およびディスク読み戻し 100% 往復完全一致監査を実行する。
//   - qa/天体<NN>_urban_spec_metrics.txt (ステート・ポータル・圧縮効率統計) を出力する。
//   - qa/天体<NN>_urban_spec_map.png (1440x900: 上段=全ステート最大内接円・PCA主軸・
//     境界ゲート地図 / 下段=4ch 環境ルックアップ場) を純粋 C++23 PNG で出力する。
// ============================================================================

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <string>
#include <system_error>
#include <vector>

#include "../../ST/09_PUB_urban_substrate.hpp"
#include "01_FB_env_potential_field.hpp"
#include "02_FB_state_urban_spec_builder.hpp"

// ----------------------------------------------------------------------------
// 1. 日本語パス対応 バイナリ読み書き・Read-Only ロックヘルパー
// ----------------------------------------------------------------------------
inline bool jsys_write_bytes_ro_03_fb(
    const std::filesystem::path& path,
    const uint8_t* data,
    size_t byte_len,
    bool enable_readonly,
    bool& out_ro_ok
) noexcept {
    out_ro_ok = false;
    if (path.empty() || data == nullptr || byte_len == 0U) {
        return false;
    }
    std::error_code ec;
    if (!path.parent_path().empty()) {
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) return false;
    }
    if (std::filesystem::exists(path, ec)) {
        std::filesystem::permissions(
            path,
            std::filesystem::perms::owner_write,
            std::filesystem::perm_options::add,
            ec
        );
    }
    {
        std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) return false;
        constexpr size_t kChunk = 65536U;
        size_t off = 0U;
        while (off < byte_len) {
            const size_t n = std::min(kChunk, byte_len - off);
            ofs.write(reinterpret_cast<const char*>(data + off), static_cast<std::streamsize>(n));
            if (!ofs.good()) return false;
            off += n;
        }
        ofs.flush();
        if (!ofs.good()) return false;
    }
    if (enable_readonly) {
        std::filesystem::permissions(
            path,
            std::filesystem::perms::owner_write | std::filesystem::perms::group_write | std::filesystem::perms::others_write,
            std::filesystem::perm_options::remove,
            ec
        );
        out_ro_ok = !ec;
        return out_ro_ok;
    }
    out_ro_ok = true;
    return true;
}

inline bool jsys_read_all_bytes_03_fb(
    const std::filesystem::path& path,
    std::vector<uint8_t>& out_bytes
) noexcept {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || ec) return false;
    const uintmax_t fsz = std::filesystem::file_size(path, ec);
    if (ec || fsz == 0ULL) return false;
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs.is_open()) return false;
    out_bytes.resize(static_cast<size_t>(fsz));
    ifs.read(reinterpret_cast<char*>(out_bytes.data()), static_cast<std::streamsize>(fsz));
    return static_cast<bool>(ifs) && static_cast<uintmax_t>(ifs.gcount()) == fsz;
}

// スタンドアロン 'USB2' ローダー (表示層/検証双方で使用可能)
inline bool jsys_load_urban_common_bin_03_fb(
    const std::filesystem::path& path,
    UrbanCommonHeaderST& out_hdr,
    std::vector<StateUrbanSpecST>& out_states,
    std::vector<StatePortalSpecST>& out_portals,
    std::vector<uint8_t>& out_ch0,
    std::vector<uint8_t>& out_ch1,
    std::vector<uint8_t>& out_ch2,
    std::vector<uint8_t>& out_ch3
) {
    std::vector<uint8_t> raw;
    if (!jsys_read_all_bytes_03_fb(path, raw)) return false;
    constexpr size_t kHdrSz = sizeof(UrbanCommonHeaderST);
    if (raw.size() < kHdrSz) return false;

    std::memcpy(&out_hdr, raw.data(), kHdrSz);
    if (out_hdr.magic != URBAN_SUBSTRATE_MAGIC_U32 ||
        out_hdr.version != URBAN_SUBSTRATE_VERSION_U32 ||
        out_hdr.field_width == 0U || out_hdr.field_height == 0U ||
        out_hdr.state_count == 0U) {
        return false;
    }

    const size_t st_sz   = static_cast<size_t>(out_hdr.state_count) * sizeof(StateUrbanSpecST);
    const size_t pt_sz   = static_cast<size_t>(out_hdr.portal_count) * sizeof(StatePortalSpecST);
    const size_t comp_sz = static_cast<size_t>(out_hdr.compressed_field_bytes);
    if (raw.size() != kHdrSz + st_sz + pt_sz + comp_sz) {
        return false;
    }

    out_states.resize(out_hdr.state_count);
    out_portals.resize(out_hdr.portal_count);
    const size_t st_off   = kHdrSz;
    const size_t pt_off   = st_off + st_sz;
    const size_t fld_off  = pt_off + pt_sz;
    if (st_sz > 0U) std::memcpy(out_states.data(), raw.data() + st_off, st_sz);
    if (pt_sz > 0U) std::memcpy(out_portals.data(), raw.data() + pt_off, pt_sz);

    return jsys_decode_env_field_01_fb(
        static_cast<uint16_t>(out_hdr.field_width),
        static_cast<uint16_t>(out_hdr.field_height),
        raw.data() + fld_off, comp_sz,
        out_ch0, out_ch1, out_ch2, out_ch3
    );
}

// ----------------------------------------------------------------------------
// 2. 純粋 C++23 PNG エンコーダ & 2D プリミティブ描画
// ----------------------------------------------------------------------------
inline uint32_t jsys_crc32_03_fb(const uint8_t* data, size_t len) noexcept {
    uint32_t crc = 0xFFFFFFFFU;
    for (size_t i = 0U; i < len; ++i) {
        crc ^= static_cast<uint32_t>(data[i]);
        for (int b = 0; b < 8; ++b) {
            const uint32_t mask = (crc & 1U) ? 0xEDB88320U : 0U;
            crc = (crc >> 1U) ^ mask;
        }
    }
    return ~crc;
}

inline void jsys_append_png_chunk_03_fb(
    std::vector<uint8_t>& out_png,
    const char tag[4],
    const uint8_t* payload,
    uint32_t len
) {
    out_png.push_back(static_cast<uint8_t>((len >> 24U) & 0xFFU));
    out_png.push_back(static_cast<uint8_t>((len >> 16U) & 0xFFU));
    out_png.push_back(static_cast<uint8_t>((len >> 8U) & 0xFFU));
    out_png.push_back(static_cast<uint8_t>(len & 0xFFU));
    const size_t crc_start = out_png.size();
    out_png.insert(out_png.end(), tag, tag + 4);
    if (payload != nullptr && len > 0U) {
        out_png.insert(out_png.end(), payload, payload + len);
    }
    const uint32_t crc = jsys_crc32_03_fb(out_png.data() + crc_start, out_png.size() - crc_start);
    out_png.push_back(static_cast<uint8_t>((crc >> 24U) & 0xFFU));
    out_png.push_back(static_cast<uint8_t>((crc >> 16U) & 0xFFU));
    out_png.push_back(static_cast<uint8_t>((crc >> 8U) & 0xFFU));
    out_png.push_back(static_cast<uint8_t>(crc & 0xFFU));
}

inline void jsys_encode_png_rgb_03_fb(
    uint32_t w,
    uint32_t h,
    const std::vector<uint8_t>& rgb,
    std::vector<uint8_t>& out_png
) {
    const size_t row_bytes = static_cast<size_t>(w) * 3U + 1U;
    const size_t raw_size  = row_bytes * static_cast<size_t>(h);
    std::vector<uint8_t> raw(raw_size);
    for (uint32_t y = 0U; y < h; ++y) {
        const size_t src = static_cast<size_t>(y) * static_cast<size_t>(w) * 3U;
        const size_t dst = static_cast<size_t>(y) * row_bytes;
        raw[dst] = 1U; // PNG Sub フィルタ
        for (size_t i = 0U; i < static_cast<size_t>(w) * 3U; ++i) {
            const uint8_t left = (i >= 3U) ? rgb[src + i - 3U] : 0U;
            raw[dst + 1U + i] = static_cast<uint8_t>(rgb[src + i] - left);
        }
    }

    std::vector<uint8_t> idat_zlib;
    jsys_zlib_compress_bytes_01_fb(raw, idat_zlib);

    out_png.clear();
    out_png.reserve(idat_zlib.size() + 64U);
    static constexpr std::array<uint8_t, 8> kPngSig = {{0x89U, 0x50U, 0x4EU, 0x47U, 0x0DU, 0x0AU, 0x1AU, 0x0AU}};
    out_png.insert(out_png.end(), kPngSig.begin(), kPngSig.end());

    std::array<uint8_t, 13> ihdr{};
    ihdr[0] = static_cast<uint8_t>((w >> 24U) & 0xFFU);
    ihdr[1] = static_cast<uint8_t>((w >> 16U) & 0xFFU);
    ihdr[2] = static_cast<uint8_t>((w >> 8U) & 0xFFU);
    ihdr[3] = static_cast<uint8_t>(w & 0xFFU);
    ihdr[4] = static_cast<uint8_t>((h >> 24U) & 0xFFU);
    ihdr[5] = static_cast<uint8_t>((h >> 16U) & 0xFFU);
    ihdr[6] = static_cast<uint8_t>((h >> 8U) & 0xFFU);
    ihdr[7] = static_cast<uint8_t>(h & 0xFFU);
    ihdr[8] = 8U; ihdr[9] = 2U;
    jsys_append_png_chunk_03_fb(out_png, "IHDR", ihdr.data(), 13U);
    jsys_append_png_chunk_03_fb(out_png, "IDAT", idat_zlib.data(), static_cast<uint32_t>(idat_zlib.size()));
    jsys_append_png_chunk_03_fb(out_png, "IEND", nullptr, 0U);
}

inline std::array<uint8_t, 7> jsys_glyph_5x7_03_fb(char ch) noexcept {
    switch (ch) {
        case '0': return {{0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}};
        case '1': return {{0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}};
        case '2': return {{0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}};
        case '3': return {{0x1F,0x02,0x04,0x02,0x01,0x11,0x0E}};
        case '4': return {{0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}};
        case '5': return {{0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}};
        case '6': return {{0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}};
        case '7': return {{0x1F,0x01,0x02,0x04,0x08,0x08,0x08}};
        case '8': return {{0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}};
        case '9': return {{0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}};
        case 'A': return {{0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}};
        case 'B': return {{0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}};
        case 'C': return {{0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}};
        case 'D': return {{0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}};
        case 'E': return {{0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}};
        case 'F': return {{0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}};
        case 'G': return {{0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}};
        case 'H': return {{0x11,0x11,0x11,0x1F,0x11,0x11,0x11}};
        case 'I': return {{0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}};
        case 'J': return {{0x07,0x02,0x02,0x02,0x02,0x12,0x0C}};
        case 'K': return {{0x11,0x12,0x14,0x18,0x14,0x12,0x11}};
        case 'L': return {{0x10,0x10,0x10,0x10,0x10,0x10,0x1F}};
        case 'M': return {{0x11,0x1B,0x15,0x15,0x11,0x11,0x11}};
        case 'N': return {{0x11,0x11,0x19,0x15,0x13,0x11,0x11}};
        case 'O': return {{0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}};
        case 'P': return {{0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}};
        case 'Q': return {{0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}};
        case 'R': return {{0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}};
        case 'S': return {{0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}};
        case 'T': return {{0x1F,0x04,0x04,0x04,0x04,0x04,0x04}};
        case 'U': return {{0x11,0x11,0x11,0x11,0x11,0x11,0x0E}};
        case 'V': return {{0x11,0x11,0x11,0x11,0x11,0x0A,0x04}};
        case 'W': return {{0x11,0x11,0x11,0x15,0x15,0x1B,0x11}};
        case 'X': return {{0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}};
        case 'Y': return {{0x11,0x11,0x0A,0x04,0x04,0x04,0x04}};
        case 'Z': return {{0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}};
        case ':': return {{0x00,0x04,0x04,0x00,0x04,0x04,0x00}};
        case '.': return {{0x00,0x00,0x00,0x00,0x00,0x04,0x04}};
        case '-': return {{0x00,0x00,0x00,0x1F,0x00,0x00,0x00}};
        case '_': return {{0x00,0x00,0x00,0x00,0x00,0x00,0x1F}};
        case '/': return {{0x01,0x01,0x02,0x04,0x08,0x10,0x10}};
        case '+': return {{0x00,0x04,0x04,0x1F,0x04,0x04,0x00}};
        case '=': return {{0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}};
        case '(': return {{0x02,0x04,0x08,0x08,0x08,0x04,0x02}};
        case ')': return {{0x08,0x04,0x02,0x02,0x02,0x04,0x08}};
        case '[': return {{0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}};
        case ']': return {{0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}};
        case ',': return {{0x00,0x00,0x00,0x00,0x04,0x04,0x08}};
        case '%': return {{0x19,0x19,0x02,0x04,0x08,0x13,0x13}};
        default:  return {{0x00,0x00,0x00,0x00,0x00,0x00,0x00}};
    }
}

inline void jsys_draw_px_03_fb(
    std::vector<uint8_t>& rgb, uint32_t w, uint32_t h,
    int32_t x, int32_t y, std::array<uint8_t, 3> col
) noexcept {
    if (x < 0 || y < 0 || static_cast<uint32_t>(x) >= w || static_cast<uint32_t>(y) >= h) return;
    const size_t i = (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 3U;
    rgb[i + 0U] = col[0];
    rgb[i + 1U] = col[1];
    rgb[i + 2U] = col[2];
}

inline void jsys_draw_px_wrapx_03_fb(
    std::vector<uint8_t>& rgb, uint32_t w, uint32_t h,
    int32_t x, int32_t y, int32_t cy0, int32_t cy1,
    std::array<uint8_t, 3> col
) noexcept {
    if (y < cy0 || y >= cy1 || y < 0 || static_cast<uint32_t>(y) >= h || w == 0U) return;
    const int32_t wi = static_cast<int32_t>(w);
    const int32_t rx = ((x % wi) + wi) % wi;
    jsys_draw_px_03_fb(rgb, w, h, rx, y, col);
}

inline void jsys_draw_rect_clip_03_fb(
    std::vector<uint8_t>& rgb, uint32_t w, uint32_t h,
    int32_t x0, int32_t y0, int32_t rw, int32_t rh,
    int32_t cx0, int32_t cy0, int32_t cx1, int32_t cy1,
    std::array<uint8_t, 3> col
) noexcept {
    const int32_t ax0 = std::max(x0, cx0);
    const int32_t ay0 = std::max(y0, cy0);
    const int32_t ax1 = std::min(x0 + rw, cx1);
    const int32_t ay1 = std::min(y0 + rh, cy1);
    for (int32_t y = ay0; y < ay1; ++y) {
        for (int32_t x = ax0; x < ax1; ++x) {
            jsys_draw_px_03_fb(rgb, w, h, x, y, col);
        }
    }
}

inline void jsys_draw_text_bg_03_fb(
    std::vector<uint8_t>& rgb, uint32_t w, uint32_t h,
    int32_t x0, int32_t y0, const std::string& text, int32_t scale,
    std::array<uint8_t, 3> fg, std::array<uint8_t, 3> bg
) {
    const int32_t bw = static_cast<int32_t>(text.size()) * 6 * scale + 8;
    const int32_t bh = 7 * scale + 6;
    for (int32_t y = std::max(0, y0 - 2); y < std::min<int32_t>(static_cast<int32_t>(h), y0 - 2 + bh); ++y) {
        for (int32_t x = std::max(0, x0 - 4); x < std::min<int32_t>(static_cast<int32_t>(w), x0 - 4 + bw); ++x) {
            jsys_draw_px_03_fb(rgb, w, h, x, y, bg);
        }
    }
    int32_t cx = x0;
    for (char raw_c : text) {
        char uc = raw_c;
        if (uc >= 'a' && uc <= 'z') uc = static_cast<char>(uc - 'a' + 'A');
        const auto g = jsys_glyph_5x7_03_fb(uc);
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if ((g[static_cast<size_t>(row)] >> (4 - col)) & 1U) {
                    for (int sy = 0; sy < scale; ++sy) {
                        for (int sx = 0; sx < scale; ++sx) {
                            jsys_draw_px_03_fb(rgb, w, h, cx + col * scale + sx, y0 + row * scale + sy, fg);
                        }
                    }
                }
            }
        }
        cx += 6 * scale;
    }
}

inline void jsys_draw_line_wrapx_03_fb(
    std::vector<uint8_t>& rgb, uint32_t w, uint32_t h,
    int32_t x0, int32_t y0, int32_t x1, int32_t y1,
    int32_t cy0, int32_t cy1, std::array<uint8_t, 3> col
) noexcept {
    const int32_t dx = std::abs(x1 - x0);
    const int32_t dy = std::abs(y1 - y0);
    const int32_t steps = std::max({1, dx, dy});
    for (int32_t s = 0; s <= steps; ++s) {
        const double t = static_cast<double>(s) / static_cast<double>(steps);
        const int32_t px = static_cast<int32_t>(std::llround(x0 + (x1 - x0) * t));
        const int32_t py = static_cast<int32_t>(std::llround(y0 + (y1 - y0) * t));
        jsys_draw_px_wrapx_03_fb(rgb, w, h, px, py, cy0, cy1, col);
    }
}

inline void jsys_draw_ellipse_wrapx_03_fb(
    std::vector<uint8_t>& rgb, uint32_t w, uint32_t h,
    double cx, double cy, double rx, double ry,
    int32_t cy0, int32_t cy1, std::array<uint8_t, 3> col
) noexcept {
    const double perim = 2.0 * std::numbers::pi * std::max(rx, ry);
    const int steps = std::clamp<int>(static_cast<int>(std::ceil(perim * 1.6)), 16, 512);
    for (int i = 0; i < steps; ++i) {
        const double ang = (static_cast<double>(i) / static_cast<double>(steps)) * 2.0 * std::numbers::pi;
        const int32_t px = static_cast<int32_t>(std::llround(cx + rx * std::cos(ang)));
        const int32_t py = static_cast<int32_t>(std::llround(cy + ry * std::sin(ang)));
        jsys_draw_px_wrapx_03_fb(rgb, w, h, px, py, cy0, cy1, col);
    }
}

inline std::array<uint8_t, 3> jsys_lerp3_03_fb(
    std::array<uint8_t, 3> a, std::array<uint8_t, 3> b, float t
) noexcept {
    const float c = std::clamp(t, 0.0f, 1.0f);
    return {{
        static_cast<uint8_t>(std::llround(a[0] + (b[0] - a[0]) * c)),
        static_cast<uint8_t>(std::llround(a[1] + (b[1] - a[1]) * c)),
        static_cast<uint8_t>(std::llround(a[2] + (b[2] - a[2]) * c))
    }};
}

// ----------------------------------------------------------------------------
// 3. 診断画像: 天体<NN>_urban_spec_map.png (1440 x 900)
//    - 上段 (1440 x 720): ステート国境 + 最大内接円 + 2D PCA 主軸 + 境界ゲート地図
//    - 下段 (1440 x 180): Ch0..Ch3 4ch 環境ルックアップ場 4 枚一覧 (各 360 x 180)
// ----------------------------------------------------------------------------
inline bool jsys_render_urban_spec_map_png_03_fb(
    const UrbanSubstrateConfigST& cfg,
    uint64_t planet_id_dec,
    const EnvPotentialFieldDataST& env,
    const StateUrbanSpecOutputST& spec,
    const UrbanSubstrateMetricsST& metrics,
    const std::filesystem::path& out_path,
    uint64_t& out_png_bytes
) {
    const uint32_t iw = cfg.diag_img_width;
    const uint32_t ih = cfg.diag_img_height;
    const uint32_t map_h = (ih * 4U) / 5U; // 900 -> 720 (2:1)
    const uint32_t strip_h = ih - map_h;   // 180
    const uint32_t FW = env.width;
    const uint32_t FH = env.height;
    if (iw == 0U || ih == 0U || map_h == 0U || strip_h == 0U || FW == 0U || FH == 0U) {
        return false;
    }

    std::vector<uint8_t> rgb(static_cast<size_t>(iw) * static_cast<size_t>(ih) * 3U, 0U);

    // 上段: 地形・ステート国境・自然境界下絵
    for (uint32_t y = 0U; y < map_h; ++y) {
        const uint32_t sy = std::min<uint32_t>(FH - 1U, (y * FH) / map_h);
        for (uint32_t x = 0U; x < iw; ++x) {
            const uint32_t sx = std::min<uint32_t>(FW - 1U, (x * FW) / iw);
            const size_t si = static_cast<size_t>(sy) * static_cast<size_t>(FW) + static_cast<size_t>(sx);

            const uint16_t st_cur = env.state_id_px[si];
            const uint32_t sx_e = (sx + 1U < FW) ? (sx + 1U) : 0U;
            const uint32_t sy_s = (sy + 1U < FH) ? (sy + 1U) : (FH - 1U);
            const bool is_st_border =
                (env.state_id_px[static_cast<size_t>(sy) * static_cast<size_t>(FW) + sx_e] != st_cur) ||
                (env.state_id_px[static_cast<size_t>(sy_s) * static_cast<size_t>(FW) + sx] != st_cur);

            std::array<uint8_t, 3> col{};
            if (env.is_ocean[si] != 0U) {
                const float sh = std::clamp(1.0f - env.r_sea_coast_px[si] / 22.0f, 0.0f, 1.0f);
                col = jsys_lerp3_03_fb({{12, 22, 42}}, {{26, 56, 92}}, sh);
                if (is_st_border) col = {{42, 82, 118}};
            } else {
                const float g_t = static_cast<float>(env.ch1_c_grade[si]) * (1.0f / 255.0f);
                col = jsys_lerp3_03_fb({{34, 46, 38}}, {{88, 72, 58}}, std::min(1.0f, g_t * 1.35f));
                if (is_st_border) col = {{112, 122, 134}};
            }
            if (env.is_ridge_px[si] != 0U)  col = {{132, 102, 68}};
            if (env.is_cliff_px[si] != 0U)  col = {{216, 104, 52}};
            if (env.is_valley_px[si] != 0U) col = {{124, 72, 152}};
            if (env.is_river_px[si] != 0U)  col = {{58, 168, 240}};
            if (env.is_coast_px[si] != 0U)  col = {{192, 210, 232}};

            jsys_draw_px_03_fb(rgb, iw, ih, static_cast<int32_t>(x), static_cast<int32_t>(y), col);
        }
    }

    const double scale_y = static_cast<double>(map_h) / static_cast<double>(FH);
    const double wx = std::max(0.1, static_cast<double>(env.world_wx));

    // ステート最大内接円 & 2D PCA 主軸線
    for (const StateUrbanSpecST& sp : spec.state_specs) {
        const double px = static_cast<double>(sp.pole_u) * static_cast<double>(iw);
        const double py = static_cast<double>(sp.pole_v) * static_cast<double>(map_h);
        const double ry = std::max(1.0, static_cast<double>(sp.incircle_radius_norm) * static_cast<double>(map_h));
        const double rx = std::max(1.0, ry / wx);

        if (sp.is_sea == 0U) {
            const double axis_len = std::clamp(std::max(rx, ry) * 1.1, 4.0, 24.0);
            const double dx_a = std::cos(static_cast<double>(sp.major_axis_angle)) * axis_len;
            const double dy_a = std::sin(static_cast<double>(sp.major_axis_angle)) * axis_len;
            jsys_draw_line_wrapx_03_fb(
                rgb, iw, ih,
                static_cast<int32_t>(std::llround(px - dx_a)), static_cast<int32_t>(std::llround(py - dy_a)),
                static_cast<int32_t>(std::llround(px + dx_a)), static_cast<int32_t>(std::llround(py + dy_a)),
                0, static_cast<int32_t>(map_h), {{175, 220, 255}}
            );
            jsys_draw_ellipse_wrapx_03_fb(
                rgb, iw, ih, px, py, rx, ry,
                0, static_cast<int32_t>(map_h), {{242, 206, 68}}
            );
            for (int oy = -1; oy <= 1; ++oy) {
                for (int ox = -1; ox <= 1; ++ox) {
                    jsys_draw_px_wrapx_03_fb(
                        rgb, iw, ih,
                        static_cast<int32_t>(std::llround(px)) + ox,
                        static_cast<int32_t>(std::llround(py)) + oy,
                        0, static_cast<int32_t>(map_h), {{255, 246, 98}}
                    );
                }
            }
        } else {
            if (ry >= 2.5 * scale_y) {
                jsys_draw_ellipse_wrapx_03_fb(
                    rgb, iw, ih, px, py, rx, ry,
                    0, static_cast<int32_t>(map_h), {{44, 132, 166}}
                );
            }
            jsys_draw_px_wrapx_03_fb(
                rgb, iw, ih,
                static_cast<int32_t>(std::llround(px)),
                static_cast<int32_t>(std::llround(py)),
                0, static_cast<int32_t>(map_h), {{92, 205, 232}}
            );
        }
    }

    // 境界ゲート (StatePortalSpecST)
    for (const StatePortalSpecST& ps : spec.portal_specs) {
        const double gx = static_cast<double>(ps.gate_u) * static_cast<double>(iw);
        const double gy = static_cast<double>(ps.gate_v) * static_cast<double>(map_h);
        const int32_t gxi = static_cast<int32_t>(std::llround(gx));
        const int32_t gyi = static_cast<int32_t>(std::llround(gy));

        std::array<uint8_t, 3> pcol = {{72, 242, 122}}; // LAND_ROAD
        const UrbanPortalKind pk = static_cast<UrbanPortalKind>(ps.portal_kind);
        if (pk == UrbanPortalKind::RIVER_CROSSING)    pcol = {{62, 236, 255}};
        else if (pk == UrbanPortalKind::COASTAL_PORT) pcol = {{255, 198, 52}};
        else if (pk == UrbanPortalKind::CLIFF_BLOCKED)pcol = {{248, 68, 78}};

        const double ndx = std::cos(static_cast<double>(ps.gate_normal_angle)) * 4.5;
        const double ndy = std::sin(static_cast<double>(ps.gate_normal_angle)) * 4.5;
        jsys_draw_line_wrapx_03_fb(
            rgb, iw, ih, gxi, gyi,
            static_cast<int32_t>(std::llround(gx + ndx)),
            static_cast<int32_t>(std::llround(gy + ndy)),
            0, static_cast<int32_t>(map_h), pcol
        );
        for (int oy = -1; oy <= 1; ++oy) {
            for (int ox = -1; ox <= 1; ++ox) {
                jsys_draw_px_wrapx_03_fb(rgb, iw, ih, gxi + ox, gyi + oy, 0, static_cast<int32_t>(map_h), pcol);
            }
        }
    }

    // 下段: 4ch 環境ルックアップ場ストリップ (4 x 360x180)
    const uint32_t panel_w = iw / 4U;
    for (uint32_t py = 0U; py < strip_h; ++py) {
        const uint32_t sy = std::min<uint32_t>(FH - 1U, (py * FH) / strip_h);
        const uint32_t dy = map_h + py;
        for (uint32_t px = 0U; px < panel_w; ++px) {
            const uint32_t sx = std::min<uint32_t>(FW - 1U, (px * FW) / panel_w);
            const size_t si = static_cast<size_t>(sy) * static_cast<size_t>(FW) + static_cast<size_t>(sx);
            const bool is_oc = (env.is_ocean[si] != 0U);

            // Ch0
            std::array<uint8_t, 3> c0{};
            if (is_oc) c0 = {{12, 24, 46}};
            else {
                const float t = static_cast<float>(env.ch0_r_hard[si]) * (1.0f / 255.0f);
                c0 = (t < 0.5f)
                         ? jsys_lerp3_03_fb({{36, 48, 66}}, {{38, 196, 218}}, t * 2.0f)
                         : jsys_lerp3_03_fb({{38, 196, 218}}, {{248, 224, 92}}, (t - 0.5f) * 2.0f);
            }
            // Ch1
            std::array<uint8_t, 3> c1{};
            if (is_oc) c1 = {{14, 24, 44}};
            else {
                const float t = static_cast<float>(env.ch1_c_grade[si]) * (1.0f / 255.0f);
                if (t < 0.30f)      c1 = jsys_lerp3_03_fb({{40, 146, 86}}, {{228, 206, 62}}, t / 0.30f);
                else if (t < 0.70f) c1 = jsys_lerp3_03_fb({{228, 206, 62}}, {{232, 76, 38}}, (t - 0.30f) / 0.40f);
                else                c1 = jsys_lerp3_03_fb({{232, 76, 38}}, {{232, 168, 248}}, (t - 0.70f) / 0.30f);
            }
            // Ch2
            std::array<uint8_t, 3> c2{};
            {
                const float prox = static_cast<float>((env.ch2_hydro_guide[si] >> 4U) & 0x0FU) / 15.0f;
                const float ang  = static_cast<float>(env.ch2_hydro_guide[si] & 0x0FU) / 15.0f;
                const auto hue = (ang < 0.5f)
                                     ? jsys_lerp3_03_fb({{36, 178, 242}}, {{92, 236, 134}}, ang * 2.0f)
                                     : jsys_lerp3_03_fb({{92, 236, 134}}, {{246, 162, 58}}, (ang - 0.5f) * 2.0f);
                const auto bg = is_oc ? std::array<uint8_t, 3>{{14, 26, 46}} : std::array<uint8_t, 3>{{24, 28, 36}};
                c2 = jsys_lerp3_03_fb(bg, hue, std::clamp(prox * 1.15f, 0.0f, 1.0f));
            }
            // Ch3
            std::array<uint8_t, 3> c3{};
            {
                const float bio = static_cast<float>((env.ch3_resource[si] >> 4U) & 0x0FU) / 15.0f;
                const float min = static_cast<float>(env.ch3_resource[si] & 0x0FU) / 15.0f;
                const double sc = is_oc ? 0.45 : 1.0;
                c3 = {{
                    static_cast<uint8_t>(std::clamp(std::llround((18.0 + min * 225.0) * sc), 0LL, 255LL)),
                    static_cast<uint8_t>(std::clamp(std::llround((22.0 + bio * 225.0) * sc), 0LL, 255LL)),
                    static_cast<uint8_t>(std::clamp(std::llround((28.0 + min * 190.0 + (is_oc ? 48.0 : 0.0)) * sc), 0LL, 255LL))
                }};
            }

            jsys_draw_px_03_fb(rgb, iw, ih, static_cast<int32_t>(px + 0U * panel_w), static_cast<int32_t>(dy), c0);
            jsys_draw_px_03_fb(rgb, iw, ih, static_cast<int32_t>(px + 1U * panel_w), static_cast<int32_t>(dy), c1);
            jsys_draw_px_03_fb(rgb, iw, ih, static_cast<int32_t>(px + 2U * panel_w), static_cast<int32_t>(dy), c2);
            jsys_draw_px_03_fb(rgb, iw, ih, static_cast<int32_t>(px + 3U * panel_w), static_cast<int32_t>(dy), c3);
        }
    }

    // 仕切り線と HUD
    jsys_draw_rect_clip_03_fb(rgb, iw, ih, 0, static_cast<int32_t>(map_h - 1U), static_cast<int32_t>(iw), 2, 0, 0, iw, ih, {{235, 235, 235}});
    for (uint32_t k = 1U; k < 4U; ++k) {
        jsys_draw_rect_clip_03_fb(rgb, iw, ih, static_cast<int32_t>(k * panel_w), static_cast<int32_t>(map_h), 2, static_cast<int32_t>(strip_h), 0, 0, iw, ih, {{235, 235, 235}});
    }

    char hud[192]{};
    std::snprintf(
        hud, sizeof(hud),
        "USB2 URBAN SPEC [ID=%llu P%02u] STATES=%u (LAND:%u SEA:%u) PORTALS=%u [R:%u BR:%u P:%u C:%u] FIELD=%u B",
        static_cast<unsigned long long>(planet_id_dec),
        static_cast<unsigned>(cfg.celestial_num),
        metrics.state_count, metrics.land_state_count, metrics.sea_state_count,
        metrics.portal_count,
        metrics.portal_kind_counts[0], metrics.portal_kind_counts[1],
        metrics.portal_kind_counts[2], metrics.portal_kind_counts[3],
        metrics.compressed_field_bytes
    );
    jsys_draw_text_bg_03_fb(rgb, iw, ih, 8, 8, hud, 1, {{245, 245, 245}}, {{10, 12, 16}});
    jsys_draw_text_bg_03_fb(rgb, iw, ih, 8, 22, "GOLD=INSCIRCLE  BLUE=PCA_AXIS  GREEN=ROAD  CYAN=BRIDGE  YELLOW=PORT  RED=CLIFF", 1, {{235, 240, 245}}, {{10, 12, 16}});

    jsys_draw_text_bg_03_fb(rgb, iw, ih, static_cast<int32_t>(0U * panel_w + 6U), static_cast<int32_t>(map_h + 6U), "CH0: R_HARD", 1, {{245, 245, 245}}, {{10, 12, 16}});
    jsys_draw_text_bg_03_fb(rgb, iw, ih, static_cast<int32_t>(1U * panel_w + 6U), static_cast<int32_t>(map_h + 6U), "CH1: C_GRADE", 1, {{245, 245, 245}}, {{10, 12, 16}});
    jsys_draw_text_bg_03_fb(rgb, iw, ih, static_cast<int32_t>(2U * panel_w + 6U), static_cast<int32_t>(map_h + 6U), "CH2: HYDRO_GUIDE", 1, {{245, 245, 245}}, {{10, 12, 16}});
    jsys_draw_text_bg_03_fb(rgb, iw, ih, static_cast<int32_t>(3U * panel_w + 6U), static_cast<int32_t>(map_h + 6U), "CH3: RESOURCE", 1, {{245, 245, 245}}, {{10, 12, 16}});

    std::vector<uint8_t> png;
    jsys_encode_png_rgb_03_fb(iw, ih, rgb, png);
    bool dummy_ro = false;
    if (!jsys_write_bytes_ro_03_fb(out_path, png.data(), png.size(), false, dummy_ro)) {
        return false;
    }
    out_png_bytes = static_cast<uint64_t>(png.size());
    return true;
}

// ----------------------------------------------------------------------------
// 4. 機能ブロック統括エントリーポイント ('USB2' 出力 + 往復監査 + QA 出力)
// ----------------------------------------------------------------------------
inline UrbanSubstrateDiagCode execute_urban_substrate_exporter_j03_fb(
    const UrbanSubstrateConfigST& cfg,
    uint64_t planet_id_dec,
    uint16_t state_count,
    const std::filesystem::path& output_usb_bin_path,
    const std::filesystem::path& output_metrics_txt_path,
    const std::filesystem::path& output_spec_map_png_path,
    const EnvPotentialFieldDataST& env,
    const StateUrbanSpecOutputST& spec,
    UrbanSubstrateMetricsST& io_metrics
) {
    // 1. 'USB2' ヘッダ・バイナリ構築
    const size_t raw_fld_sz = static_cast<size_t>(env.width) * static_cast<size_t>(env.height) * URBAN_FIELD_CHANNELS_U32;
    uint16_t hflags = URBAN_HDR_FLAG_ZLIB_SUB_FILTER;
    if (cfg.has_ocean != 0U || env.ocean_pixel_count > 0U) hflags |= URBAN_HDR_FLAG_HAS_OCEAN;
    if (cfg.is_gas_giant != 0U)                            hflags |= URBAN_HDR_FLAG_GAS_GIANT;
    if (cfg.exotic_flag != 0U)                             hflags |= URBAN_HDR_FLAG_EXOTIC;

    UrbanCommonHeaderST hdr{};
    hdr.planet_id_dec          = planet_id_dec;
    hdr.magic                  = URBAN_SUBSTRATE_MAGIC_U32;
    hdr.version                = URBAN_SUBSTRATE_VERSION_U32;
    hdr.state_count            = static_cast<uint32_t>(spec.state_specs.size());
    hdr.portal_count           = static_cast<uint32_t>(spec.portal_specs.size());
    hdr.field_width            = env.width;
    hdr.field_height           = env.height;
    hdr.compressed_field_bytes = static_cast<uint32_t>(env.compressed_payload.size());
    hdr.raw_field_bytes        = static_cast<uint32_t>(raw_fld_sz);
    hdr.reserved_u32           = static_cast<uint32_t>(URBAN_FIELD_CODEC_ZLIB_SUB_U8);
    hdr.celestial_num          = cfg.celestial_num;
    hdr.flags                  = hflags;

    const size_t hdr_sz = sizeof(UrbanCommonHeaderST);
    const size_t st_sz  = spec.state_specs.size() * sizeof(StateUrbanSpecST);
    const size_t pt_sz  = spec.portal_specs.size() * sizeof(StatePortalSpecST);
    const size_t fld_sz = env.compressed_payload.size();
    const size_t tot_sz = hdr_sz + st_sz + pt_sz + fld_sz;

    std::vector<uint8_t> bin_buf(tot_sz);
    std::memcpy(bin_buf.data(), &hdr, hdr_sz);
    if (st_sz > 0U)  std::memcpy(bin_buf.data() + hdr_sz, spec.state_specs.data(), st_sz);
    if (pt_sz > 0U)  std::memcpy(bin_buf.data() + hdr_sz + st_sz, spec.portal_specs.data(), pt_sz);
    if (fld_sz > 0U) std::memcpy(bin_buf.data() + hdr_sz + st_sz + pt_sz, env.compressed_payload.data(), fld_sz);

    bool ro_ok = false;
    if (!jsys_write_bytes_ro_03_fb(
            output_usb_bin_path, bin_buf.data(), bin_buf.size(),
            cfg.flag_enable_readonly_lock != 0U, ro_ok)) {
        io_metrics.diag_code = static_cast<uint8_t>(FAIL_URBAN_EXPORT_ERROR);
        return FAIL_URBAN_EXPORT_ERROR;
    }

    // 2. メトリクス集計
    io_metrics.planet_id_dec          = planet_id_dec;
    io_metrics.usb_bin_bytes          = static_cast<uint64_t>(bin_buf.size());
    io_metrics.raw_field_bytes        = static_cast<uint32_t>(raw_fld_sz);
    io_metrics.compressed_field_bytes = static_cast<uint32_t>(fld_sz);
    io_metrics.state_count            = hdr.state_count;
    io_metrics.portal_count           = hdr.portal_count;
    io_metrics.fallback_portal_count  = spec.fallback_portal_count;
    io_metrics.field_width            = env.width;
    io_metrics.field_height           = env.height;
    io_metrics.celestial_num          = cfg.celestial_num;
    io_metrics.readonly_lock_ok       = ro_ok ? 1U : 0U;

    std::vector<float> land_radii;
    land_radii.reserve(spec.state_specs.size());
    double sum_r = 0.0, sum_flat = 0.0, sum_gr = 0.0;
    float max_r = 0.0f;

    for (const StateUrbanSpecST& sp : spec.state_specs) {
        if (sp.shape_class < 5U) ++io_metrics.shape_class_counts[sp.shape_class];
        if (sp.is_sea != 0U) {
            ++io_metrics.sea_state_count;
        } else {
            ++io_metrics.land_state_count;
            land_radii.push_back(sp.incircle_radius_norm);
            sum_r    += static_cast<double>(sp.incircle_radius_norm);
            sum_flat += static_cast<double>(sp.flat_area_ratio);
            sum_gr   += static_cast<double>(sp.mean_grade_cost);
            max_r     = std::max(max_r, sp.incircle_radius_norm);
        }
    }
    if (!land_radii.empty()) {
        std::sort(land_radii.begin(), land_radii.end());
        io_metrics.mean_incircle_norm   = static_cast<float>(sum_r / static_cast<double>(land_radii.size()));
        io_metrics.median_incircle_norm = land_radii[land_radii.size() / 2U];
        io_metrics.max_incircle_norm    = max_r;
        io_metrics.mean_flat_area_ratio = static_cast<float>(sum_flat / static_cast<double>(land_radii.size()));
        io_metrics.mean_grade_cost      = static_cast<float>(sum_gr / static_cast<double>(land_radii.size()));
    }
    for (const StatePortalSpecST& ps : spec.portal_specs) {
        if (ps.portal_kind < 4U) ++io_metrics.portal_kind_counts[ps.portal_kind];
    }

    // 3. 厳格ディスク読み戻し往復検証
    io_metrics.roundtrip_ok = 1U;
    if (cfg.flag_strict_roundtrip != 0U) {
        UrbanCommonHeaderST rd_hdr{};
        std::vector<StateUrbanSpecST> rd_states;
        std::vector<StatePortalSpecST> rd_portals;
        std::vector<uint8_t> rd_c0, rd_c1, rd_c2, rd_c3;

        if (!jsys_load_urban_common_bin_03_fb(
                output_usb_bin_path, rd_hdr, rd_states, rd_portals, rd_c0, rd_c1, rd_c2, rd_c3)) {
            io_metrics.roundtrip_ok = 0U;
        } else if (std::memcmp(&rd_hdr, &hdr, hdr_sz) != 0 ||
                   rd_states.size() != spec.state_specs.size() ||
                   rd_portals.size() != spec.portal_specs.size() ||
                   (st_sz > 0U && std::memcmp(rd_states.data(), spec.state_specs.data(), st_sz) != 0) ||
                   (pt_sz > 0U && std::memcmp(rd_portals.data(), spec.portal_specs.data(), pt_sz) != 0) ||
                   rd_c0 != env.ch0_r_hard || rd_c1 != env.ch1_c_grade ||
                   rd_c2 != env.ch2_hydro_guide || rd_c3 != env.ch3_resource) {
            io_metrics.roundtrip_ok = 0U;
        }
        if (io_metrics.roundtrip_ok == 0U) {
            io_metrics.diag_code = static_cast<uint8_t>(FAIL_URBAN_EXPORT_ERROR);
            return FAIL_URBAN_EXPORT_ERROR;
        }
    }
    (void)state_count;

    // 4. QA 定量メトリクス TXT & 共通規格可視化マップ PNG 出力
    if (cfg.flag_export_qa_diagnostics != 0U) {
        if (!output_metrics_txt_path.empty()) {
            std::error_code ec;
            if (!output_metrics_txt_path.parent_path().empty()) {
                std::filesystem::create_directories(output_metrics_txt_path.parent_path(), ec);
            }
            std::ofstream ofs(output_metrics_txt_path, std::ios::out | std::ios::trunc);
            if (!ofs.is_open()) {
                io_metrics.diag_code = static_cast<uint8_t>(FAIL_URBAN_QA_EXPORT_ERROR);
                return FAIL_URBAN_QA_EXPORT_ERROR;
            }
            const double comp_pct = (io_metrics.raw_field_bytes > 0U)
                                        ? (100.0 * static_cast<double>(io_metrics.compressed_field_bytes) /
                                           static_cast<double>(io_metrics.raw_field_bytes))
                                        : 0.0;
            const double ocean_pct = (env.width > 0U && env.height > 0U)
                                         ? (100.0 * static_cast<double>(env.ocean_pixel_count) /
                                            static_cast<double>(static_cast<size_t>(env.width) * static_cast<size_t>(env.height)))
                                         : 0.0;
            char line_buf[512]{};
            ofs << "================================================================================\n";
            ofs << " J_system Urban Common Spec Quantitative Metrics Report ('USB2')\n";
            ofs << "================================================================================\n";
            std::snprintf(line_buf, sizeof(line_buf), "Planet ID (Dec)    : %llu\n", static_cast<unsigned long long>(planet_id_dec)); ofs << line_buf;
            std::snprintf(line_buf, sizeof(line_buf), "Celestial Num/Type : P%02u (Type=%u, Exotic=%u, GasGiant=%u)\n",
                          cfg.celestial_num, cfg.celestial_type, cfg.exotic_flag, cfg.is_gas_giant); ofs << line_buf;
            std::snprintf(line_buf, sizeof(line_buf), "USB2 Binary Size   : %llu bytes (%.2f KB) | Roundtrip: %s | ReadOnly: %u\n",
                          static_cast<unsigned long long>(io_metrics.usb_bin_bytes),
                          static_cast<double>(io_metrics.usb_bin_bytes) / 1024.0,
                          (io_metrics.roundtrip_ok != 0U ? "PASS" : "FAIL"),
                          static_cast<unsigned>(io_metrics.readonly_lock_ok)); ofs << line_buf;
            std::snprintf(line_buf, sizeof(line_buf), "  Layout Breakdown : Header=%zu B + States=%zu B (%u x %zu B) + Portals=%zu B (%u x %zu B) + Field=%zu B\n",
                          hdr_sz, st_sz, io_metrics.state_count, sizeof(StateUrbanSpecST),
                          pt_sz, io_metrics.portal_count, sizeof(StatePortalSpecST), fld_sz); ofs << line_buf;
            std::snprintf(line_buf, sizeof(line_buf), "Env Field Grid     : %u x %u (4ch Raw=%u B, Zlib+Sub=%u B [%.1f%%], Ocean=%.1f%%)\n",
                          env.width, env.height, io_metrics.raw_field_bytes, io_metrics.compressed_field_bytes, comp_pct, ocean_pct); ofs << line_buf;
            std::snprintf(line_buf, sizeof(line_buf), "State Count (UST1) : %u (Land=%u, Sea=%u)\n",
                          io_metrics.state_count, io_metrics.land_state_count, io_metrics.sea_state_count); ofs << line_buf;
            std::snprintf(line_buf, sizeof(line_buf), "Shape Classes      : Compact=%u, Elongated=%u, CoastalStrip=%u, Island/Arch=%u, SeaBasin=%u\n",
                          io_metrics.shape_class_counts[0], io_metrics.shape_class_counts[1],
                          io_metrics.shape_class_counts[2], io_metrics.shape_class_counts[3],
                          io_metrics.shape_class_counts[4]); ofs << line_buf;
            std::snprintf(line_buf, sizeof(line_buf), "Land Incircle (FH) : Mean=%.5f, Median=%.5f, Max=%.5f | FlatRatio=%.1f%% | MeanGrade=%.2f\n",
                          io_metrics.mean_incircle_norm, io_metrics.median_incircle_norm, io_metrics.max_incircle_norm,
                          io_metrics.mean_flat_area_ratio * 100.0f, io_metrics.mean_grade_cost); ofs << line_buf;
            std::snprintf(line_buf, sizeof(line_buf), "Portal Specs (1:1) : Total=%u (Road=%u, RiverBridge=%u, CoastalPort=%u, CliffBlocked=%u, Fallback=%u)\n",
                          io_metrics.portal_count,
                          io_metrics.portal_kind_counts[0], io_metrics.portal_kind_counts[1],
                          io_metrics.portal_kind_counts[2], io_metrics.portal_kind_counts[3],
                          io_metrics.fallback_portal_count); ofs << line_buf;
            ofs << "================================================================================\n";
            ofs.flush();
            if (!ofs.good()) {
                io_metrics.diag_code = static_cast<uint8_t>(FAIL_URBAN_QA_EXPORT_ERROR);
                return FAIL_URBAN_QA_EXPORT_ERROR;
            }
        }

        if (!output_spec_map_png_path.empty()) {
            if (!jsys_render_urban_spec_map_png_03_fb(
                    cfg, planet_id_dec, env, spec, io_metrics,
                    output_spec_map_png_path, io_metrics.spec_map_png_bytes)) {
                io_metrics.diag_code = static_cast<uint8_t>(FAIL_URBAN_QA_EXPORT_ERROR);
                return FAIL_URBAN_QA_EXPORT_ERROR;
            }
        }
    }

    io_metrics.diag_code = static_cast<uint8_t>(PASS_URBAN_SUCCESS);
    return PASS_URBAN_SUCCESS;
}

#endif // J_SYSTEM_FB_03_FB_URBAN_SUBSTRATE_EXPORTER_HPP
