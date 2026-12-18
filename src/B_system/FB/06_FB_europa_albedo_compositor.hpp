// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef B_SYSTEM_FB_06_FB_EUROPA_ALBEDO_COMPOSITOR_HPP
#define B_SYSTEM_FB_06_FB_EUROPA_ALBEDO_COMPOSITOR_HPP

// ============================================================================
// B_system 天体03 (Europa 潮汐破砕・内部海氷殻惑星) 純粋 Albedo 4K テクスチャ合成 FB:
//   06_FB_europa_albedo_compositor
// 責務:
//   - 単一 WebP 完結 (RGB = 太陽方位非依存の純粋 Albedo + 微弱無方向谷底 AO, Alpha = Roughness)
//   - 低〜中周波のみの滑らかな境界ワープ (高周波による輪郭鋸歯・トゲを完全根絶)
//   - 符号付きリネア横断 SDF (moisture_u8: 128±100*d) のゼロ交差により 100% 滑らかな中央地溝＆二重隆起堤を描画
//   - 平原 [ID 21] の鮮明 3 方向微細尾根ネット・テラ [ID 22] の岩脈霜脈・カオス [ID 26] の多角形氷塊を描画
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "01_FB_celestial_texture_compositor.hpp"
#include "04_FB_terran_albedo_compositor.hpp"

// ----------------------------------------------------------------------------
// 1. 動的太陽光PBR向け Europa 純粋 Albedo パレット (Class 03: ID 21..27)
// ----------------------------------------------------------------------------

inline CelTexBiomePaletteST make_europa_albedo_palette_06_fb() noexcept {
    CelTexBiomePaletteST pal = make_default_celestial_texture_palette_01_fb();

    // --- Class 03: Europa (ID 21..27) --- AgX 適正階調・純粋 Albedo ---
    assign_palette_slot_01_fb(pal, 21, 174, 186, 198,  198, 210, 222,  222, 230, 238,  184, 150); // High Albedo Ridged Plains
    assign_palette_slot_01_fb(pal, 22,  84,  58,  42,  122,  86,  60,  166, 126,  92,  220, 188); // Ancient Stable Terra
    assign_palette_slot_01_fb(pal, 23, 102,  42,  26,  154,  70,  42,  196, 114,  74,  212, 178); // Tiger Stripe Fractures (Linea)
    assign_palette_slot_01_fb(pal, 24,   4,  14,  34,   10,  32,  68,   24,  70, 116,   98,  76); // Exposed Ocean Lead
    assign_palette_slot_01_fb(pal, 25, 128, 206, 232,  182, 236, 248,  226, 248, 255,  138, 104); // Active Vapor Plume Vent
    assign_palette_slot_01_fb(pal, 26, 102,  54,  36,  158, 126, 104,  214, 222, 230,  204, 166); // Congealed Chaos Terrain
    assign_palette_slot_01_fb(pal, 27, 140, 126, 110,  184, 180, 174,  222, 226, 232,  194, 162); // Impact Palimpsest Basin
    return pal;
}

// ----------------------------------------------------------------------------
// 2. Europa 4K 純粋 Albedo サブピクセル合成コア (odd-r / odd-q 両対応)
// ----------------------------------------------------------------------------

inline void run_europa_subpixel_composite_core_06_fb(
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

    const size_t tex_w     = static_cast<size_t>(tex_w_u16);
    const size_t tex_h     = static_cast<size_t>(tex_h_u16);
    const float  inv_tex_w = 1.0f / static_cast<float>(tex_w);
    const float  inv_tex_h = 1.0f / static_cast<float>(tex_h);

    std::vector<SubpixelCellCache01Fb> cache;
    build_subpixel_cell_cache_topo_04_fb(
        width, height, elevation_m, river_edge_mask_array, field, cfg, layout, cache
    );

    const float grain_amp   = static_cast<float>(cfg.biome_noise_amp_permille) * 0.001f * 255.0f;
    const float warp_amp    = static_cast<float>(cfg.subpixel_warp_permille) * 0.001f;
    const float micro_str   = static_cast<float>(cfg.subpixel_micro_relief_permille) * 0.001f;
    const float sub_scale   = static_cast<float>(cfg.sublimation_boost_permille) * 0.001f;
    const float step_warp_x = layout.is_oddr ? (1.0f / layout.noise_x_scale) : 1.0f;
    const float step_warp_y = layout.is_oddr ? (1.0f / layout.noise_y_scale) : 1.0f;

    const uint32_t seed_lo  = static_cast<uint32_t>(field.seed ^ (field.seed >> 32));
    const uint32_t seed_wx  = seed_lo ^ 0xA341316CU;
    const uint32_t seed_wy  = seed_lo ^ 0xC8013EA4U;
    const uint32_t seed_mx  = seed_lo ^ 0x51F0B329U;
    const uint32_t seed_my  = seed_lo ^ 0x7719C2A3U;
    const uint32_t seed_m1  = seed_lo ^ 0xAD90777DU;
    const uint32_t seed_m2  = seed_lo ^ 0x7E95761EU;
    const uint32_t seed_rdg = seed_lo ^ 0x1F6C9E2BU;

    for (size_t py = 0U; py < tex_h; ++py) {
        const float v      = 1.0f - (static_cast<float>(py) + 0.5f) * inv_tex_h;
        const float y_step = v * layout.span_y_step + layout.y_origin_off;

        for (size_t px = 0U; px < tex_w; ++px) {
            const float u      = (static_cast<float>(px) + 0.5f) * inv_tex_w;
            const float x_step = u * layout.span_x_step + layout.x_origin_off;

            const HexTriSample01Fb tri_geo = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(x_step, y_step, width, height)
                                                 : sample_hex_triangle_01_fb(x_step, y_step, width, height);

            float gx_geo  = 0.0f;
            float gy_geo  = 0.0f;
            float lap_geo = 0.0f;
            for (int k = 0; k < 3; ++k) {
                const size_t vi = tri_geo.idx[k];
                const float  wk = tri_geo.w[k];
                gx_geo  += wk * cache[vi].gx;
                gy_geo  += wk * cache[vi].gy_img;
                lap_geo += wk * cache[vi].lap;
            }

            const float ix = x_step * layout.noise_x_scale;
            const float iy = y_step * layout.noise_y_scale;

            const float n_macro_x = fbm2d_01_fb(ix * 0.45f, iy * 0.45f, seed_mx, 2);
            const float n_macro_y = fbm2d_01_fb(ix * 0.45f, iy * 0.45f, seed_my, 2);
            const float n_med_x   = fbm2d_01_fb(ix * 1.15f, iy * 1.15f, seed_wx, 2);
            const float n_med_y   = fbm2d_01_fb(ix * 1.15f, iy * 1.15f, seed_wy, 2);

            float dummy_dx = 0.0f, dummy_dy = 0.0f;
            const float n_detail = val_noise2d_grad_01_fb(ix * 4.5f,  iy * 4.5f,  seed_m1, dummy_dx, dummy_dy);
            const float n_grit   = val_noise2d_grad_01_fb(ix * 9.0f,  iy * 9.0f,  seed_m2 ^ 0x517CC1B7U, dummy_dx, dummy_dy);
            const float n_fine   = val_noise2d_grad_01_fb(ix * 18.0f, iy * 18.0f, seed_m2, dummy_dx, dummy_dy);

            // 輪郭ドメインワープは低〜中周波 (<=1.15) に限定し、海岸線・リネア縁の鋸歯トゲを完全排除
            const float warp_eff = warp_amp * 0.48f;
            const float x_warp   = x_step + warp_eff * step_warp_x * (0.62f * n_macro_x + 0.38f * n_med_x);
            const float y_warp   = y_step + warp_eff * step_warp_y * (0.62f * n_macro_y + 0.38f * n_med_y);
            const HexTriSample01Fb tri_bio = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(x_warp, y_warp, width, height)
                                                 : sample_hex_triangle_01_fb(x_warp, y_warp, width, height);

            float bw[3]{};
            float bw_sum = 0.0f;
            for (int k = 0; k < 3; ++k) {
                const float wk    = clamp01f_01_fb(tri_bio.w[k]);
                const float sharp = std::pow(wk, 1.55f);
                bw[k]  = sharp;
                bw_sum += sharp;
            }
            if (bw_sum > 1.0e-6f) {
                const float inv_s = 1.0f / bw_sum;
                bw[0] *= inv_s; bw[1] *= inv_s; bw[2] *= inv_s;
            } else {
                bw[0] = tri_bio.w[0]; bw[1] = tri_bio.w[1]; bw[2] = tri_bio.w[2];
            }

            float elev_bio  = 0.0f;
            float moist_bio = 0.0f;
            float volc_bio  = 0.0f;
            float sub_bio   = 0.0f;
            float w_plain = 0.0f;
            float w_terra = 0.0f;
            float w_linea = 0.0f;
            float w_lead  = 0.0f;
            float w_vent  = 0.0f;
            float w_chaos = 0.0f;
            float w_pal   = 0.0f;

            float sdf_sum        = 0.0f;
            float sdf_w          = 0.0f;
            float chaos_raft_sum = 0.0f;
            float chaos_raft_w   = 0.0f;
            int32_t valid_sdf_cnt = 0;

            for (int k = 0; k < 3; ++k) {
                const size_t  vi  = tri_bio.idx[k];
                const float   wk  = bw[k];
                const uint8_t bid = static_cast<uint8_t>(biome_id_array[vi] & CEL_TEX_BIOME_MASK_7BIT);
                elev_bio  += wk * static_cast<float>(elevation_m[vi]);
                moist_bio += wk * static_cast<float>(field.moisture_u8[vi]);
                volc_bio  += wk * static_cast<float>(field.volcanic_u8[vi]);
                sub_bio   += wk * static_cast<float>(field.sublimation_u8[vi]);
                if (bid == 21U) w_plain += wk;
                else if (bid == 22U) w_terra += wk;
                else if (bid == 23U) w_linea += wk;
                else if (bid == 24U) w_lead += wk;
                else if (bid == 25U) w_vent += wk;
                else if (bid == 26U) {
                    w_chaos += wk;
                    chaos_raft_sum += wk * static_cast<float>(field.moisture_u8[vi]);
                    chaos_raft_w   += wk;
                }
                else if (bid == 27U) w_pal += wk;

                if (bid != 26U && field.moisture_u8[vi] > 0U) {
                    const float sd_k = (static_cast<float>(field.moisture_u8[vi]) - 128.0f) * 0.01f;
                    sdf_sum += wk * sd_k;
                    sdf_w   += wk;
                    ++valid_sdf_cnt;
                }
            }

            const float elev_n = clamp01f_01_fb((elev_bio + 450.0f) / 2150.0f);
            float base_rgb[3]{0.0f, 0.0f, 0.0f};
            float rough_val = 200.0f;
            {
                float b_r = 0.0f, min_r = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    const float wk = bw[k];
                    uint8_t mid = static_cast<uint8_t>(biome_id_array[tri_bio.idx[k]] & CEL_TEX_BIOME_MASK_7BIT);
                    if (mid == 23U || mid == 26U || mid == 27U) mid = 21U; // リネア・カオス・パリンプセスト外縁は各Phaseの滑らかな漸移に一任
                    const CelTexBiomeColorEntryST& e = palette.entries[mid];
                    for (int c = 0; c < 3; ++c) {
                        const float col_m = static_cast<float>(e.midtone_rgb[c]);
                        const float col_h = static_cast<float>(e.highlight_rgb[c]);
                        base_rgb[c] += wk * lerpf_01_fb(col_m, col_h, elev_n * 0.45f);
                    }
                    b_r   += wk * static_cast<float>(e.base_roughness_u8);
                    min_r += wk * static_cast<float>(e.min_roughness_u8);
                }
                rough_val = lerpf_01_fb(b_r, min_r, elev_n * 0.30f);
            }

            const float cav_neg   = clamp01f_01_fb(-std::tanh(lap_geo * 1.85f));
            const float cavity_ao = 1.0f - cav_neg * std::min(0.20f, 0.12f + 0.08f * micro_str);
            float rgb[3]{
                base_rgb[0] * cavity_ao,
                base_rgb[1] * cavity_ao,
                base_rgb[2] * cavity_ao
            };

            const float grain = (0.35f * n_detail + 0.40f * n_grit + 0.25f * n_fine) * grain_amp * 0.16f;
            rgb[0] += grain; rgb[1] += grain; rgb[2] += grain;

            const float grad_hex_dz = std::sqrt(gx_geo * gx_geo + gy_geo * gy_geo)
                                    * (static_cast<float>(CEL_TEX_GRAD_SCALE_DIV) * 0.5f);

            // -----------------------------------------------------------------
            // Phase A: 高反射平滑帯状氷原 [ID 21] - 高コントラスト 3 方向微細圧縮尾根ネット
            // -----------------------------------------------------------------
            if (w_plain > 0.03f) {
                const float ax1_x = ix * 0.866f + iy * 0.500f + n_macro_x * 0.45f;
                const float ax1_y = -ix * 0.500f + iy * 0.866f + n_macro_y * 0.45f;
                const float ax2_x = ix * 0.707f - iy * 0.707f - n_macro_y * 0.38f;
                const float ax2_y = ix * 0.707f + iy * 0.707f + n_macro_x * 0.38f;
                const float ax3_x = ix * 0.259f + iy * 0.966f + n_med_x * 0.25f;
                const float ax3_y = -ix * 0.966f + iy * 0.259f - n_med_y * 0.25f;
                const float rdg_a = ridged_fbm2d_scalar_04_fb(ax1_x * 1.5f, ax1_y * 5.8f, seed_rdg ^ 0x2198A4C1U);
                const float rdg_b = ridged_fbm2d_scalar_04_fb(ax2_x * 1.8f, ax2_y * 6.5f, seed_rdg ^ 0x5B3E1709U);
                const float rdg_c = ridged_fbm2d_scalar_04_fb(ax3_x * 2.5f, ax3_y * 7.8f, seed_rdg ^ 0x9F12C04DU);
                const float striae = std::max({
                    smoothstepf_01_fb(0.42f, 0.82f, rdg_a),
                    smoothstepf_01_fb(0.46f, 0.84f, rdg_b) * 0.88f,
                    smoothstepf_01_fb(0.52f, 0.86f, rdg_c) * 0.72f
                });
                const float hairline_groove = std::max(
                    smoothstepf_01_fb(0.68f, 0.92f, rdg_a),
                    smoothstepf_01_fb(0.72f, 0.93f, rdg_b) * 0.85f
                );
                const float frost_t = clamp01f_01_fb(0.46f + 0.32f * n_detail + 0.22f * n_grit);

                float p_r = lerpf_01_fb(168.0f, 204.0f, frost_t);
                float p_g = lerpf_01_fb(182.0f, 216.0f, frost_t);
                float p_b = lerpf_01_fb(196.0f, 228.0f, frost_t);

                // 白銀圧縮尾根ハイライト
                p_r = lerpf_01_fb(p_r, 232.0f, striae * 0.64f);
                p_g = lerpf_01_fb(p_g, 238.0f, striae * 0.64f);
                p_b = lerpf_01_fb(p_b, 245.0f, striae * 0.64f);

                // 赤褐色・琥珀色の極細硫酸塩ヘアライン溝 (AgX 下で明瞭視認)
                p_r = lerpf_01_fb(p_r, 152.0f, hairline_groove * 0.68f);
                p_g = lerpf_01_fb(p_g, 114.0f, hairline_groove * 0.68f);
                p_b = lerpf_01_fb(p_b,  92.0f, hairline_groove * 0.68f);

                rgb[0] = lerpf_01_fb(rgb[0], p_r, w_plain * 0.90f);
                rgb[1] = lerpf_01_fb(rgb[1], p_g, w_plain * 0.90f);
                rgb[2] = lerpf_01_fb(rgb[2], p_b, w_plain * 0.90f);
                rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(186.0f, 144.0f, striae), w_plain * 0.85f);
            }

            // -----------------------------------------------------------------
            // Phase B: 古代安定氷殻小大陸・暗色テラ [ID 22] - 古クレーター痕・起伏陰影・岩脈霜脈
            // -----------------------------------------------------------------
            if (w_terra > 0.03f) {
                const float rock_n     = ridged_fbm2d_scalar_04_fb(ix * 4.0f, iy * 4.0f, seed_rdg ^ 0x4E81B2C9U);
                const float rock_fine  = ridged_fbm2d_scalar_04_fb(ix * 8.8f, iy * 8.8f, seed_rdg ^ 0x82A3F117U);
                const float regolith_n = fbm2d_01_fb(ix * 2.8f, iy * 2.8f, seed_m1 ^ 0x2299C011U, 3);
                const float strata     = 0.5f + 0.5f * std::sin((elev_bio + 130.0f * regolith_n) * 0.044f);
                const float cliff_w    = smoothstepf_01_fb(90.0f, 310.0f, grad_hex_dz);
                const float relief_v   = std::tanh(lap_geo * 2.4f);
                const float crest_lit  = smoothstepf_01_fb(0.05f, 0.55f, relief_v);
                const float crater_pit = smoothstepf_01_fb(0.10f, 0.65f, -relief_v);
                // 古小規模クレーター痕のサブピクセル凹凸
                const float micro_cr_raw = ridged_fbm2d_scalar_04_fb(ix * 1.35f + n_macro_x * 0.45f, iy * 1.35f + n_macro_y * 0.45f, seed_rdg ^ 0x7711A3B9U);
                const float micro_cr     = smoothstepf_01_fb(0.58f, 0.90f, micro_cr_raw);
                const float high_vein    = smoothstepf_01_fb(1080.0f, 1850.0f, elev_bio)
                                         * smoothstepf_01_fb(0.46f, 0.84f, rock_n);

                const float tholin_t = clamp01f_01_fb(0.32f + 0.36f * regolith_n + 0.22f * strata + 0.10f * n_grit);
                float t_r = lerpf_01_fb(82.0f, 152.0f, tholin_t);
                float t_g = lerpf_01_fb(54.0f, 108.0f, tholin_t);
                float t_b = lerpf_01_fb(38.0f,  76.0f, tholin_t);

                // クレーター窪地の暗褐色堆積＋リムの明灰褐色ハイライト
                const float bowl_sh = clamp01f_01_fb(std::max(crater_pit * 0.82f, (1.0f - micro_cr_raw) * 0.40f));
                t_r = lerpf_01_fb(t_r, 52.0f, bowl_sh);
                t_g = lerpf_01_fb(t_g, 35.0f, bowl_sh);
                t_b = lerpf_01_fb(t_b, 26.0f, bowl_sh);

                const float rim_light = clamp01f_01_fb(std::max(crest_lit * 0.92f, micro_cr * 0.72f));
                t_r = lerpf_01_fb(t_r, 188.0f, rim_light * 0.68f);
                t_g = lerpf_01_fb(t_g, 150.0f, rim_light * 0.68f);
                t_b = lerpf_01_fb(t_b, 118.0f, rim_light * 0.68f);

                const float dark_rock = clamp01f_01_fb(0.24f + 0.48f * rock_n + 0.28f * rock_fine);
                t_r = lerpf_01_fb(t_r, lerpf_01_fb(50.0f, 96.0f, dark_rock), cliff_w * 0.80f);
                t_g = lerpf_01_fb(t_g, lerpf_01_fb(34.0f, 68.0f, dark_rock), cliff_w * 0.80f);
                t_b = lerpf_01_fb(t_b, lerpf_01_fb(24.0f, 52.0f, dark_rock), cliff_w * 0.80f);

                const float frost_grain = clamp01f_01_fb(0.40f + 0.40f * rock_fine + 0.20f * n_fine);
                t_r = lerpf_01_fb(t_r, lerpf_01_fb(186.0f, 224.0f, frost_grain), high_vein * 0.72f);
                t_g = lerpf_01_fb(t_g, lerpf_01_fb(196.0f, 232.0f, frost_grain), high_vein * 0.72f);
                t_b = lerpf_01_fb(t_b, lerpf_01_fb(206.0f, 240.0f, frost_grain), high_vein * 0.72f);

                const float terra_blend = smoothstepf_01_fb(0.05f, 0.90f, w_terra);
                rgb[0] = lerpf_01_fb(rgb[0], t_r, terra_blend * 0.92f);
                rgb[1] = lerpf_01_fb(rgb[1], t_g, terra_blend * 0.92f);
                rgb[2] = lerpf_01_fb(rgb[2], t_b, terra_blend * 0.92f);
                rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(218.0f, 178.0f, high_vein), terra_blend * 0.88f);
            }

            // -----------------------------------------------------------------
            // Phase C: 潮汐張力リネア [ID 23] - 連続 SDF で外縁の六角ギザギザを完全平滑化
            // -----------------------------------------------------------------
            if (valid_sdf_cnt == 3 && sdf_w > 1.0e-5f) {
                const float sd_val   = sdf_sum / sdf_w;
                const float abs_sd   = std::abs(sd_val);
                const float sdf_mask = (1.0f - smoothstepf_01_fb(0.58f, 0.94f, abs_sd + 0.025f * n_med_x))
                                     * smoothstepf_01_fb(0.01f, 0.25f, w_linea + 0.24f * (1.0f - smoothstepf_01_fb(0.66f, 0.94f, abs_sd)))
                                     * (1.0f - smoothstepf_01_fb(0.18f, 0.65f, w_chaos));
                if (sdf_mask > 0.01f) {
                    const float fiber_n  = ridged_fbm2d_scalar_04_fb(ix * 6.0f, iy * 6.0f, seed_rdg ^ 0x317AC902U);
                    const float seam_w   = (1.0f - smoothstepf_01_fb(0.10f, 0.28f, abs_sd + 0.025f * n_detail)) * sdf_mask;
                    const float crest_d  = (abs_sd - 0.62f) / 0.22f;
                    const float crest_w  = std::exp(-(crest_d * crest_d)) * (1.0f - seam_w) * sdf_mask;

                    const float rust_t = clamp01f_01_fb(0.42f + 0.34f * fiber_n + 0.24f * n_med_x);
                    float l_r = lerpf_01_fb(136.0f, 182.0f, rust_t);
                    float l_g = lerpf_01_fb(60.0f,   96.0f, rust_t);
                    float l_b = lerpf_01_fb(36.0f,   60.0f, rust_t);

                    l_r = lerpf_01_fb(l_r, 212.0f, crest_w * 0.72f);
                    l_g = lerpf_01_fb(l_g, 164.0f, crest_w * 0.72f);
                    l_b = lerpf_01_fb(l_b, 130.0f, crest_w * 0.72f);

                    const float seam_tex = clamp01f_01_fb(0.35f + 0.45f * fiber_n + 0.20f * n_fine);
                    l_r = lerpf_01_fb(l_r, lerpf_01_fb(50.0f, 82.0f, seam_tex), seam_w * 0.88f);
                    l_g = lerpf_01_fb(l_g, lerpf_01_fb(22.0f, 38.0f, seam_tex), seam_w * 0.88f);
                    l_b = lerpf_01_fb(l_b, lerpf_01_fb(16.0f, 28.0f, seam_tex), seam_w * 0.88f);

                    rgb[0] = lerpf_01_fb(rgb[0], l_r, sdf_mask * 0.94f);
                    rgb[1] = lerpf_01_fb(rgb[1], l_g, sdf_mask * 0.94f);
                    rgb[2] = lerpf_01_fb(rgb[2], l_b, sdf_mask * 0.94f);
                    rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(208.0f, 174.0f, seam_w), sdf_mask * 0.85f);
                }
            }

            // -----------------------------------------------------------------
            // Phase D: カオス破砕再凍結氷原 [ID 26] - 熱融解漸移境界＆不規則氷塊プレート
            // -----------------------------------------------------------------
            if (w_chaos > 0.03f) {
                const float rdg_1 = ridged_fbm2d_scalar_04_fb(ix * 1.45f + n_macro_x * 0.8f, iy * 1.45f + n_macro_y * 0.8f, seed_rdg ^ 0xC11044A1U);
                const float rdg_2 = ridged_fbm2d_scalar_04_fb(ix * 1.85f - n_med_y * 0.6f, iy * 1.85f + n_med_x * 0.6f, seed_rdg ^ 0x893A22F5U);
                const float crack_m  = smoothstepf_01_fb(0.56f, 0.84f, std::max(rdg_1, rdg_2 * 0.92f));
                const float chaos_m  = (chaos_raft_w > 1.0e-5f) ? (chaos_raft_sum / chaos_raft_w) : moist_bio;
                const float raft_raw = clamp01f_01_fb((chaos_m - 72.0f) / 140.0f);
                const float chaos_fade = smoothstepf_01_fb(0.08f, 0.86f, w_chaos + 0.10f * n_med_x - 0.08f * n_detail);
                const float is_slab  = clamp01f_01_fb(raft_raw * (1.0f - 0.82f * crack_m));
                const float slab_rim = clamp01f_01_fb(4.0f * is_slab * (1.0f - is_slab));

                const float mtx_t = clamp01f_01_fb(0.42f + 0.38f * n_med_y + 0.20f * n_grit);
                float c_r = lerpf_01_fb(96.0f,  144.0f, mtx_t);
                float c_g = lerpf_01_fb(52.0f,   84.0f, mtx_t);
                float c_b = lerpf_01_fb(34.0f,   58.0f, mtx_t);

                const float slab_tex = clamp01f_01_fb(0.42f + 0.36f * n_detail + 0.22f * n_fine);
                const float s_r = lerpf_01_fb(186.0f, 224.0f, slab_tex);
                const float s_g = lerpf_01_fb(198.0f, 232.0f, slab_tex);
                const float s_b = lerpf_01_fb(214.0f, 240.0f, slab_tex);

                c_r = lerpf_01_fb(c_r, s_r, is_slab);
                c_g = lerpf_01_fb(c_g, s_g, is_slab);
                c_b = lerpf_01_fb(c_b, s_b, is_slab);

                c_r = lerpf_01_fb(c_r, 138.0f, slab_rim * 0.38f);
                c_g = lerpf_01_fb(c_g, 174.0f, slab_rim * 0.38f);
                c_b = lerpf_01_fb(c_b, 202.0f, slab_rim * 0.38f);

                rgb[0] = lerpf_01_fb(rgb[0], c_r, chaos_fade * 0.88f);
                rgb[1] = lerpf_01_fb(rgb[1], c_g, chaos_fade * 0.88f);
                rgb[2] = lerpf_01_fb(rgb[2], c_b, chaos_fade * 0.88f);
                rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(206.0f, 154.0f, is_slab), chaos_fade * 0.86f);
            }

            // -----------------------------------------------------------------
            // Phase E: 多重環パリンプセスト [ID 27] - 粘性緩和した歪み弧状リングと周辺同化
            // -----------------------------------------------------------------
            if (w_pal > 0.03f) {
                const float pal_fade  = smoothstepf_01_fb(0.06f, 0.74f, w_pal + 0.12f * n_med_y);
                const float ring_norm = clamp01f_01_fb((sub_bio - 25.0f) / 210.0f + 0.05f * n_med_x - 0.04f * n_detail);
                const float ring_band = smoothstepf_01_fb(0.32f, 0.70f, ring_norm);
                const float dust_v    = clamp01f_01_fb(0.45f + 0.35f * n_grit + 0.20f * n_fine);
                const float pal_r     = lerpf_01_fb(lerpf_01_fb(122.0f, 146.0f, dust_v), 214.0f, ring_band * 0.88f);
                const float pal_g     = lerpf_01_fb(lerpf_01_fb(106.0f, 132.0f, dust_v), 218.0f, ring_band * 0.88f);
                const float pal_b     = lerpf_01_fb(lerpf_01_fb( 92.0f, 118.0f, dust_v), 224.0f, ring_band * 0.88f);

                rgb[0] = lerpf_01_fb(rgb[0], pal_r, pal_fade * 0.88f);
                rgb[1] = lerpf_01_fb(rgb[1], pal_g, pal_fade * 0.88f);
                rgb[2] = lerpf_01_fb(rgb[2], pal_b, pal_fade * 0.88f);
                rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(196.0f, 166.0f, ring_band), pal_fade * 0.84f);
            }

            // -----------------------------------------------------------------
            // Phase F: 内部海露出リード [ID 24] - 深淵濃紺塩水面＋沿岸ブラッシュ氷縁
            // -----------------------------------------------------------------
            if (w_lead > 0.03f) {
                const float depth_lead = clamp01f_01_fb((-elev_bio - 350.0f) / 1000.0f);
                const float brash_ice  = ridged_fbm2d_scalar_04_fb(ix * 6.0f, iy * 6.0f, seed_rdg ^ 0x993041A2U);
                const float edge_ice   = smoothstepf_01_fb(0.10f, 0.65f, 1.0f - w_lead) * smoothstepf_01_fb(0.35f, 0.80f, brash_ice);
                const float slush_rib  = smoothstepf_01_fb(0.72f, 0.95f, brash_ice) * 0.45f;

                float ld_r = lerpf_01_fb(18.0f, 5.0f, depth_lead);
                float ld_g = lerpf_01_fb(58.0f, 16.0f, depth_lead);
                float ld_b = lerpf_01_fb(106.0f, 40.0f, depth_lead);

                const float rim_f = clamp01f_01_fb(std::max(edge_ice, slush_rib));
                ld_r = lerpf_01_fb(ld_r, 118.0f, rim_f * 0.82f);
                ld_g = lerpf_01_fb(ld_g, 186.0f, rim_f * 0.82f);
                ld_b = lerpf_01_fb(ld_b, 214.0f, rim_f * 0.82f);

                const float lead_mix = smoothstepf_01_fb(0.08f, 0.45f, w_lead);
                rgb[0] = lerpf_01_fb(rgb[0], ld_r, lead_mix);
                rgb[1] = lerpf_01_fb(rgb[1], ld_g, lead_mix);
                rgb[2] = lerpf_01_fb(rgb[2], ld_b, lead_mix);
                rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(82.0f, 148.0f, rim_f), lead_mix * 0.92f);
            }

            // -----------------------------------------------------------------
            // Phase G: クライオ水蒸気噴出孔 [ID 25] ＆ 周辺氷晶昇華霜ハロー (閾値 130)
            // -----------------------------------------------------------------
            const float cry_sub = (w_pal < 0.20f) ? (sub_bio + n_grit * 10.0f) : 0.0f;
            if (cry_sub > 130.0f || w_vent > 0.04f) {
                const float halo_w  = clamp01f_01_fb((cry_sub - 130.0f) / 115.0f) * sub_scale * (1.0f - w_lead * 0.65f);
                const float spray   = smoothstepf_01_fb(-0.15f, 0.55f, n_detail * 0.65f + n_fine * 0.35f);
                const float frost_m = clamp01f_01_fb(std::max(halo_w * (0.55f + 0.45f * spray), w_vent));
                const float fr_r    = lerpf_01_fb(164.0f, 226.0f, clamp01f_01_fb(w_vent + 0.45f * spray));
                const float fr_g    = lerpf_01_fb(226.0f, 246.0f, clamp01f_01_fb(w_vent + 0.45f * spray));
                const float fr_b    = lerpf_01_fb(242.0f, 255.0f, clamp01f_01_fb(w_vent + 0.45f * spray));
                rgb[0] = lerpf_01_fb(rgb[0], fr_r, frost_m * 0.88f);
                rgb[1] = lerpf_01_fb(rgb[1], fr_g, frost_m * 0.88f);
                rgb[2] = lerpf_01_fb(rgb[2], fr_b, frost_m * 0.88f);
                rough_val = lerpf_01_fb(rough_val, 118.0f, w_vent * 0.80f);
            }

            if (volc_bio > 235.0f && w_vent > 0.25f) {
                const float v_t = clamp01f_01_fb((volc_bio - 235.0f) / 20.0f) * w_vent * 0.25f;
                rgb[0] = lerpf_01_fb(rgb[0], 110.0f, v_t);
                rgb[1] = lerpf_01_fb(rgb[1], 216.0f, v_t);
                rgb[2] = lerpf_01_fb(rgb[2], 246.0f, v_t);
            }

            // Phase H: Bit 7 放射線励起オーバーレイ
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
// 3. エントリーポイント: execute_europa_albedo_compositor_oddq_06_fb
// ----------------------------------------------------------------------------

inline CelTexDiagCode execute_europa_albedo_compositor_oddq_06_fb(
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

    const HexGridLayout04FbST layout = make_oddq_hex_grid_layout_04_fb(width, height, tex_w, tex_h);

    run_europa_subpixel_composite_core_06_fb(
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

#endif // B_SYSTEM_FB_06_FB_EUROPA_ALBEDO_COMPOSITOR_HPP
