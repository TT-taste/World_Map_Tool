// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef B_SYSTEM_FB_12_FB_SUPER_MERCURIAN_ALBEDO_COMPOSITOR_HPP
#define B_SYSTEM_FB_12_FB_SUPER_MERCURIAN_ALBEDO_COMPOSITOR_HPP

// ============================================================================
// B_system 天体09 (超高密度・露出金属核圏 / スーパー・マーキュリー型) 4K 純粋 Albedo 合成 FB:
//   12_FB_super_mercurian_albedo_compositor
// 責務:
//   - 単一 WebP 完結 (RGB = 太陽方位非依存の純粋 Albedo + 無方向谷底 AO <= 20%, Alpha = Roughness)
//   - [ID 64] 純鉄ニッケル結晶クラトン (ウィドマンシュテッテン八面体格子組織)
//   - [ID 65] 重金属酸化物スラグ平原, [ID 66] 金属衝上メガクリフ,
//     [ID 67] 金属インパクトメルト盆地底, [ID 68] 延性塑性変形クレーター環山,
//     [ID 69] 磁気トラップ微細鉄粉レゴリス原, [ID 70] 昼夜熱疲労破砕テラス
//   - サブナイキスト 4K 空間周波数 (0.40..1.45/hex) のみ使用し、エイリアシング粒子ノイズを排除
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "01_FB_celestial_texture_compositor.hpp"
#include "04_FB_terran_albedo_compositor.hpp"

// ----------------------------------------------------------------------------
// 1. 動的太陽光PBR向け Super-Mercurian 純粋 Albedo パレット (Class 09: ID 64..70)
// ----------------------------------------------------------------------------

inline CelTexBiomePaletteST make_super_mercurian_albedo_palette_12_fb() noexcept {
    CelTexBiomePaletteST pal = make_default_celestial_texture_palette_01_fb();

    assign_palette_slot_01_fb(pal, 64,  126, 130, 138,  166, 170, 178,  204, 208, 214,  168, 132); // Fe-Ni Crystalline Bedrock
    assign_palette_slot_01_fb(pal, 65,   38,  36,  38,   60,  56,  54,   88,  82,  78,  184, 148); // Heavy Metal Slag Plains
    assign_palette_slot_01_fb(pal, 66,   96, 100, 108,  172, 178, 188,  228, 232, 238,  156, 118); // Metallic Thrust Megacliffs
    assign_palette_slot_01_fb(pal, 67,   60,  68,  82,   88,  98, 114,  124, 134, 150,  126,  96); // Metallic Impact Melt Floor
    assign_palette_slot_01_fb(pal, 68,  144, 146, 152,  186, 190, 196,  226, 228, 234,  162, 126); // Ductile Rim Crater Complex
    assign_palette_slot_01_fb(pal, 69,   56,  60,  68,   80,  86,  96,  110, 116, 128,  224, 198); // Magnetic Iron Regolith
    assign_palette_slot_01_fb(pal, 70,   98,  74,  58,  140, 106,  82,  176, 136, 104,  214, 174); // Thermal-Shock Terraces
    return pal;
}

// ----------------------------------------------------------------------------
// 2. 高精細ドメインワープ金属組織 (8面体ウィドマンシュテッテン / スラグ流紋)
// ----------------------------------------------------------------------------

inline float domain_ferro_2d_12_fb(
    float px,
    float py,
    uint32_t seed32
) noexcept {
    const float w1 = fbm2d_01_fb(px * 0.65f, py * 0.65f, seed32 ^ 0x13579BDFU, 2);
    const float w2 = fbm2d_01_fb(px * 0.65f, py * 0.65f, seed32 ^ 0x2468ACE0U, 2);
    const float v1 = ridged_fbm2d_scalar_04_fb(px + 0.44f * w1, py + 0.44f * w2, seed32 ^ 0x9E3779B9U);
    const float v2 = fbm2d_01_fb(px * 1.32f - 0.28f * w2, py * 1.32f + 0.28f * w1, seed32 ^ 0x7F4A7C15U, 2);
    return clamp01f_01_fb(v1 * 0.58f + (0.5f + 0.5f * v2) * 0.42f);
}

// ----------------------------------------------------------------------------
// 3. Super-Mercurian 4K 純粋 Albedo サブピクセル合成コア
// ----------------------------------------------------------------------------

inline void run_super_mercurian_subpixel_composite_core_12_fb(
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
            float lap_geo  = 0.0f;
            for (int k = 0; k < 3; ++k) {
                const size_t vi = tri_geo.idx[k];
                const float  wk = tri_geo.w[k];
                elev_geo += wk * static_cast<float>(elevation_m[vi]);
                lap_geo  += wk * cache[vi].lap;
            }

            const float ix = x_step * layout.noise_x_scale;
            const float iy = y_step * layout.noise_y_scale;

            const float n_macro_x = fbm2d_01_fb(ix * 0.42f, iy * 0.42f, seed_mx, 2);
            const float n_macro_y = fbm2d_01_fb(ix * 0.42f, iy * 0.42f, seed_my, 2);
            const float n_med_x   = fbm2d_01_fb(ix * 1.15f, iy * 1.15f, seed_wx, 2);
            const float n_med_y   = fbm2d_01_fb(ix * 1.15f, iy * 1.15f, seed_wy, 2);

            float dummy_dx = 0.0f, dummy_dy = 0.0f;
            const float n_detail = val_noise2d_grad_01_fb(ix * 2.2f, iy * 2.2f, seed_m1, dummy_dx, dummy_dy);
            const float n_grit   = val_noise2d_grad_01_fb(ix * 4.5f, iy * 4.5f, seed_m2 ^ 0x517CC1B7U, dummy_dx, dummy_dy);
            const float n_fine   = val_noise2d_grad_01_fb(ix * 7.8f, iy * 7.8f, seed_m2, dummy_dx, dummy_dy);

            const float rot_x = ix * 0.80f - iy * 0.60f + 0.44f * n_macro_x + 0.14f * n_med_x;
            const float rot_y = ix * 0.60f + iy * 0.80f + 0.44f * n_macro_y + 0.14f * n_med_y;

            const float warp_eff = std::max(0.45f, warp_amp * 2.15f);
            const float x_warp   = x_step + warp_eff * step_warp_x * (0.64f * n_macro_x + 0.36f * n_med_x);
            const float y_warp   = y_step + warp_eff * step_warp_y * (0.64f * n_macro_y + 0.36f * n_med_y);
            const HexTriSample01Fb tri_bio = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(x_warp, y_warp, width, height)
                                                 : sample_hex_triangle_01_fb(x_warp, y_warp, width, height);

            float volc_lin   = 0.0f;
            float moist_lin  = 0.0f;
            float rad_lin    = 0.0f;
            float w_craton   = 0.0f;
            float w_cliff    = 0.0f;
            float w_melt     = 0.0f;
            float w_ductile  = 0.0f;
            float w_magreg   = 0.0f;
            float w_thermal  = 0.0f;

            for (int k = 0; k < 3; ++k) {
                const size_t  vi  = tri_bio.idx[k];
                const float   wl  = clamp01f_01_fb(tri_bio.w[k]);
                const uint8_t bid = static_cast<uint8_t>(biome_id_array[vi] & CEL_TEX_BIOME_MASK_7BIT);

                volc_lin  += wl * static_cast<float>(field.volcanic_u8[vi]);
                moist_lin += wl * static_cast<float>(field.moisture_u8[vi]);
                rad_lin   += wl * static_cast<float>(field.radiation_u8[vi]);

                if (bid == 64U) w_craton += wl;
                else if (bid == 66U) w_cliff += wl;
                else if (bid == 67U) w_melt += wl;
                else if (bid == 68U) w_ductile += wl;
                else if (bid == 69U) w_magreg += wl;
                else if (bid == 70U) w_thermal += wl;
            }

            const float elev_n = clamp01f_01_fb((elev_geo + 3800.0f) / 8600.0f);
            float base_rgb[3]{0.0f, 0.0f, 0.0f};
            float rough_val = 158.0f;
            {
                float b_r = 0.0f, min_r = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    const float   wk  = clamp01f_01_fb(tri_bio.w[k]);
                    const uint8_t mid = static_cast<uint8_t>(biome_id_array[tri_bio.idx[k]] & CEL_TEX_BIOME_MASK_7BIT);
                    const CelTexBiomeColorEntryST& e = palette.entries[mid];
                    for (int c = 0; c < 3; ++c) {
                        base_rgb[c] += wk * lerpf_01_fb(static_cast<float>(e.midtone_rgb[c]), static_cast<float>(e.highlight_rgb[c]), elev_n * 0.45f);
                    }
                    b_r   += wk * static_cast<float>(e.base_roughness_u8);
                    min_r += wk * static_cast<float>(e.min_roughness_u8);
                }
                rough_val = lerpf_01_fb(b_r, min_r, elev_n * 0.35f);
            }

            const float cav_neg   = clamp01f_01_fb(-std::tanh(lap_geo * 1.55f));
            const float cavity_ao = 1.0f - cav_neg * std::min(0.20f, 0.12f + 0.08f * micro_str);
            const float grain     = (0.35f * n_detail + 0.40f * n_grit + 0.25f * n_fine) * grain_amp * 0.12f;

            // サブナイキスト 4K 空間周波数 (0.42..1.35 / hex)
            const float ferro_sw = domain_ferro_2d_12_fb(rot_x * 0.48f, rot_y * 0.48f, seed_m1 ^ 0x6501U);
            const float slag_rp  = ridged_fbm2d_scalar_04_fb(rot_x * 0.56f, rot_y * 0.56f, seed_rdg ^ 0x6522U);

            // 1. 基本基底: [ID 65] 重金属酸化物スラグ平原 (暗色ガラス質スラグと冷却流紋)
            const float slag_v = clamp01f_01_fb(0.55f * ferro_sw + 0.45f * slag_rp);
            float l_r = lerpf_01_fb( 40.0f,  84.0f, slag_v);
            float l_g = lerpf_01_fb( 38.0f,  78.0f, slag_v);
            float l_b = lerpf_01_fb( 42.0f,  76.0f, slag_v);
            float land_rough = lerpf_01_fb(182.0f, 148.0f, slag_v);

            // 2. [ID 64] 高反射純鉄ニッケル基盤クラトン (60°交差ウィドマンシュテッテン金属結晶)
            if (w_craton > 0.02f) {
                const float wm_j  = 0.85f * fbm2d_01_fb(ix * 0.35f, iy * 0.35f, seed_mx ^ 0x6401U, 2);
                const float ax0   = std::abs(std::sin((ix * 0.85f + wm_j) * 3.1415926f));
                const float ax60  = std::abs(std::sin((ix * 0.425f + iy * 0.736f - wm_j) * 3.1415926f));
                const float ax120 = std::abs(std::sin((ix * 0.425f - iy * 0.736f + wm_j) * 3.1415926f));
                const float lam   = 1.0f - smoothstepf_01_fb(0.08f, 0.36f, std::min(ax0, std::min(ax60, ax120)));
                const float alloy = clamp01f_01_fb(0.55f * ferro_sw + 0.25f * lam + 0.20f * (0.5f + 0.5f * n_grit));
                const float c_r = lerpf_01_fb(128.0f, 206.0f, alloy);
                const float c_g = lerpf_01_fb(132.0f, 210.0f, alloy);
                const float c_b = lerpf_01_fb(140.0f, 216.0f, alloy);

                l_r = lerpf_01_fb(l_r, c_r, w_craton * 0.96f);
                l_g = lerpf_01_fb(l_g, c_g, w_craton * 0.96f);
                l_b = lerpf_01_fb(l_b, c_b, w_craton * 0.96f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(166.0f, 130.0f, lam * 0.65f + alloy * 0.35f), w_craton * 0.92f);
            }

            // 3. [ID 67] 金属多重リング衝突盆地底・インパクトメルト平原 (鏡面ガンメタル凝結プール)
            if (w_melt > 0.02f) {
                const float pool_sw = fbm2d_01_fb(rot_x * 0.42f, rot_y * 0.42f, seed_rdg ^ 0x6701U, 3);
                const float melt_t  = clamp01f_01_fb(0.5f + 0.5f * pool_sw);
                const float m_r = lerpf_01_fb( 62.0f, 118.0f, melt_t);
                const float m_g = lerpf_01_fb( 70.0f, 130.0f, melt_t);
                const float m_b = lerpf_01_fb( 84.0f, 148.0f, melt_t);

                l_r = lerpf_01_fb(l_r, m_r, w_melt * 0.96f);
                l_g = lerpf_01_fb(l_g, m_g, w_melt * 0.96f);
                l_b = lerpf_01_fb(l_b, m_b, w_melt * 0.96f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(124.0f, 96.0f, melt_t), w_melt * 0.94f);
            }

            // 4. [ID 68] 延性塑性変形クレーター環山群 (引きちぎられ引き伸ばされた銀白色チタン鋼リム)
            if (w_ductile > 0.02f) {
                const float flow_l = ridged_fbm2d_scalar_04_fb(rot_x * 0.88f, rot_y * 0.88f, seed_rdg ^ 0x6811U);
                const float d_t = clamp01f_01_fb(0.65f * flow_l + 0.35f * ferro_sw);
                const float d_r = lerpf_01_fb(148.0f, 224.0f, d_t);
                const float d_g = lerpf_01_fb(152.0f, 228.0f, d_t);
                const float d_b = lerpf_01_fb(158.0f, 234.0f, d_t);

                l_r = lerpf_01_fb(l_r, d_r, w_ductile * 0.96f);
                l_g = lerpf_01_fb(l_g, d_g, w_ductile * 0.96f);
                l_b = lerpf_01_fb(l_b, d_b, w_ductile * 0.96f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(160.0f, 126.0f, flow_l), w_ductile * 0.90f);
            }

            // 5. [ID 69] 磁気トラップ微細鉄粉レゴリス原 (磁力線整列強磁性鉄粉ストライプ)
            const float mag_cov = clamp01f_01_fb(std::max(w_magreg * 0.96f, smoothstepf_01_fb(120.0f, 235.0f, moist_lin) * 0.72f));
            if (mag_cov > 0.02f) {
                const float flux_st = 0.5f + 0.5f * fbm2d_01_fb(ix * 0.32f, iy * 1.28f, seed_m2 ^ 0x6910U, 3);
                const float mg_r = lerpf_01_fb( 58.0f, 110.0f, flux_st);
                const float mg_g = lerpf_01_fb( 62.0f, 116.0f, flux_st);
                const float mg_b = lerpf_01_fb( 70.0f, 128.0f, flux_st);

                l_r = lerpf_01_fb(l_r, mg_r, mag_cov);
                l_g = lerpf_01_fb(l_g, mg_g, mag_cov);
                l_b = lerpf_01_fb(l_b, mg_b, mag_cov);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(224.0f, 198.0f, flux_st), mag_cov * 0.88f);
            }

            // 6. [ID 66] 金属衝上メガクリフ・片側急崖スラスト断層 (急崖エッジの鋭い金属剪断ハイライト線)
            const float scarp_edge = clamp01f_01_fb(w_cliff);
            const float scarp_shoulder = smoothstepf_01_fb(90.0f, 220.0f, volc_lin) * (1.0f - scarp_edge);
            if (scarp_edge > 0.02f || scarp_shoulder > 0.04f) {
                const float shear = ridged_fbm2d_scalar_04_fb(rot_x * 1.15f, rot_y * 1.15f, seed_rdg ^ 0x6601U);
                const float step_b = clamp01f_01_fb(0.55f * shear + 0.45f * ferro_sw);
                // 急崖の刃側ほど明るい純鉄剪断露頭、斜面側へ漸移
                const float sc_r = lerpf_01_fb(116.0f, 238.0f, clamp01f_01_fb(0.45f * step_b + 0.55f * scarp_edge));
                const float sc_g = lerpf_01_fb(120.0f, 240.0f, clamp01f_01_fb(0.45f * step_b + 0.55f * scarp_edge));
                const float sc_b = lerpf_01_fb(128.0f, 246.0f, clamp01f_01_fb(0.45f * step_b + 0.55f * scarp_edge));
                const float blend_sc = smoothstepf_01_fb(0.0f, 1.0f, scarp_edge) * 0.94f + scarp_shoulder * 0.25f;

                l_r = lerpf_01_fb(l_r, sc_r, clamp01f_01_fb(blend_sc));
                l_g = lerpf_01_fb(l_g, sc_g, clamp01f_01_fb(blend_sc));
                l_b = lerpf_01_fb(l_b, sc_b, clamp01f_01_fb(blend_sc));
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(148.0f, 96.0f, scarp_edge), clamp01f_01_fb(blend_sc) * 0.88f);
            }

            // 7. [ID 70] 昼夜熱疲労破砕テラス・熱亀裂回廊 (滑らかさを保った焼戻し青銅と熱亀裂網)
            const float thm_cov = clamp01f_01_fb(std::max(w_thermal * 0.94f, smoothstepf_01_fb(145.0f, 242.0f, rad_lin) * 0.55f));
            if (thm_cov > 0.02f) {
                const float chasm_w = 1.0f - smoothstepf_01_fb(0.03f, 0.22f, std::abs(fbm2d_01_fb(rot_x * 0.65f, rot_y * 0.65f, seed_rdg ^ 0x7001U, 2)));
                const float temper  = clamp01f_01_fb(0.65f * ferro_sw + 0.35f * (0.5f + 0.5f * n_detail));
                float t_r = lerpf_01_fb(102.0f, 174.0f, temper);
                float t_g = lerpf_01_fb( 76.0f, 130.0f, temper);
                float t_b = lerpf_01_fb( 58.0f,  98.0f, temper);
                t_r = lerpf_01_fb(t_r, 38.0f, chasm_w * 0.78f);
                t_g = lerpf_01_fb(t_g, 30.0f, chasm_w * 0.78f);
                t_b = lerpf_01_fb(t_b, 28.0f, chasm_w * 0.78f);

                l_r = lerpf_01_fb(l_r, t_r, thm_cov);
                l_g = lerpf_01_fb(l_g, t_g, thm_cov);
                l_b = lerpf_01_fb(l_b, t_b, thm_cov);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(176.0f, 212.0f, chasm_w), thm_cov * 0.88f);
            }

            float rgb[3]{
                lerpf_01_fb(base_rgb[0], l_r, 0.92f) * cavity_ao + grain * 0.40f,
                lerpf_01_fb(base_rgb[1], l_g, 0.92f) * cavity_ao + grain * 0.40f,
                lerpf_01_fb(base_rgb[2], l_b, 0.92f) * cavity_ao + grain * 0.40f
            };
            rough_val = lerpf_01_fb(rough_val, land_rough, 0.92f);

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
// 4. エントリーポイント: execute_super_mercurian_albedo_compositor_oddq_12_fb
// ----------------------------------------------------------------------------

inline CelTexDiagCode execute_super_mercurian_albedo_compositor_oddq_12_fb(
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
        field.radiation_u8 == nullptr || field.slope_permille == nullptr ||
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

    run_super_mercurian_subpixel_composite_core_12_fb(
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

#endif // B_SYSTEM_FB_12_FB_SUPER_MERCURIAN_ALBEDO_COMPOSITOR_HPP
