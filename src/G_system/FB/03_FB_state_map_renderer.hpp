// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef G_SYSTEM_FB_03_FB_STATE_MAP_RENDERER_HPP
#define G_SYSTEM_FB_03_FB_STATE_MAP_RENDERER_HPP

// ============================================================================
// G_system ステートマップ画像出力機能ブロック: 03_FB_state_map_renderer
// 仕様書: src/G_system/01_FB_docs/03_FB_state_map_renderer.md
// 責務:
//   - Welsh-Powell 貪欲グラフ彩色により隣接ステート同士を異なる色へ割り当て
//   - 6凧形セクタ厳密投射により、太線(ステート国境: 海陸/大河/深谷/断崖/尾根/州境)と
//     細線(ステート内部のバイオーム・河川・深谷)を明瞭に描き分けた RGB 画像生成
//   - 外部ライブラリ完全非依存の純粋 C++23 Fixed-Huffman PNG エンコーダによる
//     output/img/planet_state_map.png 書き出しおよび Read-Only ロック付与
// ============================================================================

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

#include "../../ST/06_PUB_natural_borders.hpp"
#include "../../ST/07_PUB_state_partition.hpp"
#include "02_FB_state_binary_exporter.hpp"

// ----------------------------------------------------------------------------
// 1. Welsh-Powell グラフ彩色 (隣接ステート色衝突回避)
// ----------------------------------------------------------------------------
inline void gsys_build_state_colors_03_fb(
    const StatePartitionConfigST& cfg,
    const std::vector<StateRecordST>& records,
    const std::vector<StateEdgeST>& edges,
    std::vector<std::array<uint8_t, 3>>& out_colors
) {
    static constexpr std::array<std::array<uint8_t, 3>, 18> kEarthLandPal = {{
        {{118, 194, 118}}, {{228, 204, 114}}, {{122, 202, 186}}, {{218, 168, 122}},
        {{178, 212, 122}}, {{154, 194, 216}}, {{204, 178, 138}}, {{156, 210, 158}},
        {{236, 222, 152}}, {{134, 198, 158}}, {{214, 184, 132}}, {{176, 192, 146}},
        {{216, 176, 162}}, {{182, 218, 172}}, {{208, 192, 164}}, {{148, 206, 178}},
        {{224, 198, 128}}, {{164, 196, 138}}
    }};
    static constexpr std::array<std::array<uint8_t, 3>, 18> kRockyLandPal = {{
        {{204, 122,  82}}, {{222, 156, 102}}, {{186,  98,  68}}, {{214, 176, 122}},
        {{176, 118,  88}}, {{232, 144,  96}}, {{194, 146, 104}}, {{164, 106,  84}},
        {{224, 168, 112}}, {{208, 134,  94}}, {{188, 128, 108}}, {{236, 186, 132}},
        {{172, 132,  96}}, {{212, 114,  86}}, {{196, 156, 118}}, {{156,  96,  76}},
        {{228, 138, 110}}, {{182, 142, 102}}
    }};
    static constexpr std::array<std::array<uint8_t, 3>, 18> kGasIcePal = {{
        {{214, 178, 126}}, {{162, 186, 212}}, {{228, 198, 148}}, {{138, 168, 198}},
        {{198, 154, 118}}, {{184, 204, 224}}, {{222, 172, 124}}, {{148, 178, 192}},
        {{208, 190, 156}}, {{172, 146, 132}}, {{192, 214, 228}}, {{232, 184, 142}},
        {{154, 162, 188}}, {{216, 164, 116}}, {{176, 198, 208}}, {{196, 174, 146}},
        {{132, 158, 184}}, {{224, 208, 172}}
    }};
    static constexpr std::array<std::array<uint8_t, 3>, 5> kIcePal = {{
        {{218, 230, 242}}, {{198, 216, 234}}, {{232, 240, 248}}, {{184, 206, 226}}, {{208, 222, 238}}
    }};
    static constexpr std::array<std::array<uint8_t, 3>, 6> kCoastSeaPal = {{
        {{62, 136, 186}}, {{76, 152, 198}}, {{52, 122, 174}}, {{88, 162, 206}}, {{68, 144, 192}}, {{46, 114, 164}}
    }};
    static constexpr std::array<std::array<uint8_t, 3>, 6> kOpenSeaPal = {{
        {{26, 56, 106}}, {{34, 68, 122}}, {{22, 46, 92}}, {{42, 80, 136}}, {{30, 62, 114}}, {{38, 74, 128}}
    }};

    const size_t n_states = records.size();
    out_colors.assign(n_states, {{128, 128, 128}});
    if (n_states == 0U) return;

    enum ColorGrp : uint8_t { GRP_LAND = 0, GRP_ICE = 1, GRP_COAST_SEA = 2, GRP_OPEN_SEA = 3 };
    std::vector<uint8_t> grp(n_states, GRP_LAND);
    for (size_t s = 0U; s < n_states; ++s) {
        if ((records[s].domain_flags & STATE_DOMAIN_OCEAN) != 0U) {
            grp[s] = ((records[s].domain_flags & STATE_DOMAIN_COASTAL_SEA) != 0U) ? GRP_COAST_SEA : GRP_OPEN_SEA;
        } else if (test_state_biome_mask_bit_st07(cfg.polar_biome_mask_lo, cfg.polar_biome_mask_hi, records[s].dominant_biome) ||
                   (cfg.celestial_type == 3U) || (cfg.celestial_type == 5U)) {
            if (cfg.celestial_type == 5U &&
                !test_state_biome_mask_bit_st07(cfg.polar_biome_mask_lo, cfg.polar_biome_mask_hi, records[s].dominant_biome)) {
                grp[s] = GRP_LAND;
            } else {
                grp[s] = GRP_ICE;
            }
        } else {
            grp[s] = GRP_LAND;
        }
    }

    std::vector<std::vector<uint32_t>> adj(n_states);
    for (const StateEdgeST& e : edges) {
        if (e.state_a < n_states && e.state_b < n_states && e.state_a != e.state_b) {
            adj[e.state_a].push_back(e.state_b);
            adj[e.state_b].push_back(e.state_a);
        }
    }

    std::vector<uint32_t> order(n_states);
    for (size_t s = 0U; s < n_states; ++s) order[s] = static_cast<uint32_t>(s);
    std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) {
        if (adj[a].size() != adj[b].size()) return adj[a].size() > adj[b].size();
        return a < b;
    });

    const bool use_rocky = (cfg.celestial_type >= 7U && cfg.celestial_type <= 11U);
    const bool use_gas   = (cfg.celestial_type >= 13U);

    std::vector<int32_t> c_idx(n_states, -1);
    for (const uint32_t r : order) {
        const uint8_t g = grp[r];
        const size_t pal_sz = (g == GRP_COAST_SEA) ? kCoastSeaPal.size()
                            : (g == GRP_OPEN_SEA)  ? kOpenSeaPal.size()
                            : (g == GRP_ICE)       ? kIcePal.size()
                                                   : kEarthLandPal.size();
        uint32_t used_mask = 0U;
        for (const uint32_t nb : adj[r]) {
            if (c_idx[nb] >= 0 && grp[nb] == g) {
                used_mask |= (uint32_t{1} << static_cast<unsigned>(c_idx[nb]));
            }
        }
        const size_t base_off = (static_cast<size_t>(r) * 7U + static_cast<size_t>(records[r].dominant_biome) * 3U) % pal_sz;
        size_t chosen = base_off;
        for (size_t step = 0U; step < pal_sz; ++step) {
            const size_t cand = (base_off + step) % pal_sz;
            if (((used_mask >> static_cast<unsigned>(cand)) & uint32_t{1}) == 0U) {
                chosen = cand;
                break;
            }
        }
        c_idx[r] = static_cast<int32_t>(chosen);

        std::array<uint8_t, 3> base_rgb{};
        if (g == GRP_COAST_SEA)      base_rgb = kCoastSeaPal[chosen];
        else if (g == GRP_OPEN_SEA)  base_rgb = kOpenSeaPal[chosen];
        else if (g == GRP_ICE)       base_rgb = kIcePal[chosen];
        else if (use_gas)            base_rgb = kGasIcePal[chosen];
        else if (use_rocky)          base_rgb = kRockyLandPal[chosen];
        else                         base_rgb = kEarthLandPal[chosen];

        double fr = static_cast<double>(base_rgb[0]);
        double fg = static_cast<double>(base_rgb[1]);
        double fb = static_cast<double>(base_rgb[2]);
        const uint8_t bio = records[r].dominant_biome;

        if (cfg.celestial_type == 1U && g == GRP_LAND) {
            if (bio == 10U) {
                fr = fr * 0.72 + 232.0 * 0.28; fg = fg * 0.72 + 204.0 * 0.28; fb = fb * 0.72 + 128.0 * 0.28;
            } else if (bio == 11U) {
                fr = fr * 0.65 + 148.0 * 0.35; fg = fg * 0.65 + 144.0 * 0.35; fb = fb * 0.65 + 152.0 * 0.35;
            } else if (bio == 7U) {
                fr = fr * 0.78 + 62.0 * 0.22; fg = fg * 0.78 + 148.0 * 0.22; fb = fb * 0.78 + 74.0 * 0.22;
            }
        } else if (cfg.celestial_type == 7U && g == GRP_LAND) {
            if (bio == 51U) {
                fr = fr * 0.65 + 138.0 * 0.35; fg = fg * 0.65 + 74.0 * 0.35; fb = fb * 0.65 + 62.0 * 0.35;
            } else if (bio == 54U) {
                fr = fr * 0.68 + 118.0 * 0.32; fg = fg * 0.68 + 88.0 * 0.32; fb = fb * 0.68 + 82.0 * 0.32;
            } else if (bio == 52U) {
                fr = fr * 0.72 + 154.0 * 0.28; fg = fg * 0.72 + 126.0 * 0.28; fb = fb * 0.72 + 108.0 * 0.28;
            }
        } else if ((cfg.celestial_type == 10U || cfg.celestial_type == 12U) && (g == GRP_OPEN_SEA || g == GRP_COAST_SEA)) {
            if (cfg.celestial_type == 10U) { // Magma ocean & molten coastal sea
                if (g == GRP_COAST_SEA) {
                    fr = 228.0 + static_cast<double>(chosen) * 5.0; fg = 112.0 + static_cast<double>(chosen) * 10.0; fb = 28.0;
                } else {
                    fr = 175.0 + static_cast<double>(chosen) * 12.0; fg = 58.0 + static_cast<double>(chosen) * 8.0; fb = 18.0;
                }
            } else { // Pitch tar sea & asphalt coastal sea
                if (g == GRP_COAST_SEA) {
                    fr = 54.0 + static_cast<double>(chosen) * 5.0; fg = 56.0 + static_cast<double>(chosen) * 5.0; fb = 68.0 + static_cast<double>(chosen) * 5.0;
                } else {
                    fr = 34.0 + static_cast<double>(chosen) * 4.0; fg = 36.0 + static_cast<double>(chosen) * 4.0; fb = 44.0 + static_cast<double>(chosen) * 4.0;
                }
            }
        }

        out_colors[r][0] = static_cast<uint8_t>(std::clamp(std::llround(fr), 0LL, 255LL));
        out_colors[r][1] = static_cast<uint8_t>(std::clamp(std::llround(fg), 0LL, 255LL));
        out_colors[r][2] = static_cast<uint8_t>(std::clamp(std::llround(fb), 0LL, 255LL));
    }
}

// ----------------------------------------------------------------------------
// 2. 6凧形セクタ高精細ラスタライザ (ステート色＋国境・内部河川描画)
// ----------------------------------------------------------------------------
inline void gsys_render_state_map_rgb_03_fb(
    const StatePartitionConfigST& cfg,
    const std::vector<uint8_t>& packed_edges,
    const std::vector<uint16_t>& sector_states,
    const std::vector<StateRecordST>& records,
    const std::vector<std::array<uint8_t, 3>>& state_colors,
    const std::vector<int32_t>& nbr_tbl,
    std::vector<uint8_t>& out_rgb
) {
    const int32_t W = static_cast<int32_t>(cfg.map_width);
    const int32_t H = static_cast<int32_t>(cfg.map_height);
    const uint32_t out_w = cfg.state_map_width;
    const uint32_t out_h = cfg.state_map_height;
    out_rgb.resize(static_cast<size_t>(out_w) * static_cast<size_t>(out_h) * 3U);

    const double span_x_step = static_cast<double>(W) + (1.0 / 6.0);
    const double span_y_step = static_cast<double>(H) + 1.0;
    const double x_orig = -(1.0 / 3.0);
    const double y_orig = -1.0;
    const double hy_scale = std::sqrt(3.0) * 0.5;
    const double inv_2sqrt3 = 1.0 / (2.0 * std::sqrt(3.0));
    const double spoke_len = hy_scale;
    const double px_per_hex_unit = (static_cast<double>(out_w) / span_x_step) / 3.0;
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

    constexpr double hw_coast      = 1.45;
    constexpr double hw_state_riv  = 1.65;
    constexpr double hw_state_val  = 1.60;
    constexpr double hw_state_ter  = 1.55;
    constexpr double hw_state_land = 1.32;
    constexpr double hw_state_sea  = 1.00;
    constexpr double hw_int_riv    = 0.66;
    constexpr double hw_int_val    = 0.62;
    constexpr double hw_int_ter    = 0.58;
    constexpr double hw_int_bio    = 0.52;

    std::vector<double> hx_1d(out_w), x_step_1d(out_w);
    for (uint32_t px = 0U; px < out_w; ++px) {
        const double u = (static_cast<double>(px) + 0.5) / static_cast<double>(out_w);
        x_step_1d[px] = u * span_x_step + x_orig;
        hx_1d[px]     = x_step_1d[px] * 3.0;
    }

    auto wrap_mod = [](int32_t a, int32_t m) noexcept -> int32_t {
        const int32_t r = a % m;
        return (r < 0) ? (r + m) : r;
    };

    for (uint32_t py = 0U; py < out_h; ++py) {
        const double v = 1.0 - (static_cast<double>(py) + 0.5) / static_cast<double>(out_h);
        const double y_step = v * span_y_step + y_orig;
        const double hy = y_step * hy_scale;
        const int32_t inv_r_est = static_cast<int32_t>(std::llrint(y_step));
        uint8_t* row_ptr = out_rgb.data() + static_cast<size_t>(py) * static_cast<size_t>(out_w) * 3U;

        for (uint32_t px = 0U; px < out_w; ++px) {
            const double hx = hx_1d[px];
            const double x_step = x_step_1d[px];

            double d2_0 = 1.0e30, d2_1 = 1.0e30;
            int32_t id_0 = 0, id_1 = 0;
            double cx_0 = 0.0, cy_0 = 0.0;

            for (int32_t dr = -2; dr <= 2; ++dr) {
                const int32_t inv_rk = std::clamp<int32_t>(inv_r_est + dr, 0, H - 1);
                const int32_t rrk = (H - 1) - inv_rk;
                const double oddk = ((rrk & 1) != 0) ? 1.0 : 0.0;
                const int32_t col_base = static_cast<int32_t>(std::llrint(x_step - 0.5 * oddk));
                const double cy_h = static_cast<double>(inv_rk) * hy_scale;
                const double dy = hy - cy_h;
                const double dy2 = dy * dy;

                for (int32_t dc = -1; dc <= 1; ++dc) {
                    const int32_t cck = wrap_mod(col_base + dc, W);
                    const int32_t cid = rrk * W + cck;
                    const double cx_h = (static_cast<double>(cck) + 0.5 * oddk) * 3.0;
                    double dx = hx - cx_h;
                    if (dx > half_span_hx) dx -= span_hx;
                    else if (dx < -half_span_hx) dx += span_hx;
                    const double d2 = dx * dx + dy2;

                    if (d2 < d2_0) {
                        if (cid != id_0) {
                            d2_1 = d2_0;
                            id_1 = id_0;
                        }
                        d2_0 = d2;
                        id_0 = cid;
                        cx_0 = hx - dx;
                        cy_0 = cy_h;
                    } else if (cid != id_0 && d2 < d2_1) {
                        d2_1 = d2;
                        id_1 = cid;
                    }
                }
            }

            const double rx = hx - cx_0;
            const double ry = hy - cy_0;
            double ang0 = std::atan2(rx, ry);
            if (ang0 < 0.0) ang0 += two_pi;
            const int32_t sec0 = std::clamp<int32_t>(static_cast<int32_t>(ang0 * inv_60_rad), 0, 5);
            const uint16_t st_0 = sector_states[static_cast<size_t>(id_0) * 6U + static_cast<size_t>(sec0)];

            uint8_t r_col = state_colors[st_0][0];
            uint8_t g_col = state_colors[st_0][1];
            uint8_t b_col = state_colors[st_0][2];

            // 外周辺属性・隣接セルセクタのステートID確認
            const double d_outer_px = (d2_1 - d2_0) * inv_2sqrt3 * px_per_hex_unit;
            uint8_t otype = 0U;
            if (id_0 != id_1) {
                const size_t base0 = static_cast<size_t>(id_0) * 6U;
                for (int32_t d = 0; d < 6; ++d) {
                    if (nbr_tbl[base0 + static_cast<size_t>(d)] == id_1) {
                        otype = static_cast<uint8_t>(unpack_outer_edge_type_st06(packed_edges[base0 + static_cast<size_t>(d)]));
                        break;
                    }
                }
            }

            const int32_t rr1 = id_1 / W;
            const int32_t cc1 = id_1 % W;
            const double odd1 = ((rr1 & 1) != 0) ? 1.0 : 0.0;
            const double cx_1 = (static_cast<double>(cc1) + 0.5 * odd1) * 3.0;
            const double cy_1 = static_cast<double>((H - 1) - rr1) * hy_scale;
            double dx_1 = hx - cx_1;
            if (dx_1 > half_span_hx) dx_1 -= span_hx;
            else if (dx_1 < -half_span_hx) dx_1 += span_hx;
            const double dy_1 = hy - cy_1;
            double ang1 = std::atan2(dx_1, dy_1);
            if (ang1 < 0.0) ang1 += two_pi;
            const int32_t sec1 = std::clamp<int32_t>(static_cast<int32_t>(ang1 * inv_60_rad), 0, 5);
            const uint16_t st_outer = sector_states[static_cast<size_t>(id_1) * 6U + static_cast<size_t>(sec1)];

            const bool is_st_outer = (st_0 != st_outer);
            const bool oc0 = (records[st_0].domain_flags & STATE_DOMAIN_OCEAN) != 0U;
            const bool oc1 = (records[st_outer].domain_flags & STATE_DOMAIN_OCEAN) != 0U;
            const bool both_sea_outer = is_st_outer && oc0 && oc1;
            const bool land_any_outer = is_st_outer && !both_sea_outer;

            // 内部スポーク距離判定
            double d_riv_st = 1.0e9, d_val_st = 1.0e9;
            double d_riv_in = 1.0e9, d_val_in = 1.0e9;
            const size_t base0 = static_cast<size_t>(id_0) * 6U;
            for (int32_t d = 0; d < 6; ++d) {
                const uint8_t sp_bt = static_cast<uint8_t>(unpack_spoke_edge_type_st06(packed_edges[base0 + static_cast<size_t>(d)]));
                if (sp_bt == 0U) continue;
                const uint16_t st_ccw = sector_states[base0 + static_cast<size_t>((d + 5) % 6)];
                const uint16_t st_cw  = sector_states[base0 + static_cast<size_t>(d)];
                const bool diff_sp = (st_ccw != st_cw);
                const double proj = std::clamp(rx * spoke_ux[d] + ry * spoke_uy[d], 0.0, spoke_len);
                const double dxs = rx - proj * spoke_ux[d];
                const double dys = ry - proj * spoke_uy[d];
                const double d_px_s = std::sqrt(dxs * dxs + dys * dys) * px_per_hex_unit;
                if (sp_bt == static_cast<uint8_t>(BorderEdgeType::MAJOR_RIVER)) {
                    if (diff_sp) d_riv_st = std::min(d_riv_st, d_px_s);
                    else d_riv_in = std::min(d_riv_in, d_px_s);
                } else if (sp_bt == static_cast<uint8_t>(BorderEdgeType::DEEP_VALLEY)) {
                    if (diff_sp) d_val_st = std::min(d_val_st, d_px_s);
                    else d_val_in = std::min(d_val_in, d_px_s);
                }
            }

            // Layer A: 内部特徴線 (細線)
            if (!is_st_outer && !oc0 && otype == static_cast<uint8_t>(BorderEdgeType::BIOME) && d_outer_px <= hw_int_bio) {
                r_col = static_cast<uint8_t>(std::llround(r_col * 0.65 + 70.0 * 0.35));
                g_col = static_cast<uint8_t>(std::llround(g_col * 0.65 + 74.0 * 0.35));
                b_col = static_cast<uint8_t>(std::llround(b_col * 0.65 + 82.0 * 0.35));
            }
            if (!is_st_outer && (otype == 6U || otype == 7U || otype == 8U) && d_outer_px <= hw_int_ter) {
                r_col = 140U; g_col = 90U; b_col = 50U;
            }
            if (d_val_in <= hw_int_val) {
                r_col = 155U; g_col = 85U; b_col = 195U;
            }
            if (d_riv_in <= hw_int_riv) {
                r_col = 32U; g_col = 118U; b_col = 224U;
            }

            // Layer B: ステート国境 (太線)
            if (both_sea_outer && d_outer_px <= hw_state_sea) {
                if (cfg.celestial_type == 10U) {
                    r_col = 248U; g_col = 196U; b_col = 108U;
                } else if (cfg.celestial_type == 12U) {
                    r_col = 118U; g_col = 126U; b_col = 142U;
                } else {
                    r_col = 120U; g_col = 175U; b_col = 225U;
                }
            }
            if (land_any_outer && (otype == 0U || otype == 2U || otype == 3U) && d_outer_px <= hw_state_land) {
                r_col = 22U; g_col = 22U; b_col = 28U;
            }
            if (land_any_outer && (otype == 6U || otype == 7U || otype == 8U) && d_outer_px <= hw_state_ter) {
                r_col = 235U; g_col = 128U; b_col = 16U;
            }
            if (d_val_st <= hw_state_val) {
                r_col = 158U; g_col = 30U; b_col = 235U;
            }
            if (d_riv_st <= hw_state_riv) {
                r_col = 225U; g_col = 25U; b_col = 32U;
            }
            if (is_st_outer && otype == static_cast<uint8_t>(BorderEdgeType::LAND_SEA) && d_outer_px <= hw_coast) {
                r_col = 12U; g_col = 16U; b_col = 24U;
            }

            row_ptr[px * 3U + 0U] = r_col;
            row_ptr[px * 3U + 1U] = g_col;
            row_ptr[px * 3U + 2U] = b_col;
        }
    }
}

// ----------------------------------------------------------------------------
// 3. 純粋 C++23 Fixed-Huffman PNG エンコーダ (RFC 1950 + RFC 1951 + IEEE CRC32)
// ----------------------------------------------------------------------------
class GsysPngDeflateWriter03Fb {
public:
    std::vector<uint8_t> bytes;

    void write_bits_lsb(uint32_t val, int nbits) {
        bitbuf_ |= (val << bitcnt_);
        bitcnt_ += nbits;
        while (bitcnt_ >= 8) {
            bytes.push_back(static_cast<uint8_t>(bitbuf_ & 0xFFU));
            bitbuf_ >>= 8;
            bitcnt_ -= 8;
        }
    }

    void write_bits_msb(uint32_t val, int nbits) {
        uint32_t rev = 0U;
        for (int i = 0; i < nbits; ++i) {
            rev = (rev << 1) | ((val >> i) & 1U);
        }
        write_bits_lsb(rev, nbits);
    }

    void emit_fixed_lit_len(uint32_t sym) {
        if (sym <= 143U) {
            write_bits_msb(48U + sym, 8);
        } else if (sym <= 255U) {
            write_bits_msb(400U + (sym - 144U), 9);
        } else if (sym <= 279U) {
            write_bits_msb(sym - 256U, 7);
        } else {
            write_bits_msb(192U + (sym - 280U), 8);
        }
    }

    void flush_byte() {
        if (bitcnt_ > 0) {
            bytes.push_back(static_cast<uint8_t>(bitbuf_ & 0xFFU));
            bitbuf_ = 0U;
            bitcnt_ = 0;
        }
    }

private:
    uint32_t bitbuf_ = 0U;
    int      bitcnt_ = 0;
};

inline uint32_t gsys_crc32_03_fb(const uint8_t* data, size_t len) noexcept {
    uint32_t crc = 0xFFFFFFFFU;
    for (size_t i = 0U; i < len; ++i) {
        crc ^= static_cast<uint32_t>(data[i]);
        for (int b = 0; b < 8; ++b) {
            const uint32_t mask = 0U - (crc & 1U);
            crc = (crc >> 1) ^ (0xEDB88320U & mask);
        }
    }
    return ~crc;
}

inline uint32_t gsys_adler32_03_fb(const uint8_t* data, size_t len) noexcept {
    constexpr uint32_t MOD = 65521U;
    uint32_t s1 = 1U;
    uint32_t s2 = 0U;
    for (size_t i = 0U; i < len; ++i) {
        s1 = (s1 + data[i]) % MOD;
        s2 = (s2 + s1) % MOD;
    }
    return (s2 << 16) | s1;
}

inline void gsys_append_png_chunk_03_fb(
    std::vector<uint8_t>& out,
    const char tag[4],
    const uint8_t* payload,
    uint32_t payload_len
) {
    auto push_be32 = [&](uint32_t v) {
        out.push_back(static_cast<uint8_t>((v >> 24U) & 0xFFU));
        out.push_back(static_cast<uint8_t>((v >> 16U) & 0xFFU));
        out.push_back(static_cast<uint8_t>((v >> 8U) & 0xFFU));
        out.push_back(static_cast<uint8_t>(v & 0xFFU));
    };
    push_be32(payload_len);
    const size_t tag_pos = out.size();
    out.push_back(static_cast<uint8_t>(tag[0]));
    out.push_back(static_cast<uint8_t>(tag[1]));
    out.push_back(static_cast<uint8_t>(tag[2]));
    out.push_back(static_cast<uint8_t>(tag[3]));
    if (payload_len > 0U && payload != nullptr) {
        out.insert(out.end(), payload, payload + payload_len);
    }
    const uint32_t crc = gsys_crc32_03_fb(out.data() + tag_pos, 4U + static_cast<size_t>(payload_len));
    push_be32(crc);
}

inline void gsys_encode_match_deflate_03_fb(
    GsysPngDeflateWriter03Fb& dw,
    uint32_t length,
    uint32_t dist
) {
    static constexpr std::array<uint16_t, 29> kLenBase = {{
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
    }};
    static constexpr std::array<uint8_t, 29> kLenExtra = {{
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
    }};
    static constexpr std::array<uint16_t, 30> kDistBase = {{
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
    }};
    static constexpr std::array<uint8_t, 30> kDistExtra = {{
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
        7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
    }};

    size_t l_idx = 28U;
    if (length < 258U) {
        for (size_t i = 0U; i < 28U; ++i) {
            if (length < kLenBase[i + 1U]) {
                l_idx = i;
                break;
            }
        }
    }
    dw.emit_fixed_lit_len(257U + static_cast<uint32_t>(l_idx));
    if (kLenExtra[l_idx] > 0U) {
        dw.write_bits_lsb(length - kLenBase[l_idx], kLenExtra[l_idx]);
    }

    size_t d_idx = 29U;
    for (size_t i = 0U; i < 29U; ++i) {
        if (dist < kDistBase[i + 1U]) {
            d_idx = i;
            break;
        }
    }
    dw.write_bits_msb(static_cast<uint32_t>(d_idx), 5);
    if (kDistExtra[d_idx] > 0U) {
        dw.write_bits_lsb(dist - kDistBase[d_idx], kDistExtra[d_idx]);
    }
}

inline void gsys_encode_png_rgb_03_fb(
    uint32_t w,
    uint32_t h,
    const std::vector<uint8_t>& rgb,
    std::vector<uint8_t>& out_png
) {
    const size_t row_stride = 1U + static_cast<size_t>(w) * 3U;
    const size_t raw_size = static_cast<size_t>(h) * row_stride;
    std::vector<uint8_t> raw(raw_size);
    for (uint32_t y = 0U; y < h; ++y) {
        raw[static_cast<size_t>(y) * row_stride] = 0U; // Filter type 0 (None)
        const uint8_t* src = rgb.data() + static_cast<size_t>(y) * static_cast<size_t>(w) * 3U;
        uint8_t* dst = raw.data() + static_cast<size_t>(y) * row_stride + 1U;
        for (size_t x = 0U; x < static_cast<size_t>(w) * 3U; ++x) {
            dst[x] = src[x];
        }
    }

    GsysPngDeflateWriter03Fb dw;
    dw.bytes.reserve(raw_size / 8U + 1024U);
    // Zlib header (CMF=0x78, FLG=0x01 -> (0x78*256+0x01)%31 == 0)
    dw.bytes.push_back(0x78U);
    dw.bytes.push_back(0x01U);

    // BFINAL=1, BTYPE=01 (Fixed Huffman)
    dw.write_bits_lsb(1U, 1);
    dw.write_bits_lsb(1U, 2);

    size_t pos = 0U;
    while (pos < raw_size) {
        uint32_t best_len  = 0U;
        uint32_t best_dist = 0U;
        const uint32_t max_len = static_cast<uint32_t>(std::min<size_t>(258U, raw_size - pos));

        if (max_len >= 3U) {
            // Left RGB pixel repeat (dist = 3)
            if (pos >= 3U && raw[pos] == raw[pos - 3U] && raw[pos + 1U] == raw[pos - 2U] && raw[pos + 2U] == raw[pos - 1U]) {
                uint32_t l = 3U;
                while (l < max_len && raw[pos + l] == raw[pos + l - 3U]) {
                    ++l;
                }
                best_len  = l;
                best_dist = 3U;
            }
            // Scanline above repeat (dist = row_stride <= 32768)
            if (row_stride <= 32768U && pos >= row_stride && best_len < 64U) {
                const size_t d = row_stride;
                if (raw[pos] == raw[pos - d] && raw[pos + 1U] == raw[pos + 1U - d] && raw[pos + 2U] == raw[pos + 2U - d]) {
                    uint32_t l = 3U;
                    while (l < max_len && raw[pos + l] == raw[pos + l - d]) {
                        ++l;
                    }
                    if (l > best_len) {
                        best_len  = l;
                        best_dist = static_cast<uint32_t>(d);
                    }
                }
            }
        }

        if (best_len >= 3U) {
            gsys_encode_match_deflate_03_fb(dw, best_len, best_dist);
            pos += best_len;
        } else {
            dw.emit_fixed_lit_len(raw[pos]);
            ++pos;
        }
    }

    dw.emit_fixed_lit_len(256U); // End-of-block
    dw.flush_byte();

    const uint32_t adler = gsys_adler32_03_fb(raw.data(), raw_size);
    dw.bytes.push_back(static_cast<uint8_t>((adler >> 24U) & 0xFFU));
    dw.bytes.push_back(static_cast<uint8_t>((adler >> 16U) & 0xFFU));
    dw.bytes.push_back(static_cast<uint8_t>((adler >> 8U) & 0xFFU));
    dw.bytes.push_back(static_cast<uint8_t>(adler & 0xFFU));

    out_png.clear();
    out_png.reserve(dw.bytes.size() + 64U);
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
    ihdr[8] = 8U;  // bit depth
    ihdr[9] = 2U;  // color type: Truecolor RGB
    ihdr[10] = 0U; // compression
    ihdr[11] = 0U; // filter
    ihdr[12] = 0U; // interlace
    gsys_append_png_chunk_03_fb(out_png, "IHDR", ihdr.data(), 13U);
    gsys_append_png_chunk_03_fb(out_png, "IDAT", dw.bytes.data(), static_cast<uint32_t>(dw.bytes.size()));
    gsys_append_png_chunk_03_fb(out_png, "IEND", nullptr, 0U);
}

// ----------------------------------------------------------------------------
// 4. 機能ブロック統括エントリーポイント
// ----------------------------------------------------------------------------
inline StatePipelineDiagCode execute_state_map_renderer_g03_fb(
    const StatePartitionConfigST& cfg,
    const char* state_map_png_path,
    const std::vector<uint8_t>& packed_edges,
    const std::vector<uint16_t>& sector_states,
    const std::vector<StateRecordST>& records,
    const std::vector<StateEdgeST>& edges,
    const std::vector<int32_t>& nbr_tbl,
    StatePartitionMetricsST& metrics
) {
    if (!gsys_is_valid_path_02_fb(state_map_png_path)) {
        metrics.diag_code = static_cast<uint8_t>(FAIL_STATE_NULL_PTR);
        return FAIL_STATE_NULL_PTR;
    }
    if (cfg.state_map_width == 0U || cfg.state_map_height == 0U ||
        cfg.map_width == 0U || cfg.map_height == 0U || records.empty()) {
        metrics.diag_code = static_cast<uint8_t>(FAIL_STATE_MAP_RENDER_ERROR);
        return FAIL_STATE_MAP_RENDER_ERROR;
    }

    std::vector<std::array<uint8_t, 3>> state_colors;
    gsys_build_state_colors_03_fb(cfg, records, edges, state_colors);

    std::vector<uint8_t> rgb;
    gsys_render_state_map_rgb_03_fb(cfg, packed_edges, sector_states, records, state_colors, nbr_tbl, rgb);

    std::vector<uint8_t> png_bytes;
    gsys_encode_png_rgb_03_fb(cfg.state_map_width, cfg.state_map_height, rgb, png_bytes);

    bool ro_ok = false;
    const StatePipelineDiagCode wr_rc = gsys_stream_write_file_02_fb(
        cfg, state_map_png_path, png_bytes.data(), png_bytes.size(), ro_ok
    );
    if (wr_rc != PASS_STATE_SUCCESS) {
        metrics.diag_code = static_cast<uint8_t>(wr_rc);
        return wr_rc;
    }

    metrics.state_map_png_bytes_written = static_cast<uint64_t>(png_bytes.size());
    if (cfg.flag_enable_readonly_lock != 0U && !ro_ok) {
        metrics.readonly_lock_ok = 0U;
    }
    metrics.diag_code = static_cast<uint8_t>(PASS_STATE_SUCCESS);
    return PASS_STATE_SUCCESS;
}

#endif // G_SYSTEM_FB_03_FB_STATE_MAP_RENDERER_HPP
