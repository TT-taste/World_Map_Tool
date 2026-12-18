// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef B_SYSTEM_FB_11_FB_MERCURIAN_ALBEDO_COMPOSITOR_HPP
#define B_SYSTEM_FB_11_FB_MERCURIAN_ALBEDO_COMPOSITOR_HPP

// ============================================================================
// B_system 天体08 (不毛岩石・無大気衝突惑星・月/水星型) 4K 純粋 Albedo テクスチャ合成 FB:
//   11_FB_mercurian_albedo_compositor
// 責務:
//   - 単一 WebP 完結 (RGB = 太陽方位非依存の純粋 Albedo + 無方向谷底 AO <= 20%, Alpha = Roughness)
//   - 衝突粉砕レゴリス玄武岩海 [ID 57], 斜長岩古代高地 [ID 58], 多重リング溶融盆地底 [ID 59],
//     コペルニクス放射条エジェクタ [ID 60], スラスト収縮断崖ルペス [ID 61],
//     昇華陥没ホロウ群・火砕噴出原 [ID 62], 極域永久影コールドトラップ水氷 [ID 63]
//   - 無大気岩石惑星のため液水河川描画は完全ゼロ
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "01_FB_celestial_texture_compositor.hpp"
#include "04_FB_terran_albedo_compositor.hpp"

// ----------------------------------------------------------------------------
// 1. 動的太陽光PBR向け Mercurian 純粋 Albedo パレット (Class 08: ID 57..63)
// ----------------------------------------------------------------------------

inline CelTexBiomePaletteST make_mercurian_albedo_palette_11_fb() noexcept {
    CelTexBiomePaletteST pal = make_default_celestial_texture_palette_01_fb();

    // --- Class 08: Mercurian (ID 57..63) --- 月・水星 AgX 適正モノクロ〜鉱物ピュア Albedo ---
    assign_palette_slot_01_fb(pal, 57,   42,  44,  50,   64,  66,  74,   92,  94, 102,  234, 214); // Mare Basalt Regolith Plains
    assign_palette_slot_01_fb(pal, 58,  112, 110, 108,  156, 154, 150,  196, 194, 190,  238, 210); // Anorthositic Highlands (Terra)
    assign_palette_slot_01_fb(pal, 59,   48,  50,  56,   72,  74,  82,  106, 108, 118,  208, 182); // Multi-ring Impact Basin Floor
    assign_palette_slot_01_fb(pal, 60,  166, 166, 168,  208, 208, 210,  242, 242, 244,  218, 188); // Ray System Ejecta & Rim
    assign_palette_slot_01_fb(pal, 61,   88,  86,  90,  136, 134, 138,  178, 176, 180,  236, 204); // Lobate Thrust Scarp (Rupes)
    assign_palette_slot_01_fb(pal, 62,  134, 178, 194,  188, 224, 238,  228, 246, 252,  198, 164); // Sublimation Hollows & Pyroclastics
    assign_palette_slot_01_fb(pal, 63,  176, 206, 224,  214, 236, 246,  238, 250, 255,  176, 142); // Polar Cold Trap Water Ice
    return pal;
}

// ----------------------------------------------------------------------------
// 2. 高精細ドメインワープ破砕レゴリス・ホロウ組織 (均一ドットなし)
// ----------------------------------------------------------------------------

inline float domain_regolith_2d_11_fb(
    float px,
    float py,
    uint32_t seed32
) noexcept {
    const float w1 = fbm2d_01_fb(px * 0.75f, py * 0.75f, seed32 ^ 0x13579BDFU, 2);
    const float w2 = fbm2d_01_fb(px * 0.75f, py * 0.75f, seed32 ^ 0x2468ACE0U, 2);
    const float v1 = ridged_fbm2d_scalar_04_fb(px + 0.52f * w1, py + 0.52f * w2, seed32 ^ 0x9E3779B9U);
    const float v2 = fbm2d_01_fb(px * 1.48f - 0.34f * w2, py * 1.48f + 0.34f * w1, seed32 ^ 0x7F4A7C15U, 2);
    return clamp01f_01_fb(v1 * 0.62f + (0.5f + 0.5f * v2) * 0.38f);
}

// ----------------------------------------------------------------------------
// 3. Mercurian 4K 純粋 Albedo サブピクセル合成コア (odd-r / odd-q 両対応)
// ----------------------------------------------------------------------------

inline void run_mercurian_subpixel_composite_core_11_fb(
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

            float elev_geo = 0.0f;
            float gx_geo   = 0.0f;
            float gy_geo   = 0.0f;
            float lap_geo  = 0.0f;

            for (int k = 0; k < 3; ++k) {
                const size_t vi = tri_geo.idx[k];
                const float  wk = tri_geo.w[k];
                elev_geo += wk * static_cast<float>(elevation_m[vi]);
                gx_geo   += wk * cache[vi].gx;
                gy_geo   += wk * cache[vi].gy_img;
                lap_geo  += wk * cache[vi].lap;
            }

            const float ix = x_step * layout.noise_x_scale;
            const float iy = y_step * layout.noise_y_scale;

            const float n_macro_x = fbm2d_01_fb(ix * 0.42f, iy * 0.42f, seed_mx, 2);
            const float n_macro_y = fbm2d_01_fb(ix * 0.42f, iy * 0.42f, seed_my, 2);
            const float n_med_x   = fbm2d_01_fb(ix * 1.15f, iy * 1.15f, seed_wx, 2);
            const float n_med_y   = fbm2d_01_fb(ix * 1.15f, iy * 1.15f, seed_wy, 2);

            float dummy_dx = 0.0f, dummy_dy = 0.0f;
            const float n_detail = val_noise2d_grad_01_fb(ix * 4.2f,  iy * 4.2f,  seed_m1, dummy_dx, dummy_dy);
            const float n_grit   = val_noise2d_grad_01_fb(ix * 9.5f,  iy * 9.5f,  seed_m2 ^ 0x517CC1B7U, dummy_dx, dummy_dy);
            const float n_fine   = val_noise2d_grad_01_fb(ix * 18.0f, iy * 18.0f, seed_m2, dummy_dx, dummy_dy);

            const float rot_x = ix * 0.80f - iy * 0.60f + 0.46f * n_macro_x + 0.16f * n_med_x;
            const float rot_y = ix * 0.60f + iy * 0.80f + 0.46f * n_macro_y + 0.16f * n_med_y;

            // 低〜中周波 0.45 hex ドメインワープ (六角境界鋸歯なし)
            const float warp_eff = std::max(0.45f, warp_amp * 2.15f);
            const float x_warp   = x_step + warp_eff * step_warp_x * (0.64f * n_macro_x + 0.36f * n_med_x);
            const float y_warp   = y_step + warp_eff * step_warp_y * (0.64f * n_macro_y + 0.36f * n_med_y);
            const HexTriSample01Fb tri_bio = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(x_warp, y_warp, width, height)
                                                 : sample_hex_triangle_01_fb(x_warp, y_warp, width, height);

            float volc_lin   = 0.0f;
            float sub_lin    = 0.0f;
            float w_terra    = 0.0f;
            float w_basin    = 0.0f;
            float w_ray      = 0.0f;
            float w_scarp    = 0.0f;
            float w_hollow   = 0.0f;
            float w_coldice  = 0.0f;

            for (int k = 0; k < 3; ++k) {
                const size_t  vi  = tri_bio.idx[k];
                const float   wl  = clamp01f_01_fb(tri_bio.w[k]);
                const uint8_t bid = static_cast<uint8_t>(biome_id_array[vi] & CEL_TEX_BIOME_MASK_7BIT);

                volc_lin += wl * static_cast<float>(field.volcanic_u8[vi]);
                sub_lin  += wl * static_cast<float>(field.sublimation_u8[vi]);

                if (bid == 58U) w_terra += wl;
                else if (bid == 59U) w_basin += wl;
                else if (bid == 60U) w_ray += wl;
                else if (bid == 61U) w_scarp += wl;
                else if (bid == 62U) w_hollow += wl;
                else if (bid == 63U) w_coldice += wl;
            }

            const float elev_n = clamp01f_01_fb((elev_geo + 4500.0f) / 10000.0f);
            float base_rgb[3]{0.0f, 0.0f, 0.0f};
            float rough_val = 228.0f;
            {
                float b_r = 0.0f, min_r = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    const float   wk  = clamp01f_01_fb(tri_bio.w[k]);
                    uint8_t mid = static_cast<uint8_t>(biome_id_array[tri_bio.idx[k]] & CEL_TEX_BIOME_MASK_7BIT);
                    if (mid == 61U) {
                        mid = (elev_geo > -500.0f) ? 58U : 57U;
                    }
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
            const float grain     = (0.35f * n_detail + 0.40f * n_grit + 0.25f * n_fine) * grain_amp * 0.12f;

            const float crag_r   = ridged_fbm2d_scalar_04_fb(rot_x * 0.52f, rot_y * 0.52f, seed_rdg ^ 0x5810A111U);
            const float chip_r   = ridged_fbm2d_scalar_04_fb(rot_x * 1.15f, rot_y * 1.15f, seed_rdg ^ 0x5891C227U);
            const float regolith = domain_regolith_2d_11_fb(rot_x * 0.48f, rot_y * 0.48f, seed_m1 ^ 0x57AEU);
            const float mare_mot = 0.5f + 0.5f * fbm2d_01_fb(ix * 0.085f, iy * 0.085f, seed_mx ^ 0x5701U, 2);

            // 1. 基本基底: [ID 57] 衝突粉砕レゴリス平原・玄武岩の海 (Mare)
            float l_r = lerpf_01_fb( 44.0f,  84.0f, 0.45f * regolith + 0.35f * mare_mot + 0.20f * (0.5f + 0.5f * n_grit));
            float l_g = lerpf_01_fb( 46.0f,  86.0f, 0.45f * regolith + 0.35f * mare_mot + 0.20f * (0.5f + 0.5f * n_grit));
            float l_b = lerpf_01_fb( 52.0f,  94.0f, 0.45f * regolith + 0.35f * mare_mot + 0.20f * (0.5f + 0.5f * n_grit));
            float land_rough = lerpf_01_fb(234.0f, 214.0f, regolith);

            // 2. [ID 58] 斜長岩古代衝突高地・基盤テラ (明灰色〜銀白の重畳破砕クレーター台地)
            if (w_terra > 0.02f) {
                const float rock_t = clamp01f_01_fb(0.32f * crag_r + 0.28f * chip_r + 0.22f * regolith + 0.18f * (0.5f + 0.5f * n_grit));
                const float rim_hl = smoothstepf_01_fb(72.0f, 125.0f, sub_lin);
                float t_r = lerpf_01_fb(116.0f, 186.0f, rock_t);
                float t_g = lerpf_01_fb(114.0f, 184.0f, rock_t);
                float t_b = lerpf_01_fb(112.0f, 182.0f, rock_t);
                t_r = lerpf_01_fb(t_r, 198.0f, rim_hl * 0.36f);
                t_g = lerpf_01_fb(t_g, 196.0f, rim_hl * 0.36f);
                t_b = lerpf_01_fb(t_b, 196.0f, rim_hl * 0.36f);

                l_r = lerpf_01_fb(l_r, t_r, w_terra * 0.96f);
                l_g = lerpf_01_fb(l_g, t_g, w_terra * 0.96f);
                l_b = lerpf_01_fb(l_b, t_b, w_terra * 0.96f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(238.0f, 212.0f, rock_t), w_terra);
            }

            // 3. [ID 59] 多重リング衝突盆地底・溶融平原 (滑らかガラス質黒曜岩インパクトメルト)
            if (w_basin > 0.02f) {
                const float melt_sw = domain_regolith_2d_11_fb(rot_x * 0.42f, rot_y * 0.42f, seed_rdg ^ 0x5901U);
                const float b_r = lerpf_01_fb( 46.0f,  98.0f, melt_sw);
                const float b_g = lerpf_01_fb( 48.0f, 100.0f, melt_sw);
                const float b_b = lerpf_01_fb( 54.0f, 110.0f, melt_sw);

                l_r = lerpf_01_fb(l_r, b_r, w_basin * 0.96f);
                l_g = lerpf_01_fb(l_g, b_g, w_basin * 0.96f);
                l_b = lerpf_01_fb(l_b, b_b, w_basin * 0.96f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(206.0f, 182.0f, melt_sw), w_basin * 0.90f);
            }

            // 4. [ID 61] 冷却収縮スラスト断崖・ルペス (傾斜連動・先細り衝上破砕露岩)
            if (w_scarp > 0.02f) {
                const float grad_dz    = std::hypot(gx_geo, gy_geo);
                const float cliff_face = smoothstepf_01_fb(2.5f, 16.0f, grad_dz);
                const float chute_a = ridged_fbm2d_scalar_04_fb(rot_x * 0.95f, rot_y * 0.95f, seed_rdg ^ 0x6111U);
                const float chute_b = domain_regolith_2d_11_fb(rot_x * 0.62f, rot_y * 0.62f, seed_rdg ^ 0x6112U);
                const float chute   = clamp01f_01_fb(0.50f * chute_a + 0.50f * chute_b);
                const float talus   = 0.35f + 0.65f * cliff_face;
                const float s_r   = lerpf_01_fb(l_r, lerpf_01_fb(86.0f, 178.0f, chute), talus);
                const float s_g   = lerpf_01_fb(l_g, lerpf_01_fb(84.0f, 176.0f, chute), talus);
                const float s_b   = lerpf_01_fb(l_b, lerpf_01_fb(88.0f, 182.0f, chute), talus);
                const float scarp_mix = w_scarp * (0.28f + 0.68f * cliff_face);

                l_r = lerpf_01_fb(l_r, s_r, scarp_mix);
                l_g = lerpf_01_fb(l_g, s_g, scarp_mix);
                l_b = lerpf_01_fb(l_b, s_b, scarp_mix);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(236.0f, 204.0f, chute), scarp_mix * 0.85f);
            }

            // 5. [ID 60] 放射条噴出物覆域・クレーター環山群 (白銀のガラス質光条ストリーク)
            const float ray_halo_w = smoothstepf_01_fb(46.0f, 210.0f, sub_lin) * (0.48f + 0.52f * w_ray);
            const float ray_cov    = clamp01f_01_fb(std::max(w_ray * 0.94f, ray_halo_w * 0.78f));
            if (ray_cov > 0.02f) {
                const float streak_v = domain_regolith_2d_11_fb(rot_x * 0.85f, rot_y * 0.85f, seed_m2 ^ 0x60A1U);
                const float ej_b     = clamp01f_01_fb(0.50f * smoothstepf_01_fb(128.0f, 245.0f, sub_lin) + 0.30f * streak_v + 0.20f * (0.5f + 0.5f * n_fine));
                const float r_r = lerpf_01_fb(170.0f, 242.0f, ej_b);
                const float r_g = lerpf_01_fb(170.0f, 242.0f, ej_b);
                const float r_b = lerpf_01_fb(174.0f, 244.0f, ej_b);

                l_r = lerpf_01_fb(l_r, r_r, ray_cov);
                l_g = lerpf_01_fb(l_g, r_g, ray_cov);
                l_b = lerpf_01_fb(l_b, r_b, ray_cov);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(218.0f, 188.0f, ej_b), ray_cov * 0.85f);
            }

            // 6. [ID 62] 昇華陥没ホロウ群・火砕噴出原 (滑らかな浅鉢昇華エッチ + 火砕灰ピット)
            if (w_hollow > 0.02f || volc_lin > 24.0f) {
                const float hollow_f = 0.5f + 0.5f * fbm2d_01_fb(rot_x * 0.42f, rot_y * 0.42f, seed_rdg ^ 0x6201U, 3);
                const float rim_gl   = domain_regolith_2d_11_fb(rot_x * 0.48f, rot_y * 0.48f, seed_m1 ^ 0x6202U);
                const float scallop  = smoothstepf_01_fb(0.30f, 0.72f, hollow_f + 0.14f * (rim_gl - 0.5f));
                const float pit_glow = clamp01f_01_fb(smoothstepf_01_fb(105.0f, 215.0f, volc_lin) * (0.28f + 0.72f * scallop));
                const float ash_halo = clamp01f_01_fb((volc_lin - 24.0f) / 118.0f);

                // 抑えた火砕堆積盆地底 (砂嵐ノイズを抑えた均質な玄武岩火砕灰)
                const float ash_amt = std::max(ash_halo * 0.62f, w_hollow * (1.0f - scallop) * 0.76f);
                l_r = lerpf_01_fb(l_r, 58.0f + 24.0f * rim_gl, ash_amt);
                l_g = lerpf_01_fb(l_g, 60.0f + 24.0f * rim_gl, ash_amt);
                l_b = lerpf_01_fb(l_b, 68.0f + 26.0f * rim_gl, ash_amt);

                // 滑らかな青灰色昇華陥没床
                const float hw_c = clamp01f_01_fb(std::max(w_hollow * (0.26f + 0.70f * scallop), pit_glow * 0.84f));
                const float h_r  = lerpf_01_fb(132.0f, 182.0f, scallop);
                const float h_g  = lerpf_01_fb(158.0f, 202.0f, scallop);
                const float h_b  = lerpf_01_fb(174.0f, 216.0f, scallop);
                l_r = lerpf_01_fb(l_r, h_r, hw_c);
                l_g = lerpf_01_fb(l_g, h_g, hw_c);
                l_b = lerpf_01_fb(l_b, h_b, hw_c);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(204.0f, 162.0f, scallop), hw_c * 0.88f);
            }

            // 7. [ID 63] 極域永久影コールドトラップ水氷 (高純度シアン白氷床プール)
            if (w_coldice > 0.02f) {
                const float ice_t = clamp01f_01_fb(0.50f + 0.30f * n_detail + 0.20f * n_fine);
                const float i_r = lerpf_01_fb(186.0f, 238.0f, ice_t);
                const float i_g = lerpf_01_fb(214.0f, 250.0f, ice_t);
                const float i_b = lerpf_01_fb(230.0f, 255.0f, ice_t);

                l_r = lerpf_01_fb(l_r, i_r, w_coldice * 0.96f);
                l_g = lerpf_01_fb(l_g, i_g, w_coldice * 0.96f);
                l_b = lerpf_01_fb(l_b, i_b, w_coldice * 0.96f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(176.0f, 144.0f, ice_t), w_coldice * 0.88f);
            }

            const float h_grain = grain * 0.45f * (1.0f - 0.72f * w_hollow);
            float rgb[3]{
                lerpf_01_fb(base_rgb[0], l_r, 0.92f) * cavity_ao + h_grain,
                lerpf_01_fb(base_rgb[1], l_g, 0.92f) * cavity_ao + h_grain,
                lerpf_01_fb(base_rgb[2], l_b, 0.92f) * cavity_ao + h_grain
            };
            rough_val = lerpf_01_fb(rough_val, land_rough, 0.92f);

            // Bit 7 太陽風直接被曝・磁気異常フレアオーバーレイ (Exotic モード)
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
// 4. エントリーポイント: execute_mercurian_albedo_compositor_oddq_11_fb
// ----------------------------------------------------------------------------

inline CelTexDiagCode execute_mercurian_albedo_compositor_oddq_11_fb(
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

    run_mercurian_subpixel_composite_core_11_fb(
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

#endif // B_SYSTEM_FB_11_FB_MERCURIAN_ALBEDO_COMPOSITOR_HPP
