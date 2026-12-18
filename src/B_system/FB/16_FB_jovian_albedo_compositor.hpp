// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef B_SYSTEM_FB_16_FB_JOVIAN_ALBEDO_COMPOSITOR_HPP
#define B_SYSTEM_FB_16_FB_JOVIAN_ALBEDO_COMPOSITOR_HPP

// ============================================================================
// B_system 天体13 (巨大ガス惑星・木星型 / Jovian) 4K 純粋 Albedo 合成 FB:
//   16_FB_jovian_albedo_compositor
// 責務:
//   - 単一 WebP 完結 (RGB = 純粋 Albedo + 無方向渦谷 AO <= 14%, Alpha = Roughness)
//   - [ID 94] アンモニア白雲ゾーン, [ID 95] 硫化水素アンモニウム褐色ベルト,
//     [ID 96] 超音速シアー波状乱流, [ID 97] 巨大反低気圧暴風渦・大赤斑,
//     [ID 98] 低気圧暗色バージ, [ID 99] 深部対流落雷煙突,
//     [ID 100] 5ミクロン赤外熱放射窓, [ID 101] 極域幾何学サイクロン群
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "01_FB_celestial_texture_compositor.hpp"
#include "04_FB_terran_albedo_compositor.hpp"

inline CelTexBiomePaletteST make_jovian_albedo_palette_16_fb() noexcept {
    CelTexBiomePaletteST pal = make_default_celestial_texture_palette_01_fb();

    assign_palette_slot_01_fb(pal,  94,  212, 196, 170,  234, 222, 198,  248, 242, 226,  196, 166); // Ammonia Cloud Zone
    assign_palette_slot_01_fb(pal,  95,  118,  66,  42,  156,  92,  58,  188, 122,  78,  198, 168); // Ammonium Brown Belt
    assign_palette_slot_01_fb(pal,  96,   96, 122, 152,  166, 156, 146,  222, 210, 190,  182, 150); // Supersonic Jet Shear
    assign_palette_slot_01_fb(pal,  97,  154,  48,  28,  208,  84,  42,  240, 144,  76,  174, 142); // Anticyclonic Megastorm
    assign_palette_slot_01_fb(pal,  98,   48,  44,  58,   88,  70,  66,  132,  98,  78,  186, 154); // Cyclonic Filament Barge
    assign_palette_slot_01_fb(pal,  99,  198, 224, 248,  232, 242, 252,  252, 254, 255,  162, 128); // Moist Convective Chimney
    assign_palette_slot_01_fb(pal, 100,   24,  28,  48,   66,  46,  52,  176,  86,  30,  156, 122); // Infrared Hot Spot
    assign_palette_slot_01_fb(pal, 101,   60, 104, 142,  106, 154, 188,  178, 214, 232,  184, 150); // Polar Geometric Cyclones
    return pal;
}

inline void run_jovian_subpixel_composite_core_16_fb(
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

            // 東西帯状ジェット気流の異方性乱流ワープ (サブナイキスト)
            const float n_macro_x = fbm2d_01_fb(ix * 0.24f, iy * 0.65f, seed_mx, 2);
            const float n_macro_y = fbm2d_01_fb(ix * 0.24f, iy * 0.65f, seed_my, 2);
            const float n_med_x   = fbm2d_01_fb(ix * 0.58f, iy * 1.32f, seed_wx, 2);
            const float n_med_y   = fbm2d_01_fb(ix * 0.58f, iy * 1.32f, seed_wy, 2);

            float dummy_dx = 0.0f, dummy_dy = 0.0f;
            const float n_detail = val_noise2d_grad_01_fb(ix * 1.15f, iy * 2.2f, seed_m1, dummy_dx, dummy_dy);
            const float n_grit   = val_noise2d_grad_01_fb(ix * 2.2f,  iy * 3.8f, seed_m2 ^ 0x517CC1B7U, dummy_dx, dummy_dy);

            const float rot_x = ix * 0.34f + 0.55f * n_macro_x + 0.18f * n_med_x;
            const float rot_y = iy * 1.12f + 0.38f * n_macro_y + 0.14f * n_med_y;

            const float warp_eff = std::max(0.50f, warp_amp * 2.2f);
            const float x_warp   = x_step + warp_eff * step_warp_x * (0.68f * n_macro_x + 0.32f * n_med_x);
            const float y_warp   = y_step + warp_eff * step_warp_y * (0.68f * n_macro_y + 0.32f * n_med_y);
            const HexTriSample01Fb tri_bio = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(x_warp, y_warp, width, height)
                                                 : sample_hex_triangle_01_fb(x_warp, y_warp, width, height);

            float w_zone = 0.0f, w_belt = 0.0f, w_shear = 0.0f, w_grs = 0.0f;
            float w_barge = 0.0f, w_chim = 0.0f, w_spot = 0.0f, w_polar = 0.0f;
            float grs_red_share = 0.0f;
            float grs_spiral_t  = 0.0f;

            for (int k = 0; k < 3; ++k) {
                const size_t  vi  = tri_bio.idx[k];
                const float   wl  = clamp01f_01_fb(tri_bio.w[k]);
                const uint8_t bid = static_cast<uint8_t>(biome_id_array[vi] & CEL_TEX_BIOME_MASK_7BIT);

                if (bid == 94U) w_zone += wl;
                else if (bid == 95U) w_belt += wl;
                else if (bid == 96U) w_shear += wl;
                else if (bid == 97U) {
                    w_grs += wl;
                    const float m_val = static_cast<float>(field.moisture_u8[vi]);
                    if (m_val >= 135.0f) {
                        grs_red_share += wl;
                        grs_spiral_t  += wl * clamp01f_01_fb((m_val - 175.0f) / 75.0f);
                    } else {
                        grs_spiral_t  += wl * clamp01f_01_fb((m_val - 18.0f) / 72.0f);
                    }
                }
                else if (bid == 98U) w_barge += wl;
                else if (bid == 99U) w_chim += wl;
                else if (bid == 100U) w_spot += wl;
                else if (bid == 101U) w_polar += wl;
            }
            const float is_red_grs = (w_grs > 0.001f) ? clamp01f_01_fb(grs_red_share / w_grs) : 0.0f;
            const float spiral_v   = (w_grs > 0.001f) ? clamp01f_01_fb(grs_spiral_t / w_grs) : 0.5f;

            const float elev_n = clamp01f_01_fb((elev_geo + 2600.0f) / 6200.0f);
            float base_rgb[3]{0.0f, 0.0f, 0.0f};
            float rough_val = 185.0f;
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
            const float grain     = (0.55f * n_detail + 0.45f * n_grit) * grain_amp * 0.08f;

            // サブナイキスト気流ストリーク・渦フィラメント
            const float wisp_f   = 0.5f + 0.5f * fbm2d_01_fb(rot_x * 1.05f, rot_y * 0.72f, seed_m1 ^ 0xA101U, 3);
            const float ribbon_f = ridged_fbm2d_scalar_04_fb(rot_x * 0.85f, rot_y * 0.85f, seed_rdg ^ 0xA102U);
            const float curl_s   = 0.5f + 0.5f * std::sin(elev_geo * 0.011f + wisp_f * 4.5f);

            // 1. 基底 [ID 94] アンモニア白雲ゾーン (象牙白・シャンパンゴールド帯状雲流 + 細筋マーブリング)
            const float zn_t = clamp01f_01_fb(0.50f * wisp_f + 0.50f * ribbon_f);
            float l_r = lerpf_01_fb(196.0f, 250.0f, zn_t);
            float l_g = lerpf_01_fb(178.0f, 244.0f, zn_t);
            float l_b = lerpf_01_fb(148.0f, 228.0f, zn_t);
            float cloud_rough = lerpf_01_fb(196.0f, 166.0f, zn_t);
            (void)w_zone;

            // 2. [ID 95] 硫化水素アンモニウム褐色ベルト (赤銅・テラコッタ縞帯 + 明暗筋渦)
            if (w_belt > 0.02f) {
                const float bl_t = clamp01f_01_fb(0.45f * wisp_f + 0.55f * ribbon_f);
                const float b_r = lerpf_01_fb(102.0f, 198.0f, bl_t);
                const float b_g = lerpf_01_fb( 54.0f, 132.0f, bl_t);
                const float b_b = lerpf_01_fb( 34.0f,  84.0f, bl_t);
                l_r = lerpf_01_fb(l_r, b_r, w_belt * 0.96f);
                l_g = lerpf_01_fb(l_g, b_g, w_belt * 0.96f);
                l_b = lerpf_01_fb(l_b, b_b, w_belt * 0.96f);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(198.0f, 168.0f, bl_t), w_belt * 0.88f);
            }

            // 3. [ID 96] 超音速シアー波状乱流帯 (青灰〜淡クリームのフェストーン波動)
            if (w_shear > 0.02f) {
                const float sh_t = clamp01f_01_fb(0.52f * ribbon_f + 0.48f * wisp_f);
                const float s_r = lerpf_01_fb( 92.0f, 224.0f, sh_t);
                const float s_g = lerpf_01_fb(118.0f, 212.0f, sh_t);
                const float s_b = lerpf_01_fb(150.0f, 190.0f, sh_t);
                l_r = lerpf_01_fb(l_r, s_r, w_shear * 0.95f);
                l_g = lerpf_01_fb(l_g, s_g, w_shear * 0.95f);
                l_b = lerpf_01_fb(l_b, s_b, w_shear * 0.95f);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(182.0f, 150.0f, sh_t), w_shear * 0.88f);
            }

            // 4. [ID 98] 低気圧性暗色フィラメント乱流・バージ
            if (w_barge > 0.02f) {
                const float bg_t = clamp01f_01_fb(0.60f * ribbon_f + 0.40f * wisp_f);
                const float k_r = lerpf_01_fb( 44.0f, 134.0f, bg_t);
                const float k_g = lerpf_01_fb( 42.0f,  98.0f, bg_t);
                const float k_b = lerpf_01_fb( 58.0f,  78.0f, bg_t);
                l_r = lerpf_01_fb(l_r, k_r, w_barge * 0.95f);
                l_g = lerpf_01_fb(l_g, k_g, w_barge * 0.95f);
                l_b = lerpf_01_fb(l_b, k_b, w_barge * 0.95f);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(186.0f, 154.0f, bg_t), w_barge * 0.88f);
            }

            // 5. [ID 97] 巨大反低気圧暴風渦: 大赤斑 (GRS) vs ホワイトオーバル群 (白斑楕円渦)
            if (w_grs > 0.02f) {
                const float ring_wave = 0.5f + 0.5f * std::sin(elev_geo * 0.015f + spiral_v * 6.28f + ribbon_f * 2.5f);
                const float gr_t = clamp01f_01_fb(0.42f * spiral_v + 0.36f * ring_wave + 0.22f * ribbon_f);
                // 大赤斑: 深紅の襟〜赤煉瓦〜朱橙の同心螺旋アイ
                const float r_r = lerpf_01_fb(132.0f, 238.0f, gr_t);
                const float r_g = lerpf_01_fb( 36.0f, 134.0f, gr_t);
                const float r_b = lerpf_01_fb( 22.0f,  72.0f, gr_t);
                // ホワイトオーバル: 陰影ある縁〜高輝度真珠白の渦巻コア
                const float ov_t = clamp01f_01_fb(0.45f * spiral_v + 0.35f * ring_wave + 0.20f * wisp_f);
                const float w_r = lerpf_01_fb(166.0f, 253.0f, ov_t);
                const float w_g = lerpf_01_fb(162.0f, 251.0f, ov_t);
                const float w_b = lerpf_01_fb(154.0f, 246.0f, ov_t);

                const float g_r = lerpf_01_fb(w_r, r_r, is_red_grs);
                const float g_g = lerpf_01_fb(w_g, r_g, is_red_grs);
                const float g_b = lerpf_01_fb(w_b, r_b, is_red_grs);
                const float mix_g = smoothstepf_01_fb(0.0f, 1.0f, w_grs) * 0.98f;
                l_r = lerpf_01_fb(l_r, g_r, mix_g);
                l_g = lerpf_01_fb(l_g, g_g, mix_g);
                l_b = lerpf_01_fb(l_b, g_b, mix_g);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(176.0f, 142.0f, gr_t), w_grs * 0.90f);
            }

            // 6. [ID 99] 深部対流・落雷積乱雲プルーム (純白電光クリーム〜淡青白楕円雲塊)
            if (w_chim > 0.02f) {
                const float ch_t = clamp01f_01_fb(0.55f * ribbon_f + 0.45f * elev_n);
                const float c_r = lerpf_01_fb(214.0f, 253.0f, ch_t);
                const float c_g = lerpf_01_fb(226.0f, 254.0f, ch_t);
                const float c_b = lerpf_01_fb(238.0f, 255.0f, ch_t);
                const float mix_c = smoothstepf_01_fb(0.0f, 1.0f, w_chim) * 0.96f;
                l_r = lerpf_01_fb(l_r, c_r, mix_c);
                l_g = lerpf_01_fb(l_g, c_g, mix_c);
                l_b = lerpf_01_fb(l_b, c_b, mix_c);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(162.0f, 128.0f, ch_t), w_chim * 0.90f);
            }

            // 7. [ID 100] 5ミクロン赤外線ホットスポット (青黒消散孔底から漏れる深部琥珀熱光)
            if (w_spot > 0.02f) {
                const float sp_t = clamp01f_01_fb(1.0f - clamp01f_01_fb((elev_geo + 2600.0f) / 1400.0f));
                const float ir_f = clamp01f_01_fb(sp_t * 0.65f + ribbon_f * 0.35f);
                const float i_r = lerpf_01_fb( 28.0f, 176.0f, ir_f);
                const float i_g = lerpf_01_fb( 30.0f,  84.0f, ir_f);
                const float i_b = lerpf_01_fb( 44.0f,  32.0f, ir_f);
                const float mix_s = smoothstepf_01_fb(0.0f, 1.0f, w_spot) * 0.94f;
                l_r = lerpf_01_fb(l_r, i_r, mix_s);
                l_g = lerpf_01_fb(l_g, i_g, mix_s);
                l_b = lerpf_01_fb(l_b, i_b, mix_s);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(156.0f, 122.0f, ir_f), w_spot * 0.90f);
            }

            // 8. [ID 101] 極域幾何学サイクロン群 (Juno サファイア青〜白縁の渦結晶)
            if (w_polar > 0.02f) {
                const float pl_t = clamp01f_01_fb(0.55f * curl_s + 0.45f * ribbon_f);
                const float p_r = lerpf_01_fb( 56.0f, 178.0f, pl_t);
                const float p_g = lerpf_01_fb(102.0f, 214.0f, pl_t);
                const float p_b = lerpf_01_fb(142.0f, 232.0f, pl_t);
                l_r = lerpf_01_fb(l_r, p_r, w_polar * 0.96f);
                l_g = lerpf_01_fb(l_g, p_g, w_polar * 0.96f);
                l_b = lerpf_01_fb(l_b, p_b, w_polar * 0.96f);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(184.0f, 150.0f, pl_t), w_polar * 0.90f);
            }

            float rgb[3]{
                lerpf_01_fb(base_rgb[0], l_r, 0.92f) * cavity_ao + grain * 0.30f,
                lerpf_01_fb(base_rgb[1], l_g, 0.92f) * cavity_ao + grain * 0.30f,
                lerpf_01_fb(base_rgb[2], l_b, 0.92f) * cavity_ao + grain * 0.30f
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

inline CelTexDiagCode execute_jovian_albedo_compositor_oddq_16_fb(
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

    run_jovian_subpixel_composite_core_16_fb(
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

#endif // B_SYSTEM_FB_16_FB_JOVIAN_ALBEDO_COMPOSITOR_HPP
