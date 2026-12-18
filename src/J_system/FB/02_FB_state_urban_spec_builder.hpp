// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef J_SYSTEM_FB_02_FB_STATE_URBAN_SPEC_BUILDER_HPP
#define J_SYSTEM_FB_02_FB_STATE_URBAN_SPEC_BUILDER_HPP

// ============================================================================
// J_system ステート都市配置共通規格抽出機能ブロック: 02_FB_state_urban_spec_builder
// 仕様書: src/J_system/01_FB_docs/02_FB_state_urban_spec_builder.md
// 責務:
//   - 確定済み G_system ('UST1': StateRecordST / StateEdgeST / sector_states),
//     F_system (planet_border_edges.bin), および FB1 (EnvPotentialFieldDataST) から
//     ゲーム表示層が自律的に都市・道路配置を行うための共通規格を抽出する:
//       1) StateUrbanSpecST[M]  : 最大内接円 (pole_u, pole_v, incircle_radius_norm)、
//                                UV バウンディングボックス、2D PCA 主軸・扁平度、
//                                平坦率・平均整地コスト、代表沿岸/河川角、形状分類。
//       2) StatePortalSpecST[E] : G_system StateEdgeST と 1:1 対応する境界ゲート UV、
//                                state_a -> state_b 法線角、ポータル種別・フラグ。
//   - 特定の文明固有ルール・建物スロット・道路セグメントのベイクは行わない。
// ============================================================================

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <unordered_map>
#include <vector>

#include "../../ST/04_PUB_output_geometry.hpp"
#include "../../ST/06_PUB_natural_borders.hpp"
#include "../../ST/07_PUB_state_partition.hpp"
#include "../../ST/09_PUB_urban_substrate.hpp"
#include "01_FB_env_potential_field.hpp"

struct StateUrbanSpecOutputST {
    std::vector<StateUrbanSpecST>  state_specs;
    std::vector<StatePortalSpecST> portal_specs;
    uint32_t fallback_portal_count = 0U;
};

inline void jsys_cell_center_uv_02_fb(
    int32_t col,
    int32_t row,
    uint16_t W,
    uint16_t H,
    double& out_u,
    double& out_v
) noexcept {
    const double span_x_step = static_cast<double>(W) + (1.0 / 6.0);
    const double span_y_step = static_cast<double>(H) + 1.0;
    const double x_orig = -(1.0 / 3.0);
    const double y_orig = -1.0;
    const double odd = ((row & 1) != 0) ? 1.0 : 0.0;
    const double x_step = static_cast<double>(col) + 0.5 * odd;
    const double y_step = static_cast<double>(static_cast<int32_t>(H) - 1 - row);
    double u = (x_step - x_orig) / span_x_step;
    u -= std::floor(u);
    const double v_bl = (y_step - y_orig) / span_y_step;
    out_u = std::clamp(u, 0.0, 0.999999);
    out_v = std::clamp(1.0 - v_bl, 0.0, 1.0);
}

inline UrbanSubstrateDiagCode execute_state_urban_spec_builder_j02_fb(
    const UrbanSubstrateConfigST& cfg,
    const std::vector<StateRecordST>& records,
    const std::vector<StateEdgeST>& edges,
    const std::vector<uint16_t>& sector_states,
    const std::vector<uint8_t>& packed_edges,
    const std::vector<int16_t>& elev_m,
    const EnvPotentialFieldDataST& env,
    StateUrbanSpecOutputST& out_spec
) {
    const uint16_t W  = cfg.map_width;
    const uint16_t H  = cfg.map_height;
    const uint16_t FW = env.width;
    const uint16_t FH = env.height;
    if (W == 0U || H == 0U || FW == 0U || FH == 0U || records.empty()) {
        return FAIL_URBAN_SPEC_BUILD_ERROR;
    }

    const size_t n_cells = static_cast<size_t>(W) * static_cast<size_t>(H);
    const size_t n_sec   = n_cells * static_cast<size_t>(STATE_SECTORS_PER_CELL_U16);
    const size_t n_px    = static_cast<size_t>(FW) * static_cast<size_t>(FH);
    if (sector_states.size() != n_sec || packed_edges.size() != n_sec ||
        elev_m.size() != n_cells || env.state_id_px.size() != n_px) {
        return FAIL_URBAN_SPEC_BUILD_ERROR;
    }

    out_spec = StateUrbanSpecOutputST{};
    const size_t M = records.size();
    const size_t E = edges.size();
    out_spec.state_specs.assign(M, StateUrbanSpecST{});
    out_spec.portal_specs.assign(E, StatePortalSpecST{});

    const double two_pi   = 2.0 * std::numbers::pi;
    const double pi_val   = std::numbers::pi;
    const double wx       = std::max(0.1, static_cast<double>(env.world_wx));
    const double wy       = std::max(0.1, static_cast<double>(env.world_wy));
    const double aspect_w = (static_cast<double>(FW) * wx) / static_cast<double>(FH);

    // -------------------------------------------------------------------------
    // 1. ピクセルをステート別にバケット集計し StateUrbanSpecST[M] を構築
    // -------------------------------------------------------------------------
    std::vector<std::vector<uint32_t>> state_pixels(M);
    for (uint32_t pidx = 0U; pidx < static_cast<uint32_t>(n_px); ++pidx) {
        const uint16_t sid = env.state_id_px[pidx];
        if (sid < M) {
            state_pixels[sid].push_back(pidx);
        }
    }

    const float decay = std::max(1.0f, cfg.hydro_decay_px);
    const float max_guide_d = std::max(1.0f, cfg.hydro_guide_sample_max_px);

    for (size_t sid = 0U; sid < M; ++sid) {
        const StateRecordST& rec = records[sid];
        StateUrbanSpecST& sp = out_spec.state_specs[sid];
        sp.state_id = static_cast<uint16_t>(sid);
        const bool is_sea = (cfg.is_gas_giant == 0U) && ((rec.domain_flags & STATE_DOMAIN_OCEAN) != 0U);
        sp.is_sea = is_sea ? 1U : 0U;

        uint8_t st_flags = 0U;
        if ((rec.domain_flags & STATE_DOMAIN_ISLAND) != 0U)      st_flags |= URBAN_STATE_FLAG_IS_ISLAND;
        if ((rec.domain_flags & STATE_DOMAIN_ARCHIPELAGO) != 0U) st_flags |= URBAN_STATE_FLAG_IS_ARCHIPELAGO;
        if ((rec.domain_flags & STATE_DOMAIN_COASTAL_SEA) != 0U) st_flags |= URBAN_STATE_FLAG_IS_COASTAL_SEA;

        const std::vector<uint32_t>& px_list = state_pixels[sid];
        if (px_list.empty()) {
            // ピクセル 0 個の極小ステート向け安全フォールバック
            const uint32_t rc_idx = (rec.representative_cell < n_cells) ? rec.representative_cell : 0U;
            const int32_t cr = static_cast<int32_t>(rc_idx / W);
            const int32_t cc = static_cast<int32_t>(rc_idx % W);
            double fu = 0.5, fv = 0.5;
            jsys_cell_center_uv_02_fb(cc, cr, W, H, fu, fv);
            sp.pole_u               = static_cast<float>(fu);
            sp.pole_v               = static_cast<float>(fv);
            sp.incircle_radius_norm = 0.5f / static_cast<float>(FH);
            sp.u_min                = sp.pole_u;
            sp.v_min                = sp.pole_v;
            sp.u_max                = sp.pole_u;
            sp.v_max                = sp.pole_v;
            sp.major_axis_angle     = 0.0f;
            sp.elongation           = 1.0f;
            sp.flat_area_ratio      = 1.0f;
            sp.mean_grade_cost      = cfg.grade_flat_cost;
            sp.coast_tangent_angle  = -1.0f;
            sp.river_perp_angle     = -1.0f;
            sp.mean_resource_score  = 0.25f;
            sp.base_elevation_m     = elev_m[rc_idx];
            if ((rec.dominant_biome & BIOME_FLARE_RADIATION_MASK) != 0U) {
                st_flags |= URBAN_STATE_FLAG_HAS_RADIATION;
            }
            sp.flags = st_flags;
            if (is_sea) {
                sp.shape_class = static_cast<uint8_t>(UrbanShapeClass::SEA_BASIN);
            } else if ((rec.domain_flags & (STATE_DOMAIN_ISLAND | STATE_DOMAIN_ARCHIPELAGO)) != 0U) {
                sp.shape_class = static_cast<uint8_t>(UrbanShapeClass::ISLAND_ARCHIPELAGO);
            } else {
                sp.shape_class = static_cast<uint8_t>(UrbanShapeClass::COMPACT);
            }
            continue;
        }

        // 1a. 周期 X 円環基準経度 u_ref 算出
        double sum_cos = 0.0, sum_sin = 0.0;
        for (const uint32_t pidx : px_list) {
            const uint32_t px = pidx % FW;
            const double u = (static_cast<double>(px) + 0.5) / static_cast<double>(FW);
            const double ang = u * two_pi;
            sum_cos += std::cos(ang);
            sum_sin += std::sin(ang);
        }
        double u_ref = std::atan2(sum_sin, sum_cos) / two_pi;
        if (u_ref < 0.0) u_ref += 1.0;

        // 1b. アンラップ座標統計・UV BBox・整地/資源/標高/水理角の集計
        double u_min = +1.0e9, u_max = -1.0e9;
        double v_min = +1.0e9, v_max = -1.0e9;
        double mean_u = 0.0, mean_v = 0.0;
        double sum_grade = 0.0, sum_res = 0.0, sum_elev = 0.0;
        uint32_t flat_cnt = 0U;
        bool has_rad = false;

        double coast_cos2 = 0.0, coast_sin2 = 0.0, coast_w = 0.0;
        double river_cos2 = 0.0, river_sin2 = 0.0, river_w = 0.0;

        const double inv_fw = 1.0 / static_cast<double>(FW);
        const double inv_fh = 1.0 / static_cast<double>(FH);

        for (const uint32_t pidx : px_list) {
            const uint32_t px = pidx % FW;
            const uint32_t py = pidx / FW;
            double u = (static_cast<double>(px) + 0.5) * inv_fw;
            if (u - u_ref > 0.5)       u -= 1.0;
            else if (u - u_ref < -0.5) u += 1.0;
            const double v = (static_cast<double>(py) + 0.5) * inv_fh;

            u_min = std::min(u_min, u);
            u_max = std::max(u_max, u);
            v_min = std::min(v_min, v);
            v_max = std::max(v_max, v);
            mean_u += u;
            mean_v += v;

            const float gr = env.c_grade_f[pidx];
            sum_grade += static_cast<double>(gr);
            if (gr <= cfg.flat_grade_threshold) ++flat_cnt;
            sum_res  += 0.5 * (static_cast<double>(env.bio_suit_f[pidx]) + static_cast<double>(env.min_suit_f[pidx]));
            sum_elev += static_cast<double>(env.elev_f[pidx]);
            if ((env.biome_raw_px[pidx] & BIOME_FLARE_RADIATION_MASK) != 0U) {
                has_rad = true;
            }

            const float dc = env.d_coast_px[pidx];
            if (env.coast_tangent_rad[pidx] >= 0.0f && dc <= max_guide_d) {
                const double w = std::exp(-static_cast<double>(dc) / static_cast<double>(decay));
                const double a2 = 2.0 * static_cast<double>(env.coast_tangent_rad[pidx]);
                coast_cos2 += w * std::cos(a2);
                coast_sin2 += w * std::sin(a2);
                coast_w += w;
            }
            const float dr = env.d_river_px[pidx];
            if (env.river_perp_rad[pidx] >= 0.0f && dr <= max_guide_d) {
                const double w = std::exp(-static_cast<double>(dr) / static_cast<double>(decay));
                const double a2 = 2.0 * static_cast<double>(env.river_perp_rad[pidx]);
                river_cos2 += w * std::cos(a2);
                river_sin2 += w * std::sin(a2);
                river_w += w;
            }
        }

        const double n_cnt = static_cast<double>(px_list.size());
        mean_u /= n_cnt;
        mean_v /= n_cnt;

        // u_min を [0, 1) に正規化し、跨ぎ判定を記録
        const double shift_u = std::floor(u_min);
        u_min -= shift_u;
        u_max -= shift_u;
        if (u_max > 1.0) {
            st_flags |= URBAN_STATE_FLAG_WRAPS_U;
        }
        sp.u_min = static_cast<float>(std::clamp(u_min, 0.0, 0.999999));
        sp.u_max = static_cast<float>(u_max);
        sp.v_min = static_cast<float>(std::clamp(v_min, 0.0, 1.0));
        sp.v_max = static_cast<float>(std::clamp(v_max, 0.0, 1.0));

        // 1c. 最大内接円 (Pole of Inaccessibility) 探索 + 2D PCA
        double best_r     = -1.0;
        float  best_grade = std::numeric_limits<float>::max();
        double best_d2    = std::numeric_limits<double>::max();
        uint32_t best_pidx = px_list[0];

        double cxx = 0.0, cxy = 0.0, cyy = 0.0;
        for (const uint32_t pidx : px_list) {
            const uint32_t px = pidx % FW;
            const uint32_t py = pidx / FW;
            double u = (static_cast<double>(px) + 0.5) * inv_fw;
            if (u - u_ref > 0.5)       u -= 1.0;
            else if (u - u_ref < -0.5) u += 1.0;
            const double v = (static_cast<double>(py) + 0.5) * inv_fh;

            const double dx_m = (u - mean_u) * aspect_w;
            const double dy_m = (v - mean_v);
            cxx += dx_m * dx_m;
            cxy += dx_m * dy_m;
            cyy += dy_m * dy_m;

            const double r_in = is_sea
                                    ? static_cast<double>(env.r_sea_interior_px[pidx])
                                    : static_cast<double>(env.r_hard_px[pidx]);
            const float  gr   = env.c_grade_f[pidx];
            const double d2c  = dx_m * dx_m + dy_m * dy_m;

            bool better = false;
            if (r_in > best_r + 1.0e-4) {
                better = true;
            } else if (std::abs(r_in - best_r) <= 1.0e-4) {
                if (gr + 1.0e-3f < best_grade) {
                    better = true;
                } else if (std::abs(gr - best_grade) <= 1.0e-3f && d2c < best_d2) {
                    better = true;
                }
            }
            if (better) {
                best_r     = r_in;
                best_grade = gr;
                best_d2    = d2c;
                best_pidx  = pidx;
            }
        }

        const uint32_t ppx = best_pidx % FW;
        const uint32_t ppy = best_pidx / FW;
        double pu = (static_cast<double>(ppx) + 0.5) * inv_fw;
        pu -= std::floor(pu);
        sp.pole_u               = static_cast<float>(std::clamp(pu, 0.0, 0.999999));
        sp.pole_v               = static_cast<float>(std::clamp((static_cast<double>(ppy) + 0.5) * inv_fh, 0.0, 1.0));
        sp.incircle_radius_norm = static_cast<float>(std::max(0.0, best_r) * inv_fh);

        // 2D PCA 固有値・主軸角 (ジオラマ実寸空間の扁平度を算出し、UVピクセル角へ投影)
        cxx /= n_cnt;
        cxy /= n_cnt;
        cyy /= n_cnt;
        const double tr   = cxx + cyy;
        const double diff = cxx - cyy;
        const double rad  = std::sqrt(std::max(0.0, diff * diff + 4.0 * cxy * cxy));
        const double l1   = 0.5 * (tr + rad);
        const double l2   = 0.5 * (tr - rad);
        const double elong_raw = std::sqrt(std::max(l1, 1.0e-9) / std::max(l2, 1.0e-9));
        sp.elongation = static_cast<float>(std::clamp(elong_raw, 1.0, static_cast<double>(cfg.max_elongation_clamp)));

        if (rad > 1.0e-10) {
            const double ang_m = 0.5 * std::atan2(2.0 * cxy, diff);
            const double vx_uv = std::cos(ang_m) / wx;
            const double vy_uv = std::sin(ang_m) / wy;
            double ang_uv = std::atan2(vy_uv, vx_uv);
            if (ang_uv < 0.0) ang_uv += pi_val;
            if (ang_uv >= pi_val) ang_uv -= pi_val;
            sp.major_axis_angle = static_cast<float>(ang_uv);
        } else {
            sp.major_axis_angle = 0.0f;
        }

        sp.flat_area_ratio     = static_cast<float>(static_cast<double>(flat_cnt) / n_cnt);
        sp.mean_grade_cost     = static_cast<float>(sum_grade / n_cnt);
        sp.mean_resource_score = static_cast<float>(sum_res / n_cnt);
        const long long e_avg  = std::llround(sum_elev / n_cnt);
        sp.base_elevation_m    = static_cast<int16_t>(std::clamp<long long>(e_avg, -32767LL, 32767LL));

        if (coast_w > 1.0e-6 && (coast_cos2 * coast_cos2 + coast_sin2 * coast_sin2) > 1.0e-12) {
            double c_ang = 0.5 * std::atan2(coast_sin2, coast_cos2);
            if (c_ang < 0.0) c_ang += pi_val;
            if (c_ang >= pi_val) c_ang -= pi_val;
            sp.coast_tangent_angle = static_cast<float>(c_ang);
            st_flags |= URBAN_STATE_FLAG_HAS_COAST;
        } else {
            sp.coast_tangent_angle = -1.0f;
        }

        if (river_w > 1.0e-6 && (river_cos2 * river_cos2 + river_sin2 * river_sin2) > 1.0e-12) {
            double r_ang = 0.5 * std::atan2(river_sin2, river_cos2);
            if (r_ang < 0.0) r_ang += pi_val;
            if (r_ang >= pi_val) r_ang -= pi_val;
            sp.river_perp_angle = static_cast<float>(r_ang);
            st_flags |= URBAN_STATE_FLAG_HAS_RIVER;
        } else {
            sp.river_perp_angle = -1.0f;
        }

        if (has_rad) {
            st_flags |= URBAN_STATE_FLAG_HAS_RADIATION;
        }
        sp.flags = st_flags;

        if (is_sea) {
            sp.shape_class = static_cast<uint8_t>(UrbanShapeClass::SEA_BASIN);
        } else if ((rec.domain_flags & (STATE_DOMAIN_ISLAND | STATE_DOMAIN_ARCHIPELAGO)) != 0U) {
            sp.shape_class = static_cast<uint8_t>(UrbanShapeClass::ISLAND_ARCHIPELAGO);
        } else if (sp.elongation >= cfg.elongated_threshold && (st_flags & URBAN_STATE_FLAG_HAS_COAST) != 0U) {
            sp.shape_class = static_cast<uint8_t>(UrbanShapeClass::COASTAL_STRIP);
        } else if (sp.elongation >= cfg.elongated_threshold) {
            sp.shape_class = static_cast<uint8_t>(UrbanShapeClass::ELONGATED);
        } else {
            sp.shape_class = static_cast<uint8_t>(UrbanShapeClass::COMPACT);
        }
    }

    // -------------------------------------------------------------------------
    // 2. G_system StateEdgeST と 1:1 対応する StatePortalSpecST[E] の抽出
    // -------------------------------------------------------------------------
    std::unordered_map<uint32_t, uint32_t> edge_lookup;
    edge_lookup.reserve(E * 2U + 16U);
    for (uint32_t ei = 0U; ei < static_cast<uint32_t>(E); ++ei) {
        const uint16_t a = std::min(edges[ei].state_a, edges[ei].state_b);
        const uint16_t b = std::max(edges[ei].state_a, edges[ei].state_b);
        const uint32_t key = (static_cast<uint32_t>(a) << 16U) | static_cast<uint32_t>(b);
        edge_lookup[key] = ei;
    }

    struct PortalSampleST {
        float u;
        float v;
        float nx_px;
        float ny_px;
        float grade;
    };
    std::vector<std::vector<PortalSampleST>> edge_samples(E);

    // 360x360 トポロジーテーブルの構築
    std::vector<int32_t> nbr_tbl(n_sec, -1);
    std::vector<int32_t> opp_tbl(n_sec, -1);
    for (int32_t r = 0; r < static_cast<int32_t>(H); ++r) {
        for (int32_t c = 0; c < static_cast<int32_t>(W); ++c) {
            const size_t base = (static_cast<size_t>(r) * static_cast<size_t>(W) + static_cast<size_t>(c)) * 6U;
            for (int32_t d = 0; d < 6; ++d) {
                nbr_tbl[base + static_cast<size_t>(d)] =
                    hex_oddq_neighbor_index_st04(c, r, d, static_cast<int32_t>(W), static_cast<int32_t>(H));
            }
        }
    }
    for (size_t u = 0U; u < n_cells; ++u) {
        for (int32_t d = 0; d < 6; ++d) {
            const size_t v = static_cast<size_t>(nbr_tbl[u * 6U + static_cast<size_t>(d)]);
            int32_t opp = 0;
            for (int32_t od = 0; od < 6; ++od) {
                if (nbr_tbl[v * 6U + static_cast<size_t>(od)] == static_cast<int32_t>(u)) {
                    opp = od;
                    break;
                }
            }
            opp_tbl[u * 6U + static_cast<size_t>(d)] = opp;
        }
    }

    // 定数幾何テーブル (01_FB と完全一致)
    const double span_x_step = static_cast<double>(W) + (1.0 / 6.0);
    const double span_y_step = static_cast<double>(H) + 1.0;
    const double x_orig = -(1.0 / 3.0);
    const double y_orig = -1.0;
    const double hy_scale = std::sqrt(3.0) * 0.5;
    const double px_per_hx = static_cast<double>(FW) / (3.0 * span_x_step);
    const double py_per_hy = -static_cast<double>(FH) / (hy_scale * span_y_step);

    std::array<double, 6> spoke_ux{}, spoke_uy{}, cor_x{}, cor_y{};
    for (int d = 0; d < 6; ++d) {
        const double ang_s = static_cast<double>(d) * (pi_val / 3.0);
        spoke_ux[d] = std::sin(ang_s);
        spoke_uy[d] = std::cos(ang_s);
        const double ang_c = (static_cast<double>(d) + 0.5) * (pi_val / 3.0);
        cor_x[d] = std::sin(ang_c);
        cor_y[d] = std::cos(ang_c);
    }

    auto hxhy_to_uv = [&](double hx, double hy, double& out_u, double& out_v) noexcept {
        double u = (hx / 3.0 - x_orig) / span_x_step;
        u -= std::floor(u);
        const double v_bl = (hy / hy_scale - y_orig) / span_y_step;
        out_u = std::clamp(u, 0.0, 0.999999);
        out_v = std::clamp(1.0 - v_bl, 0.0, 1.0);
    };

    // 全無向セクタ境界半辺を走査 (sa < sb により二重登録を完全排除)
    for (size_t u = 0U; u < n_cells; ++u) {
        const size_t base = u * 6U;
        const int32_t r = static_cast<int32_t>(u / W);
        const int32_t c = static_cast<int32_t>(u % W);
        const double odd = ((r & 1) != 0) ? 1.0 : 0.0;
        const double cx_h = (static_cast<double>(c) + 0.5 * odd) * 3.0;
        const double cy_h = static_cast<double>(static_cast<int32_t>(H) - 1 - r) * hy_scale;

        for (int32_t s = 0; s < 6; ++s) {
            const size_t sa = base + static_cast<size_t>(s);
            const uint16_t sta = sector_states[sa];
            const int32_t d_ccw = s;
            const int32_t d_cw  = (s + 1) % 6;
            const int32_t v2 = nbr_tbl[base + static_cast<size_t>(d_ccw)];
            const int32_t o2 = opp_tbl[base + static_cast<size_t>(d_ccw)];
            const int32_t v3 = nbr_tbl[base + static_cast<size_t>(d_cw)];
            const int32_t o3 = opp_tbl[base + static_cast<size_t>(d_cw)];

            const std::array<size_t, 4> nb_secs = {{
                base + static_cast<size_t>((s + 5) % 6),
                base + static_cast<size_t>(d_cw),
                static_cast<size_t>(v2) * 6U + static_cast<size_t>((o2 + 5) % 6),
                static_cast<size_t>(v3) * 6U + static_cast<size_t>(o3)
            }};

            for (int k = 0; k < 4; ++k) {
                const size_t sb = nb_secs[k];
                if (sa >= sb) continue;
                const uint16_t stb = sector_states[sb];
                if (sta == stb || sta >= M || stb >= M) continue;

                const uint16_t lo_st = std::min(sta, stb);
                const uint16_t hi_st = std::max(sta, stb);
                const uint32_t key = (static_cast<uint32_t>(lo_st) << 16U) | static_cast<uint32_t>(hi_st);
                const auto it = edge_lookup.find(key);
                if (it == edge_lookup.end()) continue;

                double mx_rel = 0.0, my_rel = 0.0;
                double nx_h = 0.0, ny_h = 0.0;
                if (k == 0) {
                    mx_rel = 0.5 * hy_scale * spoke_ux[d_ccw];
                    my_rel = 0.5 * hy_scale * spoke_uy[d_ccw];
                    nx_h   = -spoke_uy[d_ccw];
                    ny_h   =  spoke_ux[d_ccw];
                } else if (k == 1) {
                    mx_rel = 0.5 * hy_scale * spoke_ux[d_cw];
                    my_rel = 0.5 * hy_scale * spoke_uy[d_cw];
                    nx_h   =  spoke_uy[d_cw];
                    ny_h   = -spoke_ux[d_cw];
                } else if (k == 2) {
                    mx_rel = 0.5 * (hy_scale * spoke_ux[d_ccw] + cor_x[s]);
                    my_rel = 0.5 * (hy_scale * spoke_uy[d_ccw] + cor_y[s]);
                    nx_h   = spoke_ux[d_ccw];
                    ny_h   = spoke_uy[d_ccw];
                } else {
                    mx_rel = 0.5 * (hy_scale * spoke_ux[d_cw] + cor_x[s]);
                    my_rel = 0.5 * (hy_scale * spoke_uy[d_cw] + cor_y[s]);
                    nx_h   = spoke_ux[d_cw];
                    ny_h   = spoke_uy[d_cw];
                }

                // state_a -> state_b 方向へ法線を統一
                if (sta != lo_st) {
                    nx_h = -nx_h;
                    ny_h = -ny_h;
                }

                double su = 0.0, sv = 0.0;
                hxhy_to_uv(cx_h + mx_rel, cy_h + my_rel, su, sv);

                double nx_px = nx_h * px_per_hx;
                double ny_px = ny_h * py_per_hy;
                const double nlen = std::sqrt(nx_px * nx_px + ny_px * ny_px);
                if (nlen > 1.0e-9) {
                    nx_px /= nlen;
                    ny_px /= nlen;
                } else {
                    nx_px = 1.0;
                    ny_px = 0.0;
                }

                const uint32_t px_i = std::min<uint32_t>(FW - 1U, static_cast<uint32_t>(su * FW));
                const uint32_t py_i = std::min<uint32_t>(FH - 1U, static_cast<uint32_t>(sv * FH));
                const float gr = env.c_grade_f[static_cast<size_t>(py_i) * static_cast<size_t>(FW) + static_cast<size_t>(px_i)];

                edge_samples[it->second].push_back({
                    static_cast<float>(su),
                    static_cast<float>(sv),
                    static_cast<float>(nx_px),
                    static_cast<float>(ny_px),
                    gr
                });
            }
        }
    }

    const float grade_span = std::max(0.1f, cfg.grade_max_cost - cfg.grade_flat_cost);

    for (uint32_t ei = 0U; ei < static_cast<uint32_t>(E); ++ei) {
        const StateEdgeST& ed = edges[ei];
        StatePortalSpecST& ps = out_spec.portal_specs[ei];
        ps.edge_index  = ei;
        ps.state_a     = ed.state_a;
        ps.state_b     = ed.state_b;
        ps.border_type = ed.primary_edge_type;

        const StatePrimaryEdgeType et = static_cast<StatePrimaryEdgeType>(ed.primary_edge_type);
        uint16_t pflags = 0U;
        if (et == StatePrimaryEdgeType::BLOCKED_ESCARPMENT) {
            ps.portal_kind = static_cast<uint8_t>(UrbanPortalKind::CLIFF_BLOCKED);
            pflags |= URBAN_PORTAL_FLAG_CLIFF_BLOCKED;
        } else if (et == StatePrimaryEdgeType::BRIDGE_MAJOR_RIVER ||
                   et == StatePrimaryEdgeType::BRIDGE_DEEP_VALLEY) {
            ps.portal_kind = static_cast<uint8_t>(UrbanPortalKind::RIVER_CROSSING);
            pflags |= URBAN_PORTAL_FLAG_PASSABLE | URBAN_PORTAL_FLAG_NEEDS_BRIDGE;
            if (et == StatePrimaryEdgeType::BRIDGE_DEEP_VALLEY) {
                pflags |= URBAN_PORTAL_FLAG_VALLEY_CROSSING;
            }
        } else if (et == StatePrimaryEdgeType::LAND_SEA_COAST ||
                   et == StatePrimaryEdgeType::SEA_TO_SEA) {
            ps.portal_kind = static_cast<uint8_t>(UrbanPortalKind::COASTAL_PORT);
            pflags |= URBAN_PORTAL_FLAG_NAVAL;
        } else {
            ps.portal_kind = static_cast<uint8_t>(UrbanPortalKind::LAND_ROAD);
            pflags |= URBAN_PORTAL_FLAG_PASSABLE;
        }

        if (ed.state_a < M && out_spec.state_specs[ed.state_a].portal_degree < 255U) {
            ++out_spec.state_specs[ed.state_a].portal_degree;
        }
        if (ed.state_b < M && out_spec.state_specs[ed.state_b].portal_degree < 255U) {
            ++out_spec.state_specs[ed.state_b].portal_degree;
        }

        const std::vector<PortalSampleST>& smp = edge_samples[ei];
        if (smp.empty()) {
            // 非接触諸島または極稀な特殊接点向けフォールバック
            pflags |= URBAN_PORTAL_FLAG_FALLBACK_MIDPOINT;
            ++out_spec.fallback_portal_count;
            double ua = 0.5, va = 0.5, ub = 0.5, vb = 0.5;
            if (ed.state_a < M) {
                ua = out_spec.state_specs[ed.state_a].pole_u;
                va = out_spec.state_specs[ed.state_a].pole_v;
            }
            if (ed.state_b < M) {
                ub = out_spec.state_specs[ed.state_b].pole_u;
                vb = out_spec.state_specs[ed.state_b].pole_v;
            }
            double dub = ub - ua;
            if (dub > 0.5) dub -= 1.0;
            else if (dub < -0.5) dub += 1.0;
            double mu = ua + 0.5 * dub;
            mu -= std::floor(mu);
            const double mv = 0.5 * (va + vb);
            ps.gate_u            = static_cast<float>(std::clamp(mu, 0.0, 0.999999));
            ps.gate_v            = static_cast<float>(std::clamp(mv, 0.0, 1.0));
            ps.gate_normal_angle = static_cast<float>(std::atan2(vb - va, dub * 2.0));
            ps.flags             = pflags;
            continue;
        }

        // サンプル列の周期 X アンラップ重心と最適実境界点の選出
        double s_cos = 0.0, s_sin = 0.0;
        for (const PortalSampleST& s : smp) {
            const double ang = static_cast<double>(s.u) * two_pi;
            s_cos += std::cos(ang);
            s_sin += std::sin(ang);
        }
        double u_ref = std::atan2(s_sin, s_cos) / two_pi;
        if (u_ref < 0.0) u_ref += 1.0;

        double mu = 0.0, mv = 0.0, sum_nx = 0.0, sum_ny = 0.0;
        for (const PortalSampleST& s : smp) {
            double u = static_cast<double>(s.u);
            if (u - u_ref > 0.5)       u -= 1.0;
            else if (u - u_ref < -0.5) u += 1.0;
            mu += u;
            mv += static_cast<double>(s.v);
            sum_nx += static_cast<double>(s.nx_px);
            sum_ny += static_cast<double>(s.ny_px);
        }
        const double inv_n = 1.0 / static_cast<double>(smp.size());
        mu *= inv_n;
        mv *= inv_n;

        double best_score = std::numeric_limits<double>::max();
        size_t best_idx   = 0U;
        for (size_t si = 0U; si < smp.size(); ++si) {
            const PortalSampleST& s = smp[si];
            double u = static_cast<double>(s.u);
            if (u - u_ref > 0.5)       u -= 1.0;
            else if (u - u_ref < -0.5) u += 1.0;
            const double dx_m = (u - mu) * aspect_w;
            const double dy_m = static_cast<double>(s.v) - mv;
            const double dist = std::sqrt(dx_m * dx_m + dy_m * dy_m);
            const double g_norm = static_cast<double>(std::clamp((s.grade - cfg.grade_flat_cost) / grade_span, 0.0f, 1.0f));
            const double score  = dist + static_cast<double>(cfg.portal_grade_weight) * g_norm;
            if (score < best_score) {
                best_score = score;
                best_idx   = si;
            }
        }

        ps.gate_u = smp[best_idx].u;
        ps.gate_v = smp[best_idx].v;
        if (sum_nx * sum_nx + sum_ny * sum_ny > 1.0e-6) {
            ps.gate_normal_angle = static_cast<float>(std::atan2(sum_ny, sum_nx));
        } else {
            ps.gate_normal_angle = static_cast<float>(std::atan2(smp[best_idx].ny_px, smp[best_idx].nx_px));
        }
        ps.flags = pflags;
    }

    return PASS_URBAN_SUCCESS;
}

#endif // J_SYSTEM_FB_02_FB_STATE_URBAN_SPEC_BUILDER_HPP
