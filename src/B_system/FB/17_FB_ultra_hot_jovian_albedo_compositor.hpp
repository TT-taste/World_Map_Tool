// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef B_SYSTEM_FB_17_FB_ULTRA_HOT_JOVIAN_ALBEDO_COMPOSITOR_HPP
#define B_SYSTEM_FB_17_FB_ULTRA_HOT_JOVIAN_ALBEDO_COMPOSITOR_HPP

// ============================================================================
// B_system 天体14 (超高温木星 / Ultra-Hot Jovian) 4K 純粋 Albedo 合成 FB:
//   17_FB_ultra_hot_jovian_albedo_compositor
// 責務:
//   - 単一 WebP 完結 (RGB = 純粋 Albedo + 無方向渦谷 AO <= 14%, Alpha = Roughness)
//   - [ID 102] 熱解離原子状水素白熱雲海, [ID 103] TiO/VO 成層圏温度逆転層,
//     [ID 104] 亜恒星点白熱スーパーホットスポット, [ID 105] 気化金属赤道超回転ジェット,
//     [ID 106] 液体鉄・コランダム降雨フロント, [ID 107] 夜側ケイ酸塩・宝石雲デッキ,
//     [ID 108] 朝方雲蒸発クリアリング深淵, [ID 109] ロッシュローブプラズマ流出回廊
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "01_FB_celestial_texture_compositor.hpp"
#include "04_FB_terran_albedo_compositor.hpp"

inline CelTexBiomePaletteST make_ultra_hot_jovian_albedo_palette_17_fb() noexcept {
    CelTexBiomePaletteST pal = make_default_celestial_texture_palette_01_fb();

    assign_palette_slot_01_fb(pal, 102,  212, 112,  44,  238, 162,  82,  248, 206, 136,  166, 132); // Atomic Hydrogen Deck
    assign_palette_slot_01_fb(pal, 103,  188,  64,  96,  228,  98, 110,  248, 146, 124,  156, 122); // TiO Inversion Veil
    assign_palette_slot_01_fb(pal, 104,  244, 204, 116,  252, 232, 172,  255, 248, 224,  136, 102); // Substellar Thermal Peak
    assign_palette_slot_01_fb(pal, 105,  198, 124,  34,  232, 166,  52,  250, 208,  88,  154, 118); // Vaporized Metal Jet
    assign_palette_slot_01_fb(pal, 106,   92,  34,  48,  144,  46,  68,  196,  66,  92,  168, 132); // Liquid Iron Rain Front
    assign_palette_slot_01_fb(pal, 107,   28,  34,  68,   52,  62, 108,   84,  98, 152,  186, 148); // Nightside Silicate Deck
    assign_palette_slot_01_fb(pal, 108,   64,  24,  22,  168,  58,  24,  238, 104,  28,  148, 110); // Morning Evaporation Chasm
    assign_palette_slot_01_fb(pal, 109,  198, 168, 248,  232, 214, 254,  254, 248, 255,  124,  92); // Roche-Lobe Escape Corridor
    return pal;
}

inline void run_uhj_subpixel_composite_core_17_fb(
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

            const float n_macro_x = fbm2d_01_fb(ix * 0.28f, iy * 0.55f, seed_mx, 2);
            const float n_macro_y = fbm2d_01_fb(ix * 0.28f, iy * 0.55f, seed_my, 2);
            const float n_med_x   = fbm2d_01_fb(ix * 0.65f, iy * 1.15f, seed_wx, 2);
            const float n_med_y   = fbm2d_01_fb(ix * 0.65f, iy * 1.15f, seed_wy, 2);

            float dummy_dx = 0.0f, dummy_dy = 0.0f;
            const float n_detail = val_noise2d_grad_01_fb(ix * 1.35f, iy * 2.0f, seed_m1, dummy_dx, dummy_dy);
            const float n_grit   = val_noise2d_grad_01_fb(ix * 2.6f,  iy * 3.6f, seed_m2 ^ 0x517CC1B7U, dummy_dx, dummy_dy);

            const float rot_x = ix * 0.42f + 0.52f * n_macro_x + 0.18f * n_med_x;
            const float rot_y = iy * 0.96f + 0.40f * n_macro_y + 0.16f * n_med_y;

            const float warp_eff = std::max(0.55f, warp_amp * 2.3f);
            const float x_warp   = x_step + warp_eff * step_warp_x * (0.66f * n_macro_x + 0.34f * n_med_x);
            const float y_warp   = y_step + warp_eff * step_warp_y * (0.66f * n_macro_y + 0.34f * n_med_y);
            const HexTriSample01Fb tri_bio = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(x_warp, y_warp, width, height)
                                                 : sample_hex_triangle_01_fb(x_warp, y_warp, width, height);

            float w_h2 = 0.0f, w_tio = 0.0f, w_peak = 0.0f, w_jet = 0.0f;
            float w_rain = 0.0f, w_night = 0.0f, w_chasm = 0.0f, w_esc = 0.0f;

            for (int k = 0; k < 3; ++k) {
                const size_t  vi  = tri_bio.idx[k];
                const float   wl  = clamp01f_01_fb(tri_bio.w[k]);
                const uint8_t bid = static_cast<uint8_t>(biome_id_array[vi] & CEL_TEX_BIOME_MASK_7BIT);

                if (bid == 102U) w_h2 += wl;
                else if (bid == 103U) w_tio += wl;
                else if (bid == 104U) w_peak += wl;
                else if (bid == 105U) w_jet += wl;
                else if (bid == 106U) w_rain += wl;
                else if (bid == 107U) w_night += wl;
                else if (bid == 108U) w_chasm += wl;
                else if (bid == 109U) w_esc += wl;
            }

            const float elev_n = clamp01f_01_fb((elev_geo + 2800.0f) / 7600.0f);
            float base_rgb[3]{0.0f, 0.0f, 0.0f};
            float rough_val = 165.0f;
            {
                float b_r = 0.0f, min_r = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    const float   wk  = clamp01f_01_fb(tri_bio.w[k]);
                    const uint8_t mid = static_cast<uint8_t>(biome_id_array[tri_bio.idx[k]] & CEL_TEX_BIOME_MASK_7BIT);
                    const CelTexBiomeColorEntryST& e = palette.entries[mid];
                    for (int c = 0; c < 3; ++c) {
                        base_rgb[c] += wk * lerpf_01_fb(static_cast<float>(e.midtone_rgb[c]), static_cast<float>(e.highlight_rgb[c]), elev_n * 0.44f);
                    }
                    b_r   += wk * static_cast<float>(e.base_roughness_u8);
                    min_r += wk * static_cast<float>(e.min_roughness_u8);
                }
                rough_val = lerpf_01_fb(b_r, min_r, elev_n * 0.28f);
            }

            const float cav_neg   = clamp01f_01_fb(-std::tanh(lap_geo * 1.15f));
            const float cavity_ao = 1.0f - cav_neg * std::min(0.14f, 0.08f + 0.06f * micro_str);
            const float grain     = (0.55f * n_detail + 0.45f * n_grit) * grain_amp * 0.09f;

            // サブナイキスト超音速プラズマ対流渦 + 夜側ロスビー大規模渦・帯状シア流線
            const float chev_bias = std::exp(-std::pow((v - 0.5f) * 3.14159f / 0.55f, 2.0f)) * 0.95f;
            const float flow_x  = rot_x - chev_bias * 0.65f;
            const float swirl_f = 0.5f + 0.5f * fbm2d_01_fb(flow_x * 0.85f, rot_y * 0.68f, seed_m1 ^ 0xB101U, 3);
            const float arc_rdg = ridged_fbm2d_scalar_04_fb(flow_x * 0.72f, rot_y * 0.76f, seed_rdg ^ 0xB102U);
            const float rain_str = ridged_fbm2d_scalar_04_fb(flow_x * 1.05f, rot_y * 0.48f, seed_rdg ^ 0xB201U);

            // 夜側専用の大規模雲渦 & 帯状シア陰影フィールド
            const float ng_macro_w = fbm2d_01_fb(ix * 0.14f, iy * 0.26f, seed_mx ^ 0x3C91U, 3);
            const float ng_macro_v = fbm2d_01_fb(ix * 0.14f, iy * 0.26f, seed_my ^ 0x7A25U, 3);
            const float ng_sx = ix * 0.22f + 1.35f * ng_macro_w - chev_bias * 0.50f;
            const float ng_sy = iy * 0.58f + 0.85f * ng_macro_v;
            const float ng_shear_band = 0.5f + 0.5f * std::sin(iy * 0.19f + 2.6f * ng_macro_v + 1.2f * ng_macro_w);
            const float ng_vortex     = ridged_fbm2d_scalar_04_fb(ng_sx * 0.58f, ng_sy * 0.58f, seed_rdg ^ 0xC401U);
            const float ng_wisps      = 0.5f + 0.5f * fbm2d_01_fb(ng_sx * 0.95f, ng_sy * 0.72f, seed_m1 ^ 0xC402U, 3);

            // 1. 基底 [ID 102] 熱解離原子状水素白熱雲海
            const float h2_t = clamp01f_01_fb(0.55f * swirl_f + 0.45f * arc_rdg);
            float l_r = lerpf_01_fb(204.0f, 248.0f, h2_t);
            float l_g = lerpf_01_fb(104.0f, 206.0f, h2_t);
            float l_b = lerpf_01_fb( 40.0f, 136.0f, h2_t);
            float cloud_rough = lerpf_01_fb(166.0f, 132.0f, h2_t);
            (void)w_h2;

            // 2. [ID 107] 夜側ケイ酸塩・宝石反射厚雲デッキ (大規模雲渦 + 帯状シア陰影 + 薄明移流ストリーク)
            if (w_night > 0.02f) {
                const float ng_t = clamp01f_01_fb(0.42f * ng_vortex + 0.34f * ng_wisps + 0.24f * ng_shear_band);
                const float ng_shadow = clamp01f_01_fb((ng_t - 0.15f) / 0.82f);
                // 深い深夜渦コア (10,14,34) 〜 高コントラスト雲尾根 (96,122,184)
                float n_r = lerpf_01_fb( 10.0f,  96.0f, ng_shadow);
                float n_g = lerpf_01_fb( 14.0f, 122.0f, ng_shadow);
                float n_b = lerpf_01_fb( 34.0f, 184.0f, ng_shadow);
                // ターミネータ近傍から流れ込む珪酸塩・琥珀薄明ストリーク
                const float twi_str = clamp01f_01_fb(1.0f - w_night) * clamp01f_01_fb(ng_vortex * 1.25f - 0.25f);
                n_r = lerpf_01_fb(n_r, 148.0f, twi_str * 0.48f);
                n_g = lerpf_01_fb(n_g,  72.0f, twi_str * 0.48f);
                n_b = lerpf_01_fb(n_b, 108.0f, twi_str * 0.48f);

                const float mix_n = smoothstepf_01_fb(0.0f, 1.0f, w_night) * 0.97f;
                l_r = lerpf_01_fb(l_r, n_r, mix_n);
                l_g = lerpf_01_fb(l_g, n_g, mix_n);
                l_b = lerpf_01_fb(l_b, n_b, mix_n);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(192.0f, 146.0f, ng_shadow), w_night * 0.90f);
            }

            // 3. [ID 103] TiO/VO 成層圏温度逆転層 (発光マゼンタコーラル〜白熱ローズ)
            if (w_tio > 0.02f) {
                const float ti_t = clamp01f_01_fb(0.50f * swirl_f + 0.50f * arc_rdg);
                const float t_r = lerpf_01_fb(186.0f, 250.0f, ti_t);
                const float t_g = lerpf_01_fb( 62.0f, 152.0f, ti_t);
                const float t_b = lerpf_01_fb( 94.0f, 126.0f, ti_t);
                l_r = lerpf_01_fb(l_r, t_r, w_tio * 0.95f);
                l_g = lerpf_01_fb(l_g, t_g, w_tio * 0.95f);
                l_b = lerpf_01_fb(l_b, t_b, w_tio * 0.95f);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(156.0f, 122.0f, ti_t), w_tio * 0.90f);
            }

            // 4. [ID 105] 気化金属赤道超回転ジェット (白熱黄金・溶融ナトリウム閃流)
            if (w_jet > 0.02f) {
                const float jt_t = clamp01f_01_fb(0.45f * swirl_f + 0.55f * rain_str);
                const float j_r = lerpf_01_fb(198.0f, 252.0f, jt_t);
                const float j_g = lerpf_01_fb(122.0f, 212.0f, jt_t);
                const float j_b = lerpf_01_fb( 32.0f,  90.0f, jt_t);
                l_r = lerpf_01_fb(l_r, j_r, w_jet * 0.96f);
                l_g = lerpf_01_fb(l_g, j_g, w_jet * 0.96f);
                l_b = lerpf_01_fb(l_b, j_b, w_jet * 0.96f);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(154.0f, 118.0f, jt_t), w_jet * 0.90f);
            }

            // 5. [ID 106] 夕方液体鉄・コランダム降雨フロント (暗紅鉄・ルビー凝結雨筋)
            if (w_rain > 0.02f) {
                const float rn_t = clamp01f_01_fb(0.55f * rain_str + 0.45f * swirl_f);
                const float r_r = lerpf_01_fb( 88.0f, 198.0f, rn_t);
                const float r_g = lerpf_01_fb( 32.0f,  68.0f, rn_t);
                const float r_b = lerpf_01_fb( 46.0f,  96.0f, rn_t);
                l_r = lerpf_01_fb(l_r, r_r, w_rain * 0.96f);
                l_g = lerpf_01_fb(l_g, r_g, w_rain * 0.96f);
                l_b = lerpf_01_fb(l_b, r_b, w_rain * 0.96f);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(168.0f, 132.0f, rn_t), w_rain * 0.90f);
            }

            // 6. [ID 108] 朝方雲蒸発クリアリング深淵 (底から透ける深部橙白熱亀裂)
            if (w_chasm > 0.02f) {
                const float ch_t = clamp01f_01_fb(0.60f * arc_rdg + 0.40f * swirl_f);
                const float c_r = lerpf_01_fb( 62.0f, 242.0f, ch_t);
                const float c_g = lerpf_01_fb( 24.0f, 108.0f, ch_t);
                const float c_b = lerpf_01_fb( 22.0f,  30.0f, ch_t);
                l_r = lerpf_01_fb(l_r, c_r, w_chasm * 0.96f);
                l_g = lerpf_01_fb(l_g, c_g, w_chasm * 0.96f);
                l_b = lerpf_01_fb(l_b, c_b, w_chasm * 0.96f);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(148.0f, 110.0f, ch_t), w_chasm * 0.90f);
            }

            // 7. [ID 104] 亜恒星点白熱スーパーホットスポット (白金色極限熱核)
            if (w_peak > 0.02f) {
                const float pk_t = clamp01f_01_fb(0.55f * swirl_f + 0.45f * elev_n);
                const float p_r = lerpf_01_fb(242.0f, 255.0f, pk_t);
                const float p_g = lerpf_01_fb(202.0f, 248.0f, pk_t);
                const float p_b = lerpf_01_fb(114.0f, 224.0f, pk_t);
                l_r = lerpf_01_fb(l_r, p_r, w_peak * 0.97f);
                l_g = lerpf_01_fb(l_g, p_g, w_peak * 0.97f);
                l_b = lerpf_01_fb(l_b, p_b, w_peak * 0.97f);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(136.0f, 102.0f, pk_t), w_peak * 0.92f);
            }

            // 8. [ID 109] ロッシュローブプラズマ流出プルーム (電離バイオレット〜純白噴出)
            if (w_esc > 0.02f) {
                const float es_t = clamp01f_01_fb(0.52f * arc_rdg + 0.48f * elev_n);
                const float e_r = lerpf_01_fb(196.0f, 254.0f, es_t);
                const float e_g = lerpf_01_fb(166.0f, 248.0f, es_t);
                const float e_b = lerpf_01_fb(248.0f, 255.0f, es_t);
                l_r = lerpf_01_fb(l_r, e_r, w_esc * 0.97f);
                l_g = lerpf_01_fb(l_g, e_g, w_esc * 0.97f);
                l_b = lerpf_01_fb(l_b, e_b, w_esc * 0.97f);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(124.0f, 92.0f, es_t), w_esc * 0.92f);
            }

            const float grain_scale = lerpf_01_fb(0.24f, 0.12f, w_night);
            float rgb[3]{
                lerpf_01_fb(base_rgb[0], l_r, 0.92f) * cavity_ao + grain * grain_scale,
                lerpf_01_fb(base_rgb[1], l_g, 0.92f) * cavity_ao + grain * grain_scale,
                lerpf_01_fb(base_rgb[2], l_b, 0.92f) * cavity_ao + grain * grain_scale
            };
            rough_val = lerpf_01_fb(rough_val, cloud_rough, 0.92f);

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

inline CelTexDiagCode execute_ultra_hot_jovian_albedo_compositor_oddq_17_fb(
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

    if (raw_elevation_m == nullptr || biome_id_array == nullptr || river_edge_mask_array == nullptr ||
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

    run_uhj_subpixel_composite_core_17_fb(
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

#endif // B_SYSTEM_FB_17_FB_ULTRA_HOT_JOVIAN_ALBEDO_COMPOSITOR_HPP
