// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef B_SYSTEM_FB_18_FB_URANIAN_ALBEDO_COMPOSITOR_HPP
#define B_SYSTEM_FB_18_FB_URANIAN_ALBEDO_COMPOSITOR_HPP

// ============================================================================
// B_system 天体15 (巨大氷惑星・海王星/天王星型 / Uranian) 4K 純粋 Albedo 合成 FB:
//   18_FB_uranian_albedo_compositor
// 責務:
//   - 単一 WebP 完結 (RGB = 純粋 Albedo + 無方向渦谷 AO <= 14%, Alpha = Roughness)
//   - [ID 110] メタン光化学煙霧, [ID 111] 高層メタン氷晶巻雲・スクーター白雲,
//     [ID 112] 硫化水素凝縮厚雲平原, [ID 113] 大暗斑暴風循環陥没渦,
//     [ID 114] 超音速逆行赤道ジェット, [ID 115] 極域環状カラー・温和極渦,
//     [ID 116] ダイヤモンド結晶降雨遷移層, [ID 117] 深部超臨界水イオン海洋底
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "01_FB_celestial_texture_compositor.hpp"
#include "04_FB_terran_albedo_compositor.hpp"

inline CelTexBiomePaletteST make_uranian_albedo_palette_18_fb() noexcept {
    CelTexBiomePaletteST pal = make_default_celestial_texture_palette_01_fb();

    assign_palette_slot_01_fb(pal, 110,   54, 146, 206,   74, 168, 220,  110, 198, 238,  178, 144); // Photochemical Methane Haze
    assign_palette_slot_01_fb(pal, 111,  212, 234, 248,  238, 247, 255,  252, 254, 255,  148, 114); // Methane Cirrus Spires
    assign_palette_slot_01_fb(pal, 112,   90, 170, 200,  112, 190, 216,  144, 214, 232,  184, 150); // Hydrogen Sulfide Cloud
    assign_palette_slot_01_fb(pal, 113,   20,  46,  98,   30,  61, 122,   48,  90, 158,  166, 130); // Great Dark Spot
    assign_palette_slot_01_fb(pal, 114,   36, 102, 164,   52, 120, 184,   84, 158, 214,  170, 134); // Retrograde Equatorial Jet
    assign_palette_slot_01_fb(pal, 115,  132, 196, 214,  152, 214, 228,  186, 232, 242,  174, 140); // Polar Collar Vortex
    assign_palette_slot_01_fb(pal, 116,   18,  30,  72,   24,  38,  84,   38,  58, 116,  154, 118); // Diamond Rain Transition
    assign_palette_slot_01_fb(pal, 117,   10,  18,  44,   14,  24,  56,   24,  42,  86,  128,  96); // Supercritical Water Ocean
    return pal;
}

inline void run_uranian_subpixel_composite_core_18_fb(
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

            const float n_macro_x = fbm2d_01_fb(ix * 0.28f, iy * 0.56f, seed_mx, 2);
            const float n_macro_y = fbm2d_01_fb(ix * 0.28f, iy * 0.56f, seed_my, 2);
            const float n_med_x   = fbm2d_01_fb(ix * 0.65f, iy * 1.15f, seed_wx, 2);
            const float n_med_y   = fbm2d_01_fb(ix * 0.65f, iy * 1.15f, seed_wy, 2);

            float dummy_dx = 0.0f, dummy_dy = 0.0f;
            const float n_detail = val_noise2d_grad_01_fb(ix * 1.35f, iy * 2.0f, seed_m1, dummy_dx, dummy_dy);
            const float n_grit   = val_noise2d_grad_01_fb(ix * 2.5f,  iy * 3.5f, seed_m2 ^ 0x517CC1B7U, dummy_dx, dummy_dy);

            const float rot_x = ix * 0.42f + 0.50f * n_macro_x + 0.18f * n_med_x;
            const float rot_y = iy * 0.96f + 0.38f * n_macro_y + 0.15f * n_med_y;

            const float warp_eff = std::max(0.55f, warp_amp * 2.3f);
            const float x_warp   = x_step + warp_eff * step_warp_x * (0.66f * n_macro_x + 0.34f * n_med_x);
            const float y_warp   = y_step + warp_eff * step_warp_y * (0.66f * n_macro_y + 0.34f * n_med_y);
            const HexTriSample01Fb tri_bio = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(x_warp, y_warp, width, height)
                                                 : sample_hex_triangle_01_fb(x_warp, y_warp, width, height);

            float w_haze = 0.0f, w_cirrus = 0.0f, w_h2s = 0.0f, w_gds = 0.0f;
            float w_jet = 0.0f, w_polar = 0.0f, w_dia = 0.0f, w_ocean = 0.0f;

            for (int k = 0; k < 3; ++k) {
                const size_t  vi  = tri_bio.idx[k];
                const float   wl  = clamp01f_01_fb(tri_bio.w[k]);
                const uint8_t bid = static_cast<uint8_t>(biome_id_array[vi] & CEL_TEX_BIOME_MASK_7BIT);

                if (bid == 110U) w_haze += wl;
                else if (bid == 111U) w_cirrus += wl;
                else if (bid == 112U) w_h2s += wl;
                else if (bid == 113U) w_gds += wl;
                else if (bid == 114U) w_jet += wl;
                else if (bid == 115U) w_polar += wl;
                else if (bid == 116U) w_dia += wl;
                else if (bid == 117U) w_ocean += wl;
            }

            const float elev_n = clamp01f_01_fb((elev_geo + 3800.0f) / 7000.0f);
            float base_rgb[3]{0.0f, 0.0f, 0.0f};
            float rough_val = 168.0f;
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
                rough_val = lerpf_01_fb(b_r, min_r, elev_n * 0.28f);
            }

            const float cav_neg   = clamp01f_01_fb(-std::tanh(lap_geo * 1.15f));
            const float cavity_ao = 1.0f - cav_neg * std::min(0.14f, 0.08f + 0.06f * micro_str);
            const float grain     = (0.55f * n_detail + 0.45f * n_grit) * grain_amp * 0.085f;

            // サブナイキスト氷雲気流・渦フィラメント
            const float swirl_f = 0.5f + 0.5f * fbm2d_01_fb(rot_x * 0.88f, rot_y * 0.72f, seed_m1 ^ 0xD101U, 3);
            const float wisp_f  = ridged_fbm2d_scalar_04_fb(rot_x * 0.78f, rot_y * 0.84f, seed_rdg ^ 0xD102U);
            const float shear_f = ridged_fbm2d_scalar_04_fb(rot_x * 1.15f, rot_y * 0.46f, seed_rdg ^ 0xD201U);

            // 1. 基底 [ID 110] メタン光化学煙霧ベール (鮮烈なアズールシアン)
            const float hz_t = clamp01f_01_fb(0.55f * swirl_f + 0.45f * wisp_f);
            float l_r = lerpf_01_fb( 52.0f, 112.0f, hz_t);
            float l_g = lerpf_01_fb(144.0f, 200.0f, hz_t);
            float l_b = lerpf_01_fb(204.0f, 240.0f, hz_t);
            float cloud_rough = lerpf_01_fb(178.0f, 144.0f, hz_t);
            (void)w_haze;

            // 2. [ID 112] 硫化水素凝縮厚雲平原 (ペールセルリアン〜氷霧ティール)
            if (w_h2s > 0.02f) {
                const float hs_t = clamp01f_01_fb(0.52f * swirl_f + 0.48f * wisp_f);
                const float h_r = lerpf_01_fb( 88.0f, 146.0f, hs_t);
                const float h_g = lerpf_01_fb(168.0f, 216.0f, hs_t);
                const float h_b = lerpf_01_fb(198.0f, 234.0f, hs_t);
                l_r = lerpf_01_fb(l_r, h_r, w_h2s * 0.96f);
                l_g = lerpf_01_fb(l_g, h_g, w_h2s * 0.96f);
                l_b = lerpf_01_fb(l_b, h_b, w_h2s * 0.96f);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(184.0f, 150.0f, hs_t), w_h2s * 0.90f);
            }

            // 3. [ID 114] 超音速逆行赤道ジェット気流帯 (コバルトシアンの流線シアー波)
            if (w_jet > 0.02f) {
                const float jt_t = clamp01f_01_fb(0.45f * swirl_f + 0.55f * shear_f);
                const float j_r = lerpf_01_fb( 34.0f,  86.0f, jt_t);
                const float j_g = lerpf_01_fb(100.0f, 160.0f, jt_t);
                const float j_b = lerpf_01_fb(162.0f, 216.0f, jt_t);
                l_r = lerpf_01_fb(l_r, j_r, w_jet * 0.96f);
                l_g = lerpf_01_fb(l_g, j_g, w_jet * 0.96f);
                l_b = lerpf_01_fb(l_b, j_b, w_jet * 0.96f);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(170.0f, 134.0f, jt_t), w_jet * 0.90f);
            }

            // 4. [ID 115] 極域環状カラー・温和極渦複合体 (フロストペールアクア)
            if (w_polar > 0.02f) {
                const float pl_t = clamp01f_01_fb(0.55f * swirl_f + 0.45f * wisp_f);
                const float p_r = lerpf_01_fb(130.0f, 188.0f, pl_t);
                const float p_g = lerpf_01_fb(194.0f, 234.0f, pl_t);
                const float p_b = lerpf_01_fb(212.0f, 244.0f, pl_t);
                l_r = lerpf_01_fb(l_r, p_r, w_polar * 0.96f);
                l_g = lerpf_01_fb(l_g, p_g, w_polar * 0.96f);
                l_b = lerpf_01_fb(l_b, p_b, w_polar * 0.96f);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(174.0f, 140.0f, pl_t), w_polar * 0.90f);
            }

            // 5. [ID 113] 大暗斑暴風循環陥没渦 (ディープコバルト〜渦状ネイビー)
            if (w_gds > 0.02f) {
                const float gd_t = clamp01f_01_fb(0.48f * swirl_f + 0.52f * shear_f);
                const float g_r = lerpf_01_fb( 18.0f,  50.0f, gd_t);
                const float g_g = lerpf_01_fb( 44.0f,  92.0f, gd_t);
                const float g_b = lerpf_01_fb( 96.0f, 160.0f, gd_t);
                l_r = lerpf_01_fb(l_r, g_r, w_gds * 0.96f);
                l_g = lerpf_01_fb(l_g, g_g, w_gds * 0.96f);
                l_b = lerpf_01_fb(l_b, g_b, w_gds * 0.96f);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(166.0f, 130.0f, gd_t), w_gds * 0.90f);
            }

            // 6. [ID 116] ダイヤモンド結晶降雨遷移層 (真夜中インディゴ〜煌めく青紫閃条)
            if (w_dia > 0.02f) {
                const float dm_t = clamp01f_01_fb(0.45f * wisp_f + 0.55f * elev_n);
                const float d_r = lerpf_01_fb( 16.0f,  42.0f, dm_t);
                const float d_g = lerpf_01_fb( 28.0f,  60.0f, dm_t);
                const float d_b = lerpf_01_fb( 70.0f, 120.0f, dm_t);
                l_r = lerpf_01_fb(l_r, d_r, w_dia * 0.97f);
                l_g = lerpf_01_fb(l_g, d_g, w_dia * 0.97f);
                l_b = lerpf_01_fb(l_b, d_b, w_dia * 0.97f);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(154.0f, 118.0f, dm_t), w_dia * 0.92f);
            }

            // 7. [ID 117] 深部超臨界水・アンモニアイオン性海洋底 (深淵サファイア)
            if (w_ocean > 0.02f) {
                const float oc_t = clamp01f_01_fb(0.50f * swirl_f + 0.50f * shear_f);
                const float o_r = lerpf_01_fb(  9.0f,  26.0f, oc_t);
                const float o_g = lerpf_01_fb( 16.0f,  44.0f, oc_t);
                const float o_b = lerpf_01_fb( 42.0f,  90.0f, oc_t);
                l_r = lerpf_01_fb(l_r, o_r, w_ocean * 0.97f);
                l_g = lerpf_01_fb(l_g, o_g, w_ocean * 0.97f);
                l_b = lerpf_01_fb(l_b, o_b, w_ocean * 0.97f);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(128.0f, 96.0f, oc_t), w_ocean * 0.92f);
            }

            // 8. [ID 111] 高層メタン氷晶巻雲・スクーター白雲列 (高輝度ピュアアイスホワイト)
            if (w_cirrus > 0.02f) {
                const float cr_t = clamp01f_01_fb(0.45f * wisp_f + 0.55f * elev_n);
                const float c_r = lerpf_01_fb(210.0f, 252.0f, cr_t);
                const float c_g = lerpf_01_fb(232.0f, 254.0f, cr_t);
                const float c_b = lerpf_01_fb(248.0f, 255.0f, cr_t);
                l_r = lerpf_01_fb(l_r, c_r, w_cirrus * 0.97f);
                l_g = lerpf_01_fb(l_g, c_g, w_cirrus * 0.97f);
                l_b = lerpf_01_fb(l_b, c_b, w_cirrus * 0.97f);
                cloud_rough = lerpf_01_fb(cloud_rough, lerpf_01_fb(148.0f, 114.0f, cr_t), w_cirrus * 0.92f);
            }

            float rgb[3]{
                lerpf_01_fb(base_rgb[0], l_r, 0.92f) * cavity_ao + grain * 0.26f,
                lerpf_01_fb(base_rgb[1], l_g, 0.92f) * cavity_ao + grain * 0.26f,
                lerpf_01_fb(base_rgb[2], l_b, 0.92f) * cavity_ao + grain * 0.26f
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

inline CelTexDiagCode execute_uranian_albedo_compositor_oddq_18_fb(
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

    run_uranian_subpixel_composite_core_18_fb(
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

#endif // B_SYSTEM_FB_18_FB_URANIAN_ALBEDO_COMPOSITOR_HPP
