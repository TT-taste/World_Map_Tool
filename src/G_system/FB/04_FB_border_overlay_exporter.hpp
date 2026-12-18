// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef G_SYSTEM_FB_04_FB_BORDER_OVERLAY_EXPORTER_HPP
#define G_SYSTEM_FB_04_FB_BORDER_OVERLAY_EXPORTER_HPP

// ============================================================================
// G_system 3Dオーバーレイ境界テクスチャ出力機能ブロック: 04_FB_border_overlay_exporter
// 仕様書: src/G_system/01_FB_docs/04_FB_border_overlay_exporter.md
// 責務:
//   - B_system (04_FB_terran_albedo_compositor) / C_system (03_FB_material_texture)
//     と 100% 同一のアフィン UV 写像および解像度計算で透過オーバーレイ生成
//   - 全セクタ境界辺を無向エッジとして 1 回のみ抽出・連続統合し、二重描画を完全ゼロ化
//   - 3D シェーダー向け 4 チャンネルパック:
//       R: ステート間国境マスク (通常州境 0.5 / 天然境界吸着国境 1.0)
//       G: 天然障害境界マスク (大河/深谷/断崖/尾根)
//       B: 海岸線・領海・海区境界マスク
//       A: 全有効境界線の統合アンチエイリアスアルファ
//   - 純粋 C++23 ロスレス RGBA WebP (RIFF / VP8L + LZ77 水平ラン長符号化) 書き出し
// ============================================================================

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <queue>
#include <utility>
#include <vector>

#include "../../ST/04_PUB_output_geometry.hpp"
#include "../../ST/06_PUB_natural_borders.hpp"
#include "../../ST/07_PUB_state_partition.hpp"
#include "02_FB_state_binary_exporter.hpp"

// ----------------------------------------------------------------------------
// 1. 解像度・アフィン UV 写像ヘルパー (B_system / C_system 完全一致)
// ----------------------------------------------------------------------------
inline bool gsys_resolve_overlay_dims_04_fb(
    const StatePartitionConfigST& cfg,
    uint16_t& out_w,
    uint16_t& out_h
) noexcept {
    out_w = 0U;
    out_h = 0U;
    if (cfg.map_width == 0U || cfg.map_height == 0U) {
        return false;
    }
    constexpr uint32_t kMaxVp8lDim = 16383U;
    if (cfg.border_overlay_width > 0U && cfg.border_overlay_height > 0U) {
        if (cfg.border_overlay_width > kMaxVp8lDim || cfg.border_overlay_height > kMaxVp8lDim) {
            return false;
        }
        out_w = cfg.border_overlay_width;
        out_h = cfg.border_overlay_height;
        return true;
    }

    const uint16_t scale = (cfg.tex_subpixel_scale > 0U) ? cfg.tex_subpixel_scale : 12U;
    const double span_x_m =
        (static_cast<double>(cfg.map_width) + (1.0 / 6.0)) * static_cast<double>(HEX_GRID_STEP_X_M);
    const double span_y_m =
        (static_cast<double>(cfg.map_height) + 1.0) * static_cast<double>(HEX_GRID_STEP_Y_M);
    const double aspect = span_x_m / std::max(1.0, span_y_m);

    double raw_h = std::max(16.0, std::round(static_cast<double>(cfg.map_height) * static_cast<double>(scale) * 0.5));
    double raw_w = std::max(16.0, std::round(raw_h * aspect));
    const double max_allowed = static_cast<double>(kMaxVp8lDim);
    if (raw_w > max_allowed || raw_h > max_allowed) {
        const double shrink = max_allowed / std::max(raw_w, raw_h);
        raw_w *= shrink;
        raw_h *= shrink;
    }

    uint32_t iw = static_cast<uint32_t>(std::lround(raw_w / 2.0)) * 2U;
    uint32_t ih = static_cast<uint32_t>(std::lround(raw_h / 2.0)) * 2U;
    iw = std::clamp<uint32_t>(iw, 16U, kMaxVp8lDim);
    ih = std::clamp<uint32_t>(ih, 16U, kMaxVp8lDim);
    out_w = static_cast<uint16_t>(iw);
    out_h = static_cast<uint16_t>(ih);
    return true;
}

inline void gsys_step_to_px_04_fb(
    double x_step,
    double y_step,
    double span_x_step,
    double span_y_step,
    double tex_w_f,
    double tex_h_f,
    double& out_px,
    double& out_py
) noexcept {
    const double u = (x_step + (1.0 / 3.0)) / span_x_step;
    const double v = (y_step + 1.0) / span_y_step;
    out_px = u * tex_w_f - 0.5;
    out_py = (1.0 - v) * tex_h_f - 0.5;
}

// ----------------------------------------------------------------------------
// 2. 無向エッジ抽出・連続線分化・アンチエイリアスラスタライズ
// ----------------------------------------------------------------------------
struct GsysOverlaySeg04FbST {
    double  x0;
    double  y0;
    double  x1;
    double  y1;
    double  hw_px;
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

struct GsysOverlayEdgeStyle04FbST {
    double  hw_px;
    uint8_t r;
    uint8_t g;
    uint8_t b;
    bool    active;

    bool matches(const GsysOverlayEdgeStyle04FbST& o) const noexcept {
        return active == o.active && r == o.r && g == o.g && b == o.b &&
               std::abs(hw_px - o.hw_px) < 1.0e-6;
    }
};

inline GsysOverlayEdgeStyle04FbST gsys_classify_overlay_edge_04_fb(
    const StatePartitionConfigST& cfg,
    uint8_t bt,
    uint16_t st_a,
    uint16_t st_b,
    const std::vector<StateRecordST>& records,
    double res_scale
) noexcept {
    GsysOverlayEdgeStyle04FbST st{};
    const bool is_st = (st_a != st_b);
    const bool oc_a = (records[st_a].domain_flags & STATE_DOMAIN_OCEAN) != 0U;
    const bool oc_b = (records[st_b].domain_flags & STATE_DOMAIN_OCEAN) != 0U;
    const bool cs_a = (records[st_a].domain_flags & STATE_DOMAIN_COASTAL_SEA) != 0U;
    const bool cs_b = (records[st_b].domain_flags & STATE_DOMAIN_COASTAL_SEA) != 0U;

    const bool is_strong_bt =
        (bt == static_cast<uint8_t>(BorderEdgeType::LAND_SEA) ||
         bt == static_cast<uint8_t>(BorderEdgeType::MAJOR_RIVER) ||
         bt == static_cast<uint8_t>(BorderEdgeType::DEEP_VALLEY) ||
         bt == static_cast<uint8_t>(BorderEdgeType::ESCARPMENT) ||
         bt == static_cast<uint8_t>(BorderEdgeType::RIDGE) ||
         bt == static_cast<uint8_t>(BorderEdgeType::BOTTLENECK));

    if (is_st) {
        st.r = is_strong_bt ? cfg.overlay_r_strong_u8 : cfg.overlay_r_normal_u8;
    }
    if (bt == static_cast<uint8_t>(BorderEdgeType::MAJOR_RIVER) ||
        bt == static_cast<uint8_t>(BorderEdgeType::DEEP_VALLEY)) {
        st.g = cfg.overlay_g_water_chasm_u8;
    } else if (bt == static_cast<uint8_t>(BorderEdgeType::ESCARPMENT) ||
               bt == static_cast<uint8_t>(BorderEdgeType::RIDGE)) {
        st.g = cfg.overlay_g_cliff_ridge_u8;
    }

    if (bt == static_cast<uint8_t>(BorderEdgeType::LAND_SEA)) {
        st.b = cfg.overlay_b_coast_u8;
    } else if (is_st && oc_a && oc_b) {
        if (cs_a != cs_b) {
            st.b = cfg.overlay_b_territorial_u8;
        } else if (cs_a || cs_b) {
            st.b = cfg.overlay_b_sea_zone_u8;
        }
    }

    if (st.r == 0U && st.g == 0U && st.b == 0U) {
        st.active = false;
        return st;
    }

    double base_hw = static_cast<double>(cfg.overlay_hw_internal_nat_px);
    if (bt == static_cast<uint8_t>(BorderEdgeType::LAND_SEA)) {
        base_hw = static_cast<double>(cfg.overlay_hw_coast_px);
    } else if (is_st) {
        if (oc_a && oc_b) {
            base_hw = static_cast<double>(cfg.overlay_hw_sea_state_px);
        } else if (is_strong_bt) {
            base_hw = static_cast<double>(cfg.overlay_hw_strong_state_px);
        } else {
            base_hw = static_cast<double>(cfg.overlay_hw_plain_state_px);
        }
    }
    st.hw_px  = std::max(0.50, base_hw * res_scale);
    st.active = true;
    return st;
}

inline void gsys_collect_unique_overlay_segments_04_fb(
    const StatePartitionConfigST& cfg,
    uint16_t tex_w,
    uint16_t tex_h,
    const std::vector<uint8_t>& packed_edges,
    const std::vector<uint16_t>& sector_states,
    const std::vector<StateRecordST>& records,
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<int32_t>& opp_tbl,
    std::vector<GsysOverlaySeg04FbST>& out_segs
) {
    out_segs.clear();
    const int32_t W = static_cast<int32_t>(cfg.map_width);
    const int32_t H = static_cast<int32_t>(cfg.map_height);
    const size_t  n = static_cast<size_t>(W) * static_cast<size_t>(H);
    out_segs.reserve(n / 2U);

    const double span_x_step = static_cast<double>(W) + (1.0 / 6.0);
    const double span_y_step = static_cast<double>(H) + 1.0;
    const double tex_w_f     = static_cast<double>(tex_w);
    const double tex_h_f     = static_cast<double>(tex_h);
    const double res_scale   = static_cast<double>(tex_h) / 2160.0;

    static constexpr std::array<double, 6> kVertDx = {{ +1.0 / 6.0, +1.0 / 3.0, +1.0 / 6.0, -1.0 / 6.0, -1.0 / 3.0, -1.0 / 6.0 }};
    static constexpr std::array<double, 6> kVertDy = {{ +1.0,        0.0,       -1.0,       -1.0,        0.0,       +1.0       }};
    static constexpr std::array<double, 6> kMidDx  = {{  0.0,       +0.25,      +0.25,       0.0,       -0.25,      -0.25      }};
    static constexpr std::array<double, 6> kMidDy  = {{ +1.0,       +0.5,       -0.5,       -1.0,       -0.5,       +0.5       }};

    auto emit_step_seg = [&](double sx0, double sy0, double sx1, double sy1, const GsysOverlayEdgeStyle04FbST& st) {
        double px0 = 0.0, py0 = 0.0, px1 = 0.0, py1 = 0.0;
        gsys_step_to_px_04_fb(sx0, sy0, span_x_step, span_y_step, tex_w_f, tex_h_f, px0, py0);
        gsys_step_to_px_04_fb(sx1, sy1, span_x_step, span_y_step, tex_w_f, tex_h_f, px1, py1);
        out_segs.push_back(GsysOverlaySeg04FbST{px0, py0, px1, py1, st.hw_px, st.r, st.g, st.b});
    };

    for (int32_t r = 0; r < H; ++r) {
        const double cy_u = static_cast<double>(H - 1 - r);
        const double cx_u = static_cast<double>(0) + (((r & 1) != 0) ? 0.5 : 0.0);
        (void)cx_u;
        for (int32_t c = 0; c < W; ++c) {
            const size_t u = static_cast<size_t>(r) * static_cast<size_t>(W) + static_cast<size_t>(c);
            const size_t base_u = u * 6U;
            const double ux = static_cast<double>(c) + (((r & 1) != 0) ? 0.5 : 0.0);

            // A. 外周辺 (通常近傍は u < v の片側のみ、EW/極点シームのみ両端それぞれの外周へ 1 回描画)
            for (int32_t d = 0; d < 6; ++d) {
                const size_t v_idx = static_cast<size_t>(nbr_tbl[base_u + static_cast<size_t>(d)]);
                const int32_t vr = static_cast<int32_t>(v_idx / static_cast<size_t>(W));
                const int32_t vc = static_cast<int32_t>(v_idx % static_cast<size_t>(W));
                const double vx = static_cast<double>(vc) + (((vr & 1) != 0) ? 0.5 : 0.0);
                const double vy = static_cast<double>(H - 1 - vr);
                const bool is_interior_edge = (std::abs(ux - vx) < 1.5 && std::abs(cy_u - vy) <= 2.5);
                if (is_interior_edge && u >= v_idx) {
                    continue;
                }

                const int32_t od = opp_tbl[base_u + static_cast<size_t>(d)];
                const uint8_t ot = static_cast<uint8_t>(unpack_outer_edge_type_st06(packed_edges[base_u + static_cast<size_t>(d)]));

                // Half 0: V[(d+5)%6] -> M[d]
                const uint16_t su0 = sector_states[base_u + static_cast<size_t>((d + 5) % 6)];
                const uint16_t sv0 = sector_states[v_idx * 6U + static_cast<size_t>(od)];
                const GsysOverlayEdgeStyle04FbST st0 =
                    gsys_classify_overlay_edge_04_fb(cfg, ot, su0, sv0, records, res_scale);

                // Half 1: M[d] -> V[d]
                const uint16_t su1 = sector_states[base_u + static_cast<size_t>(d)];
                const uint16_t sv1 = sector_states[v_idx * 6U + static_cast<size_t>((od + 5) % 6)];
                const GsysOverlayEdgeStyle04FbST st1 =
                    gsys_classify_overlay_edge_04_fb(cfg, ot, su1, sv1, records, res_scale);

                if (!st0.active && !st1.active) continue;

                const size_t d_ccw = static_cast<size_t>((d + 5) % 6);
                const size_t d_cur = static_cast<size_t>(d);
                if (st0.active && st1.active && st0.matches(st1)) {
                    emit_step_seg(ux + kVertDx[d_ccw], cy_u + kVertDy[d_ccw],
                                  ux + kVertDx[d_cur], cy_u + kVertDy[d_cur], st0);
                } else {
                    if (st0.active) {
                        emit_step_seg(ux + kVertDx[d_ccw], cy_u + kVertDy[d_ccw],
                                      ux + kMidDx[d_cur],  cy_u + kMidDy[d_cur], st0);
                    }
                    if (st1.active) {
                        emit_step_seg(ux + kMidDx[d_cur],  cy_u + kMidDy[d_cur],
                                      ux + kVertDx[d_cur], cy_u + kVertDy[d_cur], st1);
                    }
                }
            }

            // B. 内部スポーク (C_u -> M[d]): 同一セル内の大河・深谷・半割り境界
            struct SpokeDrawRec {
                int32_t d;
                GsysOverlayEdgeStyle04FbST st;
            };
            std::array<SpokeDrawRec, 6> sp_list{};
            int sp_cnt = 0;
            for (int32_t d = 0; d < 6; ++d) {
                const uint8_t sp_bt = static_cast<uint8_t>(unpack_spoke_edge_type_st06(packed_edges[base_u + static_cast<size_t>(d)]));
                const uint16_t sc0 = sector_states[base_u + static_cast<size_t>((d + 5) % 6)];
                const uint16_t sc1 = sector_states[base_u + static_cast<size_t>(d)];
                const GsysOverlayEdgeStyle04FbST st =
                    gsys_classify_overlay_edge_04_fb(cfg, sp_bt, sc0, sc1, records, res_scale);
                if (st.active) {
                    sp_list[sp_cnt++] = SpokeDrawRec{d, st};
                }
            }

            if (sp_cnt == 2 && sp_list[0].st.matches(sp_list[1].st)) {
                const double m0x = ux + kMidDx[static_cast<size_t>(sp_list[0].d)];
                const double m0y = cy_u + kMidDy[static_cast<size_t>(sp_list[0].d)];
                const double m1x = ux + kMidDx[static_cast<size_t>(sp_list[1].d)];
                const double m1y = cy_u + kMidDy[static_cast<size_t>(sp_list[1].d)];
                double prev_x = m0x;
                double prev_y = m0y;
                for (int seg = 1; seg <= 4; ++seg) {
                    const double t  = static_cast<double>(seg) * 0.25;
                    const double ot = 1.0 - t;
                    const double qx = ot * ot * m0x + 2.0 * ot * t * ux + t * t * m1x;
                    const double qy = ot * ot * m0y + 2.0 * ot * t * cy_u + t * t * m1y;
                    emit_step_seg(prev_x, prev_y, qx, qy, sp_list[0].st);
                    prev_x = qx;
                    prev_y = qy;
                }
            } else {
                for (int i = 0; i < sp_cnt; ++i) {
                    const size_t sd = static_cast<size_t>(sp_list[i].d);
                    emit_step_seg(ux, cy_u, ux + kMidDx[sd], cy_u + kMidDy[sd], sp_list[i].st);
                }
            }
        }
    }
}

inline void gsys_rasterize_overlay_rgba_04_fb(
    const StatePartitionConfigST& cfg,
    uint16_t tex_w,
    uint16_t tex_h,
    const std::vector<GsysOverlaySeg04FbST>& segs,
    std::vector<uint8_t>& out_rgba
) {
    const size_t total_px = static_cast<size_t>(tex_w) * static_cast<size_t>(tex_h);
    out_rgba.assign(total_px * 4U, 0U);

    const double res_scale = static_cast<double>(tex_h) / 2160.0;
    const double aa_px     = std::max(0.50, static_cast<double>(cfg.overlay_aa_px) * res_scale);
    const int32_t iw       = static_cast<int32_t>(tex_w);
    const int32_t ih       = static_cast<int32_t>(tex_h);

    for (const GsysOverlaySeg04FbST& s : segs) {
        const double outer_r = s.hw_px + aa_px;
        const double inner_r = std::max(0.0, s.hw_px - aa_px);
        const double outer_r2 = outer_r * outer_r;
        const double pad = outer_r + 1.0;

        const int32_t x_min = std::clamp<int32_t>(static_cast<int32_t>(std::floor(std::min(s.x0, s.x1) - pad)), 0, iw - 1);
        const int32_t x_max = std::clamp<int32_t>(static_cast<int32_t>(std::ceil (std::max(s.x0, s.x1) + pad)), 0, iw - 1);
        const int32_t y_min = std::clamp<int32_t>(static_cast<int32_t>(std::floor(std::min(s.y0, s.y1) - pad)), 0, ih - 1);
        const int32_t y_max = std::clamp<int32_t>(static_cast<int32_t>(std::ceil (std::max(s.y0, s.y1) + pad)), 0, ih - 1);

        const double vx = s.x1 - s.x0;
        const double vy = s.y1 - s.y0;
        const double len2 = vx * vx + vy * vy;
        const double inv_len2 = (len2 > 1.0e-12) ? (1.0 / len2) : 0.0;
        const double inv_span = 1.0 / std::max(1.0e-6, outer_r - inner_r);

        for (int32_t py = y_min; py <= y_max; ++py) {
            const double dy0 = static_cast<double>(py) - s.y0;
            uint8_t* row = out_rgba.data() + static_cast<size_t>(py) * static_cast<size_t>(iw) * 4U;
            for (int32_t px = x_min; px <= x_max; ++px) {
                const double dx0 = static_cast<double>(px) - s.x0;
                double t = (len2 > 1.0e-12) ? ((dx0 * vx + dy0 * vy) * inv_len2) : 0.0;
                t = std::clamp(t, 0.0, 1.0);
                const double ex = dx0 - t * vx;
                const double ey = dy0 - t * vy;
                const double d2 = ex * ex + ey * ey;
                if (d2 >= outer_r2) continue;

                const double dist = std::sqrt(d2);
                double cov = 1.0;
                if (dist > inner_r) {
                    const double u = std::clamp((dist - inner_r) * inv_span, 0.0, 1.0);
                    cov = 1.0 - u * u * (3.0 - 2.0 * u);
                }
                if (cov <= 0.002) continue;

                const uint8_t cr = static_cast<uint8_t>(std::clamp<long>(std::lround(static_cast<double>(s.r) * cov), 0L, 255L));
                const uint8_t cg = static_cast<uint8_t>(std::clamp<long>(std::lround(static_cast<double>(s.g) * cov), 0L, 255L));
                const uint8_t cb = static_cast<uint8_t>(std::clamp<long>(std::lround(static_cast<double>(s.b) * cov), 0L, 255L));
                const uint8_t ca = static_cast<uint8_t>(std::clamp<long>(std::lround(255.0 * cov), 0L, 255L));

                uint8_t* p = row + static_cast<size_t>(px) * 4U;
                if (cr > p[0]) p[0] = cr;
                if (cg > p[1]) p[1] = cg;
                if (cb > p[2]) p[2] = cb;
                if (ca > p[3]) p[3] = ca;
            }
        }
    }
}

// ----------------------------------------------------------------------------
// 3. 純粋 C++23 ロスレス RGBA WebP エンコーダ (RIFF / VP8L + LZ77 ラン長符号化)
// ----------------------------------------------------------------------------
class GsysVp8lBitWriter04Fb {
public:
    std::vector<uint8_t> buf;

    void write_bits(uint32_t val, int nbits) {
        if (nbits <= 0) return;
        bitbuf_ |= (static_cast<uint64_t>(val) << bitcnt_);
        bitcnt_ += nbits;
        while (bitcnt_ >= 8) {
            buf.push_back(static_cast<uint8_t>(bitbuf_ & 0xFFULL));
            bitbuf_ >>= 8;
            bitcnt_ -= 8;
        }
    }

    void flush_byte() {
        if (bitcnt_ > 0) {
            buf.push_back(static_cast<uint8_t>(bitbuf_ & 0xFFULL));
            bitbuf_ = 0ULL;
            bitcnt_ = 0;
        }
    }

private:
    uint64_t bitbuf_ = 0ULL;
    int      bitcnt_ = 0;
};

inline uint32_t gsys_reverse_bits_04_fb(uint32_t code, int len) noexcept {
    uint32_t rev = 0U;
    for (int i = 0; i < len; ++i) {
        rev = (rev << 1U) | ((code >> i) & 1U);
    }
    return rev;
}

inline void gsys_build_huff_lens_04_fb(
    const uint32_t* freqs,
    size_t alpha_sz,
    int max_bits,
    std::vector<uint8_t>& out_lens
) {
    out_lens.assign(alpha_sz, 0U);
    std::vector<size_t> active;
    active.reserve(alpha_sz);
    for (size_t s = 0U; s < alpha_sz; ++s) {
        if (freqs[s] > 0U) active.push_back(s);
    }
    if (active.empty()) {
        out_lens[0] = 1U;
        return;
    }
    if (active.size() == 1U) {
        out_lens[active[0]] = 1U;
        return;
    }

    struct HNode {
        uint64_t freq;
        int32_t  left;
        int32_t  right;
        int32_t  sym;
    };

    for (int shift = 0; shift < 32; ++shift) {
        std::vector<HNode> nodes;
        nodes.reserve(active.size() * 2U);
        using QItem = std::pair<uint64_t, int32_t>;
        auto cmp = [](const QItem& a, const QItem& b) noexcept {
            return (a.first != b.first) ? (a.first > b.first) : (a.second > b.second);
        };
        std::priority_queue<QItem, std::vector<QItem>, decltype(cmp)> pq(cmp);
        for (size_t s : active) {
            const uint64_t sc = std::max<uint64_t>(1ULL, static_cast<uint64_t>(freqs[s] >> shift));
            const int32_t nid = static_cast<int32_t>(nodes.size());
            nodes.push_back(HNode{sc, -1, -1, static_cast<int32_t>(s)});
            pq.push({sc, nid});
        }
        while (pq.size() > 1U) {
            const QItem a = pq.top(); pq.pop();
            const QItem b = pq.top(); pq.pop();
            const int32_t nid = static_cast<int32_t>(nodes.size());
            const uint64_t sum = a.first + b.first;
            nodes.push_back(HNode{sum, a.second, b.second, -1});
            pq.push({sum, nid});
        }

        const int32_t root = pq.top().second;
        int max_d = 0;
        std::vector<uint8_t> trial(alpha_sz, 0U);
        std::vector<std::pair<int32_t, int>> stk;
        stk.reserve(active.size() * 2U);
        stk.push_back({root, 0});
        while (!stk.empty()) {
            const auto [nid, d] = stk.back();
            stk.pop_back();
            const HNode& nd = nodes[static_cast<size_t>(nid)];
            if (nd.sym >= 0) {
                const int dl = (d == 0) ? 1 : d;
                trial[static_cast<size_t>(nd.sym)] = static_cast<uint8_t>(dl);
                if (dl > max_d) max_d = dl;
            } else {
                stk.push_back({nd.left, d + 1});
                stk.push_back({nd.right, d + 1});
            }
        }
        if (max_d <= max_bits) {
            out_lens = std::move(trial);
            return;
        }
    }

    int flat_bits = 1;
    while ((1ULL << flat_bits) < active.size() && flat_bits < max_bits) {
        ++flat_bits;
    }
    for (size_t s : active) {
        out_lens[s] = static_cast<uint8_t>(flat_bits);
    }
}

inline void gsys_build_canon_codes_04_fb(
    const std::vector<uint8_t>& lens,
    int max_bits,
    std::vector<uint32_t>& out_rev
) {
    out_rev.assign(lens.size(), 0U);
    std::array<uint32_t, 16> bl_cnt{};
    for (uint8_t l : lens) {
        if (l > 0U && l <= static_cast<uint8_t>(max_bits)) ++bl_cnt[l];
    }
    std::array<uint32_t, 16> next_code{};
    uint32_t code = 0U;
    for (int b = 1; b <= max_bits; ++b) {
        code = (code + bl_cnt[static_cast<size_t>(b - 1)]) << 1U;
        next_code[static_cast<size_t>(b)] = code;
    }
    for (size_t s = 0U; s < lens.size(); ++s) {
        if (lens[s] > 0U) {
            out_rev[s] = gsys_reverse_bits_04_fb(next_code[lens[s]]++, static_cast<int>(lens[s]));
        }
    }
}

inline void gsys_write_vp8l_prefix_code_04_fb(
    GsysVp8lBitWriter04Fb& bw,
    const uint32_t* freqs,
    size_t alpha_sz,
    std::vector<uint32_t>& out_rev,
    std::vector<uint8_t>& out_lens
) {
    out_lens.assign(alpha_sz, 0U);
    out_rev.assign(alpha_sz, 0U);

    std::vector<size_t> active;
    active.reserve(alpha_sz);
    for (size_t s = 0U; s < alpha_sz; ++s) {
        if (freqs[s] > 0U) active.push_back(s);
    }
    if (active.empty()) active.push_back(0U);

    if (active.size() == 1U && active[0] < 256U) {
        const uint32_t s0 = static_cast<uint32_t>(active[0]);
        bw.write_bits(1U, 1); // simple_code = 1
        bw.write_bits(0U, 1); // num_symbols - 1 = 0
        if (s0 <= 1U) {
            bw.write_bits(0U, 1);
            bw.write_bits(s0, 1);
        } else {
            bw.write_bits(1U, 1);
            bw.write_bits(s0, 8);
        }
        return;
    }

    if (active.size() == 2U && active[0] < 256U && active[1] < 256U) {
        const uint32_t s0 = static_cast<uint32_t>(active[0]);
        const uint32_t s1 = static_cast<uint32_t>(active[1]);
        bw.write_bits(1U, 1);
        bw.write_bits(1U, 1);
        if (s0 <= 1U) {
            bw.write_bits(0U, 1);
            bw.write_bits(s0, 1);
        } else {
            bw.write_bits(1U, 1);
            bw.write_bits(s0, 8);
        }
        bw.write_bits(s1, 8);
        out_lens[s0] = 1U; out_rev[s0] = 0U;
        out_lens[s1] = 1U; out_rev[s1] = 1U;
        return;
    }

    static constexpr int MAX_SYM_BITS = 15;
    static constexpr int MAX_CL_BITS  = 7;
    static constexpr std::array<uint8_t, 19> CL_ORDER = {{
        17, 18, 0, 1, 2, 3, 4, 5, 16, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15
    }};

    gsys_build_huff_lens_04_fb(freqs, alpha_sz, MAX_SYM_BITS, out_lens);
    gsys_build_canon_codes_04_fb(out_lens, MAX_SYM_BITS, out_rev);

    struct ClTok {
        uint8_t sym;
        uint8_t extra_bits;
        uint8_t extra_val;
    };
    std::vector<ClTok> toks;
    toks.reserve(alpha_sz);
    for (size_t i = 0U; i < alpha_sz;) {
        if (out_lens[i] == 0U) {
            size_t run = 1U;
            while (i + run < alpha_sz && out_lens[i + run] == 0U && run < 138U) ++run;
            if (run >= 11U) {
                toks.push_back(ClTok{18U, 7U, static_cast<uint8_t>(run - 11U)});
                i += run;
                continue;
            }
            if (run >= 3U) {
                toks.push_back(ClTok{17U, 3U, static_cast<uint8_t>(run - 3U)});
                i += run;
                continue;
            }
        }
        toks.push_back(ClTok{out_lens[i], 0U, 0U});
        ++i;
    }

    std::array<uint32_t, 19> cl_freqs{};
    size_t cl_distinct = 0U;
    size_t first_cl_tok = 0U;
    for (const ClTok& t : toks) {
        if (cl_freqs[t.sym] == 0U) {
            ++cl_distinct;
            first_cl_tok = t.sym;
        }
        ++cl_freqs[t.sym];
    }

    std::vector<uint8_t> cl_lens;
    std::vector<uint32_t> cl_rev;
    if (cl_distinct == 1U) {
        const size_t partner = (first_cl_tok == 0U) ? 8U : 0U;
        cl_lens.assign(19U, 0U);
        cl_lens[first_cl_tok] = 1U;
        cl_lens[partner]      = 1U;
    } else {
        gsys_build_huff_lens_04_fb(cl_freqs.data(), 19U, MAX_CL_BITS, cl_lens);
    }
    gsys_build_canon_codes_04_fb(cl_lens, MAX_CL_BITS, cl_rev);

    size_t num_cl = 4U;
    for (size_t k = 19U; k > 4U; --k) {
        if (cl_lens[CL_ORDER[k - 1U]] != 0U) {
            num_cl = k;
            break;
        }
    }

    bw.write_bits(0U, 1); // simple_code = 0
    bw.write_bits(static_cast<uint32_t>(num_cl - 4U), 4);
    for (size_t k = 0U; k < num_cl; ++k) {
        bw.write_bits(static_cast<uint32_t>(cl_lens[CL_ORDER[k]]), 3);
    }
    bw.write_bits(0U, 1); // max_symbol_flag = 0

    for (const ClTok& t : toks) {
        bw.write_bits(cl_rev[t.sym], static_cast<int>(cl_lens[t.sym]));
        if (t.extra_bits > 0U) {
            bw.write_bits(t.extra_val, static_cast<int>(t.extra_bits));
        }
    }
}

inline void gsys_vp8l_encode_length_04_fb(
    uint32_t length,
    uint8_t& out_code,
    uint8_t& out_extra_bits,
    uint32_t& out_extra_val
) noexcept {
    if (length <= 4U) {
        out_code = static_cast<uint8_t>(length - 1U);
        out_extra_bits = 0U;
        out_extra_val  = 0U;
        return;
    }
    const uint32_t lm1 = length - 1U;
    uint32_t highest = 0U;
    uint32_t t = lm1;
    while (t >>= 1U) ++highest;
    const uint32_t second = (lm1 >> (highest - 1U)) & 1U;
    const uint32_t extra_bits = highest - 1U;
    const uint32_t code = 2U * highest + second;
    const uint32_t offset = (2U + second) << extra_bits;
    out_code       = static_cast<uint8_t>(code);
    out_extra_bits = static_cast<uint8_t>(extra_bits);
    out_extra_val  = lm1 - offset;
}

inline bool gsys_encode_rgba_webp_lossless_04_fb(
    uint16_t width,
    uint16_t height,
    const std::vector<uint8_t>& rgba,
    std::vector<uint8_t>& out_webp_bytes
) {
    out_webp_bytes.clear();
    if (width == 0U || height == 0U || width > 16383U || height > 16383U) {
        return false;
    }
    const size_t total_px = static_cast<size_t>(width) * static_cast<size_t>(height);
    if (rgba.size() < total_px * 4U) {
        return false;
    }

    // 1. トークン化 (生ピクセルリテラル or 水平1pxラン長バックリファレンス dist_code=2 -> dist_sym=1)
    //    tok < 0x80000000U -> ピクセル配列インデックス i (リテラル RGBA)
    //    tok >= 0x80000000U -> ラン長 (tok & 0xFFFFU) [2..4096]
    std::vector<uint32_t> tokens;
    tokens.reserve(total_px / 8U + 1024U);

    std::array<uint32_t, 280> hist_g{};
    std::array<uint32_t, 256> hist_r{};
    std::array<uint32_t, 256> hist_b{};
    std::array<uint32_t, 256> hist_a{};
    std::array<uint32_t, 40>  hist_d{};

    auto same_px = [&](size_t ia, size_t ib) noexcept -> bool {
        const size_t a = ia * 4U;
        const size_t b = ib * 4U;
        return rgba[a] == rgba[b] && rgba[a + 1U] == rgba[b + 1U] &&
               rgba[a + 2U] == rgba[b + 2U] && rgba[a + 3U] == rgba[b + 3U];
    };

    for (size_t i = 0U; i < total_px;) {
        if (i >= 1U && same_px(i, i - 1U)) {
            const size_t max_run = std::min<size_t>(4096U, total_px - i);
            size_t run = 1U;
            while (run < max_run && same_px(i + run, i)) {
                ++run;
            }
            if (run >= 2U) {
                uint8_t lcode = 0U, lextra_b = 0U;
                uint32_t lextra_v = 0U;
                gsys_vp8l_encode_length_04_fb(static_cast<uint32_t>(run), lcode, lextra_b, lextra_v);
                ++hist_g[256U + static_cast<size_t>(lcode)];
                ++hist_d[1U]; // dist_code=2 (left 1px) -> symbol 1
                tokens.push_back(0x80000000U | static_cast<uint32_t>(run));
                i += run;
                continue;
            }
        }
        const size_t b = i * 4U;
        ++hist_r[rgba[b + 0U]];
        ++hist_g[rgba[b + 1U]];
        ++hist_b[rgba[b + 2U]];
        ++hist_a[rgba[b + 3U]];
        tokens.push_back(static_cast<uint32_t>(i));
        ++i;
    }
    if (hist_d[1U] == 0U) {
        hist_d[1U] = 1U;
    }

    // 2. VP8L ビットストリームヘッダ ＆ 5種カノニカル Prefix コード書き出し
    GsysVp8lBitWriter04Fb bw;
    bw.buf.reserve(tokens.size() * 2U + 4096U);
    bw.write_bits(0x2FU, 8);
    bw.write_bits(static_cast<uint32_t>(width - 1U), 14);
    bw.write_bits(static_cast<uint32_t>(height - 1U), 14);
    bw.write_bits(1U, 1); // alpha_is_used = 1
    bw.write_bits(0U, 3); // version = 0

    bw.write_bits(0U, 1); // transform_present = 0 (生 RGBA のまま符号化)
    bw.write_bits(0U, 1); // color_cache_present = 0
    bw.write_bits(0U, 1); // meta_huffman = 0

    std::vector<uint32_t> code_g, code_r, code_b, code_a, code_d;
    std::vector<uint8_t>  len_g,  len_r,  len_b,  len_a,  len_d;
    gsys_write_vp8l_prefix_code_04_fb(bw, hist_g.data(), 280U, code_g, len_g);
    gsys_write_vp8l_prefix_code_04_fb(bw, hist_r.data(), 256U, code_r, len_r);
    gsys_write_vp8l_prefix_code_04_fb(bw, hist_b.data(), 256U, code_b, len_b);
    gsys_write_vp8l_prefix_code_04_fb(bw, hist_a.data(), 256U, code_a, len_a);
    gsys_write_vp8l_prefix_code_04_fb(bw, hist_d.data(), 40U,  code_d, len_d);

    for (const uint32_t tok : tokens) {
        if ((tok & 0x80000000U) != 0U) {
            const uint32_t run = tok & 0xFFFFU;
            uint8_t lcode = 0U, lextra_b = 0U;
            uint32_t lextra_v = 0U;
            gsys_vp8l_encode_length_04_fb(run, lcode, lextra_b, lextra_v);
            const size_t gsym = 256U + static_cast<size_t>(lcode);
            if (len_g[gsym] > 0U) bw.write_bits(code_g[gsym], static_cast<int>(len_g[gsym]));
            if (lextra_b > 0U)    bw.write_bits(lextra_v, static_cast<int>(lextra_b));
            if (len_d[1U] > 0U)   bw.write_bits(code_d[1U], static_cast<int>(len_d[1U]));
        } else {
            const size_t b = static_cast<size_t>(tok) * 4U;
            const uint8_t rr = rgba[b + 0U];
            const uint8_t gg = rgba[b + 1U];
            const uint8_t bb = rgba[b + 2U];
            const uint8_t aa = rgba[b + 3U];
            if (len_g[gg] > 0U) bw.write_bits(code_g[gg], static_cast<int>(len_g[gg]));
            if (len_r[rr] > 0U) bw.write_bits(code_r[rr], static_cast<int>(len_r[rr]));
            if (len_b[bb] > 0U) bw.write_bits(code_b[bb], static_cast<int>(len_b[bb]));
            if (len_a[aa] > 0U) bw.write_bits(code_a[aa], static_cast<int>(len_a[aa]));
        }
    }
    bw.flush_byte();

    // 3. RIFF / WEBP コンテナ生成
    const std::vector<uint8_t>& vp8l_data = bw.buf;
    const uint32_t vp8l_size = static_cast<uint32_t>(vp8l_data.size());
    const uint32_t pad_byte  = vp8l_size & 1U;
    const uint32_t riff_size = 4U + 8U + vp8l_size + pad_byte;

    auto append_u32_le = [&](uint32_t v) {
        out_webp_bytes.push_back(static_cast<uint8_t>(v & 0xFFU));
        out_webp_bytes.push_back(static_cast<uint8_t>((v >> 8U) & 0xFFU));
        out_webp_bytes.push_back(static_cast<uint8_t>((v >> 16U) & 0xFFU));
        out_webp_bytes.push_back(static_cast<uint8_t>((v >> 24U) & 0xFFU));
    };

    out_webp_bytes.reserve(static_cast<size_t>(riff_size) + 8U);
    out_webp_bytes.insert(out_webp_bytes.end(), {'R', 'I', 'F', 'F'});
    append_u32_le(riff_size);
    out_webp_bytes.insert(out_webp_bytes.end(), {'W', 'E', 'B', 'P'});
    out_webp_bytes.insert(out_webp_bytes.end(), {'V', 'P', '8', 'L'});
    append_u32_le(vp8l_size);
    out_webp_bytes.insert(out_webp_bytes.end(), vp8l_data.begin(), vp8l_data.end());
    if (pad_byte != 0U) {
        out_webp_bytes.push_back(0x00U);
    }
    return true;
}

// ----------------------------------------------------------------------------
// 4. 機能ブロック統括エントリーポイント
// ----------------------------------------------------------------------------
inline StatePipelineDiagCode execute_border_overlay_exporter_g04_fb(
    const StatePartitionConfigST& cfg,
    const char* border_overlay_webp_path,
    const std::vector<uint8_t>& packed_edges,
    const std::vector<uint16_t>& sector_states,
    const std::vector<StateRecordST>& records,
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<int32_t>& opp_tbl,
    StatePartitionMetricsST& metrics
) {
    if (!gsys_is_valid_path_02_fb(border_overlay_webp_path)) {
        metrics.diag_code = static_cast<uint8_t>(FAIL_STATE_NULL_PTR);
        return FAIL_STATE_NULL_PTR;
    }

    uint16_t tex_w = 0U, tex_h = 0U;
    if (!gsys_resolve_overlay_dims_04_fb(cfg, tex_w, tex_h) || records.empty()) {
        metrics.diag_code = static_cast<uint8_t>(FAIL_STATE_OVERLAY_EXPORT_ERROR);
        return FAIL_STATE_OVERLAY_EXPORT_ERROR;
    }

    std::vector<GsysOverlaySeg04FbST> segs;
    gsys_collect_unique_overlay_segments_04_fb(
        cfg, tex_w, tex_h, packed_edges, sector_states, records, nbr_tbl, opp_tbl, segs
    );
    metrics.overlay_unique_segments = static_cast<uint32_t>(segs.size());

    std::vector<uint8_t> rgba;
    gsys_rasterize_overlay_rgba_04_fb(cfg, tex_w, tex_h, segs, rgba);

    std::vector<uint8_t> webp_bytes;
    if (!gsys_encode_rgba_webp_lossless_04_fb(tex_w, tex_h, rgba, webp_bytes)) {
        metrics.diag_code = static_cast<uint8_t>(FAIL_STATE_OVERLAY_EXPORT_ERROR);
        return FAIL_STATE_OVERLAY_EXPORT_ERROR;
    }

    bool ro_ok = false;
    const StatePipelineDiagCode wr_rc = gsys_stream_write_file_02_fb(
        cfg, border_overlay_webp_path, webp_bytes.data(), webp_bytes.size(), ro_ok
    );
    if (wr_rc != PASS_STATE_SUCCESS) {
        metrics.diag_code = static_cast<uint8_t>(wr_rc);
        return wr_rc;
    }

    metrics.border_overlay_webp_bytes_written = static_cast<uint64_t>(webp_bytes.size());
    metrics.border_overlay_width  = tex_w;
    metrics.border_overlay_height = tex_h;
    if (cfg.flag_enable_readonly_lock != 0U && !ro_ok) {
        metrics.readonly_lock_ok = 0U;
    }
    metrics.diag_code = static_cast<uint8_t>(PASS_STATE_SUCCESS);
    return PASS_STATE_SUCCESS;
}

#endif // G_SYSTEM_FB_04_FB_BORDER_OVERLAY_EXPORTER_HPP
