// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef B_SYSTEM_FB_04_FB_TERRAN_ALBEDO_COMPOSITOR_HPP
#define B_SYSTEM_FB_04_FB_TERRAN_ALBEDO_COMPOSITOR_HPP

// ============================================================================
// B_system 商用戦略マップ 4K 純粋 Albedo テクスチャ合成 FB:
//   04_FB_terran_albedo_compositor
// 責務:
//   - 単一 WebP 完結 (RGB = 太陽方位非依存の純粋 Albedo + 微弱無方向谷底 AO, Alpha = Roughness)
//   - 特定方向光源の擬似陰影 (ヒルシェード) を一切焼き込まず、ゲームエンジン側で
//     太陽光を動的シミュレーションした際に正しい立体陰影が出る設計
//   - 有機パッチ樹林・草原グラデーション・砂漠砂丘・風化露岩・高山雪線・極地クレバス
//     および小島輪郭の有機的ドメインワープと海底マット粗さによる水際ノイズ抑止
//   - 流量連動可変幅ベジェ河川 (雪上フェード・乾燥域河岸緑化・滑らかな河岸リム)
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "01_FB_celestial_texture_compositor.hpp"

// ----------------------------------------------------------------------------
// 1. 動的太陽光PBR向け Terran 純粋 Albedo パレット (Class 01 スロット)
// ----------------------------------------------------------------------------

inline CelTexBiomePaletteST make_terran_albedo_palette_04_fb() noexcept {
    CelTexBiomePaletteST pal = make_default_celestial_texture_palette_01_fb();
    // 0: Fallback Deep Navy Void
    assign_palette_slot_01_fb(pal, 0,   10, 20, 40,   16, 32, 60,   28, 52, 88,   84, 54);

    // --- Class 01: Terran (ID 01..13) --- HoI4 カルトグラフィック純粋Albedo ---
    assign_palette_slot_01_fb(pal, 1,   10, 22, 42,   16, 34, 60,   26, 52, 84,   68, 48); // Abyssal Ocean
    assign_palette_slot_01_fb(pal, 2,   22, 56, 86,   34, 76, 108,  54, 104, 134, 60, 44); // Continental Shelf
    assign_palette_slot_01_fb(pal, 3,   38, 84, 112,  56, 108, 136, 82, 138, 160, 54, 40); // Coastal Waters
    assign_palette_slot_01_fb(pal, 4,  148, 138, 112,168, 158, 130,186, 176, 148,178,150); // Sandy Beach Coast
    assign_palette_slot_01_fb(pal, 5,   72, 68, 66,   98, 94, 90,  126, 120, 116,216,184); // Cliff Coast
    assign_palette_slot_01_fb(pal, 6,   46, 72, 48,   62, 90, 58,   82, 110, 76, 154,116); // Delta Wetland
    assign_palette_slot_01_fb(pal, 7,   26, 54, 28,   38, 70, 38,   56, 90, 52,  238,218); // Tropical Rainforest
    assign_palette_slot_01_fb(pal, 8,   42, 66, 36,   58, 84, 48,   78, 104, 64, 234,212); // Temperate Forest
    assign_palette_slot_01_fb(pal, 9,  110, 112, 72, 136, 134, 90, 160, 156, 112,208,184); // Savanna / Steppe
    assign_palette_slot_01_fb(pal, 10, 150, 126, 92, 174, 148, 110,196, 170, 132,214,188); // Erg Dune Desert
    assign_palette_slot_01_fb(pal, 11,  78, 74, 70,  110, 104, 98, 152, 146, 140,216,184); // Orogenic Alpine (Rock)
    assign_palette_slot_01_fb(pal, 12, 204, 214, 224,224, 232, 240,240, 244, 248,156,126); // Polar Ice Sheet
    assign_palette_slot_01_fb(pal, 13, 116, 140, 162,154, 176, 196,188, 206, 220,116, 78); // Polar Sea Ice
    return pal;
}

// ----------------------------------------------------------------------------
// 2. 無方向スカラー Ridged 2D ノイズ (露岩・氷河クレバス用)
// ----------------------------------------------------------------------------

inline float ridged_fbm2d_scalar_04_fb(
    float x,
    float y,
    uint32_t seed32
) noexcept {
    static constexpr float OCT_FREQ[3] = { 1.0f, 2.13f, 4.55f };
    static constexpr float OCT_AMP[3]  = { 0.55f, 0.30f, 0.15f };

    float sum_val = 0.0f;
    float weight  = 1.0f;

    for (int o = 0; o < 3; ++o) {
        const float f = OCT_FREQ[o];
        const float a = OCT_AMP[o];
        float dummy_dx = 0.0f;
        float dummy_dy = 0.0f;
        const float n = val_noise2d_grad_01_fb(
            x * f,
            y * f,
            seed32 + static_cast<uint32_t>(o) * 0x9E3779B9U,
            dummy_dx,
            dummy_dy
        );
        const float abs_n = std::sqrt(n * n + 0.004f);
        const float r     = clamp01f_01_fb(1.0f - abs_n);
        const float sig   = r * r;

        sum_val += a * sig * weight;
        weight   = std::clamp(sig * 1.45f, 0.25f, 1.0f);
    }

    return clamp01f_01_fb(sum_val);
}

// ----------------------------------------------------------------------------
// 3. 幾何レイアウト共通化 (odd-q / odd-r) ＆ 流量連動可変幅ベジェ河川評価
// ----------------------------------------------------------------------------

struct HexGridLayout04FbST {
    bool  is_oddr        = false;
    float span_x_step    = 0.0f;
    float span_y_step    = 0.0f;
    float x_origin_off   = 0.0f;
    float y_origin_off   = 0.0f;
    float grad_x_scale   = 1.0f;
    float grad_y_scale   = 1.0f;
    float aspect_xy      = 1.0f;
    float noise_x_scale  = 1.0f;
    float noise_y_scale  = 1.0f;
    float riv_jx_scale   = 1.50f;
    float riv_jy_scale   = 1.50f;
    float riv_width_mul  = 1.0f;
    float aa_riv         = 0.08f;
};

inline HexGridLayout04FbST make_oddq_hex_grid_layout_04_fb(
    uint16_t width,
    uint16_t height,
    uint16_t tex_w,
    uint16_t tex_h
) noexcept {
    (void)tex_w;
    const float ratio_xy_step =
        static_cast<float>(HEX_GRID_STEP_X_M) / static_cast<float>(HEX_GRID_STEP_Y_M);       // 222000 / 62900 = 3.529412f
    const float ratio_x_unit  =
        static_cast<float>(HEX_GRID_STEP_X_M) / static_cast<float>(HEX_UNIT_HEIGHT_M);       // 222000 / 125800 = 1.764706f
    const float ratio_y_unit  =
        static_cast<float>(HEX_GRID_STEP_Y_M) / static_cast<float>(HEX_UNIT_HEIGHT_M);       // 62900 / 125800 = 0.500000f
    const float eff_scale_y =
        std::max(1.0f, static_cast<float>(tex_h) / std::max(1.0f, static_cast<float>(height)));

    HexGridLayout04FbST layout{};
    layout.is_oddr       = true;
    layout.span_x_step   = static_cast<float>(width) + (1.0f / 6.0f);
    layout.span_y_step   = static_cast<float>(height) + 1.0f;
    layout.x_origin_off  = -(1.0f / 3.0f);
    layout.y_origin_off  = -1.0f;
    layout.grad_x_scale  = ratio_x_unit;
    layout.grad_y_scale  = 1.0f;
    layout.aspect_xy     = ratio_xy_step;
    layout.noise_x_scale = ratio_x_unit;
    layout.noise_y_scale = ratio_y_unit;
    layout.riv_jx_scale  = 0.75f;
    layout.riv_jy_scale  = 3.00f;
    layout.riv_width_mul = 2.00f;
    layout.aa_riv        = 2.10f / eff_scale_y;
    return layout;
}

inline HexTriSample01Fb sample_hex_triangle_oddr_04_fb(
    float x_step,
    float y_step,
    uint16_t width,
    uint16_t height
) noexcept {
    HexTriSample01Fb tri{};
    const int32_t iw = static_cast<int32_t>(width);
    const int32_t ih = static_cast<int32_t>(height);

    auto cell_idx_at = [&](int32_t q, int32_t inv_r) noexcept -> size_t {
        const int32_t rr  = std::clamp((ih - 1) - inv_r, 0, ih - 1);
        const int32_t num = q - (rr & 1);
        const int32_t col = (num >= 0) ? (num / 2) : -((1 - num) / 2);
        const int32_t cc  = std::clamp(col, 0, iw - 1);
        return static_cast<size_t>(rr) * static_cast<size_t>(iw) + static_cast<size_t>(cc);
    };

    const float u_h     = 2.0f * x_step;
    const int32_t q0    = static_cast<int32_t>(std::floor(u_h));
    const float fq      = u_h - static_cast<float>(q0);
    const int32_t p0    = q0 & 1;
    const int32_t k_par = ((ih - 1) ^ p0) & 1;

    const float y_half  = (y_step - static_cast<float>(k_par)) * 0.5f;
    const int32_t m0    = static_cast<int32_t>(std::floor(y_half));
    const float f0      = y_half - static_cast<float>(m0);

    const int32_t ka  = 2 * m0 + k_par;
    const int32_t kb  = ka + 2;
    const int32_t q1  = q0 + 1;
    const int32_t km  = ka + 1;
    const int32_t kmd = ka - 1;
    const int32_t kmu = ka + 3;

    if (f0 < 0.5f * fq) {
        tri.idx[0] = cell_idx_at(q0, ka);
        tri.idx[1] = cell_idx_at(q1, kmd);
        tri.idx[2] = cell_idx_at(q1, km);
        tri.w[0]   = 1.0f - fq;
        tri.w[1]   = 0.5f * fq - f0;
        tri.w[2]   = f0 + 0.5f * fq;
    } else if (f0 > 1.0f - 0.5f * fq) {
        tri.idx[0] = cell_idx_at(q0, kb);
        tri.idx[1] = cell_idx_at(q1, km);
        tri.idx[2] = cell_idx_at(q1, kmu);
        tri.w[0]   = 1.0f - fq;
        tri.w[1]   = (1.0f - f0) + 0.5f * fq;
        tri.w[2]   = f0 + 0.5f * fq - 1.0f;
    } else {
        tri.idx[0] = cell_idx_at(q0, ka);
        tri.idx[1] = cell_idx_at(q0, kb);
        tri.idx[2] = cell_idx_at(q1, km);
        tri.w[0]   = (1.0f - f0) - 0.5f * fq;
        tri.w[1]   = f0 - 0.5f * fq;
        tri.w[2]   = fq;
    }
    return tri;
}

inline void build_subpixel_cell_cache_topo_04_fb(
    uint16_t width,
    uint16_t height,
    const int16_t* elevation_m,
    const uint8_t* river_edge_mask_array,
    const CelestialPhysicalFieldViewST& field,
    const CelTexConfigSheetST& cfg,
    const HexGridLayout04FbST& layout,
    std::vector<SubpixelCellCache01Fb>& out_cache
) {
    static constexpr int32_t Q_EVEN_DX[6] = {  0,  0,  0,  0, -1, -1 };
    static constexpr int32_t Q_EVEN_DY[6] = { -2, -1, +1, +2, +1, -1 };
    static constexpr int32_t Q_ODD_DX[6]  = {  0, +1, +1,  0,  0,  0 };
    static constexpr int32_t Q_ODD_DY[6]  = { -2, -1, +1, +2, +1, -1 };

    static constexpr int32_t R_EVEN_DX[6] = {  0,  0,  0,  0, -1, -1 };
    static constexpr int32_t R_EVEN_DY[6] = { -2, -1, +1, +2, +1, -1 };
    static constexpr int32_t R_ODD_DX[6]  = {  0, +1, +1,  0,  0,  0 };
    static constexpr int32_t R_ODD_DY[6]  = { -2, -1, +1, +2, +1, -1 };

    const int32_t iw = static_cast<int32_t>(width);
    const int32_t ih = static_cast<int32_t>(height);
    const size_t total = static_cast<size_t>(iw) * static_cast<size_t>(ih);
    out_cache.assign(total, SubpixelCellCache01Fb{});

    const float flow_thresh = std::max(1.0f, field.hydrology_flow_threshold);
    const float riv_scale   = std::max(0.02f, static_cast<float>(cfg.river_width_permille) * 0.001f) / 0.10f;
    const float grad_x_div  = static_cast<float>(CEL_TEX_GRAD_SCALE_DIV) * layout.grad_x_scale;
    const float grad_y_div  = static_cast<float>(CEL_TEX_GRAD_SCALE_DIV) * layout.grad_y_scale;

    for (int32_t r = 0; r < ih; ++r) {
        const int32_t r_up = (r >= 2) ? (r - 2) : r;
        const int32_t r_dn = (r + 2 < ih) ? (r + 2) : r;
        for (int32_t c = 0; c < iw; ++c) {
            const int32_t c_lt = (c + iw - 1) % iw;
            const int32_t c_rt = (c + 1) % iw;

            const size_t idx_c  = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
            const size_t idx_lt = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c_lt);
            const size_t idx_rt = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c_rt);
            const size_t idx_up = static_cast<size_t>(r_up) * static_cast<size_t>(iw) + static_cast<size_t>(c);
            const size_t idx_dn = static_cast<size_t>(r_dn) * static_cast<size_t>(iw) + static_cast<size_t>(c);

            SubpixelCellCache01Fb& cc = out_cache[idx_c];
            cc.gx     = static_cast<float>(elevation_m[idx_rt] - elevation_m[idx_lt]) / grad_x_div;
            cc.gy_img = static_cast<float>(elevation_m[idx_dn] - elevation_m[idx_up]) / grad_y_div;
            const float avg_n = 0.25f * static_cast<float>(
                elevation_m[idx_lt] + elevation_m[idx_rt] + elevation_m[idx_up] + elevation_m[idx_dn]
            );
            cc.lap = (static_cast<float>(elevation_m[idx_c]) - avg_n) / static_cast<float>(CEL_TEX_GRAD_SCALE_DIV);

            if (river_edge_mask_array != nullptr && river_edge_mask_array[idx_c] != 0U) {
                const uint8_t raw_mask = river_edge_mask_array[idx_c];
                const bool is_odd = layout.is_oddr ? ((r & 1) != 0) : ((c & 1) != 0);
                const int32_t* dx_tbl = layout.is_oddr ? (is_odd ? R_ODD_DX : R_EVEN_DX) : (is_odd ? Q_ODD_DX : Q_EVEN_DX);
                const int32_t* dy_tbl = layout.is_oddr ? (is_odd ? R_ODD_DY : R_EVEN_DY) : (is_odd ? Q_ODD_DY : Q_EVEN_DY);
                uint8_t clean = 0U;
                for (int32_t d = 0; d < 6; ++d) {
                    if ((raw_mask & static_cast<uint8_t>(1U << static_cast<unsigned>(d))) == 0U) {
                        continue;
                    }
                    const int32_t nc = c + dx_tbl[d];
                    const int32_t nr = r + dy_tbl[d];
                    if (nc >= 0 && nc < iw && nr >= 0 && nr < ih) {
                        clean |= static_cast<uint8_t>(1U << static_cast<unsigned>(d));
                        const size_t nidx = static_cast<size_t>(nr) * static_cast<size_t>(iw) + static_cast<size_t>(nc);
                        out_cache[nidx].near_riv = 1U;
                    }
                }
                if (clean != 0U) {
                    cc.clean_riv_mask = clean;
                    cc.near_riv       = 1U;
                    const float q = std::log2(1.0f + std::max(0.0f, field.flow_accum[idx_c]) / flow_thresh);
                    cc.riv_half_w = std::clamp((0.055f + 0.030f * q) * riv_scale, 0.045f, 0.21f);
                    cc.riv_jx = static_cast<float>(
                        deterministic_grain_signed_01_fb(static_cast<uint16_t>(c), static_cast<uint16_t>(r), field.seed ^ 0x51F0A1B2ULL)
                    ) * 0.13f;
                    cc.riv_jy = static_cast<float>(
                        deterministic_grain_signed_01_fb(static_cast<uint16_t>(c), static_cast<uint16_t>(r), field.seed ^ 0x9C3D7E81ULL)
                    ) * 0.13f;
                }
            }
        }
    }
}

inline float compute_flow_variable_half_width_04_fb(
    float flow_accum,
    float flow_thresh,
    float riv_scale
) noexcept {
    const float q0 = std::log1p(std::max(0.0f, flow_accum));
    const float q_min = std::log1p(std::max(1.0f, flow_thresh * 0.35f));
    const float flow_norm = clamp01f_01_fb((q0 - q_min) / 4.2f);
    const float shaped = std::pow(flow_norm, 0.78f);
    return std::clamp(lerpf_01_fb(0.036f, 0.215f, shaped) * riv_scale, 0.035f, 0.26f);
}

inline void eval_terran_river_coverage_04_fb(
    float x_query,
    float y_query,
    uint16_t width,
    uint16_t height,
    const HexTriSample01Fb& tri,
    const int16_t* elevation_m,
    const CelestialPhysicalFieldViewST& field,
    const std::vector<SubpixelCellCache01Fb>& cache,
    const CelTexConfigSheetST& cfg,
    const HexGridLayout04FbST& layout,
    float& out_riv_cov,
    float& out_bank_cov,
    float& out_valley_cov
) noexcept {
    static constexpr int32_t Q_EVEN_DX[6] = {  0,  0,  0,  0, -1, -1 };
    static constexpr int32_t Q_EVEN_DY[6] = { -2, -1, +1, +2, +1, -1 };
    static constexpr int32_t Q_ODD_DX[6]  = {  0, +1, +1,  0,  0,  0 };
    static constexpr int32_t Q_ODD_DY[6]  = { -2, -1, +1, +2, +1, -1 };
    static constexpr float   Q_DIR_DX[6]  = {  0.0f, +0.5f, +0.5f,  0.0f, -0.5f, -0.5f };
    static constexpr float   Q_DIR_DY[6]  = { +2.0f, +1.0f, -1.0f, -2.0f, -1.0f, +1.0f };

    static constexpr int32_t R_EVEN_DX[6] = {  0,  0,  0,  0, -1, -1 };
    static constexpr int32_t R_EVEN_DY[6] = { -2, -1, +1, +2, +1, -1 };
    static constexpr int32_t R_ODD_DX[6]  = {  0, +1, +1,  0,  0,  0 };
    static constexpr int32_t R_ODD_DY[6]  = { -2, -1, +1, +2, +1, -1 };
    static constexpr float   R_DIR_DX[6]  = {  0.0f, +0.5f, +0.5f,  0.0f, -0.5f, -0.5f };
    static constexpr float   R_DIR_DY[6]  = { +2.0f, +1.0f, -1.0f, -2.0f, -1.0f, +1.0f };

    out_riv_cov    = 0.0f;
    out_bank_cov   = 0.0f;
    out_valley_cov = 0.0f;

    if (cache[tri.idx[0]].near_riv == 0U &&
        cache[tri.idx[1]].near_riv == 0U &&
        cache[tri.idx[2]].near_riv == 0U) {
        return;
    }

    const int32_t iw = static_cast<int32_t>(width);
    const int32_t ih = static_cast<int32_t>(height);
    const float flow_thresh = std::max(4.0f, field.hydrology_flow_threshold);
    const float riv_scale   = static_cast<float>(cfg.river_width_permille) * 0.01f;
    const float aspect_xy   = layout.aspect_xy;
    const float aa_riv      = layout.aa_riv;
    const float* dir_dx_tbl = layout.is_oddr ? R_DIR_DX : Q_DIR_DX;
    const float* dir_dy_tbl = layout.is_oddr ? R_DIR_DY : Q_DIR_DY;

    float best_signed_d = 10.0f;
    float best_half_w   = 0.07f;

    for (int k = 0; k < 3; ++k) {
        const size_t u = tri.idx[k];
        bool dup = false;
        for (int p = 0; p < k; ++p) {
            if (tri.idx[p] == u) {
                dup = true;
                break;
            }
        }
        if (dup || cache[u].clean_riv_mask == 0U) {
            continue;
        }

        const int32_t r = static_cast<int32_t>(u / static_cast<size_t>(iw));
        const int32_t c = static_cast<int32_t>(u % static_cast<size_t>(iw));
        const bool is_odd = layout.is_oddr ? ((r & 1) != 0) : ((c & 1) != 0);
        const int32_t* dx_tbl = layout.is_oddr ? (is_odd ? R_ODD_DX : R_EVEN_DX) : (is_odd ? Q_ODD_DX : Q_EVEN_DX);
        const int32_t* dy_tbl = layout.is_oddr ? (is_odd ? R_ODD_DY : R_EVEN_DY) : (is_odd ? Q_ODD_DY : Q_EVEN_DY);

        const float cx0  = static_cast<float>(c) + ((layout.is_oddr && is_odd) ? 0.5f : 0.0f);
        const float cy0  = static_cast<float>(ih - 1 - r) + ((!layout.is_oddr && is_odd) ? 0.5f : 0.0f);
        const float px_c = cx0 + cache[u].riv_jx * layout.riv_jx_scale;
        const float py_c = cy0 + cache[u].riv_jy * layout.riv_jy_scale;
        const float w_c  = compute_flow_variable_half_width_04_fb(field.flow_accum[u], flow_thresh, riv_scale)
                         * layout.riv_width_mul;

        int   n_dirs = 0;
        float mx[6]{}, my[6]{}, wm[6]{};
        for (int d = 0; d < 6; ++d) {
            if ((cache[u].clean_riv_mask & static_cast<uint8_t>(1U << static_cast<unsigned>(d))) == 0U) {
                continue;
            }
            const int32_t nc = c + dx_tbl[d];
            const int32_t nr = r + dy_tbl[d];
            const size_t  nb = static_cast<size_t>(nr) * static_cast<size_t>(iw) + static_cast<size_t>(nc);

            const size_t p_lo = std::min(u, nb);
            const size_t p_hi = std::max(u, nb);
            const float j_u = (hash_i2_unit_01_fb(
                static_cast<int32_t>(p_lo & 0x7FFFFFFFU),
                static_cast<int32_t>(p_hi & 0x7FFFFFFFU),
                0x3B9ACA07U
            ) - 0.5f) * (0.22f * layout.riv_width_mul);
            const float dir_sign = (u < nb) ? 1.0f : -1.0f;
            const float vec_x = dir_dx_tbl[d] * aspect_xy * dir_sign;
            const float vec_y = dir_dy_tbl[d] * dir_sign;
            const float inv_vlen = 1.0f / std::max(0.25f, std::sqrt(vec_x * vec_x + vec_y * vec_y));
            const float tan_x = (-vec_y / std::max(0.25f, aspect_xy)) * inv_vlen;
            const float tan_y = vec_x * inv_vlen;

            mx[n_dirs] = cx0 + 0.5f * dir_dx_tbl[d] + tan_x * j_u;
            my[n_dirs] = cy0 + 0.5f * dir_dy_tbl[d] + tan_y * j_u;
            const float w_nb = (cache[nb].clean_riv_mask != 0U)
                                   ? (compute_flow_variable_half_width_04_fb(field.flow_accum[nb], flow_thresh, riv_scale)
                                      * layout.riv_width_mul)
                                   : w_c;
            wm[n_dirs] = 0.5f * (w_c + w_nb);
            ++n_dirs;
        }

        if (n_dirs == 2) {
            float prev_x = mx[0];
            float prev_y = my[0];
            float prev_w = wm[0];
            for (int seg = 1; seg <= 4; ++seg) {
                const float bt  = static_cast<float>(seg) * 0.25f;
                const float obt = 1.0f - bt;
                const float qx  = obt * obt * mx[0] + 2.0f * obt * bt * px_c + bt * bt * mx[1];
                const float qy  = obt * obt * my[0] + 2.0f * obt * bt * py_c + bt * bt * my[1];
                const float qw  = (bt <= 0.5f)
                                      ? lerpf_01_fb(wm[0], w_c, bt * 2.0f)
                                      : lerpf_01_fb(w_c, wm[1], (bt - 0.5f) * 2.0f);
                float seg_t = 0.0f;
                const float d_seg = point_segment_dist_t_phys_01_fb(
                    x_query, y_query, prev_x, prev_y, qx, qy, aspect_xy, seg_t
                );
                const float w_here = lerpf_01_fb(prev_w, qw, seg_t);
                const float sd     = d_seg - w_here;
                if (sd < best_signed_d) {
                    best_signed_d = sd;
                    best_half_w   = w_here;
                }
                prev_x = qx;
                prev_y = qy;
                prev_w = qw;
            }
        } else if (n_dirs == 1) {
            float seg_t = 0.0f;
            const float d_seg = point_segment_dist_t_phys_01_fb(
                x_query, y_query, mx[0], my[0], px_c, py_c, aspect_xy, seg_t
            );
            const float end_w  = (elevation_m[u] >= cfg.sea_level_m) ? (w_c * 0.28f) : (w_c * 0.92f);
            const float w_here = lerpf_01_fb(wm[0], end_w, seg_t);
            const float sd     = d_seg - w_here;
            if (sd < best_signed_d) {
                best_signed_d = sd;
                best_half_w   = w_here;
            }
        } else {
            for (int e = 0; e < n_dirs; ++e) {
                float seg_t = 0.0f;
                const float d_seg = point_segment_dist_t_phys_01_fb(
                    x_query, y_query, mx[e], my[e], px_c, py_c, aspect_xy, seg_t
                );
                const float w_here = lerpf_01_fb(wm[e], w_c, seg_t);
                const float sd     = d_seg - w_here;
                if (sd < best_signed_d) {
                    best_signed_d = sd;
                    best_half_w   = w_here;
                }
            }
        }
    }

    if (best_signed_d < best_half_w * 3.2f + aa_riv) {
        out_riv_cov    = 1.0f - smoothstepf_01_fb(-aa_riv, +aa_riv, best_signed_d);
        out_bank_cov   = (best_signed_d > 0.0f)
                             ? (1.0f - smoothstepf_01_fb(0.0f, best_half_w * 1.35f + aa_riv, best_signed_d))
                             : 1.0f;
        out_valley_cov = (best_signed_d > 0.0f)
                             ? (1.0f - smoothstepf_01_fb(0.0f, best_half_w * 3.2f + aa_riv, best_signed_d))
                             : 1.0f;
    }
}

// ----------------------------------------------------------------------------
// 4. 純粋 Albedo 4K サブピクセル合成メインループ (特定方向光源陰影ゼロ)
// ----------------------------------------------------------------------------

inline void run_terran_subpixel_composite_core_04_fb(
    uint16_t width,
    uint16_t height,
    uint16_t tex_w_u16,
    uint16_t tex_h_u16,
    const int16_t* elevation_m,
    const uint8_t* biome_id_array,
    const uint8_t* river_edge_mask_array,
    const CelestialPhysicalFieldViewST& field,
    const CelTexConfigSheetST& cfg,
    const CelTexBiomePaletteST& palette,
    const HexGridLayout04FbST& layout,
    std::vector<uint8_t>& rgba,
    uint32_t& out_river_pixels,
    uint32_t& out_flare_pixels
) {
    out_river_pixels = 0U;
    out_flare_pixels = 0U;

    const size_t tex_w = static_cast<size_t>(tex_w_u16);
    const size_t tex_h = static_cast<size_t>(tex_h_u16);
    const float  inv_tex_w = 1.0f / static_cast<float>(tex_w);
    const float  inv_tex_h = 1.0f / static_cast<float>(tex_h);

    std::vector<SubpixelCellCache01Fb> cache;
    build_subpixel_cell_cache_topo_04_fb(
        width, height, elevation_m, river_edge_mask_array, field, cfg, layout, cache
    );

    const float relief_div  = std::max(1.0f, static_cast<float>(cfg.relief_scale_m));
    const float sea_level   = static_cast<float>(cfg.sea_level_m);
    const float grain_amp   = static_cast<float>(cfg.biome_noise_amp_permille) * 0.001f * 255.0f;
    const float warp_amp    = static_cast<float>(cfg.subpixel_warp_permille) * 0.001f;
    const float micro_str   = static_cast<float>(cfg.subpixel_micro_relief_permille) * 0.001f;
    const float coast_sharp = clamp01f_01_fb(static_cast<float>(cfg.coastline_sharpness_permille) * 0.001f);
    const float sub_scale   = static_cast<float>(cfg.sublimation_boost_permille) * 0.001f;
    const float volc_scale  = static_cast<float>(cfg.volcanic_glow_permille) * 0.001f;
    const float riv_blend   = static_cast<float>(cfg.river_carve_blend_permille) * 0.001f;
    const float step_warp_x = layout.is_oddr ? (1.0f / layout.noise_x_scale) : 1.0f;
    const float step_warp_y = layout.is_oddr ? (1.0f / layout.noise_y_scale) : 1.0f;
    const float eff_phys_px = layout.is_oddr
                                  ? (static_cast<float>(tex_h_u16) / (static_cast<float>(height) * layout.noise_y_scale))
                                  : (static_cast<float>(tex_h_u16) / std::max(1.0f, static_cast<float>(height)));
    const float m_per_px    = 1400.0f / std::max(1.0f, eff_phys_px);

    const uint32_t seed_lo  = static_cast<uint32_t>(field.seed ^ (field.seed >> 32));
    const uint32_t seed_wx  = seed_lo ^ 0xA341316CU;
    const uint32_t seed_wy  = seed_lo ^ 0xC8013EA4U;
    const uint32_t seed_mx  = seed_lo ^ 0x51F0B329U;
    const uint32_t seed_my  = seed_lo ^ 0x7719C2A3U;
    const uint32_t seed_m1  = seed_lo ^ 0xAD90777DU;
    const uint32_t seed_m2  = seed_lo ^ 0x7E95761EU;
    const uint32_t seed_rdg = seed_lo ^ 0x1F6C9E2BU;
    const uint32_t seed_rv1 = seed_lo ^ 0x4B1D2E3FU;
    const uint32_t seed_rv2 = seed_lo ^ 0x8F2A6C19U;

    for (size_t py = 0U; py < tex_h; ++py) {
        const float v      = 1.0f - (static_cast<float>(py) + 0.5f) * inv_tex_h;
        const float y_step = v * layout.span_y_step + layout.y_origin_off;

        for (size_t px = 0U; px < tex_w; ++px) {
            const float u      = (static_cast<float>(px) + 0.5f) * inv_tex_w;
            const float x_step = u * layout.span_x_step + layout.x_origin_off;

            const HexTriSample01Fb tri_geo = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(x_step, y_step, width, height)
                                                 : sample_hex_triangle_01_fb(x_step, y_step, width, height);

            float elev_geo  = 0.0f;
            float slope_geo = 0.0f;
            float moist_geo = 0.0f;
            float temp_geo  = 0.0f;
            float sub_geo   = 0.0f;
            float volc_geo  = 0.0f;
            float gx_geo    = 0.0f;
            float gy_geo    = 0.0f;
            float lap_geo   = 0.0f;

            for (int k = 0; k < 3; ++k) {
                const size_t vi = tri_geo.idx[k];
                const float  wk = tri_geo.w[k];
                elev_geo  += wk * static_cast<float>(elevation_m[vi]);
                slope_geo += wk * static_cast<float>(field.slope_permille[vi]);
                moist_geo += wk * static_cast<float>(field.moisture_u8[vi]);
                temp_geo  += wk * static_cast<float>(field.temperature_u8[vi]);
                sub_geo   += wk * static_cast<float>(field.sublimation_u8[vi]);
                volc_geo  += wk * static_cast<float>(field.volcanic_u8[vi]);
                gx_geo    += wk * cache[vi].gx;
                gy_geo    += wk * cache[vi].gy_img;
                lap_geo   += wk * cache[vi].lap;
            }

            const float ix = x_step * layout.noise_x_scale;
            const float iy = y_step * layout.noise_y_scale;

            // 多重スケールワープ (バイオーム境界の6角ギザギザを滑らかに溶解)
            const float n_macro_x = fbm2d_01_fb(ix * 0.55f, iy * 0.55f, seed_mx, 2);
            const float n_macro_y = fbm2d_01_fb(ix * 0.55f, iy * 0.55f, seed_my, 2);
            const float n_med_x   = fbm2d_01_fb(ix * 1.90f, iy * 1.90f, seed_wx, 2);
            const float n_med_y   = fbm2d_01_fb(ix * 1.90f, iy * 1.90f, seed_wy, 2);

            float dummy_dx = 0.0f, dummy_dy = 0.0f;
            const float n_detail = val_noise2d_grad_01_fb(ix * 5.2f,  iy * 5.2f,  seed_m1, dummy_dx, dummy_dy);
            const float n_fine   = val_noise2d_grad_01_fb(ix * 14.5f, iy * 14.5f, seed_m2, dummy_dx, dummy_dy);

            const float warp_eff = warp_amp * 1.22f;
            const float x_warp = x_step + warp_eff * step_warp_x * (0.55f * n_macro_x + 0.32f * n_med_x + 0.13f * n_detail);
            const float y_warp = y_step + warp_eff * step_warp_y * (0.55f * n_macro_y + 0.32f * n_med_y + 0.13f * n_fine);
            const HexTriSample01Fb tri_bio = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(x_warp, y_warp, width, height)
                                                 : sample_hex_triangle_01_fb(x_warp, y_warp, width, height);

            float bw[3]{};
            float bw_sum = 0.0f;
            for (int k = 0; k < 3; ++k) {
                const float wk = clamp01f_01_fb(tri_bio.w[k]);
                const float sharp = std::pow(wk, 1.35f);
                bw[k] = sharp;
                bw_sum += sharp;
            }
            if (bw_sum > 1.0e-6f) {
                const float inv_s = 1.0f / bw_sum;
                bw[0] *= inv_s; bw[1] *= inv_s; bw[2] *= inv_s;
            } else {
                bw[0] = tri_bio.w[0]; bw[1] = tri_bio.w[1]; bw[2] = tri_bio.w[2];
            }

            float base_rgb[3]{};
            float rough_val  = 212.0f;
            float land_alpha = (elev_geo >= sea_level) ? 1.0f : 0.0f;
            float coast_elev = elev_geo - sea_level;
            const float rel_elev = elev_geo - sea_level;

            auto blend_subset_colors = [&](bool use_filter, bool want_land, float elev_n,
                                           float out_base[3], float& out_rough,
                                           bool is_ocean_pass) noexcept {
                float w_sub[3]{0.0f, 0.0f, 0.0f};
                float w_sum = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    const size_t vi = tri_bio.idx[k];
                    const bool is_land_v = (elevation_m[vi] >= cfg.sea_level_m);
                    if (!use_filter || (is_land_v == want_land)) {
                        w_sub[k] = bw[k];
                        w_sum   += bw[k];
                    }
                }
                if (w_sum <= 1.0e-6f) {
                    w_sub[0] = bw[0]; w_sub[1] = bw[1]; w_sub[2] = bw[2];
                    w_sum = 1.0f;
                }
                const float inv_w = 1.0f / w_sum;
                float m_rgb[3]{0.0f, 0.0f, 0.0f};
                float h_rgb[3]{0.0f, 0.0f, 0.0f};
                float b_r   = 0.0f;
                float min_r = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    const float wk = w_sub[k] * inv_w;
                    if (wk <= 0.0f) continue;
                    const uint8_t mid = static_cast<uint8_t>(biome_id_array[tri_bio.idx[k]] & CEL_TEX_BIOME_MASK_7BIT);
                    const CelTexBiomeColorEntryST& e = palette.entries[mid];
                    for (int c = 0; c < 3; ++c) {
                        m_rgb[c] += wk * static_cast<float>(e.midtone_rgb[c]);
                        h_rgb[c] += wk * static_cast<float>(e.highlight_rgb[c]);
                    }
                    b_r   += wk * static_cast<float>(e.base_roughness_u8);
                    min_r += wk * static_cast<float>(e.min_roughness_u8);
                }
                // 方向性陰影なし: 純粋Albedo中心レンジ (midtone .. highlight の穏やかな標高遷移)
                for (int c = 0; c < 3; ++c) {
                    out_base[c] = lerpf_01_fb(m_rgb[c], h_rgb[c], elev_n * 0.42f);
                }
                if (is_ocean_pass) {
                    const float depth_r = 218.0f + clamp01f_01_fb(-rel_elev / relief_div) * 22.0f;
                    out_rough = std::max(b_r, depth_r);
                } else {
                    out_rough = lerpf_01_fb(b_r, min_r, elev_n * 0.25f);
                }
            };

            if (cfg.flag_enable_beer_lambert_ocean != 0U) {
                // シャープで有機的な海岸・島嶼ライン (小島の6角ファセット角張りを抑制する軽量ドメインワープ)
                const float cw_x = x_step + 0.24f * step_warp_x * (0.65f * n_med_x + 0.35f * n_detail);
                const float cw_y = y_step + 0.24f * step_warp_y * (0.65f * n_med_y + 0.35f * n_fine);
                const HexTriSample01Fb tri_cw = layout.is_oddr
                                                     ? sample_hex_triangle_oddr_04_fb(cw_x, cw_y, width, height)
                                                     : sample_hex_triangle_01_fb(cw_x, cw_y, width, height);
                const float elev_cw = tri_cw.w[0] * static_cast<float>(elevation_m[tri_cw.idx[0]])
                                    + tri_cw.w[1] * static_cast<float>(elevation_m[tri_cw.idx[1]])
                                    + tri_cw.w[2] * static_cast<float>(elevation_m[tri_cw.idx[2]]);
                const float rel_coast_base = lerpf_01_fb(rel_elev, elev_cw - sea_level, 0.55f);
                const float gentle_coast   = std::max(0.42f, clamp01f_01_fb(1.0f - slope_geo * 0.0016f));
                const float c_noise        = 0.62f * n_med_x + 0.38f * n_macro_x;
                coast_elev = rel_coast_base + c_noise * (82.0f * gentle_coast);

                const float grad_mag_px = std::sqrt(gx_geo * gx_geo + gy_geo * gy_geo) * m_per_px;
                const float aa_m        = std::max(7.0f, grad_mag_px * 0.65f * (1.25f - 0.65f * coast_sharp));
                land_alpha = smoothstepf_01_fb(-aa_m, +aa_m, coast_elev);

                const float land_elev_n  = clamp01f_01_fb(std::max(0.0f, rel_elev) / relief_div);
                const float depth_atten  = std::exp(std::min(0.0f, rel_elev) / 1800.0f);
                const float ocean_elev_n = lerpf_01_fb(0.05f, 0.90f, depth_atten);

                if (land_alpha >= 0.999f) {
                    blend_subset_colors(true, true, land_elev_n, base_rgb, rough_val, false);
                } else if (land_alpha <= 0.001f) {
                    blend_subset_colors(true, false, ocean_elev_n, base_rgb, rough_val, true);
                } else {
                    float l_base[3]{}, l_rough = 212.0f;
                    float o_base[3]{}, o_rough = 222.0f;
                    blend_subset_colors(true, true, land_elev_n, l_base, l_rough, false);
                    blend_subset_colors(true, false, ocean_elev_n, o_base, o_rough, true);
                    for (int c = 0; c < 3; ++c) {
                        base_rgb[c] = lerpf_01_fb(o_base[c], l_base[c], land_alpha);
                    }
                    rough_val = lerpf_01_fb(o_rough, l_rough, land_alpha);
                }
            } else {
                const float elev_n = clamp01f_01_fb(0.5f + 0.5f * (rel_elev / relief_div));
                blend_subset_colors(false, true, elev_n, base_rgb, rough_val, false);
            }

            // Phase 1: 方向非依存・高精細地表面 Albedo (有機パッチ樹林・砂漠砂丘・露岩割れ目・氷河クレバス)
            const float m_norm = moist_geo * (1.0f / 255.0f);
            const float t_norm = temp_geo  * (1.0f / 255.0f);

            // 等方性 谷底 Cavity AO のみ (特定光源の影・ハイライトは入れない, <= 11%)
            const float cav_neg   = clamp01f_01_fb(-std::tanh(lap_geo * 1.45f));
            const float cavity_ao = 1.0f - cav_neg * std::min(0.11f, 0.08f + 0.03f * micro_str);

            float rgb[3]{
                base_rgb[0] * cavity_ao,
                base_rgb[1] * cavity_ao,
                base_rgb[2] * cavity_ao
            };

            const float grain = (0.55f * n_detail + 0.45f * n_fine) * grain_amp * 0.25f;
            rgb[0] += grain;
            rgb[1] += grain;
            rgb[2] += grain;

            float snow_cov_px = 0.0f;
            if (land_alpha > 0.05f) {
                // (a) 森林帯: Worley細胞ノイズ完全廃止 -> HoI4調の有機パッチ樹林＋微細紙目グレイン
                if (m_norm > 0.38f && rel_elev < 1950.0f && t_norm > 0.14f) {
                    const float canopy_w = clamp01f_01_fb((m_norm - 0.38f) * 2.6f)
                                         * (1.0f - smoothstepf_01_fb(1450.0f, 1950.0f, rel_elev))
                                         * land_alpha;
                    const float fw_x = ix + 0.35f * n_med_x;
                    const float fw_y = iy + 0.35f * n_med_y;
                    const float patch_macro = fbm2d_01_fb(fw_x * 0.85f, fw_y * 0.85f, seed_m1 ^ 0x13572468U, 3);
                    const float patch_mid   = fbm2d_01_fb(fw_x * 2.15f, fw_y * 2.15f, seed_m2 ^ 0x4A2B1C3DU, 3);
                    const float micro_foli  = 0.55f * n_detail + 0.45f * n_fine;
                    const float wood_t   = clamp01f_01_fb(0.50f + 0.30f * patch_macro + 0.22f * patch_mid + 0.08f * micro_foli);
                    const float wood_mul = lerpf_01_fb(0.90f, 1.08f, wood_t);
                    for (int c = 0; c < 3; ++c) {
                        rgb[c] = lerpf_01_fb(rgb[c], rgb[c] * wood_mul, canopy_w * 0.72f);
                    }
                    rgb[0] += lerpf_01_fb(-2.5f, 3.0f, wood_t) * canopy_w;
                    rgb[1] += lerpf_01_fb(-1.5f, 4.5f, wood_t) * canopy_w;
                    rgb[2] += lerpf_01_fb(-2.0f, 1.0f, wood_t) * canopy_w;
                    rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(216.0f, 236.0f, 1.0f - wood_t), canopy_w * 0.80f);
                }

                // (a2) サバナ・温帯草原: Worley斑点廃止 -> 滑らかな絵画調草原・土壌グラデーション
                if (m_norm >= 0.26f && m_norm <= 0.56f && rel_elev < 1850.0f && t_norm > 0.14f) {
                    const float st_w = smoothstepf_01_fb(0.26f, 0.36f, m_norm)
                                     * (1.0f - smoothstepf_01_fb(0.45f, 0.56f, m_norm))
                                     * (1.0f - smoothstepf_01_fb(1350.0f, 1850.0f, rel_elev))
                                     * land_alpha;
                    const float sw_x = ix + 0.28f * n_med_y;
                    const float sw_y = iy + 0.28f * n_med_x;
                    const float soil_macro  = fbm2d_01_fb(sw_x * 0.95f, sw_y * 0.95f, seed_m2 ^ 0x71D4E29BU, 3);
                    const float soil_detail = fbm2d_01_fb(sw_x * 2.60f, sw_y * 2.60f, seed_m1 ^ 0x39A1B7C5U, 2);
                    const float meadow_t    = clamp01f_01_fb(0.50f + 0.34f * soil_macro + 0.20f * soil_detail + 0.08f * n_fine);
                    rgb[0] += lerpf_01_fb(-6.5f, 7.5f, meadow_t) * st_w;
                    rgb[1] += lerpf_01_fb(-5.5f, 6.5f, meadow_t) * st_w;
                    rgb[2] += lerpf_01_fb(-3.5f, 3.5f, meadow_t) * st_w;
                    rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(192.0f, 212.0f, 1.0f - meadow_t), st_w * 0.65f);
                }

                // (b) 乾燥砂漠: リッジド風紋砂丘＋礫砂漠パッチ
                if (m_norm < 0.40f && slope_geo < 175.0f && t_norm > 0.32f) {
                    const float arid_w = clamp01f_01_fb((0.40f - m_norm) * 2.8f)
                                       * clamp01f_01_fb(1.0f - slope_geo / 175.0f) * land_alpha;
                    const float dune_rdg = ridged_fbm2d_scalar_04_fb(ix * 2.4f, iy * 2.4f, seed_m2 ^ 0x6A09E667U);
                    const float gravel_n = fbm2d_01_fb(ix * 3.85f, iy * 3.85f, seed_m1 ^ 0xBB67AE85U, 2);
                    const float mod_d = ((dune_rdg - 0.38f) * 18.0f + gravel_n * 10.0f) * arid_w;
                    rgb[0] += mod_d;
                    rgb[1] += mod_d * 0.78f;
                    rgb[2] += mod_d * 0.46f;
                    rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(190.0f, 218.0f, clamp01f_01_fb(1.0f - dune_rdg)), arid_w * 0.75f);
                }

                // (c) 山岳露岩・破砕岩脈・岩盤割れ目 (調和的トープ〜スレート岩肌)
                const float slope_rock = smoothstepf_01_fb(95.0f, 260.0f, slope_geo);
                const float elev_rock  = smoothstepf_01_fb(1350.0f, 2850.0f, rel_elev);
                const float rock_cov   = clamp01f_01_fb(std::max(slope_rock * 0.85f, elev_rock * 0.90f)) * land_alpha;
                if (rock_cov > 0.02f) {
                    const float rock_crack = ridged_fbm2d_scalar_04_fb(ix * 5.0f, iy * 5.0f, seed_rdg ^ 0x9E3779B9U);
                    const float crag_rdg   = ridged_fbm2d_scalar_04_fb(ix * 2.2f, iy * 2.2f, seed_rdg ^ 0x1B873593U);
                    const float fissure    = smoothstepf_01_fb(0.58f, 0.88f, rock_crack);
                    const float strata     = clamp01f_01_fb(0.25f + 0.62f * crag_rdg + 0.18f * n_detail);
                    float r_rock = lerpf_01_fb(74.0f, 146.0f, strata);
                    float g_rock = lerpf_01_fb(70.0f, 140.0f, strata);
                    float b_rock = lerpf_01_fb(68.0f, 134.0f, strata);
                    r_rock = lerpf_01_fb(r_rock, 50.0f, fissure * 0.62f);
                    g_rock = lerpf_01_fb(g_rock, 47.0f, fissure * 0.62f);
                    b_rock = lerpf_01_fb(b_rock, 46.0f, fissure * 0.62f);
                    rgb[0] = lerpf_01_fb(rgb[0], r_rock, rock_cov * 0.85f);
                    rgb[1] = lerpf_01_fb(rgb[1], g_rock, rock_cov * 0.85f);
                    rgb[2] = lerpf_01_fb(rgb[2], b_rock, rock_cov * 0.85f);
                    rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(186.0f, 220.0f, 1.0f - strata * 0.5f), rock_cov * 0.85f);
                }

                // (d) 自然な高山雪線・極地氷床 (標高/気温連動の滑らかな雪冠 + 緩やかな風紋と淡青クレバス)
                if (cfg.flag_enable_bioclimatic_tint != 0U) {
                    const float snow_fbm         = fbm2d_01_fb(ix * 1.15f, iy * 1.15f, seed_rdg ^ 0x2468ACE0U, 3);
                    const float snow_elev_t      = smoothstepf_01_fb(2300.0f, 3650.0f, rel_elev + n_med_x * 240.0f + n_macro_x * 300.0f);
                    const float nunatak_cut      = smoothstepf_01_fb(185.0f, 390.0f, slope_geo);
                    const float snow_slope_guard = 1.0f - nunatak_cut * 0.38f;
                    const float cold_t           = 1.0f - smoothstepf_01_fb(0.038f, 0.140f, t_norm + 0.036f * n_med_x + 0.025f * snow_fbm);
                    const float snow_score       = (snow_elev_t * (0.82f + 0.16f * snow_fbm) + cold_t * 0.82f) * snow_slope_guard;
                    const float snow_cov         = smoothstepf_01_fb(0.28f, 0.66f, snow_score) * land_alpha;
                    snow_cov_px = snow_cov;

                    if (snow_cov > 0.02f) {
                        const float crev_crack = ridged_fbm2d_scalar_04_fb(ix * 1.6f, iy * 1.6f, seed_rdg ^ 0x5A827999U);
                        const float sastrugi   = fbm2d_01_fb(ix * 1.3f, iy * 2.8f, seed_m2 ^ 0x6D2B79F5U, 2);
                        const float crev_mask  = smoothstepf_01_fb(0.58f, 0.88f, crev_crack);
                        const float snow_t     = clamp01f_01_fb(0.58f + 0.28f * sastrugi + 0.14f * snow_fbm);
                        float sr = lerpf_01_fb(206.0f, 238.0f, snow_t);
                        float sg = lerpf_01_fb(216.0f, 242.0f, snow_t);
                        float sb = lerpf_01_fb(226.0f, 248.0f, snow_t);
                        sr = lerpf_01_fb(sr, 168.0f, crev_mask * 0.22f);
                        sg = lerpf_01_fb(sg, 192.0f, crev_mask * 0.22f);
                        sb = lerpf_01_fb(sb, 212.0f, crev_mask * 0.22f);
                        rgb[0] = lerpf_01_fb(rgb[0], sr, snow_cov);
                        rgb[1] = lerpf_01_fb(rgb[1], sg, snow_cov);
                        rgb[2] = lerpf_01_fb(rgb[2], sb, snow_cov);
                        rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(156.0f, 114.0f, crev_mask), snow_cov * 0.90f);
                    }
                }
            }

            // 浅海シェルフ・繊細な海岸縁・極僅かな波打ち際リム
            if (cfg.flag_enable_beer_lambert_ocean != 0U) {
                if (coast_elev < 0.0f && coast_elev > -280.0f) {
                    const float shelf_glow = (1.0f - land_alpha) * smoothstepf_01_fb(-280.0f, -8.0f, coast_elev) * 0.36f;
                    rgb[0] = lerpf_01_fb(rgb[0], 54.0f,  shelf_glow);
                    rgb[1] = lerpf_01_fb(rgb[1], 112.0f, shelf_glow);
                    rgb[2] = lerpf_01_fb(rgb[2], 144.0f, shelf_glow);
                }
                const float shore_rim = 4.0f * land_alpha * (1.0f - land_alpha);
                if (shore_rim > 0.01f) {
                    const float ink = 1.0f - shore_rim * 0.18f;
                    rgb[0] *= ink;
                    rgb[1] *= ink;
                    rgb[2] *= (1.0f - shore_rim * 0.12f);
                    rough_val = lerpf_01_fb(rough_val, std::max(rough_val, 224.0f), shore_rim);
                }
            }

            // Phase 3a: 生気候ティント
            const float dry_land_w = (cfg.flag_enable_beer_lambert_ocean != 0U)
                                         ? land_alpha
                                         : smoothstepf_01_fb(-20.0f, 10.0f, rel_elev);
            if (cfg.flag_enable_bioclimatic_tint != 0U && dry_land_w > 0.01f) {
                const float lush_gain = m_norm * 0.08f * dry_land_w;
                rgb[1] = lerpf_01_fb(rgb[1], rgb[1] + 10.0f, lush_gain);
                const float arid_gain = clamp01f_01_fb((t_norm - m_norm) * 0.14f) * dry_land_w;
                rgb[0] = lerpf_01_fb(rgb[0], rgb[0] + 10.0f, arid_gain);
            }

            // Phase 3b: 昇華ハイライト
            if (cfg.sublimation_boost_permille > 0U) {
                const float sub_mod = sub_geo + n_detail * 7.0f;
                const float sub_min = static_cast<float>(cfg.sublimation_min_u8);
                if (sub_mod > sub_min) {
                    const float s_den = std::max(1.0f, 255.0f - sub_min);
                    const float sub_t = clamp01f_01_fb(((sub_mod - sub_min) / s_den) * sub_scale);
                    for (int c = 0; c < 3; ++c) {
                        rgb[c] = lerpf_01_fb(rgb[c], static_cast<float>(cfg.sublimation_tint_rgb[c]), sub_t);
                    }
                    rough_val = lerpf_01_fb(rough_val, std::min(rough_val, 124.0f), sub_t);
                }
            }

            // Phase 3c: 地熱・火山グロー
            if (cfg.flag_enable_volcanic_glow != 0U && cfg.volcanic_glow_permille > 0U) {
                const float volc_mod = volc_geo + n_fine * 6.0f;
                const float volc_min = static_cast<float>(cfg.volcanic_glow_min_u8);
                if (volc_mod > volc_min) {
                    const float v_den   = std::max(1.0f, 255.0f - volc_min);
                    const float v_ratio = (volc_mod - volc_min) / v_den;
                    const float volc_t  = clamp01f_01_fb(v_ratio * v_ratio * volc_scale);
                    for (int c = 0; c < 3; ++c) {
                        rgb[c] = lerpf_01_fb(rgb[c], static_cast<float>(cfg.volcanic_glow_rgb[c]), volc_t);
                    }
                    rough_val = lerpf_01_fb(rough_val, 96.0f, volc_t * 0.5f);
                }
            }

            // Phase 3d: 流量連動可変幅蛇行河川 + 谷底AO(<=12%) + 乾燥域河岸緑化 + 低Roughness水面
            const float flat_f    = clamp01f_01_fb(1.0f - slope_geo * 0.0022f);
            const float meand_amp = 0.14f + 0.34f * flat_f;
            const float n_rv_x    = fbm2d_01_fb(ix * 0.85f, iy * 0.85f, seed_rv1, 2);
            const float n_rv_y    = fbm2d_01_fb(ix * 0.85f, iy * 0.85f, seed_rv2, 2);
            const float rx_w      = x_step + meand_amp * step_warp_x * n_rv_x;
            const float ry_w      = y_step + meand_amp * step_warp_y * n_rv_y;
            const HexTriSample01Fb tri_riv = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(rx_w, ry_w, width, height)
                                                 : sample_hex_triangle_01_fb(rx_w, ry_w, width, height);

            float riv_cov    = 0.0f;
            float bank_cov   = 0.0f;
            float valley_cov = 0.0f;
            eval_terran_river_coverage_04_fb(
                rx_w, ry_w, width, height, tri_riv, elevation_m, field, cache, cfg,
                layout, riv_cov, bank_cov, valley_cov
            );
            if (valley_cov > 0.001f || bank_cov > 0.001f || riv_cov > 0.001f) {
                const float thaw_river = smoothstepf_01_fb(0.08f, 0.17f, t_norm)
                                       * (1.0f - smoothstepf_01_fb(0.28f, 0.58f, snow_cov_px));
                const float mouth_fade = ((cfg.flag_enable_beer_lambert_ocean != 0U)
                                              ? clamp01f_01_fb(land_alpha * 1.15f)
                                              : smoothstepf_01_fb(-40.0f, 10.0f, rel_elev))
                                         * thaw_river;
                const float valley_mix = valley_cov * mouth_fade * 0.12f;
                if (valley_mix > 0.001f) {
                    const float carve = 1.0f - valley_mix;
                    rgb[0] *= carve;
                    rgb[1] *= carve;
                    rgb[2] *= carve;
                }
                if (cfg.flag_enable_bioclimatic_tint != 0U && t_norm > 0.18f && valley_cov > 0.05f && m_norm < 0.65f) {
                    const float alluvial = clamp01f_01_fb((0.65f - m_norm) * 1.8f) * valley_cov * mouth_fade * 0.34f;
                    rgb[0] = lerpf_01_fb(rgb[0], 54.0f, alluvial);
                    rgb[1] = lerpf_01_fb(rgb[1], 84.0f, alluvial);
                    rgb[2] = lerpf_01_fb(rgb[2], 42.0f, alluvial);
                }
                if (cfg.flag_enable_bioclimatic_tint != 0U && moist_geo < 130.0f && bank_cov > 0.01f) {
                    const float arid_oasis = clamp01f_01_fb((130.0f - moist_geo) / 85.0f) * bank_cov * mouth_fade * 0.44f;
                    rgb[0] = lerpf_01_fb(rgb[0], 68.0f, arid_oasis);
                    rgb[1] = lerpf_01_fb(rgb[1], 92.0f, arid_oasis);
                    rgb[2] = lerpf_01_fb(rgb[2], 52.0f, arid_oasis);
                }
                const float bank_mix = bank_cov * mouth_fade * 0.16f;
                if (bank_mix > 0.001f) {
                    for (int c = 0; c < 3; ++c) {
                        rgb[c] *= (1.0f - bank_mix * 0.28f);
                    }
                    rough_val = lerpf_01_fb(rough_val, 148.0f, bank_mix);
                }
                const float water_mix = riv_cov * mouth_fade * riv_blend;
                if (water_mix > 0.001f) {
                    for (int c = 0; c < 3; ++c) {
                        rgb[c] = lerpf_01_fb(rgb[c], static_cast<float>(cfg.river_tint_rgb[c]), water_mix);
                    }
                    const float riv_r = std::clamp(static_cast<float>(cfg.river_roughness_u8) * 0.80f, 48.0f, 76.0f);
                    rough_val = lerpf_01_fb(rough_val, riv_r, water_mix);
                    if (riv_cov * mouth_fade >= 0.35f) {
                        ++out_river_pixels;
                    }
                }
            }

            // Phase 4: Bit 7 放射線励起オーバーレイ
            float flare_w = 0.0f;
            for (int k = 0; k < 3; ++k) {
                if ((biome_id_array[tri_bio.idx[k]] & BIOME_FLARE_RADIATION_MASK) != 0U) {
                    flare_w += bw[k];
                }
            }
            if (flare_w > 0.02f) {
                const float f_mix = flare_w * 0.42f;
                for (int c = 0; c < 3; ++c) {
                    rgb[c] = lerpf_01_fb(rgb[c], static_cast<float>(cfg.flare_tint_rgb[c]), f_mix);
                }
                rough_val = lerpf_01_fb(rough_val, static_cast<float>(cfg.flare_roughness_u8), flare_w * 0.50f);
                if (flare_w >= 0.35f) {
                    ++out_flare_pixels;
                }
            }

            const size_t out_px = (py * tex_w + px) * CEL_TEX_RGBA_STRIDE;
            rgba[out_px + 0U] = clamp_u8_01_fb(static_cast<double>(rgb[0]));
            rgba[out_px + 1U] = clamp_u8_01_fb(static_cast<double>(rgb[1]));
            rgba[out_px + 2U] = clamp_u8_01_fb(static_cast<double>(rgb[2]));
            rgba[out_px + 3U] = clamp_u8_01_fb(static_cast<double>(rough_val));
        }
    }
}

// ----------------------------------------------------------------------------
// 5. エントリーポイント: execute_terran_albedo_compositor_oddr_04_fb / oddq
// ----------------------------------------------------------------------------

inline CelTexDiagCode execute_terran_albedo_compositor_with_layout_04_fb(
    uint16_t width,
    uint16_t height,
    uint16_t tex_w,
    uint16_t tex_h,
    const int16_t* raw_elevation_m,
    const uint8_t* biome_id_array,
    const uint8_t* river_edge_mask_array,
    const CelestialPhysicalFieldViewST& field,
    const CelTexConfigSheetST& cfg,
    const CelTexBiomePaletteST& palette,
    const HexGridLayout04FbST& layout,
    std::vector<uint8_t>& inout_rgba_buffer,
    const char* webp_output_path,
    CelTexCompositeReportST* out_report = nullptr
) {
    CelTexCompositeReportST report{};

    auto finish_with = [&](CelTexDiagCode code) noexcept -> CelTexDiagCode {
        report.diag_code = static_cast<uint8_t>(code);
        if (out_report != nullptr) {
            *out_report = report;
        }
        return code;
    };

    if (raw_elevation_m == nullptr || biome_id_array == nullptr ||
        field.temperature_u8 == nullptr || field.moisture_u8 == nullptr ||
        field.volcanic_u8 == nullptr || field.sublimation_u8 == nullptr ||
        field.slope_permille == nullptr ||
        webp_output_path == nullptr || webp_output_path[0] == '\0') {
        return finish_with(FAIL_CEL_TEX_NULL_PTR);
    }

    if (width == 0U || height == 0U || tex_w == 0U || tex_h == 0U ||
        tex_w > CEL_TEX_MAX_VP8L_DIM || tex_h > CEL_TEX_MAX_VP8L_DIM) {
        return finish_with(FAIL_CEL_TEX_INVALID_DIMENSIONS);
    }

    report.width  = tex_w;
    report.height = tex_h;

    const size_t total_cells  = static_cast<size_t>(width) * static_cast<size_t>(height);
    const size_t total_pixels = static_cast<size_t>(tex_w) * static_cast<size_t>(tex_h);
    report.pixel_count = static_cast<uint32_t>(total_pixels);

    if (static_cast<size_t>(field.total_cells) < total_cells) {
        return finish_with(FAIL_CEL_TEX_SOA_SIZE_MISMATCH);
    }

    const size_t required_rgba_bytes = total_pixels * CEL_TEX_RGBA_STRIDE;
    if (inout_rgba_buffer.empty()) {
        inout_rgba_buffer.resize(required_rgba_bytes, 0U);
    } else if (inout_rgba_buffer.size() < required_rgba_bytes) {
        return finish_with(FAIL_CEL_TEX_BUFFER_SIZE_MISMATCH);
    }

    run_terran_subpixel_composite_core_04_fb(
        width, height, tex_w, tex_h, raw_elevation_m, biome_id_array, river_edge_mask_array,
        field, cfg, palette, layout, inout_rgba_buffer, report.river_pixel_count, report.flare_pixel_count
    );

    std::vector<uint8_t> webp_bytes;
    if (!encode_rgba_to_lossless_webp_01_fb(tex_w, tex_h, inout_rgba_buffer, webp_bytes)) {
        return finish_with(FAIL_CEL_TEX_ENCODE_ERROR);
    }

    const CelTexDiagCode write_rc = write_webp_bytes_to_disk_01_fb(webp_output_path, webp_bytes);
    if (write_rc != PASS_CEL_TEX_SUCCESS) {
        return finish_with(write_rc);
    }

    report.webp_bytes_written = static_cast<uint64_t>(webp_bytes.size());
    return finish_with(PASS_CEL_TEX_SUCCESS);
}

inline CelTexDiagCode execute_terran_albedo_compositor_oddq_04_fb(
    uint16_t width,
    uint16_t height,
    uint16_t tex_w,
    uint16_t tex_h,
    const int16_t* raw_elevation_m,
    const uint8_t* biome_id_array,
    const uint8_t* river_edge_mask_array,
    const CelestialPhysicalFieldViewST& field,
    const CelTexConfigSheetST& cfg,
    const CelTexBiomePaletteST& palette,
    std::vector<uint8_t>& inout_rgba_buffer,
    const char* webp_output_path,
    CelTexCompositeReportST* out_report = nullptr
) {
    const HexGridLayout04FbST layout = make_oddq_hex_grid_layout_04_fb(width, height, tex_w, tex_h);

    return execute_terran_albedo_compositor_with_layout_04_fb(
        width, height, tex_w, tex_h,
        raw_elevation_m, biome_id_array, river_edge_mask_array,
        field, cfg, palette, layout, inout_rgba_buffer, webp_output_path, out_report
    );
}

inline CelTexDiagCode execute_terran_albedo_compositor_oddr_04_fb(
    uint16_t width,
    uint16_t height,
    uint16_t tex_w,
    uint16_t tex_h,
    const int16_t* raw_elevation_m,
    const uint8_t* biome_id_array,
    const uint8_t* river_edge_mask_array,
    const CelestialPhysicalFieldViewST& field,
    const CelTexConfigSheetST& cfg,
    const CelTexBiomePaletteST& palette,
    std::vector<uint8_t>& inout_rgba_buffer,
    const char* webp_output_path,
    CelTexCompositeReportST* out_report = nullptr
) {
    const float eff_scale_y = (height > 0U)
                                  ? (static_cast<float>(tex_h) / static_cast<float>(height))
                                  : static_cast<float>(cfg.tex_subpixel_scale);
    const float ratio_yx = 111000.0f / 125800.0f; // 0.882353f
    const float ratio_xy = 125800.0f / 111000.0f; // 1.133333f
    HexGridLayout04FbST layout{};
    layout.is_oddr       = true;
    layout.span_x_step   = static_cast<float>(width) + 0.5f;
    layout.span_y_step   = static_cast<float>(height) + (1.0f / 3.0f);
    layout.x_origin_off  = -0.5f;
    layout.y_origin_off  = -(2.0f / 3.0f);
    layout.grad_x_scale  = 1.0f;
    layout.grad_y_scale  = ratio_yx;
    layout.aspect_xy     = ratio_xy;
    layout.noise_x_scale = 1.0f;
    layout.noise_y_scale = ratio_yx;
    layout.riv_jx_scale  = 1.40f;
    layout.riv_jy_scale  = 1.40f * ratio_xy;
    layout.riv_width_mul = 1.05f;
    layout.aa_riv        = 1.05f / std::max(1.0f, eff_scale_y);

    return execute_terran_albedo_compositor_with_layout_04_fb(
        width, height, tex_w, tex_h,
        raw_elevation_m, biome_id_array, river_edge_mask_array,
        field, cfg, palette, layout, inout_rgba_buffer, webp_output_path, out_report
    );
}

#endif // B_SYSTEM_FB_04_FB_TERRAN_ALBEDO_COMPOSITOR_HPP
