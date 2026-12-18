// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef B_SYSTEM_FB_07_FB_TITAN_ALBEDO_COMPOSITOR_HPP
#define B_SYSTEM_FB_07_FB_TITAN_ALBEDO_COMPOSITOR_HPP

// ============================================================================
// B_system 天体04 (Titan 炭化水素流体惑星) 4K 純粋 Albedo テクスチャ合成 FB:
//   07_FB_titan_albedo_compositor
// 責務:
//   - 単一 WebP 完結 (RGB = 太陽方位非依存の純粋 Albedo + 微弱無方向谷底 AO, Alpha = Roughness)
//   - 液体炭化水素海 [ID 28], 樹状メタン河川網 [ID 29], 有機迷路カルスト [ID 30],
//     有機蒸発岩プラヤ同心円リング [ID 31], ザナドゥ地形に沿って迂回するソリン縦砂丘列 [ID 32],
//     ザナドゥ水氷基盤岩高地＆ミスリム山脈 [ID 33], クライオ氷火山アンモニア溶岩ローブ [ID 34]
//   - 水際の白ギザギザ鏡面反射ノイズを抑止するマット海底粗さ＋半透明メタン海面との明瞭な調和
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "01_FB_celestial_texture_compositor.hpp"
#include "04_FB_terran_albedo_compositor.hpp"

// ----------------------------------------------------------------------------
// 1. 動的太陽光PBR向け Titan 純粋 Albedo パレット (Class 04: ID 28..34)
// ----------------------------------------------------------------------------

inline CelTexBiomePaletteST make_titan_albedo_palette_07_fb() noexcept {
    CelTexBiomePaletteST pal = make_default_celestial_texture_palette_01_fb();

    // --- Class 04: Titan (ID 28..34) --- Cassini 質感 + 4K 純粋 Albedo ---
    assign_palette_slot_01_fb(pal, 28,  10,  22,  28,   24,  48,  54,   48,  78,  72,  234, 220); // Liquid Hydrocarbon Sea
    assign_palette_slot_01_fb(pal, 29,  18,  38,  44,   32,  58,  62,   62,  68,  58,   88,  68); // Methane Fluvial Network
    assign_palette_slot_01_fb(pal, 30, 108,  74,  44,  156, 114,  68,  196, 152,  96,  232, 208); // Labyrinth Karst Plateau
    assign_palette_slot_01_fb(pal, 31, 188, 172, 134,  218, 204, 168,  238, 228, 200,  174, 140); // Organic Evaporite Playa
    assign_palette_slot_01_fb(pal, 32,  84,  48,  26,  118,  76,  44,  152, 108,  66,  236, 212); // Tholin Erg Dune Field
    assign_palette_slot_01_fb(pal, 33, 156, 142, 118,  196, 184, 158,  234, 226, 208,  224, 194); // Water Ice Bedrock Highlands
    assign_palette_slot_01_fb(pal, 34,  92, 106, 116,  148, 168, 182,  204, 220, 232,  176, 136); // Cryovolcanic Outflow Plain
    return pal;
}

// ----------------------------------------------------------------------------
// 2. Titan 4K 純粋 Albedo サブピクセル合成コア (odd-r / odd-q 両対応)
// ----------------------------------------------------------------------------

inline void run_titan_subpixel_composite_core_07_fb(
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

    const float relief_div  = std::max(1.0f, static_cast<float>(cfg.relief_scale_m));
    const float sea_level   = static_cast<float>(cfg.sea_level_m);
    const float grain_amp   = static_cast<float>(cfg.biome_noise_amp_permille) * 0.001f * 255.0f;
    const float warp_amp    = static_cast<float>(cfg.subpixel_warp_permille) * 0.001f;
    const float micro_str   = static_cast<float>(cfg.subpixel_micro_relief_permille) * 0.001f;
    const float coast_sharp = clamp01f_01_fb(static_cast<float>(cfg.coastline_sharpness_permille) * 0.001f);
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
                sub_geo   += wk * static_cast<float>(field.sublimation_u8[vi]);
                volc_geo  += wk * static_cast<float>(field.volcanic_u8[vi]);
                gx_geo    += wk * cache[vi].gx;
                gy_geo    += wk * cache[vi].gy_img;
                lap_geo   += wk * cache[vi].lap;
            }

            const float ix = x_step * layout.noise_x_scale;
            const float iy = y_step * layout.noise_y_scale;

            const float n_macro_x = fbm2d_01_fb(ix * 0.45f, iy * 0.45f, seed_mx, 2);
            const float n_macro_y = fbm2d_01_fb(ix * 0.45f, iy * 0.45f, seed_my, 2);
            const float n_med_x   = fbm2d_01_fb(ix * 1.35f, iy * 1.35f, seed_wx, 2);
            const float n_med_y   = fbm2d_01_fb(ix * 1.35f, iy * 1.35f, seed_wy, 2);

            float dummy_dx = 0.0f, dummy_dy = 0.0f;
            const float n_detail = val_noise2d_grad_01_fb(ix * 4.5f,  iy * 4.5f,  seed_m1, dummy_dx, dummy_dy);
            const float n_grit   = val_noise2d_grad_01_fb(ix * 9.0f,  iy * 9.0f,  seed_m2 ^ 0x517CC1B7U, dummy_dx, dummy_dy);
            const float n_fine   = val_noise2d_grad_01_fb(ix * 18.0f, iy * 18.0f, seed_m2, dummy_dx, dummy_dy);

            // 低〜中周波のみの滑らかな境界ワープ (鋸歯トゲ防止)
            const float warp_eff = warp_amp * 0.62f;
            const float x_warp   = x_step + warp_eff * step_warp_x * (0.60f * n_macro_x + 0.40f * n_med_x);
            const float y_warp   = y_step + warp_eff * step_warp_y * (0.60f * n_macro_y + 0.40f * n_med_y);
            const HexTriSample01Fb tri_bio = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(x_warp, y_warp, width, height)
                                                 : sample_hex_triangle_01_fb(x_warp, y_warp, width, height);

            float bw[3]{};
            float bw_sum = 0.0f;
            for (int k = 0; k < 3; ++k) {
                const float wk    = clamp01f_01_fb(tri_bio.w[k]);
                const float sharp = std::pow(wk, 1.50f);
                bw[k]  = sharp;
                bw_sum += sharp;
            }
            if (bw_sum > 1.0e-6f) {
                const float inv_s = 1.0f / bw_sum;
                bw[0] *= inv_s; bw[1] *= inv_s; bw[2] *= inv_s;
            } else {
                bw[0] = tri_bio.w[0]; bw[1] = tri_bio.w[1]; bw[2] = tri_bio.w[2];
            }

            float sub_bio  = 0.0f;
            float w_sea    = 0.0f;
            float w_karst  = 0.0f;
            float w_playa  = 0.0f;
            float w_dunes  = 0.0f;
            float w_xanadu = 0.0f;
            float w_cryo   = 0.0f;
            for (int k = 0; k < 3; ++k) {
                const size_t  vi  = tri_bio.idx[k];
                const uint8_t bid = static_cast<uint8_t>(biome_id_array[vi] & CEL_TEX_BIOME_MASK_7BIT);
                sub_bio += bw[k] * static_cast<float>(field.sublimation_u8[vi]);
                if (bid == 28U) w_sea += bw[k];
                else if (bid == 30U) w_karst += bw[k];
                else if (bid == 31U) w_playa += bw[k];
                else if (bid == 32U || bid == 29U) w_dunes += bw[k];
                else if (bid == 33U) w_xanadu += bw[k];
                else if (bid == 34U) w_cryo += bw[k];
            }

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
                for (int c = 0; c < 3; ++c) {
                    out_base[c] = lerpf_01_fb(m_rgb[c], h_rgb[c], elev_n * 0.48f);
                }
                if (is_ocean_pass) {
                    const float depth_r = 224.0f + clamp01f_01_fb(-rel_elev / relief_div) * 18.0f;
                    out_rough = std::max(b_r, depth_r);
                } else {
                    out_rough = lerpf_01_fb(b_r, min_r, elev_n * 0.25f);
                }
            };

            // 有機的海岸線ドメインワープ (フィヨルド・メイダ島弧のシャープな輪郭)
            const float cw_x = x_step + 0.26f * step_warp_x * (0.58f * n_med_x + 0.42f * n_detail);
            const float cw_y = y_step + 0.26f * step_warp_y * (0.58f * n_med_y + 0.42f * n_grit);
            const HexTriSample01Fb tri_cw = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(cw_x, cw_y, width, height)
                                                 : sample_hex_triangle_01_fb(cw_x, cw_y, width, height);
            const float elev_cw = tri_cw.w[0] * static_cast<float>(elevation_m[tri_cw.idx[0]])
                                + tri_cw.w[1] * static_cast<float>(elevation_m[tri_cw.idx[1]])
                                + tri_cw.w[2] * static_cast<float>(elevation_m[tri_cw.idx[2]]);
            const float rel_coast_base = lerpf_01_fb(rel_elev, elev_cw - sea_level, 0.55f);
            const float gentle_coast   = std::max(0.45f, clamp01f_01_fb(1.0f - slope_geo * 0.0014f));
            const float coast_elev     = rel_coast_base + (0.58f * n_med_x + 0.42f * n_detail) * (24.0f * gentle_coast);

            const float grad_mag_px = std::sqrt(gx_geo * gx_geo + gy_geo * gy_geo) * m_per_px;
            const float aa_m        = std::max(6.0f, grad_mag_px * 0.56f * (1.20f - 0.65f * coast_sharp));
            const float land_alpha  = smoothstepf_01_fb(-aa_m, +aa_m, coast_elev);

            const float land_elev_n  = clamp01f_01_fb(std::max(0.0f, rel_elev) / 2200.0f);
            const float depth_atten  = std::exp(std::min(0.0f, rel_elev) / 420.0f);
            const float ocean_elev_n = lerpf_01_fb(0.04f, 0.94f, depth_atten);

            float base_rgb[3]{};
            float rough_val = 224.0f;
            if (land_alpha >= 0.999f) {
                blend_subset_colors(true, true, land_elev_n, base_rgb, rough_val, false);
            } else if (land_alpha <= 0.001f) {
                blend_subset_colors(true, false, ocean_elev_n, base_rgb, rough_val, true);
            } else {
                float l_base[3]{}, l_rough = 210.0f;
                float o_base[3]{}, o_rough = 228.0f;
                blend_subset_colors(true, true, land_elev_n, l_base, l_rough, false);
                blend_subset_colors(true, false, ocean_elev_n, o_base, o_rough, true);
                for (int c = 0; c < 3; ++c) {
                    base_rgb[c] = lerpf_01_fb(o_base[c], l_base[c], land_alpha);
                }
                rough_val = lerpf_01_fb(o_rough, l_rough, land_alpha);
            }

            // 等方性 Cavity AO のみ (特定光源方向の疑似陰影ゼロ, 最大 18%)
            const float cav_neg   = clamp01f_01_fb(-std::tanh(lap_geo * 1.65f));
            const float cavity_ao = 1.0f - cav_neg * std::min(0.18f, 0.11f + 0.07f * micro_str);
            float rgb[3]{
                base_rgb[0] * cavity_ao,
                base_rgb[1] * cavity_ao,
                base_rgb[2] * cavity_ao
            };

            const float grain = (0.35f * n_detail + 0.40f * n_grit + 0.25f * n_fine) * grain_amp * 0.18f;
            rgb[0] += grain; rgb[1] += grain; rgb[2] += grain;

            const float grad_hex_dz = std::sqrt(gx_geo * gx_geo + gy_geo * gy_geo)
                                    * (static_cast<float>(CEL_TEX_GRAD_SCALE_DIV) * 0.5f);

            // -----------------------------------------------------------------
            // Phase A: 液体炭化水素海 [ID 28] - 石油ブルー深海 -> エタン浅瀬テラス -> 蒸発塩岸縁
            // -----------------------------------------------------------------
            const float sub_water_w = 1.0f - land_alpha;
            if (sub_water_w > 0.02f || w_sea > 0.04f) {
                const float sea_w    = std::max(sub_water_w, w_sea * (1.0f - land_alpha * 0.85f));
                const float depth_m  = std::max(0.0f, -rel_elev) + 28.0f * (0.6f * n_med_x + 0.4f * n_detail);
                const float tier     = 0.33f * (
                    smoothstepf_01_fb(24.0f,  75.0f, depth_m) +
                    smoothstepf_01_fb(135.0f, 220.0f, depth_m) +
                    smoothstepf_01_fb(340.0f, 520.0f, depth_m)
                );
                const float silt_n = fbm2d_01_fb(ix * 2.6f, iy * 2.6f, seed_m1 ^ 0x41B29C01U, 3);
                float sr = lerpf_01_fb(62.0f, 10.0f, tier) + silt_n * 8.0f;
                float sg = lerpf_01_fb(88.0f, 22.0f, tier) + silt_n * 10.0f;
                float sb = lerpf_01_fb(76.0f, 29.0f, tier) + silt_n * 8.0f;

                // 水深 -45m..-2m の浅瀬有機シルト堆積＋薄い蒸発塩縁取り
                const float shoal_w = smoothstepf_01_fb(-65.0f, -2.0f, coast_elev);
                sr = lerpf_01_fb(sr, 128.0f, shoal_w * 0.38f);
                sg = lerpf_01_fb(sg, 134.0f, shoal_w * 0.38f);
                sb = lerpf_01_fb(sb, 104.0f, shoal_w * 0.38f);

                rgb[0] = lerpf_01_fb(rgb[0], sr, sea_w * 0.85f);
                rgb[1] = lerpf_01_fb(rgb[1], sg, sea_w * 0.85f);
                rgb[2] = lerpf_01_fb(rgb[2], sb, sea_w * 0.85f);
                rough_val = lerpf_01_fb(rough_val, std::max(rough_val, 226.0f), sea_w * 0.90f);
            }

            if (land_alpha > 0.02f) {
                // -------------------------------------------------------------
                // Phase B: ソリン有機物砂丘列 [ID 32] - 広波長・風向流線ワープ砂丘 (段ボール・布地縞を根絶)
                // -------------------------------------------------------------
                if (w_dunes > 0.03f) {
                    const float bend_y    = std::clamp(-gy_geo * 0.022f, -0.85f, 0.85f);
                    const float wind_sway = fbm2d_01_fb(ix * 0.16f, iy * 0.16f, seed_mx ^ 0x51A3U, 2) * 1.90f;
                    const float dune_u    = ix * 0.24f + n_macro_x * 0.55f;
                    const float dune_v    = iy * 0.68f + n_macro_y * 1.15f + bend_y * 2.4f + wind_sway + n_med_x * 0.28f;
                    const float crest_raw = 0.5f + 0.5f * std::sin(dune_v * 3.14159f + fbm2d_01_fb(dune_u, iy * 0.42f, seed_m1, 2) * 2.2f);
                    const float crest_sh  = std::pow(clamp01f_01_fb(crest_raw), 1.15f);
                    const float streak_v  = fbm2d_01_fb(dune_u * 1.35f, iy * 0.55f, seed_m2 ^ 0x39A4F102U, 3);
                    const float dune_mix  = smoothstepf_01_fb(0.18f, 0.86f, crest_sh * 0.62f + streak_v * 0.38f + n_detail * 0.12f);

                    float d_r = lerpf_01_fb(148.0f, 84.0f, dune_mix);
                    float d_g = lerpf_01_fb(102.0f, 50.0f, dune_mix);
                    float d_b = lerpf_01_fb(62.0f,  28.0f, dune_mix);

                    const float ripple = 0.5f * n_grit + 0.5f * n_fine;
                    d_r += ripple * 7.5f;
                    d_g += ripple * 5.5f;
                    d_b += ripple * 3.5f;

                    const float dm_w = w_dunes * land_alpha * 0.90f;
                    rgb[0] = lerpf_01_fb(rgb[0], d_r, dm_w);
                    rgb[1] = lerpf_01_fb(rgb[1], d_g, dm_w);
                    rgb[2] = lerpf_01_fb(rgb[2], d_b, dm_w);
                    rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(226.0f, 238.0f, dune_mix), dm_w * 0.85f);
                }

                // -------------------------------------------------------------
                // Phase C: 有機迷路カルスト台地 [ID 30] - 鮮明なシクン迷路スロット峡谷網
                // -------------------------------------------------------------
                if (w_karst > 0.03f) {
                    const float canyon_a = ridged_fbm2d_scalar_04_fb(ix * 2.4f + n_macro_x * 0.45f, iy * 2.4f + n_macro_y * 0.45f, seed_rdg ^ 0x628A41D3U);
                    const float canyon_b = ridged_fbm2d_scalar_04_fb((ix - iy * 0.62f) * 3.1f, (iy + ix * 0.62f) * 3.1f, seed_rdg ^ 0x19C73E5BU);
                    const float maze_cut = std::max(
                        smoothstepf_01_fb(0.52f, 0.84f, canyon_a),
                        smoothstepf_01_fb(0.56f, 0.86f, canyon_b) * 0.90f
                    );
                    const float sub_inc  = clamp01f_01_fb((sub_geo - 24.0f) / 216.0f);
                    const float slot_w   = clamp01f_01_fb(std::max(maze_cut * 0.88f, sub_inc * 0.62f));
                    const float rim_hl   = clamp01f_01_fb(4.0f * maze_cut * (1.0f - maze_cut));
                    const float mesa_t   = clamp01f_01_fb(0.44f + 0.36f * n_detail + 0.20f * n_grit);

                    float k_r = lerpf_01_fb(168.0f, 214.0f, mesa_t);
                    float k_g = lerpf_01_fb(126.0f, 168.0f, mesa_t);
                    float k_b = lerpf_01_fb(76.0f,  108.0f, mesa_t);

                    k_r = lerpf_01_fb(k_r, 234.0f, rim_hl * 0.46f);
                    k_g = lerpf_01_fb(k_g, 204.0f, rim_hl * 0.46f);
                    k_b = lerpf_01_fb(k_b, 156.0f, rim_hl * 0.46f);

                    k_r = lerpf_01_fb(k_r, 56.0f, slot_w * 0.88f);
                    k_g = lerpf_01_fb(k_g, 36.0f, slot_w * 0.88f);
                    k_b = lerpf_01_fb(k_b, 20.0f, slot_w * 0.88f);

                    const float km_w = smoothstepf_01_fb(0.06f, 0.78f, w_karst) * land_alpha * 0.90f;
                    rgb[0] = lerpf_01_fb(rgb[0], k_r, km_w);
                    rgb[1] = lerpf_01_fb(rgb[1], k_g, km_w);
                    rgb[2] = lerpf_01_fb(rgb[2], k_b, km_w);
                    rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(214.0f, 238.0f, slot_w), km_w * 0.88f);
                }

                // -------------------------------------------------------------
                // Phase D: 有機蒸発岩プラヤ [ID 31] - オンタリオ湖岸型 滑らか連続ランプ＋バスタブ塩殻リング
                // -------------------------------------------------------------
                if (w_playa > 0.02f || sub_bio > 106.0f) {
                    const float pan_u     = clamp01f_01_fb((sub_bio - 128.0f) / 122.0f + 0.03f * n_detail);
                    const float ring_wave = 0.5f + 0.5f * std::sin(pan_u * 26.0f + n_med_x * 1.2f);
                    const float crack_n   = smoothstepf_01_fb(0.72f, 0.95f, ridged_fbm2d_scalar_04_fb(ix * 6.5f, iy * 6.5f, seed_rdg ^ 0xA821F03BU));
                    const float salt_core = smoothstepf_01_fb(0.24f, 0.78f, pan_u);
                    const float outer_rim = smoothstepf_01_fb(0.02f, 0.24f, pan_u) * (1.0f - smoothstepf_01_fb(0.24f, 0.45f, pan_u));
                    const float evap_t    = clamp01f_01_fb(0.30f + 0.40f * salt_core + 0.24f * ring_wave + 0.06f * n_grit);

                    float p_r = lerpf_01_fb(182.0f, 240.0f, evap_t);
                    float p_g = lerpf_01_fb(162.0f, 232.0f, evap_t);
                    float p_b = lerpf_01_fb(120.0f, 204.0f, evap_t);

                    p_r = lerpf_01_fb(p_r, 152.0f, outer_rim * 0.48f);
                    p_g = lerpf_01_fb(p_g, 118.0f, outer_rim * 0.48f);
                    p_b = lerpf_01_fb(p_b,  78.0f, outer_rim * 0.48f);

                    p_r = lerpf_01_fb(p_r, 154.0f, crack_n * 0.42f);
                    p_g = lerpf_01_fb(p_g, 134.0f, crack_n * 0.42f);
                    p_b = lerpf_01_fb(p_b,  98.0f, crack_n * 0.42f);

                    const float pm_w = smoothstepf_01_fb(106.0f, 138.0f, sub_bio) * smoothstepf_01_fb(0.02f, 0.35f, w_playa) * land_alpha * 0.94f;
                    rgb[0] = lerpf_01_fb(rgb[0], p_r, pm_w);
                    rgb[1] = lerpf_01_fb(rgb[1], p_g, pm_w);
                    rgb[2] = lerpf_01_fb(rgb[2], p_b, pm_w);
                    rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(172.0f, 138.0f, salt_core), pm_w * 0.85f);
                }

                // -------------------------------------------------------------
                // Phase E: 水氷基盤岩高地・ザナドゥ大陸 [ID 33] - 構造断層崖＋岩脈コントラスト＋霜尾根
                // -------------------------------------------------------------
                if (w_xanadu > 0.03f) {
                    const float strata_n  = fbm2d_01_fb(ix * 2.4f, iy * 2.4f, seed_m1 ^ 0x2299C011U, 3);
                    const float frac_a    = ridged_fbm2d_scalar_04_fb(ix * 3.4f, iy * 3.4f, seed_rdg ^ 0x5C3B9104U);
                    const float frac_b    = ridged_fbm2d_scalar_04_fb(ix * 6.8f, iy * 6.8f, seed_rdg ^ 0x89F21A7CU);
                    const float fault_w   = smoothstepf_01_fb(0.56f, 0.88f, frac_a);
                    const float strata    = 0.5f + 0.5f * std::sin((elev_geo + 145.0f * strata_n) * 0.034f);
                    const float cliff_w   = smoothstepf_01_fb(48.0f, 210.0f, grad_hex_dz);
                    const float crest_w   = smoothstepf_01_fb(1220.0f, 2050.0f, elev_geo);

                    const float rock_t = clamp01f_01_fb(0.36f + 0.34f * strata_n + 0.20f * strata + 0.10f * n_grit);
                    float x_r = lerpf_01_fb(156.0f, 218.0f, rock_t);
                    float x_g = lerpf_01_fb(142.0f, 208.0f, rock_t);
                    float x_b = lerpf_01_fb(116.0f, 182.0f, rock_t);

                    // 急崖＆断層破砕脈 (明瞭な岩脈の刻み)
                    const float dark_f = clamp01f_01_fb(0.24f + 0.50f * frac_b + 0.26f * n_fine);
                    const float scarp  = clamp01f_01_fb(std::max(cliff_w * 0.88f, fault_w * 0.62f));
                    x_r = lerpf_01_fb(x_r, lerpf_01_fb(86.0f,  138.0f, dark_f), scarp * 0.86f);
                    x_g = lerpf_01_fb(x_g, lerpf_01_fb(72.0f,  122.0f, dark_f), scarp * 0.86f);
                    x_b = lerpf_01_fb(x_b, lerpf_01_fb(56.0f,   98.0f, dark_f), scarp * 0.86f);

                    const float frost_g = smoothstepf_01_fb(0.40f, 0.82f, frac_a * 0.7f + 0.3f * n_fine);
                    x_r = lerpf_01_fb(x_r, 238.0f, crest_w * (0.48f + 0.45f * frost_g));
                    x_g = lerpf_01_fb(x_g, 236.0f, crest_w * (0.48f + 0.45f * frost_g));
                    x_b = lerpf_01_fb(x_b, 232.0f, crest_w * (0.48f + 0.45f * frost_g));

                    const float xm_w = w_xanadu * land_alpha * 0.90f;
                    rgb[0] = lerpf_01_fb(rgb[0], x_r, xm_w);
                    rgb[1] = lerpf_01_fb(rgb[1], x_g, xm_w);
                    rgb[2] = lerpf_01_fb(rgb[2], x_b, xm_w);
                    rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(222.0f, 186.0f, crest_w), xm_w * 0.85f);
                }

                // -------------------------------------------------------------
                // Phase F: クライオ氷火山溶岩原 [ID 34] - ソトラ・パテラ型カルデラ＋分岐アンモニア溶岩流
                // -------------------------------------------------------------
                if (w_cryo > 0.03f) {
                    const float flow_lobe = ridged_fbm2d_scalar_04_fb(ix * 4.2f + n_macro_x * 0.5f, iy * 4.2f + n_macro_y * 0.5f, seed_rdg ^ 0x8F41C2B9U);
                    const float rim_fl    = smoothstepf_01_fb(0.52f, 0.88f, flow_lobe);
                    const float volc_norm = clamp01f_01_fb((volc_geo - 115.0f) / 135.0f);
                    const float cald_pit  = smoothstepf_01_fb(0.76f, 0.95f, volc_norm)
                                          * (1.0f - smoothstepf_01_fb(1150.0f, 1650.0f, elev_geo) * 0.60f);
                    const float icy_sheen = clamp01f_01_fb(0.28f + 0.48f * flow_lobe + 0.24f * n_grit);

                    float c_r = lerpf_01_fb(76.0f, 194.0f, icy_sheen);
                    float c_g = lerpf_01_fb(94.0f, 214.0f, icy_sheen);
                    float c_b = lerpf_01_fb(108.0f, 228.0f, icy_sheen);

                    c_r = lerpf_01_fb(c_r, 224.0f, rim_fl * 0.35f);
                    c_g = lerpf_01_fb(c_g, 236.0f, rim_fl * 0.35f);
                    c_b = lerpf_01_fb(c_b, 244.0f, rim_fl * 0.35f);

                    c_r = lerpf_01_fb(c_r, 42.0f, cald_pit * 0.84f);
                    c_g = lerpf_01_fb(c_g, 50.0f, cald_pit * 0.84f);
                    c_b = lerpf_01_fb(c_b, 60.0f, cald_pit * 0.84f);

                    const float cm_w = smoothstepf_01_fb(0.06f, 0.48f, w_cryo) * land_alpha * 0.92f;
                    rgb[0] = lerpf_01_fb(rgb[0], c_r, cm_w);
                    rgb[1] = lerpf_01_fb(rgb[1], c_g, cm_w);
                    rgb[2] = lerpf_01_fb(rgb[2], c_b, cm_w);
                    rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(176.0f, 132.0f, icy_sheen), cm_w * 0.88f);
                }
            }

            // Phase G: マット波打ち際リム (水際ギザギザ鏡面反射ノイズの完全抑止)
            const float shore_rim = 4.0f * land_alpha * (1.0f - land_alpha);
            if (shore_rim > 0.01f) {
                const float ink = 1.0f - shore_rim * 0.16f;
                rgb[0] *= ink;
                rgb[1] *= ink;
                rgb[2] *= ink;
                rough_val = lerpf_01_fb(rough_val, std::max(rough_val, 228.0f), shore_rim);
            }

            // Phase H: 流量連動可変幅蛇行メタン河川網 [ID 29] (毛羽立ちゼロ・滑らか峡谷＋青黒流路)
            const float flat_f    = clamp01f_01_fb(1.0f - slope_geo * 0.0022f);
            const float meand_amp = 0.08f + 0.15f * flat_f;
            const float n_rv_x    = fbm2d_01_fb(ix * 0.85f, iy * 0.85f, seed_rv1, 2);
            const float n_rv_y    = fbm2d_01_fb(ix * 0.85f, iy * 0.85f, seed_rv2, 2);
            const float rx_w      = x_step + meand_amp * step_warp_x * n_rv_x;
            const float ry_w      = y_step + meand_amp * step_warp_y * n_rv_y;
            const HexTriSample01Fb tri_riv = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(rx_w, ry_w, width, height)
                                                 : sample_hex_triangle_01_fb(rx_w, ry_w, width, height);

            float riv_cov = 0.0f, bank_cov = 0.0f, valley_cov = 0.0f;
            eval_terran_river_coverage_04_fb(
                rx_w, ry_w, width, height, tri_riv, elevation_m, field, cache, cfg,
                layout, riv_cov, bank_cov, valley_cov
            );
            if (valley_cov > 0.001f || bank_cov > 0.001f || riv_cov > 0.001f) {
                const float mouth_fade = clamp01f_01_fb(land_alpha * 1.15f);
                const float valley_mix = valley_cov * mouth_fade * 0.24f;
                if (valley_mix > 0.001f) {
                    rgb[0] = lerpf_01_fb(rgb[0], rgb[0] * 0.76f + 16.0f, valley_mix);
                    rgb[1] = lerpf_01_fb(rgb[1], rgb[1] * 0.76f + 14.0f, valley_mix);
                    rgb[2] = lerpf_01_fb(rgb[2], rgb[2] * 0.78f + 12.0f, valley_mix);
                }
                const float bank_mix = bank_cov * mouth_fade * 0.52f;
                if (bank_mix > 0.001f) {
                    // 湿潤炭化水素衝積バンク (針金黒線感を払拭する自然な河岸グラデーション)
                    rgb[0] = lerpf_01_fb(rgb[0], 68.0f, bank_mix);
                    rgb[1] = lerpf_01_fb(rgb[1], 56.0f, bank_mix);
                    rgb[2] = lerpf_01_fb(rgb[2], 42.0f, bank_mix);
                    rough_val = lerpf_01_fb(rough_val, 148.0f, bank_mix);
                }
                const float water_mix = riv_cov * mouth_fade * riv_blend;
                if (water_mix > 0.001f) {
                    const float core = clamp01f_01_fb(std::pow(riv_cov, 1.35f));
                    const float w_r = lerpf_01_fb(36.0f, 16.0f, core);
                    const float w_g = lerpf_01_fb(68.0f, 44.0f, core);
                    const float w_b = lerpf_01_fb(72.0f, 52.0f, core);
                    rgb[0] = lerpf_01_fb(rgb[0], w_r, water_mix);
                    rgb[1] = lerpf_01_fb(rgb[1], w_g, water_mix);
                    rgb[2] = lerpf_01_fb(rgb[2], w_b, water_mix);
                    const float riv_r = std::clamp(static_cast<float>(cfg.river_roughness_u8), 52.0f, 82.0f);
                    rough_val = lerpf_01_fb(rough_val, riv_r, water_mix);
                    if (riv_cov * mouth_fade >= 0.35f) {
                        ++out_river_pixels;
                    }
                }
            }

            // Phase I: Bit 7 放射線励起オーバーレイ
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
// 3. エントリーポイント: execute_titan_albedo_compositor_oddq_07_fb
// ----------------------------------------------------------------------------

inline CelTexDiagCode execute_titan_albedo_compositor_oddq_07_fb(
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

    run_titan_subpixel_composite_core_07_fb(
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

#endif // B_SYSTEM_FB_07_FB_TITAN_ALBEDO_COMPOSITOR_HPP
