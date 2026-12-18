// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef B_SYSTEM_FB_13_FB_LAVA_ALBEDO_COMPOSITOR_HPP
#define B_SYSTEM_FB_13_FB_LAVA_ALBEDO_COMPOSITOR_HPP

// ============================================================================
// B_system 天体10 (超高温溶融マグマ圏 / Lava World) 4K 純粋 Albedo 合成 FB:
//   13_FB_lava_albedo_compositor
// 責務:
//   - 単一 WebP 完結 (RGB = 純粋 Albedo + 無方向谷底 AO <= 20%, Alpha = Roughness)
//   - [ID 71] 融解珪酸塩マグマオーシャン (玄武岩薄殻プレートと対流白熱亀裂)
//   - [ID 72] パホホイ縄状溶岩岸, [ID 73] 急冷黒曜石ビトロファイア平原,
//     [ID 74] 珪酸塩鉱物降雨・火砕孔帯, [ID 75] 溶岩瀑布キャニオン (+ 溶岩流路),
//     [ID 76] カルデラ溶岩湖, [ID 77] 難揮発性(Ca/Al/Ti)焦土台地
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "01_FB_celestial_texture_compositor.hpp"
#include "04_FB_terran_albedo_compositor.hpp"

inline CelTexBiomePaletteST make_lava_albedo_palette_13_fb() noexcept {
    CelTexBiomePaletteST pal = make_default_celestial_texture_palette_01_fb();

    assign_palette_slot_01_fb(pal, 71,  188,  58,  12,  238, 108,  22,  255, 178,  58,  160, 108); // Silicate Magma Ocean
    assign_palette_slot_01_fb(pal, 72,   32,  26,  28,   74,  38,  24,  188,  72,  22,  166, 122); // Pahoehoe Lava Crust Margin
    assign_palette_slot_01_fb(pal, 73,   24,  22,  34,   40,  36,  54,   64,  58,  82,  140, 108); // Obsidian Vitrophyre Plain
    assign_palette_slot_01_fb(pal, 74,   68,  46,  42,  112,  70,  52,  186,  98,  44,  224, 186); // Pyroclastic Vent Rock Rain
    assign_palette_slot_01_fb(pal, 75,  142,  58,  24,  218,  96,  28,  252, 166,  48,  176, 118); // Lava Chasm Cataracts
    assign_palette_slot_01_fb(pal, 76,  196,  72,  18,  240, 126,  28,  255, 194,  64,  136,  96); // Caldera Lava Sinks
    assign_palette_slot_01_fb(pal, 77,   98,  86,  82,  138, 122, 112,  184, 164, 146,  198, 158); // Condensed Heavy-Metal Highlands
    return pal;
}

inline float domain_magma_2d_13_fb(
    float px,
    float py,
    uint32_t seed32
) noexcept {
    const float w1 = fbm2d_01_fb(px * 0.62f, py * 0.62f, seed32 ^ 0x13579BDFU, 2);
    const float w2 = fbm2d_01_fb(px * 0.62f, py * 0.62f, seed32 ^ 0x2468ACE0U, 2);
    const float v1 = ridged_fbm2d_scalar_04_fb(px + 0.48f * w1, py + 0.48f * w2, seed32 ^ 0x9E3779B9U);
    const float v2 = fbm2d_01_fb(px * 1.25f - 0.30f * w2, py * 1.25f + 0.30f * w1, seed32 ^ 0x7F4A7C15U, 2);
    return clamp01f_01_fb(v1 * 0.62f + (0.5f + 0.5f * v2) * 0.38f);
}

inline void run_lava_subpixel_composite_core_13_fb(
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
            const float n_med_x   = fbm2d_01_fb(ix * 1.12f, iy * 1.12f, seed_wx, 2);
            const float n_med_y   = fbm2d_01_fb(ix * 1.12f, iy * 1.12f, seed_wy, 2);

            float dummy_dx = 0.0f, dummy_dy = 0.0f;
            const float n_detail = val_noise2d_grad_01_fb(ix * 2.2f, iy * 2.2f, seed_m1, dummy_dx, dummy_dy);
            const float n_grit   = val_noise2d_grad_01_fb(ix * 4.4f, iy * 4.4f, seed_m2 ^ 0x517CC1B7U, dummy_dx, dummy_dy);
            const float n_fine   = val_noise2d_grad_01_fb(ix * 7.5f, iy * 7.5f, seed_m2, dummy_dx, dummy_dy);

            const float rot_x = ix * 0.80f - iy * 0.60f + 0.46f * n_macro_x + 0.16f * n_med_x;
            const float rot_y = ix * 0.60f + iy * 0.80f + 0.46f * n_macro_y + 0.16f * n_med_y;

            const float warp_eff = std::max(0.45f, warp_amp * 2.0f);
            const float x_warp   = x_step + warp_eff * step_warp_x * (0.64f * n_macro_x + 0.36f * n_med_x);
            const float y_warp   = y_step + warp_eff * step_warp_y * (0.64f * n_macro_y + 0.36f * n_med_y);
            const HexTriSample01Fb tri_bio = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(x_warp, y_warp, width, height)
                                                 : sample_hex_triangle_01_fb(x_warp, y_warp, width, height);

            float volc_lin   = 0.0f;
            float moist_lin  = 0.0f;
            float w_ocean    = 0.0f;
            float w_pahoehoe = 0.0f;
            float w_obsidian = 0.0f;
            float w_pyro     = 0.0f;
            float w_chasm    = 0.0f;
            float w_caldera  = 0.0f;
            float w_high     = 0.0f;

            for (int k = 0; k < 3; ++k) {
                const size_t  vi  = tri_bio.idx[k];
                const float   wl  = clamp01f_01_fb(tri_bio.w[k]);
                const uint8_t bid = static_cast<uint8_t>(biome_id_array[vi] & CEL_TEX_BIOME_MASK_7BIT);

                volc_lin  += wl * static_cast<float>(field.volcanic_u8[vi]);
                moist_lin += wl * static_cast<float>(field.moisture_u8[vi]);

                if (bid == 71U) w_ocean += wl;
                else if (bid == 72U) w_pahoehoe += wl;
                else if (bid == 73U) w_obsidian += wl;
                else if (bid == 74U) w_pyro += wl;
                else if (bid == 75U) w_chasm += wl;
                else if (bid == 76U) w_caldera += wl;
                else if (bid == 77U) w_high += wl;
            }

            const float elev_n = clamp01f_01_fb((elev_geo + 3400.0f) / 7600.0f);
            float base_rgb[3]{0.0f, 0.0f, 0.0f};
            float rough_val = 165.0f;
            {
                float b_r = 0.0f, min_r = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    const float   wk  = clamp01f_01_fb(tri_bio.w[k]);
                    const uint8_t mid = static_cast<uint8_t>(biome_id_array[tri_bio.idx[k]] & CEL_TEX_BIOME_MASK_7BIT);
                    const CelTexBiomeColorEntryST& e = palette.entries[mid];
                    for (int c = 0; c < 3; ++c) {
                        base_rgb[c] += wk * lerpf_01_fb(static_cast<float>(e.midtone_rgb[c]), static_cast<float>(e.highlight_rgb[c]), elev_n * 0.42f);
                    }
                    b_r   += wk * static_cast<float>(e.base_roughness_u8);
                    min_r += wk * static_cast<float>(e.min_roughness_u8);
                }
                rough_val = lerpf_01_fb(b_r, min_r, elev_n * 0.30f);
            }

            const float cav_neg   = clamp01f_01_fb(-std::tanh(lap_geo * 1.55f));
            const float cavity_ao = 1.0f - cav_neg * std::min(0.20f, 0.12f + 0.08f * micro_str);
            const float grain     = (0.45f * n_detail + 0.35f * n_grit + 0.20f * n_fine) * grain_amp * 0.075f;

            // サブナイキスト 4K 空間周波数 (0.34..1.05 / hex: 砂嵐抑止＋滑らかな対流溶岩紋様)
            const float conv_sw = domain_magma_2d_13_fb(rot_x * 0.36f, rot_y * 0.36f, seed_m1 ^ 0x7101U);
            const float cracks  = 1.0f - smoothstepf_01_fb(0.06f, 0.28f, std::abs(fbm2d_01_fb(rot_x * 0.54f, rot_y * 0.54f, seed_rdg ^ 0x7102U, 3)));
            const float basalt_f = ridged_fbm2d_scalar_04_fb(rot_x * 0.48f, rot_y * 0.48f, seed_rdg ^ 0x7301U);

            // 1. 基本基底: [ID 73] 急冷黒曜石ガラス砂漠・ビトロファイア平原 (紫黒光沢コンコイド組織)
            const float obs_t = clamp01f_01_fb(0.55f * basalt_f + 0.45f * (0.5f + 0.5f * n_detail));
            float l_r = lerpf_01_fb(22.0f, 64.0f, obs_t);
            float l_g = lerpf_01_fb(20.0f, 58.0f, obs_t);
            float l_b = lerpf_01_fb(32.0f, 82.0f, obs_t);
            float land_rough = lerpf_01_fb(142.0f, 108.0f, obs_t);
            (void)w_obsidian;

            // 2. [ID 77] 強熱照射・難揮発性焦土台地 (Ca/Al/Ti 高融点金属酸化物スラグ高地)
            if (w_high > 0.02f) {
                const float hi_m = clamp01f_01_fb(0.45f * basalt_f + 0.35f * conv_sw + 0.20f * (0.5f + 0.5f * n_grit));
                const float h_r  = lerpf_01_fb( 96.0f, 186.0f, hi_m);
                const float h_g  = lerpf_01_fb( 84.0f, 164.0f, hi_m);
                const float h_b  = lerpf_01_fb( 80.0f, 146.0f, hi_m);
                l_r = lerpf_01_fb(l_r, h_r, w_high * 0.96f);
                l_g = lerpf_01_fb(l_g, h_g, w_high * 0.96f);
                l_b = lerpf_01_fb(l_b, h_b, w_high * 0.96f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(198.0f, 158.0f, hi_m), w_high * 0.90f);
            }

            // 3. [ID 74] 珪酸塩鉱物降雨・火砕凝結フロント (焼灰と白熱鉱物雨ストリーク)
            const float pyro_cov = clamp01f_01_fb(std::max(w_pyro * 0.96f, smoothstepf_01_fb(125.0f, 235.0f, moist_lin) * 0.72f));
            if (pyro_cov > 0.02f) {
                const float rain_s = clamp01f_01_fb(0.50f * cracks + 0.50f * conv_sw);
                const float p_r = lerpf_01_fb( 72.0f, 204.0f, rain_s);
                const float p_g = lerpf_01_fb( 48.0f, 108.0f, rain_s);
                const float p_b = lerpf_01_fb( 44.0f,  48.0f, rain_s);
                l_r = lerpf_01_fb(l_r, p_r, pyro_cov);
                l_g = lerpf_01_fb(l_g, p_g, pyro_cov);
                l_b = lerpf_01_fb(l_b, p_b, pyro_cov);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(222.0f, 184.0f, rain_s), pyro_cov * 0.88f);
            }

            // 4. [ID 71] 融解珪酸塩マグマオーシャン (濃黒玄武岩冷却地殻プレートを貫く白熱対流マグマ裂罅)
            if (w_ocean > 0.02f) {
                const float hot_seam = clamp01f_01_fb(std::pow(cracks, 1.35f) * 0.85f + conv_sw * 0.25f);
                const float plate_m  = clamp01f_01_fb(conv_sw * 0.65f + basalt_f * 0.35f);
                // 対流プレート底 (暗黒玄武岩スラグ) + 白熱上昇マグマシーム (橙黄)
                const float o_r = lerpf_01_fb(lerpf_01_fb( 26.0f,  84.0f, plate_m), 255.0f, hot_seam);
                const float o_g = lerpf_01_fb(lerpf_01_fb( 12.0f,  24.0f, plate_m), lerpf_01_fb(116.0f, 198.0f, hot_seam), hot_seam);
                const float o_b = lerpf_01_fb(lerpf_01_fb( 12.0f,  16.0f, plate_m), lerpf_01_fb( 14.0f,  72.0f, hot_seam), hot_seam);
                l_r = lerpf_01_fb(l_r, o_r, w_ocean * 0.96f);
                l_g = lerpf_01_fb(l_g, o_g, w_ocean * 0.96f);
                l_b = lerpf_01_fb(l_b, o_b, w_ocean * 0.96f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(172.0f, 108.0f, hot_seam), w_ocean * 0.92f);
            }

            // 5. [ID 72] 半凝固パホホイ溶岩岸 (縄状玄武岩黒殻 + 赤熱ヒビ割れ)
            if (w_pahoehoe > 0.02f) {
                const float rope_f = clamp01f_01_fb(0.55f * ridged_fbm2d_scalar_04_fb(rot_x * 1.15f, rot_y * 1.15f, seed_rdg ^ 0x7201U) + 0.45f * cracks);
                const float glow_c = smoothstepf_01_fb(0.52f, 0.92f, cracks);
                float k_r = lerpf_01_fb( 28.0f,  72.0f, rope_f);
                float k_g = lerpf_01_fb( 24.0f,  40.0f, rope_f);
                float k_b = lerpf_01_fb( 26.0f,  34.0f, rope_f);
                k_r = lerpf_01_fb(k_r, 232.0f, glow_c * 0.85f);
                k_g = lerpf_01_fb(k_g,  92.0f, glow_c * 0.85f);
                k_b = lerpf_01_fb(k_b,  24.0f, glow_c * 0.85f);
                l_r = lerpf_01_fb(l_r, k_r, w_pahoehoe * 0.96f);
                l_g = lerpf_01_fb(l_g, k_g, w_pahoehoe * 0.96f);
                l_b = lerpf_01_fb(l_b, k_b, w_pahoehoe * 0.96f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(166.0f, 122.0f, glow_c), w_pahoehoe * 0.90f);
            }

            // 6. [ID 75] 地溝裂け目 ＆ [ID 76] 扇状溶岩流ローブ (冷却黒縁〜中心白熱流線グラデーション)
            const float cat_cov = clamp01f_01_fb(std::max(w_chasm, w_caldera));
            if (cat_cov > 0.02f || volc_lin > 185.0f) {
                const float flow_vein = clamp01f_01_fb(cracks * 0.58f + conv_sw * 0.42f);
                const float core_heat = smoothstepf_01_fb(0.28f, 0.88f, cat_cov) * (0.45f + 0.55f * flow_vein);
                const float m_eff = clamp01f_01_fb(std::max(smoothstepf_01_fb(0.0f, 1.0f, cat_cov) * 0.96f,
                                                            smoothstepf_01_fb(185.0f, 248.0f, volc_lin) * 0.65f));
                // 外縁の黒化冷却クラスト (48,22,22) -> 深紅溶岩 (188,52,18) -> 中心白熱 (255,192,62)
                float v_r = lerpf_01_fb( 48.0f, 208.0f, clamp01f_01_fb(core_heat * 1.4f));
                float v_g = lerpf_01_fb( 22.0f,  64.0f, clamp01f_01_fb(core_heat * 1.4f));
                float v_b = lerpf_01_fb( 22.0f,  18.0f, clamp01f_01_fb(core_heat * 1.4f));
                const float incandescent = smoothstepf_01_fb(0.45f, 0.92f, core_heat);
                v_r = lerpf_01_fb(v_r, 255.0f, incandescent);
                v_g = lerpf_01_fb(v_g, 192.0f, incandescent);
                v_b = lerpf_01_fb(v_b,  62.0f, incandescent);
                l_r = lerpf_01_fb(l_r, v_r, m_eff);
                l_g = lerpf_01_fb(l_g, v_g, m_eff);
                l_b = lerpf_01_fb(l_b, v_b, m_eff);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(172.0f, 98.0f, core_heat), m_eff * 0.92f);
            }

            float rgb[3]{
                lerpf_01_fb(base_rgb[0], l_r, 0.92f) * cavity_ao + grain * 0.38f,
                lerpf_01_fb(base_rgb[1], l_g, 0.92f) * cavity_ao + grain * 0.38f,
                lerpf_01_fb(base_rgb[2], l_b, 0.92f) * cavity_ao + grain * 0.38f
            };
            rough_val = lerpf_01_fb(rough_val, land_rough, 0.92f);

            // 7. 灼熱珪酸塩溶岩流路 (river_edge_mask_array) 描画
            float riv_cov = 0.0f, bank_cov = 0.0f, valley_cov = 0.0f;
            eval_terran_river_coverage_04_fb(
                x_step, y_step, width, height, tri_geo, elevation_m, field, cache, cfg, layout,
                riv_cov, bank_cov, valley_cov
            );
            if (valley_cov > 0.01f && w_ocean < 0.50f) {
                const float bk = bank_cov * 0.55f * (1.0f - w_ocean);
                rgb[0] = lerpf_01_fb(rgb[0], 54.0f, bk);
                rgb[1] = lerpf_01_fb(rgb[1], 34.0f, bk);
                rgb[2] = lerpf_01_fb(rgb[2], 32.0f, bk);
            }
            if (riv_cov > 0.02f && w_ocean < 0.65f) {
                const float rc = riv_cov * (1.0f - w_ocean);
                rgb[0] = lerpf_01_fb(rgb[0], 250.0f, rc);
                rgb[1] = lerpf_01_fb(rgb[1], 124.0f, rc);
                rgb[2] = lerpf_01_fb(rgb[2],  28.0f, rc);
                rough_val = lerpf_01_fb(rough_val, 112.0f, rc * 0.90f);
                if (rc >= 0.35f) ++out_river_pixels;
            }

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

inline CelTexDiagCode execute_lava_albedo_compositor_oddq_13_fb(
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

    run_lava_subpixel_composite_core_13_fb(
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

#endif // B_SYSTEM_FB_13_FB_LAVA_ALBEDO_COMPOSITOR_HPP
