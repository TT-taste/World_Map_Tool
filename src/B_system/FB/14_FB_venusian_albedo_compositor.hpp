// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef B_SYSTEM_FB_14_FB_VENUSIAN_ALBEDO_COMPOSITOR_HPP
#define B_SYSTEM_FB_14_FB_VENUSIAN_ALBEDO_COMPOSITOR_HPP

// ============================================================================
// B_system 天体11 (超高圧温室・酸性惑星 / Venusian) 4K 純粋 Albedo 合成 FB:
//   14_FB_venusian_albedo_compositor
// 責務:
//   - 単一 WebP 完結 (RGB = 純粋 Albedo + 無方向谷底 AO <= 20%, Alpha = Roughness)
//   - [ID 78] 超臨界CO2研磨玄武岩低平原, [ID 79] コロナ環状陥没帯,
//     [ID 80] 破砕テセラ剪断高地, [ID 81] 粘性溶岩パンケーキドーム群,
//     [ID 82] 放射状ノバ断裂網 (+ 蛇行カナリ溶岩溝), [ID 83] 構造リフト大峡谷,
//     [ID 84] 重金属硫化物蒸着峰 (Apache Peak の暗黒超高頂露出含む)
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "01_FB_celestial_texture_compositor.hpp"
#include "04_FB_terran_albedo_compositor.hpp"

inline CelTexBiomePaletteST make_venusian_albedo_palette_14_fb() noexcept {
    CelTexBiomePaletteST pal = make_default_celestial_texture_palette_01_fb();

    assign_palette_slot_01_fb(pal, 78,   74,  56,  40,  104,  78,  52,  138, 102,  66,  218, 178); // Dense CO2 Basalt Planitia
    assign_palette_slot_01_fb(pal, 79,   88,  56,  36,  134,  84,  48,  176, 118,  66,  208, 158); // Corona Dynamic Complex
    assign_palette_slot_01_fb(pal, 80,  112,  82,  52,  156, 118,  78,  198, 158, 108,  228, 186); // Tessera Shear Highlands
    assign_palette_slot_01_fb(pal, 81,   58,  44,  36,   98,  68,  48,  138,  98,  66,  188, 138); // Pancake Lava Dome Fields
    assign_palette_slot_01_fb(pal, 82,   80,  42,  28,  138,  68,  34,  194,  98,  40,  196, 146); // Nova Radial Fracture Complex
    assign_palette_slot_01_fb(pal, 83,   38,  30,  28,   94,  68,  40,  156, 116,  58,  214, 166); // Fluidized Chasma Rift
    assign_palette_slot_01_fb(pal, 84,  118, 124, 136,  160, 166, 180,  192, 198, 210,  104,  72); // Metallic Frost Peak
    return pal;
}

inline void run_venusian_subpixel_composite_core_14_fb(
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
            float gx_geo   = 0.0f;
            float gy_geo   = 0.0f;
            for (int k = 0; k < 3; ++k) {
                const size_t vi = tri_geo.idx[k];
                const float  wk = tri_geo.w[k];
                elev_geo += wk * static_cast<float>(elevation_m[vi]);
                lap_geo  += wk * cache[vi].lap;
                gx_geo   += wk * cache[vi].gx;
                gy_geo   += wk * cache[vi].gy_img;
            }
            const float slope_geo = std::sqrt(gx_geo * gx_geo + gy_geo * gy_geo);

            const float ix = x_step * layout.noise_x_scale;
            const float iy = y_step * layout.noise_y_scale;

            const float n_macro_x = fbm2d_01_fb(ix * 0.40f, iy * 0.40f, seed_mx, 2);
            const float n_macro_y = fbm2d_01_fb(ix * 0.40f, iy * 0.40f, seed_my, 2);
            const float n_med_x   = fbm2d_01_fb(ix * 1.05f, iy * 1.05f, seed_wx, 2);
            const float n_med_y   = fbm2d_01_fb(ix * 1.05f, iy * 1.05f, seed_wy, 2);

            float dummy_dx = 0.0f, dummy_dy = 0.0f;
            const float n_detail = val_noise2d_grad_01_fb(ix * 2.1f, iy * 2.1f, seed_m1, dummy_dx, dummy_dy);
            const float n_grit   = val_noise2d_grad_01_fb(ix * 4.2f, iy * 4.2f, seed_m2 ^ 0x517CC1B7U, dummy_dx, dummy_dy);

            const float rot_x = ix * 0.80f - iy * 0.60f + 0.44f * n_macro_x + 0.16f * n_med_x;
            const float rot_y = ix * 0.60f + iy * 0.80f + 0.44f * n_macro_y + 0.16f * n_med_y;

            const float warp_eff = std::max(0.45f, warp_amp * 2.0f);
            const float x_warp   = x_step + warp_eff * step_warp_x * (0.64f * n_macro_x + 0.36f * n_med_x);
            const float y_warp   = y_step + warp_eff * step_warp_y * (0.64f * n_macro_y + 0.36f * n_med_y);
            const HexTriSample01Fb tri_bio = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(x_warp, y_warp, width, height)
                                                 : sample_hex_triangle_01_fb(x_warp, y_warp, width, height);

            float volc_lin   = 0.0f;
            float w_planitia = 0.0f;
            float w_corona   = 0.0f;
            float w_tessera  = 0.0f;
            float w_pancake  = 0.0f;
            float w_nova     = 0.0f;
            float w_chasma   = 0.0f;
            float w_frost    = 0.0f;

            for (int k = 0; k < 3; ++k) {
                const size_t  vi  = tri_bio.idx[k];
                const float   wl  = clamp01f_01_fb(tri_bio.w[k]);
                const uint8_t bid = static_cast<uint8_t>(biome_id_array[vi] & CEL_TEX_BIOME_MASK_7BIT);

                volc_lin += wl * static_cast<float>(field.volcanic_u8[vi]);
                if (bid == 78U) w_planitia += wl;
                else if (bid == 79U) w_corona += wl;
                else if (bid == 80U) w_tessera += wl;
                else if (bid == 81U) w_pancake += wl;
                else if (bid == 82U) w_nova += wl;
                else if (bid == 83U) w_chasma += wl;
                else if (bid == 84U) w_frost += wl;
            }

            const float elev_n = clamp01f_01_fb((elev_geo + 2600.0f) / 7400.0f);
            float base_rgb[3]{0.0f, 0.0f, 0.0f};
            float rough_val = 200.0f;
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

            const float cav_neg   = clamp01f_01_fb(-std::tanh(lap_geo * 1.45f));
            const float cavity_ao = 1.0f - cav_neg * std::min(0.20f, 0.12f + 0.08f * micro_str);
            const float grain     = (0.55f * n_detail + 0.45f * n_grit) * grain_amp * 0.14f;

            // サブナイキスト 4K 地質テクスチャ
            const float basalt_f = ridged_fbm2d_scalar_04_fb(rot_x * 0.56f, rot_y * 0.56f, seed_rdg ^ 0x8101U);
            const float wind_str = fbm2d_01_fb(rot_x * 0.30f + 0.25f * n_macro_x, rot_y * 0.95f, seed_m1 ^ 0x8102U, 2);
            const float dune_f   = 0.5f + 0.5f * wind_str;
            const float shear_a  = ridged_fbm2d_scalar_04_fb(rot_x * 1.05f + rot_y * 0.30f, rot_y * 1.02f - rot_x * 0.30f, seed_rdg ^ 0x8201U);
            const float shear_b  = ridged_fbm2d_scalar_04_fb(rot_x * 0.40f - rot_y * 0.98f, rot_y * 0.40f + rot_x * 0.98f, seed_rdg ^ 0x8202U);
            const float fissures = 1.0f - smoothstepf_01_fb(0.08f, 0.28f, std::abs(fbm2d_01_fb(rot_x * 0.78f, rot_y * 0.78f, seed_m2 ^ 0x8301U, 3)));

            // 1. 基底 [ID 78] 超臨界CO2風成玄武岩低平原 (滑らかな暗褐色玄武岩と風成砂丘リップル)
            const float pl_t = clamp01f_01_fb(0.38f * basalt_f + 0.62f * dune_f);
            float l_r = lerpf_01_fb( 64.0f, 128.0f, pl_t);
            float l_g = lerpf_01_fb( 48.0f,  94.0f, pl_t);
            float l_b = lerpf_01_fb( 34.0f,  60.0f, pl_t);
            float land_rough = lerpf_01_fb(222.0f, 184.0f, pl_t);
            (void)w_planitia;

            // 2. [ID 80] 破砕テセラ剪断高地 (二軸交差断層と黄金茶岩盤尾根)
            if (w_tessera > 0.02f) {
                const float fab = clamp01f_01_fb(0.52f * shear_a + 0.48f * shear_b);
                const float ts_r = lerpf_01_fb(118.0f, 204.0f, fab);
                const float ts_g = lerpf_01_fb( 86.0f, 162.0f, fab);
                const float ts_b = lerpf_01_fb( 54.0f, 112.0f, fab);
                l_r = lerpf_01_fb(l_r, ts_r, w_tessera * 0.96f);
                l_g = lerpf_01_fb(l_g, ts_g, w_tessera * 0.96f);
                l_b = lerpf_01_fb(l_b, ts_b, w_tessera * 0.96f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(226.0f, 184.0f, fab), w_tessera * 0.90f);
            }

            // 3. [ID 79] コロナ環状陥没構造 (周囲溶岩原へ漸移する焼灼アンバー)
            if (w_corona > 0.02f) {
                const float co_blend = smoothstepf_01_fb(0.08f, 0.92f, w_corona) * (0.76f + 0.24f * dune_f);
                const float co_f = clamp01f_01_fb(0.45f * fissures + 0.55f * shear_a);
                const float c_r = lerpf_01_fb( 86.0f, 178.0f, co_f);
                const float c_g = lerpf_01_fb( 54.0f, 118.0f, co_f);
                const float c_b = lerpf_01_fb( 34.0f,  64.0f, co_f);
                l_r = lerpf_01_fb(l_r, c_r, co_blend * 0.92f);
                l_g = lerpf_01_fb(l_g, c_g, co_blend * 0.92f);
                l_b = lerpf_01_fb(l_b, c_b, co_blend * 0.92f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(208.0f, 158.0f, co_f), co_blend * 0.86f);
            }

            // 4. [ID 81] パンケーキ溶岩ドーム群 (平滑玄武岩平板 + 周囲との漸移馴染み)
            if (w_pancake > 0.02f) {
                const float pk_blend = smoothstepf_01_fb(0.10f, 0.90f, w_pancake);
                const float dome_f = clamp01f_01_fb(0.32f * fissures + 0.68f * (0.5f + 0.5f * n_detail));
                const float d_r = lerpf_01_fb( 52.0f, 118.0f, dome_f);
                const float d_g = lerpf_01_fb( 38.0f,  84.0f, dome_f);
                const float d_b = lerpf_01_fb( 32.0f,  58.0f, dome_f);
                l_r = lerpf_01_fb(l_r, d_r, pk_blend * 0.90f);
                l_g = lerpf_01_fb(l_g, d_g, pk_blend * 0.90f);
                l_b = lerpf_01_fb(l_b, d_b, pk_blend * 0.90f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(180.0f, 132.0f, dome_f), pk_blend * 0.88f);
            }

            // 5. [ID 82] 放射状ノバ断裂網 (深赤溶岩断裂 + 暗黒玄武岩縁)
            if (w_nova > 0.02f || volc_lin > 175.0f) {
                const float n_f = clamp01f_01_fb(std::pow(fissures, 1.25f) * 0.72f + basalt_f * 0.28f);
                const float nv_cov = clamp01f_01_fb(std::max(smoothstepf_01_fb(0.08f, 0.92f, w_nova) * 0.92f,
                                                             smoothstepf_01_fb(175.0f, 240.0f, volc_lin) * 0.68f));
                const float n_r = lerpf_01_fb( 76.0f, 200.0f, n_f);
                const float n_g = lerpf_01_fb( 38.0f,  98.0f, n_f);
                const float n_b = lerpf_01_fb( 26.0f,  38.0f, n_f);
                l_r = lerpf_01_fb(l_r, n_r, nv_cov);
                l_g = lerpf_01_fb(l_g, n_g, nv_cov);
                l_b = lerpf_01_fb(l_b, n_b, nv_cov);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(196.0f, 142.0f, n_f), nv_cov * 0.88f);
            }

            // 6. [ID 83] 構造リフト大峡谷 (チャコール谷底 + 落ち着いた黄土色壁面)
            if (w_chasma > 0.02f) {
                const float ch_blend = smoothstepf_01_fb(0.08f, 0.92f, w_chasma);
                const float ch_f = clamp01f_01_fb(0.45f * fissures + 0.55f * shear_b);
                const float ch_r = lerpf_01_fb( 36.0f, 152.0f, ch_f);
                const float ch_g = lerpf_01_fb( 28.0f, 114.0f, ch_f);
                const float ch_b = lerpf_01_fb( 26.0f,  58.0f, ch_f);
                l_r = lerpf_01_fb(l_r, ch_r, ch_blend * 0.94f);
                l_g = lerpf_01_fb(l_g, ch_g, ch_blend * 0.94f);
                l_b = lerpf_01_fb(l_b, ch_b, ch_blend * 0.94f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(214.0f, 166.0f, ch_f), ch_blend * 0.90f);
            }

            // 7. [ID 84] 重金属硫化物 (PbS/Bi2S3) 金属霜: 急斜面では剥がれ、稜線・谷筋へ積もる勾配連動マスク
            if (w_frost > 0.02f) {
                const float slope_keep  = 1.0f - smoothstepf_01_fb(120.0f, 360.0f, slope_geo);
                const float ridge_gully = clamp01f_01_fb(0.38f + 0.50f * std::tanh(std::abs(lap_geo) * 2.0f) + 0.25f * shear_a);
                const float frost_cov   = smoothstepf_01_fb(0.10f, 0.88f, w_frost)
                                        * clamp01f_01_fb(slope_keep * (0.42f + 0.72f * ridge_gully) + 0.10f * n_detail);
                const float fr_t = clamp01f_01_fb(0.55f * shear_a + 0.45f * (0.5f + 0.5f * n_detail));
                float fr_r = lerpf_01_fb(116.0f, 196.0f, fr_t);
                float fr_g = lerpf_01_fb(122.0f, 202.0f, fr_t);
                float fr_b = lerpf_01_fb(136.0f, 214.0f, fr_t);
                float fr_rough = lerpf_01_fb(106.0f, 74.0f, fr_t);
                const float apache = smoothstepf_01_fb(4350.0f, 5150.0f, elev_geo);
                if (apache > 0.02f) {
                    fr_r = lerpf_01_fb(fr_r, 46.0f, apache * 0.86f);
                    fr_g = lerpf_01_fb(fr_g, 42.0f, apache * 0.86f);
                    fr_b = lerpf_01_fb(fr_b, 44.0f, apache * 0.86f);
                    fr_rough = lerpf_01_fb(fr_rough, 185.0f, apache * 0.86f);
                }
                l_r = lerpf_01_fb(l_r, fr_r, frost_cov);
                l_g = lerpf_01_fb(l_g, fr_g, frost_cov);
                l_b = lerpf_01_fb(l_b, fr_b, frost_cov);
                land_rough = lerpf_01_fb(land_rough, fr_rough, frost_cov * 0.92f);
            }

            float rgb[3]{
                lerpf_01_fb(base_rgb[0], l_r, 0.92f) * cavity_ao + grain * 0.36f,
                lerpf_01_fb(base_rgb[1], l_g, 0.92f) * cavity_ao + grain * 0.36f,
                lerpf_01_fb(base_rgb[2], l_b, 0.92f) * cavity_ao + grain * 0.36f
            };
            rough_val = lerpf_01_fb(rough_val, land_rough, 0.92f);

            // 8. Baltis Vallis 蛇行カナリ溶岩溝 (3D 凹みに収まる暗い赤熱侵食グラデーション)
            float riv_cov = 0.0f, bank_cov = 0.0f, valley_cov = 0.0f;
            eval_terran_river_coverage_04_fb(
                x_step, y_step, width, height, tri_geo, elevation_m, field, cache, cfg, layout,
                riv_cov, bank_cov, valley_cov
            );
            if (valley_cov > 0.01f) {
                const float bk = clamp01f_01_fb(valley_cov * 0.50f + bank_cov * 0.65f);
                rgb[0] = lerpf_01_fb(rgb[0], 38.0f, bk);
                rgb[1] = lerpf_01_fb(rgb[1], 27.0f, bk);
                rgb[2] = lerpf_01_fb(rgb[2], 22.0f, bk);
                rough_val = lerpf_01_fb(rough_val, 224.0f, bk * 0.55f);
            }
            if (riv_cov > 0.02f) {
                const float heat = clamp01f_01_fb(std::pow(riv_cov, 1.35f) * (0.72f + 0.28f * (0.5f + 0.5f * n_detail)));
                const float flow_r = lerpf_01_fb( 68.0f, 178.0f, heat);
                const float flow_g = lerpf_01_fb( 28.0f,  66.0f, heat);
                const float flow_b = lerpf_01_fb( 18.0f,  26.0f, heat);
                rgb[0] = lerpf_01_fb(rgb[0], flow_r, riv_cov * 0.92f);
                rgb[1] = lerpf_01_fb(rgb[1], flow_g, riv_cov * 0.92f);
                rgb[2] = lerpf_01_fb(rgb[2], flow_b, riv_cov * 0.92f);
                rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(162.0f, 118.0f, heat), riv_cov * 0.85f);
                if (riv_cov >= 0.35f) ++out_river_pixels;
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

inline CelTexDiagCode execute_venusian_albedo_compositor_oddq_14_fb(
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

    run_venusian_subpixel_composite_core_14_fb(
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

#endif // B_SYSTEM_FB_14_FB_VENUSIAN_ALBEDO_COMPOSITOR_HPP
