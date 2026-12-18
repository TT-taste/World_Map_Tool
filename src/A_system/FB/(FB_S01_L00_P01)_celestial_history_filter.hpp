// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L00_P01_CELESTIAL_HISTORY_FILTER_HPP
#define FB_S01_L00_P01_CELESTIAL_HISTORY_FILTER_HPP

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>

#include "../../ST/00_PUB_celestial_physics.hpp"

// =============================================================================
// L00-P01: 純粋物理共通カーネル (歴史フィルタ / 球面論理近傍 / Planchon-Darboux水理)
// 責務:
//   - ゼロI/O・ゼロヒープ・出力格子規格非依存で CelestialPhysicalFieldViewST のみ操作
//   - 論理8近傍＋東西周期・南北極点 W/2 折り返しによる完全閉合球面トポロジー提供
//   - Planchon-Darboux ピット埋め + Kahn トポロジカルDAG水文解析の実行
// =============================================================================

// -----------------------------------------------------------------------------
// 決定論的ハッシュ ＆ 3D球面ノイズ・乱数球面座標導出関数群
// -----------------------------------------------------------------------------
inline uint32_t hash_u32_l00_fb(uint32_t x, uint32_t seed) noexcept {
    uint32_t h = x ^ seed;
    h ^= h >> 16;
    h *= 0x7feb352dU;
    h ^= h >> 15;
    h *= 0x846ca68bU;
    h ^= h >> 16;
    return h;
}

inline float hash_unit_float_l00_fb(uint32_t x, uint32_t seed) noexcept {
    return static_cast<float>(hash_u32_l00_fb(x, seed) & 0x00FFFFFFU) / static_cast<float>(0x01000000U);
}

inline float hash_signed_float_l00_fb(uint32_t x, uint32_t seed) noexcept {
    return hash_unit_float_l00_fb(x, seed) * 2.0f - 1.0f;
}

inline void seed_to_unit_sphere_l00_fb(
    uint32_t seed,
    uint32_t salt,
    float max_abs_sin_lat,
    float& out_x,
    float& out_y,
    float& out_z
) noexcept {
    static constexpr float PI_VAL = 3.14159265358979323846f;
    const float u = hash_signed_float_l00_fb(salt * 29U + 3U, seed) * std::clamp(max_abs_sin_lat, 0.05f, 0.98f);
    const float lon = hash_signed_float_l00_fb(salt * 53U + 11U, seed) * PI_VAL;
    const float r_xy = std::sqrt(std::max(0.0f, 1.0f - u * u));
    out_x = r_xy * std::cos(lon);
    out_y = u;
    out_z = r_xy * std::sin(lon);
}

inline float value_noise_3d_l00_fb(float x, float y, float z, uint32_t seed) noexcept {
    const int32_t ix = static_cast<int32_t>(std::floor(x));
    const int32_t iy = static_cast<int32_t>(std::floor(y));
    const int32_t iz = static_cast<int32_t>(std::floor(z));
    const float fx = x - static_cast<float>(ix);
    const float fy = y - static_cast<float>(iy);
    const float fz = z - static_cast<float>(iz);
    const float ux = fx * fx * (3.0f - 2.0f * fx);
    const float uy = fy * fy * (3.0f - 2.0f * fy);
    const float uz = fz * fz * (3.0f - 2.0f * fz);

    auto corner = [&](int32_t dx, int32_t dy, int32_t dz) noexcept -> float {
        const uint32_t key = static_cast<uint32_t>(ix + dx) * 73856093U
                           ^ static_cast<uint32_t>(iy + dy) * 19349663U
                           ^ static_cast<uint32_t>(iz + dz) * 83492791U;
        return hash_signed_float_l00_fb(key, seed);
    };

    const float c000 = corner(0, 0, 0), c100 = corner(1, 0, 0);
    const float c010 = corner(0, 1, 0), c110 = corner(1, 1, 0);
    const float c001 = corner(0, 0, 1), c101 = corner(1, 0, 1);
    const float c011 = corner(0, 1, 1), c111 = corner(1, 1, 1);

    const float x00 = c000 + ux * (c100 - c000);
    const float x10 = c010 + ux * (c110 - c010);
    const float x01 = c001 + ux * (c101 - c001);
    const float x11 = c011 + ux * (c111 - c011);
    const float y0  = x00 + uy * (x10 - x00);
    const float y1  = x01 + uy * (x11 - x01);
    return y0 + uz * (y1 - y0);
}

inline float fbm_noise_3d_l00_fb(float nx, float ny, float nz, float freq, int32_t octaves, uint32_t seed) noexcept {
    float sum = 0.0f;
    float amp = 0.5f;
    float cur_f = freq;
    float norm = 0.0f;
    for (int32_t o = 0; o < octaves; ++o) {
        sum += amp * value_noise_3d_l00_fb(nx * cur_f, ny * cur_f, nz * cur_f, seed + static_cast<uint32_t>(o * 1013U));
        norm += amp;
        cur_f *= 2.03f;
        amp *= 0.5f;
    }
    return (norm > 0.0f) ? (sum / norm) : 0.0f;
}

inline float angular_dist_unit_sphere_l00_fb(float ax, float ay, float az, float bx, float by, float bz) noexcept {
    const float dot_val = std::clamp(ax * bx + ay * by + az * bz, -1.0f, 1.0f);
    return std::acos(dot_val);
}

// -----------------------------------------------------------------------------
// 平頂・行千鳥 6近傍取得 (dir: 0=N, 1=NE, 2=SE, 3=S, 4=SW, 5=NW)
// - row=0 が北極側 (+lat)、row=H-1 が南極側 (-lat)
// - 奇数行は X 方向へ +0.5 列オフセットする平頂行千鳥トポロジーに厳密一致
// - 東西境界: 周期円環ラップ / 南北極境界: 2行跨ぎ鏡映 + 経度180度 (W/2) 対向折り返し
// -----------------------------------------------------------------------------
inline constexpr int32_t SPHERE_NEIGHBOR_COUNT_L00_FB = 6;

inline int32_t get_sphere_neighbor_index_l00_fb(int32_t col, int32_t row, int32_t dir, int32_t width, int32_t height) noexcept {
    static constexpr int32_t EVEN_DX[6]  = {  0,  0,  0,  0, -1, -1 };
    static constexpr int32_t EVEN_DY[6]  = { -2, -1, +1, +2, +1, -1 };
    static constexpr int32_t ODD_DX[6]   = {  0, +1, +1,  0,  0,  0 };
    static constexpr int32_t ODD_DY[6]   = { -2, -1, +1, +2, +1, -1 };
    static constexpr int32_t POLAR_DX[6] = {  0, +1, +1,  0, -1, -1 };

    if (width <= 0 || height <= 0 || dir < 0 || dir >= SPHERE_NEIGHBOR_COUNT_L00_FB) {
        return -1;
    }

    const bool is_odd = ((row & 1) != 0);
    const int32_t dx  = is_odd ? ODD_DX[dir] : EVEN_DX[dir];
    const int32_t dy  = is_odd ? ODD_DY[dir] : EVEN_DY[dir];

    int32_t nrow = row + dy;
    int32_t ncol = 0;
    if (nrow < 0) {
        nrow = -1 - nrow;
        if (nrow >= height) {
            nrow = height - 1;
        }
        ncol = col + POLAR_DX[dir] + (width / 2);
    } else if (nrow >= height) {
        nrow = 2 * height - 1 - nrow;
        if (nrow < 0) {
            nrow = 0;
        }
        ncol = col + POLAR_DX[dir] + (width / 2);
    } else {
        ncol = col + dx;
    }

    ncol = ((ncol % width) + width) % width;
    return nrow * width + ncol;
}

// -----------------------------------------------------------------------------
// 物理格子スケール整合型 球面近傍最急勾配 (‰) 再計算
// -----------------------------------------------------------------------------
inline void compute_planetary_slope_permille_l00_fb(
    CelestialPhysicalFieldViewST& field
) noexcept {
    const int32_t w = static_cast<int32_t>(field.width);
    const int32_t h = static_cast<int32_t>(field.height);
    const float run_m = std::max(1000.0f, field.slope_reference_run_m);

    for (int32_t r = 0; r < h; ++r) {
        for (int32_t c = 0; c < w; ++c) {
            const int32_t idx = r * w + c;
            const int32_t z0 = field.elevation_m[idx];
            int32_t max_dz = 0;
            for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                const int32_t nidx = get_sphere_neighbor_index_l00_fb(c, r, d, w, h);
                if (nidx >= 0) {
                    const int32_t dz = std::abs(z0 - static_cast<int32_t>(field.elevation_m[nidx]));
                    if (dz > max_dz) {
                        max_dz = dz;
                    }
                }
            }
            const int32_t pm = static_cast<int32_t>((static_cast<float>(max_dz) * 1000.0f) / run_m);
            field.slope_permille[static_cast<size_t>(idx)] = static_cast<uint16_t>(std::clamp(pm, 0, 65535));
        }
    }
}

// -----------------------------------------------------------------------------
// ゼロヒープ Planchon-Darboux ピット埋め + Kahn トポロジカル走査 惑星水文DAG解決カーネル
// ※ 出力グリッド変換 (例: B_system による 6方向マスク化等) は一切行わず、
//    純粋物理量 flow_accum, downslope_index, downslope_dir, hydrology_flow_threshold のみ確定する
// -----------------------------------------------------------------------------
inline void solve_planetary_hydrology_dag_l00_fb(
    CelestialPhysicalFieldViewST& field,
    int16_t base_level_m,
    uint16_t base_river_threshold,
    bool use_moisture_weight
) noexcept {
    const int32_t w = static_cast<int32_t>(field.width);
    const int32_t h = static_cast<int32_t>(field.height);
    const size_t total = static_cast<size_t>(field.total_cells);
    if (w <= 0 || h <= 0 || total == 0U) {
        return;
    }

    int16_t*  W         = field.scratch_elev_i16;
    uint32_t* in_deg    = field.scratch_aux_u32;
    uint32_t* fifo      = field.scratch_order_u32;
    const int16_t* elev = field.elevation_m;

    // 1. Planchon-Darboux 初期化: 基準面以下を流出終端 (Drain Sink) に固定
    size_t sink_count = 0U;
    int16_t global_min_elev = 32700;
    for (size_t i = 0; i < total; ++i) {
        if (elev[i] < global_min_elev) {
            global_min_elev = elev[i];
        }
        field.downslope_index[i] = -1;
        field.downslope_dir[i]   = 255U;
        in_deg[i]                = 0U;

        if (elev[i] <= base_level_m) {
            W[i] = elev[i];
            ++sink_count;
        } else {
            W[i] = 32700;
        }

        if (use_moisture_weight) {
            const float m_norm = static_cast<float>(field.moisture_u8[i]) / 255.0f;
            field.flow_accum[i] = (field.moisture_u8[i] < 45U) ? 0.08f : (0.25f + m_norm * 1.25f);
        } else {
            field.flow_accum[i] = 1.0f;
        }
    }

    // 完全乾燥惑星等で終端が1つも無い場合、最低標高セル群を流出終端として保護
    if (sink_count == 0U) {
        for (size_t i = 0; i < total; ++i) {
            if (elev[i] <= global_min_elev + 10) {
                W[i] = elev[i];
                ++sink_count;
            }
        }
    }

    // 2. Planchon-Darboux 前後交互反復スイープによるピット埋め (厳密狭義単調減少保証)
    for (int32_t sweep = 0; sweep < 512; ++sweep) {
        bool changed = false;
        const bool forward = ((sweep & 1) == 0);
        for (int32_t ri = 0; ri < h; ++ri) {
            const int32_t r = forward ? ri : (h - 1 - ri);
            for (int32_t ci = 0; ci < w; ++ci) {
                const int32_t c = forward ? ci : (w - 1 - ci);
                const size_t u = static_cast<size_t>(r) * static_cast<size_t>(w) + static_cast<size_t>(c);
                const int16_t z_orig = elev[u];
                if (z_orig <= base_level_m || W[u] <= z_orig) {
                    continue;
                }

                int32_t min_n = 32700;
                for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                    const int32_t nidx = get_sphere_neighbor_index_l00_fb(c, r, d, w, h);
                    if (nidx >= 0) {
                        const int32_t wn = static_cast<int32_t>(W[nidx]);
                        if (wn < min_n) {
                            min_n = wn;
                        }
                    }
                }
                const int32_t cand = std::max<int32_t>(z_orig, min_n + 1);
                if (cand < static_cast<int32_t>(W[u])) {
                    W[u] = static_cast<int16_t>(std::min<int32_t>(cand, 32699));
                    changed = true;
                }
            }
        }
        if (!changed) {
            break;
        }
    }

    // 3. 埋め戻し水面 W[u] 上の最急降下先決定 (厳密閉路なしDAG)
    for (int32_t r = 0; r < h; ++r) {
        for (int32_t c = 0; c < w; ++c) {
            const size_t u = static_cast<size_t>(r) * static_cast<size_t>(w) + static_cast<size_t>(c);
            if (elev[u] <= base_level_m) {
                continue;
            }
            const int16_t wu = W[u];
            int16_t best_w = wu;
            int16_t best_raw_z = 32700;
            int32_t best_n = -1;
            uint8_t best_d = 255U;

            for (uint8_t d = 0; d < static_cast<uint8_t>(SPHERE_NEIGHBOR_COUNT_L00_FB); ++d) {
                const int32_t nidx = get_sphere_neighbor_index_l00_fb(c, r, static_cast<int32_t>(d), w, h);
                if (nidx >= 0) {
                    const int16_t wn = W[nidx];
                    if (wn < wu) {
                        const int16_t rn = elev[nidx];
                        if (wn < best_w || (wn == best_w && rn < best_raw_z)) {
                            best_w = wn;
                            best_raw_z = rn;
                            best_n = nidx;
                            best_d = d;
                        }
                    }
                }
            }
            field.downslope_index[u] = best_n;
            field.downslope_dir[u]   = best_d;
            if (best_n >= 0) {
                in_deg[static_cast<size_t>(best_n)] += 1U;
            }
        }
    }

    // 4. Kahn 法トポロジカル走査によるO(N)累積流量計算 (ゼロヒープ)
    size_t head = 0U;
    size_t tail = 0U;
    for (size_t i = 0; i < total; ++i) {
        if (in_deg[i] == 0U) {
            fifo[tail++] = static_cast<uint32_t>(i);
        }
    }
    while (head < tail) {
        const size_t u = static_cast<size_t>(fifo[head++]);
        const int32_t v = field.downslope_index[u];
        if (v >= 0) {
            const size_t vs = static_cast<size_t>(v);
            field.flow_accum[vs] += field.flow_accum[u];
            if (in_deg[vs] > 0U) {
                in_deg[vs] -= 1U;
                if (in_deg[vs] == 0U) {
                    fifo[tail++] = static_cast<uint32_t>(vs);
                }
            }
        }
    }

    // 5. 解像度正規化された本流抽出閾値を設定 (B_system で参照)
    const float grid_ratio = std::sqrt(static_cast<float>(total) / (360.0f * 360.0f));
    field.hydrology_flow_threshold =
        std::max(4.5f, static_cast<float>(base_river_threshold) * std::clamp(grid_ratio, 0.14f, 2.0f));
    field.hydrology_base_level_m = base_level_m;
}

// -----------------------------------------------------------------------------
// [L00-P01] ゼロヒープ共通補助: 極氷バイオーム判定 / 256ビン分位点 / 球面論理 スパイク抑制
// -----------------------------------------------------------------------------
inline bool is_polar_ice_biome_l00_fb(uint8_t celestial_type, uint8_t raw_biome_id) noexcept {
    const uint8_t b = raw_biome_id & static_cast<uint8_t>(~BIOME_FLARE_RADIATION_MASK);
    if (celestial_type == 1U) {
        return (b == 12U || b == 13U); // Terran 極地氷床 / 極地海氷
    }
    if (celestial_type == 2U) {
        return (b == 20U);             // Hycean 夜側永久凍結氷殻 / 流氷
    }
    return false;
}

inline float quantile_threshold_256_l00_fb(
    const float* scores,
    const uint8_t* eligible,
    size_t count,
    float f_min,
    float f_max,
    float target_fraction
) noexcept {
    if (scores == nullptr || count == 0U) {
        return f_max;
    }
    std::array<uint32_t, 256> hist{};
    uint32_t total_valid = 0U;
    const float inv_span = 255.0f / std::max(1e-5f, f_max - f_min);
    for (size_t i = 0; i < count; ++i) {
        if (eligible != nullptr && eligible[i] == 0U) {
            continue;
        }
        const float n = std::clamp((scores[i] - f_min) * inv_span, 0.0f, 255.0f);
        const size_t b = static_cast<size_t>(n);
        ++hist[b];
        ++total_valid;
    }
    if (total_valid == 0U) {
        return f_max;
    }
    const uint32_t target_cnt = static_cast<uint32_t>(std::max(
        1.0f,
        std::round(static_cast<float>(total_valid) * std::clamp(target_fraction, 0.0f, 1.0f))
    ));
    uint32_t acc = 0U;
    for (int b = 255; b >= 0; --b) {
        acc += hist[static_cast<size_t>(b)];
        if (acc >= target_cnt) {
            return f_min + (static_cast<float>(b) / 255.0f) * (f_max - f_min);
        }
    }
    return f_min;
}

inline void clamp_sphere_spikes_and_cliffs_l00_fb(
    CelestialPhysicalFieldViewST& ws,
    int32_t max_step_m = 480,
    int32_t passes = 6,
    int16_t min_elev_m = -4200,
    int16_t max_elev_m = 6400,
    int32_t smooth_coast_thresh_m = 380
) noexcept {
    const int32_t w = static_cast<int32_t>(ws.width);
    const int32_t h = static_cast<int32_t>(ws.height);
    const size_t total = static_cast<size_t>(ws.total_cells);
    if (w <= 0 || h <= 0 || total == 0U ||
        ws.scratch_order_u32 == nullptr || ws.scratch_aux_u32 == nullptr) {
        return;
    }

    int32_t* cur = reinterpret_cast<int32_t*>(ws.scratch_order_u32);
    int32_t* nxt = reinterpret_cast<int32_t*>(ws.scratch_aux_u32);
    for (size_t i = 0; i < total; ++i) {
        cur[i] = static_cast<int32_t>(ws.elevation_m[i]);
    }

    for (int32_t pass = 0; pass < passes; ++pass) {
        for (int32_t r = 0; r < h; ++r) {
            for (int32_t c = 0; c < w; ++c) {
                const size_t i = static_cast<size_t>(r) * static_cast<size_t>(w) + static_cast<size_t>(c);
                int64_t sum = 0;
                int32_t max_n = -32768;
                int32_t min_n = 32767;
                uint32_t ncnt = 0U;
                for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                    const int32_t nidx = get_sphere_neighbor_index_l00_fb(c, r, d, w, h);
                    if (nidx >= 0) {
                        const int32_t v = cur[static_cast<size_t>(nidx)];
                        sum += v;
                        if (v > max_n) max_n = v;
                        if (v < min_n) min_n = v;
                        ++ncnt;
                    }
                }
                if (ncnt == 0U) {
                    nxt[i] = cur[i];
                    continue;
                }
                const int32_t mean_n = static_cast<int32_t>(sum / static_cast<int64_t>(ncnt));
                int32_t v = cur[i];
                if (v > max_n + max_step_m) v = max_n + max_step_m;
                if (v < min_n - max_step_m) v = min_n - max_step_m;
                if (v > mean_n + max_step_m * 2) v = (v + mean_n + max_step_m) / 2;
                if (v < mean_n - max_step_m * 2) v = (v + mean_n - max_step_m) / 2;
                if (smooth_coast_thresh_m > 0 && std::abs(v) < smooth_coast_thresh_m) {
                    v = static_cast<int32_t>(std::round(0.68f * static_cast<float>(v) + 0.32f * static_cast<float>(mean_n)));
                }
                nxt[i] = v;
            }
        }
        std::swap(cur, nxt);
    }

    for (size_t i = 0; i < total; ++i) {
        ws.elevation_m[i] = static_cast<int16_t>(
            std::clamp<int32_t>(cur[i], static_cast<int32_t>(min_elev_m), static_cast<int32_t>(max_elev_m))
        );
    }
    compute_planetary_slope_permille_l00_fb(ws);
}

// -----------------------------------------------------------------------------
// [L00-P01] 蛇行ゆらぎ付き・極氷遮断オプション対応 球面論理Planchon-Darboux 水文DAG (ゼロヒープ)
// -----------------------------------------------------------------------------
inline void solve_planetary_hydrology_dag_meander_l00_fb(
    CelestialPhysicalFieldViewST& field,
    int16_t base_level_m,
    float base_river_threshold,
    bool use_moisture_weight,
    bool block_polar_ice = false,
    uint8_t celestial_type = 1U
) noexcept {
    const int32_t w = static_cast<int32_t>(field.width);
    const int32_t h = static_cast<int32_t>(field.height);
    const size_t total = static_cast<size_t>(field.total_cells);
    if (w <= 0 || h <= 0 || total == 0U) {
        return;
    }

    int16_t*  W         = field.scratch_elev_i16;
    uint32_t* in_deg    = field.scratch_aux_u32;
    uint32_t* fifo      = field.scratch_order_u32;
    const int16_t* elev = field.elevation_m;

    size_t sink_count = 0U;
    int16_t global_min_elev = 32700;
    for (size_t i = 0; i < total; ++i) {
        if (elev[i] < global_min_elev) {
            global_min_elev = elev[i];
        }
        field.downslope_index[i] = -1;
        field.downslope_dir[i]   = 255U;
        in_deg[i]                = 0U;

        const bool is_polar = block_polar_ice && is_polar_ice_biome_l00_fb(celestial_type, field.biome_id[i]);
        if (elev[i] <= base_level_m || is_polar) {
            W[i] = elev[i];
            ++sink_count;
        } else {
            W[i] = 32700;
        }

        if (is_polar) {
            field.flow_accum[i] = 0.0f;
        } else if (use_moisture_weight) {
            const float m_norm = static_cast<float>(field.moisture_u8[i]) / 255.0f;
            field.flow_accum[i] = (field.moisture_u8[i] < 45U) ? 0.08f : (0.25f + m_norm * 1.25f);
        } else {
            field.flow_accum[i] = 1.0f;
        }
    }

    if (sink_count == 0U) {
        for (size_t i = 0; i < total; ++i) {
            if (elev[i] <= global_min_elev + 10) {
                W[i] = elev[i];
                ++sink_count;
            }
        }
    }

    for (int32_t sweep = 0; sweep < 512; ++sweep) {
        bool changed = false;
        const bool forward = ((sweep & 1) == 0);
        for (int32_t ri = 0; ri < h; ++ri) {
            const int32_t r = forward ? ri : (h - 1 - ri);
            for (int32_t ci = 0; ci < w; ++ci) {
                const int32_t c = forward ? ci : (w - 1 - ci);
                const size_t u = static_cast<size_t>(r) * static_cast<size_t>(w) + static_cast<size_t>(c);
                const int16_t z_orig = elev[u];
                if (z_orig <= base_level_m || W[u] <= z_orig) {
                    continue;
                }
                if (block_polar_ice && is_polar_ice_biome_l00_fb(celestial_type, field.biome_id[u])) {
                    continue;
                }

                int32_t min_n = 32700;
                for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                    const int32_t nidx = get_sphere_neighbor_index_l00_fb(c, r, d, w, h);
                    if (nidx >= 0) {
                        const int32_t wn = static_cast<int32_t>(W[nidx]);
                        if (wn < min_n) {
                            min_n = wn;
                        }
                    }
                }
                const int32_t cand = std::max<int32_t>(z_orig, min_n + 1);
                if (cand < static_cast<int32_t>(W[u])) {
                    W[u] = static_cast<int16_t>(std::min<int32_t>(cand, 32699));
                    changed = true;
                }
            }
        }
        if (!changed) {
            break;
        }
    }

    const uint32_t mseed = static_cast<uint32_t>(field.seed ^ 0x517E4311ULL);
    for (int32_t r = 0; r < h; ++r) {
        for (int32_t c = 0; c < w; ++c) {
            const size_t u = static_cast<size_t>(r) * static_cast<size_t>(w) + static_cast<size_t>(c);
            if (elev[u] <= base_level_m) {
                continue;
            }
            if (block_polar_ice && is_polar_ice_biome_l00_fb(celestial_type, field.biome_id[u])) {
                continue;
            }
            const int16_t wu = W[u];
            float best_score = 1e9f;
            int16_t best_raw_z = 32700;
            int32_t best_n = -1;
            uint8_t best_d = 255U;

            for (uint8_t d = 0; d < static_cast<uint8_t>(SPHERE_NEIGHBOR_COUNT_L00_FB); ++d) {
                const int32_t nidx = get_sphere_neighbor_index_l00_fb(c, r, static_cast<int32_t>(d), w, h);
                if (nidx >= 0) {
                    const int16_t wn = W[nidx];
                    if (wn < wu) {
                        const float mnoise = fbm_noise_3d_l00_fb(
                            field.nx[nidx], field.ny[nidx], field.nz[nidx],
                            14.0f, 2, mseed
                        );
                        const float score = static_cast<float>(wn) + mnoise * 12.0f;
                        const int16_t rn = elev[nidx];
                        if (score < best_score - 1e-3f || (std::abs(score - best_score) <= 1e-3f && rn < best_raw_z)) {
                            best_score = score;
                            best_raw_z = rn;
                            best_n = nidx;
                            best_d = d;
                        }
                    }
                }
            }
            field.downslope_index[u] = best_n;
            field.downslope_dir[u]   = best_d;
            if (best_n >= 0) {
                in_deg[static_cast<size_t>(best_n)] += 1U;
            }
        }
    }

    size_t head = 0U;
    size_t tail = 0U;
    for (size_t i = 0; i < total; ++i) {
        if (in_deg[i] == 0U) {
            fifo[tail++] = static_cast<uint32_t>(i);
        }
    }
    while (head < tail) {
        const size_t u = static_cast<size_t>(fifo[head++]);
        const int32_t v = field.downslope_index[u];
        if (v >= 0) {
            const size_t vs = static_cast<size_t>(v);
            if (!block_polar_ice || !is_polar_ice_biome_l00_fb(celestial_type, field.biome_id[vs])) {
                field.flow_accum[vs] += field.flow_accum[u];
            }
            if (in_deg[vs] > 0U) {
                in_deg[vs] -= 1U;
                if (in_deg[vs] == 0U) {
                    fifo[tail++] = static_cast<uint32_t>(vs);
                }
            }
        }
    }

    if (block_polar_ice) {
        for (size_t i = 0; i < total; ++i) {
            if (is_polar_ice_biome_l00_fb(celestial_type, field.biome_id[i])) {
                field.flow_accum[i]      = 0.0f;
                field.downslope_index[i] = -1;
                field.downslope_dir[i]   = 255U;
            }
        }
    }

    const float grid_ratio = std::sqrt(static_cast<float>(total) / (360.0f * 360.0f));
    field.hydrology_flow_threshold =
        std::max(4.5f, static_cast<float>(base_river_threshold) * std::clamp(grid_ratio, 0.14f, 2.0f));
    field.hydrology_base_level_m = base_level_m;
}

inline void carve_river_channels_l00_fb(
    CelestialPhysicalFieldViewST& field,
    int16_t base_level_m,
    uint8_t celestial_type = 1U,
    float max_carve_m = 45.0f
) noexcept {
    const size_t total = static_cast<size_t>(field.total_cells);
    const float thresh = std::max(1.0f, field.hydrology_flow_threshold);
    for (size_t i = 0; i < total; ++i) {
        if (field.elevation_m[i] <= base_level_m) {
            continue;
        }
        if (is_polar_ice_biome_l00_fb(celestial_type, field.biome_id[i])) {
            continue;
        }
        if (field.flow_accum[i] >= thresh) {
            const float ratio = std::log2(1.0f + field.flow_accum[i] / thresh);
            const int32_t carve = static_cast<int32_t>(std::round(std::min(max_carve_m, 10.0f + ratio * 12.0f)));
            const int32_t carved_z = std::max<int32_t>(
                static_cast<int32_t>(base_level_m) + 1,
                static_cast<int32_t>(field.elevation_m[i]) - carve
            );
            field.elevation_m[i] = static_cast<int16_t>(carved_z);
        }
    }
    compute_planetary_slope_permille_l00_fb(field);
}

// -----------------------------------------------------------------------------
// 物理場ビュー初期化 (球面論理座標・初期ゼロクリア・解像度基準勾配長算出)
// -----------------------------------------------------------------------------
inline void init_celestial_physical_fields_l00_fb(
    const CelestialSimConfigST& cfg,
    CelestialPhysicalFieldViewST& field
) noexcept {
    const uint16_t width  = cfg.map_width;
    const uint16_t height = cfg.map_height;
    field.width        = width;
    field.height       = height;
    field.total_cells  = static_cast<uint32_t>(width) * static_cast<uint32_t>(height);
    field.seed         = static_cast<uint64_t>(cfg.seed32);
    field.planet_scale = std::clamp(cfg.planet_scale, 0.15f, 18.0f);
    field.hydrology_flow_threshold = 24.0f;
    field.hydrology_base_level_m   = static_cast<int16_t>(std::lround(cfg.initial_sea_level_m));

    // 実格子・惑星半径整合型の基準水平距離 (m): W=360, scale=1 で 7500m, W=64 で 11500m
    const float res_factor = std::sqrt(360.0f / std::max(32.0f, static_cast<float>(width)));
    field.slope_reference_run_m = std::clamp(
        7500.0f * std::clamp(field.planet_scale, 0.5f, 2.0f) * res_factor,
        6500.0f,
        11500.0f
    );

    const size_t total = static_cast<size_t>(field.total_cells);
    for (size_t i = 0; i < total; ++i) {
        field.nx[i]               = 0.0f;
        field.ny[i]               = 0.0f;
        field.nz[i]               = 0.0f;
        field.lat_mrad[i]         = 0;
        field.lon_mrad[i]         = 0;
        field.substellar_mrad[i]  = 0U;
        field.temp_k[i]           = 288.0f;
        field.humidity[i]         = 0.5f;
        field.flow_accum[i]       = 0.0f;
        field.bedrock_m[i]        = 0.0f;
        field.sediment_m[i]       = 0.0f;
        field.thermal_flux[i]     = 0.0f;
        field.radiation_dose[i]   = 0.0f;
        field.elevation_m[i]      = 0;
        field.slope_permille[i]   = 0U;
        field.tidal_stress_kpa[i] = 0U;
        field.aux_metric_m[i]     = 0;
        field.coastal_dist_m[i]   = 1000000;
        field.biome_id[i]         = 1U;
        field.temperature_u8[i]   = 128U;
        field.moisture_u8[i]      = 128U;
        field.volcanic_u8[i]      = 0U;
        field.sublimation_u8[i]   = 0U;
        field.radiation_u8[i]     = 0U;
        field.downslope_index[i]  = -1;
        field.downslope_dir[i]    = 255U;
        field.scratch_order_u32[i]= 0U;
        field.scratch_aux_u32[i]  = 0U;
        field.scratch_elev_i16[i] = 0;
        field.scratch_f32_0[i]    = 0.0f;
        field.scratch_f32_1[i]    = 0.0f;
        field.scratch_f32_2[i]    = 0.0f;
        field.scratch_f32_3[i]    = 0.0f;
        field.scratch_u8_0[i]     = 0U;
        field.scratch_u8_1[i]     = 0U;
        field.scratch_u8_2[i]     = 0U;
        field.scratch_u8_3[i]     = 0U;
    }

    static constexpr float PI_VAL = 3.14159265358979323846f;
    const float inv_w = 1.0f / static_cast<float>(std::max<uint16_t>(1U, width));
    const float inv_h = 1.0f / static_cast<float>(std::max<uint16_t>(1U, height));

    for (uint16_t r = 0; r < height; ++r) {
        for (uint16_t c = 0; c < width; ++c) {
            const size_t idx = static_cast<size_t>(r) * width + c;
            // 平頂・行千鳥の物理座標に整合した球面逆射影 (奇数行は経度 +0.5列オフセット)
            const float row_stagger = ((r & 1U) != 0U) ? 0.5f : 0.0f;
            const float u = (static_cast<float>(c) + row_stagger + 0.5f) * inv_w;
            const float v = std::clamp((static_cast<float>(r) + 0.5f) * inv_h, 0.001f, 0.999f);

            // row=0 が北極 (+pi/2), row=H-1 が南極 (-pi/2)
            const float lat = (0.5f - v) * PI_VAL;
            const float lon = (u * 2.0f - 1.0f) * PI_VAL;
            const float cos_lat = std::cos(lat);
            const float sin_lat = std::sin(lat);

            const float x = cos_lat * std::cos(lon);
            const float y = sin_lat;
            const float z = cos_lat * std::sin(lon);

            field.nx[idx]       = x;
            field.ny[idx]       = y;
            field.nz[idx]       = z;
            field.lat_mrad[idx] = static_cast<int16_t>(std::round(lat * 1000.0f));
            field.lon_mrad[idx] = static_cast<int16_t>(std::round(lon * 1000.0f));

            const float sub_rad = std::acos(std::clamp(x, -1.0f, 1.0f));
            field.substellar_mrad[idx] = static_cast<uint16_t>(
                std::clamp<int32_t>(static_cast<int32_t>(std::round(sub_rad * 1000.0f)), 0, 3142)
            );
        }
    }
}

// -----------------------------------------------------------------------------
// [L00-P01] 物理境界フィルタ ＆ 90%「何もしない」早期リターン判定
// -----------------------------------------------------------------------------
inline void evaluate_celestial_history_filter_s01_l00_p01_fb(
    const CelestialSimConfigST& cfg,
    CelestialHistoryPlanST& out_plan
) noexcept {
    out_plan.is_pristine_boring  = 1U;
    out_plan.active_epoch_count  = 0U;
    out_plan.reserved_pad        = 0U;
    out_plan.total_energy_budget = 1.0f;
    out_plan.effective_seed32    = cfg.seed32 ^ 0xA5A5F0F0U;
    for (int i = 0; i < 3; ++i) {
        out_plan.epochs[i] = HistoryEpochPlanST{0U, 0, 0, 0U, 0U};
    }

    const uint32_t roll_u32 = hash_u32_l00_fb(cfg.seed32, static_cast<uint32_t>(cfg.celestial_type) * 2654435761U);
    const uint32_t roll_pct = roll_u32 % 100U;

    // Pluto(5) 等の標準逆行傾斜(122.5°)で常時発動せず、真の赤道横倒し(実効65°以上)または高離心率(>=0.25)のみ極端軌道扱い
    const float eff_tilt = std::min(cfg.axial_tilt_deg, std::abs(180.0f - cfg.axial_tilt_deg));
    const bool extreme_orbit =
        (cfg.orbit_eccentricity >= 0.25f) ||
        (eff_tilt >= 65.0f);
    if (!extreme_orbit && roll_pct < 90U) {
        return;
    }

    out_plan.is_pristine_boring  = 0U;
    out_plan.total_energy_budget = 1.0f + std::clamp(cfg.tidal_heating_w_m2 * 0.1f, 0.0f, 1.0f);
    const uint8_t cls = cfg.celestial_type;

    if (cls >= 13U && cls <= 15U) {
        out_plan.active_epoch_count = 1U;
        out_plan.epochs[0].intensity_permille = 350U;
        out_plan.epochs[0].param_offset_a     = -300;
        out_plan.epochs[0].param_offset_b     = +250;
        out_plan.epochs[0].epoch_event_type   = 6U;
        out_plan.epochs[0].target_act_phase   = 2U;
        return;
    }

    uint8_t count = 0U;
    if ((roll_u32 & 0x03U) != 0U && count < 3U) {
        out_plan.epochs[count++] = HistoryEpochPlanST{400U, -650, +320, 1U, 1U};
    }
    if (cls == 1U || cls == 2U || cls == 6U) {
        out_plan.epochs[count++] = HistoryEpochPlanST{500U, -18, 0, 2U, 2U};
    } else if (cls == 3U || cls == 4U || cls == 5U) {
        out_plan.epochs[count++] = HistoryEpochPlanST{600U, +15, -350, 6U, 2U};
    } else {
        out_plan.epochs[count++] = HistoryEpochPlanST{450U, 0, -250, 3U, 1U};
    }
    if (cls == 7U || cls == 11U || cls == 16U) {
        if (count < 3U) {
            out_plan.epochs[count++] = HistoryEpochPlanST{550U, -400, 0, 4U, 3U};
        }
    } else if (extreme_orbit && count < 3U) {
        out_plan.epochs[count++] = HistoryEpochPlanST{300U, 260, 0, 5U, 2U};
    }
    out_plan.active_epoch_count = count;
}

#endif // FB_S01_L00_P01_CELESTIAL_HISTORY_FILTER_HPP
