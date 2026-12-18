// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef J_SYSTEM_FB_01_FB_ENV_POTENTIAL_FIELD_HPP
#define J_SYSTEM_FB_01_FB_ENV_POTENTIAL_FIELD_HPP

// ============================================================================
// J_system 環境ポテンシャル場抽出機能ブロック: 01_FB_env_potential_field
// 仕様書: src/J_system/01_FB_docs/01_FB_env_potential_field.md
// 責務:
//   - 確定済み 'UST1' (sector_states, records), F_system (planet_border_edges),
//     生標高 (planet_coords), バイオーム (planet_biome_master) を読み取り専用で参照し、
//     連続 UV 格子 (720 x 360) 上の 4 チャンネル環境ポテンシャル場を抽出する:
//       Ch0 (R_hard):     海・大河・深谷・断崖・国境からの周期境界ユークリッド距離変換
//       Ch1 (C_grade):    傾斜・標高・岩盤硬度に基づく丘/山切り開きコスト (1.0..25.0)
//       Ch2 (Hydro_Guide):海岸/大河近接度(4bit) + 海岸平行/河川垂直軸角(4bit)
//       Ch3 (Resource):   生命肥沃度 Bio(4bit) + 鉱物・地熱適性 Min(4bit)
//   - 追加として 02_FB_state_urban_spec_builder 向けに海域内接距離場 r_sea_interior_px
//     および海岸接線/河川法線の個別角度場を保持する。
//   - 4 チャンネルを行単位 Sub フィルタ + 純粋 C++23 RFC 1950 Zlib/Deflate
//     (LZ77 ハッシュチェーン + Package-Merge 制限付き Dynamic Huffman) により圧縮する。
// ============================================================================

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <numbers>
#include <vector>

#include "../../ST/04_PUB_output_geometry.hpp"
#include "../../ST/06_PUB_natural_borders.hpp"
#include "../../ST/07_PUB_state_partition.hpp"
#include "../../ST/08_PUB_planet_manifest.hpp"
#include "../../ST/09_PUB_urban_substrate.hpp"

struct EnvPotentialFieldDataST {
    uint16_t width  = 0U;
    uint16_t height = 0U;
    float    world_wx = 1.0f;
    float    world_wy = 1.0f;

    // 4 チャンネル uint8 量子化場 (各 width * height)
    std::vector<uint8_t> ch0_r_hard;
    std::vector<uint8_t> ch1_c_grade;
    std::vector<uint8_t> ch2_hydro_guide;
    std::vector<uint8_t> ch3_resource;

    // 連続 float 場 (02_FB_state_urban_spec_builder & 03_FB_exporter 解析用)
    std::vector<float>   r_hard_px;
    std::vector<float>   r_sea_interior_px;
    std::vector<float>   r_sea_coast_px;
    std::vector<float>   c_grade_f;
    std::vector<float>   hydro_prox_f;
    std::vector<float>   hydro_axis_rad;
    std::vector<float>   d_coast_px;
    std::vector<float>   coast_tangent_rad;
    std::vector<float>   d_river_px;
    std::vector<float>   river_perp_rad;
    std::vector<float>   bio_suit_f;
    std::vector<float>   min_suit_f;
    std::vector<float>   elev_f;

    // マスク・状態キャッシュ (各 width * height)
    std::vector<uint8_t>  is_ocean;
    std::vector<uint8_t>  is_hard_barrier;
    std::vector<uint8_t>  is_sea_barrier;
    std::vector<uint8_t>  is_river_px;
    std::vector<uint8_t>  is_coast_px;
    std::vector<uint8_t>  is_valley_px;
    std::vector<uint8_t>  is_cliff_px;
    std::vector<uint8_t>  is_ridge_px;
    std::vector<uint8_t>  is_bottleneck_px;
    std::vector<uint8_t>  biome_raw_px;
    std::vector<uint16_t> state_id_px;

    // Zlib/Deflate 圧縮ペイロード
    std::vector<uint8_t>  compressed_payload;
    uint32_t              ocean_pixel_count   = 0U;
    uint32_t              barrier_pixel_count = 0U;
};

// ----------------------------------------------------------------------------
// 1. Felzenszwalb-Huttenlocher 周期 X 境界・最近傍点追跡付き 2D ユークリッド距離変換
// ----------------------------------------------------------------------------
inline void jsys_edt_1d_parabola_01_fb(
    const float* f,
    int32_t n,
    float step_w,
    float* out_d2,
    int32_t* out_src,
    std::vector<int32_t>& v,
    std::vector<float>& z
) {
    constexpr float kInf = 1.0e20f;
    const float sw2 = step_w * step_w;
    const float inv_2sw2 = 0.5f / sw2;

    v.resize(static_cast<size_t>(n));
    z.resize(static_cast<size_t>(n + 1));

    int32_t k = 0;
    v[0] = 0;
    z[0] = -kInf;
    z[1] = +kInf;

    for (int32_t q = 1; q < n; ++q) {
        float s = 0.0f;
        while (true) {
            const int32_t vk = v[static_cast<size_t>(k)];
            const float fk = f[vk];
            const float fq = f[q];
            if (fq >= kInf * 0.5f) {
                s = kInf;
                break;
            }
            if (fk >= kInf * 0.5f) {
                if (k == 0) {
                    v[0] = q;
                    z[0] = -kInf;
                    z[1] = +kInf;
                    s = -kInf;
                    break;
                }
                --k;
                continue;
            }
            const float q_f  = static_cast<float>(q);
            const float vk_f = static_cast<float>(vk);
            s = ((fq + sw2 * q_f * q_f) - (fk + sw2 * vk_f * vk_f)) * inv_2sw2 / (q_f - vk_f);
            if (s > z[static_cast<size_t>(k)]) {
                break;
            }
            if (k == 0) {
                v[0] = q;
                z[0] = -kInf;
                z[1] = +kInf;
                s = -kInf;
                break;
            }
            --k;
        }
        if (f[q] < kInf * 0.5f && s > -kInf * 0.5f) {
            ++k;
            v[static_cast<size_t>(k)] = q;
            z[static_cast<size_t>(k)] = s;
            z[static_cast<size_t>(k + 1)] = +kInf;
        }
    }

    int32_t ptr = 0;
    for (int32_t q = 0; q < n; ++q) {
        const float qf = static_cast<float>(q);
        while (ptr < k && z[static_cast<size_t>(ptr + 1)] < qf) {
            ++ptr;
        }
        const int32_t vp = v[static_cast<size_t>(ptr)];
        const float d = qf - static_cast<float>(vp);
        out_d2[q]  = f[vp] + sw2 * d * d;
        out_src[q] = vp;
    }
}

inline void jsys_periodic_x_edt_2d_01_fb(
    uint16_t width_u16,
    uint16_t height_u16,
    const std::vector<uint8_t>& feature_mask,
    float wx_scale,
    float wy_scale,
    std::vector<float>& out_dist,
    std::vector<int32_t>* out_near_x = nullptr,
    std::vector<int32_t>* out_near_y = nullptr
) {
    const int32_t W = static_cast<int32_t>(width_u16);
    const int32_t H = static_cast<int32_t>(height_u16);
    const size_t N = static_cast<size_t>(W) * static_cast<size_t>(H);
    out_dist.assign(N, 1.0e9f);
    if (out_near_x != nullptr) out_near_x->assign(N, -1);
    if (out_near_y != nullptr) out_near_y->assign(N, -1);

    bool has_any = false;
    for (size_t i = 0U; i < N; ++i) {
        if (feature_mask[i] != 0U) {
            has_any = true;
            break;
        }
    }
    if (!has_any) {
        return;
    }

    constexpr float kInf = 1.0e20f;
    const int32_t pad = W / 2;
    const int32_t ext_w = W + 2 * pad;

    std::vector<float>   row_in(static_cast<size_t>(ext_w));
    std::vector<float>   row_d2_out(static_cast<size_t>(ext_w));
    std::vector<int32_t> row_src_out(static_cast<size_t>(ext_w));
    std::vector<float>   pass1_d2(N);
    std::vector<int32_t> pass1_nx(N);
    std::vector<int32_t> scratch_v;
    std::vector<float>   scratch_z;

    auto wrap_x = [W](int32_t x) noexcept -> int32_t {
        const int32_t r = x % W;
        return (r < 0) ? (r + W) : r;
    };

    // Pass 1: 水平 (周期 X パディング)
    for (int32_t y = 0; y < H; ++y) {
        const size_t row_off = static_cast<size_t>(y) * static_cast<size_t>(W);
        for (int32_t ex = 0; ex < ext_w; ++ex) {
            const int32_t rx = wrap_x(ex - pad);
            row_in[static_cast<size_t>(ex)] = (feature_mask[row_off + static_cast<size_t>(rx)] != 0U) ? 0.0f : kInf;
        }
        jsys_edt_1d_parabola_01_fb(
            row_in.data(), ext_w, wx_scale,
            row_d2_out.data(), row_src_out.data(),
            scratch_v, scratch_z
        );
        for (int32_t x = 0; x < W; ++x) {
            const int32_t ex = x + pad;
            pass1_d2[row_off + static_cast<size_t>(x)] = row_d2_out[static_cast<size_t>(ex)];
            pass1_nx[row_off + static_cast<size_t>(x)] = wrap_x(row_src_out[static_cast<size_t>(ex)] - pad);
        }
    }

    // Pass 2: 垂直
    std::vector<float>   col_in(static_cast<size_t>(H));
    std::vector<float>   col_d2_out(static_cast<size_t>(H));
    std::vector<int32_t> col_src_out(static_cast<size_t>(H));

    for (int32_t x = 0; x < W; ++x) {
        for (int32_t y = 0; y < H; ++y) {
            col_in[static_cast<size_t>(y)] = pass1_d2[static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x)];
        }
        jsys_edt_1d_parabola_01_fb(
            col_in.data(), H, wy_scale,
            col_d2_out.data(), col_src_out.data(),
            scratch_v, scratch_z
        );
        for (int32_t y = 0; y < H; ++y) {
            const size_t idx = static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x);
            const float d2 = col_d2_out[static_cast<size_t>(y)];
            out_dist[idx] = (d2 > 0.0f && d2 < kInf * 0.25f) ? std::sqrt(d2) : 0.0f;
            const int32_t ny = col_src_out[static_cast<size_t>(y)];
            if (out_near_y != nullptr) {
                (*out_near_y)[idx] = ny;
            }
            if (out_near_x != nullptr) {
                (*out_near_x)[idx] = pass1_nx[static_cast<size_t>(ny) * static_cast<size_t>(W) + static_cast<size_t>(x)];
            }
        }
    }
}

// ----------------------------------------------------------------------------
// 2. 純粋 C++23 RFC 1950 Zlib / RFC 1951 Deflate (LZ77 + Dynamic Huffman)
// ----------------------------------------------------------------------------
inline uint32_t jsys_adler32_01_fb(const uint8_t* data, size_t len) noexcept {
    constexpr uint32_t kModAdler = 65521U;
    uint32_t s1 = 1U;
    uint32_t s2 = 0U;
    for (size_t i = 0U; i < len; ++i) {
        s1 = (s1 + data[i]) % kModAdler;
        s2 = (s2 + s1) % kModAdler;
    }
    return (s2 << 16U) | s1;
}

struct JZlibBitWriterST {
    std::vector<uint8_t> bytes;
    uint32_t bitbuf = 0U;
    int      bitcnt = 0;

    void write_bits_lsb(uint32_t val, int n) {
        if (n <= 0) return;
        bitbuf |= (val << static_cast<unsigned>(bitcnt));
        bitcnt += n;
        while (bitcnt >= 8) {
            bytes.push_back(static_cast<uint8_t>(bitbuf & 0xFFU));
            bitbuf >>= 8U;
            bitcnt -= 8;
        }
    }
    void write_bits_msb(uint32_t code, int len) {
        for (int i = len - 1; i >= 0; --i) {
            write_bits_lsb((code >> static_cast<unsigned>(i)) & 1U, 1);
        }
    }
    void flush_byte() {
        if (bitcnt > 0) {
            bytes.push_back(static_cast<uint8_t>(bitbuf & 0xFFU));
            bitbuf = 0U;
            bitcnt = 0;
        }
    }
};

struct JZlibPkgNodeST {
    uint64_t weight = 0ULL;
    int32_t  sym    = -1; // >= 0: leaf symbol
    int32_t  left   = -1; // >= 0: child node index in flat pool
    int32_t  right  = -1;
};

// Package-Merge 法により最大符号長 max_bits 厳守の完全ハフマン長配列を構築
inline void jsys_compute_limited_huffman_lengths_01_fb(
    const uint32_t* freqs,
    size_t num_syms,
    int max_bits,
    std::vector<uint8_t>& out_lens
) {
    out_lens.assign(num_syms, 0U);
    struct SymFreq { uint32_t freq; uint16_t sym; };
    std::vector<SymFreq> active;
    active.reserve(num_syms);
    for (size_t s = 0U; s < num_syms; ++s) {
        if (freqs[s] > 0U) {
            active.push_back({freqs[s], static_cast<uint16_t>(s)});
        }
    }
    if (active.empty()) {
        if (num_syms >= 2U) {
            out_lens[0] = 1U;
            out_lens[1] = 1U;
        } else if (num_syms == 1U) {
            out_lens[0] = 1U;
        }
        return;
    }
    if (active.size() == 1U) {
        const uint16_t only_sym = active[0].sym;
        out_lens[only_sym] = 1U;
        if (num_syms >= 2U) {
            const size_t dummy = (only_sym == 0U) ? 1U : 0U;
            out_lens[dummy] = 1U;
        }
        return;
    }

    std::sort(active.begin(), active.end(), [](const SymFreq& a, const SymFreq& b) {
        return (a.freq != b.freq) ? (a.freq < b.freq) : (a.sym < b.sym);
    });

    const size_t K = active.size();
    std::vector<JZlibPkgNodeST> pool;
    pool.reserve(static_cast<size_t>(max_bits) * K * 2U);

    std::vector<int32_t> prev_level;
    std::vector<int32_t> cur_level;
    prev_level.reserve(K * 2U);
    cur_level.reserve(K * 2U);

    for (int depth = 0; depth < max_bits; ++depth) {
        std::vector<int32_t> packages;
        packages.reserve(prev_level.size() / 2U);
        for (size_t j = 0U; j + 1U < prev_level.size(); j += 2U) {
            const int32_t li = prev_level[j];
            const int32_t ri = prev_level[j + 1U];
            const int32_t ni = static_cast<int32_t>(pool.size());
            pool.push_back({pool[static_cast<size_t>(li)].weight + pool[static_cast<size_t>(ri)].weight, -1, li, ri});
            packages.push_back(ni);
        }

        cur_level.clear();
        size_t ia = 0U;
        size_t ip = 0U;
        while (ia < K || ip < packages.size()) {
            const bool take_leaf =
                (ip >= packages.size()) ||
                (ia < K && static_cast<uint64_t>(active[ia].freq) <= pool[static_cast<size_t>(packages[ip])].weight);
            if (take_leaf) {
                const int32_t ni = static_cast<int32_t>(pool.size());
                pool.push_back({static_cast<uint64_t>(active[ia].freq), static_cast<int32_t>(active[ia].sym), -1, -1});
                cur_level.push_back(ni);
                ++ia;
            } else {
                cur_level.push_back(packages[ip]);
                ++ip;
            }
        }
        prev_level.swap(cur_level);
    }

    const size_t take_count = std::min(prev_level.size(), 2U * (K - 1U));
    std::vector<int32_t> stack;
    stack.reserve(take_count * 4U);
    for (size_t i = 0U; i < take_count; ++i) {
        stack.push_back(prev_level[i]);
    }
    while (!stack.empty()) {
        const int32_t idx = stack.back();
        stack.pop_back();
        const JZlibPkgNodeST& nd = pool[static_cast<size_t>(idx)];
        if (nd.sym >= 0) {
            ++out_lens[static_cast<size_t>(nd.sym)];
        } else {
            if (nd.left >= 0)  stack.push_back(nd.left);
            if (nd.right >= 0) stack.push_back(nd.right);
        }
    }
}

inline void jsys_build_canonical_codes_01_fb(
    const std::vector<uint8_t>& lens,
    int max_bits,
    std::vector<uint16_t>& out_codes
) {
    out_codes.assign(lens.size(), 0U);
    std::vector<uint32_t> bl_count(static_cast<size_t>(max_bits + 1), 0U);
    for (uint8_t l : lens) {
        if (l > 0U && l <= static_cast<uint8_t>(max_bits)) {
            ++bl_count[l];
        }
    }
    std::vector<uint32_t> next_code(static_cast<size_t>(max_bits + 1), 0U);
    uint32_t code = 0U;
    for (int bits = 1; bits <= max_bits; ++bits) {
        code = (code + bl_count[static_cast<size_t>(bits - 1)]) << 1U;
        next_code[static_cast<size_t>(bits)] = code;
    }
    for (size_t sym = 0U; sym < lens.size(); ++sym) {
        const uint8_t l = lens[sym];
        if (l > 0U) {
            out_codes[sym] = static_cast<uint16_t>(next_code[l]++);
        }
    }
}

inline void jsys_zlib_compress_bytes_01_fb(
    const std::vector<uint8_t>& raw,
    std::vector<uint8_t>& out_zlib
) {
    static constexpr std::array<uint16_t, 29> kLenBase = {{
        3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258
    }};
    static constexpr std::array<uint8_t, 29> kLenExtra = {{
        0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0
    }};
    static constexpr std::array<uint16_t, 30> kDistBase = {{
        1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,
        1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
    }};
    static constexpr std::array<uint8_t, 30> kDistExtra = {{
        0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
    }};
    static constexpr std::array<uint8_t, 19> kClOrder = {{
        16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15
    }};

    constexpr uint32_t kWinSize   = 32768U;
    constexpr uint32_t kWinMask   = kWinSize - 1U;
    constexpr uint32_t kHashSize  = 32768U;
    constexpr uint32_t kHashMask  = kHashSize - 1U;
    constexpr uint32_t kMaxChain  = 48U;
    constexpr uint32_t kMinMatch  = 3U;
    constexpr uint32_t kMaxMatch  = 258U;
    constexpr size_t   kBlockToks = 65536U;

    const size_t n = raw.size();
    struct LzToken {
        uint16_t val;  // lit (0..255) or length (3..258)
        uint16_t dist; // 0 = literal, 1..32768 = match distance
    };
    std::vector<LzToken> tokens;
    tokens.reserve(n / 2U + 128U);

    // 1. LZ77 3バイトハッシュチェーン + Lazy Matching
    std::vector<int32_t> head(kHashSize, -1);
    std::vector<int32_t> prev(kWinSize, -1);

    auto hash3 = [&](size_t p) noexcept -> uint32_t {
        const uint32_t h = (static_cast<uint32_t>(raw[p]) << 10U) ^
                           (static_cast<uint32_t>(raw[p + 1U]) << 5U) ^
                           static_cast<uint32_t>(raw[p + 2U]);
        return (h * 0x9E3779B1U) & kHashMask;
    };

    auto insert_hash = [&](size_t p) noexcept {
        if (p + 2U >= n) return;
        const uint32_t h = hash3(p);
        prev[p & kWinMask] = head[h];
        head[h] = static_cast<int32_t>(p);
    };

    auto find_best = [&](size_t p, uint32_t& out_len, uint32_t& out_dist) noexcept {
        out_len  = 0U;
        out_dist = 0U;
        if (p + kMinMatch > n) return;
        const uint32_t max_l = static_cast<uint32_t>(std::min<size_t>(kMaxMatch, n - p));
        const uint32_t h = hash3(p);
        int32_t cand = head[h];
        const int32_t min_pos = (p > kWinSize) ? static_cast<int32_t>(p - kWinSize) : 0;
        uint32_t steps = 0U;
        while (cand >= min_pos && steps < kMaxChain) {
            const size_t cp = static_cast<size_t>(cand);
            const uint32_t dist = static_cast<uint32_t>(p - cp);
            if (dist >= 1U && dist <= kWinSize) {
                if (out_len < kMinMatch || raw[cp + out_len] == raw[p + out_len]) {
                    if (raw[cp] == raw[p] && raw[cp + 1U] == raw[p + 1U] && raw[cp + 2U] == raw[p + 2U]) {
                        uint32_t ml = 3U;
                        while (ml < max_l && raw[cp + ml] == raw[p + ml]) {
                            ++ml;
                        }
                        if (ml > out_len) {
                            out_len  = ml;
                            out_dist = dist;
                            if (ml == max_l) break;
                        }
                    }
                }
            }
            const int32_t nxt = prev[cp & kWinMask];
            if (nxt >= cand) break;
            cand = nxt;
            ++steps;
        }
    };

    size_t pos = 0U;
    while (pos < n) {
        uint32_t len1 = 0U, dist1 = 0U;
        find_best(pos, len1, dist1);
        insert_hash(pos);

        if (len1 >= kMinMatch) {
            if (len1 < 96U && pos + 1U + kMinMatch <= n) {
                uint32_t len2 = 0U, dist2 = 0U;
                find_best(pos + 1U, len2, dist2);
                if (len2 > len1 + 1U) {
                    tokens.push_back({static_cast<uint16_t>(raw[pos]), 0U});
                    ++pos;
                    continue;
                }
            }
            tokens.push_back({static_cast<uint16_t>(len1), static_cast<uint16_t>(dist1)});
            for (uint32_t k = 1U; k < len1; ++k) {
                insert_hash(pos + k);
            }
            pos += len1;
        } else {
            tokens.push_back({static_cast<uint16_t>(raw[pos]), 0U});
            ++pos;
        }
    }

    auto len_to_code = [&](uint16_t len, uint32_t& out_sym, uint32_t& out_ex, int& out_eb) noexcept {
        size_t lc = 0U;
        for (size_t k = 0U; k < 29U; ++k) {
            if (len >= kLenBase[k]) lc = k;
        }
        out_sym = static_cast<uint32_t>(257U + lc);
        out_ex  = static_cast<uint32_t>(len - kLenBase[lc]);
        out_eb  = static_cast<int>(kLenExtra[lc]);
    };

    auto dist_to_code = [&](uint16_t dist, uint32_t& out_sym, uint32_t& out_ex, int& out_eb) noexcept {
        size_t dc = 0U;
        for (size_t k = 0U; k < 30U; ++k) {
            if (dist >= kDistBase[k]) dc = k;
        }
        out_sym = static_cast<uint32_t>(dc);
        out_ex  = static_cast<uint32_t>(dist - kDistBase[dc]);
        out_eb  = static_cast<int>(kDistExtra[dc]);
    };

    // 2. Zlib ヘッダ + Canonical Dynamic Huffman (BTYPE=10) ブロックエンコード
    JZlibBitWriterST bw;
    bw.bytes.reserve(n / 3U + 128U);
    bw.bytes.push_back(0x78U); // CMF: Deflate, 32KB window
    bw.bytes.push_back(0x9CU); // FLG: Default compression, valid FCHECK ((0x789C % 31) == 0)

    const size_t total_toks = tokens.size();
    const size_t num_blocks = std::max<size_t>(1U, (total_toks + kBlockToks - 1U) / kBlockToks);

    for (size_t b = 0U; b < num_blocks; ++b) {
        const size_t t_beg = b * kBlockToks;
        const size_t t_end = std::min(total_toks, t_beg + kBlockToks);
        const uint32_t bfinal = (b + 1U == num_blocks) ? 1U : 0U;

        std::array<uint32_t, 286> ll_freq{};
        std::array<uint32_t, 30>  d_freq{};
        ll_freq[256] = 1U; // EOB

        for (size_t ti = t_beg; ti < t_end; ++ti) {
            const LzToken& tk = tokens[ti];
            if (tk.dist == 0U) {
                ++ll_freq[tk.val];
            } else {
                uint32_t lsym = 0U, lex = 0U, dsym = 0U, dex = 0U;
                int leb = 0, deb = 0;
                len_to_code(tk.val, lsym, lex, leb);
                dist_to_code(tk.dist, dsym, dex, deb);
                ++ll_freq[lsym];
                ++d_freq[dsym];
            }
        }

        std::vector<uint8_t>  ll_lens;
        std::vector<uint8_t>  d_lens;
        std::vector<uint16_t> ll_codes;
        std::vector<uint16_t> d_codes;
        jsys_compute_limited_huffman_lengths_01_fb(ll_freq.data(), 286U, 15, ll_lens);
        jsys_compute_limited_huffman_lengths_01_fb(d_freq.data(), 30U, 15, d_lens);
        jsys_build_canonical_codes_01_fb(ll_lens, 15, ll_codes);
        jsys_build_canonical_codes_01_fb(d_lens, 15, d_codes);

        size_t hlit = 286U;
        while (hlit > 257U && ll_lens[hlit - 1U] == 0U) --hlit;
        size_t hdist = 30U;
        while (hdist > 1U && d_lens[hdist - 1U] == 0U) --hdist;

        std::vector<uint8_t> combined_lens;
        combined_lens.reserve(hlit + hdist);
        combined_lens.insert(combined_lens.end(), ll_lens.begin(), ll_lens.begin() + static_cast<ptrdiff_t>(hlit));
        combined_lens.insert(combined_lens.end(), d_lens.begin(), d_lens.begin() + static_cast<ptrdiff_t>(hdist));

        struct ClSym { uint8_t sym; uint8_t ex; uint8_t eb; };
        std::vector<ClSym> cl_seq;
        cl_seq.reserve(combined_lens.size());
        std::array<uint32_t, 19> cl_freq{};

        size_t ci = 0U;
        while (ci < combined_lens.size()) {
            const uint8_t v = combined_lens[ci];
            if (v == 0U) {
                size_t run = 1U;
                while (ci + run < combined_lens.size() && combined_lens[ci + run] == 0U && run < 138U) {
                    ++run;
                }
                if (run >= 11U) {
                    cl_seq.push_back({18U, static_cast<uint8_t>(run - 11U), 7U});
                    ++cl_freq[18];
                    ci += run;
                } else if (run >= 3U) {
                    cl_seq.push_back({17U, static_cast<uint8_t>(run - 3U), 3U});
                    ++cl_freq[17];
                    ci += run;
                } else {
                    cl_seq.push_back({0U, 0U, 0U});
                    ++cl_freq[0];
                    ++ci;
                }
            } else {
                cl_seq.push_back({v, 0U, 0U});
                ++cl_freq[v];
                ++ci;
                size_t run = 0U;
                while (ci + run < combined_lens.size() && combined_lens[ci + run] == v && run < 6U) {
                    ++run;
                }
                if (run >= 3U) {
                    cl_seq.push_back({16U, static_cast<uint8_t>(run - 3U), 2U});
                    ++cl_freq[16];
                    ci += run;
                }
            }
        }

        std::vector<uint8_t>  cl_lens;
        std::vector<uint16_t> cl_codes;
        jsys_compute_limited_huffman_lengths_01_fb(cl_freq.data(), 19U, 7, cl_lens);
        jsys_build_canonical_codes_01_fb(cl_lens, 7, cl_codes);

        size_t hclen = 19U;
        while (hclen > 4U && cl_lens[kClOrder[hclen - 1U]] == 0U) --hclen;

        bw.write_bits_lsb(bfinal, 1);
        bw.write_bits_lsb(2U, 2); // BTYPE = Dynamic Huffman
        bw.write_bits_lsb(static_cast<uint32_t>(hlit - 257U), 5);
        bw.write_bits_lsb(static_cast<uint32_t>(hdist - 1U), 5);
        bw.write_bits_lsb(static_cast<uint32_t>(hclen - 4U), 4);
        for (size_t k = 0U; k < hclen; ++k) {
            bw.write_bits_lsb(cl_lens[kClOrder[k]], 3);
        }
        for (const ClSym& cs : cl_seq) {
            bw.write_bits_msb(cl_codes[cs.sym], cl_lens[cs.sym]);
            if (cs.eb > 0U) bw.write_bits_lsb(cs.ex, cs.eb);
        }

        for (size_t ti = t_beg; ti < t_end; ++ti) {
            const LzToken& tk = tokens[ti];
            if (tk.dist == 0U) {
                const uint32_t s = tk.val;
                bw.write_bits_msb(ll_codes[s], ll_lens[s]);
            } else {
                uint32_t lsym = 0U, lex = 0U, dsym = 0U, dex = 0U;
                int leb = 0, deb = 0;
                len_to_code(tk.val, lsym, lex, leb);
                dist_to_code(tk.dist, dsym, dex, deb);
                bw.write_bits_msb(ll_codes[lsym], ll_lens[lsym]);
                bw.write_bits_lsb(lex, leb);
                bw.write_bits_msb(d_codes[dsym], d_lens[dsym]);
                bw.write_bits_lsb(dex, deb);
            }
        }
        bw.write_bits_msb(ll_codes[256], ll_lens[256]);
    }

    bw.flush_byte();
    const uint32_t adler = jsys_adler32_01_fb(raw.data(), n);
    bw.bytes.push_back(static_cast<uint8_t>((adler >> 24U) & 0xFFU));
    bw.bytes.push_back(static_cast<uint8_t>((adler >> 16U) & 0xFFU));
    bw.bytes.push_back(static_cast<uint8_t>((adler >> 8U) & 0xFFU));
    bw.bytes.push_back(static_cast<uint8_t>(adler & 0xFFU));
    out_zlib.swap(bw.bytes);
}

// RFC 1950/1951 Deflate/Zlib Inflate デコーダ (Stored / Fixed / Dynamic 完全対応)
inline bool jsys_zlib_decompress_bytes_01_fb(
    const uint8_t* src,
    size_t src_len,
    size_t expected_raw_bytes,
    std::vector<uint8_t>& out_raw
) {
    if (src == nullptr || src_len < 6U) return false;
    const uint8_t cmf = src[0];
    const uint8_t flg = src[1];
    if ((cmf & 0x0FU) != 8U || ((cmf >> 4U) > 7U) || (((static_cast<uint16_t>(cmf) << 8U) | flg) % 31U != 0U) ||
        ((flg & 0x20U) != 0U)) {
        return false;
    }

    static constexpr std::array<uint16_t, 29> kLenBase = {{
        3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258
    }};
    static constexpr std::array<uint8_t, 29> kLenExtra = {{
        0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0
    }};
    static constexpr std::array<uint16_t, 30> kDistBase = {{
        1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,
        1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
    }};
    static constexpr std::array<uint8_t, 30> kDistExtra = {{
        0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
    }};
    static constexpr std::array<uint8_t, 19> kClOrder = {{
        16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15
    }};

    const size_t stream_end = src_len - 4U;
    size_t byte_pos = 2U;
    uint32_t bitbuf = 0U;
    int bitcnt = 0;

    auto ensure_bits = [&](int need) -> bool {
        while (bitcnt < need) {
            if (byte_pos >= stream_end) return false;
            bitbuf |= (static_cast<uint32_t>(src[byte_pos++]) << static_cast<unsigned>(bitcnt));
            bitcnt += 8;
        }
        return true;
    };
    auto read_bits = [&](int n, uint32_t& out) -> bool {
        if (n == 0) { out = 0U; return true; }
        if (!ensure_bits(n)) return false;
        out = bitbuf & ((1U << static_cast<unsigned>(n)) - 1U);
        bitbuf >>= static_cast<unsigned>(n);
        bitcnt -= n;
        return true;
    };

    struct DecTable {
        std::array<int32_t, 16> count{};
        std::array<int32_t, 16> offset{};
        std::vector<uint16_t>   syms;
        int max_bits = 0;

        bool build(const uint8_t* lens, size_t n) {
            count.fill(0);
            max_bits = 0;
            for (size_t i = 0U; i < n; ++i) {
                if (lens[i] > 15U) return false;
                if (lens[i] > 0U) {
                    ++count[lens[i]];
                    if (lens[i] > max_bits) max_bits = lens[i];
                }
            }
            if (max_bits == 0) {
                syms.clear();
                return true;
            }
            int32_t left = 1;
            for (int l = 1; l <= max_bits; ++l) {
                left <<= 1;
                left -= count[l];
                if (left < 0) return false;
            }
            offset.fill(0);
            int32_t total = 0;
            for (int l = 1; l <= max_bits; ++l) {
                offset[l] = total;
                total += count[l];
            }
            syms.resize(static_cast<size_t>(total));
            std::array<int32_t, 16> pos = offset;
            for (size_t i = 0U; i < n; ++i) {
                if (lens[i] > 0U) {
                    syms[static_cast<size_t>(pos[lens[i]]++)] = static_cast<uint16_t>(i);
                }
            }
            return true;
        }
    };

    auto decode_sym = [&](const DecTable& tbl, uint16_t& out_sym) -> bool {
        if (tbl.max_bits == 0) return false;
        int32_t code = 0;
        int32_t first = 0;
        int32_t index = 0;
        for (int len = 1; len <= tbl.max_bits; ++len) {
            uint32_t b = 0U;
            if (!read_bits(1, b)) return false;
            code |= static_cast<int32_t>(b);
            const int32_t c = tbl.count[len];
            if (code - c < first) {
                out_sym = tbl.syms[static_cast<size_t>(index + (code - first))];
                return true;
            }
            index += c;
            first += c;
            first <<= 1;
            code <<= 1;
        }
        return false;
    };

    out_raw.clear();
    out_raw.reserve(expected_raw_bytes);

    bool bfinal = false;
    while (!bfinal) {
        uint32_t bf = 0U, btype = 0U;
        if (!read_bits(1, bf) || !read_bits(2, btype)) return false;
        bfinal = (bf != 0U);

        if (btype == 0U) {
            const int skip = bitcnt & 7;
            if (skip > 0) {
                bitbuf >>= static_cast<unsigned>(skip);
                bitcnt -= skip;
            }
            while (bitcnt >= 8) {
                --byte_pos;
                bitcnt -= 8;
            }
            bitbuf = 0U;
            bitcnt = 0;
            if (byte_pos + 4U > stream_end) return false;
            const uint16_t len  = static_cast<uint16_t>(src[byte_pos]) | (static_cast<uint16_t>(src[byte_pos + 1U]) << 8U);
            const uint16_t nlen = static_cast<uint16_t>(src[byte_pos + 2U]) | (static_cast<uint16_t>(src[byte_pos + 3U]) << 8U);
            byte_pos += 4U;
            if ((len ^ 0xFFFFU) != nlen || byte_pos + len > stream_end || out_raw.size() + len > expected_raw_bytes) {
                return false;
            }
            out_raw.insert(out_raw.end(), src + byte_pos, src + byte_pos + len);
            byte_pos += len;
        } else if (btype == 1U || btype == 2U) {
            DecTable ll_tbl, d_tbl;
            if (btype == 1U) {
                std::array<uint8_t, 288> f_ll{};
                for (size_t i = 0U;   i <= 143U; ++i) f_ll[i] = 8U;
                for (size_t i = 144U; i <= 255U; ++i) f_ll[i] = 9U;
                for (size_t i = 256U; i <= 279U; ++i) f_ll[i] = 7U;
                for (size_t i = 280U; i <= 287U; ++i) f_ll[i] = 8U;
                std::array<uint8_t, 32> f_d{};
                f_d.fill(5U);
                if (!ll_tbl.build(f_ll.data(), f_ll.size()) || !d_tbl.build(f_d.data(), f_d.size())) return false;
            } else {
                uint32_t hlit_m = 0U, hdist_m = 0U, hclen_m = 0U;
                if (!read_bits(5, hlit_m) || !read_bits(5, hdist_m) || !read_bits(4, hclen_m)) return false;
                const size_t hlit  = static_cast<size_t>(hlit_m) + 257U;
                const size_t hdist = static_cast<size_t>(hdist_m) + 1U;
                const size_t hclen = static_cast<size_t>(hclen_m) + 4U;
                if (hlit > 286U || hdist > 32U || hclen > 19U) return false;

                std::array<uint8_t, 19> cl_lens{};
                for (size_t i = 0U; i < hclen; ++i) {
                    uint32_t v = 0U;
                    if (!read_bits(3, v)) return false;
                    cl_lens[kClOrder[i]] = static_cast<uint8_t>(v);
                }
                DecTable cl_tbl;
                if (!cl_tbl.build(cl_lens.data(), cl_lens.size())) return false;

                std::vector<uint8_t> comb(hlit + hdist, 0U);
                size_t ci = 0U;
                while (ci < comb.size()) {
                    uint16_t cs = 0U;
                    if (!decode_sym(cl_tbl, cs)) return false;
                    if (cs < 16U) {
                        comb[ci++] = static_cast<uint8_t>(cs);
                    } else {
                        uint32_t rep = 0U, ex = 0U;
                        uint8_t val = 0U;
                        if (cs == 16U) {
                            if (ci == 0U || !read_bits(2, ex)) return false;
                            rep = 3U + ex;
                            val = comb[ci - 1U];
                        } else if (cs == 17U) {
                            if (!read_bits(3, ex)) return false;
                            rep = 3U + ex;
                        } else {
                            if (!read_bits(7, ex)) return false;
                            rep = 11U + ex;
                        }
                        if (ci + rep > comb.size()) return false;
                        for (uint32_t r = 0U; r < rep; ++r) comb[ci++] = val;
                    }
                }
                if (!ll_tbl.build(comb.data(), hlit) || !d_tbl.build(comb.data() + hlit, hdist)) return false;
            }

            while (true) {
                uint16_t sym = 0U;
                if (!decode_sym(ll_tbl, sym)) return false;
                if (sym < 256U) {
                    if (out_raw.size() >= expected_raw_bytes) return false;
                    out_raw.push_back(static_cast<uint8_t>(sym));
                } else if (sym == 256U) {
                    break;
                } else {
                    if (sym > 285U) return false;
                    const size_t lc = static_cast<size_t>(sym - 257U);
                    uint32_t lex = 0U;
                    if (!read_bits(kLenExtra[lc], lex)) return false;
                    const uint32_t mlen = kLenBase[lc] + lex;

                    uint16_t dsym = 0U;
                    if (!decode_sym(d_tbl, dsym) || dsym >= 30U) return false;
                    uint32_t dex = 0U;
                    if (!read_bits(kDistExtra[dsym], dex)) return false;
                    const uint32_t mdist = kDistBase[dsym] + dex;
                    if (mdist == 0U || mdist > out_raw.size() || out_raw.size() + mlen > expected_raw_bytes) {
                        return false;
                    }
                    for (uint32_t k = 0U; k < mlen; ++k) {
                        out_raw.push_back(out_raw[out_raw.size() - mdist]);
                    }
                }
            }
        } else {
            return false;
        }
    }

    if (out_raw.size() != expected_raw_bytes) return false;
    const uint32_t expected_adler =
        (static_cast<uint32_t>(src[stream_end + 0U]) << 24U) |
        (static_cast<uint32_t>(src[stream_end + 1U]) << 16U) |
        (static_cast<uint32_t>(src[stream_end + 2U]) << 8U)  |
        static_cast<uint32_t>(src[stream_end + 3U]);
    return jsys_adler32_01_fb(out_raw.data(), out_raw.size()) == expected_adler;
}

inline void jsys_encode_env_field_01_fb(
    uint16_t fw,
    uint16_t fh,
    const std::vector<uint8_t>& ch0,
    const std::vector<uint8_t>& ch1,
    const std::vector<uint8_t>& ch2,
    const std::vector<uint8_t>& ch3,
    std::vector<uint8_t>& out_compressed
) {
    const size_t plane_sz = static_cast<size_t>(fw) * static_cast<size_t>(fh);
    std::vector<uint8_t> delta_planar(plane_sz * 4U);

    const std::array<const std::vector<uint8_t>*, 4> planes = {{ &ch0, &ch1, &ch2, &ch3 }};
    for (size_t c = 0U; c < 4U; ++c) {
        const std::vector<uint8_t>& src = *planes[c];
        uint8_t* dst = delta_planar.data() + c * plane_sz;
        for (uint16_t y = 0U; y < fh; ++y) {
            const size_t roff = static_cast<size_t>(y) * static_cast<size_t>(fw);
            uint8_t prev = 0U;
            for (uint16_t x = 0U; x < fw; ++x) {
                const uint8_t cur = src[roff + static_cast<size_t>(x)];
                dst[roff + static_cast<size_t>(x)] = static_cast<uint8_t>(cur - prev);
                prev = cur;
            }
        }
    }
    jsys_zlib_compress_bytes_01_fb(delta_planar, out_compressed);
}

inline bool jsys_decode_env_field_01_fb(
    uint16_t fw,
    uint16_t fh,
    const uint8_t* comp_data,
    size_t comp_bytes,
    std::vector<uint8_t>& out_ch0,
    std::vector<uint8_t>& out_ch1,
    std::vector<uint8_t>& out_ch2,
    std::vector<uint8_t>& out_ch3
) {
    const size_t plane_sz = static_cast<size_t>(fw) * static_cast<size_t>(fh);
    std::vector<uint8_t> delta_planar;
    if (!jsys_zlib_decompress_bytes_01_fb(comp_data, comp_bytes, plane_sz * 4U, delta_planar)) {
        return false;
    }
    out_ch0.resize(plane_sz);
    out_ch1.resize(plane_sz);
    out_ch2.resize(plane_sz);
    out_ch3.resize(plane_sz);
    const std::array<std::vector<uint8_t>*, 4> planes = {{ &out_ch0, &out_ch1, &out_ch2, &out_ch3 }};
    for (size_t c = 0U; c < 4U; ++c) {
        const uint8_t* src = delta_planar.data() + c * plane_sz;
        uint8_t* dst = planes[c]->data();
        for (uint16_t y = 0U; y < fh; ++y) {
            const size_t roff = static_cast<size_t>(y) * static_cast<size_t>(fw);
            uint8_t acc = 0U;
            for (uint16_t x = 0U; x < fw; ++x) {
                acc = static_cast<uint8_t>(acc + src[roff + static_cast<size_t>(x)]);
                dst[roff + static_cast<size_t>(x)] = acc;
            }
        }
    }
    return true;
}

// ----------------------------------------------------------------------------
// 3. 連続 4 チャンネル環境ポテンシャル場の抽出メインエントリーポイント
// ----------------------------------------------------------------------------
inline UrbanSubstrateDiagCode execute_env_potential_field_j01_fb(
    const UrbanSubstrateConfigST& cfg,
    const std::vector<uint16_t>& sector_states,
    const std::vector<StateRecordST>& records,
    const std::vector<uint8_t>& packed_edges,
    const std::vector<int16_t>& elev_m,
    const std::vector<uint8_t>& biome_raw,
    EnvPotentialFieldDataST& out_field
) {
    const uint16_t W  = cfg.map_width;
    const uint16_t H  = cfg.map_height;
    const uint16_t FW = static_cast<uint16_t>(cfg.field_width);
    const uint16_t FH = static_cast<uint16_t>(cfg.field_height);
    if (W == 0U || H == 0U || FW == 0U || FH == 0U) {
        return FAIL_URBAN_INVALID_CONFIG;
    }
    const size_t n_cells = static_cast<size_t>(W) * static_cast<size_t>(H);
    const size_t n_sec   = n_cells * static_cast<size_t>(STATE_SECTORS_PER_CELL_U16);
    if (sector_states.size() != n_sec || packed_edges.size() != n_sec ||
        elev_m.size() != n_cells || biome_raw.size() != n_cells || records.empty()) {
        return FAIL_URBAN_FIELD_ERROR;
    }

    const size_t n_px = static_cast<size_t>(FW) * static_cast<size_t>(FH);
    out_field = EnvPotentialFieldDataST{};
    out_field.width  = FW;
    out_field.height = FH;
    out_field.ch0_r_hard.assign(n_px, 0U);
    out_field.ch1_c_grade.assign(n_px, 0U);
    out_field.ch2_hydro_guide.assign(n_px, 0U);
    out_field.ch3_resource.assign(n_px, 0U);
    out_field.r_hard_px.assign(n_px, 0.0f);
    out_field.r_sea_interior_px.assign(n_px, 0.0f);
    out_field.r_sea_coast_px.assign(n_px, 0.0f);
    out_field.c_grade_f.assign(n_px, cfg.grade_flat_cost);
    out_field.hydro_prox_f.assign(n_px, 0.0f);
    out_field.hydro_axis_rad.assign(n_px, 0.0f);
    out_field.d_coast_px.assign(n_px, 1.0e9f);
    out_field.coast_tangent_rad.assign(n_px, -1.0f);
    out_field.d_river_px.assign(n_px, 1.0e9f);
    out_field.river_perp_rad.assign(n_px, -1.0f);
    out_field.bio_suit_f.assign(n_px, 0.0f);
    out_field.min_suit_f.assign(n_px, 0.0f);
    out_field.elev_f.assign(n_px, 0.0f);
    out_field.is_ocean.assign(n_px, 0U);
    out_field.is_hard_barrier.assign(n_px, 0U);
    out_field.is_sea_barrier.assign(n_px, 0U);
    out_field.is_river_px.assign(n_px, 0U);
    out_field.is_coast_px.assign(n_px, 0U);
    out_field.is_valley_px.assign(n_px, 0U);
    out_field.is_cliff_px.assign(n_px, 0U);
    out_field.is_ridge_px.assign(n_px, 0U);
    out_field.is_bottleneck_px.assign(n_px, 0U);
    out_field.biome_raw_px.assign(n_px, 0U);
    out_field.state_id_px.assign(n_px, 0U);

    // 近傍テーブル構築 (odd-q 対称位相)
    std::vector<int32_t> nbr_tbl(n_sec, -1);
    for (int32_t r = 0; r < static_cast<int32_t>(H); ++r) {
        for (int32_t c = 0; c < static_cast<int32_t>(W); ++c) {
            const size_t base = (static_cast<size_t>(r) * static_cast<size_t>(W) + static_cast<size_t>(c)) * 6U;
            for (int32_t d = 0; d < 6; ++d) {
                nbr_tbl[base + static_cast<size_t>(d)] =
                    hex_oddq_neighbor_index_st04(c, r, d, static_cast<int32_t>(W), static_cast<int32_t>(H));
            }
        }
    }

    // 1. C_system / B_system / G_system と完全一致する逆投影写像で全 FW x FH ピクセルをサンプリング
    const double span_x_step = static_cast<double>(W) + (1.0 / 6.0);
    const double span_y_step = static_cast<double>(H) + 1.0;
    const double x_orig = -(1.0 / 3.0);
    const double y_orig = -1.0;
    const double hy_scale = std::sqrt(3.0) * 0.5;
    const double inv_2sqrt3 = 1.0 / (2.0 * std::sqrt(3.0));
    const double spoke_len = hy_scale;
    const double px_per_hex_unit = (static_cast<double>(FW) / span_x_step) / 3.0;
    const double span_hx = static_cast<double>(W) * 3.0;
    const double half_span_hx = 0.5 * span_hx;
    const double inv_60_rad = 3.0 / std::numbers::pi;
    const double two_pi = 2.0 * std::numbers::pi;

    std::array<double, 6> spoke_ux{}, spoke_uy{};
    for (int d = 0; d < 6; ++d) {
        const double ang = static_cast<double>(d) * (std::numbers::pi / 3.0);
        spoke_ux[d] = std::sin(ang);
        spoke_uy[d] = std::cos(ang);
    }

    auto wrap_mod = [](int32_t a, int32_t m) noexcept -> int32_t {
        const int32_t r = a % m;
        return (r < 0) ? (r + m) : r;
    };

    std::vector<double> hx_1d(FW), x_step_1d(FW);
    for (uint32_t px = 0U; px < FW; ++px) {
        const double u = (static_cast<double>(px) + 0.5) / static_cast<double>(FW);
        x_step_1d[px] = u * span_x_step + x_orig;
        hx_1d[px] = x_step_1d[px] * 3.0;
    }

    const int32_t Wi = static_cast<int32_t>(W);
    const int32_t Hi = static_cast<int32_t>(H);

    // 実ワールド水平ステップ比 (世界距離の異方性正規化: span_x_m/FW vs span_y_m/FH)
    const double m_per_px_x = (span_x_step * static_cast<double>(HEX_GRID_STEP_X_M)) / static_cast<double>(FW);
    const double m_per_px_y = (span_y_step * static_cast<double>(HEX_GRID_STEP_Y_M)) / static_cast<double>(FH);
    const float world_wx = (cfg.grid_xy_aspect > 0.0f)
                               ? cfg.grid_xy_aspect
                               : static_cast<float>(m_per_px_x / std::max(1.0, m_per_px_y));
    const float world_wy = 1.0f;
    out_field.world_wx = world_wx;
    out_field.world_wy = world_wy;

    for (uint32_t py = 0U; py < FH; ++py) {
        const double v_bl = 1.0 - (static_cast<double>(py) + 0.5) / static_cast<double>(FH);
        const double y_step = v_bl * span_y_step + y_orig;
        const double hy = y_step * hy_scale;
        const int32_t inv_r_est = static_cast<int32_t>(std::llrint(y_step));
        const size_t row_off = static_cast<size_t>(py) * static_cast<size_t>(FW);

        for (uint32_t px = 0U; px < FW; ++px) {
            const double hx = hx_1d[px];
            const double x_step = x_step_1d[px];

            double d2_0 = 1.0e30, d2_1 = 1.0e30, d2_2 = 1.0e30;
            int32_t id_0 = 0, id_1 = 0, id_2 = 0;
            double cx_0 = 0.0, cy_0 = 0.0;

            for (int32_t dr = -2; dr <= 2; ++dr) {
                const int32_t inv_rk = std::clamp<int32_t>(inv_r_est + dr, 0, Hi - 1);
                const int32_t rrk = (Hi - 1) - inv_rk;
                const double oddk = ((rrk & 1) != 0) ? 1.0 : 0.0;
                const int32_t col_base = static_cast<int32_t>(std::llrint(x_step - 0.5 * oddk));
                const double cy_h = static_cast<double>(inv_rk) * hy_scale;
                const double dy = hy - cy_h;
                const double dy2 = dy * dy;

                for (int32_t dc = -1; dc <= 1; ++dc) {
                    const int32_t cck = wrap_mod(col_base + dc, Wi);
                    const int32_t cid = rrk * Wi + cck;
                    const double cx_h = (static_cast<double>(cck) + 0.5 * oddk) * 3.0;
                    double dx = hx - cx_h;
                    if (dx > half_span_hx) dx -= span_hx;
                    else if (dx < -half_span_hx) dx += span_hx;
                    const double d2 = dx * dx + dy2;

                    if (d2 < d2_0) {
                        id_2 = id_1; d2_2 = d2_1;
                        id_1 = id_0; d2_1 = d2_0;
                        id_0 = cid;  d2_0 = d2;
                        cx_0 = hx - dx;
                        cy_0 = cy_h;
                    } else if (cid != id_0 && d2 < d2_1) {
                        id_2 = id_1; d2_2 = d2_1;
                        id_1 = cid;  d2_1 = d2;
                    } else if (cid != id_0 && cid != id_1 && d2 < d2_2) {
                        id_2 = cid;  d2_2 = d2;
                    }
                }
            }

            const double rx = hx - cx_0;
            const double ry = hy - cy_0;
            double ang0 = std::atan2(rx, ry);
            if (ang0 < 0.0) ang0 += two_pi;
            const int32_t sec0 = std::clamp<int32_t>(static_cast<int32_t>(ang0 * inv_60_rad), 0, 5);
            const size_t base0 = static_cast<size_t>(id_0) * 6U;
            const uint16_t st_0 = sector_states[base0 + static_cast<size_t>(sec0)];

            const size_t pidx = row_off + static_cast<size_t>(px);
            out_field.state_id_px[pidx] = st_0;
            out_field.biome_raw_px[pidx] = biome_raw[static_cast<size_t>(id_0)];

            const bool oc0 = (cfg.is_gas_giant == 0U) &&
                             (((records[st_0].domain_flags & STATE_DOMAIN_OCEAN) != 0U) ||
                              test_urban_biome_mask_bit_st09(cfg.ocean_biome_mask_lo, cfg.ocean_biome_mask_hi, biome_raw[static_cast<size_t>(id_0)]));
            out_field.is_ocean[pidx] = oc0 ? 1U : 0U;
            if (oc0) {
                ++out_field.ocean_pixel_count;
            }

            // 逆距離加重による連続標高補間 (同ドメイン優遇で海岸壁の滲みを抑制)
            {
                const double w0 = 1.0 / std::sqrt(d2_0 + 0.04);
                double w_sum = w0;
                double e_sum = w0 * static_cast<double>(elev_m[static_cast<size_t>(id_0)]);
                auto try_blend = [&](int32_t cid_k, double d2_k) {
                    if (d2_k > 9.0) return;
                    const bool ock = test_urban_biome_mask_bit_st09(cfg.ocean_biome_mask_lo, cfg.ocean_biome_mask_hi, biome_raw[static_cast<size_t>(cid_k)]);
                    if (ock != oc0) return;
                    const double wk = 1.0 / std::sqrt(d2_k + 0.04);
                    w_sum += wk;
                    e_sum += wk * static_cast<double>(elev_m[static_cast<size_t>(cid_k)]);
                };
                try_blend(id_1, d2_1);
                try_blend(id_2, d2_2);
                out_field.elev_f[pidx] = static_cast<float>(e_sum / w_sum);
            }

            // 外周辺距離・属性・隣接セクタのステート判定
            const double d_outer_px = (d2_1 - d2_0) * inv_2sqrt3 * px_per_hex_unit;
            uint8_t otype = 0U;
            if (id_0 != id_1) {
                for (int32_t d = 0; d < 6; ++d) {
                    if (nbr_tbl[base0 + static_cast<size_t>(d)] == id_1) {
                        otype = static_cast<uint8_t>(unpack_outer_edge_type_st06(packed_edges[base0 + static_cast<size_t>(d)]));
                        break;
                    }
                }
            }
            const int32_t rr1 = id_1 / Wi;
            const int32_t cc1 = id_1 % Wi;
            const double odd1 = ((rr1 & 1) != 0) ? 1.0 : 0.0;
            const double cx_1 = (static_cast<double>(cc1) + 0.5 * odd1) * 3.0;
            const double cy_1 = static_cast<double>((Hi - 1) - rr1) * hy_scale;
            double dx_1 = hx - cx_1;
            if (dx_1 > half_span_hx) dx_1 -= span_hx;
            else if (dx_1 < -half_span_hx) dx_1 += span_hx;
            const double dy_1 = hy - cy_1;
            double ang1 = std::atan2(dx_1, dy_1);
            if (ang1 < 0.0) ang1 += two_pi;
            const int32_t sec1 = std::clamp<int32_t>(static_cast<int32_t>(ang1 * inv_60_rad), 0, 5);
            const uint16_t st_outer = sector_states[static_cast<size_t>(id_1) * 6U + static_cast<size_t>(sec1)];

            const bool is_st_outer = (st_0 != st_outer);
            bool hard_bar = oc0;
            bool sea_bar  = !oc0;

            if (d_outer_px <= 1.15) {
                if (otype == static_cast<uint8_t>(BorderEdgeType::LAND_SEA)) {
                    out_field.is_coast_px[pidx] = 1U;
                    hard_bar = true;
                    sea_bar  = true;
                } else if (otype == static_cast<uint8_t>(BorderEdgeType::ESCARPMENT)) {
                    out_field.is_cliff_px[pidx] = 1U;
                    hard_bar = true;
                } else if (otype == static_cast<uint8_t>(BorderEdgeType::RIDGE)) {
                    out_field.is_ridge_px[pidx] = 1U;
                } else if (otype == static_cast<uint8_t>(BorderEdgeType::BOTTLENECK)) {
                    out_field.is_bottleneck_px[pidx] = 1U;
                }
                if (is_st_outer) {
                    hard_bar = true;
                    sea_bar  = true;
                }
            }

            // 内部スポーク距離判定 (大河・深谷)
            for (int32_t d = 0; d < 6; ++d) {
                const uint8_t sp_bt = static_cast<uint8_t>(unpack_spoke_edge_type_st06(packed_edges[base0 + static_cast<size_t>(d)]));
                if (sp_bt == 0U) continue;
                const uint16_t st_ccw = sector_states[base0 + static_cast<size_t>((d + 5) % 6)];
                const uint16_t st_cw  = sector_states[base0 + static_cast<size_t>(d)];
                const double proj = std::clamp(rx * spoke_ux[d] + ry * spoke_uy[d], 0.0, spoke_len);
                const double dxs = rx - proj * spoke_ux[d];
                const double dys = ry - proj * spoke_uy[d];
                const double d_px_s = std::sqrt(dxs * dxs + dys * dys) * px_per_hex_unit;
                if (d_px_s <= 1.25) {
                    if (sp_bt == static_cast<uint8_t>(BorderEdgeType::MAJOR_RIVER)) {
                        out_field.is_river_px[pidx] = 1U;
                        hard_bar = true;
                    } else if (sp_bt == static_cast<uint8_t>(BorderEdgeType::DEEP_VALLEY)) {
                        out_field.is_valley_px[pidx] = 1U;
                        hard_bar = true;
                    }
                } else if (st_ccw != st_cw && d_outer_px <= 1.15) {
                    hard_bar = true;
                }
            }

            out_field.is_hard_barrier[pidx] = hard_bar ? 1U : 0U;
            out_field.is_sea_barrier[pidx]  = sea_bar ? 1U : 0U;
            if (hard_bar) {
                ++out_field.barrier_pixel_count;
            }
        }
    }

    // 標高場の軽量 3x3 スムージング (同領域内のみでピクセル階段ノイズを滑らかにする)
    {
        std::vector<float> smooth_e(n_px);
        const int32_t FWi = static_cast<int32_t>(FW);
        const int32_t FHi = static_cast<int32_t>(FH);
        for (int32_t y = 0; y < FHi; ++y) {
            for (int32_t x = 0; x < FWi; ++x) {
                const size_t cidx = static_cast<size_t>(y) * static_cast<size_t>(FWi) + static_cast<size_t>(x);
                const uint8_t oc = out_field.is_ocean[cidx];
                double sum = 0.0, wsum = 0.0;
                for (int32_t dy = -1; dy <= 1; ++dy) {
                    const int32_t ny = std::clamp(y + dy, 0, FHi - 1);
                    for (int32_t dx = -1; dx <= 1; ++dx) {
                        const int32_t nx = wrap_mod(x + dx, FWi);
                        const size_t nidx = static_cast<size_t>(ny) * static_cast<size_t>(FWi) + static_cast<size_t>(nx);
                        if (out_field.is_ocean[nidx] != oc) continue;
                        const double w = (dx == 0 && dy == 0) ? 4.0 : ((dx == 0 || dy == 0) ? 2.0 : 1.0);
                        sum += w * static_cast<double>(out_field.elev_f[nidx]);
                        wsum += w;
                    }
                }
                smooth_e[cidx] = static_cast<float>((wsum > 0.0) ? (sum / wsum) : out_field.elev_f[cidx]);
            }
        }
        out_field.elev_f.swap(smooth_e);
    }

    // 2. Ch0 (R_hard): 周期 X EDT によるハード境界距離場
    {
        jsys_periodic_x_edt_2d_01_fb(
            FW, FH, out_field.is_hard_barrier,
            world_wx, world_wy,
            out_field.r_hard_px, nullptr, nullptr
        );
        const float max_d = std::max(1.0f, cfg.r_hard_max_px);
        for (size_t i = 0U; i < n_px; ++i) {
            if (out_field.is_ocean[i] != 0U) {
                out_field.r_hard_px[i]  = 0.0f;
                out_field.ch0_r_hard[i] = 0U;
            } else {
                const float norm = std::clamp(out_field.r_hard_px[i] / max_d, 0.0f, 1.0f);
                out_field.ch0_r_hard[i] = static_cast<uint8_t>(std::llround(norm * 255.0f));
            }
        }
    }

    // 海域ステート内接円および海岸距離場
    {
        jsys_periodic_x_edt_2d_01_fb(
            FW, FH, out_field.is_sea_barrier,
            world_wx, world_wy,
            out_field.r_sea_interior_px, nullptr, nullptr
        );
        std::vector<uint8_t> land_mask(n_px, 0U);
        for (size_t i = 0U; i < n_px; ++i) {
            land_mask[i] = (out_field.is_ocean[i] == 0U) ? 1U : 0U;
        }
        jsys_periodic_x_edt_2d_01_fb(
            FW, FH, land_mask,
            world_wx, world_wy,
            out_field.r_sea_coast_px, nullptr, nullptr
        );
    }

    // 3. Ch2 (Hydro_Guide): 海岸接線(平行) & 大河法線(垂直) の最近傍点ベース誘導場
    {
        std::vector<int32_t> cx_near, cy_near, rx_near, ry_near;
        jsys_periodic_x_edt_2d_01_fb(
            FW, FH, out_field.is_coast_px, world_wx, world_wy, out_field.d_coast_px, &cx_near, &cy_near
        );
        jsys_periodic_x_edt_2d_01_fb(
            FW, FH, out_field.is_river_px, world_wx, world_wy, out_field.d_river_px, &rx_near, &ry_near
        );

        const int32_t FWi = static_cast<int32_t>(FW);
        const int32_t FHi = static_cast<int32_t>(FH);
        const int32_t half_fw = FWi / 2;
        const float decay = std::max(1.0f, cfg.hydro_decay_px);

        for (int32_t y = 0; y < FHi; ++y) {
            for (int32_t x = 0; x < FWi; ++x) {
                const size_t i = static_cast<size_t>(y) * static_cast<size_t>(FWi) + static_cast<size_t>(x);
                const float dc = out_field.d_coast_px[i];
                const float dr = out_field.d_river_px[i];
                const float dmin = std::min(dc, dr);
                const float prox = (dmin < 1.0e6f) ? std::exp(-dmin / decay) : 0.0f;
                out_field.hydro_prox_f[i] = prox;

                if (cx_near[i] >= 0 && dc < 1.0e6f) {
                    int32_t dx = cx_near[i] - x;
                    if (dx > half_fw) dx -= FWi;
                    else if (dx < -half_fw) dx += FWi;
                    const double nx_w = static_cast<double>(dx) * static_cast<double>(world_wx);
                    const double ny_w = static_cast<double>(cy_near[i] - y) * static_cast<double>(world_wy);
                    const double tvx = -ny_w / std::max(0.1, static_cast<double>(world_wx));
                    const double tvy =  nx_w / std::max(0.1, static_cast<double>(world_wy));
                    if (tvx * tvx + tvy * tvy > 1.0e-8) {
                        double cang = std::atan2(tvy, tvx);
                        if (cang < 0.0) cang += std::numbers::pi;
                        if (cang >= std::numbers::pi) cang -= std::numbers::pi;
                        out_field.coast_tangent_rad[i] = static_cast<float>(cang);
                    }
                }
                if (rx_near[i] >= 0 && dr < 1.0e6f) {
                    int32_t dx = rx_near[i] - x;
                    if (dx > half_fw) dx -= FWi;
                    else if (dx < -half_fw) dx += FWi;
                    const double rvx = static_cast<double>(dx);
                    const double rvy = static_cast<double>(ry_near[i] - y);
                    if (rvx * rvx + rvy * rvy > 1.0e-8) {
                        double rang = std::atan2(rvy, rvx);
                        if (rang < 0.0) rang += std::numbers::pi;
                        if (rang >= std::numbers::pi) rang -= std::numbers::pi;
                        out_field.river_perp_rad[i] = static_cast<float>(rang);
                    }
                }

                double ang = 0.0;
                if (out_field.coast_tangent_rad[i] >= 0.0f &&
                    (dc <= dr * 1.15f || out_field.river_perp_rad[i] < 0.0f)) {
                    ang = static_cast<double>(out_field.coast_tangent_rad[i]);
                } else if (out_field.river_perp_rad[i] >= 0.0f) {
                    ang = static_cast<double>(out_field.river_perp_rad[i]);
                }
                out_field.hydro_axis_rad[i] = static_cast<float>(ang);

                const uint8_t prox_4 = static_cast<uint8_t>(std::clamp(std::llround(prox * 15.0f), 0LL, 15LL));
                const uint8_t axis_4 = static_cast<uint8_t>(std::clamp(static_cast<long long>(std::floor((ang / std::numbers::pi) * 16.0)), 0LL, 15LL));
                out_field.ch2_hydro_guide[i] = static_cast<uint8_t>((prox_4 << 4U) | (axis_4 & 0x0FU));
            }
        }
    }

    // 4. Ch1 (C_grade: 切り開きコスト場) & Ch3 (Resource: 生命/鉱物適性場)
    {
        const int32_t FWi = static_cast<int32_t>(FW);
        const int32_t FHi = static_cast<int32_t>(FH);
        const double span_dx_km = 2.0 * m_per_px_x * 0.001;
        const double span_dy_km = 2.0 * m_per_px_y * 0.001;

        std::vector<uint8_t> cliff_or_valley(n_px, 0U);
        std::vector<uint8_t> min_feature(n_px, 0U);
        for (size_t i = 0U; i < n_px; ++i) {
            cliff_or_valley[i] = (out_field.is_cliff_px[i] != 0U || out_field.is_valley_px[i] != 0U) ? 1U : 0U;
            min_feature[i] = (out_field.is_cliff_px[i] != 0U || out_field.is_ridge_px[i] != 0U || out_field.is_valley_px[i] != 0U) ? 1U : 0U;
        }
        std::vector<float> d_cliff, d_minf;
        jsys_periodic_x_edt_2d_01_fb(FW, FH, cliff_or_valley, world_wx, world_wy, d_cliff);
        jsys_periodic_x_edt_2d_01_fb(FW, FH, min_feature, world_wx, world_wy, d_minf);

        for (int32_t y = 0; y < FHi; ++y) {
            const int32_t ym = std::max(0, y - 1);
            const int32_t yp = std::min(FHi - 1, y + 1);
            for (int32_t x = 0; x < FWi; ++x) {
                const int32_t xm = wrap_mod(x - 1, FWi);
                const int32_t xp = wrap_mod(x + 1, FWi);
                const size_t i = static_cast<size_t>(y) * static_cast<size_t>(FWi) + static_cast<size_t>(x);

                const float exm   = out_field.elev_f[static_cast<size_t>(y) * static_cast<size_t>(FWi) + static_cast<size_t>(xm)];
                const float exp_v = out_field.elev_f[static_cast<size_t>(y) * static_cast<size_t>(FWi) + static_cast<size_t>(xp)];
                const float eym   = out_field.elev_f[static_cast<size_t>(ym) * static_cast<size_t>(FWi) + static_cast<size_t>(x)];
                const float eyp   = out_field.elev_f[static_cast<size_t>(yp) * static_cast<size_t>(FWi) + static_cast<size_t>(x)];

                const double dzdx = static_cast<double>(exp_v - exm) / std::max(1.0, span_dx_km);
                const double dzdy = static_cast<double>(eyp - eym) / std::max(1.0, span_dy_km);
                const float slope_m_per_km = static_cast<float>(std::sqrt(dzdx * dzdx + dzdy * dzdy));

                const uint8_t b_raw = out_field.biome_raw_px[i];
                const bool has_rad = (b_raw & BIOME_FLARE_RADIATION_MASK) != 0U;
                const bool is_oc   = (out_field.is_ocean[i] != 0U);
                const bool is_hab  = test_urban_biome_mask_bit_st09(cfg.habitable_biome_mask_lo, cfg.habitable_biome_mask_hi, b_raw);
                const bool is_rim  = test_urban_biome_mask_bit_st09(cfg.coastal_rim_mask_lo, cfg.coastal_rim_mask_hi, b_raw);
                const bool is_har  = test_urban_biome_mask_bit_st09(cfg.harsh_biome_mask_lo, cfg.harsh_biome_mask_hi, b_raw);
                const bool is_pol  = test_urban_biome_mask_bit_st09(cfg.polar_ice_mask_lo, cfg.polar_ice_mask_hi, b_raw);
                const bool is_minr = test_urban_biome_mask_bit_st09(cfg.mineral_rich_mask_lo, cfg.mineral_rich_mask_hi, b_raw);

                // --- Ch1: C_grade ---
                float grade = cfg.grade_flat_cost + slope_m_per_km * cfg.grade_slope_scale;
                const float elev_rel = std::max(0.0f, out_field.elev_f[i] - static_cast<float>(cfg.sea_level_m));
                grade += (elev_rel * 0.001f) * cfg.grade_elev_scale;
                if (is_har)  grade += cfg.grade_rock_hardness_harsh;
                if (is_pol)  grade += cfg.grade_rock_hardness_polar;
                if (is_minr) grade += cfg.grade_rock_hardness_mineral;
                if (d_cliff[i] <= 2.5f) {
                    grade += cfg.grade_cliff_boost * (1.0f - d_cliff[i] / 2.5f);
                }
                if (out_field.is_ridge_px[i] != 0U) {
                    grade += cfg.grade_ridge_boost;
                }
                if (is_oc) {
                    const float depth_km = std::max(0.0f, static_cast<float>(cfg.sea_level_m) - out_field.elev_f[i]) * 0.001f;
                    grade = std::clamp(cfg.grade_flat_cost + depth_km * 1.4f + slope_m_per_km * 0.25f,
                                       cfg.grade_flat_cost, cfg.grade_max_cost);
                } else {
                    grade = std::clamp(grade, cfg.grade_flat_cost, cfg.grade_max_cost);
                }
                out_field.c_grade_f[i] = grade;
                const float g_norm = (grade - cfg.grade_flat_cost) / std::max(0.1f, cfg.grade_max_cost - cfg.grade_flat_cost);
                out_field.ch1_c_grade[i] = static_cast<uint8_t>(std::clamp(std::llround(g_norm * 255.0f), 0LL, 255LL));

                // --- Ch3: Resource Suitability ---
                float bio = 0.0f;
                if (!is_oc) {
                    if (cfg.is_gas_giant != 0U) {
                        bio = is_hab ? 0.55f : (is_pol ? 0.15f : 0.35f);
                    } else {
                        bio = is_hab ? 0.62f : (is_rim ? 0.58f : (is_har ? 0.14f : (is_pol ? 0.10f : 0.30f)));
                        if (is_rim) bio += 0.14f;
                        bio += 0.22f * out_field.hydro_prox_f[i];
                        bio += 0.10f * std::max(0.0f, 1.0f - g_norm * 1.8f);
                    }
                    if (has_rad) {
                        bio = std::max(0.02f, bio - cfg.radiation_bio_penalty);
                    }
                } else {
                    const float shallow = (out_field.elev_f[i] > -250.0f) ? 0.45f : 0.15f;
                    bio = has_rad ? std::max(0.02f, shallow - cfg.radiation_bio_penalty * 0.7f) : shallow;
                }
                bio = std::clamp(bio, 0.0f, 1.0f);

                float min_s = 0.0f;
                if (cfg.is_gas_giant != 0U) {
                    min_s = is_minr ? 0.80f : (is_hab ? 0.50f : 0.30f);
                } else {
                    min_s = is_minr ? 0.55f : 0.15f;
                    min_s += std::clamp(slope_m_per_km / 28.0f, 0.0f, 0.32f);
                    min_s += std::clamp(elev_rel / 6000.0f, 0.0f, 0.20f);
                    if (d_minf[i] <= 4.0f) {
                        min_s += 0.28f * (1.0f - d_minf[i] / 4.0f);
                    }
                    if (has_rad) {
                        min_s += cfg.radiation_min_bonus;
                    }
                }
                min_s = std::clamp(min_s, 0.0f, 1.0f);

                out_field.bio_suit_f[i] = bio;
                out_field.min_suit_f[i] = min_s;
                const uint8_t bio_4 = static_cast<uint8_t>(std::clamp(std::llround(bio * 15.0f), 0LL, 15LL));
                const uint8_t min_4 = static_cast<uint8_t>(std::clamp(std::llround(min_s * 15.0f), 0LL, 15LL));
                out_field.ch3_resource[i] = static_cast<uint8_t>((bio_4 << 4U) | (min_4 & 0x0FU));
            }
        }
    }

    // 5. Sub 差分 + Zlib/Deflate (Dynamic Huffman) 無劣化圧縮
    jsys_encode_env_field_01_fb(
        FW, FH,
        out_field.ch0_r_hard,
        out_field.ch1_c_grade,
        out_field.ch2_hydro_guide,
        out_field.ch3_resource,
        out_field.compressed_payload
    );
    if (out_field.compressed_payload.empty()) {
        return FAIL_URBAN_FIELD_ERROR;
    }

    return PASS_URBAN_SUCCESS;
}

#endif // J_SYSTEM_FB_01_FB_ENV_POTENTIAL_FIELD_HPP
