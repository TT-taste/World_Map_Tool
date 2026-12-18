// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef B_SYSTEM_FB_15_FB_CARBON_ALBEDO_COMPOSITOR_HPP
#define B_SYSTEM_FB_15_FB_CARBON_ALBEDO_COMPOSITOR_HPP

// ============================================================================
// B_system 天体12 (炭素過剰・還元鉱物惑星 / Carbon World) 4K 純粋 Albedo 合成 FB:
//   15_FB_carbon_albedo_compositor
// 責務:
//   - 単一 WebP 完結 (RGB = 純粋 Albedo + 無方向谷底 AO <= 20%, Alpha = Roughness)
//   - [ID 85] 結晶グラファイト層状平原, [ID 86] 炭化ケイ素(SiC)鋭峰,
//     [ID 87] 多結晶ダイヤモンド基盤, [ID 88] 粘性ピッチタール海,
//     [ID 89] 炭化水素樹状河川網, [ID 90] 炭化チタン黄金結晶露頭,
//     [ID 91] 炭素質黒色砂丘列 (ブラックエルグ)
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "01_FB_celestial_texture_compositor.hpp"
#include "04_FB_terran_albedo_compositor.hpp"

inline CelTexBiomePaletteST make_carbon_albedo_palette_15_fb() noexcept {
    CelTexBiomePaletteST pal = make_default_celestial_texture_palette_01_fb();

    assign_palette_slot_01_fb(pal, 85,   60,  66,  74,   90,  98, 110,  122, 132, 146,  176, 138); // Graphite Sheet Plains
    assign_palette_slot_01_fb(pal, 86,   38,  66,  68,   72, 118, 114,  112, 166, 158,  154, 116); // Silicon Carbide Crag
    assign_palette_slot_01_fb(pal, 87,  136, 154, 180,  182, 200, 224,  226, 236, 248,  124,  88); // Polycrystalline Diamond Bedrock
    assign_palette_slot_01_fb(pal, 88,   14,  15,  22,   26,  28,  38,   44,  48,  62,  106,  82); // Viscous Pitch Tar Sea
    assign_palette_slot_01_fb(pal, 89,   28,  48,  58,   46,  74,  86,   72, 108, 122,  148, 108); // Hydrocarbon Fluvial Network
    assign_palette_slot_01_fb(pal, 90,  132, 102,  42,  188, 146,  58,  234, 192,  84,  122,  86); // Titanium Carbide Outcrops
    assign_palette_slot_01_fb(pal, 91,   26,  26,  32,   44,  42,  48,   66,  62,  70,  232, 198); // Carbonaceous Black Erg
    return pal;
}

inline void run_carbon_subpixel_composite_core_15_fb(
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

            const float n_macro_x = fbm2d_01_fb(ix * 0.40f, iy * 0.40f, seed_mx, 2);
            const float n_macro_y = fbm2d_01_fb(ix * 0.40f, iy * 0.40f, seed_my, 2);
            const float n_med_x   = fbm2d_01_fb(ix * 1.05f, iy * 1.05f, seed_wx, 2);
            const float n_med_y   = fbm2d_01_fb(ix * 1.05f, iy * 1.05f, seed_wy, 2);

            float dummy_dx = 0.0f, dummy_dy = 0.0f;
            const float n_detail = val_noise2d_grad_01_fb(ix * 2.0f, iy * 2.0f, seed_m1, dummy_dx, dummy_dy);
            const float n_grit   = val_noise2d_grad_01_fb(ix * 4.0f, iy * 4.0f, seed_m2 ^ 0x517CC1B7U, dummy_dx, dummy_dy);

            const float rot_x = ix * 0.80f - iy * 0.60f + 0.42f * n_macro_x + 0.16f * n_med_x;
            const float rot_y = ix * 0.60f + iy * 0.80f + 0.42f * n_macro_y + 0.16f * n_med_y;

            const float warp_eff = std::max(0.56f, warp_amp * 2.40f);
            const float x_warp   = x_step + warp_eff * step_warp_x * (0.64f * n_macro_x + 0.36f * n_med_x);
            const float y_warp   = y_step + warp_eff * step_warp_y * (0.64f * n_macro_y + 0.36f * n_med_y);
            const HexTriSample01Fb tri_bio = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(x_warp, y_warp, width, height)
                                                 : sample_hex_triangle_01_fb(x_warp, y_warp, width, height);

            float elev_cw = 0.0f;
            float w_graph = 0.0f;
            float w_sic   = 0.0f;
            float w_dia   = 0.0f;
            float w_tar   = 0.0f;
            float w_fluv  = 0.0f;
            float w_tic   = 0.0f;
            float w_erg   = 0.0f;

            for (int k = 0; k < 3; ++k) {
                const size_t  vi  = tri_bio.idx[k];
                const float   wl  = clamp01f_01_fb(tri_bio.w[k]);
                const uint8_t bid = static_cast<uint8_t>(biome_id_array[vi] & CEL_TEX_BIOME_MASK_7BIT);

                elev_cw += wl * static_cast<float>(elevation_m[vi]);
                if (bid == 85U) w_graph += wl;
                else if (bid == 86U) w_sic += wl;
                else if (bid == 87U) w_dia += wl;
                else if (bid == 88U) w_tar += wl;
                else if (bid == 89U) w_fluv += wl;
                else if (bid == 90U) w_tic += wl;
                else if (bid == 91U) w_erg += wl;
            }

            const float elev_n = clamp01f_01_fb((elev_geo + 2200.0f) / 6800.0f);
            float base_rgb[3]{0.0f, 0.0f, 0.0f};
            float rough_val = 165.0f;
            {
                float b_r = 0.0f, min_r = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    const float   wk  = clamp01f_01_fb(tri_bio.w[k]);
                    uint8_t mid = static_cast<uint8_t>(biome_id_array[tri_bio.idx[k]] & CEL_TEX_BIOME_MASK_7BIT);
                    if (mid == 88U) {
                        mid = 85U;
                    }
                    const CelTexBiomeColorEntryST& e = palette.entries[mid];
                    for (int c = 0; c < 3; ++c) {
                        base_rgb[c] += wk * lerpf_01_fb(static_cast<float>(e.midtone_rgb[c]), static_cast<float>(e.highlight_rgb[c]), elev_n * 0.42f);
                    }
                    b_r   += wk * static_cast<float>(e.base_roughness_u8);
                    min_r += wk * static_cast<float>(e.min_roughness_u8);
                }
                rough_val = lerpf_01_fb(b_r, min_r, elev_n * 0.28f);
            }

            const float cav_neg   = clamp01f_01_fb(-std::tanh(lap_geo * 1.45f));
            const float cavity_ao = 1.0f - cav_neg * std::min(0.20f, 0.12f + 0.08f * micro_str);
            const float grain     = (0.55f * n_detail + 0.45f * n_grit) * grain_amp * 0.14f;

            // サブナイキスト 4K 炭素鉱物組織
            const float folia_f = ridged_fbm2d_scalar_04_fb(rot_x * 0.62f, rot_y * 0.48f, seed_rdg ^ 0x9101U);
            const float facet_a = ridged_fbm2d_scalar_04_fb(rot_x * 1.08f + rot_y * 0.40f, rot_y * 1.05f - rot_x * 0.40f, seed_rdg ^ 0x9201U);
            const float dune_r  = ridged_fbm2d_scalar_04_fb(rot_x * 0.36f, rot_y * 1.06f, seed_rdg ^ 0x9301U);
            const float oil_sw  = 0.5f + 0.5f * fbm2d_01_fb(rot_x * 0.52f, rot_y * 0.52f, seed_m1 ^ 0x9401U, 3);

            // 1. 基底 [ID 85] 結晶グラファイト層状平原
            const float gr_t = clamp01f_01_fb(0.55f * folia_f + 0.45f * (0.5f + 0.5f * n_detail));
            float l_r = lerpf_01_fb( 56.0f, 122.0f, gr_t);
            float l_g = lerpf_01_fb( 62.0f, 132.0f, gr_t);
            float l_b = lerpf_01_fb( 70.0f, 146.0f, gr_t);
            float land_rough = lerpf_01_fb(176.0f, 138.0f, gr_t);
            (void)w_graph;

            // 2. [ID 86] 炭化ケイ素(SiC/モアッサナイト)鋭峰: 青緑メタリック結晶稜
            if (w_sic > 0.02f) {
                const float sc_t = clamp01f_01_fb(0.62f * facet_a + 0.38f * folia_f);
                const float s_r = lerpf_01_fb( 36.0f, 114.0f, sc_t);
                const float s_g = lerpf_01_fb( 64.0f, 168.0f, sc_t);
                const float s_b = lerpf_01_fb( 68.0f, 160.0f, sc_t);
                l_r = lerpf_01_fb(l_r, s_r, w_sic * 0.96f);
                l_g = lerpf_01_fb(l_g, s_g, w_sic * 0.96f);
                l_b = lerpf_01_fb(l_b, s_b, w_sic * 0.96f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(154.0f, 114.0f, sc_t), w_sic * 0.90f);
            }

            // 3. [ID 87] 多結晶ダイヤモンド露出基盤 (カーボナードの鋼青銀結晶面)
            if (w_dia > 0.02f) {
                const float di_t = clamp01f_01_fb(0.60f * facet_a + 0.40f * (0.5f + 0.5f * n_grit));
                const float d_r = lerpf_01_fb(132.0f, 226.0f, di_t);
                const float d_g = lerpf_01_fb(152.0f, 236.0f, di_t);
                const float d_b = lerpf_01_fb(178.0f, 248.0f, di_t);
                l_r = lerpf_01_fb(l_r, d_r, w_dia * 0.96f);
                l_g = lerpf_01_fb(l_g, d_g, w_dia * 0.96f);
                l_b = lerpf_01_fb(l_b, d_b, w_dia * 0.96f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(124.0f, 88.0f, di_t), w_dia * 0.92f);
            }

            // 4. [ID 90] 炭化チタン(TiC)黄金結晶露頭
            if (w_tic > 0.02f) {
                const float ti_t = clamp01f_01_fb(0.58f * facet_a + 0.42f * folia_f);
                const float t_r = lerpf_01_fb(130.0f, 236.0f, ti_t);
                const float t_g = lerpf_01_fb(100.0f, 194.0f, ti_t);
                const float t_b = lerpf_01_fb( 40.0f,  84.0f, ti_t);
                l_r = lerpf_01_fb(l_r, t_r, w_tic * 0.96f);
                l_g = lerpf_01_fb(l_g, t_g, w_tic * 0.96f);
                l_b = lerpf_01_fb(l_b, t_b, w_tic * 0.96f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(122.0f, 86.0f, ti_t), w_tic * 0.92f);
            }

            // 5. [ID 91] 炭素質コンドライト黒色大砂丘列 (ブラックエルグ)
            if (w_erg > 0.02f) {
                const float e_t = clamp01f_01_fb(0.70f * dune_r + 0.30f * (0.5f + 0.5f * n_detail));
                const float e_r = lerpf_01_fb( 24.0f,  66.0f, e_t);
                const float e_g = lerpf_01_fb( 24.0f,  62.0f, e_t);
                const float e_b = lerpf_01_fb( 30.0f,  70.0f, e_t);
                l_r = lerpf_01_fb(l_r, e_r, w_erg * 0.96f);
                l_g = lerpf_01_fb(l_g, e_g, w_erg * 0.96f);
                l_b = lerpf_01_fb(l_b, e_b, w_erg * 0.96f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(234.0f, 198.0f, e_t), w_erg * 0.92f);
            }

            // 6. [ID 89] 炭化水素樹状河川渓谷 (湿潤瀝青谷床)
            if (w_fluv > 0.02f) {
                const float fl_t = clamp01f_01_fb(oil_sw);
                const float f_r = lerpf_01_fb( 26.0f,  72.0f, fl_t);
                const float f_g = lerpf_01_fb( 44.0f, 108.0f, fl_t);
                const float f_b = lerpf_01_fb( 54.0f, 122.0f, fl_t);
                l_r = lerpf_01_fb(l_r, f_r, w_fluv * 0.92f);
                l_g = lerpf_01_fb(l_g, f_g, w_fluv * 0.92f);
                l_b = lerpf_01_fb(l_b, f_b, w_fluv * 0.92f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(146.0f, 106.0f, fl_t), w_fluv * 0.88f);
            }

            // 7. [ID 88] 粘性ピッチタール海海底・漸移アスファルト沿岸 (六角階段切り抜き緩和)
            const float elev_tar = elev_cw + (0.62f * n_med_x + 0.38f * n_detail) * 115.0f;
            if (w_tar > 0.02f || elev_tar < 240.0f) {
                const float tar_core  = clamp01f_01_fb(std::max(smoothstepf_01_fb(0.24f, 0.86f, w_tar), smoothstepf_01_fb(32.0f, -135.0f, elev_tar)));
                const float tar_apron = smoothstepf_01_fb(235.0f, -15.0f, elev_tar) * (1.0f - tar_core);
                l_r = lerpf_01_fb(l_r, 34.0f + 12.0f * oil_sw, tar_apron * 0.72f);
                l_g = lerpf_01_fb(l_g, 38.0f + 14.0f * oil_sw, tar_apron * 0.72f);
                l_b = lerpf_01_fb(l_b, 46.0f + 16.0f * oil_sw, tar_apron * 0.72f);

                const float o_r = lerpf_01_fb( 14.0f,  46.0f, oil_sw);
                const float o_g = lerpf_01_fb( 16.0f,  50.0f, oil_sw);
                const float o_b = lerpf_01_fb( 24.0f,  66.0f, oil_sw);
                l_r = lerpf_01_fb(l_r, o_r, tar_core * 0.96f);
                l_g = lerpf_01_fb(l_g, o_g, tar_core * 0.96f);
                l_b = lerpf_01_fb(l_b, o_b, tar_core * 0.96f);
                land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(106.0f, 82.0f, oil_sw), tar_core * 0.92f);
            }

            float rgb[3]{
                lerpf_01_fb(base_rgb[0], l_r, 0.92f) * cavity_ao + grain * 0.34f,
                lerpf_01_fb(base_rgb[1], l_g, 0.92f) * cavity_ao + grain * 0.34f,
                lerpf_01_fb(base_rgb[2], l_b, 0.92f) * cavity_ao + grain * 0.34f
            };
            rough_val = lerpf_01_fb(rough_val, land_rough, 0.92f);

            // 8. 液体炭化水素・タール流路描画 (river_edge_mask_array)
            float riv_cov = 0.0f, bank_cov = 0.0f, valley_cov = 0.0f;
            eval_terran_river_coverage_04_fb(
                x_step, y_step, width, height, tri_geo, elevation_m, field, cache, cfg, layout,
                riv_cov, bank_cov, valley_cov
            );
            if (valley_cov > 0.01f && elev_geo > 0.0f) {
                const float bk = bank_cov * 0.52f;
                rgb[0] = lerpf_01_fb(rgb[0], 22.0f, bk);
                rgb[1] = lerpf_01_fb(rgb[1], 24.0f, bk);
                rgb[2] = lerpf_01_fb(rgb[2], 30.0f, bk);
            }
            if (riv_cov > 0.02f && elev_geo > -20.0f) {
                rgb[0] = lerpf_01_fb(rgb[0], static_cast<float>(cfg.river_tint_rgb[0]), riv_cov);
                rgb[1] = lerpf_01_fb(rgb[1], static_cast<float>(cfg.river_tint_rgb[1]), riv_cov);
                rgb[2] = lerpf_01_fb(rgb[2], static_cast<float>(cfg.river_tint_rgb[2]), riv_cov);
                rough_val = lerpf_01_fb(rough_val, 86.0f, riv_cov * 0.90f);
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

inline CelTexDiagCode execute_carbon_albedo_compositor_oddq_15_fb(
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

    run_carbon_subpixel_composite_core_15_fb(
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

#endif // B_SYSTEM_FB_15_FB_CARBON_ALBEDO_COMPOSITOR_HPP
