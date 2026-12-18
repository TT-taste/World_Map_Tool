// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef B_SYSTEM_FB_10_FB_MARTIAN_ALBEDO_COMPOSITOR_HPP
#define B_SYSTEM_FB_10_FB_MARTIAN_ALBEDO_COMPOSITOR_HPP

// ============================================================================
// B_system 天体07 (寒冷乾燥・酸化鉄惑星・火星型) 4K 純粋 Albedo テクスチャ合成 FB:
//   10_FB_martian_albedo_compositor
// 責務:
//   - 単一 WebP 完結 (RGB = 太陽方位非依存の純粋 Albedo + 無方向谷底 AO <= 20%, Alpha = Roughness)
//   - 酸化鉄風成砂丘 [ID 49], ノアキス重爆撃高地 [ID 50], マリネリス地溝崖地層 [ID 51],
//     古代枯渇流出谷・デルタ [ID 52], 塩類蒸発プラヤ [ID 53], 盾状火山パホイホイ溶岩流 [ID 54],
//     露出H2O水氷床 [ID 55], CO2渦巻き極冠 [ID 56] ＋ 枯渇河道網 (液水青色描画完全禁止)
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "01_FB_celestial_texture_compositor.hpp"
#include "04_FB_terran_albedo_compositor.hpp"

// ----------------------------------------------------------------------------
// 1. 動的太陽光PBR向け Martian 純粋 Albedo パレット (Class 07: ID 49..56)
// ----------------------------------------------------------------------------

inline CelTexBiomePaletteST make_martian_albedo_palette_10_fb() noexcept {
    CelTexBiomePaletteST pal = make_default_celestial_texture_palette_01_fb();

    // --- Class 07: Martian (ID 49..56) --- 酸化鉄砂漠・玄武岩・二酸化炭素極冠 AgX 適正 Albedo ---
    assign_palette_slot_01_fb(pal, 49,  104,  54,  38,  166,  86,  52,  204, 120,  76,  230, 206); // Ferric Erg Dunes & Plains
    assign_palette_slot_01_fb(pal, 50,   84,  44,  34,  136,  72,  46,  176,  98,  64,  236, 204); // Noachian Cratered Highlands
    assign_palette_slot_01_fb(pal, 51,   64,  34,  28,  128,  58,  38,  178,  98,  64,  238, 208); // Valles Marineris Rift Chasm
    assign_palette_slot_01_fb(pal, 52,   78,  48,  38,  132,  82,  56,  176, 124,  86,  228, 198); // Ancient Outflow Channels (Dry)
    assign_palette_slot_01_fb(pal, 53,  164, 140, 120,  204, 182, 160,  230, 214, 196,  214, 186); // Evaporite Salt Playa
    assign_palette_slot_01_fb(pal, 54,   54,  36,  34,  104,  54,  40,  156,  84,  56,  232, 196); // Basaltic Shield Volcano
    assign_palette_slot_01_fb(pal, 55,  144, 152, 162,  176, 184, 192,  212, 218, 224,  192, 156); // Basal H2O Ice Sheet
    assign_palette_slot_01_fb(pal, 56,  188, 156, 138,  226, 224, 224,  246, 246, 248,  194, 162); // CO2 Polar Layered Deposits
    return pal;
}

// ----------------------------------------------------------------------------
// 2. 高精細ドメインワープ風成・溶岩・亀裂ストリア補助 (ドット模様回避)
// ----------------------------------------------------------------------------

inline float domain_strata_2d_10_fb(
    float px,
    float py,
    uint32_t seed32
) noexcept {
    const float w1 = fbm2d_01_fb(px * 0.72f, py * 0.72f, seed32 ^ 0x13579BDFU, 2);
    const float w2 = fbm2d_01_fb(px * 0.72f, py * 0.72f, seed32 ^ 0x2468ACE0U, 2);
    const float v1 = ridged_fbm2d_scalar_04_fb(px + 0.55f * w1, py + 0.55f * w2, seed32 ^ 0x9E3779B9U);
    const float v2 = fbm2d_01_fb(px * 1.45f - 0.35f * w2, py * 1.45f + 0.35f * w1, seed32 ^ 0x7F4A7C15U, 2);
    return clamp01f_01_fb(v1 * 0.68f + (0.5f + 0.5f * v2) * 0.32f);
}

// ----------------------------------------------------------------------------
// 3. Martian 4K 純粋 Albedo サブピクセル合成コア (odd-r / odd-q 両対応)
// ----------------------------------------------------------------------------

inline void run_martian_subpixel_composite_core_10_fb(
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
    const float riv_blend   = static_cast<float>(cfg.river_carve_blend_permille) * 0.001f;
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
            float lap_geo   = 0.0f;

            for (int k = 0; k < 3; ++k) {
                const size_t vi = tri_geo.idx[k];
                const float  wk = tri_geo.w[k];
                elev_geo  += wk * static_cast<float>(elevation_m[vi]);
                slope_geo += wk * static_cast<float>(field.slope_permille[vi]);
                lap_geo   += wk * cache[vi].lap;
            }

            const float ix = x_step * layout.noise_x_scale;
            const float iy = y_step * layout.noise_y_scale;

            const float n_macro_x = fbm2d_01_fb(ix * 0.42f, iy * 0.42f, seed_mx, 2);
            const float n_macro_y = fbm2d_01_fb(ix * 0.42f, iy * 0.42f, seed_my, 2);
            const float n_med_x   = fbm2d_01_fb(ix * 1.15f, iy * 1.15f, seed_wx, 2);
            const float n_med_y   = fbm2d_01_fb(ix * 1.15f, iy * 1.15f, seed_wy, 2);

            float dummy_dx = 0.0f, dummy_dy = 0.0f;
            const float n_detail = val_noise2d_grad_01_fb(ix * 4.2f,  iy * 4.2f,  seed_m1, dummy_dx, dummy_dy);
            const float n_grit   = val_noise2d_grad_01_fb(ix * 9.0f,  iy * 9.0f,  seed_m2 ^ 0x517CC1B7U, dummy_dx, dummy_dy);
            const float n_fine   = val_noise2d_grad_01_fb(ix * 18.0f, iy * 18.0f, seed_m2, dummy_dx, dummy_dy);

            // 回転ドメインワープ座標 (直交縞・格子アーティファクトを徹底除去)
            const float rot_x = ix * 0.80f - iy * 0.60f + 0.46f * n_macro_x + 0.16f * n_med_x;
            const float rot_y = ix * 0.60f + iy * 0.80f + 0.46f * n_macro_y + 0.16f * n_med_y;

            // 低〜中周波 0.45 hex ドメインワープ (境界鋸歯ゼロ)
            const float warp_eff = std::max(0.45f, warp_amp * 2.15f);
            const float x_warp   = x_step + warp_eff * step_warp_x * (0.64f * n_macro_x + 0.36f * n_med_x);
            const float y_warp   = y_step + warp_eff * step_warp_y * (0.64f * n_macro_y + 0.36f * n_med_y);
            const HexTriSample01Fb tri_bio = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(x_warp, y_warp, width, height)
                                                 : sample_hex_triangle_01_fb(x_warp, y_warp, width, height);

            float moist_lin = 0.0f;
            float volc_lin  = 0.0f;
            float sub_lin   = 0.0f;
            float w_dunes   = 0.0f;
            float w_high    = 0.0f;
            float w_rift    = 0.0f;
            float w_outflow = 0.0f;
            float w_playa   = 0.0f;
            float w_shield  = 0.0f;
            float w_h2o     = 0.0f;
            float w_co2     = 0.0f;

            for (int k = 0; k < 3; ++k) {
                const size_t  vi  = tri_bio.idx[k];
                const float   wl  = clamp01f_01_fb(tri_bio.w[k]);
                const uint8_t bid = static_cast<uint8_t>(biome_id_array[vi] & CEL_TEX_BIOME_MASK_7BIT);

                moist_lin += wl * static_cast<float>(field.moisture_u8[vi]);
                volc_lin  += wl * static_cast<float>(field.volcanic_u8[vi]);
                sub_lin   += wl * static_cast<float>(field.sublimation_u8[vi]);

                if (bid == 49U) w_dunes += wl;
                else if (bid == 50U) w_high += wl;
                else if (bid == 51U) w_rift += wl;
                else if (bid == 52U) w_outflow += wl;
                else if (bid == 53U) w_playa += wl;
                else if (bid == 54U) w_shield += wl;
                else if (bid == 55U) w_h2o += wl;
                else if (bid == 56U) w_co2 += wl;
            }

            // パレット基底色ブレンド
            const float elev_n = clamp01f_01_fb((elev_geo + 4500.0f) / 14500.0f);
            float base_rgb[3]{0.0f, 0.0f, 0.0f};
            float rough_val = 224.0f;
            {
                float b_r = 0.0f, min_r = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    const float   wk  = clamp01f_01_fb(tri_bio.w[k]);
                    const uint8_t mid = static_cast<uint8_t>(biome_id_array[tri_bio.idx[k]] & CEL_TEX_BIOME_MASK_7BIT);
                    const CelTexBiomeColorEntryST& e = palette.entries[mid];
                    for (int c = 0; c < 3; ++c) {
                        const float col_k = lerpf_01_fb(static_cast<float>(e.midtone_rgb[c]), static_cast<float>(e.highlight_rgb[c]), elev_n * 0.45f);
                        base_rgb[c] += wk * col_k;
                    }
                    b_r   += wk * static_cast<float>(e.base_roughness_u8);
                    min_r += wk * static_cast<float>(e.min_roughness_u8);
                }
                rough_val = lerpf_01_fb(b_r, min_r, elev_n * 0.30f);
            }

            const float cav_neg   = clamp01f_01_fb(-std::tanh(lap_geo * 1.65f));
            const float cavity_ao = 1.0f - cav_neg * std::min(0.20f, 0.12f + 0.08f * micro_str);
            const float grain     = (0.35f * n_detail + 0.40f * n_grit + 0.25f * n_fine) * grain_amp * 0.14f;

            // 高精細・方向非依存 地形パターン群 (マクロ玄武岩砂シート + 大規模風成デューン)
            const float crag_rock  = ridged_fbm2d_scalar_04_fb(rot_x * 3.2f, rot_y * 3.2f, seed_rdg ^ 0x5010A211U);
            const float chip_rock  = ridged_fbm2d_scalar_04_fb(rot_x * 7.5f, rot_y * 7.5f, seed_rdg ^ 0x5091B337U);
            const float dune_wave  = domain_strata_2d_10_fb(rot_x * 1.55f + 0.35f * n_macro_x, rot_y * 0.85f + 0.35f * n_macro_y, seed_m1 ^ 0x49DU);
            const float albedo_mac = fbm2d_01_fb(ix * 0.055f, iy * 0.055f, seed_mx ^ 0x4919U, 3);
            const float dust_v     = clamp01f_01_fb((sub_lin - 15.0f) / 170.0f);

            // 1. 基本基底: [ID 49] 酸化鉄砂丘・マクロ暗黒玄武岩砂シート (シルティス大台地型: 細かい斑点ゼロ)
            const float dark_sheet = smoothstepf_01_fb(0.06f, 0.44f, albedo_mac + 0.14f * (0.5f - dust_v));
            float l_r = lerpf_01_fb(164.0f, 204.0f, 0.48f * dune_wave + 0.34f * dust_v + 0.18f * (0.5f + 0.5f * n_detail));
            float l_g = lerpf_01_fb( 84.0f, 118.0f, 0.48f * dune_wave + 0.34f * dust_v + 0.18f * (0.5f + 0.5f * n_detail));
            float l_b = lerpf_01_fb( 50.0f,  74.0f, 0.48f * dune_wave + 0.34f * dust_v + 0.18f * (0.5f + 0.5f * n_detail));
            l_r = lerpf_01_fb(l_r, 118.0f + 16.0f * dune_wave, dark_sheet * 0.46f);
            l_g = lerpf_01_fb(l_g,  64.0f + 10.0f * dune_wave, dark_sheet * 0.46f);
            l_b = lerpf_01_fb(l_b,  46.0f +  8.0f * dune_wave, dark_sheet * 0.46f);
            float land_rough = lerpf_01_fb(226.0f, 206.0f, dune_wave * (1.0f - dark_sheet * 0.35f));

            // 2. [ID 50] ノアキス古代衝突クレーター高地 (風化玄武岩崖 + 塵溜まりクレーター床)
            if (w_high > 0.02f) {
                const float rock_t  = clamp01f_01_fb(0.45f * crag_rock + 0.35f * chip_rock + 0.20f * (0.5f + 0.5f * n_detail));
                const float rim_hl  = smoothstepf_01_fb(125.0f, 190.0f, sub_lin);
                float h_r = lerpf_01_fb( 88.0f, 166.0f, rock_t);
                float h_g = lerpf_01_fb( 46.0f,  92.0f, rock_t);
                float h_b = lerpf_01_fb( 36.0f,  60.0f, rock_t);
                // 風塵クレーター底・噴出物リップの暖色オーカー
                h_r = lerpf_01_fb(h_r, 184.0f, rim_hl * 0.44f);
                h_g = lerpf_01_fb(h_g, 112.0f, rim_hl * 0.44f);
                h_b = lerpf_01_fb(h_b,  72.0f, rim_hl * 0.44f);

                const float hw = w_high * (1.0f - std::min(1.0f, w_dunes * 0.15f));
                l_r = lerpf_01_fb(l_r, h_r, hw);
                l_g = lerpf_01_fb(l_g, h_g, hw);
                l_b = lerpf_01_fb(l_b, h_b, hw);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(234.0f, 206.0f, rock_t), hw);
            }

            // 3. [ID 54] 玄武岩巨大盾状火山・カルデラ山塊 (黒褐色パホイホイ放射溶岩流)
            if (w_shield > 0.02f || volc_lin > 24.0f) {
                const float lava_flow = domain_strata_2d_10_fb(rot_x * 4.4f, rot_y * 4.4f, seed_rdg ^ 0x5401U);
                const float basalt_n  = clamp01f_01_fb(0.55f * lava_flow + 0.25f * chip_rock + 0.20f * (0.5f + 0.5f * n_fine));
                const float lava_hot  = clamp01f_01_fb((volc_lin - 105.0f) / 145.0f);

                float v_r = lerpf_01_fb( 54.0f, 158.0f, basalt_n * (1.0f - 0.30f * lava_hot));
                float v_g = lerpf_01_fb( 36.0f,  86.0f, basalt_n * (1.0f - 0.30f * lava_hot));
                float v_b = lerpf_01_fb( 34.0f,  60.0f, basalt_n * (1.0f - 0.30f * lava_hot));

                const float s_mix = std::max(w_shield * 0.96f, clamp01f_01_fb((volc_lin - 24.0f) / 110.0f) * 0.58f);
                l_r = lerpf_01_fb(l_r, v_r, s_mix);
                l_g = lerpf_01_fb(l_g, v_g, s_mix);
                l_b = lerpf_01_fb(l_b, v_b, s_mix);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(232.0f, 198.0f, basalt_n), s_mix);
            }

            // 4. [ID 51] マリネリス巨大地溝帯・構造断裂峡谷 (ガリー崩落シュート + 自然な堆積層岩壁)
            if (w_rift > 0.02f) {
                const float chute_v  = ridged_fbm2d_scalar_04_fb(rot_x * 4.6f, rot_y * 4.6f, seed_rdg ^ 0x5119U);
                const float talus_n  = domain_strata_2d_10_fb(rot_x * 2.8f, rot_y * 2.8f, seed_rdg ^ 0x5177U);
                const float strata_v = 0.5f + 0.5f * std::sin((elev_geo + 220.0f * n_med_x + 95.0f * talus_n) * 0.0085f);
                const float cliff_t  = clamp01f_01_fb(0.50f * chute_v + 0.32f * talus_n + 0.18f * strata_v);

                const float k_r = lerpf_01_fb( 64.0f, 154.0f, cliff_t);
                const float k_g = lerpf_01_fb( 36.0f,  86.0f, cliff_t);
                const float k_b = lerpf_01_fb( 30.0f,  58.0f, cliff_t);

                l_r = lerpf_01_fb(l_r, k_r, w_rift * 0.96f);
                l_g = lerpf_01_fb(l_g, k_g, w_rift * 0.96f);
                l_b = lerpf_01_fb(l_b, k_b, w_rift * 0.96f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(238.0f, 212.0f, cliff_t), w_rift * 0.90f);
            }

            // 5. [ID 52] 古代大洪水枯渇水路・流出回廊 (乾いた礫床 + オーカーシルト氾濫原)
            const float out_cov = clamp01f_01_fb(std::max(w_outflow * 0.96f, smoothstepf_01_fb(96.0f, 200.0f, moist_lin) * (1.0f - w_h2o) * 0.70f));
            if (out_cov > 0.02f) {
                const float braid = domain_strata_2d_10_fb(rot_x * 6.4f, rot_y * 6.4f, seed_m2 ^ 0x5211U);
                const float silt  = smoothstepf_01_fb(0.35f, 0.85f, braid);
                const float c_r   = lerpf_01_fb( 78.0f, 174.0f, silt);
                const float c_g   = lerpf_01_fb( 50.0f, 122.0f, silt);
                const float c_b   = lerpf_01_fb( 40.0f,  86.0f, silt);

                l_r = lerpf_01_fb(l_r, c_r, out_cov);
                l_g = lerpf_01_fb(l_g, c_g, out_cov);
                l_b = lerpf_01_fb(l_b, c_b, out_cov);
                land_rough = lerpf_01_fb(land_rough, 218.0f, out_cov * 0.85f);
            }

            // 6. [ID 53] 塩類・硫酸塩蒸発湖底プラヤ (暖アイボリー石膏塩殻 + 乾裂網)
            if (w_playa > 0.02f) {
                const float mud1   = std::abs(fbm2d_01_fb(rot_x * 6.8f, rot_y * 6.8f, seed_m1 ^ 0x5301U, 3));
                const float mud2   = std::abs(fbm2d_01_fb(rot_y * 8.2f, rot_x * 8.2f, seed_m2 ^ 0x5302U, 2));
                const float crack  = 1.0f - smoothstepf_01_fb(0.02f, 0.13f, std::min(mud1, mud2));
                const float salt_t = clamp01f_01_fb(0.45f + 0.35f * n_detail + 0.20f * n_fine);

                float p_r = lerpf_01_fb(196.0f, 232.0f, salt_t);
                float p_g = lerpf_01_fb(176.0f, 214.0f, salt_t);
                float p_b = lerpf_01_fb(154.0f, 196.0f, salt_t);

                p_r = lerpf_01_fb(p_r, 146.0f, crack * 0.62f);
                p_g = lerpf_01_fb(p_g, 118.0f, crack * 0.62f);
                p_b = lerpf_01_fb(p_b,  94.0f, crack * 0.62f);

                l_r = lerpf_01_fb(l_r, p_r, w_playa * 0.96f);
                l_g = lerpf_01_fb(l_g, p_g, w_playa * 0.96f);
                l_b = lerpf_01_fb(l_b, p_b, w_playa * 0.96f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(188.0f, 216.0f, crack), w_playa * 0.85f);
            }

            // 7. [ID 55] 露出H2O基盤水氷床・永久凍土帯 (ダスト混じり灰青氷河モレーン)
            if (w_h2o > 0.02f) {
                const float moraine = domain_strata_2d_10_fb(rot_x * 4.8f, rot_y * 4.8f, seed_m1 ^ 0x5510U);
                const float ice_b   = clamp01f_01_fb(0.40f + 0.35f * (1.0f - moraine) + 0.25f * (0.5f + 0.5f * n_fine));
                float i_r = lerpf_01_fb(154.0f, 206.0f, ice_b);
                float i_g = lerpf_01_fb(158.0f, 212.0f, ice_b);
                float i_b = lerpf_01_fb(166.0f, 218.0f, ice_b);
                // 風成酸化鉄モレーン条線
                i_r = lerpf_01_fb(i_r, 152.0f, moraine * 0.42f);
                i_g = lerpf_01_fb(i_g, 112.0f, moraine * 0.42f);
                i_b = lerpf_01_fb(i_b,  94.0f, moraine * 0.42f);

                l_r = lerpf_01_fb(l_r, i_r, w_h2o * 0.96f);
                l_g = lerpf_01_fb(l_g, i_g, w_h2o * 0.96f);
                l_b = lerpf_01_fb(l_b, i_b, w_h2o * 0.96f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(192.0f, 158.0f, ice_b), w_h2o * 0.85f);
            }

            // 8. [ID 56] 積層CO2ドライアイス極冠・スパイラル氷原 (純白霜 + 赤褐色カズマ螺旋谷壁)
            if (w_co2 > 0.02f) {
                const float trough_dust = smoothstepf_01_fb(210.0f, 120.0f, sub_lin) * 0.65f
                                        + clamp01f_01_fb((slope_geo - 45.0f) / 140.0f) * 0.35f;
                const float snow_v      = clamp01f_01_fb(0.55f + 0.30f * n_detail + 0.15f * n_fine);
                float s_r = lerpf_01_fb(226.0f, 246.0f, snow_v);
                float s_g = lerpf_01_fb(228.0f, 246.0f, snow_v);
                float s_b = lerpf_01_fb(232.0f, 248.0f, snow_v);

                // スパイラル氷谷壁に露出する酸化鉄ダスト層理
                s_r = lerpf_01_fb(s_r, 178.0f, trough_dust * 0.72f);
                s_g = lerpf_01_fb(s_g, 118.0f, trough_dust * 0.72f);
                s_b = lerpf_01_fb(s_b,  88.0f, trough_dust * 0.72f);

                l_r = lerpf_01_fb(l_r, s_r, w_co2 * 0.96f);
                l_g = lerpf_01_fb(l_g, s_g, w_co2 * 0.96f);
                l_b = lerpf_01_fb(l_b, s_b, w_co2 * 0.96f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(166.0f, 198.0f, trough_dust), w_co2 * 0.85f);
            }

            // 9. 枯渇洪水河道DAG エッジ網 (液水青色は完全禁止、乾いた礫谷・赤褐色砂床のみ)
            float riv_cov = 0.0f, bank_cov = 0.0f, valley_cov = 0.0f;
            const float n_rw_x = fbm2d_01_fb(ix * 2.2f, iy * 2.2f, seed_rv1, 2);
            const float n_rw_y = fbm2d_01_fb(ix * 2.2f, iy * 2.2f, seed_rv2, 2);
            const float flat_f = 1.0f - clamp01f_01_fb(slope_geo / 260.0f);
            const float meand_amp = 0.08f + 0.14f * flat_f;
            eval_terran_river_coverage_04_fb(
                x_step + meand_amp * step_warp_x * n_rw_x,
                y_step + meand_amp * step_warp_y * n_rw_y,
                width, height, tri_geo, elevation_m, field, cache, cfg, layout,
                riv_cov, bank_cov, valley_cov
            );
            const float no_polar = 1.0f - clamp01f_01_fb(w_co2 * 1.4f + w_h2o * 0.8f);
            const float dry_riv  = riv_cov * no_polar;
            const float dry_bnk  = bank_cov * no_polar;
            if (dry_bnk > 0.01f) {
                l_r = lerpf_01_fb(l_r, 174.0f, dry_bnk * 0.40f);
                l_g = lerpf_01_fb(l_g, 118.0f, dry_bnk * 0.40f);
                l_b = lerpf_01_fb(l_b,  82.0f, dry_bnk * 0.40f);
            }
            if (dry_riv > 0.02f) {
                const float stream_n = 0.5f + 0.5f * n_grit;
                const float rm       = clamp01f_01_fb(dry_riv * riv_blend * 0.64f);
                l_r = lerpf_01_fb(l_r, lerpf_01_fb( 96.0f, 134.0f, stream_n), rm);
                l_g = lerpf_01_fb(l_g, lerpf_01_fb( 58.0f,  84.0f, stream_n), rm);
                l_b = lerpf_01_fb(l_b, lerpf_01_fb( 44.0f,  62.0f, stream_n), rm);
                land_rough = lerpf_01_fb(land_rough, 224.0f, rm * 0.78f);
                if (dry_riv >= 0.35f) ++out_river_pixels;
            }

            float rgb[3]{
                lerpf_01_fb(base_rgb[0], l_r, 0.92f) * cavity_ao + grain * 0.35f,
                lerpf_01_fb(base_rgb[1], l_g, 0.92f) * cavity_ao + grain * 0.35f,
                lerpf_01_fb(base_rgb[2], l_b, 0.92f) * cavity_ao + grain * 0.35f
            };
            rough_val = lerpf_01_fb(rough_val, land_rough, 0.90f);

            // Bit 7 太陽フレア放射線異常オーバーレイ (Exotic モード)
            float flare_w = 0.0f;
            for (int k = 0; k < 3; ++k) {
                if ((biome_id_array[tri_bio.idx[k]] & BIOME_FLARE_RADIATION_MASK) != 0U) {
                    flare_w += clamp01f_01_fb(tri_bio.w[k]);
                }
            }
            if (flare_w > 0.02f) {
                const float f_mix = flare_w * 0.42f;
                for (int c = 0; c < 3; ++c) rgb[c] = lerpf_01_fb(rgb[c], static_cast<float>(cfg.flare_tint_rgb[c]), f_mix);
                rough_val = lerpf_01_fb(rough_val, static_cast<float>(cfg.flare_roughness_u8), flare_w * 0.50f);
                if (flare_w >= 0.35f) ++out_flare_pixels;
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
// 4. エントリーポイント: execute_martian_albedo_compositor_oddq_10_fb
// ----------------------------------------------------------------------------

inline CelTexDiagCode execute_martian_albedo_compositor_oddq_10_fb(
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
        if (out_report != nullptr) *out_report = report;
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

    run_martian_subpixel_composite_core_10_fb(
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

#endif // B_SYSTEM_FB_10_FB_MARTIAN_ALBEDO_COMPOSITOR_HPP
