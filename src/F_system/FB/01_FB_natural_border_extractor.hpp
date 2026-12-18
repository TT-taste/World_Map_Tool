// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef F_SYSTEM_FB_01_FB_NATURAL_BORDER_EXTRACTOR_HPP
#define F_SYSTEM_FB_01_FB_NATURAL_BORDER_EXTRACTOR_HPP

// ============================================================================
// F_system 自然境界線抽出機能ブロック: 01_FB_natural_border_extractor
// 仕様書: src/F_system/01_FB_docs/01_FB_natural_border_extractor.md
// 責務:
//   - 平頂 odd-q (doubled-row) 6近傍＋東西円環＋南北極点折り返し位相の厳密構築
//   - 1セル＝6凧形セクタ S_0..S_5（非六角形ピース許容）による全8種境界線の統合抽出:
//       1:LAND_SEA > 2:BIOME > 3:RADIATION > 4:MAJOR_RIVER >
//       5:DEEP_VALLEY > 6:ESCARPMENT > 7:RIDGE > 8:BOTTLENECK
//   - 深谷MSFにおける孤立ピット除外および短ヒゲ枝反復剪定
//   - 外周辺双方向対称性検証・6セクタ連結成分メトリクス集計・ニブルパック配列出力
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

struct NaturalBorderInputViewST {
    const uint8_t* biome_raw;   // planet_biome_master.bin (下位7bit=ID, Bit7=0x80放射線)
    const int16_t* elevation_m; // planet_coords.bin (生標高 m)
    const uint8_t* river_mask;  // planet_river_edges.bin (6bitエッジマスク, nullptr可)
    size_t         cell_count;  // map_width * map_height
};

inline bool fsys_build_topology_tables_01_fb(
    uint16_t width,
    uint16_t height,
    std::vector<int32_t>& out_nbr_tbl,
    std::vector<int32_t>& out_opp_tbl
) noexcept {
    if (width == 0U || height == 0U) {
        return false;
    }
    const int32_t w = static_cast<int32_t>(width);
    const int32_t h = static_cast<int32_t>(height);
    const size_t n = static_cast<size_t>(w) * static_cast<size_t>(h);

    out_nbr_tbl.assign(n * 6U, -1);
    out_opp_tbl.assign(n * 6U, -1);

    for (int32_t r = 0; r < h; ++r) {
        for (int32_t c = 0; c < w; ++c) {
            const size_t u = static_cast<size_t>(r) * static_cast<size_t>(w) + static_cast<size_t>(c);
            for (int32_t d = 0; d < 6; ++d) {
                const int32_t nb = hex_oddq_neighbor_index_st04(c, r, d, w, h);
                if (nb < 0 || static_cast<size_t>(nb) >= n) {
                    return false;
                }
                out_nbr_tbl[u * 6U + static_cast<size_t>(d)] = nb;
            }
        }
    }

    // 相手側セルからの逆方向探索 (東西円環＋極点折り返し行 r=0, H-1 でも厳密に双方向一致)
    for (size_t u = 0; u < n; ++u) {
        for (int32_t d = 0; d < 6; ++d) {
            const size_t v = static_cast<size_t>(out_nbr_tbl[u * 6U + static_cast<size_t>(d)]);
            int32_t opp = -1;
            for (int32_t od = 0; od < 6; ++od) {
                if (out_nbr_tbl[v * 6U + static_cast<size_t>(od)] == static_cast<int32_t>(u)) {
                    opp = od;
                    break;
                }
            }
            if (opp < 0) {
                return false;
            }
            out_opp_tbl[u * 6U + static_cast<size_t>(d)] = opp;
        }
    }
    return true;
}

inline void fsys_set_outer_edge_01_fb(
    std::vector<uint8_t>& outer_edge,
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<int32_t>& opp_tbl,
    size_t u,
    int32_t d,
    BorderEdgeType btype
) noexcept {
    const uint8_t bt = static_cast<uint8_t>(btype);
    const size_t idx_u = u * 6U + static_cast<size_t>(d);
    if (outer_edge[idx_u] == 0U || bt < outer_edge[idx_u]) {
        outer_edge[idx_u] = bt;
    }
    const size_t v = static_cast<size_t>(nbr_tbl[idx_u]);
    const int32_t od = opp_tbl[idx_u];
    const size_t idx_v = v * 6U + static_cast<size_t>(od);
    if (outer_edge[idx_v] == 0U || bt < outer_edge[idx_v]) {
        outer_edge[idx_v] = bt;
    }
}

inline void fsys_set_inner_spoke_01_fb(
    std::vector<uint8_t>& inner_spoke,
    size_t u,
    int32_t d,
    BorderEdgeType btype
) noexcept {
    const uint8_t bt = static_cast<uint8_t>(btype);
    const size_t idx_u = u * 6U + static_cast<size_t>(d);
    if (inner_spoke[idx_u] == 0U || bt < inner_spoke[idx_u]) {
        inner_spoke[idx_u] = bt;
    }
}

inline void fsys_compute_topo_indices_01_fb(
    size_t n,
    const int16_t* elev,
    const std::vector<int32_t>& nbr_tbl,
    std::vector<double>& out_tpi1,
    std::vector<double>& out_tpi2,
    std::vector<double>& out_opp_wall,
    std::vector<double>& out_opp_drop
) {
    out_tpi1.assign(n, 0.0);
    out_tpi2.assign(n, 0.0);
    out_opp_wall.assign(n, 0.0);
    out_opp_drop.assign(n, 0.0);

    std::vector<uint32_t> stamp(n, 0U);
    uint32_t cur_stamp = 0U;
    std::array<int32_t, 24> ring2_buf{};

    for (size_t u = 0; u < n; ++u) {
        const double eu = static_cast<double>(elev[u]);
        double ne[6]{};
        double sum1 = 0.0;
        for (int32_t d = 0; d < 6; ++d) {
            const size_t v = static_cast<size_t>(nbr_tbl[u * 6U + static_cast<size_t>(d)]);
            ne[d] = static_cast<double>(elev[v]);
            sum1 += ne[d];
        }
        out_tpi1[u] = eu - (sum1 / 6.0);

        double ow = -1.0e18;
        double od = -1.0e18;
        for (int32_t d = 0; d < 3; ++d) {
            ow = std::max(ow, std::min(ne[d], ne[d + 3]) - eu);
            od = std::max(od, eu - std::max(ne[d], ne[d + 3]));
        }
        out_opp_wall[u] = ow;
        out_opp_drop[u] = od;

        ++cur_stamp;
        if (cur_stamp == 0U) {
            std::fill(stamp.begin(), stamp.end(), 0U);
            cur_stamp = 1U;
        }
        stamp[u] = cur_stamp;
        size_t r2_cnt = 0U;
        for (int32_t d = 0; d < 6; ++d) {
            const size_t v = static_cast<size_t>(nbr_tbl[u * 6U + static_cast<size_t>(d)]);
            if (stamp[v] != cur_stamp) {
                stamp[v] = cur_stamp;
                ring2_buf[r2_cnt++] = static_cast<int32_t>(v);
            }
            for (int32_t d2 = 0; d2 < 6; ++d2) {
                const size_t w2 = static_cast<size_t>(nbr_tbl[v * 6U + static_cast<size_t>(d2)]);
                if (stamp[w2] != cur_stamp) {
                    stamp[w2] = cur_stamp;
                    if (r2_cnt < ring2_buf.size()) {
                        ring2_buf[r2_cnt++] = static_cast<int32_t>(w2);
                    }
                }
            }
        }
        double sum2 = 0.0;
        for (size_t k = 0; k < r2_cnt; ++k) {
            sum2 += static_cast<double>(elev[ring2_buf[k]]);
        }
        out_tpi2[u] = (r2_cnt > 0U) ? (eu - (sum2 / static_cast<double>(r2_cnt))) : 0.0;
    }
}

inline void fsys_extract_major_rivers_01_fb(
    size_t n,
    const NaturalBorderConfigST& cfg,
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<int32_t>& opp_tbl,
    const std::vector<uint8_t>& biome,
    const std::vector<uint8_t>& is_ocean,
    const int16_t* elev,
    const uint8_t* rmask,
    std::vector<uint8_t>& out_is_major_river,
    std::vector<uint8_t>& inner_spoke,
    NaturalBorderMetricsST& metrics
) {
    out_is_major_river.assign(n, 0U);
    if (cfg.flag_enable_major_river == 0U || cfg.flag_has_rivers == 0U || rmask == nullptr) {
        return;
    }

    std::vector<uint32_t> riv_cells;
    for (size_t u = 0; u < n; ++u) {
        if (rmask[u] != 0U) {
            riv_cells.push_back(static_cast<uint32_t>(u));
        }
    }
    if (riv_cells.empty()) {
        return;
    }

    std::sort(riv_cells.begin(), riv_cells.end(), [elev](uint32_t a, uint32_t b) {
        if (elev[a] != elev[b]) {
            return elev[a] < elev[b];
        }
        return a < b;
    });

    std::vector<uint8_t> vis(n, 0U);
    std::vector<int32_t> downstream(n, -1);
    std::vector<int32_t> parent_cnt(n, 0);
    std::vector<int32_t> dist_map(n, -1);

    struct RivPqItem {
        int32_t dh;
        int16_t elev;
        uint32_t cell;
        bool operator>(const RivPqItem& o) const noexcept {
            if (dh != o.dh) return dh > o.dh;
            if (elev != o.elev) return elev > o.elev;
            return cell > o.cell;
        }
    };

    std::vector<uint32_t> comp;
    std::vector<uint32_t> sinks;
    std::queue<uint32_t> bfs_q;

    for (uint32_t seed_u : riv_cells) {
        if (vis[seed_u] != 0U) {
            continue;
        }
        comp.clear();
        sinks.clear();
        vis[seed_u] = 1U;
        bfs_q.push(seed_u);

        while (!bfs_q.empty()) {
            const uint32_t cur = bfs_q.front();
            bfs_q.pop();
            comp.push_back(cur);
            const uint8_t m = rmask[cur];
            bool touches_sea = false;
            for (int32_t d = 0; d < 6; ++d) {
                const uint32_t nb = static_cast<uint32_t>(nbr_tbl[static_cast<size_t>(cur) * 6U + static_cast<size_t>(d)]);
                if (elev[nb] <= cfg.sea_level_m || is_ocean[nb] != 0U) {
                    touches_sea = true;
                }
                if (((m >> static_cast<unsigned>(d)) & 1U) != 0U && rmask[nb] != 0U && vis[nb] == 0U) {
                    vis[nb] = 1U;
                    bfs_q.push(nb);
                }
            }
            if (touches_sea) {
                sinks.push_back(cur);
            }
        }

        if (sinks.empty()) {
            uint32_t best = comp[0];
            for (uint32_t x : comp) {
                if (elev[x] < elev[best] || (elev[x] == elev[best] && x < best)) {
                    best = x;
                }
            }
            sinks.push_back(best);
        } else {
            std::sort(sinks.begin(), sinks.end());
        }

        std::priority_queue<RivPqItem, std::vector<RivPqItem>, std::greater<RivPqItem>> pq;
        for (uint32_t s : sinks) {
            dist_map[s] = 0;
            downstream[s] = -1;
            pq.push(RivPqItem{0, elev[s], s});
        }

        while (!pq.empty()) {
            const RivPqItem top = pq.top();
            pq.pop();
            if (top.dh != dist_map[top.cell]) {
                continue;
            }
            const uint32_t cur = top.cell;
            const uint8_t m = rmask[cur];
            for (int32_t d = 0; d < 6; ++d) {
                if (((m >> static_cast<unsigned>(d)) & 1U) == 0U) {
                    continue;
                }
                const uint32_t v = static_cast<uint32_t>(nbr_tbl[static_cast<size_t>(cur) * 6U + static_cast<size_t>(d)]);
                if (rmask[v] != 0U && dist_map[v] < 0) {
                    dist_map[v] = top.dh + 1;
                    downstream[v] = static_cast<int32_t>(cur);
                    ++parent_cnt[cur];
                    pq.push(RivPqItem{top.dh + 1, elev[v], v});
                }
            }
        }
    }

    // 上流集水数 & Strahler 次数算出
    std::vector<uint32_t> riv_acc(n, 0U);
    std::vector<uint8_t> strahler(n, 0U);
    std::vector<uint8_t> max_child_s(n, 0U);
    std::vector<uint8_t> max_child_cnt(n, 0U);
    std::vector<int32_t> indeg = parent_cnt;

    std::queue<uint32_t> topo_q;
    for (uint32_t u : riv_cells) {
        if (indeg[u] == 0) {
            topo_q.push(u);
        }
    }
    while (!topo_q.empty()) {
        const uint32_t u = topo_q.front();
        topo_q.pop();
        if (parent_cnt[u] == 0) {
            riv_acc[u] = 1U;
            strahler[u] = 1U;
        } else {
            riv_acc[u] += 1U;
            const uint8_t mx = max_child_s[u];
            strahler[u] = (max_child_cnt[u] >= 2U) ? static_cast<uint8_t>(mx + 1U) : mx;
        }

        const int32_t ds = downstream[u];
        if (ds >= 0) {
            const size_t dsu = static_cast<size_t>(ds);
            riv_acc[dsu] += riv_acc[u];
            const uint8_t su = strahler[u];
            if (su > max_child_s[dsu]) {
                max_child_s[dsu] = su;
                max_child_cnt[dsu] = 1U;
            } else if (su == max_child_s[dsu]) {
                ++max_child_cnt[dsu];
            }
            if (--indeg[dsu] == 0) {
                topo_q.push(static_cast<uint32_t>(dsu));
            }
        }
    }

    // 本流大河抽出 + 河口まで伝播
    for (uint32_t u : riv_cells) {
        if (riv_acc[u] >= cfg.major_river_min_accum || strahler[u] >= cfg.major_river_min_strahler) {
            int32_t cur = static_cast<int32_t>(u);
            while (cur >= 0 && out_is_major_river[cur] == 0U) {
                out_is_major_river[cur] = 1U;
                cur = downstream[cur];
            }
        }
    }

    uint32_t link_cnt = 0U;
    uint32_t mouth_cnt = 0U;
    for (uint32_t u : riv_cells) {
        if (out_is_major_river[u] == 0U || is_ocean[u] != 0U) {
            continue;
        }
        const int32_t ds = downstream[u];
        if (ds >= 0 && out_is_major_river[static_cast<size_t>(ds)] != 0U) {
            int32_t d_out = -1;
            for (int32_t d = 0; d < 6; ++d) {
                if (nbr_tbl[static_cast<size_t>(u) * 6U + static_cast<size_t>(d)] == ds) {
                    d_out = d;
                    break;
                }
            }
            if (d_out >= 0) {
                fsys_set_inner_spoke_01_fb(inner_spoke, u, d_out, BorderEdgeType::MAJOR_RIVER);
                if (is_ocean[static_cast<size_t>(ds)] == 0U) {
                    const int32_t opp = opp_tbl[static_cast<size_t>(u) * 6U + static_cast<size_t>(d_out)];
                    fsys_set_inner_spoke_01_fb(inner_spoke, static_cast<size_t>(ds), opp, BorderEdgeType::MAJOR_RIVER);
                }
                ++link_cnt;
            }
        } else {
            int32_t ref_in = 0;
            bool found_in = false;
            for (int32_t d = 0; d < 6; ++d) {
                const int32_t nb = nbr_tbl[static_cast<size_t>(u) * 6U + static_cast<size_t>(d)];
                if (out_is_major_river[nb] != 0U && downstream[nb] == static_cast<int32_t>(u)) {
                    ref_in = d;
                    found_in = true;
                    break;
                }
            }
            (void)found_in;
            int32_t best_d = -1;
            int32_t best_ang = 999;
            int16_t best_elev = std::numeric_limits<int16_t>::max();
            for (int32_t d = 0; d < 6; ++d) {
                const size_t nb = static_cast<size_t>(nbr_tbl[static_cast<size_t>(u) * 6U + static_cast<size_t>(d)]);
                if (is_ocean[nb] != 0U || elev[nb] <= cfg.sea_level_m) {
                    const int32_t ang = (d - ref_in + 9) % 6;
                    if (best_d < 0 || ang < best_ang || (ang == best_ang && elev[nb] < best_elev)) {
                        best_d = d;
                        best_ang = ang;
                        best_elev = elev[nb];
                    }
                }
            }
            if (best_d >= 0) {
                fsys_set_inner_spoke_01_fb(inner_spoke, u, best_d, BorderEdgeType::MAJOR_RIVER);
                ++mouth_cnt;
            }
        }
    }
    (void)mouth_cnt;
    (void)biome;
    metrics.count_major_river_links = link_cnt;
}

inline void fsys_extract_deep_valleys_01_fb(
    size_t n,
    const NaturalBorderConfigST& cfg,
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<int32_t>& opp_tbl,
    const std::vector<uint8_t>& biome,
    const int16_t* elev,
    const std::vector<double>& tpi1,
    const std::vector<double>& tpi2,
    const std::vector<double>& opp_wall,
    const std::vector<uint8_t>& outer_edge,
    const std::vector<uint8_t>& is_major_river,
    std::vector<uint8_t>& inner_spoke,
    NaturalBorderMetricsST& metrics
) {
    if (cfg.flag_enable_deep_valley == 0U) {
        return;
    }

    std::vector<uint8_t> v_mask(n, 0U);
    for (size_t u = 0; u < n; ++u) {
        const uint8_t bu = biome[u];
        if (test_biome_mask_bit_st06(cfg.valley_exclude_mask_lo, cfg.valley_exclude_mask_hi, bu)) {
            continue;
        }
        int32_t dz_in = std::numeric_limits<int32_t>::min();
        for (int32_t d = 0; d < 6; ++d) {
            const size_t nb = static_cast<size_t>(nbr_tbl[u * 6U + static_cast<size_t>(d)]);
            if (biome[nb] == bu) {
                dz_in = std::max(dz_in, static_cast<int32_t>(elev[nb]) - static_cast<int32_t>(elev[u]));
            }
        }
        if (dz_in < static_cast<int32_t>(cfg.valley_min_drop_m)) {
            continue;
        }
        const bool is_concave =
            (opp_wall[u] >= static_cast<double>(cfg.valley_opp_wall_min_m)) ||
            (tpi1[u] <= static_cast<double>(cfg.valley_tpi1_max_m) &&
             tpi2[u] <= static_cast<double>(cfg.valley_tpi2_max_m));
        if (is_concave) {
            v_mask[u] = 1U;
        }
    }

    std::vector<uint8_t> vis(n, 0U);
    std::vector<int32_t> local_idx(n, -1);
    std::vector<uint32_t> nodes;
    std::queue<uint32_t> q;

    struct MsfEdge {
        double weight;
        uint32_t lu;
        uint32_t lv;
        uint32_t u;
        uint32_t v;
        int32_t dir_uv;
        uint8_t alive;
    };

    uint32_t discarded_pits = 0U;
    uint32_t pruned_whiskers = 0U;
    uint32_t total_links = 0U;

    for (size_t seed = 0; seed < n; ++seed) {
        if (v_mask[seed] == 0U || vis[seed] != 0U) {
            continue;
        }
        const uint8_t b0 = biome[seed];
        nodes.clear();
        vis[seed] = 1U;
        q.push(static_cast<uint32_t>(seed));
        while (!q.empty()) {
            const uint32_t cur = q.front();
            q.pop();
            nodes.push_back(cur);
            for (int32_t d = 0; d < 6; ++d) {
                const uint32_t nb = static_cast<uint32_t>(nbr_tbl[static_cast<size_t>(cur) * 6U + static_cast<size_t>(d)]);
                if (v_mask[nb] != 0U && vis[nb] == 0U && biome[nb] == b0) {
                    vis[nb] = 1U;
                    q.push(nb);
                }
            }
        }

        if (nodes.size() < static_cast<size_t>(cfg.valley_min_cluster_cells)) {
            ++discarded_pits;
            continue;
        }

        std::sort(nodes.begin(), nodes.end());
        const uint32_t k_nodes = static_cast<uint32_t>(nodes.size());
        for (uint32_t li = 0U; li < k_nodes; ++li) {
            local_idx[nodes[li]] = static_cast<int32_t>(li);
        }

        // Kruskal MSF 候補辺構築
        std::vector<MsfEdge> cand_edges;
        for (uint32_t li = 0U; li < k_nodes; ++li) {
            const uint32_t u = nodes[li];
            for (int32_t d = 0; d < 6; ++d) {
                const uint32_t v = static_cast<uint32_t>(nbr_tbl[static_cast<size_t>(u) * 6U + static_cast<size_t>(d)]);
                if (local_idx[v] >= 0 && u < v) {
                    const double w = static_cast<double>(elev[u]) + static_cast<double>(elev[v]) -
                                     static_cast<double>(cfg.valley_msf_opp_wall_weight) * (opp_wall[u] + opp_wall[v]);
                    cand_edges.push_back(MsfEdge{w, li, static_cast<uint32_t>(local_idx[v]), u, v, d, 0U});
                }
            }
        }
        std::sort(cand_edges.begin(), cand_edges.end(), [](const MsfEdge& a, const MsfEdge& b) {
            if (a.weight != b.weight) return a.weight < b.weight;
            if (a.u != b.u) return a.u < b.u;
            return a.v < b.v;
        });

        std::vector<uint32_t> dsu_par(k_nodes);
        for (uint32_t li = 0U; li < k_nodes; ++li) {
            dsu_par[li] = li;
        }
        auto find_root = [&dsu_par](uint32_t x) {
            while (dsu_par[x] != x) {
                dsu_par[x] = dsu_par[dsu_par[x]];
                x = dsu_par[x];
            }
            return x;
        };

        std::vector<MsfEdge> tree_edges;
        tree_edges.reserve(k_nodes);
        for (const MsfEdge& ce : cand_edges) {
            const uint32_t ru = find_root(ce.lu);
            const uint32_t rv = find_root(ce.lv);
            if (ru != rv) {
                dsu_par[ru] = rv;
                MsfEdge te = ce;
                te.alive = 1U;
                tree_edges.push_back(te);
            }
        }

        // ピン止め判定: バイオーム境界または同種大河に接するノードは剪定対象外
        std::vector<uint8_t> pinned(k_nodes, 0U);
        for (uint32_t li = 0U; li < k_nodes; ++li) {
            const uint32_t u = nodes[li];
            if (is_major_river[u] != 0U) {
                pinned[li] = 1U;
                continue;
            }
            for (int32_t d = 0; d < 6; ++d) {
                const size_t idx_ud = static_cast<size_t>(u) * 6U + static_cast<size_t>(d);
                const uint8_t oe = outer_edge[idx_ud];
                const uint32_t nb = static_cast<uint32_t>(nbr_tbl[idx_ud]);
                if (oe == static_cast<uint8_t>(BorderEdgeType::LAND_SEA) ||
                    oe == static_cast<uint8_t>(BorderEdgeType::BIOME) ||
                    (is_major_river[nb] != 0U && biome[nb] == b0)) {
                    pinned[li] = 1U;
                    break;
                }
            }
        }

        // 短ヒゲ枝反復剪定 (長さ 1 .. valley_whisker_max_len 以下の行き止まり枝を除去)
        std::vector<std::vector<std::pair<uint32_t, uint32_t>>> adj_t(k_nodes);
        std::vector<uint32_t> deg(k_nodes, 0U);
        for (uint32_t ei = 0U; ei < static_cast<uint32_t>(tree_edges.size()); ++ei) {
            const uint32_t a = tree_edges[ei].lu;
            const uint32_t b = tree_edges[ei].lv;
            adj_t[a].push_back({b, ei});
            adj_t[b].push_back({a, ei});
            ++deg[a];
            ++deg[b];
        }

        const uint8_t max_whisker = cfg.valley_whisker_max_len;
        if (max_whisker > 0U) {
            for (uint8_t target_len = 1U; target_len <= max_whisker; ++target_len) {
                bool changed = true;
                while (changed) {
                    changed = false;
                    for (uint32_t leaf = 0U; leaf < k_nodes; ++leaf) {
                        if (deg[leaf] != 1U || pinned[leaf] != 0U) {
                            continue;
                        }
                        uint32_t cur = leaf;
                        uint32_t prev = std::numeric_limits<uint32_t>::max();
                        std::vector<uint32_t> twig_edges;
                        bool aborted = false;

                        while (twig_edges.size() <= static_cast<size_t>(target_len)) {
                            uint32_t next_node = std::numeric_limits<uint32_t>::max();
                            uint32_t next_ei = std::numeric_limits<uint32_t>::max();
                            for (const auto& [nb_l, ei] : adj_t[cur]) {
                                if (tree_edges[ei].alive != 0U && nb_l != prev) {
                                    next_node = nb_l;
                                    next_ei = ei;
                                    break;
                                }
                            }
                            if (next_node == std::numeric_limits<uint32_t>::max()) {
                                aborted = true;
                                break;
                            }
                            twig_edges.push_back(next_ei);
                            if (deg[next_node] >= 3U) {
                                // 分岐点 J (deg >= 3) に到達 -> target_len 以下なら剪定
                                if (twig_edges.size() <= static_cast<size_t>(target_len)) {
                                    for (uint32_t pei : twig_edges) {
                                        if (tree_edges[pei].alive != 0U) {
                                            tree_edges[pei].alive = 0U;
                                            --deg[tree_edges[pei].lu];
                                            --deg[tree_edges[pei].lv];
                                            ++pruned_whiskers;
                                        }
                                    }
                                    changed = true;
                                }
                                break;
                            }
                            if (deg[next_node] != 2U || pinned[next_node] != 0U) {
                                aborted = true;
                                break;
                            }
                            prev = cur;
                            cur = next_node;
                        }
                        (void)aborted;
                    }
                }
            }
        }

        // 剪定後に残ったノード集合 & 次数を再計算し、スポークへ反映
        std::vector<uint8_t> node_active(k_nodes, 0U);
        std::fill(deg.begin(), deg.end(), 0U);
        for (const MsfEdge& te : tree_edges) {
            if (te.alive == 0U) {
                continue;
            }
            const int32_t od = opp_tbl[static_cast<size_t>(te.u) * 6U + static_cast<size_t>(te.dir_uv)];
            fsys_set_inner_spoke_01_fb(inner_spoke, te.u, te.dir_uv, BorderEdgeType::DEEP_VALLEY);
            fsys_set_inner_spoke_01_fb(inner_spoke, te.v, od, BorderEdgeType::DEEP_VALLEY);
            node_active[te.lu] = 1U;
            node_active[te.lv] = 1U;
            ++deg[te.lu];
            ++deg[te.lv];
            ++total_links;
        }

        // 生き残った端点 (deg == 1) を近傍バイオーム境界または大河中心へアンカー接続
        for (uint32_t li = 0U; li < k_nodes; ++li) {
            if (node_active[li] == 0U || deg[li] > 1U) {
                continue;
            }
            const uint32_t u = nodes[li];
            int32_t best_d = -1;
            int32_t best_pri = 99;
            int16_t best_elev = std::numeric_limits<int16_t>::max();
            bool best_is_riv = false;
            uint32_t best_v = 0U;

            for (int32_t d = 0; d < 6; ++d) {
                const size_t idx_ud = static_cast<size_t>(u) * 6U + static_cast<size_t>(d);
                const uint32_t v = static_cast<uint32_t>(nbr_tbl[idx_ud]);
                const uint8_t oe = outer_edge[idx_ud];
                const bool is_bio_edge =
                    (oe == static_cast<uint8_t>(BorderEdgeType::LAND_SEA) ||
                     oe == static_cast<uint8_t>(BorderEdgeType::BIOME));
                const bool is_riv_nb = (is_major_river[v] != 0U) && (biome[v] == b0);
                if (is_bio_edge || is_riv_nb) {
                    const int32_t pri = is_riv_nb ? 0 : 1;
                    if (best_d < 0 || pri < best_pri || (pri == best_pri && elev[v] < best_elev)) {
                        best_d = d;
                        best_pri = pri;
                        best_elev = elev[v];
                        best_is_riv = is_riv_nb;
                        best_v = v;
                    }
                }
            }
            if (best_d >= 0) {
                fsys_set_inner_spoke_01_fb(inner_spoke, u, best_d, BorderEdgeType::DEEP_VALLEY);
                if (best_is_riv) {
                    const int32_t od = opp_tbl[static_cast<size_t>(u) * 6U + static_cast<size_t>(best_d)];
                    fsys_set_inner_spoke_01_fb(inner_spoke, best_v, od, BorderEdgeType::DEEP_VALLEY);
                }
            }
        }

        for (uint32_t u : nodes) {
            local_idx[u] = -1;
        }
    }

    metrics.count_valley_pits_discarded = discarded_pits;
    metrics.count_valley_whiskers_pruned = pruned_whiskers;
    metrics.count_deep_valley_links = total_links;
}

inline void fsys_extract_escarpments_01_fb(
    size_t n,
    const NaturalBorderConfigST& cfg,
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<int32_t>& opp_tbl,
    const std::vector<uint8_t>& biome,
    const int16_t* elev,
    const std::vector<double>& tpi1,
    const std::vector<double>& opp_wall,
    std::vector<uint8_t>& outer_edge
) {
    if (cfg.flag_enable_escarpment == 0U) {
        return;
    }
    const double back_ratio = static_cast<double>(cfg.escarpment_back_slope_ratio);
    for (size_t u = 0; u < n; ++u) {
        const uint8_t bu = biome[u];
        if (test_biome_mask_bit_st06(cfg.valley_exclude_mask_lo, cfg.valley_exclude_mask_hi, bu)) {
            continue;
        }
        for (int32_t d = 0; d < 6; ++d) {
            const size_t idx_ud = u * 6U + static_cast<size_t>(d);
            const size_t v = static_cast<size_t>(nbr_tbl[idx_ud]);
            if (u >= v || biome[v] != bu) {
                continue;
            }
            const bool u_is_hi = (elev[u] >= elev[v]);
            const size_t hi = u_is_hi ? u : v;
            const size_t lo = u_is_hi ? v : u;
            const int32_t d_hl = u_is_hi ? d : opp_tbl[idx_ud];
            const int32_t dz = static_cast<int32_t>(elev[hi]) - static_cast<int32_t>(elev[lo]);
            if (dz < static_cast<int32_t>(cfg.escarpment_min_drop_m) ||
                opp_wall[lo] >= static_cast<double>(cfg.valley_opp_wall_min_m)) {
                continue;
            }
            const int32_t d_back = (d_hl + 3) % 6;
            const int32_t e_back = static_cast<int32_t>(elev[nbr_tbl[hi * 6U + static_cast<size_t>(d_back)]]);
            const int32_t e_far  = static_cast<int32_t>(elev[nbr_tbl[lo * 6U + static_cast<size_t>(d_hl)]]);
            const double flat_lim = back_ratio * static_cast<double>(dz);
            if (static_cast<double>(e_back - static_cast<int32_t>(elev[hi])) <= flat_lim &&
                static_cast<double>(static_cast<int32_t>(elev[lo]) - e_far) <= flat_lim &&
                tpi1[hi] >= static_cast<double>(cfg.escarpment_tpi1_shoulder_m) &&
                tpi1[lo] <= static_cast<double>(cfg.escarpment_tpi1_foot_m)) {
                fsys_set_outer_edge_01_fb(outer_edge, nbr_tbl, opp_tbl, u, d, BorderEdgeType::ESCARPMENT);
            }
        }
    }
}

inline void fsys_extract_watershed_ridges_01_fb(
    size_t n,
    const NaturalBorderConfigST& cfg,
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<int32_t>& opp_tbl,
    const std::vector<uint8_t>& biome,
    const int16_t* elev,
    const std::vector<double>& tpi1,
    const std::vector<double>& opp_drop,
    std::vector<uint8_t>& outer_edge,
    NaturalBorderMetricsST& metrics
) {
    if (cfg.flag_enable_ridge == 0U) {
        return;
    }

    std::vector<uint8_t> sink_mask(n, 0U);
    for (size_t u = 0; u < n; ++u) {
        if (test_biome_mask_bit_st06(cfg.sink_biome_mask_lo, cfg.sink_biome_mask_hi, biome[u])) {
            sink_mask[u] = 1U;
        }
    }

    std::vector<int32_t> s_comp(n, -1);
    int32_t scid = 0;
    std::queue<uint32_t> sq;
    for (size_t s = 0; s < n; ++s) {
        if (sink_mask[s] == 0U || s_comp[s] >= 0) {
            continue;
        }
        s_comp[s] = scid;
        sq.push(static_cast<uint32_t>(s));
        while (!sq.empty()) {
            const uint32_t cur = sq.front();
            sq.pop();
            for (int32_t d = 0; d < 6; ++d) {
                const size_t nb = static_cast<size_t>(nbr_tbl[static_cast<size_t>(cur) * 6U + static_cast<size_t>(d)]);
                if (sink_mask[nb] != 0U && s_comp[nb] < 0) {
                    s_comp[nb] = scid;
                    sq.push(static_cast<uint32_t>(nb));
                }
            }
        }
        ++scid;
    }
    if (scid == 0) {
        return;
    }

    const bool use_outlet_cell = (static_cast<uint32_t>(scid) <= cfg.ridge_outlet_mode_max_sinks);

    struct PfNode {
        double ez;
        uint32_t cell;
        bool operator>(const PfNode& o) const noexcept {
            if (ez != o.ez) return ez > o.ez;
            return cell > o.cell;
        }
    };

    std::vector<uint8_t> visited = sink_mask;
    std::vector<int32_t> down(n, -1);
    std::vector<uint32_t> order;
    order.reserve(n);
    std::priority_queue<PfNode, std::vector<PfNode>, std::greater<PfNode>> pq;

    for (size_t c = 0; c < n; ++c) {
        if (sink_mask[c] != 0U) {
            continue;
        }
        bool touches_sink = false;
        for (int32_t d = 0; d < 6; ++d) {
            if (sink_mask[static_cast<size_t>(nbr_tbl[c * 6U + static_cast<size_t>(d)])] != 0U) {
                touches_sink = true;
                break;
            }
        }
        if (touches_sink) {
            visited[c] = 1U;
            pq.push(PfNode{static_cast<double>(elev[c]), static_cast<uint32_t>(c)});
        }
    }

    while (!pq.empty()) {
        const PfNode top = pq.top();
        pq.pop();
        const uint32_t u = top.cell;
        order.push_back(u);
        for (int32_t d = 0; d < 6; ++d) {
            const uint32_t v = static_cast<uint32_t>(nbr_tbl[static_cast<size_t>(u) * 6U + static_cast<size_t>(d)]);
            if (visited[v] == 0U) {
                visited[v] = 1U;
                down[v] = static_cast<int32_t>(u);
                pq.push(PfNode{std::max(static_cast<double>(elev[v]), top.ez + 1.0e-3), v});
            }
        }
    }

    std::vector<int32_t> basin(n, -1);
    const size_t num_basin_slots = use_outlet_cell ? n : static_cast<size_t>(scid);
    std::vector<uint32_t> bsz(num_basin_slots, 0U);

    for (uint32_t u : order) {
        const int32_t du = down[u];
        if (du < 0) {
            if (use_outlet_cell) {
                basin[u] = static_cast<int32_t>(u);
            } else {
                int32_t sc_found = -1;
                for (int32_t d = 0; d < 6; ++d) {
                    const size_t nb = static_cast<size_t>(nbr_tbl[static_cast<size_t>(u) * 6U + static_cast<size_t>(d)]);
                    if (sink_mask[nb] != 0U) {
                        sc_found = s_comp[nb];
                        break;
                    }
                }
                basin[u] = sc_found;
            }
        } else {
            basin[u] = basin[static_cast<size_t>(du)];
        }
        if (basin[u] >= 0) {
            ++bsz[static_cast<size_t>(basin[u])];
        }
    }

    uint32_t major_basin_cnt = 0U;
    for (uint32_t sz : bsz) {
        if (sz >= cfg.ridge_min_basin_cells) {
            ++major_basin_cnt;
        }
    }
    metrics.count_ridge_major_basins = major_basin_cnt;

    const double drop_min = static_cast<double>(cfg.ridge_opp_drop_min_m);
    const double tpi_min = static_cast<double>(cfg.ridge_tpi1_min_m);

    for (size_t u = 0; u < n; ++u) {
        const uint8_t bu = biome[u];
        if (!test_biome_mask_bit_st06(cfg.ridge_biome_mask_lo, cfg.ridge_biome_mask_hi, bu)) {
            continue;
        }
        const int32_t bas_u = basin[u];
        if (bas_u < 0 || bsz[static_cast<size_t>(bas_u)] < cfg.ridge_min_basin_cells) {
            continue;
        }
        const bool ridge_u = (opp_drop[u] >= drop_min && tpi1[u] >= tpi_min);
        for (int32_t d = 0; d < 6; ++d) {
            const size_t v = static_cast<size_t>(nbr_tbl[u * 6U + static_cast<size_t>(d)]);
            if (u >= v || biome[v] != bu) {
                continue;
            }
            const int32_t bas_v = basin[v];
            if (bas_v < 0 || bsz[static_cast<size_t>(bas_v)] < cfg.ridge_min_basin_cells || bas_u == bas_v) {
                continue;
            }
            const bool ridge_v = (opp_drop[v] >= drop_min && tpi1[v] >= tpi_min);
            if ((ridge_u || ridge_v) && std::max(elev[u], elev[v]) >= cfg.ridge_min_elev_m) {
                fsys_set_outer_edge_01_fb(outer_edge, nbr_tbl, opp_tbl, u, d, BorderEdgeType::RIDGE);
            }
        }
    }
}

inline bool fsys_is_local_pinch_pair_01_fb(
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<int32_t>& local_idx,
    uint32_t u,
    uint32_t v
) noexcept {
    int32_t du = -1;
    int32_t dv = -1;
    for (int32_t d = 0; d < 6; ++d) {
        if (nbr_tbl[static_cast<size_t>(u) * 6U + static_cast<size_t>(d)] == static_cast<int32_t>(v)) {
            du = d;
            break;
        }
    }
    for (int32_t d = 0; d < 6; ++d) {
        if (nbr_tbl[static_cast<size_t>(v) * 6U + static_cast<size_t>(d)] == static_cast<int32_t>(u)) {
            dv = d;
            break;
        }
    }
    if (du < 0 || dv < 0) {
        return false;
    }

    const int32_t ring[8] = {
        nbr_tbl[static_cast<size_t>(u) * 6U + static_cast<size_t>((du + 1) % 6)],
        nbr_tbl[static_cast<size_t>(u) * 6U + static_cast<size_t>((du + 2) % 6)],
        nbr_tbl[static_cast<size_t>(u) * 6U + static_cast<size_t>((du + 3) % 6)],
        nbr_tbl[static_cast<size_t>(u) * 6U + static_cast<size_t>((du + 4) % 6)],
        nbr_tbl[static_cast<size_t>(u) * 6U + static_cast<size_t>((du + 5) % 6)],
        nbr_tbl[static_cast<size_t>(v) * 6U + static_cast<size_t>((dv + 2) % 6)],
        nbr_tbl[static_cast<size_t>(v) * 6U + static_cast<size_t>((dv + 3) % 6)],
        nbr_tbl[static_cast<size_t>(v) * 6U + static_cast<size_t>((dv + 4) % 6)]
    };

    int32_t transitions = 0;
    for (int32_t i = 0; i < 8; ++i) {
        const bool in_cur = (local_idx[static_cast<size_t>(ring[i])] >= 0);
        const bool in_nxt = (local_idx[static_cast<size_t>(ring[(i + 1) % 8])] >= 0);
        if (in_cur && !in_nxt) {
            ++transitions;
        }
    }
    return (transitions >= 2);
}

inline void fsys_extract_bottlenecks_01_fb(
    size_t n,
    const NaturalBorderConfigST& cfg,
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<int32_t>& opp_tbl,
    const std::vector<uint8_t>& biome,
    std::vector<uint8_t>& outer_edge,
    NaturalBorderMetricsST& metrics
) {
    if (cfg.flag_enable_bottleneck == 0U) {
        return;
    }
    const uint32_t min_half = std::max<uint32_t>(1U, cfg.bottleneck_min_half_cells);

    std::vector<int32_t> comp_id(n, -1);
    std::vector<int32_t> local_idx(n, -1);
    std::vector<uint32_t> bfs_stamp(n, 0U);
    uint32_t stamp_val = 0U;

    uint32_t w1_necks = 0U;
    uint32_t w2_necks = 0U;

    for (uint8_t b_id = 0U; b_id < 128U; ++b_id) {
        if (!test_biome_mask_bit_st06(cfg.bottleneck_biome_mask_lo, cfg.bottleneck_biome_mask_hi, b_id)) {
            continue;
        }

        std::fill(comp_id.begin(), comp_id.end(), -1);
        int32_t cid = 0;
        for (size_t s = 0; s < n; ++s) {
            if (biome[s] != b_id || comp_id[s] >= 0) {
                continue;
            }
            std::vector<uint32_t> nodes;
            std::queue<uint32_t> q;
            comp_id[s] = cid;
            q.push(static_cast<uint32_t>(s));
            while (!q.empty()) {
                const uint32_t cur = q.front();
                q.pop();
                nodes.push_back(cur);
                for (int32_t d = 0; d < 6; ++d) {
                    const uint32_t nb = static_cast<uint32_t>(nbr_tbl[static_cast<size_t>(cur) * 6U + static_cast<size_t>(d)]);
                    if (biome[nb] == b_id && comp_id[nb] < 0) {
                        comp_id[nb] = cid;
                        q.push(nb);
                    }
                }
            }
            ++cid;

            if (nodes.size() < static_cast<size_t>(2U * min_half)) {
                continue;
            }

            const uint32_t k_nodes = static_cast<uint32_t>(nodes.size());
            for (uint32_t li = 0U; li < k_nodes; ++li) {
                local_idx[nodes[li]] = static_cast<int32_t>(li);
            }

            std::vector<std::array<int32_t, 6>> ladj(k_nodes);
            std::vector<uint8_t> ldeg(k_nodes, 0U);
            for (uint32_t li = 0U; li < k_nodes; ++li) {
                const uint32_t u = nodes[li];
                uint8_t deg_u = 0U;
                for (int32_t d = 0; d < 6; ++d) {
                    const uint32_t nb = static_cast<uint32_t>(nbr_tbl[static_cast<size_t>(u) * 6U + static_cast<size_t>(d)]);
                    const int32_t lnb = local_idx[nb];
                    if (lnb >= 0) {
                        ladj[li][deg_u++] = lnb;
                    }
                }
                ldeg[li] = deg_u;
            }

            // 反復 Tarjan DFS (関節点検出)
            std::vector<int32_t> disc(k_nodes, -1);
            std::vector<int32_t> low(k_nodes, 0);
            std::vector<uint32_t> sub_sz(k_nodes, 1U);
            std::vector<std::vector<uint32_t>> children_of(k_nodes);
            struct DfsFrame {
                uint32_t u;
                uint8_t idx;
                int32_t par;
            };
            std::vector<DfsFrame> stack;
            stack.reserve(k_nodes);
            disc[0] = low[0] = 0;
            int32_t timer = 1;
            stack.push_back(DfsFrame{0U, 0U, -1});

            while (!stack.empty()) {
                DfsFrame& top = stack.back();
                const uint32_t u = top.u;
                if (top.idx < ldeg[u]) {
                    const uint32_t v = static_cast<uint32_t>(ladj[u][top.idx++]);
                    if (static_cast<int32_t>(v) == top.par) {
                        continue;
                    }
                    if (disc[v] < 0) {
                        disc[v] = low[v] = timer++;
                        children_of[u].push_back(v);
                        stack.push_back(DfsFrame{v, 0U, static_cast<int32_t>(u)});
                    } else if (disc[v] < low[u]) {
                        low[u] = disc[v];
                    }
                } else {
                    const int32_t par = top.par;
                    stack.pop_back();
                    if (par >= 0) {
                        const uint32_t p = static_cast<uint32_t>(par);
                        sub_sz[p] += sub_sz[u];
                        if (low[u] < low[p]) {
                            low[p] = low[u];
                        }
                    }
                }
            }

            std::vector<uint8_t> is_art_sig(k_nodes, 0U);
            for (uint32_t li = 0U; li < k_nodes; ++li) {
                uint32_t sig_parts = 0U;
                uint32_t rem = k_nodes - 1U;
                for (uint32_t ch : children_of[li]) {
                    if (low[ch] >= disc[li]) {
                        if (sub_sz[ch] >= min_half) {
                            ++sig_parts;
                        }
                        rem -= sub_sz[ch];
                    }
                }
                if (li != 0U && rem >= min_half) {
                    ++sig_parts;
                }
                if (sig_parts >= 2U) {
                    is_art_sig[li] = 1U;
                }
            }

            std::vector<uint8_t> avis(k_nodes, 0U);
            for (uint32_t li = 0U; li < k_nodes; ++li) {
                if (is_art_sig[li] == 0U) {
                    continue;
                }
                if (avis[li] == 0U) {
                    ++w1_necks;
                    avis[li] = 1U;
                    std::queue<uint32_t> aq;
                    aq.push(li);
                    while (!aq.empty()) {
                        const uint32_t cur = aq.front();
                        aq.pop();
                        for (uint8_t j = 0U; j < ldeg[cur]; ++j) {
                            const uint32_t nb = static_cast<uint32_t>(ladj[cur][j]);
                            if (is_art_sig[nb] != 0U && avis[nb] == 0U) {
                                avis[nb] = 1U;
                                aq.push(nb);
                            }
                        }
                    }
                }

                // nodes \ {nodes[li]} の各連結側を抽出し、最大側以外（>=min_half）を切断
                ++stamp_val;
                const uint32_t s_split = stamp_val;
                bfs_stamp[li] = s_split;
                struct CompGrp {
                    std::vector<uint32_t> cells;
                };
                std::vector<CompGrp> grps;
                for (uint8_t j = 0U; j < ldeg[li]; ++j) {
                    const uint32_t nb = static_cast<uint32_t>(ladj[li][j]);
                    if (bfs_stamp[nb] == s_split) {
                        continue;
                    }
                    bfs_stamp[nb] = s_split;
                    CompGrp g;
                    std::queue<uint32_t> gq;
                    gq.push(nb);
                    while (!gq.empty()) {
                        const uint32_t cur = gq.front();
                        gq.pop();
                        g.cells.push_back(cur);
                        for (uint8_t j2 = 0U; j2 < ldeg[cur]; ++j2) {
                            const uint32_t nb2 = static_cast<uint32_t>(ladj[cur][j2]);
                            if (bfs_stamp[nb2] != s_split) {
                                bfs_stamp[nb2] = s_split;
                                gq.push(nb2);
                            }
                        }
                    }
                    grps.push_back(std::move(g));
                }
                std::sort(grps.begin(), grps.end(), [](const CompGrp& a, const CompGrp& b) {
                    return a.cells.size() > b.cells.size();
                });

                const uint32_t u = nodes[li];
                for (size_t gi = 1U; gi < grps.size(); ++gi) {
                    if (grps[gi].cells.size() < static_cast<size_t>(min_half)) {
                        continue;
                    }
                    ++stamp_val;
                    for (uint32_t lc : grps[gi].cells) {
                        bfs_stamp[lc] = stamp_val;
                    }
                    for (int32_t d = 0; d < 6; ++d) {
                        const uint32_t v = static_cast<uint32_t>(nbr_tbl[static_cast<size_t>(u) * 6U + static_cast<size_t>(d)]);
                        const int32_t lv = local_idx[v];
                        if (lv >= 0 && bfs_stamp[static_cast<size_t>(lv)] == stamp_val) {
                            fsys_set_outer_edge_01_fb(outer_edge, nbr_tbl, opp_tbl, u, d, BorderEdgeType::BOTTLENECK);
                        }
                    }
                }
            }

            // 幅2くびれペア検出
            std::vector<uint8_t> neck2_used(k_nodes, 0U);
            for (uint32_t lu = 0U; lu < k_nodes; ++lu) {
                if (ldeg[lu] >= 6U || is_art_sig[lu] != 0U) {
                    continue;
                }
                const uint32_t u = nodes[lu];
                for (uint8_t j = 0U; j < ldeg[lu]; ++j) {
                    const uint32_t lv = static_cast<uint32_t>(ladj[lu][j]);
                    const uint32_t v = nodes[lv];
                    if (ldeg[lv] >= 6U || is_art_sig[lv] != 0U || u >= v) {
                        continue;
                    }
                    if (neck2_used[lu] != 0U || neck2_used[lv] != 0U) {
                        continue;
                    }
                    if (!fsys_is_local_pinch_pair_01_fb(nbr_tbl, local_idx, u, v)) {
                        continue;
                    }

                    ++stamp_val;
                    const uint32_t s_split = stamp_val;
                    bfs_stamp[lu] = s_split;
                    bfs_stamp[lv] = s_split;

                    struct CompGrp2 {
                        std::vector<uint32_t> cells;
                    };
                    std::vector<CompGrp2> grps;
                    for (uint32_t anchor : {lu, lv}) {
                        for (uint8_t aj = 0U; aj < ldeg[anchor]; ++aj) {
                            const uint32_t s0 = static_cast<uint32_t>(ladj[anchor][aj]);
                            if (bfs_stamp[s0] == s_split) {
                                continue;
                            }
                            bfs_stamp[s0] = s_split;
                            CompGrp2 g;
                            std::queue<uint32_t> gq;
                            gq.push(s0);
                            while (!gq.empty()) {
                                const uint32_t cur = gq.front();
                                gq.pop();
                                g.cells.push_back(cur);
                                for (uint8_t j2 = 0U; j2 < ldeg[cur]; ++j2) {
                                    const uint32_t nb2 = static_cast<uint32_t>(ladj[cur][j2]);
                                    if (bfs_stamp[nb2] != s_split) {
                                        bfs_stamp[nb2] = s_split;
                                        gq.push(nb2);
                                    }
                                }
                            }
                            grps.push_back(std::move(g));
                        }
                    }

                    uint32_t sig_cnt = 0U;
                    for (const auto& g : grps) {
                        if (g.cells.size() >= static_cast<size_t>(min_half)) {
                            ++sig_cnt;
                        }
                    }
                    if (sig_cnt >= 2U) {
                        std::sort(grps.begin(), grps.end(), [](const CompGrp2& a, const CompGrp2& b) {
                            return a.cells.size() > b.cells.size();
                        });
                        ++w2_necks;
                        neck2_used[lu] = 1U;
                        neck2_used[lv] = 1U;

                        ++stamp_val;
                        for (uint32_t lc : grps[1].cells) {
                            bfs_stamp[lc] = stamp_val;
                        }
                        for (uint32_t anchor_u : {u, v}) {
                            for (int32_t d = 0; d < 6; ++d) {
                                const uint32_t nb = static_cast<uint32_t>(nbr_tbl[static_cast<size_t>(anchor_u) * 6U + static_cast<size_t>(d)]);
                                const int32_t lnb = local_idx[nb];
                                if (lnb >= 0 && bfs_stamp[static_cast<size_t>(lnb)] == stamp_val) {
                                    fsys_set_outer_edge_01_fb(outer_edge, nbr_tbl, opp_tbl, anchor_u, d, BorderEdgeType::BOTTLENECK);
                                }
                            }
                        }
                    }
                }
            }

            for (uint32_t u : nodes) {
                local_idx[u] = -1;
            }
        }
    }

    metrics.count_bottleneck_w1_necks = w1_necks;
    metrics.count_bottleneck_w2_necks = w2_necks;
}

inline void fsys_compute_sector_region_metrics_01_fb(
    size_t n,
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<int32_t>& opp_tbl,
    const std::vector<uint8_t>& outer_edge,
    const std::vector<uint8_t>& inner_spoke,
    const std::vector<uint8_t>& is_ocean,
    NaturalBorderMetricsST& metrics
) {
    const size_t total_sec = n * 6U;
    std::vector<int32_t> sec_reg(total_sec, -1);
    std::vector<uint32_t> q;
    q.reserve(4096U);

    uint32_t n_total = 0U;
    uint32_t n_land = 0U;
    int32_t rid = 0;

    for (size_t start = 0U; start < total_sec; ++start) {
        if (sec_reg[start] >= 0) {
            continue;
        }
        sec_reg[start] = rid;
        ++n_total;
        if (is_ocean[start / 6U] == 0U) {
            ++n_land;
        }

        q.clear();
        q.push_back(static_cast<uint32_t>(start));
        size_t head = 0U;
        while (head < q.size()) {
            const size_t cur = static_cast<size_t>(q[head++]);
            const size_t u = cur / 6U;
            const int32_t s = static_cast<int32_t>(cur % 6U);
            const int32_t d_ccw = s;
            const int32_t d_cw  = (s + 1) % 6;

            if (inner_spoke[u * 6U + static_cast<size_t>(d_ccw)] == 0U) {
                const size_t nb_sec = u * 6U + static_cast<size_t>((s + 5) % 6);
                if (sec_reg[nb_sec] < 0) {
                    sec_reg[nb_sec] = rid;
                    q.push_back(static_cast<uint32_t>(nb_sec));
                }
            }
            if (inner_spoke[u * 6U + static_cast<size_t>(d_cw)] == 0U) {
                const size_t nb_sec = u * 6U + static_cast<size_t>((s + 1) % 6);
                if (sec_reg[nb_sec] < 0) {
                    sec_reg[nb_sec] = rid;
                    q.push_back(static_cast<uint32_t>(nb_sec));
                }
            }
            if (outer_edge[u * 6U + static_cast<size_t>(d_ccw)] == 0U) {
                const size_t idx_ud = u * 6U + static_cast<size_t>(d_ccw);
                const size_t v = static_cast<size_t>(nbr_tbl[idx_ud]);
                const int32_t od = opp_tbl[idx_ud];
                const size_t nb_sec = v * 6U + static_cast<size_t>((od + 5) % 6);
                if (sec_reg[nb_sec] < 0) {
                    sec_reg[nb_sec] = rid;
                    q.push_back(static_cast<uint32_t>(nb_sec));
                }
            }
            if (outer_edge[u * 6U + static_cast<size_t>(d_cw)] == 0U) {
                const size_t idx_ud = u * 6U + static_cast<size_t>(d_cw);
                const size_t v = static_cast<size_t>(nbr_tbl[idx_ud]);
                const int32_t od = opp_tbl[idx_ud];
                const size_t nb_sec = v * 6U + static_cast<size_t>(od);
                if (sec_reg[nb_sec] < 0) {
                    sec_reg[nb_sec] = rid;
                    q.push_back(static_cast<uint32_t>(nb_sec));
                }
            }
        }
        ++rid;
    }

    uint32_t split_2 = 0U;
    uint32_t split_3p = 0U;
    for (size_t u = 0; u < n; ++u) {
        int32_t uniq[6]{};
        uint32_t u_cnt = 0U;
        for (size_t s = 0; s < 6U; ++s) {
            const int32_t r = sec_reg[u * 6U + s];
            bool found = false;
            for (uint32_t k = 0; k < u_cnt; ++k) {
                if (uniq[k] == r) {
                    found = true;
                    break;
                }
            }
            if (!found) {
                uniq[u_cnt++] = r;
            }
        }
        if (u_cnt == 2U) {
            ++split_2;
        } else if (u_cnt >= 3U) {
            ++split_3p;
        }
    }

    metrics.total_regions = n_total;
    metrics.land_regions = n_land;
    metrics.ocean_regions = n_total - n_land;
    metrics.split_cells_2piece = split_2;
    metrics.split_cells_3plus = split_3p;
    metrics.split_cells_total = split_2 + split_3p;
}

inline BorderPipelineDiagCode execute_natural_border_extractor_f01_fb(
    const NaturalBorderConfigST& cfg,
    const NaturalBorderInputViewST& input,
    std::vector<uint8_t>& out_packed_edges,
    std::vector<int32_t>& out_nbr_tbl,
    std::vector<int32_t>& out_opp_tbl,
    NaturalBorderMetricsST& out_metrics
) {
    out_metrics = NaturalBorderMetricsST{};
    if (input.biome_raw == nullptr || input.elevation_m == nullptr) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_BORDER_NULL_PTR);
        return FAIL_BORDER_NULL_PTR;
    }
    const size_t expected_cells =
        static_cast<size_t>(cfg.map_width) * static_cast<size_t>(cfg.map_height);
    if (cfg.map_width == 0U || cfg.map_height == 0U || input.cell_count != expected_cells) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_BORDER_INVALID_DIMENSIONS);
        return FAIL_BORDER_INVALID_DIMENSIONS;
    }

    if (!fsys_build_topology_tables_01_fb(cfg.map_width, cfg.map_height, out_nbr_tbl, out_opp_tbl)) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_BORDER_INVALID_DIMENSIONS);
        return FAIL_BORDER_INVALID_DIMENSIONS;
    }

    const size_t n = expected_cells;
    std::vector<uint8_t> biome(n, 0U);
    std::vector<uint8_t> rad(n, 0U);
    std::vector<uint8_t> is_ocean(n, 0U);
    for (size_t i = 0; i < n; ++i) {
        biome[i] = input.biome_raw[i] & 0x7FU;
        rad[i]   = ((input.biome_raw[i] & 0x80U) != 0U) ? 1U : 0U;
        is_ocean[i] = test_biome_mask_bit_st06(cfg.ocean_biome_mask_lo, cfg.ocean_biome_mask_hi, biome[i]) ? 1U : 0U;
    }

    std::vector<double> tpi1, tpi2, opp_wall, opp_drop;
    fsys_compute_topo_indices_01_fb(n, input.elevation_m, out_nbr_tbl, tpi1, tpi2, opp_wall, opp_drop);

    std::vector<uint8_t> outer_edge(n * 6U, 0U);
    std::vector<uint8_t> inner_spoke(n * 6U, 0U);

    // 1: LAND_SEA / 2: BIOME / 3: RADIATION
    for (size_t u = 0; u < n; ++u) {
        const uint8_t bu = biome[u];
        const uint8_t ou = is_ocean[u];
        const uint8_t ru = rad[u];
        for (int32_t d = 0; d < 6; ++d) {
            const size_t v = static_cast<size_t>(out_nbr_tbl[u * 6U + static_cast<size_t>(d)]);
            if (u >= v) {
                continue;
            }
            if (ou != is_ocean[v]) {
                fsys_set_outer_edge_01_fb(outer_edge, out_nbr_tbl, out_opp_tbl, u, d, BorderEdgeType::LAND_SEA);
            } else if (bu != biome[v]) {
                fsys_set_outer_edge_01_fb(outer_edge, out_nbr_tbl, out_opp_tbl, u, d, BorderEdgeType::BIOME);
            } else if (ru != rad[v]) {
                fsys_set_outer_edge_01_fb(outer_edge, out_nbr_tbl, out_opp_tbl, u, d, BorderEdgeType::RADIATION);
            }
        }
    }

    // 4: MAJOR_RIVER (内部スポーク)
    std::vector<uint8_t> is_major_river;
    fsys_extract_major_rivers_01_fb(
        n, cfg, out_nbr_tbl, out_opp_tbl, biome, is_ocean,
        input.elevation_m, input.river_mask, is_major_river, inner_spoke, out_metrics
    );

    // 5: DEEP_VALLEY (内部スポーク + 短ヒゲ枝剪定)
    fsys_extract_deep_valleys_01_fb(
        n, cfg, out_nbr_tbl, out_opp_tbl, biome, input.elevation_m,
        tpi1, tpi2, opp_wall, outer_edge, is_major_river, inner_spoke, out_metrics
    );

    // 6: ESCARPMENT (外周辺)
    fsys_extract_escarpments_01_fb(
        n, cfg, out_nbr_tbl, out_opp_tbl, biome, input.elevation_m, tpi1, opp_wall, outer_edge
    );

    // 7: RIDGE (外周辺)
    fsys_extract_watershed_ridges_01_fb(
        n, cfg, out_nbr_tbl, out_opp_tbl, biome, input.elevation_m,
        tpi1, opp_drop, outer_edge, out_metrics
    );

    // 8: BOTTLENECK (外周辺)
    fsys_extract_bottlenecks_01_fb(
        n, cfg, out_nbr_tbl, out_opp_tbl, biome, outer_edge, out_metrics
    );

    // 対称性検証・集計・1バイトニブルパック
    uint32_t sym_err = 0U;
    out_packed_edges.resize(n * 6U);
    for (size_t u = 0; u < n; ++u) {
        for (int32_t d = 0; d < 6; ++d) {
            const size_t idx_ud = u * 6U + static_cast<size_t>(d);
            const size_t v = static_cast<size_t>(out_nbr_tbl[idx_ud]);
            const int32_t od = out_opp_tbl[idx_ud];
            const uint8_t oe = outer_edge[idx_ud];
            const uint8_t sp = inner_spoke[idx_ud];

            if (oe != outer_edge[v * 6U + static_cast<size_t>(od)]) {
                ++sym_err;
            }
            if (u < v) {
                switch (static_cast<BorderEdgeType>(oe)) {
                    case BorderEdgeType::LAND_SEA:   ++out_metrics.count_land_sea_outer; break;
                    case BorderEdgeType::BIOME:      ++out_metrics.count_biome_outer; break;
                    case BorderEdgeType::RADIATION:  ++out_metrics.count_radiation_outer; break;
                    case BorderEdgeType::ESCARPMENT: ++out_metrics.count_escarpment_outer; break;
                    case BorderEdgeType::RIDGE:      ++out_metrics.count_ridge_outer; break;
                    case BorderEdgeType::BOTTLENECK: ++out_metrics.count_bottleneck_outer; break;
                    default: break;
                }
            }
            if (static_cast<BorderEdgeType>(sp) == BorderEdgeType::MAJOR_RIVER) {
                ++out_metrics.count_major_river_spokes;
            } else if (static_cast<BorderEdgeType>(sp) == BorderEdgeType::DEEP_VALLEY) {
                ++out_metrics.count_deep_valley_spokes;
            }

            out_packed_edges[idx_ud] = pack_border_edge_byte_st06(
                static_cast<BorderEdgeType>(oe),
                static_cast<BorderEdgeType>(sp)
            );
        }
    }

    out_metrics.symmetry_errors = sym_err;
    out_metrics.symmetry_verified = (sym_err == 0U) ? 1U : 0U;
    if (sym_err != 0U) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_BORDER_SYMMETRY_ERROR);
        return FAIL_BORDER_SYMMETRY_ERROR;
    }

    if (cfg.flag_compute_sector_metrics != 0U) {
        fsys_compute_sector_region_metrics_01_fb(
            n, out_nbr_tbl, out_opp_tbl, outer_edge, inner_spoke, is_ocean, out_metrics
        );
    }

    out_metrics.diag_code = static_cast<uint8_t>(PASS_BORDER_SUCCESS);
    return PASS_BORDER_SUCCESS;
}

#endif // F_SYSTEM_FB_01_FB_NATURAL_BORDER_EXTRACTOR_HPP
