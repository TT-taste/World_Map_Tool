// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef U_SYSTEM_FB_02_FB_UNIQUE_GEO_AND_ANCHOR_EDITOR_HPP
#define U_SYSTEM_FB_02_FB_UNIQUE_GEO_AND_ANCHOR_EDITOR_HPP

// ============================================================================
// U_system 機能ブロック: 02_FB_unique_geo_and_anchor_editor
// 仕様書: src/U_system/01_FB_docs/02_FB_unique_geo_and_anchor_editor.md
// 責務:
//   - UniqueGeoPatchRecordST 配列による決定論的差分地形編集 (標高・バイオーム・河川)
//   - UniqueAnchorOverrideST 配列の座標正規化・予約構造物検証
//   - ゼロヒープ契約 (呼出元提供バッファのみ使用)
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

#include "../../ST/04_PUB_output_geometry.hpp"
#include "../../ST/10_PUB_unique_celestial.hpp"

inline void usys_apply_patch_to_cell_02_fb(
    uint32_t u,
    const UniqueGeoPatchRecordST& p,
    const UniqueCelestialConfigST& cfg,
    UniqueCelestialWorkspaceST& ws
) noexcept {
    const int16_t cur_elev = ws.elev_m[u];
    const bool is_land = (cur_elev >= cfg.sea_level_m);
    if (p.condition_kind == UNIQUE_COND_LAND_ONLY && !is_land) {
        return;
    }
    if (p.condition_kind == UNIQUE_COND_SEA_ONLY && is_land) {
        return;
    }

    if ((p.patch_op & UNIQUE_PATCH_ELEV_SET) != 0U) {
        const int32_t clamped = std::clamp<int32_t>(p.elev_value_m, -32767, 32767);
        ws.elev_m[u] = static_cast<int16_t>(clamped);
    } else if ((p.patch_op & UNIQUE_PATCH_ELEV_ADD) != 0U) {
        const int32_t sum = static_cast<int32_t>(cur_elev) + static_cast<int32_t>(p.elev_delta_m);
        ws.elev_m[u] = static_cast<int16_t>(std::clamp<int32_t>(sum, -32767, 32767));
    }

    if ((p.patch_op & UNIQUE_PATCH_BIOME_SET) != 0U) {
        ws.biome_id[u] = p.biome_id;
    }

    if ((p.patch_op & UNIQUE_PATCH_RIVER_SET) != 0U) {
        const int32_t iw = static_cast<int32_t>(cfg.map_width);
        const int32_t ih = static_cast<int32_t>(cfg.map_height);
        const int32_t uc = static_cast<int32_t>(u % static_cast<uint32_t>(iw));
        const int32_t ur = static_cast<int32_t>(u / static_cast<uint32_t>(iw));
        const uint8_t new_mask = static_cast<uint8_t>(p.river_mask & 0x3FU);
        ws.river_edges[u] = new_mask;

        for (int32_t d = 0; d < 6; ++d) {
            const int32_t v_i = hex_row_stagger_neighbor_index_st04(uc, ur, d, iw, ih);
            if (v_i < 0) {
                continue;
            }
            const int32_t vr = v_i / iw;
            const int32_t vc = v_i % iw;
            int32_t od = hex_oddq_opposite_dir_st04(d);
            if (hex_row_stagger_neighbor_index_st04(vc, vr, od, iw, ih) != static_cast<int32_t>(u)) {
                od = -1;
                for (int32_t d2 = 0; d2 < 6; ++d2) {
                    if (hex_row_stagger_neighbor_index_st04(vc, vr, d2, iw, ih) == static_cast<int32_t>(u)) {
                        od = d2;
                        break;
                    }
                }
            }
            if (od < 0) {
                continue;
            }
            const uint8_t obit = static_cast<uint8_t>(1U << static_cast<unsigned>(od));
            if ((new_mask & static_cast<uint8_t>(1U << static_cast<unsigned>(d))) != 0U) {
                ws.river_edges[static_cast<size_t>(v_i)] |= obit;
            } else {
                ws.river_edges[static_cast<size_t>(v_i)] &= static_cast<uint8_t>(~obit);
            }
        }
    }
}

inline UniqueCelestialDiagCode execute_unique_geo_and_anchor_editor_02_fb(
    const UniqueCelestialConfigST& cfg,
    UniqueCelestialWorkspaceST& ws,
    UniqueCelestialMetricsST& io_metrics
) noexcept {
    if (cfg.map_width == 0U || cfg.map_height == 0U) {
        io_metrics.diag_code = FAIL_UNIQUE_INVALID_DIMENSIONS;
        return FAIL_UNIQUE_INVALID_DIMENSIONS;
    }

    const uint32_t w = static_cast<uint32_t>(cfg.map_width);
    const uint32_t h = static_cast<uint32_t>(cfg.map_height);
    const uint32_t total_u32 = w * h;

    if (ws.elev_m == nullptr || ws.biome_id == nullptr || ws.river_edges == nullptr ||
        ws.cell_capacity < total_u32) {
        io_metrics.diag_code = FAIL_UNIQUE_NULL_PTR;
        return FAIL_UNIQUE_NULL_PTR;
    }

    // -------------------------------------------------------------------------
    // 1. 決定論的地形差分パッチ適用
    // -------------------------------------------------------------------------
    uint32_t applied_patches = 0U;
    if (cfg.apply_geo_patches != 0U && cfg.patch_count > 0U) {
        if (ws.patches == nullptr) {
            io_metrics.diag_code = FAIL_UNIQUE_NULL_PTR;
            return FAIL_UNIQUE_NULL_PTR;
        }
        for (uint32_t pi = 0U; pi < cfg.patch_count; ++pi) {
            const UniqueGeoPatchRecordST& p = ws.patches[pi];
            if (p.col_start >= cfg.map_width || p.row_start >= cfg.map_height) {
                io_metrics.diag_code = FAIL_UNIQUE_PATCH_INVALID;
                return FAIL_UNIQUE_PATCH_INVALID;
            }

            if (p.shape_kind == UNIQUE_SHAPE_CELL) {
                const uint32_t u = static_cast<uint32_t>(p.row_start) * w + static_cast<uint32_t>(p.col_start);
                usys_apply_patch_to_cell_02_fb(u, p, cfg, ws);
                ++applied_patches;
            } else if (p.shape_kind == UNIQUE_SHAPE_BOX) {
                const uint32_t r0 = static_cast<uint32_t>(p.row_start);
                const uint32_t r1 = std::min<uint32_t>(h - 1U, static_cast<uint32_t>(std::max(p.row_start, p.row_end)));
                const uint32_t c0 = static_cast<uint32_t>(p.col_start);
                const uint32_t c1 = static_cast<uint32_t>(p.col_end % cfg.map_width);
                const uint32_t span_c = (c1 >= c0) ? (c1 - c0 + 1U) : (w - c0 + c1 + 1U);
                for (uint32_t r = r0; r <= r1; ++r) {
                    for (uint32_t dc = 0U; dc < span_c; ++dc) {
                        const uint32_t c = (c0 + dc) % w;
                        const uint32_t u = r * w + c;
                        usys_apply_patch_to_cell_02_fb(u, p, cfg, ws);
                    }
                }
                ++applied_patches;
            } else if (p.shape_kind == UNIQUE_SHAPE_HEX_DISK) {
                if (ws.bfs_queue_u32 == nullptr || ws.bfs_stamp_u32 == nullptr) {
                    io_metrics.diag_code = FAIL_UNIQUE_NULL_PTR;
                    return FAIL_UNIQUE_NULL_PTR;
                }
                for (uint32_t i = 0U; i < total_u32; ++i) {
                    ws.bfs_stamp_u32[i] = 0U;
                }
                const uint32_t seed_u = static_cast<uint32_t>(p.row_start) * w + static_cast<uint32_t>(p.col_start);
                uint32_t qh = 0U;
                uint32_t qt = 0U;
                ws.bfs_queue_u32[qt++] = seed_u;
                ws.bfs_stamp_u32[seed_u] = 1U;
                uint32_t layer_end = qt;
                uint32_t dist = 0U;
                const uint32_t max_rad = static_cast<uint32_t>(p.radius_cells);
                const int32_t iw = static_cast<int32_t>(w);
                const int32_t ih = static_cast<int32_t>(h);

                while (qh < qt) {
                    if (qh == layer_end) {
                        ++dist;
                        if (dist > max_rad) {
                            break;
                        }
                        layer_end = qt;
                    }
                    const uint32_t u = ws.bfs_queue_u32[qh++];
                    usys_apply_patch_to_cell_02_fb(u, p, cfg, ws);
                    if (dist < max_rad) {
                        const int32_t ur = static_cast<int32_t>(u / w);
                        const int32_t uc = static_cast<int32_t>(u % w);
                        for (int32_t d = 0; d < 6; ++d) {
                            const int32_t v_i = hex_row_stagger_neighbor_index_st04(uc, ur, d, iw, ih);
                            if (v_i < 0) continue;
                            const uint32_t v = static_cast<uint32_t>(v_i);
                            if (ws.bfs_stamp_u32[v] == 0U) {
                                ws.bfs_stamp_u32[v] = 1U;
                                ws.bfs_queue_u32[qt++] = v;
                            }
                        }
                    }
                }
                ++applied_patches;
            } else {
                io_metrics.diag_code = FAIL_UNIQUE_PATCH_INVALID;
                return FAIL_UNIQUE_PATCH_INVALID;
            }
        }

        // パッチ適用後に基本統計量を再集計
        int32_t emin = std::numeric_limits<int32_t>::max();
        int32_t emax = std::numeric_limits<int32_t>::min();
        uint32_t land_cnt = 0U;
        uint32_t sea_cnt = 0U;
        uint32_t riv_cells = 0U;
        uint32_t riv_dir_cnt = 0U;
        for (uint32_t i = 0U; i < total_u32; ++i) {
            const int32_t e = static_cast<int32_t>(ws.elev_m[i]);
            if (e < emin) emin = e;
            if (e > emax) emax = e;
            if (e >= cfg.sea_level_m) ++land_cnt; else ++sea_cnt;
            const uint8_t rm = ws.river_edges[i];
            if (rm != 0U) {
                ++riv_cells;
                for (int d = 0; d < 6; ++d) {
                    if ((rm & static_cast<uint8_t>(1U << static_cast<unsigned>(d))) != 0U) ++riv_dir_cnt;
                }
            }
        }
        io_metrics.elev_min_m  = emin;
        io_metrics.elev_max_m  = emax;
        io_metrics.land_cells  = land_cnt;
        io_metrics.sea_cells   = sea_cnt;
        io_metrics.river_cells = riv_cells;
        io_metrics.river_edges = riv_dir_cnt / 2U;
    }
    io_metrics.patches_applied = applied_patches;

    // -------------------------------------------------------------------------
    // 2. アンカー・特別構造物予約検証
    // -------------------------------------------------------------------------
    uint32_t valid_anchors = 0U;
    if (cfg.apply_anchor_overrides != 0U && cfg.anchor_override_count > 0U) {
        if (ws.anchors == nullptr) {
            io_metrics.diag_code = FAIL_UNIQUE_NULL_PTR;
            return FAIL_UNIQUE_NULL_PTR;
        }
        for (uint32_t ai = 0U; ai < cfg.anchor_override_count; ++ai) {
            UniqueAnchorOverrideST& a = ws.anchors[ai];
            a.is_validated = 0U;

            const bool has_valid_uv =
                std::isfinite(a.target_u) && std::isfinite(a.target_v) &&
                a.target_u >= 0.0f && a.target_u <= 1.0f &&
                a.target_v >= 0.0f && a.target_v <= 1.0f &&
                (a.target_u > 0.0f || a.target_v > 0.0f);

            if (a.col < cfg.map_width && a.row < cfg.map_height && !has_valid_uv) {
                const float stagger = ((a.row & 1U) != 0U) ? 0.5f : 0.0f;
                a.target_u = std::clamp((static_cast<float>(a.col) + stagger + 0.5f) / static_cast<float>(w), 0.0f, 0.999999f);
                a.target_v = std::clamp((static_cast<float>(a.row) + 0.5f) / static_cast<float>(h), 0.0f, 0.999999f);
            } else if (has_valid_uv) {
                const uint32_t est_r = std::min<uint32_t>(h - 1U, static_cast<uint32_t>(std::floor(a.target_v * static_cast<float>(h))));
                const float stagger = ((est_r & 1U) != 0U) ? 0.5f : 0.0f;
                const int32_t est_c = static_cast<int32_t>(std::floor(a.target_u * static_cast<float>(w) - stagger));
                a.row = static_cast<uint16_t>(est_r);
                a.col = static_cast<uint16_t>(((est_c % static_cast<int32_t>(w)) + static_cast<int32_t>(w)) % static_cast<int32_t>(w));
            } else if (a.col >= cfg.map_width || a.row >= cfg.map_height) {
                io_metrics.diag_code = FAIL_UNIQUE_ANCHOR_INVALID;
                return FAIL_UNIQUE_ANCHOR_INVALID;
            }

            if (a.target_kind == UNIQUE_ANCHOR_STATE &&
                a.target_state_id == UNIQUE_INVALID_STATE_ID_U16 &&
                ws.fixed_cell_states != nullptr) {
                const uint32_t cell_u = static_cast<uint32_t>(a.row) * w + static_cast<uint32_t>(a.col);
                a.target_state_id = ws.fixed_cell_states[cell_u];
            }

            if (a.target_kind == UNIQUE_ANCHOR_PORTAL && a.target_portal_id == UNIQUE_INVALID_PORTAL_ID_U16) {
                io_metrics.diag_code = FAIL_UNIQUE_ANCHOR_INVALID;
                return FAIL_UNIQUE_ANCHOR_INVALID;
            }

            a.is_validated = 1U;
            ++valid_anchors;
        }
    }
    io_metrics.anchors_validated = valid_anchors;
    io_metrics.diag_code = PASS_UNIQUE_SUCCESS;
    return PASS_UNIQUE_SUCCESS;
}

#endif // U_SYSTEM_FB_02_FB_UNIQUE_GEO_AND_ANCHOR_EDITOR_HPP
