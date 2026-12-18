// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef G_SYSTEM_FB_01_FB_STATE_PARTITIONER_HPP
#define G_SYSTEM_FB_01_FB_STATE_PARTITIONER_HPP

// ============================================================================
// G_system 段階的ステート分割機能ブロック: 01_FB_state_partitioner
// 仕様書: src/G_system/01_FB_docs/01_FB_state_partitioner.md
// 責務:
//   - Stage 0 (自然骨格・島嶼整理): spoke_type == 0 のスーパーノード統合・全8種境界による
//     初期区画抽出・極小/細長ミミズ帯吸収・近接極小島(<=3c)の対岸編入・諸島グループ化
//   - Stage 1 -> Stage 2 -> Stage 3 (段階的ステップアップ細分化＋バイパス):
//     各ステージ開始前に current_states >= bypass_target_states * 95 / 100 を判定し、
//     到達済みなら後続細分化をバイパス。未到達時は段階別の基準面積で天然境界吸着分割。
//   - Stage 4 (属性・無向隣接グラフ構築): StateRecordST / StateEdgeST 確定出力
// ============================================================================

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <queue>
#include <tuple>
#include <utility>
#include <vector>

#include "../../ST/04_PUB_output_geometry.hpp"
#include "../../ST/06_PUB_natural_borders.hpp"
#include "../../ST/07_PUB_state_partition.hpp"

struct StatePartitionInputViewST {
    const uint8_t* biome_raw;    // planet_biome_master.bin (下位7bit=ID, Bit7=放射線)
    const uint8_t* packed_edges; // planet_border_edges.bin (セル×6方向パック済み)
    size_t         cell_count;   // map_width * map_height
};

struct GsysSupernodeAdjST {
    uint32_t nb;
    uint8_t  bt;
    uint8_t  cnt;
    uint16_t pad;
};

struct GsysSupernodeGraphST {
    size_t   cell_count = 0U;
    size_t   sec_count  = 0U;
    uint32_t p_total    = 0U;

    std::vector<int32_t>            sec_nb;          // [6*N * 4]
    std::vector<uint8_t>            sec_bt;          // [6*N * 4]
    std::vector<uint8_t>            sec_rev_slot;    // [6*N * 4] (neighbor's slot k pointing back to sa)
    std::vector<uint64_t>           sec_end0;        // [6*N * 4] topological vertex endpoint 0
    std::vector<uint64_t>           sec_end1;        // [6*N * 4] topological vertex endpoint 1
    std::vector<uint32_t>           sec_to_piece;    // [6*N]
    std::vector<uint32_t>           piece_cell;      // [P]
    std::vector<uint8_t>            piece_sec_cnt;   // [P]
    std::vector<uint8_t>            piece_is_ocean;  // [P]
    std::vector<uint8_t>            piece_coastal;   // [P]
    std::vector<uint8_t>            piece_biome;     // [P]
    std::vector<uint32_t>           adj_off;         // [P + 1]
    std::vector<GsysSupernodeAdjST> adj_edges;       // CSR packed adjacency
};

inline constexpr uint32_t gsys_barrier_priority_01_fb(uint8_t bt) noexcept {
    switch (static_cast<BorderEdgeType>(bt)) {
        case BorderEdgeType::NONE:        return 0U;
        case BorderEdgeType::BIOME:       return 1U;
        case BorderEdgeType::RADIATION:   return 2U;
        case BorderEdgeType::BOTTLENECK:  return 4U;
        case BorderEdgeType::RIDGE:       return 6U;
        case BorderEdgeType::ESCARPMENT:  return 8U;
        case BorderEdgeType::DEEP_VALLEY: return 10U;
        case BorderEdgeType::MAJOR_RIVER: return 12U;
        case BorderEdgeType::LAND_SEA:    return 999999U;
        default:                          return 999999U;
    }
}

inline uint64_t gsys_splitmix64_next_01_fb(uint64_t& state) noexcept {
    state += 0x9E3779B97F4A7C15ULL;
    uint64_t z = state;
    z = (z ^ (z >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27U)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31U);
}

inline double gsys_rand_unit_01_fb(uint64_t& state) noexcept {
    const uint64_t r = gsys_splitmix64_next_01_fb(state) >> 11U;
    return (static_cast<double>(r) + 0.5) * (1.0 / 9007199254740992.0);
}

inline double gsys_rand_normal_01_fb(uint64_t& state) noexcept {
    const double u1 = std::max(1.0e-12, gsys_rand_unit_01_fb(state));
    const double u2 = gsys_rand_unit_01_fb(state);
    return std::sqrt(-2.0 * std::log(u1)) * std::cos(2.0 * std::numbers::pi * u2);
}

inline bool gsys_build_topology_tables_01_fb(
    uint16_t width,
    uint16_t height,
    std::vector<int32_t>& out_nbr_tbl,
    std::vector<int32_t>& out_opp_tbl,
    std::vector<double>& out_cell_xyz
) {
    if (width == 0U || height == 0U) {
        return false;
    }
    const int32_t w = static_cast<int32_t>(width);
    const int32_t h = static_cast<int32_t>(height);
    const size_t n = static_cast<size_t>(w) * static_cast<size_t>(h);

    out_nbr_tbl.assign(n * 6U, -1);
    out_opp_tbl.assign(n * 6U, -1);
    out_cell_xyz.assign(n * 3U, 0.0);

    for (int32_t r = 0; r < h; ++r) {
        const double odd_f = ((r & 1) != 0) ? 0.5 : 0.0;
        const double lat = (0.5 - (static_cast<double>(r) + 0.5) / static_cast<double>(h)) * std::numbers::pi;
        const double cos_lat = std::cos(lat);
        const double sin_lat = std::sin(lat);
        for (int32_t c = 0; c < w; ++c) {
            const size_t u = static_cast<size_t>(r) * static_cast<size_t>(w) + static_cast<size_t>(c);
            const double lon = (static_cast<double>(c) + odd_f) * (2.0 * std::numbers::pi / static_cast<double>(w));
            out_cell_xyz[u * 3U + 0U] = cos_lat * std::cos(lon);
            out_cell_xyz[u * 3U + 1U] = cos_lat * std::sin(lon);
            out_cell_xyz[u * 3U + 2U] = sin_lat;

            for (int32_t d = 0; d < 6; ++d) {
                const int32_t nb = hex_oddq_neighbor_index_st04(c, r, d, w, h);
                if (nb < 0 || static_cast<size_t>(nb) >= n) {
                    return false;
                }
                out_nbr_tbl[u * 6U + static_cast<size_t>(d)] = nb;
            }
        }
    }

    for (size_t u = 0U; u < n; ++u) {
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

inline void gsys_build_spherical_noise_01_fb(
    const StatePartitionConfigST& cfg,
    size_t n,
    const std::vector<double>& cell_xyz,
    std::vector<double>& out_noise
) {
    out_noise.assign(n, 0.0);
    if (cfg.flag_enable_meander_noise == 0U || cfg.noise_waves_per_octave == 0U || cfg.noise_amplitude <= 0.0f) {
        return;
    }

    const std::array<double, 3> freqs = {
        static_cast<double>(cfg.noise_freq_oct0),
        static_cast<double>(cfg.noise_freq_oct1),
        static_cast<double>(cfg.noise_freq_oct2)
    };
    const std::array<double, 3> weights = {
        static_cast<double>(cfg.noise_weight_oct0),
        static_cast<double>(cfg.noise_weight_oct1),
        static_cast<double>(cfg.noise_weight_oct2)
    };

    const size_t k_waves = static_cast<size_t>(cfg.noise_waves_per_octave);
    uint64_t rng = static_cast<uint64_t>(cfg.planet_seed) ^ 0x9E3779B97F4A7C15ULL;

    for (size_t oct = 0U; oct < 3U; ++oct) {
        const double freq = freqs[oct];
        const double weight_per_wave = weights[oct] / static_cast<double>(k_waves);
        std::vector<double> wx(k_waves), wy(k_waves), wz(k_waves), phase(k_waves);
        for (size_t w = 0U; w < k_waves; ++w) {
            double x = gsys_rand_normal_01_fb(rng);
            double y = gsys_rand_normal_01_fb(rng);
            double z = gsys_rand_normal_01_fb(rng);
            const double len = std::sqrt(x * x + y * y + z * z);
            if (len > 1.0e-12) {
                x /= len; y /= len; z /= len;
            } else {
                x = 1.0; y = 0.0; z = 0.0;
            }
            wx[w] = x * freq;
            wy[w] = y * freq;
            wz[w] = z * freq;
            phase[w] = gsys_rand_unit_01_fb(rng) * 2.0 * std::numbers::pi;
        }
        for (size_t u = 0U; u < n; ++u) {
            const double cx = cell_xyz[u * 3U + 0U];
            const double cy = cell_xyz[u * 3U + 1U];
            const double cz = cell_xyz[u * 3U + 2U];
            double sum = 0.0;
            for (size_t w = 0U; w < k_waves; ++w) {
                sum += std::sin(cx * wx[w] + cy * wy[w] + cz * wz[w] + phase[w]);
            }
            out_noise[u] += sum * weight_per_wave;
        }
    }

    double max_abs = 0.0;
    for (size_t u = 0U; u < n; ++u) {
        max_abs = std::max(max_abs, std::abs(out_noise[u]));
    }
    if (max_abs > 1.0e-12) {
        const double inv = 1.0 / max_abs;
        for (size_t u = 0U; u < n; ++u) {
            out_noise[u] *= inv;
        }
    }
}

inline void gsys_compute_landmasses_and_coastal_sea_01_fb(
    const StatePartitionConfigST& cfg,
    size_t n,
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<uint8_t>& is_ocean,
    std::vector<int32_t>& out_lm_id,
    std::vector<uint32_t>& out_lm_sz,
    std::vector<uint8_t>& out_coastal_sea,
    bool& out_has_ocean,
    bool& out_has_land
) {
    out_lm_id.assign(n, -1);
    out_lm_sz.clear();
    out_coastal_sea.assign(n, 0U);
    out_has_ocean = false;
    out_has_land  = false;

    for (size_t u = 0U; u < n; ++u) {
        if (is_ocean[u] != 0U) out_has_ocean = true;
        else out_has_land = true;
    }
    if (!out_has_land) {
        return;
    }

    std::vector<uint32_t> bfs_q;
    bfs_q.reserve(n / 4U);
    int32_t next_lid = 0;
    for (size_t u = 0U; u < n; ++u) {
        if (out_lm_id[u] != -1 || is_ocean[u] != 0U) {
            continue;
        }
        out_lm_id[u] = next_lid;
        bfs_q.clear();
        bfs_q.push_back(static_cast<uint32_t>(u));
        size_t head = 0U;
        while (head < bfs_q.size()) {
            const size_t cur = static_cast<size_t>(bfs_q[head++]);
            for (int32_t d = 0; d < 6; ++d) {
                const size_t nb = static_cast<size_t>(nbr_tbl[cur * 6U + static_cast<size_t>(d)]);
                if (is_ocean[nb] == 0U && out_lm_id[nb] == -1) {
                    out_lm_id[nb] = next_lid;
                    bfs_q.push_back(static_cast<uint32_t>(nb));
                }
            }
        }
        out_lm_sz.push_back(static_cast<uint32_t>(bfs_q.size()));
        ++next_lid;
    }

    if (!out_has_ocean) {
        return;
    }

    const uint32_t min_major = static_cast<uint32_t>(cfg.minor_island_max_cells);
    const int32_t max_rings = static_cast<int32_t>(cfg.coastal_sea_offshore_rings);
    std::vector<int32_t> dist(n, 999);
    std::queue<uint32_t> q;
    for (size_t u = 0U; u < n; ++u) {
        if (is_ocean[u] == 0U && out_lm_id[u] >= 0 &&
            out_lm_sz[static_cast<size_t>(out_lm_id[u])] >= min_major) {
            dist[u] = 0;
            q.push(static_cast<uint32_t>(u));
        }
    }

    while (!q.empty()) {
        const size_t cur = static_cast<size_t>(q.front());
        q.pop();
        const int32_t du = dist[cur];
        if (du >= max_rings) {
            continue;
        }
        for (int32_t d = 0; d < 6; ++d) {
            const size_t nb = static_cast<size_t>(nbr_tbl[cur * 6U + static_cast<size_t>(d)]);
            if (dist[nb] > du + 1) {
                dist[nb] = du + 1;
                q.push(static_cast<uint32_t>(nb));
            }
        }
    }

    for (size_t u = 0U; u < n; ++u) {
        if (is_ocean[u] != 0U && dist[u] <= max_rings) {
            out_coastal_sea[u] = 1U;
        }
    }
}

inline void gsys_build_supernodes_01_fb(
    size_t n,
    const uint8_t* packed_edges,
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<int32_t>& opp_tbl,
    const std::vector<uint8_t>& biome,
    const std::vector<uint8_t>& is_ocean,
    const std::vector<uint8_t>& is_coastal_sea,
    GsysSupernodeGraphST& sn
) {
    sn.cell_count = n;
    sn.sec_count  = n * 6U;
    sn.sec_nb.resize(sn.sec_count * 4U);
    sn.sec_bt.resize(sn.sec_count * 4U);
    sn.sec_rev_slot.assign(sn.sec_count * 4U, 255U);
    sn.sec_end0.assign(sn.sec_count * 4U, 0ULL);
    sn.sec_end1.assign(sn.sec_count * 4U, 0ULL);
    sn.sec_to_piece.resize(sn.sec_count);

    auto make_mid_vtx = [&](size_t u, int32_t d) noexcept -> uint64_t {
        const size_t idx_u = u * 6U + static_cast<size_t>(d);
        const size_t v = static_cast<size_t>(nbr_tbl[idx_u]);
        const int32_t od = opp_tbl[idx_u];
        const size_t idx_v = v * 6U + static_cast<size_t>(od);
        return (uint64_t{1} << 60U) | static_cast<uint64_t>(std::min(idx_u, idx_v));
    };
    auto make_center_vtx = [&](size_t u) noexcept -> uint64_t {
        return (uint64_t{2} << 60U) | static_cast<uint64_t>(u);
    };
    auto make_corner_vtx = [&](size_t u, int32_t corner_k) noexcept -> uint64_t {
        std::array<uint32_t, 3> cids = {{
            static_cast<uint32_t>(u),
            static_cast<uint32_t>(nbr_tbl[u * 6U + static_cast<size_t>(corner_k)]),
            static_cast<uint32_t>(nbr_tbl[u * 6U + static_cast<size_t>((corner_k + 1) % 6)])
        }};
        std::sort(cids.begin(), cids.end());
        return (uint64_t{3} << 60U) |
               (static_cast<uint64_t>(cids[0]) << 40U) |
               (static_cast<uint64_t>(cids[1]) << 20U) |
               static_cast<uint64_t>(cids[2]);
    };

    for (size_t u = 0U; u < n; ++u) {
        const size_t base_e = u * 6U;
        const uint64_t vc = make_center_vtx(u);
        for (int32_t s = 0; s < 6; ++s) {
            const size_t s_idx = base_e + static_cast<size_t>(s);
            const int32_t d_ccw = s;
            const int32_t d_cw  = (s + 1) % 6;

            const uint8_t bt_sp_ccw  = static_cast<uint8_t>(unpack_spoke_edge_type_st06(packed_edges[base_e + static_cast<size_t>(d_ccw)]));
            const uint8_t bt_sp_cw   = static_cast<uint8_t>(unpack_spoke_edge_type_st06(packed_edges[base_e + static_cast<size_t>(d_cw)]));
            const uint8_t bt_out_ccw = static_cast<uint8_t>(unpack_outer_edge_type_st06(packed_edges[base_e + static_cast<size_t>(d_ccw)]));
            const uint8_t bt_out_cw  = static_cast<uint8_t>(unpack_outer_edge_type_st06(packed_edges[base_e + static_cast<size_t>(d_cw)]));

            const int32_t v2 = nbr_tbl[base_e + static_cast<size_t>(d_ccw)];
            const int32_t o2 = opp_tbl[base_e + static_cast<size_t>(d_ccw)];
            const int32_t v3 = nbr_tbl[base_e + static_cast<size_t>(d_cw)];
            const int32_t o3 = opp_tbl[base_e + static_cast<size_t>(d_cw)];

            const uint64_t m_ccw = make_mid_vtx(u, d_ccw);
            const uint64_t m_cw  = make_mid_vtx(u, d_cw);
            const uint64_t v_cor = make_corner_vtx(u, s);

            sn.sec_nb[s_idx * 4U + 0U] = static_cast<int32_t>(base_e + static_cast<size_t>((s + 5) % 6));
            sn.sec_bt[s_idx * 4U + 0U] = bt_sp_ccw;
            sn.sec_end0[s_idx * 4U + 0U] = vc;
            sn.sec_end1[s_idx * 4U + 0U] = m_ccw;

            sn.sec_nb[s_idx * 4U + 1U] = static_cast<int32_t>(base_e + static_cast<size_t>(d_cw));
            sn.sec_bt[s_idx * 4U + 1U] = bt_sp_cw;
            sn.sec_end0[s_idx * 4U + 1U] = vc;
            sn.sec_end1[s_idx * 4U + 1U] = m_cw;

            sn.sec_nb[s_idx * 4U + 2U] = v2 * 6 + ((o2 + 5) % 6);
            sn.sec_bt[s_idx * 4U + 2U] = bt_out_ccw;
            sn.sec_end0[s_idx * 4U + 2U] = m_ccw;
            sn.sec_end1[s_idx * 4U + 2U] = v_cor;

            sn.sec_nb[s_idx * 4U + 3U] = v3 * 6 + o3;
            sn.sec_bt[s_idx * 4U + 3U] = bt_out_cw;
            sn.sec_end0[s_idx * 4U + 3U] = v_cor;
            sn.sec_end1[s_idx * 4U + 3U] = m_cw;
        }
    }
    for (size_t sa = 0U; sa < sn.sec_count; ++sa) {
        for (size_t k = 0U; k < 4U; ++k) {
            const size_t sb = static_cast<size_t>(sn.sec_nb[sa * 4U + k]);
            for (uint8_t kb = 0U; kb < 4U; ++kb) {
                if (static_cast<size_t>(sn.sec_nb[sb * 4U + kb]) == sa) {
                    sn.sec_rev_slot[sa * 4U + k] = kb;
                    break;
                }
            }
        }
    }

    // spoke_type == 0 で繋がる同一セル内セクタを単一スーパーノードへ統合
    sn.piece_cell.clear();
    sn.piece_sec_cnt.clear();
    sn.piece_cell.reserve(n + n / 32U);
    sn.piece_sec_cnt.reserve(n + n / 32U);

    uint32_t pid = 0U;
    for (size_t u = 0U; u < n; ++u) {
        const size_t base_e = u * 6U;
        uint8_t sp[6]{};
        int active_cnt = 0;
        for (int s = 0; s < 6; ++s) {
            sp[s] = static_cast<uint8_t>(unpack_spoke_edge_type_st06(packed_edges[base_e + static_cast<size_t>(s)]));
            if (sp[s] != 0U) {
                ++active_cnt;
            }
        }
        if (active_cnt <= 1) {
            for (int s = 0; s < 6; ++s) {
                sn.sec_to_piece[base_e + static_cast<size_t>(s)] = pid;
            }
            sn.piece_cell.push_back(static_cast<uint32_t>(u));
            sn.piece_sec_cnt.push_back(6U);
            ++pid;
        } else {
            int32_t local[6] = {-1, -1, -1, -1, -1, -1};
            for (int s0 = 0; s0 < 6; ++s0) {
                if (local[s0] != -1) continue;
                std::array<int, 6> q{};
                int head = 0, tail = 0;
                local[s0] = static_cast<int32_t>(pid);
                q[tail++] = s0;
                uint8_t cnt = 0U;
                while (head < tail) {
                    const int s = q[head++];
                    ++cnt;
                    const int s_ccw = (s + 5) % 6;
                    if (sp[s] == 0U && local[s_ccw] == -1) {
                        local[s_ccw] = static_cast<int32_t>(pid);
                        q[tail++] = s_ccw;
                    }
                    const int s_cw = (s + 1) % 6;
                    if (sp[s_cw] == 0U && local[s_cw] == -1) {
                        local[s_cw] = static_cast<int32_t>(pid);
                        q[tail++] = s_cw;
                    }
                }
                sn.piece_cell.push_back(static_cast<uint32_t>(u));
                sn.piece_sec_cnt.push_back(cnt);
                ++pid;
            }
            for (int s = 0; s < 6; ++s) {
                sn.sec_to_piece[base_e + static_cast<size_t>(s)] = static_cast<uint32_t>(local[s]);
            }
        }
    }

    sn.p_total = pid;
    sn.piece_is_ocean.resize(pid);
    sn.piece_coastal.resize(pid);
    sn.piece_biome.resize(pid);
    for (uint32_t p = 0U; p < pid; ++p) {
        const size_t u = static_cast<size_t>(sn.piece_cell[p]);
        sn.piece_is_ocean[p] = is_ocean[u];
        sn.piece_coastal[p]  = is_coastal_sea[u];
        sn.piece_biome[p]    = biome[u];
    }

    struct RawEdge {
        uint32_t nb;
        uint8_t  bt;
        uint8_t  cnt;
    };
    std::vector<std::array<RawEdge, 24>> tmp_edges(pid);
    std::vector<uint8_t> tmp_deg(pid, 0U);

    for (size_t sa = 0U; sa < sn.sec_count; ++sa) {
        const uint32_t pa = sn.sec_to_piece[sa];
        for (size_t k = 0U; k < 4U; ++k) {
            const size_t sb = static_cast<size_t>(sn.sec_nb[sa * 4U + k]);
            const uint32_t pb = sn.sec_to_piece[sb];
            if (pa == pb) continue;
            const uint8_t bt = sn.sec_bt[sa * 4U + k];
            auto& arr = tmp_edges[pa];
            uint8_t deg = tmp_deg[pa];
            bool found = false;
            for (uint8_t i = 0U; i < deg; ++i) {
                if (arr[i].nb == pb) {
                    if (arr[i].bt == 0U || (bt != 0U && bt < arr[i].bt)) {
                        arr[i].bt = bt;
                    }
                    if (arr[i].cnt < 255U) {
                        ++arr[i].cnt;
                    }
                    found = true;
                    break;
                }
            }
            if (!found && deg < 24U) {
                arr[deg] = RawEdge{pb, bt, 1U};
                tmp_deg[pa] = static_cast<uint8_t>(deg + 1U);
            }
        }
    }

    sn.adj_off.assign(static_cast<size_t>(pid) + 1U, 0U);
    size_t total_adj = 0U;
    for (uint32_t p = 0U; p < pid; ++p) {
        sn.adj_off[p] = static_cast<uint32_t>(total_adj);
        total_adj += static_cast<size_t>(tmp_deg[p]);
    }
    sn.adj_off[pid] = static_cast<uint32_t>(total_adj);
    sn.adj_edges.resize(total_adj);
    for (uint32_t p = 0U; p < pid; ++p) {
        const uint32_t base = sn.adj_off[p];
        const uint8_t deg = tmp_deg[p];
        for (uint8_t i = 0U; i < deg; ++i) {
            sn.adj_edges[base + i] = GsysSupernodeAdjST{tmp_edges[p][i].nb, tmp_edges[p][i].bt, tmp_edges[p][i].cnt, 0U};
        }
    }
}

inline uint32_t gsys_label_initial_regions_01_fb(
    const StatePartitionConfigST& cfg,
    const GsysSupernodeGraphST& sn,
    std::vector<uint32_t>& out_p_reg
) {
    const uint32_t P = sn.p_total;
    out_p_reg.assign(P, std::numeric_limits<uint32_t>::max());
    std::vector<uint32_t> q;
    q.reserve(4096U);

    auto is_gas_highlight = [&](uint8_t b) -> bool {
        return test_state_biome_mask_bit_st07(cfg.habitable_biome_mask_lo, cfg.habitable_biome_mask_hi, b) ||
               test_state_biome_mask_bit_st07(cfg.polar_biome_mask_lo, cfg.polar_biome_mask_hi, b);
    };

    uint32_t rid = 0U;
    for (uint32_t st = 0U; st < P; ++st) {
        if (out_p_reg[st] != std::numeric_limits<uint32_t>::max()) {
            continue;
        }
        out_p_reg[st] = rid;
        const uint8_t o0 = sn.piece_is_ocean[st];
        const uint8_t c0 = sn.piece_coastal[st];
        const uint8_t b0 = sn.piece_biome[st];
        const bool hi0   = (cfg.flag_soft_biome_for_gas_giant != 0U) && is_gas_highlight(b0);
        q.clear();
        q.push_back(st);
        size_t head = 0U;
        while (head < q.size()) {
            const uint32_t cur = q[head++];
            const uint32_t e0 = sn.adj_off[cur];
            const uint32_t e1 = sn.adj_off[cur + 1U];
            for (uint32_t ei = e0; ei < e1; ++ei) {
                const GsysSupernodeAdjST& e = sn.adj_edges[ei];
                if (out_p_reg[e.nb] != std::numeric_limits<uint32_t>::max()) continue;
                if (sn.piece_is_ocean[e.nb] != o0) continue; // 海陸絶対分離
                if (o0 == 0U) {
                    if (cfg.flag_soft_biome_for_gas_giant == 0U) {
                        if (e.bt == 0U) {
                            out_p_reg[e.nb] = rid;
                            q.push_back(e.nb);
                        }
                    } else {
                        // 気相巨星: 嵐・極域核(highlight)のみ2_BIOME分離し、平行雲帯は横断して自然な多角形区画化
                        const uint8_t b1 = sn.piece_biome[e.nb];
                        const bool hi1 = is_gas_highlight(b1);
                        const bool same_role = (!hi0 && !hi1) || (hi0 && hi1 && b0 == b1);
                        if (same_role && (e.bt == 0U || e.bt == static_cast<uint8_t>(BorderEdgeType::BIOME))) {
                            out_p_reg[e.nb] = rid;
                            q.push_back(e.nb);
                        }
                    }
                } else {
                    if ((e.bt == 0U || e.bt == static_cast<uint8_t>(BorderEdgeType::BIOME)) &&
                        sn.piece_coastal[e.nb] == c0) {
                        out_p_reg[e.nb] = rid;
                        q.push_back(e.nb);
                    }
                }
            }
        }
        ++rid;
    }
    return rid;
}

inline uint32_t gsys_renumber_compact_with_skip_01_fb(
    std::vector<uint32_t>& ids,
    uint32_t sentinel
) {
    uint32_t max_v = 0U;
    for (const uint32_t v : ids) {
        if (v != sentinel && v > max_v) {
            max_v = v;
        }
    }
    std::vector<uint32_t> remap(static_cast<size_t>(max_v) + 1U, std::numeric_limits<uint32_t>::max());
    uint32_t next_id = 0U;
    for (uint32_t& v : ids) {
        if (v == sentinel) continue;
        if (remap[v] == std::numeric_limits<uint32_t>::max()) {
            remap[v] = next_id++;
        }
        v = remap[v];
    }
    return next_id;
}

inline uint32_t gsys_renumber_compact_01_fb(std::vector<uint32_t>& ids) {
    return gsys_renumber_compact_with_skip_01_fb(ids, std::numeric_limits<uint32_t>::max());
}

// ドメインモード: 0=陸, 1=海, 2=全ドメイン(各自同ドメイン内結合)
// skip_piece_mask != nullptr 時、該当スーパーノードを含む区画は吸収対象・先から除外する(編入島/諸島保護)
inline uint32_t gsys_greedy_absorb_regions_01_fb(
    const GsysSupernodeGraphST& sn,
    const std::vector<double>& cell_area_w,
    std::vector<uint32_t>& p_reg,
    uint32_t threshold_sec,
    uint8_t domain_mode,
    uint32_t max_barrier_cost,
    const std::vector<uint8_t>* explicit_force_mask = nullptr,
    const std::vector<uint8_t>* skip_piece_mask = nullptr
) {
    const uint32_t sentinel = std::numeric_limits<uint32_t>::max();
    const uint32_t P = sn.p_total;
    uint32_t max_rid = 0U;
    for (uint32_t p = 0U; p < P; ++p) {
        if (p_reg[p] != sentinel && p_reg[p] >= max_rid) {
            max_rid = p_reg[p] + 1U;
        }
    }
    if (max_rid == 0U) return 0U;

    std::vector<double> reg_size(max_rid, 0.0);
    std::vector<uint8_t> reg_ocean(max_rid, 0U);
    std::vector<uint8_t> reg_coast(max_rid, 0U);
    std::vector<uint8_t> reg_skip(max_rid, 0U);
    std::vector<uint8_t> seen(max_rid, 0U);

    for (uint32_t p = 0U; p < P; ++p) {
        const uint32_t r = p_reg[p];
        if (r == sentinel) continue;
        reg_size[r] += static_cast<double>(sn.piece_sec_cnt[p]) * cell_area_w[sn.piece_cell[p]];
        if (skip_piece_mask != nullptr && (*skip_piece_mask)[p] != 0U) {
            reg_skip[r] = 1U;
        }
        if (seen[r] == 0U) {
            seen[r] = 1U;
            reg_ocean[r] = sn.piece_is_ocean[p];
            reg_coast[r] = sn.piece_coastal[p];
        }
    }

    struct ContactRec {
        uint32_t nb;
        uint32_t bt_cnt[9];
    };
    std::vector<std::vector<ContactRec>> adj(max_rid);

    for (uint32_t pa = 0U; pa < P; ++pa) {
        const uint32_t ra = p_reg[pa];
        if (ra == sentinel || reg_skip[ra] != 0U) continue;
        const uint32_t e0 = sn.adj_off[pa];
        const uint32_t e1 = sn.adj_off[pa + 1U];
        for (uint32_t ei = e0; ei < e1; ++ei) {
            const GsysSupernodeAdjST& e = sn.adj_edges[ei];
            if (pa >= e.nb) continue;
            const uint32_t rb = p_reg[e.nb];
            if (rb == sentinel || reg_skip[rb] != 0U || ra == rb || reg_ocean[ra] != reg_ocean[rb]) {
                continue;
            }
            const uint8_t bt = (e.bt <= 8U) ? e.bt : 0U;
            auto add_contact = [&](uint32_t u, uint32_t v) {
                for (ContactRec& c : adj[u]) {
                    if (c.nb == v) {
                        c.bt_cnt[bt] += static_cast<uint32_t>(e.cnt);
                        return;
                    }
                }
                ContactRec nc{};
                nc.nb = v;
                nc.bt_cnt[bt] = static_cast<uint32_t>(e.cnt);
                adj[u].push_back(nc);
            };
            add_contact(ra, rb);
            add_contact(rb, ra);
        }
    }

    std::vector<uint32_t> parent(max_rid);
    for (uint32_t r = 0U; r < max_rid; ++r) parent[r] = r;
    auto find_root = [&](uint32_t x) {
        if (x >= max_rid) return x;
        while (parent[x] != x) {
            parent[x] = parent[parent[x]];
            x = parent[x];
        }
        return x;
    };

    struct HeapItem {
        double   sz;
        uint32_t rid;
        bool operator>(const HeapItem& o) const noexcept {
            if (sz != o.sz) return sz > o.sz;
            return rid > o.rid;
        }
    };
    std::priority_queue<HeapItem, std::vector<HeapItem>, std::greater<HeapItem>> pq;
    std::vector<uint8_t> is_forced(max_rid, 0U);
    const double thresh_d = static_cast<double>(threshold_sec);

    for (uint32_t r = 0U; r < max_rid; ++r) {
        if (reg_size[r] <= 0.0 || reg_skip[r] != 0U) continue;
        if (domain_mode == 0U && reg_ocean[r] != 0U) continue;
        if (domain_mode == 1U && reg_ocean[r] == 0U) continue;
        const bool forced = (explicit_force_mask != nullptr && r < explicit_force_mask->size() && (*explicit_force_mask)[r] != 0U);
        if (forced) {
            is_forced[r] = 1U;
            pq.push(HeapItem{0.0, r});
        } else if (reg_size[r] < thresh_d) {
            pq.push(HeapItem{reg_size[r], r});
        }
    }

    uint32_t absorbed = 0U;
    while (!pq.empty()) {
        const HeapItem top = pq.top();
        pq.pop();
        const uint32_t r = find_root(top.rid);
        if (reg_size[r] <= 0.0 || reg_skip[r] != 0U) continue;
        const double eff_sz = (is_forced[r] != 0U) ? 0.0 : reg_size[r];
        if (std::abs(eff_sz - top.sz) > 1.0e-9) continue;
        if (is_forced[r] == 0U && reg_size[r] >= thresh_d) continue;
        if (adj[r].empty()) continue;

        uint32_t best_nb = sentinel;
        std::tuple<uint32_t, uint32_t, int64_t, int64_t, double> best_key{};
        uint32_t best_raw_cost = 999999U;

        for (const ContactRec& rec : adj[r]) {
            const uint32_t nb = find_root(rec.nb);
            if (nb == r || reg_size[nb] <= 0.0 || reg_skip[nb] != 0U || reg_ocean[nb] != reg_ocean[r]) {
                continue;
            }
            uint32_t min_bt_cost = 999999U;
            uint32_t min_bt_len  = 0U;
            uint32_t tot_len     = 0U;
            for (int bt = 0; bt < 9; ++bt) {
                const uint32_t c = rec.bt_cnt[bt];
                if (c > 0U) {
                    tot_len += c;
                    const uint32_t cost = gsys_barrier_priority_01_fb(static_cast<uint8_t>(bt));
                    if (cost < min_bt_cost) {
                        min_bt_cost = cost;
                        min_bt_len  = c;
                    }
                }
            }
            if (min_bt_cost > max_barrier_cost) continue;
            const uint32_t zone_pen = (reg_coast[r] == reg_coast[nb]) ? 0U : 3U;
            const auto key = std::make_tuple(
                min_bt_cost + zone_pen,
                min_bt_cost,
                -static_cast<int64_t>(min_bt_len),
                -static_cast<int64_t>(tot_len),
                -reg_size[nb]
            );
            if (best_nb == sentinel || key < best_key) {
                best_key = key;
                best_raw_cost = min_bt_cost;
                best_nb = nb;
            }
        }

        if (best_nb == sentinel || best_raw_cost > max_barrier_cost) continue;

        parent[r] = best_nb;
        reg_size[best_nb] += reg_size[r];
        reg_size[r] = 0.0;
        is_forced[r] = 0U;
        if (reg_size[best_nb] >= 6.0) {
            is_forced[best_nb] = 0U;
        }
        ++absorbed;

        for (const ContactRec& rec : adj[r]) {
            const uint32_t other = find_root(rec.nb);
            if (other == r || other == best_nb || reg_size[other] <= 0.0 || reg_skip[other] != 0U) {
                continue;
            }
            auto merge_vec = [&](uint32_t dst_u, uint32_t tgt_v) {
                for (ContactRec& c : adj[dst_u]) {
                    if (find_root(c.nb) == tgt_v) {
                        c.nb = tgt_v;
                        for (int bt = 0; bt < 9; ++bt) c.bt_cnt[bt] += rec.bt_cnt[bt];
                        return;
                    }
                }
                ContactRec nc = rec;
                nc.nb = tgt_v;
                adj[dst_u].push_back(nc);
            };
            merge_vec(best_nb, other);
            merge_vec(other, best_nb);
        }
        adj[r].clear();

        if (reg_size[best_nb] < thresh_d) {
            pq.push(HeapItem{reg_size[best_nb], best_nb});
        }
    }

    for (uint32_t p = 0U; p < P; ++p) {
        if (p_reg[p] != sentinel) {
            p_reg[p] = find_root(p_reg[p]);
        }
    }
    return absorbed;
}

inline uint32_t gsys_absorb_slender_ribbons_01_fb(
    const StatePartitionConfigST& cfg,
    const GsysSupernodeGraphST& sn,
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<double>& cell_area_w,
    std::vector<uint32_t>& p_reg,
    uint16_t max_cells_override = 0U,
    const std::vector<uint8_t>* skip_piece_mask = nullptr
) {
    if (cfg.flag_enable_slender_absorb == 0U) {
        return 0U;
    }
    const uint32_t sentinel = std::numeric_limits<uint32_t>::max();
    const uint32_t max_slender_cells = (max_cells_override > 0U)
        ? static_cast<uint32_t>(max_cells_override)
        : static_cast<uint32_t>(cfg.slender_max_cells);
    const size_t n   = sn.cell_count;
    const uint32_t P = sn.p_total;
    uint32_t max_rid = 0U;
    for (const uint32_t r : p_reg) {
        if (r != sentinel && r >= max_rid) max_rid = r + 1U;
    }
    if (max_rid == 0U) return 0U;

    std::vector<uint8_t> reg_skip(max_rid, 0U);
    if (skip_piece_mask != nullptr) {
        for (uint32_t p = 0U; p < P; ++p) {
            if ((*skip_piece_mask)[p] != 0U && p_reg[p] != sentinel) {
                reg_skip[p_reg[p]] = 1U;
            }
        }
    }

    std::vector<uint8_t> cell_whole(n, 1U);
    std::vector<uint32_t> cell_owner(n, sentinel);
    for (size_t u = 0U; u < n; ++u) {
        const size_t base = u * 6U;
        const uint32_t r0 = p_reg[sn.sec_to_piece[base]];
        cell_owner[u] = r0;
        if (r0 == sentinel) {
            cell_whole[u] = 0U;
            continue;
        }
        for (size_t s = 1U; s < 6U; ++s) {
            if (p_reg[sn.sec_to_piece[base + s]] != r0) {
                cell_whole[u] = 0U;
                break;
            }
        }
    }

    std::vector<uint32_t> reg_core_cnt(max_rid, 0U);
    for (size_t u = 0U; u < n; ++u) {
        if (cell_whole[u] == 0U) continue;
        const uint32_t r0 = cell_owner[u];
        if (r0 == sentinel) continue;
        bool ok = true;
        for (int d = 0; d < 6; ++d) {
            const size_t v = static_cast<size_t>(nbr_tbl[u * 6U + static_cast<size_t>(d)]);
            if (cell_whole[v] == 0U || cell_owner[v] != r0) {
                ok = false;
                break;
            }
        }
        if (ok) {
            ++reg_core_cnt[r0];
        }
    }

    std::vector<uint32_t> reg_cells_cnt(max_rid, 0U);
    std::vector<double>   reg_eq_cells(max_rid, 0.0);
    std::vector<uint8_t> reg_ocean(max_rid, 0U);
    std::vector<uint8_t> reg_dom_bio(max_rid, 0U);
    {
        std::vector<uint32_t> order(P);
        for (uint32_t p = 0U; p < P; ++p) order[p] = p;
        std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) {
            if (p_reg[a] != p_reg[b]) return p_reg[a] < p_reg[b];
            return sn.piece_cell[a] < sn.piece_cell[b];
        });
        size_t i = 0U;
        while (i < P) {
            const uint32_t r = p_reg[order[i]];
            if (r == sentinel) {
                ++i;
                continue;
            }
            reg_ocean[r] = sn.piece_is_ocean[order[i]];
            std::array<uint32_t, 128> bio_hist{};
            uint32_t last_c = std::numeric_limits<uint32_t>::max();
            uint32_t u_cells = 0U;
            double eq_cells = 0.0;
            size_t j = i;
            while (j < P && p_reg[order[j]] == r) {
                const uint32_t p = order[j];
                const uint32_t c = sn.piece_cell[p];
                if (c != last_c) {
                    ++u_cells;
                    eq_cells += cell_area_w[c];
                    last_c = c;
                }
                const uint8_t b = sn.piece_biome[p] & 0x7FU;
                bio_hist[b] += static_cast<uint32_t>(sn.piece_sec_cnt[p]);
                ++j;
            }
            reg_cells_cnt[r] = u_cells;
            reg_eq_cells[r]  = eq_cells;
            uint32_t best_cnt = 0U;
            uint8_t best_b = 0U;
            for (size_t b = 0U; b < 128U; ++b) {
                if (bio_hist[b] > best_cnt) {
                    best_cnt = bio_hist[b];
                    best_b = static_cast<uint8_t>(b);
                }
            }
            reg_dom_bio[r] = best_b;
            i = j;
        }
    }

    std::vector<uint32_t> land_contact(max_rid, 0U);
    std::vector<uint32_t> sea_contact(max_rid, 0U);
    std::vector<uint8_t> soft_land_nb(max_rid, 0U);
    for (uint32_t pa = 0U; pa < P; ++pa) {
        const uint32_t ra = p_reg[pa];
        if (ra == sentinel || reg_ocean[ra] != 0U || reg_skip[ra] != 0U) continue;
        const uint32_t e0 = sn.adj_off[pa];
        const uint32_t e1 = sn.adj_off[pa + 1U];
        for (uint32_t ei = e0; ei < e1; ++ei) {
            const GsysSupernodeAdjST& e = sn.adj_edges[ei];
            const uint32_t rb = p_reg[e.nb];
            if (rb == sentinel || ra == rb) continue;
            if (reg_ocean[rb] != 0U) {
                sea_contact[ra] += static_cast<uint32_t>(e.cnt);
            } else if (reg_skip[rb] == 0U) {
                land_contact[ra] += static_cast<uint32_t>(e.cnt);
                if (e.bt == 0U || e.bt == static_cast<uint8_t>(BorderEdgeType::BIOME) ||
                    e.bt == static_cast<uint8_t>(BorderEdgeType::RADIATION)) {
                    soft_land_nb[ra] = 1U;
                }
            }
        }
    }

    std::vector<uint8_t> is_slender(max_rid, 0U);
    for (uint32_t r = 0U; r < max_rid; ++r) {
        if (reg_cells_cnt[r] == 0U || reg_ocean[r] != 0U || reg_skip[r] != 0U) continue;
        if (land_contact[r] == 0U || soft_land_nb[r] == 0U) continue;
        const uint32_t tot_ext = land_contact[r] + sea_contact[r];
        const double core_ratio = static_cast<double>(reg_core_cnt[r]) / static_cast<double>(reg_cells_cnt[r]);
        const double land_frac  = static_cast<double>(land_contact[r]) / static_cast<double>(std::max(1U, tot_ext));
        const bool is_rim = test_state_biome_mask_bit_st07(cfg.coastal_rim_mask_lo, cfg.coastal_rim_mask_hi, reg_dom_bio[r]);
        if (core_ratio < static_cast<double>(cfg.core_ratio_slender_thresh) &&
            (land_frac >= static_cast<double>(cfg.slender_land_contact_min) || is_rim)) {
            if (reg_eq_cells[r] <= static_cast<double>(max_slender_cells) || (max_cells_override == 0U && is_rim)) {
                is_slender[r] = 1U;
            }
        }
    }

    std::vector<uint8_t> slender_p(P, 0U);
    bool any_slender = false;
    for (uint32_t p = 0U; p < P; ++p) {
        if (p_reg[p] != sentinel && is_slender[p_reg[p]] != 0U) {
            slender_p[p] = 1U;
            any_slender = true;
        }
    }
    if (!any_slender) return 0U;

    std::vector<uint32_t> new_reg = p_reg;
    std::vector<uint8_t> assigned(P, 0U);
    for (uint32_t p = 0U; p < P; ++p) {
        assigned[p] = (slender_p[p] == 0U) ? 1U : 0U;
    }

    struct SeedNode {
        uint32_t prio;
        int32_t  neg_cnt;
        uint32_t pa;
        uint32_t src_reg;
    };
    std::vector<SeedNode> seeds;
    for (uint32_t pa = 0U; pa < P; ++pa) {
        if (slender_p[pa] == 0U) continue;
        bool found = false;
        uint32_t best_prio = 999999U;
        int32_t  best_neg  = 0;
        uint32_t best_src  = 0U;
        const uint32_t e0 = sn.adj_off[pa];
        const uint32_t e1 = sn.adj_off[pa + 1U];
        for (uint32_t ei = e0; ei < e1; ++ei) {
            const GsysSupernodeAdjST& e = sn.adj_edges[ei];
            if (slender_p[e.nb] != 0U || sn.piece_is_ocean[e.nb] != 0U) continue;
            if (new_reg[e.nb] == sentinel || reg_skip[new_reg[e.nb]] != 0U) continue;
            if (e.bt != 0U && e.bt != static_cast<uint8_t>(BorderEdgeType::BIOME) &&
                e.bt != static_cast<uint8_t>(BorderEdgeType::RADIATION)) {
                continue;
            }
            const uint32_t pr = gsys_barrier_priority_01_fb(e.bt);
            const int32_t  nc = -static_cast<int32_t>(e.cnt);
            if (!found || pr < best_prio || (pr == best_prio && nc < best_neg)) {
                found = true;
                best_prio = pr;
                best_neg  = nc;
                best_src  = new_reg[e.nb];
            }
        }
        if (found) seeds.push_back(SeedNode{best_prio, best_neg, pa, best_src});
    }

    std::sort(seeds.begin(), seeds.end(), [](const SeedNode& a, const SeedNode& b) {
        if (a.prio != b.prio) return a.prio < b.prio;
        if (a.neg_cnt != b.neg_cnt) return a.neg_cnt < b.neg_cnt;
        return a.pa < b.pa;
    });

    std::vector<uint32_t> q;
    q.reserve(seeds.size() * 2U);
    for (const SeedNode& s : seeds) {
        assigned[s.pa] = 1U;
        new_reg[s.pa]  = s.src_reg;
        q.push_back(s.pa);
    }

    size_t head = 0U;
    while (head < q.size()) {
        const uint32_t cur = q[head++];
        const uint32_t cr  = new_reg[cur];
        const uint32_t e0  = sn.adj_off[cur];
        const uint32_t e1  = sn.adj_off[cur + 1U];
        for (uint32_t ei = e0; ei < e1; ++ei) {
            const GsysSupernodeAdjST& e = sn.adj_edges[ei];
            if (assigned[e.nb] != 0U || sn.piece_is_ocean[e.nb] != 0U) continue;
            if (new_reg[e.nb] == sentinel) continue;
            if (e.bt == 0U || e.bt == static_cast<uint8_t>(BorderEdgeType::BIOME) ||
                e.bt == static_cast<uint8_t>(BorderEdgeType::RADIATION)) {
                assigned[e.nb] = 1U;
                new_reg[e.nb]  = cr;
                q.push_back(e.nb);
            }
        }
    }

    std::vector<uint8_t> touched(max_rid, 0U);
    std::vector<uint8_t> still_alive(max_rid, 0U);
    for (uint32_t p = 0U; p < P; ++p) {
        if (p_reg[p] == sentinel) continue;
        if (p_reg[p] != new_reg[p]) touched[p_reg[p]] = 1U;
        if (new_reg[p] != sentinel) still_alive[new_reg[p]] = 1U;
    }
    uint32_t absorbed = 0U;
    for (uint32_t r = 0U; r < max_rid; ++r) {
        if (touched[r] != 0U && still_alive[r] == 0U) ++absorbed;
    }
    p_reg.swap(new_reg);
    return absorbed;
}

// ----------------------------------------------------------------------------
// 島嶼整理: 近接極小島(<=3c, 海1ホップ)の対岸編入 ＆ 小島連鎖(<=18c, 海4ホップ)の諸島化
// ----------------------------------------------------------------------------
inline void gsys_organize_islands_01_fb(
    const StatePartitionConfigST& cfg,
    const GsysSupernodeGraphST& sn,
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<double>& cell_xyz,
    const std::vector<uint8_t>& is_ocean,
    const std::vector<int32_t>& lm_id,
    const std::vector<uint32_t>& lm_sz,
    bool has_ocean,
    std::vector<uint32_t>& p_reg,
    std::vector<int32_t>& out_piece_annex_anchor,
    std::vector<uint8_t>& out_piece_is_archipelago,
    StatePartitionMetricsST& metrics
) {
    const size_t n   = sn.cell_count;
    const uint32_t P = sn.p_total;
    const size_t num_lm = lm_sz.size();
    const uint32_t sentinel = std::numeric_limits<uint32_t>::max();

    out_piece_annex_anchor.assign(P, -1);
    out_piece_is_archipelago.assign(P, 0U);
    metrics.annexed_coastal_islets      = 0U;
    metrics.archipelago_states          = 0U;
    metrics.archipelago_islands_grouped = 0U;

    if (!has_ocean || num_lm <= 1U) {
        return;
    }

    // 1. 本土対岸編入 (<= coastal_islet_max_cells && 海 <= coastal_islet_max_sea_hops)
    std::vector<int32_t> lm_anchor_cell(num_lm, -1);
    if (cfg.coastal_islet_max_cells > 0U) {
        std::vector<std::vector<uint32_t>> lm_cells(num_lm);
        for (size_t u = 0U; u < n; ++u) {
            if (lm_id[u] >= 0) {
                lm_cells[static_cast<size_t>(lm_id[u])].push_back(static_cast<uint32_t>(u));
            }
        }

        const int32_t max_steps = static_cast<int32_t>(cfg.coastal_islet_max_sea_hops) + 1;
        std::vector<int32_t> dist_stamp(n, -1);
        std::vector<int32_t> dist_val(n, 999);
        int32_t stamp_id = 0;

        for (size_t lid = 0U; lid < num_lm; ++lid) {
            if (lm_sz[lid] == 0U || lm_sz[lid] > static_cast<uint32_t>(cfg.coastal_islet_max_cells)) {
                continue;
            }
            ++stamp_id;
            std::queue<uint32_t> q;
            for (const uint32_t u : lm_cells[lid]) {
                dist_stamp[u] = stamp_id;
                dist_val[u]   = 0;
                q.push(u);
            }
            int32_t best_step   = 999;
            uint32_t best_lm_sz = 0U;
            int32_t best_cell   = -1;

            while (!q.empty()) {
                const uint32_t cur = q.front();
                q.pop();
                const int32_t du = dist_val[cur];
                if (du >= best_step || du >= max_steps) continue;

                for (int d = 0; d < 6; ++d) {
                    const uint32_t nb = static_cast<uint32_t>(nbr_tbl[static_cast<size_t>(cur) * 6U + static_cast<size_t>(d)]);
                    const int32_t nd = du + 1;
                    if (is_ocean[nb] == 0U) {
                        const int32_t nb_lid = lm_id[nb];
                        if (nb_lid >= 0 && static_cast<size_t>(nb_lid) != lid &&
                            lm_sz[static_cast<size_t>(nb_lid)] > static_cast<uint32_t>(cfg.coastal_islet_max_cells)) {
                            const uint32_t tsz = lm_sz[static_cast<size_t>(nb_lid)];
                            if (nd < best_step ||
                                (nd == best_step && (tsz > best_lm_sz || (tsz == best_lm_sz && static_cast<int32_t>(nb) < best_cell)))) {
                                best_step  = nd;
                                best_lm_sz = tsz;
                                best_cell  = static_cast<int32_t>(nb);
                            }
                        }
                    } else if (nd < max_steps) {
                        if (dist_stamp[nb] != stamp_id || dist_val[nb] > nd) {
                            dist_stamp[nb] = stamp_id;
                            dist_val[nb]   = nd;
                            q.push(nb);
                        }
                    }
                }
            }

            if (best_cell >= 0) {
                lm_anchor_cell[lid] = best_cell;
                ++metrics.annexed_coastal_islets;
            }
        }

        for (uint32_t p = 0U; p < P; ++p) {
            if (sn.piece_is_ocean[p] != 0U) continue;
            const int32_t lid = lm_id[sn.piece_cell[p]];
            if (lid >= 0 && lm_anchor_cell[static_cast<size_t>(lid)] >= 0) {
                out_piece_annex_anchor[p] = lm_anchor_cell[static_cast<size_t>(lid)];
                p_reg[p] = sentinel;
            }
        }
    }

    // 2. 小島群の諸島ステート化 (<= archipelago_max_island_cells && 海 <= archipelago_max_sea_hops)
    if (cfg.flag_enable_archipelago_grouping != 0U && cfg.archipelago_max_island_cells > 0U) {
        std::vector<uint8_t> is_arch_cand(num_lm, 0U);
        std::vector<std::vector<uint32_t>> cand_cells(num_lm);
        for (size_t lid = 0U; lid < num_lm; ++lid) {
            if (lm_anchor_cell[lid] < 0 && lm_sz[lid] > 0U &&
                lm_sz[lid] <= static_cast<uint32_t>(cfg.archipelago_max_island_cells)) {
                is_arch_cand[lid] = 1U;
            }
        }
        for (size_t u = 0U; u < n; ++u) {
            const int32_t lid = lm_id[u];
            if (lid >= 0 && is_arch_cand[static_cast<size_t>(lid)] != 0U) {
                cand_cells[static_cast<size_t>(lid)].push_back(static_cast<uint32_t>(u));
            }
        }

        std::vector<std::array<double, 3>> lm_cen(num_lm, {{0.0, 0.0, 0.0}});
        for (size_t lid = 0U; lid < num_lm; ++lid) {
            if (is_arch_cand[lid] == 0U || cand_cells[lid].empty()) continue;
            double sx = 0.0, sy = 0.0, sz = 0.0;
            for (const uint32_t u : cand_cells[lid]) {
                sx += cell_xyz[static_cast<size_t>(u) * 3U + 0U];
                sy += cell_xyz[static_cast<size_t>(u) * 3U + 1U];
                sz += cell_xyz[static_cast<size_t>(u) * 3U + 2U];
            }
            const double len = std::sqrt(sx * sx + sy * sy + sz * sz);
            if (len > 1.0e-12) {
                lm_cen[lid] = {{sx / len, sy / len, sz / len}};
            }
        }

        std::vector<uint32_t> lm_parent(num_lm);
        std::vector<uint32_t> grp_cells_dsu(num_lm, 0U);
        std::vector<std::vector<uint32_t>> grp_members(num_lm);
        for (size_t i = 0U; i < num_lm; ++i) {
            lm_parent[i] = static_cast<uint32_t>(i);
            if (is_arch_cand[i] != 0U) {
                grp_cells_dsu[i] = lm_sz[i];
                grp_members[i].push_back(static_cast<uint32_t>(i));
            }
        }
        auto find_lm = [&](uint32_t x) {
            while (lm_parent[x] != x) {
                lm_parent[x] = lm_parent[lm_parent[x]];
                x = lm_parent[x];
            }
            return x;
        };

        const double cell_per_chord = static_cast<double>(cfg.map_width) / (2.0 * std::numbers::pi);
        const double max_chord_sq = (cfg.archipelago_max_span_cells > 0U)
            ? std::pow(static_cast<double>(cfg.archipelago_max_span_cells) / std::max(1.0, cell_per_chord), 2.0)
            : 1.0e9;
        const uint32_t max_arch_cells = (cfg.archipelago_max_total_cells > 0U)
            ? static_cast<uint32_t>(cfg.archipelago_max_total_cells)
            : std::numeric_limits<uint32_t>::max();

        auto try_unite_lm = [&](uint32_t lid_a, uint32_t lid_b) {
            uint32_t ra = find_lm(lid_a);
            uint32_t rb = find_lm(lid_b);
            if (ra == rb) return;
            if (grp_cells_dsu[ra] + grp_cells_dsu[rb] > max_arch_cells) return;
            for (const uint32_t ma : grp_members[ra]) {
                for (const uint32_t mb : grp_members[rb]) {
                    const double dx = lm_cen[ma][0] - lm_cen[mb][0];
                    const double dy = lm_cen[ma][1] - lm_cen[mb][1];
                    const double dz = lm_cen[ma][2] - lm_cen[mb][2];
                    if (dx * dx + dy * dy + dz * dz > max_chord_sq) {
                        return;
                    }
                }
            }
            if (grp_members[ra].size() < grp_members[rb].size()) {
                std::swap(ra, rb);
            }
            lm_parent[rb] = ra;
            grp_cells_dsu[ra] += grp_cells_dsu[rb];
            grp_members[ra].insert(grp_members[ra].end(), grp_members[rb].begin(), grp_members[rb].end());
            grp_members[rb].clear();
        };

        const int32_t max_arch_steps = static_cast<int32_t>(cfg.archipelago_max_sea_hops) + 1;
        std::vector<int32_t> astamp(n, -1);
        std::vector<int32_t> adist(n, 999);
        int32_t a_sid = 0;

        for (size_t lid = 0U; lid < num_lm; ++lid) {
            if (is_arch_cand[lid] == 0U) continue;
            ++a_sid;
            std::queue<uint32_t> q;
            for (const uint32_t u : cand_cells[lid]) {
                astamp[u] = a_sid;
                adist[u]  = 0;
                q.push(u);
            }
            while (!q.empty()) {
                const uint32_t cur = q.front();
                q.pop();
                const int32_t du = adist[cur];
                if (du >= max_arch_steps) continue;
                for (int d = 0; d < 6; ++d) {
                    const uint32_t nb = static_cast<uint32_t>(nbr_tbl[static_cast<size_t>(cur) * 6U + static_cast<size_t>(d)]);
                    const int32_t nd = du + 1;
                    if (is_ocean[nb] == 0U) {
                        const int32_t nb_lid = lm_id[nb];
                        if (nb_lid >= 0 && static_cast<size_t>(nb_lid) != lid && is_arch_cand[static_cast<size_t>(nb_lid)] != 0U) {
                            try_unite_lm(static_cast<uint32_t>(lid), static_cast<uint32_t>(nb_lid));
                        }
                    } else if (nd < max_arch_steps) {
                        if (astamp[nb] != a_sid || adist[nb] > nd) {
                            astamp[nb] = a_sid;
                            adist[nb]  = nd;
                            q.push(nb);
                        }
                    }
                }
            }
        }

        std::vector<uint32_t> grp_cnt(num_lm, 0U);
        for (size_t lid = 0U; lid < num_lm; ++lid) {
            if (is_arch_cand[lid] != 0U) {
                ++grp_cnt[find_lm(static_cast<uint32_t>(lid))];
            }
        }

        uint32_t max_rid = 0U;
        for (uint32_t p = 0U; p < P; ++p) {
            if (p_reg[p] != sentinel && p_reg[p] >= max_rid) max_rid = p_reg[p] + 1U;
        }
        std::vector<uint32_t> grp_rid(num_lm, sentinel);
        for (size_t lid = 0U; lid < num_lm; ++lid) {
            if (is_arch_cand[lid] == 0U) continue;
            const uint32_t root = find_lm(static_cast<uint32_t>(lid));
            if (grp_cnt[root] >= 2U) {
                if (grp_rid[root] == sentinel) {
                    grp_rid[root] = max_rid++;
                    ++metrics.archipelago_states;
                }
                ++metrics.archipelago_islands_grouped;
            }
        }

        for (uint32_t p = 0U; p < P; ++p) {
            if (sn.piece_is_ocean[p] != 0U || p_reg[p] == sentinel) continue;
            const int32_t lid = lm_id[sn.piece_cell[p]];
            if (lid >= 0 && is_arch_cand[static_cast<size_t>(lid)] != 0U) {
                const uint32_t root = find_lm(static_cast<uint32_t>(lid));
                if (grp_rid[root] != sentinel) {
                    p_reg[p] = grp_rid[root];
                    out_piece_is_archipelago[p] = 1U;
                }
            }
        }
    }
}

inline void gsys_cleanup_contiguous_regions_01_fb(
    const StatePartitionConfigST& cfg,
    const GsysSupernodeGraphST& sn,
    const std::vector<double>& cell_area_w,
    const std::vector<uint8_t>& skip_piece_mask,
    std::vector<uint32_t>& p_state,
    uint32_t& out_active_states
) {
    const uint32_t sentinel = std::numeric_limits<uint32_t>::max();
    const uint32_t P = sn.p_total;
    std::vector<uint8_t> visited(P, 0U);
    std::vector<uint32_t> comp(P, sentinel);
    std::vector<uint32_t> q;
    q.reserve(1024U);

    // 諸島ステートと編入極小島を除外した連続通常区画の非連結断片分離
    uint32_t max_existing = 0U;
    for (uint32_t p = 0U; p < P; ++p) {
        if (p_state[p] != sentinel && p_state[p] >= max_existing) {
            max_existing = p_state[p] + 1U;
        }
    }
    uint32_t next_id = max_existing;

    for (uint32_t p = 0U; p < P; ++p) {
        if (p_state[p] == sentinel || skip_piece_mask[p] != 0U) {
            comp[p] = p_state[p];
            visited[p] = 1U;
        }
    }
    for (uint32_t st = 0U; st < P; ++st) {
        if (visited[st] != 0U) continue;
        visited[st] = 1U;
        comp[st] = next_id;
        const uint32_t s0 = p_state[st];
        const uint8_t  o0 = sn.piece_is_ocean[st];
        q.clear();
        q.push_back(st);
        size_t head = 0U;
        while (head < q.size()) {
            const uint32_t cur = q[head++];
            const uint32_t e0 = sn.adj_off[cur];
            const uint32_t e1 = sn.adj_off[cur + 1U];
            for (uint32_t ei = e0; ei < e1; ++ei) {
                const uint32_t nb = sn.adj_edges[ei].nb;
                if (visited[nb] == 0U && p_state[nb] == s0 && sn.piece_is_ocean[nb] == o0) {
                    visited[nb] = 1U;
                    comp[nb] = next_id;
                    q.push_back(nb);
                }
            }
        }
        ++next_id;
    }
    p_state.swap(comp);

    (void)gsys_greedy_absorb_regions_01_fb(
        sn, cell_area_w, p_state, static_cast<uint32_t>(cfg.micro_land_min_sectors), 0U, 12U, nullptr, &skip_piece_mask
    );
    (void)gsys_greedy_absorb_regions_01_fb(
        sn, cell_area_w, p_state, static_cast<uint32_t>(cfg.micro_sea_min_sectors), 1U, 12U, nullptr, &skip_piece_mask
    );
    out_active_states = gsys_renumber_compact_with_skip_01_fb(p_state, sentinel);
}

// ----------------------------------------------------------------------------
// Stage 1 -> Stage 2 -> Stage 3: 段階的ステップアップ細分化＋バイパス制御
// ----------------------------------------------------------------------------
inline void gsys_subdivide_stage_01_fb(
    const StatePartitionConfigST& cfg,
    uint32_t stage_idx, // 0..split_merge_cycles-1
    const GsysSupernodeGraphST& sn,
    const std::vector<uint8_t>& biome,
    const std::vector<uint8_t>& is_ocean,
    const std::vector<uint8_t>& is_coastal_sea,
    const std::vector<double>& cell_xyz,
    const std::vector<double>& cell_area_w,
    const std::vector<double>& cell_noise,
    const std::vector<int32_t>& piece_annex_anchor,
    const std::vector<uint8_t>& piece_is_archipelago,
    const std::vector<uint8_t>& skip_contiguous_mask,
    std::vector<uint32_t>& p_state,
    uint32_t& io_cur_states
) {
    const size_t n   = sn.cell_count;
    const uint32_t P = sn.p_total;
    const uint32_t sentinel = std::numeric_limits<uint32_t>::max();
    const uint32_t c_idx = std::min<uint32_t>(stage_idx, 2U);

    const double t_hab   = static_cast<double>(cfg.cycle_target_area[c_idx]);
    const double t_harsh = static_cast<double>(cfg.stage_target_harsh_cells[c_idx]);
    const double t_csea  = static_cast<double>(cfg.stage_target_coastal_sea_cells[c_idx]);
    const double t_osea  = static_cast<double>(cfg.stage_target_open_ocean_cells[c_idx]);
    const double min_m_a = static_cast<double>(cfg.cycle_min_merge_area[c_idx]);

    std::vector<double> t_stage(n, t_harsh);
    std::vector<double> w_move(n, 1.0);
    for (size_t u = 0U; u < n; ++u) {
        double tv = t_harsh;
        if (is_ocean[u] != 0U) {
            tv = (is_coastal_sea[u] != 0U) ? t_csea : t_osea;
        } else if (test_state_biome_mask_bit_st07(cfg.habitable_biome_mask_lo, cfg.habitable_biome_mask_hi, biome[u])) {
            tv = t_hab;
        }
        tv = std::max(4.0, tv);
        t_stage[u] = tv;
        w_move[u]  = 1.0 / std::sqrt(tv);
    }

    std::vector<std::vector<uint32_t>> reg_nodes(io_cur_states);
    std::vector<uint8_t> reg_is_arch(io_cur_states, 0U);
    std::vector<uint8_t> reg_is_ocean(io_cur_states, 0U);
    std::vector<double>  reg_area_ratio(io_cur_states, 0.0);
    std::vector<double>  reg_sph_area(io_cur_states, 0.0);
    std::vector<double>  reg_cx(io_cur_states, 0.0), reg_cy(io_cur_states, 0.0), reg_cz(io_cur_states, 0.0);
    std::vector<uint32_t> reg_intact(io_cur_states, 0U);

    for (uint32_t p = 0U; p < P; ++p) {
        if (piece_annex_anchor[p] >= 0 || p_state[p] == sentinel) continue;
        const uint32_t r = p_state[p];
        reg_nodes[r].push_back(p);
        reg_is_ocean[r] = sn.piece_is_ocean[p];
        if (piece_is_archipelago[p] != 0U) reg_is_arch[r] = 1U;
        const size_t u = static_cast<size_t>(sn.piece_cell[p]);
        const double w_sec = static_cast<double>(sn.piece_sec_cnt[p]) * cell_area_w[u];
        reg_area_ratio[r] += w_sec / (6.0 * t_stage[u]);
        reg_sph_area[r]   += w_sec / 6.0;
        reg_cx[r] += cell_xyz[u * 3U + 0U] * w_sec;
        reg_cy[r] += cell_xyz[u * 3U + 1U] * w_sec;
        reg_cz[r] += cell_xyz[u * 3U + 2U] * w_sec;
    }
    for (size_t u = 0U; u < n; ++u) {
        const size_t b = u * 6U;
        const uint32_t s0 = p_state[sn.sec_to_piece[b]];
        if (s0 == sentinel || s0 >= io_cur_states) continue;
        bool same = true;
        for (size_t k = 1U; k < 6U; ++k) {
            if (p_state[sn.sec_to_piece[b + k]] != s0) { same = false; break; }
        }
        if (same) ++reg_intact[s0];
    }

    // 細長ステート (aspect > slender_aspect_merge_thresh) は面積比1.5未満でも 2 分割対象にする
    std::vector<double> reg_aspect(io_cur_states, 1.0);
    const double cell_scale = static_cast<double>(cfg.map_height) / std::numbers::pi;
    for (uint32_t r = 0U; r < io_cur_states; ++r) {
        if (reg_is_ocean[r] != 0U || reg_is_arch[r] != 0U || reg_nodes[r].size() < 4U) continue;
        double nx = reg_cx[r], ny = reg_cy[r], nz = reg_cz[r];
        const double len = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (len > 1.0e-12) { nx /= len; ny /= len; nz /= len; }
        else { continue; }
        const double ux = (std::abs(nz) < 0.9) ? 0.0 : 1.0;
        const double uz = (std::abs(nz) < 0.9) ? 1.0 : 0.0;
        double t1x = -uz * ny;
        double t1y = uz * nx - ux * nz;
        double t1z = ux * ny;
        const double t1n = std::sqrt(t1x * t1x + t1y * t1y + t1z * t1z);
        if (t1n <= 1.0e-12) continue;
        t1x /= t1n; t1y /= t1n; t1z /= t1n;
        const double t2x = ny * t1z - nz * t1y;
        const double t2y = nz * t1x - nx * t1z;
        const double t2z = nx * t1y - ny * t1x;
        double mx = 0.0, my = 0.0;
        const double inv_n = 1.0 / static_cast<double>(reg_nodes[r].size());
        for (const uint32_t p : reg_nodes[r]) {
            const size_t c = static_cast<size_t>(sn.piece_cell[p]);
            const double px = cell_xyz[c * 3U + 0U], py = cell_xyz[c * 3U + 1U], pz = cell_xyz[c * 3U + 2U];
            mx += (px * t1x + py * t1y + pz * t1z) * cell_scale;
            my += (px * t2x + py * t2y + pz * t2z) * cell_scale;
        }
        mx *= inv_n; my *= inv_n;
        double sxx = 0.0, syy = 0.0, sxy = 0.0;
        for (const uint32_t p : reg_nodes[r]) {
            const size_t c = static_cast<size_t>(sn.piece_cell[p]);
            const double px = cell_xyz[c * 3U + 0U], py = cell_xyz[c * 3U + 1U], pz = cell_xyz[c * 3U + 2U];
            const double dx = (px * t1x + py * t1y + pz * t1z) * cell_scale - mx;
            const double dy = (px * t2x + py * t2y + pz * t2z) * cell_scale - my;
            sxx += dx * dx; syy += dy * dy; sxy += dx * dy;
        }
        sxx *= inv_n; syy *= inv_n; sxy *= inv_n;
        const double tr = sxx + syy;
        const double diff = sxx - syy;
        const double disc = std::sqrt(std::max(0.0, diff * diff + 4.0 * sxy * sxy));
        const double lmax = 0.5 * (tr + disc);
        const double lmin = std::max(0.25, 0.5 * (tr - disc));
        reg_aspect[r] = std::sqrt(std::max(1.0, lmax / lmin));
    }

    std::vector<uint32_t> reg_stamp(P, sentinel);
    std::vector<double>   best_dist(P, 1.0e30);
    std::vector<uint32_t> cluster_id(P, 0U);

    struct DjkNode {
        double   d;
        double   bar;
        double   mdr;
        uint32_t ck;
        uint32_t p;
        bool operator>(const DjkNode& o) const noexcept {
            if (d != o.d) return d > o.d;
            return p > o.p;
        }
    };
    std::priority_queue<DjkNode, std::vector<DjkNode>, std::greater<DjkNode>> pq;
    const double noise_amp = static_cast<double>(cfg.noise_amplitude);
    const double eq_cell_rad = std::sqrt(
        (std::numbers::pi / static_cast<double>(cfg.map_height)) *
        (2.0 * std::numbers::pi / static_cast<double>(cfg.map_width))
    );
    const double inv_eq_cell_rad = 1.0 / std::max(1.0e-12, eq_cell_rad);
    const bool use_sph_geo = (cfg.flag_enable_spherical_correction != 0U);

    auto sphere_dist_cells = [&](uint32_t a, uint32_t b) noexcept -> double {
        const size_t ia = static_cast<size_t>(a) * 3U;
        const size_t ib = static_cast<size_t>(b) * 3U;
        const double dot = std::clamp(
            cell_xyz[ia + 0U] * cell_xyz[ib + 0U] +
            cell_xyz[ia + 1U] * cell_xyz[ib + 1U] +
            cell_xyz[ia + 2U] * cell_xyz[ib + 2U], -1.0, 1.0);
        return std::acos(dot) * inv_eq_cell_rad;
    };

    auto get_pen = [&](uint8_t bt, const float* base_arr) -> double {
        if (bt == static_cast<uint8_t>(BorderEdgeType::BIOME) && cfg.flag_soft_biome_for_gas_giant != 0U) {
            return static_cast<double>(cfg.gas_giant_biome_penalty);
        }
        const uint8_t idx = (bt <= 8U) ? bt : 0U;
        return static_cast<double>(base_arr[idx]);
    };

    auto run_ss = [&](uint32_t seed_p, uint32_t cur_rid) {
        const uint32_t cs = sn.piece_cell[seed_p];
        best_dist[seed_p] = 0.0;
        pq.push(DjkNode{0.0, 0.0, 0.0, 0U, seed_p});
        while (!pq.empty()) {
            const DjkNode top = pq.top();
            pq.pop();
            if (top.d > best_dist[top.p]) continue;
            const uint32_t cu = sn.piece_cell[top.p];
            const double wu = w_move[cu];
            const double nu = cell_noise[cu];
            const uint32_t e0 = sn.adj_off[top.p];
            const uint32_t e1 = sn.adj_off[top.p + 1U];
            for (uint32_t ei = e0; ei < e1; ++ei) {
                const GsysSupernodeAdjST& e = sn.adj_edges[ei];
                if (reg_stamp[e.nb] != cur_rid) continue;
                const uint32_t cv = sn.piece_cell[e.nb];
                const double base_step = 0.5 * (wu + w_move[cv]);
                double nd = 0.0, next_bar = top.bar, next_mdr = top.mdr;
                if (use_sph_geo) {
                    const double edge_geo = sphere_dist_cells(cu, cv);
                    const double bar_add  = (e.bt == 0U) ? 0.0 : (base_step * get_pen(e.bt, cfg.seed_rel_penalty));
                    next_bar = top.bar + bar_add;
                    if (e.bt == 0U) {
                        next_mdr = top.mdr + edge_geo * base_step * noise_amp * 0.5 * (nu + cell_noise[cv]);
                    }
                    const double geo_d = sphere_dist_cells(cs, cv) * 0.5 * (w_move[cs] + w_move[cv]);
                    const double raw_d = geo_d + next_mdr + next_bar;
                    const double min_step = std::max(1.0e-4, 0.25 * edge_geo * base_step + bar_add);
                    nd = std::max(top.d + min_step, raw_d);
                } else {
                    const double step = (e.bt == 0U)
                        ? base_step * (1.0 + noise_amp * 0.5 * (nu + cell_noise[cv]))
                        : base_step * (1.0 + get_pen(e.bt, cfg.seed_rel_penalty));
                    nd = top.d + step;
                }
                if (nd < best_dist[e.nb]) {
                    best_dist[e.nb] = nd;
                    pq.push(DjkNode{nd, next_bar, next_mdr, 0U, e.nb});
                }
            }
        }
    };

    auto run_ms = [&](const std::vector<uint32_t>& seeds, const std::vector<uint32_t>& nodes, uint32_t cur_rid) {
        for (const uint32_t p : nodes) {
            best_dist[p]  = 1.0e30;
            cluster_id[p] = 0U;
        }
        for (uint32_t k = 0U; k < static_cast<uint32_t>(seeds.size()); ++k) {
            const uint32_t sp = seeds[k];
            best_dist[sp]  = 0.0;
            cluster_id[sp] = k;
            pq.push(DjkNode{0.0, 0.0, 0.0, k, sp});
        }
        while (!pq.empty()) {
            const DjkNode top = pq.top();
            pq.pop();
            if (top.d > best_dist[top.p]) continue;
            const uint32_t cu = sn.piece_cell[top.p];
            const uint32_t cs = sn.piece_cell[seeds[top.ck]];
            const double wu = w_move[cu];
            const double nu = cell_noise[cu];
            const uint32_t e0 = sn.adj_off[top.p];
            const uint32_t e1 = sn.adj_off[top.p + 1U];
            for (uint32_t ei = e0; ei < e1; ++ei) {
                const GsysSupernodeAdjST& e = sn.adj_edges[ei];
                if (reg_stamp[e.nb] != cur_rid) continue;
                const uint32_t cv = sn.piece_cell[e.nb];
                const double base_step = 0.5 * (wu + w_move[cv]);
                double nd = 0.0, next_bar = top.bar, next_mdr = top.mdr;
                if (use_sph_geo) {
                    const double edge_geo = sphere_dist_cells(cu, cv);
                    const double bar_add  = (e.bt == 0U) ? 0.0 : (base_step * get_pen(e.bt, cfg.assign_rel_penalty));
                    next_bar = top.bar + bar_add;
                    if (e.bt == 0U) {
                        next_mdr = top.mdr + edge_geo * base_step * noise_amp * 0.5 * (nu + cell_noise[cv]);
                    }
                    const double geo_d = sphere_dist_cells(cs, cv) * 0.5 * (w_move[cs] + w_move[cv]);
                    const double raw_d = geo_d + next_mdr + next_bar;
                    const double min_step = std::max(1.0e-4, 0.25 * edge_geo * base_step + bar_add);
                    nd = std::max(top.d + min_step, raw_d);
                } else {
                    const double step = (e.bt == 0U)
                        ? base_step * (1.0 + noise_amp * 0.5 * (nu + cell_noise[cv]))
                        : base_step * (1.0 + get_pen(e.bt, cfg.assign_rel_penalty));
                    nd = top.d + step;
                }
                if (nd < best_dist[e.nb]) {
                    best_dist[e.nb]  = nd;
                    cluster_id[e.nb] = top.ck;
                    pq.push(DjkNode{nd, next_bar, next_mdr, top.ck, e.nb});
                }
            }
        }
    };

    std::vector<uint32_t> next_p_state(P, sentinel);
    uint32_t next_sid = 0U;

    for (uint32_t r = 0U; r < io_cur_states; ++r) {
        const auto& nodes = reg_nodes[r];
        if (nodes.empty()) continue;
        const long k_parts_l = std::max(1L, std::lround(reg_area_ratio[r]));
        uint32_t k_parts = (reg_is_arch[r] != 0U) ? 1U : static_cast<uint32_t>(k_parts_l);
        if (reg_is_arch[r] == 0U && reg_is_ocean[r] == 0U &&
            reg_aspect[r] > static_cast<double>(cfg.slender_aspect_merge_thresh) &&
            reg_sph_area[r] >= 2.0 * min_m_a && reg_intact[r] >= 4U) {
            k_parts = std::max<uint32_t>(k_parts, 2U);
        }

        if (k_parts <= 1U || nodes.size() < 8U) {
            for (const uint32_t p : nodes) next_p_state[p] = next_sid;
            ++next_sid;
            continue;
        }

        for (const uint32_t p : nodes) {
            reg_stamp[p] = r;
            best_dist[p] = 1.0e30;
        }

        double mx = 0.0, my = 0.0, mz = 0.0;
        for (const uint32_t p : nodes) {
            const size_t c = static_cast<size_t>(sn.piece_cell[p]);
            const double wp = static_cast<double>(sn.piece_sec_cnt[p]) * cell_area_w[c];
            mx += cell_xyz[c * 3U + 0U] * wp;
            my += cell_xyz[c * 3U + 1U] * wp;
            mz += cell_xyz[c * 3U + 2U] * wp;
        }
        const double mlen = std::sqrt(mx * mx + my * my + mz * mz);
        if (mlen > 1.0e-12) {
            mx /= mlen; my /= mlen; mz /= mlen;
        }
        uint32_t seed0 = nodes[0];
        double best_dot = -1.0e9;
        for (const uint32_t p : nodes) {
            const size_t c = static_cast<size_t>(sn.piece_cell[p]);
            const double dot = cell_xyz[c * 3U + 0U] * mx + cell_xyz[c * 3U + 1U] * my + cell_xyz[c * 3U + 2U] * mz;
            if (dot > best_dot) {
                best_dot = dot;
                seed0 = p;
            }
        }

        std::vector<uint32_t> seeds;
        seeds.reserve(k_parts);
        seeds.push_back(seed0);
        run_ss(seed0, r);

        for (uint32_t m = 1U; m < k_parts; ++m) {
            uint32_t far_p = sentinel;
            double far_d = -1.0;
            for (const uint32_t p : nodes) {
                if (best_dist[p] < 1.0e29 && best_dist[p] > far_d) {
                    far_d = best_dist[p];
                    far_p = p;
                }
            }
            if (far_p == sentinel || far_d <= 0.0) break;
            bool dup = false;
            for (const uint32_t s : seeds) {
                if (s == far_p) { dup = true; break; }
            }
            if (dup) break;
            seeds.push_back(far_p);
            run_ss(far_p, r);
        }

        run_ms(seeds, nodes, r);

        for (uint8_t iter = 0U; iter < cfg.lloyd_iterations; ++iter) {
            const size_t k_cnt = seeds.size();
            std::vector<double> sx(k_cnt, 0.0), sy(k_cnt, 0.0), sz(k_cnt, 0.0);
            std::vector<uint32_t> sc(k_cnt, 0U);
            for (const uint32_t p : nodes) {
                const uint32_t ck = cluster_id[p];
                const size_t c = static_cast<size_t>(sn.piece_cell[p]);
                const double wp = static_cast<double>(sn.piece_sec_cnt[p]) * cell_area_w[c];
                sx[ck] += cell_xyz[c * 3U + 0U] * wp;
                sy[ck] += cell_xyz[c * 3U + 1U] * wp;
                sz[ck] += cell_xyz[c * 3U + 2U] * wp;
                ++sc[ck];
            }
            for (size_t ck = 0U; ck < k_cnt; ++ck) {
                const double len = std::sqrt(sx[ck] * sx[ck] + sy[ck] * sy[ck] + sz[ck] * sz[ck]);
                if (len > 1.0e-12) {
                    sx[ck] /= len; sy[ck] /= len; sz[ck] /= len;
                }
            }

            std::vector<uint32_t> best_p(k_cnt, sentinel);
            std::vector<double>   best_d(k_cnt, -1.0e9);
            for (const uint32_t p : nodes) {
                const uint32_t ck = cluster_id[p];
                const size_t c = static_cast<size_t>(sn.piece_cell[p]);
                const double dot = cell_xyz[c * 3U + 0U] * sx[ck] + cell_xyz[c * 3U + 1U] * sy[ck] + cell_xyz[c * 3U + 2U] * sz[ck];
                if (dot > best_d[ck]) {
                    best_d[ck] = dot;
                    best_p[ck] = p;
                }
            }

            std::vector<uint32_t> next_seeds;
            next_seeds.reserve(k_cnt);
            for (size_t ck = 0U; ck < k_cnt; ++ck) {
                if (sc[ck] == 0U || best_p[ck] == sentinel) continue;
                bool dup = false;
                for (const uint32_t ns : next_seeds) {
                    if (ns == best_p[ck]) { dup = true; break; }
                }
                if (!dup) next_seeds.push_back(best_p[ck]);
            }
            if (next_seeds.empty()) break;
            seeds.swap(next_seeds);
            run_ms(seeds, nodes, r);
        }

        uint32_t max_ck = 0U;
        for (const uint32_t p : nodes) {
            next_p_state[p] = next_sid + cluster_id[p];
            if (cluster_id[p] > max_ck) max_ck = cluster_id[p];
        }
        next_sid += max_ck + 1U;
    }

    p_state.swap(next_p_state);
    gsys_cleanup_contiguous_regions_01_fb(cfg, sn, cell_area_w, skip_contiguous_mask, p_state, io_cur_states);
}

// ----------------------------------------------------------------------------
// Anti-Double-Border スナップ ＆ 1セル突起・沿岸薄帯の平滑化
// ----------------------------------------------------------------------------
inline uint32_t gsys_snap_double_borders_01_fb(
    const StatePartitionConfigST& cfg,
    const GsysSupernodeGraphST& sn,
    const std::vector<uint8_t>& skip_contiguous_mask,
    std::vector<uint32_t>& p_state,
    uint32_t n_states
) {
    if (cfg.flag_enable_border_snap == 0U || cfg.border_snap_max_passes == 0U || n_states <= 1U) {
        return 0U;
    }
    const uint32_t sentinel = std::numeric_limits<uint32_t>::max();
    const size_t n   = sn.cell_count;
    const uint32_t P = sn.p_total;

    std::vector<uint32_t> state_piece_cnt(n_states, 0U);
    std::vector<uint32_t> state_intact_cnt(n_states, 0U);
    std::vector<uint8_t>  state_is_ocean(n_states, 0U);

    for (uint32_t p = 0U; p < P; ++p) {
        const uint32_t s = p_state[p];
        if (s == sentinel || s >= n_states) continue;
        ++state_piece_cnt[s];
        state_is_ocean[s] = sn.piece_is_ocean[p];
    }
    for (size_t u = 0U; u < n; ++u) {
        const size_t base = u * 6U;
        const uint32_t s0 = p_state[sn.sec_to_piece[base]];
        if (s0 == sentinel || s0 >= n_states) continue;
        bool same = true;
        for (size_t k = 1U; k < 6U; ++k) {
            if (p_state[sn.sec_to_piece[base + k]] != s0) {
                same = false;
                break;
            }
        }
        if (same) {
            ++state_intact_cnt[s0];
        }
    }

    auto edge_weight = [&](uint8_t bt) noexcept -> double {
        if (bt == static_cast<uint8_t>(BorderEdgeType::BIOME) && cfg.flag_soft_biome_for_gas_giant != 0U) {
            return 0.95;
        }
        const uint8_t idx = (bt <= 8U) ? bt : 0U;
        return static_cast<double>(cfg.snap_affinity_weights[idx]);
    };

    std::vector<uint32_t> visit_stamp(P, 0U);
    std::vector<uint32_t> target_stamp(P, 0U);
    uint32_t cur_stamp = 0U;
    std::vector<uint32_t> bfs_q;
    bfs_q.reserve(256U);

    uint32_t total_flips = 0U;
    for (uint8_t pass = 0U; pass < cfg.border_snap_max_passes; ++pass) {
        uint32_t pass_flips = 0U;
        for (uint32_t p = 0U; p < P; ++p) {
            if (skip_contiguous_mask[p] != 0U) continue;
            const uint32_t s_cur = p_state[p];
            if (s_cur == sentinel || s_cur >= n_states) continue;
            if (state_piece_cnt[s_cur] <= 1U) continue;

            const uint8_t is_oc = sn.piece_is_ocean[p];
            const uint8_t co0   = sn.piece_coastal[p];

            struct CandState {
                uint32_t sid;
                double   score;
                uint32_t min_prio;
                bool     has_soft;
            };
            std::array<CandState, 24> cands{};
            size_t n_cands = 0U;

            double   score_s = 0.0;
            double   soft_s  = 0.0;
            uint32_t min_prio_s = 999999U;
            bool     has_nat_to_s = false;
            bool     has_nat_wall_other = false;
            std::array<uint32_t, 24> s_nbs{};
            size_t n_s_nbs = 0U;

            struct CandState2 {
                uint32_t sid;
                double   score;
                double   soft_score;
                uint32_t min_prio;
                bool     has_soft;
            };
            std::array<CandState2, 24> cands2{};

            const uint32_t e0 = sn.adj_off[p];
            const uint32_t e1 = sn.adj_off[p + 1U];
            for (uint32_t ei = e0; ei < e1; ++ei) {
                const GsysSupernodeAdjST& e = sn.adj_edges[ei];
                const uint32_t nb = e.nb;
                const uint32_t s_nb = p_state[nb];
                if (sn.piece_is_ocean[nb] != is_oc) {
                    has_nat_wall_other = true;
                    continue;
                }
                if (s_nb == sentinel || s_nb >= n_states) continue;

                const double w = static_cast<double>(e.cnt) * edge_weight(e.bt);
                const uint32_t pr = gsys_barrier_priority_01_fb(e.bt);
                const bool is_soft = (e.bt == 0U ||
                                      e.bt == static_cast<uint8_t>(BorderEdgeType::BIOME) ||
                                      e.bt == static_cast<uint8_t>(BorderEdgeType::RADIATION));
                const bool is_nat_wall = (e.bt >= static_cast<uint8_t>(BorderEdgeType::MAJOR_RIVER) &&
                                          e.bt <= static_cast<uint8_t>(BorderEdgeType::RIDGE));

                if (s_nb == s_cur) {
                    score_s += w;
                    if (is_soft) soft_s += w;
                    if (pr < min_prio_s) min_prio_s = pr;
                    if (is_nat_wall) has_nat_to_s = true;
                    if (skip_contiguous_mask[nb] == 0U && n_s_nbs < s_nbs.size()) {
                        s_nbs[n_s_nbs++] = nb;
                    }
                    continue;
                }

                if (is_nat_wall) has_nat_wall_other = true;
                if (skip_contiguous_mask[nb] != 0U) continue;
                if (is_oc != 0U && sn.piece_coastal[nb] != co0) continue;

                bool found = false;
                for (size_t c = 0U; c < n_cands; ++c) {
                    if (cands2[c].sid == s_nb) {
                        cands2[c].score += w;
                        if (is_soft) cands2[c].soft_score += w;
                        if (pr < cands2[c].min_prio) cands2[c].min_prio = pr;
                        if (is_soft) cands2[c].has_soft = true;
                        found = true;
                        break;
                    }
                }
                if (!found && n_cands < cands2.size()) {
                    cands2[n_cands++] = CandState2{s_nb, w, is_soft ? w : 0.0, pr, is_soft};
                }
            }
            (void)cands;

            if (n_cands == 0U || n_s_nbs == 0U) continue;

            size_t best_idx = 0U;
            bool   has_cand = false;
            for (size_t c = 0U; c < n_cands; ++c) {
                if (!cands2[c].has_soft && cands2[c].min_prio >= min_prio_s) continue;
                if (!has_cand || cands2[c].score > cands2[best_idx].score ||
                    (cands2[c].score == cands2[best_idx].score && cands2[c].sid < cands2[best_idx].sid)) {
                    best_idx = c;
                    has_cand = true;
                }
            }
            if (!has_cand) continue;

            bool accept_flip = false;
            if (is_oc != 0U) {
                accept_flip = (cands2[best_idx].score > score_s * (static_cast<double>(cfg.snap_plain_margin) * 1.25));
            } else if (has_nat_to_s) {
                accept_flip = (cands2[best_idx].soft_score > soft_s * static_cast<double>(cfg.snap_natural_margin)) ||
                              (soft_s <= 4.0 + 1.0e-6 && cands2[best_idx].soft_score >= soft_s - 0.10 && cands2[best_idx].soft_score >= 3.5);
            } else if (has_nat_wall_other) {
                accept_flip = (cands2[best_idx].soft_score > soft_s * static_cast<double>(cfg.snap_natural_margin));
            } else {
                accept_flip = (cands2[best_idx].score > score_s * static_cast<double>(cfg.snap_plain_margin));
            }
            if (!accept_flip) {
                continue;
            }

            const uint32_t s_tgt = cands2[best_idx].sid;

            // 1. 都市建設候補(intact_hex)を 0 に落とさないことを厳格検査
            const size_t cell_u = static_cast<size_t>(sn.piece_cell[p]);
            const size_t base_u = cell_u * 6U;
            bool was_intact_s = true;
            for (size_t k = 0U; k < 6U; ++k) {
                if (p_state[sn.sec_to_piece[base_u + k]] != s_cur) {
                    was_intact_s = false;
                    break;
                }
            }
            const int32_t d_intact_s = was_intact_s ? -1 : 0;
            if (is_oc == 0U &&
                static_cast<int64_t>(state_intact_cnt[s_cur]) + static_cast<int64_t>(d_intact_s) <= 0) {
                continue;
            }

            // 2. s_cur \ {p} がスーパーノードグラフ上で単一連結のまま維持されるか検証
            bool connected_ok = true;
            if (n_s_nbs >= 2U) {
                ++cur_stamp;
                if (cur_stamp == 0U) {
                    std::fill(visit_stamp.begin(), visit_stamp.end(), 0U);
                    std::fill(target_stamp.begin(), target_stamp.end(), 0U);
                    cur_stamp = 1U;
                }
                visit_stamp[p] = cur_stamp;
                size_t rem_targets = n_s_nbs - 1U;
                for (size_t i = 1U; i < n_s_nbs; ++i) {
                    target_stamp[s_nbs[i]] = cur_stamp;
                }
                bfs_q.clear();
                bfs_q.push_back(s_nbs[0]);
                visit_stamp[s_nbs[0]] = cur_stamp;
                size_t head = 0U;
                while (head < bfs_q.size() && rem_targets > 0U) {
                    const uint32_t cur = bfs_q[head++];
                    const uint32_t ce0 = sn.adj_off[cur];
                    const uint32_t ce1 = sn.adj_off[cur + 1U];
                    for (uint32_t ei = ce0; ei < ce1; ++ei) {
                        const uint32_t nb = sn.adj_edges[ei].nb;
                        if (visit_stamp[nb] == cur_stamp) continue;
                        if (p_state[nb] != s_cur || skip_contiguous_mask[nb] != 0U) continue;
                        visit_stamp[nb] = cur_stamp;
                        if (target_stamp[nb] == cur_stamp) {
                            target_stamp[nb] = 0U;
                            --rem_targets;
                            if (rem_targets == 0U) break;
                        }
                        bfs_q.push_back(nb);
                    }
                }
                if (rem_targets > 0U) {
                    connected_ok = false;
                }
            }
            if (!connected_ok) continue;

            // フリップ確定・ライブ状態更新
            p_state[p] = s_tgt;
            --state_piece_cnt[s_cur];
            ++state_piece_cnt[s_tgt];
            if (was_intact_s && state_intact_cnt[s_cur] > 0U) {
                --state_intact_cnt[s_cur];
            }
            bool now_intact_t = true;
            for (size_t k = 0U; k < 6U; ++k) {
                if (p_state[sn.sec_to_piece[base_u + k]] != s_tgt) {
                    now_intact_t = false;
                    break;
                }
            }
            if (now_intact_t) {
                ++state_intact_cnt[s_tgt];
            }
            ++pass_flips;
            ++total_flips;
        }
        if (pass_flips == 0U) break;
    }
    return total_flips;
}

// ----------------------------------------------------------------------------
// 多セル連鎖サンドイッチ帯スナッパ (平行二重線リボンを連結一括で反対側ステートへスナップ)
// ----------------------------------------------------------------------------
inline uint32_t gsys_snap_sandwiched_strips_01_fb(
    const StatePartitionConfigST& cfg,
    const GsysSupernodeGraphST& sn,
    const std::vector<uint8_t>& skip_contiguous_mask,
    std::vector<uint32_t>& p_state,
    uint32_t n_states
) {
    if (cfg.flag_enable_border_snap == 0U || n_states <= 1U) {
        return 0U;
    }
    const uint32_t sentinel = std::numeric_limits<uint32_t>::max();
    const size_t n   = sn.cell_count;
    const uint32_t P = sn.p_total;
    const uint32_t max_strip_len = (cfg.post_slender_max_cells > 0U)
        ? static_cast<uint32_t>(cfg.post_slender_max_cells)
        : 45U;

    std::vector<uint32_t> state_piece_cnt(n_states, 0U);
    std::vector<uint32_t> state_intact_cnt(n_states, 0U);
    for (uint32_t p = 0U; p < P; ++p) {
        const uint32_t s = p_state[p];
        if (s != sentinel && s < n_states && skip_contiguous_mask[p] == 0U) {
            ++state_piece_cnt[s];
        }
    }
    for (size_t u = 0U; u < n; ++u) {
        const size_t base = u * 6U;
        const uint32_t s0 = p_state[sn.sec_to_piece[base]];
        if (s0 == sentinel || s0 >= n_states) continue;
        bool same = true;
        for (size_t k = 1U; k < 6U; ++k) {
            if (p_state[sn.sec_to_piece[base + k]] != s0) {
                same = false;
                break;
            }
        }
        if (same) ++state_intact_cnt[s0];
    }

    std::vector<uint32_t> cand_tgt(P, sentinel);
    std::vector<uint32_t> seen_comp(P, 0U);
    std::vector<uint32_t> bfs_stamp(P, 0U);
    std::vector<uint32_t> comp_stamp(P, 0U);
    std::vector<uint32_t> cell_stamp(n, 0U);
    uint32_t cur_bfs = 0U;
    uint32_t cur_cell_st = 0U;
    std::vector<uint32_t> comp_nodes;
    std::vector<uint32_t> bfs_q;
    bfs_q.reserve(256U);

    uint32_t total_flips = 0U;
    const uint8_t max_outer = std::max<uint8_t>(2U, cfg.border_snap_max_passes / 2U);

    for (uint8_t pass = 0U; pass < max_outer; ++pass) {
        std::fill(cand_tgt.begin(), cand_tgt.end(), sentinel);
        for (uint32_t p = 0U; p < P; ++p) {
            if (skip_contiguous_mask[p] != 0U || sn.piece_is_ocean[p] != 0U) continue;
            const uint32_t s_cur = p_state[p];
            if (s_cur == sentinel || s_cur >= n_states) continue;

            bool     touches_nat = false;
            uint32_t s_soft_sec  = 0U;
            struct TgtAgg { uint32_t sid; uint32_t soft_sec; };
            std::array<TgtAgg, 16> tgts{};
            size_t n_tgts = 0U;

            const uint32_t e0 = sn.adj_off[p];
            const uint32_t e1 = sn.adj_off[p + 1U];
            for (uint32_t ei = e0; ei < e1; ++ei) {
                const GsysSupernodeAdjST& e = sn.adj_edges[ei];
                const uint32_t nb = e.nb;
                if (sn.piece_is_ocean[nb] != 0U) {
                    touches_nat = true;
                    continue;
                }
                const uint32_t s_nb = p_state[nb];
                if (s_nb == sentinel || s_nb >= n_states) continue;
                const bool is_soft = (e.bt == 0U ||
                                      e.bt == static_cast<uint8_t>(BorderEdgeType::BIOME) ||
                                      e.bt == static_cast<uint8_t>(BorderEdgeType::RADIATION));
                const bool is_nat  = (e.bt >= static_cast<uint8_t>(BorderEdgeType::MAJOR_RIVER) &&
                                      e.bt <= static_cast<uint8_t>(BorderEdgeType::RIDGE));
                if (is_nat) touches_nat = true;

                if (s_nb == s_cur) {
                    if (is_soft) s_soft_sec += static_cast<uint32_t>(e.cnt);
                } else if (is_soft && skip_contiguous_mask[nb] == 0U) {
                    bool f = false;
                    for (size_t i = 0U; i < n_tgts; ++i) {
                        if (tgts[i].sid == s_nb) {
                            tgts[i].soft_sec += static_cast<uint32_t>(e.cnt);
                            f = true;
                            break;
                        }
                    }
                    if (!f && n_tgts < tgts.size()) {
                        tgts[n_tgts++] = TgtAgg{s_nb, static_cast<uint32_t>(e.cnt)};
                    }
                }
            }
            if (!touches_nat || n_tgts == 0U || s_soft_sec > 4U) continue;

            size_t best_i = 0U;
            for (size_t i = 1U; i < n_tgts; ++i) {
                if (tgts[i].soft_sec > tgts[best_i].soft_sec ||
                    (tgts[i].soft_sec == tgts[best_i].soft_sec && tgts[i].sid < tgts[best_i].sid)) {
                    best_i = i;
                }
            }
            if (tgts[best_i].soft_sec >= s_soft_sec && tgts[best_i].soft_sec >= 2U) {
                cand_tgt[p] = tgts[best_i].sid;
            }
        }

        uint32_t pass_flips = 0U;
        std::fill(seen_comp.begin(), seen_comp.end(), 0U);

        for (uint32_t p0 = 0U; p0 < P; ++p0) {
            if (seen_comp[p0] != 0U || cand_tgt[p0] == sentinel) continue;
            const uint32_t s_cur = p_state[p0];
            const uint32_t s_tgt = cand_tgt[p0];
            if (s_cur == sentinel || s_tgt == sentinel || s_cur == s_tgt) continue;

            comp_nodes.clear();
            seen_comp[p0] = 1U;
            comp_nodes.push_back(p0);
            size_t head = 0U;
            while (head < comp_nodes.size() && comp_nodes.size() <= max_strip_len) {
                const uint32_t cur = comp_nodes[head++];
                const uint32_t e0 = sn.adj_off[cur];
                const uint32_t e1 = sn.adj_off[cur + 1U];
                for (uint32_t ei = e0; ei < e1; ++ei) {
                    const uint32_t nb = sn.adj_edges[ei].nb;
                    if (seen_comp[nb] == 0U && p_state[nb] == s_cur && cand_tgt[nb] == s_tgt) {
                        seen_comp[nb] = 1U;
                        comp_nodes.push_back(nb);
                        if (comp_nodes.size() > max_strip_len) break;
                    }
                }
            }
            if (comp_nodes.empty() || comp_nodes.size() > max_strip_len) continue;
            if (state_piece_cnt[s_cur] <= comp_nodes.size()) continue;

            ++cur_bfs;
            if (cur_bfs == 0U) {
                std::fill(bfs_stamp.begin(), bfs_stamp.end(), 0U);
                std::fill(comp_stamp.begin(), comp_stamp.end(), 0U);
                cur_bfs = 1U;
            }
            for (const uint32_t cp : comp_nodes) {
                comp_stamp[cp] = cur_bfs;
            }

            // 正味改善判定 + 残余ステート S \ C へのシード探索
            uint32_t old_plain_to_t = 0U;
            uint32_t new_plain_to_s = 0U;
            uint32_t snap_nat_edges = 0U;
            uint32_t s_rem_seed = sentinel;

            for (const uint32_t cp : comp_nodes) {
                const uint32_t e0 = sn.adj_off[cp];
                const uint32_t e1 = sn.adj_off[cp + 1U];
                for (uint32_t ei = e0; ei < e1; ++ei) {
                    const GsysSupernodeAdjST& e = sn.adj_edges[ei];
                    const uint32_t nb = e.nb;
                    if (comp_stamp[nb] == cur_bfs) continue;
                    if (sn.piece_is_ocean[nb] != 0U || skip_contiguous_mask[nb] != 0U) continue;
                    const uint32_t s_nb = p_state[nb];
                    const bool is_soft = (e.bt == 0U ||
                                          e.bt == static_cast<uint8_t>(BorderEdgeType::BIOME) ||
                                          e.bt == static_cast<uint8_t>(BorderEdgeType::RADIATION));
                    const bool is_nat  = (e.bt >= static_cast<uint8_t>(BorderEdgeType::MAJOR_RIVER) &&
                                          e.bt <= static_cast<uint8_t>(BorderEdgeType::RIDGE));
                    if (s_nb == s_cur) {
                        if (s_rem_seed == sentinel) s_rem_seed = nb;
                        if (is_soft) new_plain_to_s += static_cast<uint32_t>(e.cnt);
                        else if (is_nat) snap_nat_edges += static_cast<uint32_t>(e.cnt);
                    } else if (s_nb == s_tgt && is_soft) {
                        old_plain_to_t += static_cast<uint32_t>(e.cnt);
                    }
                }
            }
            if (s_rem_seed == sentinel) continue;
            if (!(old_plain_to_t > new_plain_to_s || (old_plain_to_t == new_plain_to_s && snap_nat_edges > 0U))) {
                continue;
            }

            // 都市建設候補 (intact_hex) 維持検証
            ++cur_cell_st;
            if (cur_cell_st == 0U) {
                std::fill(cell_stamp.begin(), cell_stamp.end(), 0U);
                cur_cell_st = 1U;
            }
            uint32_t lost_intact = 0U;
            for (const uint32_t cp : comp_nodes) {
                const size_t u = static_cast<size_t>(sn.piece_cell[cp]);
                if (cell_stamp[u] == cur_cell_st) continue;
                cell_stamp[u] = cur_cell_st;
                const size_t bu = u * 6U;
                bool all_s = true;
                for (size_t k = 0U; k < 6U; ++k) {
                    if (p_state[sn.sec_to_piece[bu + k]] != s_cur) {
                        all_s = false;
                        break;
                    }
                }
                if (all_s) ++lost_intact;
            }
            if (state_intact_cnt[s_cur] <= lost_intact) continue;

            // 厳密単一連結検証: S \ C が 1 連結成分であるか
            bfs_q.clear();
            bfs_stamp[s_rem_seed] = cur_bfs;
            bfs_q.push_back(s_rem_seed);
            size_t bhead = 0U;
            while (bhead < bfs_q.size()) {
                const uint32_t cur = bfs_q[bhead++];
                const uint32_t ce0 = sn.adj_off[cur];
                const uint32_t ce1 = sn.adj_off[cur + 1U];
                for (uint32_t ei = ce0; ei < ce1; ++ei) {
                    const uint32_t nb = sn.adj_edges[ei].nb;
                    if (bfs_stamp[nb] == cur_bfs || comp_stamp[nb] == cur_bfs) continue;
                    if (p_state[nb] != s_cur || skip_contiguous_mask[nb] != 0U) continue;
                    bfs_stamp[nb] = cur_bfs;
                    bfs_q.push_back(nb);
                }
            }
            if (bfs_q.size() != (state_piece_cnt[s_cur] - comp_nodes.size())) {
                continue;
            }

            // バッチフリップ確定
            for (const uint32_t cp : comp_nodes) {
                p_state[cp] = s_tgt;
            }
            state_piece_cnt[s_cur] -= static_cast<uint32_t>(comp_nodes.size());
            state_piece_cnt[s_tgt] += static_cast<uint32_t>(comp_nodes.size());
            state_intact_cnt[s_cur] -= lost_intact;

            ++cur_cell_st;
            if (cur_cell_st == 0U) {
                std::fill(cell_stamp.begin(), cell_stamp.end(), 0U);
                cur_cell_st = 1U;
            }
            for (const uint32_t cp : comp_nodes) {
                const size_t u = static_cast<size_t>(sn.piece_cell[cp]);
                if (cell_stamp[u] == cur_cell_st) continue;
                cell_stamp[u] = cur_cell_st;
                const size_t bu = u * 6U;
                bool all_t = true;
                for (size_t k = 0U; k < 6U; ++k) {
                    if (p_state[sn.sec_to_piece[bu + k]] != s_tgt) {
                        all_t = false;
                        break;
                    }
                }
                if (all_t) ++state_intact_cnt[s_tgt];
            }

            pass_flips += static_cast<uint32_t>(comp_nodes.size());
            total_flips += static_cast<uint32_t>(comp_nodes.size());
        }
        if (pass_flips == 0U) break;
    }
    return total_flips;
}

inline constexpr uint8_t gsys_canon_border_type_01_fb(uint8_t raw_bt) noexcept {
    if (raw_bt == 2U || raw_bt == 3U || raw_bt > 8U) return 0U;
    return raw_bt;
}

inline uint32_t gsys_refresh_smoothed_work_edges_01_fb(
    const StatePartitionConfigST& cfg,
    const GsysSupernodeGraphST& sn,
    const std::vector<uint32_t>& p_state,
    std::vector<uint8_t>& out_work_sec_bt
) {
    out_work_sec_bt = sn.sec_bt;
    if (cfg.boundary_spike_smooth_len == 0U || sn.sec_count == 0U) {
        return 0U;
    }
    const uint32_t sentinel = std::numeric_limits<uint32_t>::max();
    const size_t kSmoothLen = static_cast<size_t>(cfg.boundary_spike_smooth_len);

    struct WorkBorderSeg {
        uint64_t pair_key;
        uint32_t sa;
        uint8_t  ka;
        uint8_t  canon_bt;
    };
    std::vector<WorkBorderSeg> ll_segs;
    ll_segs.reserve(sn.cell_count / 2U);

    for (size_t sa = 0U; sa < sn.sec_count; ++sa) {
        const uint32_t pa = sn.sec_to_piece[sa];
        const uint32_t ra = p_state[pa];
        if (ra == sentinel || sn.piece_is_ocean[pa] != 0U) continue;
        for (uint8_t k = 0U; k < 4U; ++k) {
            const size_t sb = static_cast<size_t>(sn.sec_nb[sa * 4U + k]);
            if (sa >= sb) continue;
            const uint32_t pb = sn.sec_to_piece[sb];
            const uint32_t rb = p_state[pb];
            if (rb == sentinel || ra == rb || sn.piece_is_ocean[pb] != 0U) continue;
            const uint64_t lo = std::min(ra, rb);
            const uint64_t hi = std::max(ra, rb);
            const uint8_t cbt = gsys_canon_border_type_01_fb(out_work_sec_bt[sa * 4U + k]);
            ll_segs.push_back(WorkBorderSeg{(lo << 32U) | hi, static_cast<uint32_t>(sa), k, cbt});
        }
    }

    std::sort(ll_segs.begin(), ll_segs.end(), [](const WorkBorderSeg& x, const WorkBorderSeg& y) {
        if (x.pair_key != y.pair_key) return x.pair_key < y.pair_key;
        if (x.sa != y.sa) return x.sa < y.sa;
        return x.ka < y.ka;
    });

    uint32_t smoothed_total = 0U;
    size_t pi = 0U;
    while (pi < ll_segs.size()) {
        const uint64_t pk = ll_segs[pi].pair_key;
        size_t pj = pi;
        uint16_t raw_mask = 0U;
        while (pj < ll_segs.size() && ll_segs[pj].pair_key == pk) {
            raw_mask |= static_cast<uint16_t>(1U << ll_segs[pj].canon_bt);
            ++pj;
        }
        if ((raw_mask & static_cast<uint16_t>(raw_mask - 1U)) != 0U) {
            const size_t k_len = pj - pi;
            std::vector<uint8_t> eff_bt(k_len);
            std::vector<std::pair<uint64_t, uint32_t>> vmap;
            vmap.reserve(k_len * 2U);
            for (size_t i = 0U; i < k_len; ++i) {
                eff_bt[i] = ll_segs[pi + i].canon_bt;
                const size_t e_idx = static_cast<size_t>(ll_segs[pi + i].sa) * 4U + ll_segs[pi + i].ka;
                vmap.emplace_back(sn.sec_end0[e_idx], static_cast<uint32_t>(i));
                vmap.emplace_back(sn.sec_end1[e_idx], static_cast<uint32_t>(i));
            }
            std::sort(vmap.begin(), vmap.end());

            std::vector<std::array<int32_t, 2>> end_deg_nbr(k_len, {{-1, -1}});
            for (size_t vi = 0U; vi < vmap.size(); ) {
                size_t vj = vi;
                while (vj < vmap.size() && vmap[vj].first == vmap[vi].first) ++vj;
                if (vj - vi == 2U) {
                    const uint32_t e0 = vmap[vi].second;
                    const uint32_t e1 = vmap[vi + 1U].second;
                    if (e0 != e1) {
                        const size_t idx0 = static_cast<size_t>(ll_segs[pi + e0].sa) * 4U + ll_segs[pi + e0].ka;
                        const size_t idx1 = static_cast<size_t>(ll_segs[pi + e1].sa) * 4U + ll_segs[pi + e1].ka;
                        const int slot0 = (sn.sec_end0[idx0] == vmap[vi].first) ? 0 : 1;
                        const int slot1 = (sn.sec_end0[idx1] == vmap[vi].first) ? 0 : 1;
                        end_deg_nbr[e0][slot0] = static_cast<int32_t>(e1);
                        end_deg_nbr[e1][slot1] = static_cast<int32_t>(e0);
                    }
                }
                vi = vj;
            }

            std::vector<uint8_t> used_edge(k_len, 0U);
            auto trace_chain = [&](uint32_t start_e, std::vector<uint32_t>& out_chain, bool& out_cycle) {
                out_chain.clear();
                out_cycle = false;
                int32_t prev = -1;
                int32_t cur = static_cast<int32_t>(start_e);
                while (cur >= 0) {
                    if (used_edge[static_cast<size_t>(cur)] != 0U) {
                        if (static_cast<uint32_t>(cur) == start_e && out_chain.size() >= 3U) out_cycle = true;
                        break;
                    }
                    used_edge[static_cast<size_t>(cur)] = 1U;
                    out_chain.push_back(static_cast<uint32_t>(cur));
                    const int32_t n0 = end_deg_nbr[static_cast<size_t>(cur)][0];
                    const int32_t n1 = end_deg_nbr[static_cast<size_t>(cur)][1];
                    const int32_t nxt = (n0 != prev) ? n0 : n1;
                    prev = cur;
                    cur = nxt;
                }
            };

            std::vector<uint32_t> chain;
            auto smooth_chain = [&](const std::vector<uint32_t>& ch, bool is_cyc) {
                if (ch.size() < 3U) return;
                for (int pass = 0; pass < 2; ++pass) {
                    struct Run { uint8_t c; size_t l; size_t r; };
                    std::vector<Run> runs;
                    size_t i = 0U;
                    while (i < ch.size()) {
                        const uint8_t c = eff_bt[ch[i]];
                        size_t j = i + 1U;
                        while (j < ch.size() && eff_bt[ch[j]] == c) ++j;
                        runs.push_back(Run{c, i, j});
                        i = j;
                    }
                    if (runs.size() < 3U) break;
                    bool changed = false;
                    for (size_t ri = 0U; ri < runs.size(); ++ri) {
                        if (!is_cyc && (ri == 0U || ri + 1U == runs.size())) continue;
                        const size_t prev_ri = (ri == 0U) ? (runs.size() - 1U) : (ri - 1U);
                        const size_t next_ri = (ri + 1U == runs.size()) ? 0U : (ri + 1U);
                        const size_t rlen = runs[ri].r - runs[ri].l;
                        if (rlen <= kSmoothLen && runs[prev_ri].c == runs[next_ri].c && runs[ri].c != runs[prev_ri].c) {
                            for (size_t p = runs[ri].l; p < runs[ri].r; ++p) {
                                eff_bt[ch[p]] = runs[prev_ri].c;
                            }
                            changed = true;
                        }
                    }
                    if (!changed) break;
                }
            };

            for (size_t i = 0U; i < k_len; ++i) {
                if (used_edge[i] != 0U) continue;
                const int d0 = (end_deg_nbr[i][0] >= 0) ? 1 : 0;
                const int d1 = (end_deg_nbr[i][1] >= 0) ? 1 : 0;
                if (d0 + d1 <= 1) {
                    bool cyc = false;
                    trace_chain(static_cast<uint32_t>(i), chain, cyc);
                    smooth_chain(chain, cyc);
                }
            }
            for (size_t i = 0U; i < k_len; ++i) {
                if (used_edge[i] == 0U) {
                    bool cyc = false;
                    trace_chain(static_cast<uint32_t>(i), chain, cyc);
                    smooth_chain(chain, cyc);
                }
            }

            for (size_t i = 0U; i < k_len; ++i) {
                if (eff_bt[i] != ll_segs[pi + i].canon_bt) {
                    const size_t sa = static_cast<size_t>(ll_segs[pi + i].sa);
                    const uint8_t ka = ll_segs[pi + i].ka;
                    out_work_sec_bt[sa * 4U + ka] = eff_bt[i];
                    const size_t sb = static_cast<size_t>(sn.sec_nb[sa * 4U + ka]);
                    const uint8_t kb = sn.sec_rev_slot[sa * 4U + ka];
                    if (kb < 4U) {
                        out_work_sec_bt[sb * 4U + kb] = eff_bt[i];
                    }
                    ++smoothed_total;
                }
            }
        }
        pi = pj;
    }
    return smoothed_total;
}

struct GsysStateShapeInfoST {
    double   sph_area     = 0.0;
    double   target_area  = 64.0;
    double   core_ratio   = 0.0;
    double   compactness  = 1.0;
    double   aspect_ratio = 1.0;
    uint32_t intact_hex   = 0U;
    uint32_t land_contact = 0U;
    uint32_t sea_contact  = 0U;
    uint8_t  is_ocean     = 0U;
    uint8_t  is_coastal   = 0U;
    uint8_t  is_skip      = 0U;
    uint8_t  is_rim       = 0U;
};

inline void gsys_compute_state_shape_01_fb(
    const StatePartitionConfigST& cfg,
    uint32_t cycle_idx,
    const GsysSupernodeGraphST& sn,
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<uint8_t>& biome,
    const std::vector<double>& cell_xyz,
    const std::vector<double>& cell_area_w,
    const std::vector<uint8_t>& skip_contiguous_mask,
    const std::vector<uint32_t>& p_state,
    uint32_t n_states,
    std::vector<GsysStateShapeInfoST>& out_info
) {
    out_info.assign(n_states, GsysStateShapeInfoST{});
    if (n_states == 0U) return;

    const size_t n   = sn.cell_count;
    const uint32_t P = sn.p_total;
    const uint32_t sentinel = std::numeric_limits<uint32_t>::max();
    const uint32_t c_idx = std::min<uint32_t>(cycle_idx, 2U);

    const double t_hab   = static_cast<double>(cfg.cycle_target_area[c_idx]);
    const double t_harsh = static_cast<double>(cfg.stage_target_harsh_cells[c_idx]);
    const double t_csea  = static_cast<double>(cfg.stage_target_coastal_sea_cells[c_idx]);
    const double t_osea  = static_cast<double>(cfg.stage_target_open_ocean_cells[c_idx]);

    std::vector<uint32_t> sec_cnt(n_states, 0U);
    std::vector<double>   t_weighted(n_states, 0.0);
    std::vector<double>   cx(n_states, 0.0), cy(n_states, 0.0), cz(n_states, 0.0);
    std::vector<uint32_t> u_cell_cnt(n_states, 0U);
    std::vector<uint32_t> core_cnt(n_states, 0U);
    std::vector<double>   perim_units(n_states, 0.0);
    std::vector<double>   area_cells(n_states, 0.0);
    std::vector<std::array<uint32_t, 128>> bio_hist(n_states);

    std::vector<uint8_t>  cell_whole(n, 1U);
    std::vector<uint32_t> cell_owner(n, sentinel);
    std::vector<std::vector<uint32_t>> state_cells(n_states);

    for (size_t u = 0U; u < n; ++u) {
        const size_t base = u * 6U;
        const uint32_t s0 = p_state[sn.sec_to_piece[base]];
        cell_owner[u] = s0;
        std::array<uint32_t, 6> seen{};
        int seen_n = 0;
        for (size_t k = 0U; k < 6U; ++k) {
            const uint32_t sk = p_state[sn.sec_to_piece[base + k]];
            if (sk != s0) cell_whole[u] = 0U;
            if (sk == sentinel || sk >= n_states) continue;
            bool dup = false;
            for (int i = 0; i < seen_n; ++i) {
                if (seen[i] == sk) { dup = true; break; }
            }
            if (!dup) {
                seen[seen_n++] = sk;
                state_cells[sk].push_back(static_cast<uint32_t>(u));
            }
        }
        if (cell_whole[u] != 0U && s0 != sentinel && s0 < n_states) {
            ++out_info[s0].intact_hex;
        }
    }

    for (size_t u = 0U; u < n; ++u) {
        if (cell_whole[u] == 0U) continue;
        const uint32_t s0 = cell_owner[u];
        if (s0 == sentinel || s0 >= n_states) continue;
        bool ok = true;
        for (int d = 0; d < 6; ++d) {
            const size_t v = static_cast<size_t>(nbr_tbl[u * 6U + static_cast<size_t>(d)]);
            if (cell_whole[v] == 0U || cell_owner[v] != s0) { ok = false; break; }
        }
        if (ok) ++core_cnt[s0];
    }

    for (uint32_t p = 0U; p < P; ++p) {
        const uint32_t s = p_state[p];
        if (s == sentinel || s >= n_states) continue;
        const size_t u = static_cast<size_t>(sn.piece_cell[p]);
        const uint32_t sc = static_cast<uint32_t>(sn.piece_sec_cnt[p]);
        const double w_sec = static_cast<double>(sc) * cell_area_w[u];
        sec_cnt[s] += sc;
        out_info[s].sph_area += w_sec / 6.0;
        out_info[s].is_ocean = sn.piece_is_ocean[p];
        if (sn.piece_coastal[p] != 0U) out_info[s].is_coastal = 1U;
        if (skip_contiguous_mask[p] != 0U) out_info[s].is_skip = 1U;
        double tv = t_harsh;
        if (sn.piece_is_ocean[p] != 0U) tv = (sn.piece_coastal[p] != 0U) ? t_csea : t_osea;
        else if (test_state_biome_mask_bit_st07(cfg.habitable_biome_mask_lo, cfg.habitable_biome_mask_hi, biome[u])) tv = t_hab;
        t_weighted[s] += tv * static_cast<double>(sc);
        cx[s] += cell_xyz[u * 3U + 0U] * w_sec;
        cy[s] += cell_xyz[u * 3U + 1U] * w_sec;
        cz[s] += cell_xyz[u * 3U + 2U] * w_sec;
        bio_hist[s][sn.piece_biome[p] & 0x7FU] += sc;
    }

    constexpr double kRad3Half = 0.86602540378443864676;
    for (size_t sa = 0U; sa < sn.sec_count; ++sa) {
        const uint32_t ra = p_state[sn.sec_to_piece[sa]];
        if (ra == sentinel || ra >= n_states) continue;
        for (size_t k = 0U; k < 4U; ++k) {
            const size_t sb = static_cast<size_t>(sn.sec_nb[sa * 4U + k]);
            if (sa >= sb) continue;
            const uint32_t rb = p_state[sn.sec_to_piece[sb]];
            if (rb == sentinel || rb >= n_states || ra == rb) continue;
            const double plen = (k < 2U) ? kRad3Half : 0.5;
            perim_units[ra] += plen;
            perim_units[rb] += plen;
        }
    }

    for (uint32_t pa = 0U; pa < P; ++pa) {
        const uint32_t ra = p_state[pa];
        if (ra == sentinel || ra >= n_states) continue;
        const uint32_t e0 = sn.adj_off[pa];
        const uint32_t e1 = sn.adj_off[pa + 1U];
        for (uint32_t ei = e0; ei < e1; ++ei) {
            const GsysSupernodeAdjST& e = sn.adj_edges[ei];
            const uint32_t rb = p_state[e.nb];
            if (rb == sentinel || rb >= n_states || ra == rb) continue;
            if (sn.piece_is_ocean[e.nb] != 0U) out_info[ra].sea_contact += static_cast<uint32_t>(e.cnt);
            else out_info[ra].land_contact += static_cast<uint32_t>(e.cnt);
        }
    }

    const double cell_scale = static_cast<double>(cfg.map_height) / std::numbers::pi;
    for (uint32_t s = 0U; s < n_states; ++s) {
        area_cells[s] = static_cast<double>(sec_cnt[s]) / 6.0;
        u_cell_cnt[s] = static_cast<uint32_t>(state_cells[s].size());
        if (sec_cnt[s] > 0U) {
            out_info[s].target_area = t_weighted[s] / static_cast<double>(sec_cnt[s]);
        }
        uint8_t dom_b = 0U;
        uint32_t best_bc = 0U;
        for (size_t b = 0U; b < 128U; ++b) {
            if (bio_hist[s][b] > best_bc) { best_bc = bio_hist[s][b]; dom_b = static_cast<uint8_t>(b); }
        }
        out_info[s].is_rim = test_state_biome_mask_bit_st07(cfg.coastal_rim_mask_lo, cfg.coastal_rim_mask_hi, dom_b) ? 1U : 0U;
        out_info[s].core_ratio = (u_cell_cnt[s] > 0U) ? (static_cast<double>(core_cnt[s]) / static_cast<double>(u_cell_cnt[s])) : 0.0;
        if (perim_units[s] > 1.0e-6) {
            out_info[s].compactness = std::min(1.0, (6.0 * std::sqrt(std::max(1.0 / 6.0, area_cells[s]))) / perim_units[s]);
        }
        if (state_cells[s].size() >= 2U) {
            double nx = cx[s], ny = cy[s], nz = cz[s];
            const double len = std::sqrt(nx * nx + ny * ny + nz * nz);
            if (len > 1.0e-12) { nx /= len; ny /= len; nz /= len; }
            else { continue; }
            const double ux = (std::abs(nz) < 0.9) ? 0.0 : 1.0;
            const double uz = (std::abs(nz) < 0.9) ? 1.0 : 0.0;
            double t1x = -uz * ny;
            double t1y = uz * nx - ux * nz;
            double t1z = ux * ny;
            const double t1n = std::sqrt(t1x * t1x + t1y * t1y + t1z * t1z);
            if (t1n <= 1.0e-12) continue;
            t1x /= t1n; t1y /= t1n; t1z /= t1n;
            const double t2x = ny * t1z - nz * t1y;
            const double t2y = nz * t1x - nx * t1z;
            const double t2z = nx * t1y - ny * t1x;
            double mx = 0.0, my = 0.0;
            const double inv_m = 1.0 / static_cast<double>(state_cells[s].size());
            for (uint32_t cu : state_cells[s]) {
                const double x = cell_xyz[static_cast<size_t>(cu) * 3U + 0U];
                const double y = cell_xyz[static_cast<size_t>(cu) * 3U + 1U];
                const double z = cell_xyz[static_cast<size_t>(cu) * 3U + 2U];
                mx += (x * t1x + y * t1y + z * t1z) * cell_scale;
                my += (x * t2x + y * t2y + z * t2z) * cell_scale;
            }
            mx *= inv_m; my *= inv_m;
            double sxx = 0.0, syy = 0.0, sxy = 0.0;
            for (uint32_t cu : state_cells[s]) {
                const double x = cell_xyz[static_cast<size_t>(cu) * 3U + 0U];
                const double y = cell_xyz[static_cast<size_t>(cu) * 3U + 1U];
                const double z = cell_xyz[static_cast<size_t>(cu) * 3U + 2U];
                const double dx = (x * t1x + y * t1y + z * t1z) * cell_scale - mx;
                const double dy = (x * t2x + y * t2y + z * t2z) * cell_scale - my;
                sxx += dx * dx; syy += dy * dy; sxy += dx * dy;
            }
            sxx *= inv_m; syy *= inv_m; sxy *= inv_m;
            const double tr = sxx + syy;
            const double diff = sxx - syy;
            const double disc = std::sqrt(std::max(0.0, diff * diff + 4.0 * sxy * sxy));
            const double lmax = 0.5 * (tr + disc);
            const double lmin = std::max(0.25, 0.5 * (tr - disc));
            out_info[s].aspect_ratio = std::sqrt(std::max(1.0, lmax / lmin));
        }
    }
}

// ----------------------------------------------------------------------------
// フェーズ B: 単一種別保証付き合併 (Homogeneous Merge)
// ----------------------------------------------------------------------------
inline uint32_t gsys_homogeneous_merge_phase_01_fb(
    const StatePartitionConfigST& cfg,
    uint32_t cycle_idx,
    const GsysSupernodeGraphST& sn,
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<uint8_t>& biome,
    const std::vector<double>& cell_xyz,
    const std::vector<double>& cell_area_w,
    const std::vector<uint8_t>& skip_contiguous_mask,
    std::vector<uint32_t>& p_state,
    uint32_t& io_cur_states,
    std::vector<uint8_t>& work_sec_bt,
    uint32_t& io_smoothed_cnt
) {
    if (io_cur_states <= 1U) return 0U;
    io_smoothed_cnt += gsys_refresh_smoothed_work_edges_01_fb(cfg, sn, p_state, work_sec_bt);

    const uint32_t P = sn.p_total;
    const uint32_t sentinel = std::numeric_limits<uint32_t>::max();
    const uint32_t c_idx = std::min<uint32_t>(cycle_idx, 2U);
    const double min_land_a = static_cast<double>(cfg.cycle_min_merge_area[c_idx]);
    const double min_sea_a  = static_cast<double>(cfg.cycle_sea_min_merge_area[c_idx]);
    const double micro_land_a = static_cast<double>(cfg.micro_land_min_sectors) / 6.0;

    std::vector<GsysStateShapeInfoST> info;
    gsys_compute_state_shape_01_fb(cfg, cycle_idx, sn, nbr_tbl, biome, cell_xyz, cell_area_w,
                                   skip_contiguous_mask, p_state, io_cur_states, info);

    struct PairEdge {
        uint32_t nb;
        uint32_t tot;
        uint16_t canon_mask;
        uint32_t bt_cnt[9];
    };
    std::vector<std::vector<PairEdge>> adj(io_cur_states);

    for (size_t sa = 0U; sa < sn.sec_count; ++sa) {
        const uint32_t ra = p_state[sn.sec_to_piece[sa]];
        if (ra == sentinel || ra >= io_cur_states) continue;
        for (size_t k = 0U; k < 4U; ++k) {
            const size_t sb = static_cast<size_t>(sn.sec_nb[sa * 4U + k]);
            if (sa >= sb) continue;
            const uint32_t rb = p_state[sn.sec_to_piece[sb]];
            if (rb == sentinel || rb >= io_cur_states || ra == rb) continue;
            const uint8_t cbt = gsys_canon_border_type_01_fb(work_sec_bt[sa * 4U + k]);
            auto add_e = [&](uint32_t u, uint32_t v) {
                for (PairEdge& pe : adj[u]) {
                    if (pe.nb == v) {
                        pe.canon_mask |= static_cast<uint16_t>(1U << cbt);
                        ++pe.bt_cnt[cbt];
                        ++pe.tot;
                        return;
                    }
                }
                PairEdge pe{};
                pe.nb = v;
                pe.tot = 1U;
                pe.canon_mask = static_cast<uint16_t>(1U << cbt);
                pe.bt_cnt[cbt] = 1U;
                adj[u].push_back(pe);
            };
            add_e(ra, rb);
            add_e(rb, ra);
        }
    }

    std::vector<uint32_t> parent(io_cur_states);
    for (uint32_t s = 0U; s < io_cur_states; ++s) parent[s] = s;
    auto find_root = [&](uint32_t x) {
        while (parent[x] != x) {
            parent[x] = parent[parent[x]];
            x = parent[x];
        }
        return x;
    };

    struct HeapItem {
        double   prio;
        uint32_t sid;
        bool operator>(const HeapItem& o) const noexcept {
            if (prio != o.prio) return prio > o.prio;
            return sid > o.sid;
        }
    };
    std::priority_queue<HeapItem, std::vector<HeapItem>, std::greater<HeapItem>> pq;
    std::vector<uint8_t> cand_kind(io_cur_states, 0U); // 0=none, 1=normal, 2=forced

    auto classify_cand = [&](uint32_t s) -> uint8_t {
        if (info[s].is_skip != 0U || adj[s].empty()) return 0U;
        if (info[s].is_ocean != 0U) {
            return (info[s].sph_area < min_sea_a) ? 1U : 0U;
        }
        if (info[s].intact_hex == 0U || info[s].sph_area < micro_land_a) {
            return 2U;
        }
        if (info[s].sph_area < min_land_a) {
            return 1U;
        }
        if (cfg.flag_enable_slender_absorb != 0U && info[s].land_contact > 0U) {
            const uint32_t tot_ext = info[s].land_contact + info[s].sea_contact;
            const double land_frac = static_cast<double>(info[s].land_contact) / static_cast<double>(std::max(1U, tot_ext));
            const bool is_slender = (info[s].core_ratio < static_cast<double>(cfg.core_ratio_slender_thresh)) ||
                                    (info[s].aspect_ratio > static_cast<double>(cfg.slender_aspect_merge_thresh) &&
                                     info[s].sph_area < 1.5 * info[s].target_area) ||
                                    (info[s].compactness < static_cast<double>(cfg.slender_compact_merge_thresh) &&
                                     info[s].sph_area < info[s].target_area);
            if (is_slender && (land_frac >= static_cast<double>(cfg.slender_land_contact_min) || info[s].is_rim != 0U)) {
                return 1U;
            }
        }
        return 0U;
    };

    for (uint32_t s = 0U; s < io_cur_states; ++s) {
        cand_kind[s] = classify_cand(s);
        if (cand_kind[s] != 0U) {
            const double key = (cand_kind[s] == 2U && info[s].intact_hex == 0U) ? 0.0 : info[s].sph_area;
            pq.push(HeapItem{key, s});
        }
    }

    const bool enforce_homog = (cfg.flag_enable_homogeneous_borders != 0U);
    uint32_t merges = 0U;

    while (!pq.empty()) {
        const HeapItem top = pq.top();
        pq.pop();
        const uint32_t r = find_root(top.sid);
        if (r != top.sid || info[r].sph_area <= 0.0 || info[r].is_skip != 0U) continue;
        const uint8_t ck = classify_cand(r);
        if (ck == 0U) continue;
        const double expected_key = (ck == 2U && info[r].intact_hex == 0U) ? 0.0 : info[r].sph_area;
        if (std::abs(expected_key - top.prio) > 1.0e-9) continue;

        const bool is_forced = (ck == 2U);
        const uint32_t max_bar_cost = is_forced ? 12U : ((info[r].sph_area < 0.5 * min_land_a) ? 6U : 4U);

        // ライブ隣接の重複 root を圧縮
        auto compact_adj = [&](uint32_t u) {
            std::vector<PairEdge> merged;
            merged.reserve(adj[u].size());
            for (const PairEdge& pe : adj[u]) {
                const uint32_t nb = find_root(pe.nb);
                if (nb == u || info[nb].sph_area <= 0.0) continue;
                bool f = false;
                for (PairEdge& mp : merged) {
                    if (mp.nb == nb) {
                        mp.canon_mask |= pe.canon_mask;
                        mp.tot += pe.tot;
                        for (int i = 0; i < 9; ++i) mp.bt_cnt[i] += pe.bt_cnt[i];
                        f = true;
                        break;
                    }
                }
                if (!f) {
                    PairEdge cp = pe;
                    cp.nb = nb;
                    merged.push_back(cp);
                }
            }
            adj[u].swap(merged);
        };
        compact_adj(r);

        uint32_t best_nb = sentinel;
        std::tuple<uint32_t, uint32_t, uint32_t, int64_t, int64_t, double> best_key{};

        for (const PairEdge& rec : adj[r]) {
            const uint32_t nb = rec.nb;
            if (info[nb].is_skip != 0U || info[nb].is_ocean != info[r].is_ocean) continue;
            if (!is_forced &&
                (info[r].sph_area + info[nb].sph_area) >
                static_cast<double>(cfg.merge_max_combined_ratio) * info[nb].target_area) {
                continue;
            }
            uint32_t min_bt_cost = 999999U;
            uint32_t min_bt_len  = 0U;
            for (int bt = 0; bt < 9; ++bt) {
                const uint32_t c = rec.bt_cnt[bt];
                if (c > 0U) {
                    const uint32_t cost = gsys_barrier_priority_01_fb(static_cast<uint8_t>(bt));
                    if (cost < min_bt_cost) {
                        min_bt_cost = cost;
                        min_bt_len  = c;
                    }
                }
            }
            if (min_bt_cost > max_bar_cost) continue;

            // 単一種別境界チェック: 合併後の (r U nb, k) が新たに複数種別にならないか検査
            uint32_t new_mix_cnt = 0U;
            if (enforce_homog && info[r].is_ocean == 0U) {
                compact_adj(nb);
                for (const PairEdge& rk : adj[r]) {
                    const uint32_t k = rk.nb;
                    if (k == nb || info[k].is_ocean != 0U) continue;
                    for (const PairEdge& nk : adj[nb]) {
                        if (nk.nb != k) continue;
                        const uint16_t m_comb = rk.canon_mask | nk.canon_mask;
                        if ((m_comb & static_cast<uint16_t>(m_comb - 1U)) != 0U) {
                            const bool rk_mix = ((rk.canon_mask & static_cast<uint16_t>(rk.canon_mask - 1U)) != 0U);
                            const bool nk_mix = ((nk.canon_mask & static_cast<uint16_t>(nk.canon_mask - 1U)) != 0U);
                            if (!rk_mix && !nk_mix) {
                                ++new_mix_cnt;
                            }
                        }
                        break;
                    }
                }
                if (new_mix_cnt > 0U && !is_forced) {
                    continue;
                }
            }

            const uint32_t zone_pen = (info[r].is_coastal == info[nb].is_coastal) ? 0U : 3U;
            const auto key = std::make_tuple(
                new_mix_cnt,
                min_bt_cost + zone_pen,
                min_bt_cost,
                -static_cast<int64_t>(min_bt_len),
                -static_cast<int64_t>(rec.tot),
                info[nb].sph_area
            );
            if (best_nb == sentinel || key < best_key) {
                best_key = key;
                best_nb = nb;
            }
        }

        if (best_nb == sentinel) continue;

        parent[r] = best_nb;
        info[best_nb].sph_area += info[r].sph_area;
        info[best_nb].intact_hex += info[r].intact_hex;
        info[r].sph_area = 0.0;
        ++merges;

        for (const PairEdge& rec : adj[r]) {
            const uint32_t other = find_root(rec.nb);
            if (other == r || other == best_nb || info[other].sph_area <= 0.0) continue;
            auto merge_into = [&](uint32_t dst_u, uint32_t tgt_v) {
                for (PairEdge& pe : adj[dst_u]) {
                    if (find_root(pe.nb) == tgt_v) {
                        pe.nb = tgt_v;
                        pe.canon_mask |= rec.canon_mask;
                        pe.tot += rec.tot;
                        for (int bt = 0; bt < 9; ++bt) pe.bt_cnt[bt] += rec.bt_cnt[bt];
                        return;
                    }
                }
                PairEdge cp = rec;
                cp.nb = tgt_v;
                adj[dst_u].push_back(cp);
            };
            merge_into(best_nb, other);
            merge_into(other, best_nb);
        }
        adj[r].clear();

        if (classify_cand(best_nb) != 0U) {
            pq.push(HeapItem{info[best_nb].sph_area, best_nb});
        }
    }

    if (merges > 0U) {
        for (uint32_t p = 0U; p < P; ++p) {
            if (p_state[p] != sentinel) {
                p_state[p] = find_root(p_state[p]);
            }
        }
        io_cur_states = gsys_renumber_compact_with_skip_01_fb(p_state, sentinel);
    }
    return merges;
}

// ----------------------------------------------------------------------------
// フェーズ C: 境界遷移点分割 (Boundary-Transition Split) ＋ 1-2ピース微修正
// ----------------------------------------------------------------------------
inline uint32_t gsys_boundary_transition_split_phase_01_fb(
    const StatePartitionConfigST& cfg,
    uint32_t cycle_idx,
    const GsysSupernodeGraphST& sn,
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<uint8_t>& biome,
    const std::vector<double>& cell_xyz,
    const std::vector<double>& cell_area_w,
    const std::vector<uint8_t>& skip_contiguous_mask,
    std::vector<uint32_t>& p_state,
    uint32_t& io_cur_states,
    std::vector<uint8_t>& work_sec_bt,
    uint32_t& io_smoothed_cnt
) {
    if (cfg.flag_enable_homogeneous_borders == 0U || io_cur_states <= 1U) {
        return 0U;
    }

    const uint32_t P = sn.p_total;
    const uint32_t sentinel = std::numeric_limits<uint32_t>::max();

    const double eq_cell_rad = std::sqrt(
        (std::numbers::pi / static_cast<double>(cfg.map_height)) *
        (2.0 * std::numbers::pi / static_cast<double>(cfg.map_width))
    );
    const double inv_eq_cell_rad = 1.0 / std::max(1.0e-12, eq_cell_rad);
    auto sphere_dist_cells = [&](uint32_t a, uint32_t b) noexcept -> double {
        const size_t ia = static_cast<size_t>(a) * 3U;
        const size_t ib = static_cast<size_t>(b) * 3U;
        const double dot = std::clamp(
            cell_xyz[ia + 0U] * cell_xyz[ib + 0U] +
            cell_xyz[ia + 1U] * cell_xyz[ib + 1U] +
            cell_xyz[ia + 2U] * cell_xyz[ib + 2U], -1.0, 1.0);
        return std::acos(dot) * inv_eq_cell_rad;
    };

    uint32_t total_splits = 0U;
    const uint16_t max_passes = (cfg.bts_max_passes > 0U) ? cfg.bts_max_passes : 1U;
    const uint16_t max_splits = (cfg.bts_max_splits_per_cycle > 0U) ? cfg.bts_max_splits_per_cycle : 65535U;

    std::vector<uint32_t> stamp_vec(P, 0U);
    std::vector<int32_t>  piece_local(P, -1);
    uint32_t cur_stamp = 0U;

    for (uint16_t pass = 0U; pass < max_passes && total_splits < max_splits; ++pass) {
        io_smoothed_cnt += gsys_refresh_smoothed_work_edges_01_fb(cfg, sn, p_state, work_sec_bt);

        std::vector<GsysStateShapeInfoST> info;
        gsys_compute_state_shape_01_fb(cfg, cycle_idx, sn, nbr_tbl, biome, cell_xyz, cell_area_w,
                                       skip_contiguous_mask, p_state, io_cur_states, info);

        std::vector<std::vector<uint32_t>> state_pieces(io_cur_states);
        for (uint32_t p = 0U; p < P; ++p) {
            const uint32_t s = p_state[p];
            if (s != sentinel && s < io_cur_states) {
                state_pieces[s].push_back(p);
            }
        }

        // 陸-陸ペア集計 & 混合ペア検出
        struct PairStats {
            uint32_t a;
            uint32_t b;
            uint32_t tot;
            uint16_t mask;
            uint32_t cnt[9];
        };
        std::vector<PairStats> all_pairs;
        struct AdjLookup { uint32_t nb; uint16_t mask; uint32_t cnt[9]; uint32_t tot; };
        std::vector<std::vector<AdjLookup>> adj_map(io_cur_states);

        for (size_t sa = 0U; sa < sn.sec_count; ++sa) {
            const uint32_t pa = sn.sec_to_piece[sa];
            const uint32_t ra = p_state[pa];
            if (ra == sentinel || ra >= io_cur_states || info[ra].is_ocean != 0U) continue;
            for (size_t k = 0U; k < 4U; ++k) {
                const size_t sb = static_cast<size_t>(sn.sec_nb[sa * 4U + k]);
                if (sa >= sb) continue;
                const uint32_t pb = sn.sec_to_piece[sb];
                const uint32_t rb = p_state[pb];
                if (rb == sentinel || rb >= io_cur_states || ra == rb || info[rb].is_ocean != 0U) continue;
                const uint8_t cbt = gsys_canon_border_type_01_fb(work_sec_bt[sa * 4U + k]);
                auto add_adj = [&](uint32_t u, uint32_t v) {
                    for (AdjLookup& al : adj_map[u]) {
                        if (al.nb == v) {
                            al.mask |= static_cast<uint16_t>(1U << cbt);
                            ++al.cnt[cbt];
                            ++al.tot;
                            return;
                        }
                    }
                    AdjLookup al{};
                    al.nb = v;
                    al.mask = static_cast<uint16_t>(1U << cbt);
                    al.cnt[cbt] = 1U;
                    al.tot = 1U;
                    adj_map[u].push_back(al);
                };
                add_adj(ra, rb);
                add_adj(rb, ra);
            }
        }

        for (uint32_t a = 0U; a < io_cur_states; ++a) {
            for (const AdjLookup& al : adj_map[a]) {
                if (a < al.nb && (al.mask & static_cast<uint16_t>(al.mask - 1U)) != 0U) {
                    PairStats ps{a, al.nb, al.tot, al.mask, {}};
                    for (int i = 0; i < 9; ++i) ps.cnt[i] = al.cnt[i];
                    all_pairs.push_back(ps);
                }
            }
        }

        if (all_pairs.empty()) {
            break;
        }

        std::sort(all_pairs.begin(), all_pairs.end(), [&](const PairStats& x, const PairStats& y) {
            const double mx_a = std::max(info[x.a].sph_area, info[x.b].sph_area);
            const double my_a = std::max(info[y.a].sph_area, info[y.b].sph_area);
            if (x.tot != y.tot) return x.tot > y.tot;
            if (mx_a != my_a) return mx_a > my_a;
            if (x.a != y.a) return x.a < y.a;
            return x.b < y.b;
        });

        std::vector<uint8_t> touched(io_cur_states, 0U);
        uint32_t next_sid = io_cur_states;
        uint32_t pass_changes = 0U;

        auto is_subset_connected_after = [&](const std::vector<uint32_t>& plist,
                                             const std::vector<uint32_t>& removed,
                                             uint32_t s_id) -> bool {
            if (plist.size() <= removed.size()) return false;
            ++cur_stamp;
            for (const uint32_t rp : removed) stamp_vec[rp] = cur_stamp;
            uint32_t seed = sentinel;
            for (const uint32_t p : plist) {
                if (stamp_vec[p] != cur_stamp) { seed = p; break; }
            }
            if (seed == sentinel) return false;
            std::vector<uint32_t> q;
            q.reserve(plist.size());
            stamp_vec[seed] = cur_stamp;
            q.push_back(seed);
            size_t head = 0U;
            while (head < q.size()) {
                const uint32_t cur = q[head++];
                const uint32_t e0 = sn.adj_off[cur];
                const uint32_t e1 = sn.adj_off[cur + 1U];
                for (uint32_t ei = e0; ei < e1; ++ei) {
                    const uint32_t nb = sn.adj_edges[ei].nb;
                    if (p_state[nb] == s_id && stamp_vec[nb] != cur_stamp) {
                        stamp_vec[nb] = cur_stamp;
                        q.push_back(nb);
                    }
                }
            }
            return (q.size() == (plist.size() - removed.size()));
        };

        auto is_superset_connected_after = [&](const std::vector<uint32_t>& plist,
                                               const std::vector<uint32_t>& added,
                                               uint32_t t_id) -> bool {
            if (plist.empty() || added.empty()) return false;
            ++cur_stamp;
            for (const uint32_t ap : added) stamp_vec[ap] = cur_stamp;
            std::vector<uint32_t> q;
            q.reserve(plist.size() + added.size());
            const uint32_t seed = plist[0];
            stamp_vec[seed] = cur_stamp + 1U;
            q.push_back(seed);
            size_t head = 0U;
            while (head < q.size()) {
                const uint32_t cur = q[head++];
                const uint32_t e0 = sn.adj_off[cur];
                const uint32_t e1 = sn.adj_off[cur + 1U];
                for (uint32_t ei = e0; ei < e1; ++ei) {
                    const uint32_t nb = sn.adj_edges[ei].nb;
                    if (stamp_vec[nb] == cur_stamp + 1U) continue;
                    if (p_state[nb] == t_id || stamp_vec[nb] == cur_stamp) {
                        stamp_vec[nb] = cur_stamp + 1U;
                        q.push_back(nb);
                    }
                }
            }
            ++cur_stamp;
            return (q.size() == (plist.size() + added.size()));
        };

        for (const PairStats& ps : all_pairs) {
            if (total_splits >= max_splits) break;
            if (touched[ps.a] != 0U || touched[ps.b] != 0U) continue;

            // 主種別 c_dom (最頻、同数時は高い自然境界優先)
            uint8_t c_dom = 0U;
            uint32_t best_c = 0U;
            for (int c = 0; c < 9; ++c) {
                if (ps.cnt[c] > best_c || (ps.cnt[c] == best_c && c > static_cast<int>(c_dom))) {
                    best_c = ps.cnt[c];
                    c_dom = static_cast<uint8_t>(c);
                }
            }

            // -----------------------------------------------------------------
            // 仕組み C1: 少数派側の 1〜2 ピース突起を隣接へ移管して混合を解消
            // -----------------------------------------------------------------
            bool fixed_c1 = false;
            auto try_c1_side = [&](uint32_t s_side, uint32_t y_side) -> bool {
                if (info[s_side].is_skip != 0U || state_pieces[s_side].size() <= 3U) return false;
                std::vector<uint32_t> minor_ps;
                for (const uint32_t p : state_pieces[s_side]) {
                    const size_t u = static_cast<size_t>(sn.piece_cell[p]);
                    const size_t b = u * 6U;
                    bool has_minor = false;
                    for (size_t s = 0U; s < 6U; ++s) {
                        const size_t sa = b + s;
                        if (sn.sec_to_piece[sa] != p) continue;
                        for (size_t k = 0U; k < 4U; ++k) {
                            const size_t sb = static_cast<size_t>(sn.sec_nb[sa * 4U + k]);
                            const uint32_t rb = p_state[sn.sec_to_piece[sb]];
                            if (rb == y_side) {
                                const uint8_t cbt = gsys_canon_border_type_01_fb(work_sec_bt[sa * 4U + k]);
                                if (cbt != c_dom) { has_minor = true; break; }
                            }
                        }
                        if (has_minor) break;
                    }
                    if (has_minor) {
                        minor_ps.push_back(p);
                        if (minor_ps.size() > 2U) return false;
                    }
                }
                if (minor_ps.empty() || minor_ps.size() > 2U) return false;

                // 残余側の intact >= 1 & 連結性確認
                if (!is_subset_connected_after(state_pieces[s_side], minor_ps, s_side)) return false;
                uint32_t lost_intact = 0U;
                for (const uint32_t mp : minor_ps) {
                    const size_t bu = static_cast<size_t>(sn.piece_cell[mp]) * 6U;
                    bool same = true;
                    for (size_t k = 0U; k < 6U; ++k) {
                        if (p_state[sn.sec_to_piece[bu + k]] != s_side) { same = false; break; }
                    }
                    if (same) ++lost_intact;
                }
                if (info[s_side].intact_hex <= lost_intact) return false;

                // 移管先候補 (y_side 含む隣接非海ステートで bt==0 が存在)
                std::vector<uint32_t> tgts;
                for (const uint32_t mp : minor_ps) {
                    const uint32_t e0 = sn.adj_off[mp], e1 = sn.adj_off[mp + 1U];
                    for (uint32_t ei = e0; ei < e1; ++ei) {
                        const uint32_t nb_r = p_state[sn.adj_edges[ei].nb];
                        if (nb_r == sentinel || nb_r >= io_cur_states || nb_r == s_side) continue;
                        if (info[nb_r].is_ocean != 0U || info[nb_r].is_skip != 0U || touched[nb_r] != 0U) continue;
                        const uint8_t cbt_adj = gsys_canon_border_type_01_fb(sn.adj_edges[ei].bt);
                        if (cbt_adj != 0U && nb_r != y_side) continue;
                        if (sn.adj_edges[ei].bt == static_cast<uint8_t>(BorderEdgeType::LAND_SEA)) continue;
                        if (std::find(tgts.begin(), tgts.end(), nb_r) == tgts.end()) tgts.push_back(nb_r);
                    }
                }
                for (const uint32_t tgt : tgts) {
                    if (!is_superset_connected_after(state_pieces[tgt], minor_ps, tgt)) continue;

                    // 一時変更して s_side, tgt, y_side 周辺の混合ペア数が増えないか局所検査
                    for (const uint32_t mp : minor_ps) p_state[mp] = tgt;
                    auto count_local_mix = [&](uint32_t center_s) -> uint32_t {
                        std::vector<std::pair<uint32_t, uint16_t>> nb_m;
                        for (const uint32_t p : state_pieces[center_s]) {
                            if (p_state[p] != center_s) continue;
                            const size_t bu = static_cast<size_t>(sn.piece_cell[p]) * 6U;
                            for (size_t s = 0U; s < 6U; ++s) {
                                const size_t sa = bu + s;
                                if (sn.sec_to_piece[sa] != p) continue;
                                for (size_t k = 0U; k < 4U; ++k) {
                                    const size_t sb = static_cast<size_t>(sn.sec_nb[sa * 4U + k]);
                                    const uint32_t rb = p_state[sn.sec_to_piece[sb]];
                                    if (rb == sentinel || rb >= io_cur_states || rb == center_s || info[rb].is_ocean != 0U) continue;
                                    const uint8_t cbt = gsys_canon_border_type_01_fb(work_sec_bt[sa * 4U + k]);
                                    bool f = false;
                                    for (auto& kv : nb_m) {
                                        if (kv.first == rb) { kv.second |= static_cast<uint16_t>(1U << cbt); f = true; break; }
                                    }
                                    if (!f) nb_m.emplace_back(rb, static_cast<uint16_t>(1U << cbt));
                                }
                            }
                        }
                        if (center_s == tgt) {
                            for (const uint32_t p : minor_ps) {
                                const size_t bu = static_cast<size_t>(sn.piece_cell[p]) * 6U;
                                for (size_t s = 0U; s < 6U; ++s) {
                                    const size_t sa = bu + s;
                                    if (sn.sec_to_piece[sa] != p) continue;
                                    for (size_t k = 0U; k < 4U; ++k) {
                                        const size_t sb = static_cast<size_t>(sn.sec_nb[sa * 4U + k]);
                                        const uint32_t rb = p_state[sn.sec_to_piece[sb]];
                                        if (rb == sentinel || rb >= io_cur_states || rb == center_s || info[rb].is_ocean != 0U) continue;
                                        const uint8_t cbt = gsys_canon_border_type_01_fb(work_sec_bt[sa * 4U + k]);
                                        bool f = false;
                                        for (auto& kv : nb_m) {
                                            if (kv.first == rb) { kv.second |= static_cast<uint16_t>(1U << cbt); f = true; break; }
                                        }
                                        if (!f) nb_m.emplace_back(rb, static_cast<uint16_t>(1U << cbt));
                                    }
                                }
                            }
                        }
                        uint32_t mc = 0U;
                        for (const auto& kv : nb_m) {
                            if ((kv.second & static_cast<uint16_t>(kv.second - 1U)) != 0U) ++mc;
                        }
                        return mc;
                    };
                    auto count_before_mix = [&](uint32_t center_s) -> uint32_t {
                        uint32_t mc = 0U;
                        for (const AdjLookup& al : adj_map[center_s]) {
                            if ((al.mask & static_cast<uint16_t>(al.mask - 1U)) != 0U) ++mc;
                        }
                        return mc;
                    };

                    const uint32_t before_m = count_before_mix(s_side) + count_before_mix(tgt);
                    const uint32_t after_m  = count_local_mix(s_side) + count_local_mix(tgt);
                    bool pair_cleared = true;
                    {
                        uint16_t sy_mask = 0U;
                        for (const uint32_t p : state_pieces[s_side]) {
                            if (p_state[p] != s_side) continue;
                            const size_t bu = static_cast<size_t>(sn.piece_cell[p]) * 6U;
                            for (size_t s = 0U; s < 6U; ++s) {
                                const size_t sa = bu + s;
                                if (sn.sec_to_piece[sa] != p) continue;
                                for (size_t k = 0U; k < 4U; ++k) {
                                    const size_t sb = static_cast<size_t>(sn.sec_nb[sa * 4U + k]);
                                    if (p_state[sn.sec_to_piece[sb]] == y_side) {
                                        sy_mask |= static_cast<uint16_t>(1U << gsys_canon_border_type_01_fb(work_sec_bt[sa * 4U + k]));
                                    }
                                }
                            }
                        }
                        if ((sy_mask & static_cast<uint16_t>(sy_mask - 1U)) != 0U) pair_cleared = false;
                    }

                    if (pair_cleared && after_m < before_m) {
                        touched[s_side] = 1U;
                        touched[tgt] = 1U;
                        touched[y_side] = 1U;
                        ++pass_changes;
                        return true;
                    }
                    for (const uint32_t mp : minor_ps) p_state[mp] = s_side;
                }
                return false;
            };

            if (try_c1_side(ps.a, ps.b) || try_c1_side(ps.b, ps.a)) {
                fixed_c1 = true;
            }
            if (fixed_c1) continue;

            // -----------------------------------------------------------------
            // 仕組み C2: 境界遷移点分割 (面積大・重なり0側を優先して2分割)
            // -----------------------------------------------------------------
            struct SideCandidate {
                uint32_t sid;
                uint32_t yid;
                uint32_t overlap_cnt;
                uint32_t s0_cnt;
                uint32_t s1_cnt;
                bool     valid;
            };
            auto eval_side = [&](uint32_t s_side, uint32_t y_side) -> SideCandidate {
                SideCandidate sc{s_side, y_side, 0U, 0U, 0U, false};
                if (info[s_side].is_skip != 0U || info[s_side].intact_hex < 2U) return sc;
                for (const uint32_t p : state_pieces[s_side]) {
                    const size_t bu = static_cast<size_t>(sn.piece_cell[p]) * 6U;
                    uint16_t m_p = 0U;
                    for (size_t s = 0U; s < 6U; ++s) {
                        const size_t sa = bu + s;
                        if (sn.sec_to_piece[sa] != p) continue;
                        for (size_t k = 0U; k < 4U; ++k) {
                            const size_t sb = static_cast<size_t>(sn.sec_nb[sa * 4U + k]);
                            if (p_state[sn.sec_to_piece[sb]] == y_side) {
                                m_p |= static_cast<uint16_t>(1U << gsys_canon_border_type_01_fb(work_sec_bt[sa * 4U + k]));
                            }
                        }
                    }
                    if (m_p == 0U) continue;
                    const bool has_dom   = ((m_p & static_cast<uint16_t>(1U << c_dom)) != 0U);
                    const bool has_other = ((m_p & ~static_cast<uint16_t>(1U << c_dom)) != 0U);
                    if (has_dom && has_other) ++sc.overlap_cnt;
                    else if (has_dom) ++sc.s0_cnt;
                    else if (has_other) ++sc.s1_cnt;
                }
                if ((sc.s0_cnt > 0U && sc.s1_cnt > 0U) ||
                    (sc.overlap_cnt > 0U && (sc.s0_cnt > 0U || sc.s1_cnt > 0U))) {
                    sc.valid = true;
                }
                return sc;
            };

            SideCandidate cand_a = eval_side(ps.a, ps.b);
            SideCandidate cand_b = eval_side(ps.b, ps.a);
            std::array<SideCandidate, 2> order = {{cand_a, cand_b}};
            auto rank_cand = [&](const SideCandidate& sc) {
                const bool ok_ov   = (sc.overlap_cnt == 0U);
                const bool ok_both = (sc.s0_cnt > 0U && sc.s1_cnt > 0U);
                const bool ok_sz   = (info[sc.sid].sph_area >= static_cast<double>(cfg.bts_min_split_sph_area));
                return std::make_tuple(sc.valid ? 0 : 1, ok_ov ? 0 : 1, ok_both ? 0 : 1, ok_sz ? 0 : 1, -info[sc.sid].sph_area);
            };
            if (rank_cand(order[1]) < rank_cand(order[0])) std::swap(order[0], order[1]);

            bool split_done = false;
            for (const SideCandidate& sc : order) {
                if (!sc.valid) continue;

                const uint32_t S = sc.sid;
                const uint32_t Y = sc.yid;
                const auto& plist = state_pieces[S];

                std::vector<uint32_t> s0_seeds, s1_seeds, ov_seeds;
                for (const uint32_t p : plist) {
                    const size_t bu = static_cast<size_t>(sn.piece_cell[p]) * 6U;
                    uint16_t m_p = 0U;
                    for (size_t s = 0U; s < 6U; ++s) {
                        const size_t sa = bu + s;
                        if (sn.sec_to_piece[sa] != p) continue;
                        for (size_t k = 0U; k < 4U; ++k) {
                            const size_t sb = static_cast<size_t>(sn.sec_nb[sa * 4U + k]);
                            if (p_state[sn.sec_to_piece[sb]] == Y) {
                                m_p |= static_cast<uint16_t>(1U << gsys_canon_border_type_01_fb(work_sec_bt[sa * 4U + k]));
                            }
                        }
                    }
                    if (m_p == 0U) continue;
                    const bool has_dom   = ((m_p & static_cast<uint16_t>(1U << c_dom)) != 0U);
                    const bool has_other = ((m_p & ~static_cast<uint16_t>(1U << c_dom)) != 0U);
                    if (has_dom && has_other) ov_seeds.push_back(p);
                    else if (has_dom) s0_seeds.push_back(p);
                    else s1_seeds.push_back(p);
                }
                if (s1_seeds.empty() && !ov_seeds.empty()) {
                    s1_seeds.insert(s1_seeds.end(), ov_seeds.begin(), ov_seeds.end());
                } else if (s0_seeds.empty() && !ov_seeds.empty()) {
                    s0_seeds.insert(s0_seeds.end(), ov_seeds.begin(), ov_seeds.end());
                } else if (!ov_seeds.empty()) {
                    s0_seeds.insert(s0_seeds.end(), ov_seeds.begin(), ov_seeds.end());
                }
                if (s0_seeds.empty() || s1_seeds.empty()) continue;

                auto attempt_dijkstra_split = [&](double bias_mult, bool relax_bar) -> bool {
                    const size_t M = plist.size();
                    for (size_t idx = 0U; idx < M; ++idx) {
                        piece_local[plist[idx]] = static_cast<int32_t>(idx);
                    }
                    auto cleanup_local = [&]() {
                        for (const uint32_t p : plist) piece_local[p] = -1;
                    };

                    const double raw_ratio = static_cast<double>(std::min(s0_seeds.size(), s1_seeds.size())) /
                                             static_cast<double>(std::max(s0_seeds.size(), s1_seeds.size()));
                    const double minor_scale = std::clamp(std::sqrt(raw_ratio) * bias_mult,
                                                          static_cast<double>(cfg.bts_minor_seed_scale_min) * 0.5, 1.0);
                    const double sc0 = (s0_seeds.size() < s1_seeds.size()) ? minor_scale : 1.0;
                    const double sc1 = (s1_seeds.size() < s0_seeds.size()) ? minor_scale : 1.0;

                    struct QNode {
                        double   d;
                        uint8_t  lbl;
                        uint32_t loc;
                        bool operator>(const QNode& o) const noexcept {
                            if (d != o.d) return d > o.d;
                            return loc > o.loc;
                        }
                    };
                    std::vector<double>  dist(M, 1.0e30);
                    std::vector<uint8_t> lbl(M, 255U);
                    std::vector<uint8_t> is_seed(M, 0U);
                    std::priority_queue<QNode, std::vector<QNode>, std::greater<QNode>> pq;

                    for (const uint32_t p : s0_seeds) {
                        const int32_t li = piece_local[p];
                        if (li < 0) continue;
                        dist[li] = 0.0; lbl[li] = 0U; is_seed[li] = 1U;
                        pq.push(QNode{0.0, 0U, static_cast<uint32_t>(li)});
                    }
                    for (const uint32_t p : s1_seeds) {
                        const int32_t li = piece_local[p];
                        if (li < 0) continue;
                        dist[li] = 0.0; lbl[li] = 1U; is_seed[li] = 1U;
                        pq.push(QNode{0.0, 1U, static_cast<uint32_t>(li)});
                    }

                    const double bar_pen = relax_bar ? 2.0 : static_cast<double>(cfg.bts_internal_barrier_penalty);
                    while (!pq.empty()) {
                        const QNode top = pq.top();
                        pq.pop();
                        if (top.d > dist[top.loc]) continue;
                        const uint32_t p_cur = plist[top.loc];
                        const uint32_t cell_u = sn.piece_cell[p_cur];
                        const double scale_l = (top.lbl == 0U) ? sc0 : sc1;
                        const uint32_t e0 = sn.adj_off[p_cur];
                        const uint32_t e1 = sn.adj_off[p_cur + 1U];
                        for (uint32_t ei = e0; ei < e1; ++ei) {
                            const GsysSupernodeAdjST& e = sn.adj_edges[ei];
                            const int32_t n_loc = piece_local[e.nb];
                            if (n_loc < 0 || is_seed[n_loc] != 0U) continue;
                            const uint8_t cbt = gsys_canon_border_type_01_fb(e.bt);
                            const double step = sphere_dist_cells(cell_u, sn.piece_cell[e.nb]) * scale_l +
                                                ((cbt >= 4U) ? bar_pen : 0.0);
                            const double nd = top.d + std::max(1.0e-4, step);
                            if (nd < dist[n_loc]) {
                                dist[n_loc] = nd;
                                lbl[n_loc]  = top.lbl;
                                pq.push(QNode{nd, top.lbl, static_cast<uint32_t>(n_loc)});
                            }
                        }
                    }

                    for (size_t idx = 0U; idx < M; ++idx) {
                        if (lbl[idx] == 255U) lbl[idx] = 0U;
                    }

                    std::vector<int32_t> comp_id(M, -1);
                    std::vector<std::vector<uint32_t>> comp_nodes;
                    std::vector<uint32_t> q;
                    for (size_t idx = 0U; idx < M; ++idx) {
                        if (comp_id[idx] != -1) continue;
                        const int32_t cid = static_cast<int32_t>(comp_nodes.size());
                        comp_nodes.emplace_back();
                        comp_id[idx] = cid;
                        q.clear();
                        q.push_back(static_cast<uint32_t>(idx));
                        size_t head = 0U;
                        const uint8_t l0 = lbl[idx];
                        while (head < q.size()) {
                            const uint32_t cl = q[head++];
                            const uint32_t cp = plist[cl];
                            comp_nodes[cid].push_back(cp);
                            const uint32_t e0 = sn.adj_off[cp];
                            const uint32_t e1 = sn.adj_off[cp + 1U];
                            for (uint32_t ei = e0; ei < e1; ++ei) {
                                const int32_t n_loc = piece_local[sn.adj_edges[ei].nb];
                                if (n_loc >= 0 && comp_id[n_loc] == -1 && lbl[n_loc] == l0) {
                                    comp_id[n_loc] = cid;
                                    q.push_back(static_cast<uint32_t>(n_loc));
                                }
                            }
                        }
                    }
                    if (comp_nodes.size() < 2U) { cleanup_local(); return false; }

                    auto calc_comp_ymask = [&](const std::vector<uint32_t>& cnodes) -> uint16_t {
                        uint16_t ym = 0U;
                        for (const uint32_t p : cnodes) {
                            const size_t bu = static_cast<size_t>(sn.piece_cell[p]) * 6U;
                            for (size_t s = 0U; s < 6U; ++s) {
                                const size_t sa = bu + s;
                                if (sn.sec_to_piece[sa] != p) continue;
                                for (size_t k = 0U; k < 4U; ++k) {
                                    const size_t sb = static_cast<size_t>(sn.sec_nb[sa * 4U + k]);
                                    if (p_state[sn.sec_to_piece[sb]] == Y) {
                                        ym |= static_cast<uint16_t>(1U << gsys_canon_border_type_01_fb(work_sec_bt[sa * 4U + k]));
                                    }
                                }
                            }
                        }
                        return ym;
                    };
                    auto calc_comp_intact = [&](int32_t cid, const std::vector<uint32_t>& cnodes) -> uint32_t {
                        uint32_t cnt = 0U;
                        for (const uint32_t p : cnodes) {
                            if (sn.piece_sec_cnt[p] == 6U) { ++cnt; continue; }
                            const size_t bu = static_cast<size_t>(sn.piece_cell[p]) * 6U;
                            if (sn.sec_to_piece[bu] == p) {
                                bool same = true;
                                for (size_t k = 1U; k < 6U; ++k) {
                                    const int32_t nl = piece_local[sn.sec_to_piece[bu + k]];
                                    if (nl < 0 || comp_id[nl] != cid) { same = false; break; }
                                }
                                if (same) ++cnt;
                            }
                        }
                        return cnt;
                    };

                    for (int pass_m = 0; pass_m < 4; ++pass_m) {
                        bool merged_any = false;
                        for (size_t ci = 0U; ci < comp_nodes.size(); ++ci) {
                            if (comp_nodes[ci].empty()) continue;
                            if (calc_comp_intact(static_cast<int32_t>(ci), comp_nodes[ci]) > 0U) continue;
                            const uint16_t ym_ci = calc_comp_ymask(comp_nodes[ci]);
                            int32_t best_cj = -1;
                            for (const uint32_t p : comp_nodes[ci]) {
                                const uint32_t e0 = sn.adj_off[p], e1 = sn.adj_off[p + 1U];
                                for (uint32_t ei = e0; ei < e1; ++ei) {
                                    const int32_t nl = piece_local[sn.adj_edges[ei].nb];
                                    if (nl < 0) continue;
                                    const int32_t cj = comp_id[nl];
                                    if (cj == static_cast<int32_t>(ci) || comp_nodes[cj].empty()) continue;
                                    const uint16_t comb = ym_ci | calc_comp_ymask(comp_nodes[cj]);
                                    if ((comb & static_cast<uint16_t>(comb - 1U)) == 0U) {
                                        best_cj = cj;
                                        break;
                                    }
                                }
                                if (best_cj >= 0) break;
                            }
                            if (best_cj >= 0) {
                                for (const uint32_t p : comp_nodes[ci]) {
                                    comp_id[piece_local[p]] = best_cj;
                                    comp_nodes[best_cj].push_back(p);
                                }
                                comp_nodes[ci].clear();
                                merged_any = true;
                            }
                        }
                        if (!merged_any) break;
                    }

                    auto calc_comp_yedges = [&](const std::vector<uint32_t>& cnodes) -> uint32_t {
                        uint32_t ecnt = 0U;
                        for (const uint32_t p : cnodes) {
                            const size_t bu = static_cast<size_t>(sn.piece_cell[p]) * 6U;
                            for (size_t s = 0U; s < 6U; ++s) {
                                const size_t sa = bu + s;
                                if (sn.sec_to_piece[sa] != p) continue;
                                for (size_t k = 0U; k < 4U; ++k) {
                                    const size_t sb = static_cast<size_t>(sn.sec_nb[sa * 4U + k]);
                                    if (p_state[sn.sec_to_piece[sb]] == Y) ++ecnt;
                                }
                            }
                        }
                        return ecnt;
                    };

                    std::vector<std::vector<uint32_t>> active_comps;
                    uint32_t pure_y_comps = 0U;
                    for (size_t ci = 0U; ci < comp_nodes.size(); ++ci) {
                        if (comp_nodes[ci].empty()) continue;
                        if (calc_comp_intact(static_cast<int32_t>(ci), comp_nodes[ci]) == 0U) {
                            cleanup_local();
                            return false;
                        }
                        const uint16_t ym = calc_comp_ymask(comp_nodes[ci]);
                        const bool is_mixed_y = ((ym & static_cast<uint16_t>(ym - 1U)) != 0U);
                        if (sc.overlap_cnt == 0U) {
                            if (is_mixed_y) {
                                cleanup_local();
                                return false;
                            }
                        } else {
                            if (is_mixed_y) {
                                if (calc_comp_yedges(comp_nodes[ci]) >= ps.tot) {
                                    cleanup_local();
                                    return false;
                                }
                            } else if (ym != 0U) {
                                ++pure_y_comps;
                            }
                        }
                        active_comps.push_back(std::move(comp_nodes[ci]));
                    }
                    if (active_comps.size() < 2U || (sc.overlap_cnt > 0U && pure_y_comps == 0U)) {
                        cleanup_local();
                        return false;
                    }

                    for (size_t ci = 1U; ci < active_comps.size(); ++ci) {
                        const uint32_t n_id = next_sid++;
                        for (const uint32_t p : active_comps[ci]) {
                            p_state[p] = n_id;
                        }
                    }
                    touched[S] = 1U;
                    touched[Y] = 1U;
                    total_splits += static_cast<uint32_t>(active_comps.size() - 1U);
                    pass_changes += static_cast<uint32_t>(active_comps.size() - 1U);
                    cleanup_local();
                    return true;
                };

                if (attempt_dijkstra_split(1.0, false) ||
                    attempt_dijkstra_split(0.65, false) ||
                    attempt_dijkstra_split(0.35, true)) {
                    split_done = true;
                    break;
                }
            }

            if (!split_done && info[ps.a].is_skip == 0U && info[ps.b].is_skip == 0U) {
                const uint32_t minor_s = (info[ps.a].sph_area <= info[ps.b].sph_area) ? ps.a : ps.b;
                const uint32_t major_s = (minor_s == ps.a) ? ps.b : ps.a;
                const double comb_area = info[minor_s].sph_area + info[major_s].sph_area;
                const bool soft_contact = (ps.cnt[0] > 0U || ps.cnt[7] > 0U || ps.cnt[8] > 0U);
                if ((soft_contact || info[minor_s].sph_area < static_cast<double>(cfg.cycle_min_merge_area[std::min<uint32_t>(cycle_idx, 2U)])) &&
                    comb_area <= static_cast<double>(cfg.merge_max_combined_ratio) * info[major_s].target_area) {
                    bool causes_new_mix = false;
                    for (const AdjLookup& rk : adj_map[minor_s]) {
                        if (rk.nb == major_s) continue;
                        for (const AdjLookup& nk : adj_map[major_s]) {
                            if (nk.nb != rk.nb) continue;
                            const uint16_t comb_m = rk.mask | nk.mask;
                            if ((comb_m & static_cast<uint16_t>(comb_m - 1U)) != 0U) {
                                const bool r_m = ((rk.mask & static_cast<uint16_t>(rk.mask - 1U)) != 0U);
                                const bool n_m = ((nk.mask & static_cast<uint16_t>(nk.mask - 1U)) != 0U);
                                if (!r_m && !n_m) { causes_new_mix = true; break; }
                            }
                            break;
                        }
                        if (causes_new_mix) break;
                    }
                    if (!causes_new_mix && is_superset_connected_after(state_pieces[major_s], state_pieces[minor_s], major_s)) {
                        for (const uint32_t p : state_pieces[minor_s]) p_state[p] = major_s;
                        touched[minor_s] = 1U;
                        touched[major_s] = 1U;
                        ++pass_changes;
                    }
                }
            }
        }
        if (pass_changes == 0U) break;
        io_cur_states = gsys_renumber_compact_with_skip_01_fb(p_state, sentinel);
    }
    return total_splits;
}

// ----------------------------------------------------------------------------
// 断崖全周囲封鎖 (CLIFF_LOCKED) 救済合併: ClfLk == 0 保証
// ----------------------------------------------------------------------------
inline uint32_t gsys_unlock_cliff_locked_states_01_fb(
    const StatePartitionConfigST& cfg,
    const GsysSupernodeGraphST& sn,
    const std::vector<int32_t>& nbr_tbl,
    const std::vector<uint8_t>& biome,
    const std::vector<double>& cell_xyz,
    const std::vector<double>& cell_area_w,
    const std::vector<uint8_t>& skip_contiguous_mask,
    std::vector<uint32_t>& p_state,
    uint32_t& io_cur_states,
    std::vector<uint8_t>& work_sec_bt
) {
    if (cfg.flag_enable_cliff_unlock == 0U || io_cur_states <= 1U) return 0U;
    const uint32_t sentinel = std::numeric_limits<uint32_t>::max();
    uint32_t total_merges = 0U;
    const uint8_t max_passes = (cfg.cliff_unlock_max_passes > 0U) ? cfg.cliff_unlock_max_passes : 1U;

    for (uint8_t pass = 0U; pass < max_passes; ++pass) {
        (void)gsys_refresh_smoothed_work_edges_01_fb(cfg, sn, p_state, work_sec_bt);
        std::vector<GsysStateShapeInfoST> info;
        gsys_compute_state_shape_01_fb(cfg, 2U, sn, nbr_tbl, biome, cell_xyz, cell_area_w,
                                       skip_contiguous_mask, p_state, io_cur_states, info);

        struct LEdge { uint32_t nb; uint32_t tot; uint16_t mask; uint32_t bt_cnt[9]; };
        std::vector<std::vector<LEdge>> ladj(io_cur_states);
        for (size_t sa = 0U; sa < sn.sec_count; ++sa) {
            const uint32_t pa = sn.sec_to_piece[sa];
            const uint32_t ra = p_state[pa];
            if (ra == sentinel || ra >= io_cur_states || info[ra].is_ocean != 0U) continue;
            for (size_t k = 0U; k < 4U; ++k) {
                const size_t sb = static_cast<size_t>(sn.sec_nb[sa * 4U + k]);
                if (sa >= sb) continue;
                const uint32_t pb = sn.sec_to_piece[sb];
                const uint32_t rb = p_state[pb];
                if (rb == sentinel || rb >= io_cur_states || ra == rb || info[rb].is_ocean != 0U) continue;
                const uint8_t raw_bt = (work_sec_bt[sa * 4U + k] <= 8U) ? work_sec_bt[sa * 4U + k] : 0U;
                const uint8_t cbt = gsys_canon_border_type_01_fb(raw_bt);
                auto add_le = [&](uint32_t u, uint32_t v) {
                    for (LEdge& le : ladj[u]) {
                        if (le.nb == v) {
                            le.mask |= static_cast<uint16_t>(1U << cbt);
                            ++le.bt_cnt[raw_bt];
                            ++le.tot;
                            return;
                        }
                    }
                    LEdge le{};
                    le.nb = v; le.tot = 1U; le.mask = static_cast<uint16_t>(1U << cbt); le.bt_cnt[raw_bt] = 1U;
                    ladj[u].push_back(le);
                };
                add_le(ra, rb);
                add_le(rb, ra);
            }
        }

        auto is_cliff_blocked = [&](const LEdge& le) -> bool {
            const double d_tot = static_cast<double>(le.tot);
            if (le.bt_cnt[4] > 0U && (static_cast<double>(le.bt_cnt[4]) >= 0.20 * d_tot || le.bt_cnt[4] >= 4U)) return false;
            if (le.bt_cnt[5] > 0U && (static_cast<double>(le.bt_cnt[5]) >= 0.20 * d_tot || le.bt_cnt[5] >= 4U)) return false;
            if (le.bt_cnt[6] > 0U && (static_cast<double>(le.bt_cnt[6]) >= 0.20 * d_tot || le.bt_cnt[6] >= 4U)) return true;
            return false;
        };

        std::vector<uint8_t> touched(io_cur_states, 0U);
        uint32_t pass_merges = 0U;
        for (uint32_t s = 0U; s < io_cur_states; ++s) {
            if (info[s].is_ocean != 0U || info[s].is_skip != 0U || ladj[s].empty() || touched[s] != 0U) continue;
            bool has_pass = false;
            for (const LEdge& le : ladj[s]) {
                if (!is_cliff_blocked(le)) { has_pass = true; break; }
            }
            if (has_pass) continue;

            uint32_t best_nb = sentinel;
            std::tuple<uint32_t, int64_t, double> best_key{};
            for (const LEdge& le : ladj[s]) {
                const uint32_t nb = le.nb;
                if (info[nb].is_skip != 0U || touched[nb] != 0U) continue;
                uint32_t new_mix = 0U;
                for (const LEdge& sk : ladj[s]) {
                    if (sk.nb == nb) continue;
                    for (const LEdge& nk : ladj[nb]) {
                        if (nk.nb != sk.nb) continue;
                        const uint16_t comb = sk.mask | nk.mask;
                        if ((comb & static_cast<uint16_t>(comb - 1U)) != 0U) ++new_mix;
                        break;
                    }
                }
                const auto key = std::make_tuple(new_mix, -static_cast<int64_t>(le.tot), info[nb].sph_area);
                if (best_nb == sentinel || key < best_key) {
                    best_key = key;
                    best_nb = nb;
                }
            }
            if (best_nb == sentinel) continue;
            for (uint32_t p = 0U; p < sn.p_total; ++p) {
                if (p_state[p] == s) p_state[p] = best_nb;
            }
            touched[s] = 1U;
            touched[best_nb] = 1U;
            ++pass_merges;
            ++total_merges;
        }
        if (pass_merges == 0U) break;
        io_cur_states = gsys_renumber_compact_with_skip_01_fb(p_state, sentinel);
    }
    return total_merges;
}

inline void gsys_finalize_records_and_graph_01_fb(
    const StatePartitionConfigST& cfg,
    const GsysSupernodeGraphST& sn,
    const std::vector<uint8_t>& work_sec_bt,
    const std::vector<uint32_t>& p_state,
    uint32_t n_states,
    const std::vector<double>& cell_xyz,
    const std::vector<uint8_t>& piece_is_archipelago,
    const std::vector<int32_t>& piece_annex_anchor,
    std::vector<uint16_t>& out_sector_states,
    std::vector<StateRecordST>& out_records,
    std::vector<StateEdgeST>& out_edges,
    StatePartitionMetricsST& metrics
) {
    const size_t n    = sn.cell_count;
    const size_t secN = sn.sec_count;
    out_sector_states.resize(secN);
    for (size_t s = 0U; s < secN; ++s) {
        out_sector_states[s] = static_cast<uint16_t>(p_state[sn.sec_to_piece[s]]);
    }

    std::vector<double>   cx(n_states, 0.0), cy(n_states, 0.0), cz(n_states, 0.0);
    std::vector<uint32_t> area_sec(n_states, 0U);
    std::vector<uint8_t>  st_ocean(n_states, 0U);
    std::vector<uint8_t>  st_is_arch(n_states, 0U);
    std::vector<uint8_t>  st_has_islet(n_states, 0U);
    std::vector<uint32_t> coastal_sec(n_states, 0U);
    std::vector<std::array<uint32_t, 128>> bio_hist(n_states);

    for (uint32_t p = 0U; p < sn.p_total; ++p) {
        const uint32_t sid = p_state[p];
        const size_t u = static_cast<size_t>(sn.piece_cell[p]);
        const uint32_t sc = static_cast<uint32_t>(sn.piece_sec_cnt[p]);
        area_sec[sid] += sc;
        cx[sid] += cell_xyz[u * 3U + 0U] * static_cast<double>(sc);
        cy[sid] += cell_xyz[u * 3U + 1U] * static_cast<double>(sc);
        cz[sid] += cell_xyz[u * 3U + 2U] * static_cast<double>(sc);
        st_ocean[sid] = sn.piece_is_ocean[p];
        if (piece_is_archipelago[p] != 0U) st_is_arch[sid] = 1U;
        if (piece_annex_anchor[p] >= 0) st_has_islet[sid] = 1U;
        if (sn.piece_coastal[p] != 0U) coastal_sec[sid] += sc;
        const uint8_t b = sn.piece_biome[p] & 0x7FU;
        bio_hist[sid][b] += sc;
    }

    for (uint32_t s = 0U; s < n_states; ++s) {
        const double len = std::sqrt(cx[s] * cx[s] + cy[s] * cy[s] + cz[s] * cz[s]);
        if (len > 1.0e-12) {
            cx[s] /= len; cy[s] /= len; cz[s] /= len;
        }
    }

    std::vector<uint32_t> intact_cnt(n_states, 0U);
    std::vector<uint32_t> split_touch(n_states, 0U);
    std::vector<uint32_t> rep_cell(n_states, 0U);
    std::vector<double>   rep_dot(n_states, -1.0e9);
    std::vector<uint8_t>  rep_is_intact(n_states, 0U);

    uint32_t split_cells_total = 0U;
    for (size_t u = 0U; u < n; ++u) {
        const size_t base = u * 6U;
        uint16_t sids[6];
        bool same = true;
        sids[0] = out_sector_states[base];
        for (size_t k = 1U; k < 6U; ++k) {
            sids[k] = out_sector_states[base + k];
            if (sids[k] != sids[0]) same = false;
        }
        const double dot = cell_xyz[u * 3U + 0U] * cx[sids[0]] + cell_xyz[u * 3U + 1U] * cy[sids[0]] + cell_xyz[u * 3U + 2U] * cz[sids[0]];
        if (same) {
            const uint32_t s0 = sids[0];
            ++intact_cnt[s0];
            if (rep_is_intact[s0] == 0U || dot > rep_dot[s0]) {
                rep_is_intact[s0] = 1U;
                rep_dot[s0] = dot;
                rep_cell[s0] = static_cast<uint32_t>(u);
            }
        } else {
            ++split_cells_total;
            std::sort(sids, sids + 6);
            for (size_t k = 0U; k < 6U; ++k) {
                if (k == 0U || sids[k] != sids[k - 1U]) {
                    const uint32_t sk = sids[k];
                    ++split_touch[sk];
                    const double d2 = cell_xyz[u * 3U + 0U] * cx[sk] + cell_xyz[u * 3U + 1U] * cy[sk] + cell_xyz[u * 3U + 2U] * cz[sk];
                    if (rep_is_intact[sk] == 0U && d2 > rep_dot[sk]) {
                        rep_dot[sk] = d2;
                        rep_cell[sk] = static_cast<uint32_t>(u);
                    }
                }
            }
        }
    }

    struct RawPair {
        uint64_t key;
        uint8_t  bt;
    };
    std::vector<RawPair> raw_pairs;
    raw_pairs.reserve(100000U);

    for (size_t sa = 0U; sa < secN; ++sa) {
        const uint16_t a = out_sector_states[sa];
        for (size_t k = 0U; k < 4U; ++k) {
            const size_t sb = static_cast<size_t>(sn.sec_nb[sa * 4U + k]);
            if (sa >= sb) continue;
            const uint16_t b = out_sector_states[sb];
            if (a == b) continue;
            const uint16_t lo = (a < b) ? a : b;
            const uint16_t hi = (a < b) ? b : a;
            const uint64_t key = (static_cast<uint64_t>(lo) << 16U) | static_cast<uint64_t>(hi);
            raw_pairs.push_back(RawPair{key, work_sec_bt[sa * 4U + k]});
        }
    }
    std::sort(raw_pairs.begin(), raw_pairs.end(), [](const RawPair& x, const RawPair& y) {
        return x.key < y.key;
    });

    out_edges.clear();
    std::vector<uint16_t> adj_deg(n_states, 0U);
    std::vector<uint8_t>  has_land_nb(n_states, 0U);

    uint32_t land_land_edges = 0U, land_sea_edges = 0U, sea_sea_edges = 0U;
    uint32_t mixed_ll_pairs = 0U;
    size_t i = 0U;
    while (i < raw_pairs.size()) {
        const uint64_t key = raw_pairs[i].key;
        const uint16_t a = static_cast<uint16_t>(key >> 16U);
        const uint16_t b = static_cast<uint16_t>(key & 0xFFFFU);
        uint32_t bts[9]{};
        uint16_t c_mask = 0U;
        size_t j = i;
        while (j < raw_pairs.size() && raw_pairs[j].key == key) {
            const uint8_t bt = (raw_pairs[j].bt <= 8U) ? raw_pairs[j].bt : 0U;
            ++bts[bt];
            c_mask |= static_cast<uint16_t>(1U << gsys_canon_border_type_01_fb(bt));
            ++j;
        }
        const uint32_t tot = static_cast<uint32_t>(j - i);
        i = j;

        if (adj_deg[a] < 65535U) ++adj_deg[a];
        if (adj_deg[b] < 65535U) ++adj_deg[b];

        const bool oa = (st_ocean[a] != 0U);
        const bool ob = (st_ocean[b] != 0U);
        StateEdgeST e{};
        e.state_a = a;
        e.state_b = b;
        e.total_contact_len  = static_cast<uint16_t>(std::min<uint32_t>(tot, 65535U));
        e.river_contact_len  = static_cast<uint16_t>(std::min<uint32_t>(bts[4], 65535U));
        e.valley_contact_len = static_cast<uint16_t>(std::min<uint32_t>(bts[5], 65535U));
        e.cliff_ridge_len    = static_cast<uint16_t>(std::min<uint32_t>(bts[6] + bts[7], 65535U));
        e.bottleneck_len     = static_cast<uint16_t>(std::min<uint32_t>(bts[8], 65535U));

        if (oa != ob) {
            ++land_sea_edges;
            e.primary_edge_type = static_cast<uint8_t>(StatePrimaryEdgeType::LAND_SEA_COAST);
            e.crossable_flags   = STATE_EDGE_FLAG_NAVAL;
        } else if (oa && ob) {
            ++sea_sea_edges;
            e.primary_edge_type = static_cast<uint8_t>(StatePrimaryEdgeType::SEA_TO_SEA);
            e.crossable_flags   = STATE_EDGE_FLAG_NAVAL;
        } else {
            ++land_land_edges;
            if ((c_mask & static_cast<uint16_t>(c_mask - 1U)) != 0U) {
                ++mixed_ll_pairs;
            }
            has_land_nb[a] = 1U;
            has_land_nb[b] = 1U;
            const double d_tot = static_cast<double>(tot);
            if (bts[4] > 0U && (static_cast<double>(bts[4]) >= 0.20 * d_tot || bts[4] >= 4U)) {
                e.primary_edge_type = static_cast<uint8_t>(StatePrimaryEdgeType::BRIDGE_MAJOR_RIVER);
                e.crossable_flags   = STATE_EDGE_FLAG_LAND_PASSABLE | STATE_EDGE_FLAG_NEEDS_BRIDGE;
            } else if (bts[5] > 0U && (static_cast<double>(bts[5]) >= 0.20 * d_tot || bts[5] >= 4U)) {
                e.primary_edge_type = static_cast<uint8_t>(StatePrimaryEdgeType::BRIDGE_DEEP_VALLEY);
                e.crossable_flags   = STATE_EDGE_FLAG_LAND_PASSABLE | STATE_EDGE_FLAG_NEEDS_BRIDGE;
            } else if (bts[6] > 0U && (static_cast<double>(bts[6]) >= 0.20 * d_tot || bts[6] >= 4U)) {
                e.primary_edge_type = static_cast<uint8_t>(StatePrimaryEdgeType::BLOCKED_ESCARPMENT);
                e.crossable_flags   = STATE_EDGE_FLAG_CLIFF_BLOCKED;
            } else if (bts[7] > 0U && (static_cast<double>(bts[7]) >= 0.20 * d_tot || bts[7] >= 4U)) {
                e.primary_edge_type = static_cast<uint8_t>(StatePrimaryEdgeType::MOUNTAIN_RIDGE);
                e.crossable_flags   = STATE_EDGE_FLAG_LAND_PASSABLE;
            } else if (bts[8] > 0U && (static_cast<double>(bts[8]) >= 0.15 * d_tot || bts[8] >= 2U)) {
                e.primary_edge_type = static_cast<uint8_t>(StatePrimaryEdgeType::BOTTLENECK_CHOKE);
                e.crossable_flags   = STATE_EDGE_FLAG_LAND_PASSABLE;
            } else {
                e.primary_edge_type = static_cast<uint8_t>(StatePrimaryEdgeType::OPEN_LAND);
                e.crossable_flags   = STATE_EDGE_FLAG_LAND_PASSABLE;
            }
            if ((bts[4] > 0U || bts[5] > 0U) &&
                e.primary_edge_type != static_cast<uint8_t>(StatePrimaryEdgeType::BLOCKED_ESCARPMENT)) {
                e.crossable_flags |= STATE_EDGE_FLAG_NEEDS_BRIDGE;
            }
        }
        out_edges.push_back(e);
    }

    out_records.resize(n_states);
    uint32_t land_states = 0U, sea_states = 0U, coastal_sea_states = 0U, open_ocean_states = 0U;
    uint32_t isolated_islands = 0U, intact_land_hexes = 0U;

    for (uint32_t s = 0U; s < n_states; ++s) {
        uint8_t dom_b = 0U;
        uint32_t best_c = 0U;
        for (size_t b = 0U; b < 128U; ++b) {
            if (bio_hist[s][b] > best_c) {
                best_c = bio_hist[s][b];
                dom_b = static_cast<uint8_t>(b);
            }
        }
        uint8_t dflags = 0U;
        uint8_t tier   = 2U;
        if (st_ocean[s] != 0U) {
            ++sea_states;
            dflags |= STATE_DOMAIN_OCEAN;
            if (static_cast<double>(coastal_sec[s]) >= 0.5 * static_cast<double>(area_sec[s])) {
                dflags |= STATE_DOMAIN_COASTAL_SEA;
                ++coastal_sea_states;
            } else {
                ++open_ocean_states;
            }
            tier = 1U;
        } else {
            ++land_states;
            intact_land_hexes += intact_cnt[s];
            if (has_land_nb[s] == 0U) {
                dflags |= STATE_DOMAIN_ISLAND;
                ++isolated_islands;
            }
            if (st_is_arch[s] != 0U) dflags |= STATE_DOMAIN_ARCHIPELAGO;
            if (st_has_islet[s] != 0U) dflags |= STATE_DOMAIN_HAS_COASTAL_ISLET;
            if (test_state_biome_mask_bit_st07(cfg.habitable_biome_mask_lo, cfg.habitable_biome_mask_hi, dom_b)) {
                tier = 3U;
            } else if (test_state_biome_mask_bit_st07(cfg.polar_biome_mask_lo, cfg.polar_biome_mask_hi, dom_b) ||
                       test_state_biome_mask_bit_st07(cfg.harsh_biome_mask_lo, cfg.harsh_biome_mask_hi, dom_b)) {
                tier = 0U;
            } else {
                tier = 2U;
            }
        }

        StateRecordST rec{};
        rec.centroid_x          = static_cast<float>(cx[s]);
        rec.centroid_y          = static_cast<float>(cy[s]);
        rec.centroid_z          = static_cast<float>(cz[s]);
        rec.area_sectors        = area_sec[s];
        rec.representative_cell = rep_cell[s];
        rec.state_id            = static_cast<uint16_t>(s);
        rec.intact_hex_count    = static_cast<uint16_t>(std::min<uint32_t>(intact_cnt[s], 65535U));
        rec.split_hex_count     = static_cast<uint16_t>(std::min<uint32_t>(split_touch[s], 65535U));
        rec.adj_degree          = adj_deg[s];
        rec.dominant_biome      = dom_b;
        rec.domain_flags        = dflags;
        rec.urban_tier_hint     = tier;
        rec.reserved_u8         = 0U;
        out_records[s] = rec;
    }

    metrics.total_states           = n_states;
    metrics.land_states            = land_states;
    metrics.sea_states             = sea_states;
    metrics.coastal_sea_states     = coastal_sea_states;
    metrics.open_ocean_states      = open_ocean_states;
    metrics.isolated_island_states = isolated_islands;
    metrics.total_graph_edges      = static_cast<uint32_t>(out_edges.size());
    metrics.land_land_edges        = land_land_edges;
    metrics.land_sea_edges         = land_sea_edges;
    metrics.sea_sea_edges          = sea_sea_edges;
    metrics.intact_land_hexes       = intact_land_hexes;
    metrics.split_cells_total       = split_cells_total;
    metrics.mixed_border_edge_pairs = mixed_ll_pairs;
}

inline StatePipelineDiagCode execute_state_partitioner_g01_fb(
    const StatePartitionConfigST& cfg,
    const StatePartitionInputViewST& input,
    std::vector<uint16_t>& out_sector_states,
    std::vector<StateRecordST>& out_records,
    std::vector<StateEdgeST>& out_edges,
    std::vector<int32_t>& out_nbr_tbl,
    std::vector<int32_t>& out_opp_tbl,
    StatePartitionMetricsST& out_metrics
) {
    out_metrics = StatePartitionMetricsST{};
    if (input.biome_raw == nullptr || input.packed_edges == nullptr) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_STATE_NULL_PTR);
        return FAIL_STATE_NULL_PTR;
    }
    const size_t n = static_cast<size_t>(cfg.map_width) * static_cast<size_t>(cfg.map_height);
    if (cfg.map_width == 0U || cfg.map_height == 0U || input.cell_count != n) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_STATE_INVALID_DIMENSIONS);
        return FAIL_STATE_INVALID_DIMENSIONS;
    }

    std::vector<double> cell_xyz;
    if (!gsys_build_topology_tables_01_fb(cfg.map_width, cfg.map_height, out_nbr_tbl, out_opp_tbl, cell_xyz)) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_STATE_INVALID_DIMENSIONS);
        return FAIL_STATE_INVALID_DIMENSIONS;
    }

    std::vector<uint8_t> biome(n, 0U);
    std::vector<uint8_t> is_ocean(n, 0U);
    for (size_t u = 0U; u < n; ++u) {
        biome[u]    = input.biome_raw[u] & 0x7FU;
        is_ocean[u] = test_state_biome_mask_bit_st07(cfg.ocean_biome_mask_lo, cfg.ocean_biome_mask_hi, biome[u]) ? 1U : 0U;
    }

    std::vector<double> cell_noise;
    gsys_build_spherical_noise_01_fb(cfg, n, cell_xyz, cell_noise);

    std::vector<double> cell_area_w(n, 1.0);
    if (cfg.flag_enable_spherical_correction != 0U) {
        const int32_t h_i32 = static_cast<int32_t>(cfg.map_height);
        const int32_t w_i32 = static_cast<int32_t>(cfg.map_width);
        const double min_w  = static_cast<double>(cfg.min_polar_cos_weight);
        for (int32_t r = 0; r < h_i32; ++r) {
            const double lat = ((static_cast<double>(r) + 0.5) / static_cast<double>(h_i32) - 0.5) * std::numbers::pi;
            const double w_lat = std::max(std::cos(lat), min_w);
            const size_t row_base = static_cast<size_t>(r) * static_cast<size_t>(w_i32);
            for (int32_t c = 0; c < w_i32; ++c) {
                cell_area_w[row_base + static_cast<size_t>(c)] = w_lat;
            }
        }
    }

    std::vector<int32_t>  lm_id;
    std::vector<uint32_t> lm_sz;
    std::vector<uint8_t>  is_coastal_sea;
    bool has_ocean = false, has_land = false;
    gsys_compute_landmasses_and_coastal_sea_01_fb(
        cfg, n, out_nbr_tbl, is_ocean, lm_id, lm_sz, is_coastal_sea, has_ocean, has_land
    );

    GsysSupernodeGraphST sn;
    gsys_build_supernodes_01_fb(n, input.packed_edges, out_nbr_tbl, out_opp_tbl, biome, is_ocean, is_coastal_sea, sn);
    out_metrics.supernode_count = sn.p_total;

    // Stage 0: 初期自然区画 ＋ 極小/細長吸収 ＋ 島嶼整理 (対岸編入・諸島化)
    std::vector<uint32_t> p_state;
    out_metrics.initial_regions = gsys_label_initial_regions_01_fb(cfg, sn, p_state);

    const uint32_t abs_land_1  = gsys_greedy_absorb_regions_01_fb(sn, cell_area_w, p_state, static_cast<uint32_t>(cfg.micro_land_min_sectors), 0U, 12U);
    const uint32_t abs_slender = gsys_absorb_slender_ribbons_01_fb(cfg, sn, out_nbr_tbl, cell_area_w, p_state);
    const uint32_t abs_speckle = gsys_greedy_absorb_regions_01_fb(sn, cell_area_w, p_state, static_cast<uint32_t>(cfg.speckle_land_min_sectors), 0U, 2U);
    const uint32_t abs_land_2  = gsys_greedy_absorb_regions_01_fb(sn, cell_area_w, p_state, static_cast<uint32_t>(cfg.micro_land_min_sectors), 0U, 12U);
    const uint32_t abs_sea     = gsys_greedy_absorb_regions_01_fb(sn, cell_area_w, p_state, static_cast<uint32_t>(cfg.micro_sea_min_sectors), 1U, 12U);

    out_metrics.absorbed_land_micro      = abs_land_1 + abs_land_2;
    out_metrics.absorbed_slender_ribbons = abs_slender;
    out_metrics.absorbed_inland_speckles = abs_speckle;
    out_metrics.absorbed_sea_micro       = abs_sea;

    std::vector<int32_t> piece_annex_anchor;
    std::vector<uint8_t> piece_is_archipelago;
    gsys_organize_islands_01_fb(
        cfg, sn, out_nbr_tbl, cell_xyz, is_ocean, lm_id, lm_sz, has_ocean,
        p_state, piece_annex_anchor, piece_is_archipelago, out_metrics
    );

    const uint32_t sentinel = std::numeric_limits<uint32_t>::max();
    std::vector<uint8_t> skip_contiguous_mask(sn.p_total, 0U);
    for (uint32_t p = 0U; p < sn.p_total; ++p) {
        if (piece_annex_anchor[p] >= 0 || piece_is_archipelago[p] != 0U) {
            skip_contiguous_mask[p] = 1U;
        }
    }

    uint32_t cur_states = gsys_renumber_compact_with_skip_01_fb(p_state, sentinel);
    out_metrics.stage0_states = cur_states;

    std::vector<uint8_t> work_sec_bt = sn.sec_bt;
    uint32_t smoothed_total = 0U;
    uint32_t hom_merges_total = 0U;
    uint32_t bts_splits_total = 0U;
    uint32_t snap_flips_total = 0U;

    // 作業用境界の初期平滑化 (両端同種に挟まれた <= boundary_spike_smooth_len の微小混入を正規化)
    smoothed_total += gsys_refresh_smoothed_work_edges_01_fb(cfg, sn, p_state, work_sec_bt);

    // 反復緩和ループ (Cycle 1 .. split_merge_cycles): 分割 -> スナップ -> 単一種別保証合併 -> 境界遷移点分割
    const uint32_t n_cycles = std::min<uint32_t>(3U, std::max<uint32_t>(1U, static_cast<uint32_t>(cfg.split_merge_cycles)));
    const uint32_t bypass_cutoff = (cfg.bypass_target_states > 0U)
        ? (cfg.bypass_target_states * static_cast<uint32_t>(cfg.bypass_threshold_percent) / 100U)
        : std::numeric_limits<uint32_t>::max();

    uint32_t cycle_counts[3] = { cur_states, cur_states, cur_states };
    uint8_t  bypassed_stage  = 0U;

    for (uint32_t cyc = 0U; cyc < n_cycles; ++cyc) {
        if (cfg.bypass_target_states > 0U && cur_states >= bypass_cutoff) {
            if (bypassed_stage == 0U) bypassed_stage = static_cast<uint8_t>(cyc + 1U);
        } else {
            gsys_subdivide_stage_01_fb(
                cfg, cyc, sn, biome, is_ocean, is_coastal_sea, cell_xyz, cell_area_w, cell_noise,
                piece_annex_anchor, piece_is_archipelago, skip_contiguous_mask,
                p_state, cur_states
            );
            snap_flips_total += gsys_snap_double_borders_01_fb(cfg, sn, skip_contiguous_mask, p_state, cur_states);
            snap_flips_total += gsys_snap_sandwiched_strips_01_fb(cfg, sn, skip_contiguous_mask, p_state, cur_states);
        }

        hom_merges_total += gsys_homogeneous_merge_phase_01_fb(
            cfg, cyc, sn, out_nbr_tbl, biome, cell_xyz, cell_area_w, skip_contiguous_mask,
            p_state, cur_states, work_sec_bt, smoothed_total
        );

        bts_splits_total += gsys_boundary_transition_split_phase_01_fb(
            cfg, cyc, sn, out_nbr_tbl, biome, cell_xyz, cell_area_w, skip_contiguous_mask,
            p_state, cur_states, work_sec_bt, smoothed_total
        );

        cycle_counts[cyc] = cur_states;
    }
    for (uint32_t rem = n_cycles; rem < 3U; ++rem) {
        cycle_counts[rem] = cur_states;
    }

    out_metrics.cycle_states[0]     = cycle_counts[0];
    out_metrics.cycle_states[1]     = cycle_counts[1];
    out_metrics.cycle_states[2]     = cycle_counts[2];
    out_metrics.stage1_states       = cycle_counts[0];
    out_metrics.stage2_states       = cycle_counts[1];
    out_metrics.stage3_states       = cycle_counts[2];
    out_metrics.bypassed_from_stage = bypassed_stage;
    out_metrics.border_snap_flips   = snap_flips_total;

    // 最終収束: 断崖全周囲封鎖(ClfLk)ステートの救済合併 -> 必要時 遷移分割クリーンアップ
    const uint32_t cliff_merges = gsys_unlock_cliff_locked_states_01_fb(
        cfg, sn, out_nbr_tbl, biome, cell_xyz, cell_area_w, skip_contiguous_mask,
        p_state, cur_states, work_sec_bt
    );
    out_metrics.cliff_unlock_merges = cliff_merges;
    if (cliff_merges > 0U) {
        bts_splits_total += gsys_boundary_transition_split_phase_01_fb(
            cfg, n_cycles - 1U, sn, out_nbr_tbl, biome, cell_xyz, cell_area_w, skip_contiguous_mask,
            p_state, cur_states, work_sec_bt, smoothed_total
        );
    }

    // 完全六角形 0 セルの通常陸ステート統合 (極小島編入直前に実施)
    for (int pass = 0; pass < 4; ++pass) {
        std::vector<uint32_t> intact_cnt(cur_states, 0U);
        std::vector<uint8_t>  st_ocean(cur_states, 0U);
        std::vector<uint8_t>  st_skip(cur_states, 0U);
        for (uint32_t p = 0U; p < sn.p_total; ++p) {
            if (p_state[p] == sentinel) continue;
            st_ocean[p_state[p]] = sn.piece_is_ocean[p];
            if (skip_contiguous_mask[p] != 0U) st_skip[p_state[p]] = 1U;
        }
        for (size_t u = 0U; u < n; ++u) {
            const uint32_t s0 = p_state[sn.sec_to_piece[u * 6U]];
            if (s0 == sentinel) continue;
            bool same = true;
            for (size_t k = 1U; k < 6U; ++k) {
                if (p_state[sn.sec_to_piece[u * 6U + k]] != s0) {
                    same = false;
                    break;
                }
            }
            if (same) ++intact_cnt[s0];
        }
        std::vector<uint8_t> zero_mask(cur_states, 0U);
        bool any_zero = false;
        for (uint32_t s = 0U; s < cur_states; ++s) {
            if (st_ocean[s] == 0U && st_skip[s] == 0U && intact_cnt[s] == 0U) {
                zero_mask[s] = 1U;
                any_zero = true;
            }
        }
        if (!any_zero) break;
        const uint32_t merged = gsys_greedy_absorb_regions_01_fb(
            sn, cell_area_w, p_state, 0U, 0U, 12U, &zero_mask, &skip_contiguous_mask
        );
        if (merged == 0U) break;
        cur_states = gsys_renumber_compact_with_skip_01_fb(p_state, sentinel);
    }

    // 本土近接極小島を確定済み対岸ステートへ正式編入
    for (uint32_t p = 0U; p < sn.p_total; ++p) {
        if (piece_annex_anchor[p] >= 0) {
            const size_t ac = static_cast<size_t>(piece_annex_anchor[p]);
            const uint32_t anchor_sid = p_state[sn.sec_to_piece[ac * 6U]];
            p_state[p] = (anchor_sid != sentinel) ? anchor_sid : 0U;
        }
    }

    // 最終作業境界の平滑化 ＆ Stage 4: 属性レコードおよび隣接グラフ構築
    smoothed_total += gsys_refresh_smoothed_work_edges_01_fb(cfg, sn, p_state, work_sec_bt);
    out_metrics.spike_smoothed_edges = smoothed_total;
    out_metrics.homogeneous_merges   = hom_merges_total;
    out_metrics.transition_splits    = bts_splits_total;

    gsys_finalize_records_and_graph_01_fb(
        cfg, sn, work_sec_bt, p_state, cur_states, cell_xyz,
        piece_is_archipelago, piece_annex_anchor,
        out_sector_states, out_records, out_edges, out_metrics
    );

    out_metrics.diag_code = static_cast<uint8_t>(PASS_STATE_SUCCESS);
    return PASS_STATE_SUCCESS;
}

#endif // G_SYSTEM_FB_01_FB_STATE_PARTITIONER_HPP
