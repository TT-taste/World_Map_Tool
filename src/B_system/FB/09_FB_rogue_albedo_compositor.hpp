// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef B_SYSTEM_FB_09_FB_ROGUE_ALBEDO_COMPOSITOR_HPP
#define B_SYSTEM_FB_09_FB_ROGUE_ALBEDO_COMPOSITOR_HPP

// ============================================================================
// B_system 天体06 (Rogue 星間孤立・暗黒地熱惑星) 4K 純粋 Albedo テクスチャ合成 FB:
//   09_FB_rogue_albedo_compositor
// 責務:
//   - 単一 WebP 完結 (RGB = 太陽方位非依存の純粋 Albedo + 微弱無方向谷底 AO, Alpha = Roughness)
//   - 漆黒超深海 [ID 42], 生体石灰化キノコ海山・発光バイオリーフ [ID 43],
//     深海熱水チムニー鉱塔原 [ID 44], 菌糸バインディング結氷殻 [ID 45],
//     希ガス凝集凍結平原 [ID 46], 巨大菌糸マウンドドーム [ID 47],
//     巨根侵食破砕地溝・バイオクラック高地 [ID 48] ＆ 地熱融解河川網
//   - マット海底粗さ (>=226) と連続標高海岸ワープによる水際白ギザギザ反射ノイズ根絶
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "01_FB_celestial_texture_compositor.hpp"
#include "04_FB_terran_albedo_compositor.hpp"

// ----------------------------------------------------------------------------
// 1. 動的太陽光PBR向け Rogue 純粋 Albedo パレット (Class 06: ID 42..48)
// ----------------------------------------------------------------------------

inline CelTexBiomePaletteST make_rogue_albedo_palette_09_fb() noexcept {
    CelTexBiomePaletteST pal = make_default_celestial_texture_palette_01_fb();

    // --- Class 06: Rogue (ID 42..48) --- 生体発光・暗黒地熱 AgX 適正ピュア Albedo ---
    assign_palette_slot_01_fb(pal, 42,   5,  10,  22,   12,  24,  48,   26,  48,  84,  238, 224); // Abyssal Dark Ocean
    assign_palette_slot_01_fb(pal, 43,  16,  86, 108,   48, 198, 192,  150, 248, 238,  218, 184); // Biomineralized Fungal Seamount
    assign_palette_slot_01_fb(pal, 44,  22,  16,  24,  214,  96,  32,  255, 202,  92,  224, 182); // Hydrothermal Chimney Field
    assign_palette_slot_01_fb(pal, 45,  72,  98, 126,  136, 168, 196,  196, 232, 238,  178, 136); // Mycelial-Bound Sea-Ice Shell
    assign_palette_slot_01_fb(pal, 46,  82,  96, 120,  146, 162, 188,  204, 216, 230,  196, 158); // Frozen Noble Gas Cryo-Plain
    assign_palette_slot_01_fb(pal, 47,  48,  28,  72,   96,  52, 124,  146,  98, 172,  208, 162); // Macro-Mycelial Mound Domes
    assign_palette_slot_01_fb(pal, 48,  32,  36,  48,   78,  84, 102,  166, 184, 208,  232, 192); // Bio-Chasm Highlands
    return pal;
}

// ----------------------------------------------------------------------------
// 2. 高精細有機テクスチャ補助 (縞・渦層状ドメインワープ: 均一ドット不使用)
// ----------------------------------------------------------------------------

inline float domain_strata_2d_09_fb(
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
// 3. Rogue 4K 純粋 Albedo サブピクセル合成コア (odd-r / odd-q 両対応)
// ----------------------------------------------------------------------------

inline void run_rogue_subpixel_composite_core_09_fb(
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
    const uint32_t seed_vnt = seed_lo ^ 0x55B9D143U;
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
            float gx_geo    = 0.0f;
            float gy_geo    = 0.0f;
            float lap_geo   = 0.0f;

            for (int k = 0; k < 3; ++k) {
                const size_t vi = tri_geo.idx[k];
                const float  wk = tri_geo.w[k];
                elev_geo  += wk * static_cast<float>(elevation_m[vi]);
                slope_geo += wk * static_cast<float>(field.slope_permille[vi]);
                gx_geo    += wk * cache[vi].gx;
                gy_geo    += wk * cache[vi].gy_img;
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

            // 回転ドメインワープ座標 (直交グリッド縞を排除)
            const float rot_x = ix * 0.80f - iy * 0.60f + 0.46f * n_macro_x + 0.16f * n_med_x;
            const float rot_y = ix * 0.60f + iy * 0.80f + 0.46f * n_macro_y + 0.16f * n_med_y;

            // 低〜中周波 0.44 hex 級ドメインワープ (境界鋸歯を完全曲げ消し)
            const float warp_eff = std::max(0.44f, warp_amp * 2.15f);
            const float x_warp   = x_step + warp_eff * step_warp_x * (0.64f * n_macro_x + 0.36f * n_med_x);
            const float y_warp   = y_step + warp_eff * step_warp_y * (0.64f * n_macro_y + 0.36f * n_med_y);
            const HexTriSample01Fb tri_bio = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(x_warp, y_warp, width, height)
                                                 : sample_hex_triangle_01_fb(x_warp, y_warp, width, height);

            float moist_lin = 0.0f;
            float volc_lin  = 0.0f;
            float sub_lin   = 0.0f;
            float temp_lin  = 0.0f;
            float w_reef    = 0.0f;
            float w_chim    = 0.0f;
            float w_seaice  = 0.0f;
            float w_cryopln = 0.0f;
            float w_oasis   = 0.0f;
            float w_chasm   = 0.0f;

            for (int k = 0; k < 3; ++k) {
                const size_t  vi  = tri_bio.idx[k];
                const float   wl  = clamp01f_01_fb(tri_bio.w[k]);
                const uint8_t bid = static_cast<uint8_t>(biome_id_array[vi] & CEL_TEX_BIOME_MASK_7BIT);

                moist_lin += wl * static_cast<float>(field.moisture_u8[vi]);
                volc_lin  += wl * static_cast<float>(field.volcanic_u8[vi]);
                sub_lin   += wl * static_cast<float>(field.sublimation_u8[vi]);
                temp_lin  += wl * static_cast<float>(field.temperature_u8[vi]);

                if (bid == 43U) w_reef += wl;
                else if (bid == 44U) w_chim += wl;
                else if (bid == 45U) w_seaice += wl;
                else if (bid == 46U) w_cryopln += wl;
                else if (bid == 47U) w_oasis += wl;
                else if (bid == 48U) w_chasm += wl;
            }

            const float rel_elev = elev_geo - sea_level;
            auto blend_subset_colors = [&](bool want_land, float elev_n, float out_base[3], float& out_rough, bool is_ocean) noexcept {
                float w_sub[3]{0.0f, 0.0f, 0.0f};
                float w_sum = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    const size_t vi = tri_bio.idx[k];
                    const float wk  = clamp01f_01_fb(tri_bio.w[k]);
                    const bool is_l = (elevation_m[vi] > cfg.sea_level_m);
                    if (is_l == want_land) {
                        w_sub[k] = wk;
                        w_sum   += wk;
                    }
                }
                if (w_sum <= 1.0e-6f) {
                    for (int k = 0; k < 3; ++k) w_sub[k] = clamp01f_01_fb(tri_bio.w[k]);
                    w_sum = std::max(1.0e-6f, w_sub[0] + w_sub[1] + w_sub[2]);
                }
                const float inv_w = 1.0f / w_sum;
                float m_rgb[3]{0.0f, 0.0f, 0.0f}, h_rgb[3]{0.0f, 0.0f, 0.0f};
                float b_r = 0.0f, min_r = 0.0f;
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
                    out_base[c] = lerpf_01_fb(m_rgb[c], h_rgb[c], elev_n * 0.45f);
                }
                if (is_ocean) {
                    const float depth_r = 226.0f + clamp01f_01_fb(-rel_elev / relief_div) * 16.0f;
                    out_rough = std::max(b_r, depth_r);
                } else {
                    out_rough = lerpf_01_fb(b_r, min_r, elev_n * 0.25f);
                }
            };

            // 有機的連続海岸線 (純粋ワープ + 水際白ギザギザ根絶)
            const float cw_x = x_step + 0.42f * step_warp_x * (0.62f * n_macro_x + 0.38f * n_med_x);
            const float cw_y = y_step + 0.42f * step_warp_y * (0.62f * n_macro_y + 0.38f * n_med_y);
            const HexTriSample01Fb tri_cw = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(cw_x, cw_y, width, height)
                                                 : sample_hex_triangle_01_fb(cw_x, cw_y, width, height);
            const float elev_cw = tri_cw.w[0] * static_cast<float>(elevation_m[tri_cw.idx[0]])
                                + tri_cw.w[1] * static_cast<float>(elevation_m[tri_cw.idx[1]])
                                + tri_cw.w[2] * static_cast<float>(elevation_m[tri_cw.idx[2]]);
            const float rel_coast_base = elev_cw - sea_level;
            const float gentle_coast   = std::max(0.45f, clamp01f_01_fb(1.0f - slope_geo * 0.0014f));
            const float coast_elev     = rel_coast_base + (0.58f * n_med_x + 0.42f * n_detail) * (24.0f * gentle_coast);

            const float grad_mag_px = std::sqrt(gx_geo * gx_geo + gy_geo * gy_geo) * m_per_px;
            const float aa_m        = std::max(10.0f, grad_mag_px * 0.68f * (1.22f - 0.58f * coast_sharp));
            const float land_alpha  = smoothstepf_01_fb(-aa_m, +aa_m, coast_elev);

            const float land_elev_n  = clamp01f_01_fb(std::max(0.0f, rel_elev) / 2800.0f);
            const float depth_atten  = std::exp(std::min(0.0f, rel_elev) / 850.0f);
            const float ocean_elev_n = lerpf_01_fb(0.04f, 0.94f, depth_atten);

            float base_rgb[3]{};
            float rough_val = 228.0f;
            if (land_alpha >= 0.999f) {
                blend_subset_colors(true, land_elev_n, base_rgb, rough_val, false);
            } else if (land_alpha <= 0.001f) {
                blend_subset_colors(false, ocean_elev_n, base_rgb, rough_val, true);
            } else {
                float l_base[3]{}, l_rough = 210.0f;
                float o_base[3]{}, o_rough = 232.0f;
                blend_subset_colors(true, land_elev_n, l_base, l_rough, false);
                blend_subset_colors(false, ocean_elev_n, o_base, o_rough, true);
                for (int c = 0; c < 3; ++c) base_rgb[c] = lerpf_01_fb(o_base[c], l_base[c], land_alpha);
                rough_val = lerpf_01_fb(o_rough, l_rough, land_alpha);
            }

            // 等方性 Cavity AO (最大 20%)
            const float cav_neg   = clamp01f_01_fb(-std::tanh(lap_geo * 1.70f));
            const float cavity_ao = 1.0f - cav_neg * std::min(0.20f, 0.11f + 0.08f * micro_str);
            float rgb[3]{
                base_rgb[0] * cavity_ao,
                base_rgb[1] * cavity_ao,
                base_rgb[2] * cavity_ao
            };
            const float grain = (0.35f * n_detail + 0.40f * n_grit + 0.25f * n_fine) * grain_amp * 0.15f;
            rgb[0] += grain; rgb[1] += grain; rgb[2] += grain;

            const float sub_water_w = 1.0f - land_alpha;

            // -----------------------------------------------------------------
            // Phase A: 海洋相 (ID 42 漆黒深海 / ID 43 発光バイオリーフ海山 / ID 44 熱水チムニー / ID 45 結氷殻)
            // -----------------------------------------------------------------
            if (sub_water_w > 0.02f) {
                const float trench_n = ridged_fbm2d_scalar_04_fb(rot_x * 3.0f, rot_y * 3.0f, seed_rdg ^ 0x4210A117U);
                const float depth_f  = clamp01f_01_fb((-rel_elev) / 3600.0f);

                // 漆黒超深海プレーン + 微弱シアンハロー
                const float outer_bio = smoothstepf_01_fb(32.0f, 134.0f, moist_lin) * (1.0f - w_seaice);
                float o_r = lerpf_01_fb(24.0f, 5.0f, depth_f) + trench_n * 6.0f;
                float o_g = lerpf_01_fb(48.0f, 11.0f, depth_f) + trench_n * 10.0f;
                float o_b = lerpf_01_fb(82.0f, 24.0f, depth_f) + trench_n * 16.0f;

                o_r = lerpf_01_fb(o_r, 30.0f, outer_bio * 0.36f);
                o_g = lerpf_01_fb(o_g, 126.0f, outer_bio * 0.36f);
                o_b = lerpf_01_fb(o_b, 138.0f, outer_bio * 0.36f);

                float sea_rough = lerpf_01_fb(226.0f, 242.0f, depth_f);

                // 生体石灰化キノコ海山・発光バイオリーフ [ID 43] (不規則熱水拡散プルーム ＋ 有機バイオ脈)
                const float reef_cov = clamp01f_01_fb(w_reef * 0.94f + smoothstepf_01_fb(116.0f, 198.0f, moist_lin) * 0.24f) * (1.0f - w_seaice);
                if (reef_cov > 0.02f) {
                    const float plume_w     = domain_strata_2d_09_fb(rot_x * 1.45f, rot_y * 1.45f, seed_vnt ^ 0x4301U);
                    const float plume_flow  = 0.5f + 0.5f * fbm2d_01_fb(rot_x * 2.4f + plume_w * 0.8f, rot_y * 2.4f - plume_w * 0.6f, seed_vnt ^ 0x4305U, 3);
                    const float bio_vein    = 1.0f - smoothstepf_01_fb(0.03f, 0.17f, std::abs(fbm2d_01_fb(rot_x * 3.8f + plume_w * 0.5f, rot_y * 3.8f, seed_vnt ^ 0x4302U, 3)));
                    const float shelf_step  = clamp01f_01_fb(0.42f * plume_w + 0.34f * plume_flow + 0.24f * smoothstepf_01_fb(128.0f, 240.0f, moist_lin));

                    float r_r = lerpf_01_fb(10.0f, 38.0f, shelf_step);
                    float r_g = lerpf_01_fb(48.0f, 152.0f, shelf_step);
                    float r_b = lerpf_01_fb(66.0f, 154.0f, shelf_step);

                    // 熱水拡散フィラメントに沿う有機バイオルミネセンス発光
                    const float rim_bio = clamp01f_01_fb(bio_vein * (0.40f + 0.60f * plume_flow));
                    r_r = lerpf_01_fb(r_r, 98.0f, rim_bio * 0.68f);
                    r_g = lerpf_01_fb(r_g, 224.0f, rim_bio * 0.68f);
                    r_b = lerpf_01_fb(r_b, 214.0f, rim_bio * 0.68f);

                    o_r = lerpf_01_fb(o_r, r_r, reef_cov);
                    o_g = lerpf_01_fb(o_g, r_g, reef_cov);
                    o_b = lerpf_01_fb(o_b, r_b, reef_cov);
                    sea_rough = lerpf_01_fb(sea_rough, lerpf_01_fb(228.0f, 206.0f, rim_bio), reef_cov * 0.72f);
                }

                // 深海熱水チムニー鉱塔原 [ID 44] (硫化鉱岩盤 + 灼熱琥珀熱水裂罅網)
                if (w_chim > 0.02f || volc_lin > 180.0f) {
                    const float f1       = std::abs(fbm2d_01_fb(rot_x * 4.8f, rot_y * 4.8f, seed_vnt ^ 0x4401U, 3));
                    const float f2       = std::abs(fbm2d_01_fb(rot_y * 6.2f, rot_x * 6.2f, seed_vnt ^ 0x4402U, 2));
                    const float fissure  = 1.0f - smoothstepf_01_fb(0.025f, 0.145f, std::min(f1, f2));
                    const float hot_core = smoothstepf_01_fb(178.0f, 242.0f, volc_lin);
                    const float sinter   = domain_strata_2d_09_fb(rot_x * 5.2f, rot_y * 5.2f, seed_rdg ^ 0x4419A3CBU);

                    float h_r = lerpf_01_fb(24.0f, 96.0f, sinter * (0.4f + 0.6f * hot_core));
                    float h_g = lerpf_01_fb(20.0f, 52.0f, sinter * (0.4f + 0.6f * hot_core));
                    float h_b = lerpf_01_fb(28.0f, 34.0f, sinter * (0.4f + 0.6f * hot_core));

                    // 熱水裂罅の黄銅・アンバー噴出脈 (一様ドットではなく裂罅線条)
                    const float vent_glow = fissure * (0.35f + 0.65f * hot_core);
                    h_r = lerpf_01_fb(h_r, 255.0f, vent_glow * 0.90f);
                    h_g = lerpf_01_fb(h_g, 162.0f, vent_glow * 0.90f);
                    h_b = lerpf_01_fb(h_b,  48.0f, vent_glow * 0.90f);

                    const float ch_mix = std::max(w_chim * 0.96f, smoothstepf_01_fb(180.0f, 228.0f, volc_lin) * 0.65f);
                    o_r = lerpf_01_fb(o_r, h_r, ch_mix);
                    o_g = lerpf_01_fb(o_g, h_g, ch_mix);
                    o_b = lerpf_01_fb(o_b, h_b, ch_mix);
                    sea_rough = lerpf_01_fb(sea_rough, 214.0f, ch_mix * 0.80f);
                }

                // 菌糸バインディング結氷殻 [ID 45] (氷板タイル + 鋭利な発光シアン圧氷菌糸亀裂)
                const float w_ocean_only = std::max(0.0f, 1.0f - (w_cryopln + w_oasis + w_chasm));
                const float w_seaice_oc  = (w_ocean_only > 0.02f) ? clamp01f_01_fb(w_seaice / w_ocean_only) : 0.0f;
                const float ice_temp_w   = clamp01f_01_fb((58.0f - temp_lin + 5.0f * n_detail) / 20.0f);
                const float seaice_mix   = clamp01f_01_fb(std::max(w_seaice_oc * 0.98f, ice_temp_w * (w_seaice_oc + 0.26f) * (1.0f - w_reef)));
                if (seaice_mix > 0.02f) {
                    const float vein_v    = clamp01f_01_fb((moist_lin - 24.0f) / 222.0f);
                    const float crack_l   = 1.0f - smoothstepf_01_fb(0.02f, 0.14f, std::abs(fbm2d_01_fb(rot_x * 5.6f, rot_y * 5.6f, seed_m1 ^ 0x45U, 3)));
                    const float mycel_rk  = clamp01f_01_fb((1.0f - smoothstepf_01_fb(0.08f, 0.28f, vein_v)) * 0.65f + crack_l * 0.45f);
                    const float ice_tile  = clamp01f_01_fb(0.40f + 0.36f * n_detail + 0.24f * n_fine);

                    float i_r = lerpf_01_fb(86.0f, 158.0f, ice_tile);
                    float i_g = lerpf_01_fb(120.0f, 188.0f, ice_tile);
                    float i_b = lerpf_01_fb(150.0f, 214.0f, ice_tile);

                    i_r = lerpf_01_fb(i_r, 104.0f, mycel_rk * 0.78f);
                    i_g = lerpf_01_fb(i_g, 228.0f, mycel_rk * 0.78f);
                    i_b = lerpf_01_fb(i_b, 236.0f, mycel_rk * 0.78f);

                    o_r = lerpf_01_fb(o_r, i_r, seaice_mix);
                    o_g = lerpf_01_fb(o_g, i_g, seaice_mix);
                    o_b = lerpf_01_fb(o_b, i_b, seaice_mix);
                    sea_rough = lerpf_01_fb(sea_rough, lerpf_01_fb(182.0f, 142.0f, ice_tile), seaice_mix * 0.85f);
                }

                rgb[0] = lerpf_01_fb(rgb[0], o_r, sub_water_w);
                rgb[1] = lerpf_01_fb(rgb[1], o_g, sub_water_w);
                rgb[2] = lerpf_01_fb(rgb[2], o_b, sub_water_w);
                rough_val = lerpf_01_fb(rough_val, sea_rough, sub_water_w);
            }

            // -----------------------------------------------------------------
            // Phase B: 陸地相 (ID 46 希ガス氷原 / ID 48 巨根破砕高地 / ID 47 巨大菌糸マウンド / 熱水川)
            // -----------------------------------------------------------------
            if (land_alpha > 0.02f) {
                const float rock_crag = ridged_fbm2d_scalar_04_fb(rot_x * 3.8f, rot_y * 3.8f, seed_rdg ^ 0x46109B31U);
                const float rock_chip = ridged_fbm2d_scalar_04_fb(rot_x * 8.4f, rot_y * 8.4f, seed_rdg ^ 0x4891C711U);
                const float sastrugi  = domain_strata_2d_09_fb(ix * 2.1f + 0.35f * iy, iy * 1.4f, seed_m1 ^ 0x4688E219U);
                const float sub_t     = clamp01f_01_fb(sub_lin / 220.0f);
                const float shore_wet = 1.0f - smoothstepf_01_fb(0.0f, 28.0f, coast_elev + 10.0f * n_med_x);

                // 希ガス凝集凍結平原 [ID 46] (風紋凍結ドリフト + スレート露岩)
                const float frost_w = clamp01f_01_fb(0.45f * sub_t + 0.35f * sastrugi + 0.20f * n_fine) * (0.72f + 0.28f * w_cryopln);
                float l_r = lerpf_01_fb(82.0f, 174.0f, frost_w);
                float l_g = lerpf_01_fb(92.0f, 186.0f, frost_w);
                float l_b = lerpf_01_fb(116.0f, 208.0f, frost_w);

                l_r = lerpf_01_fb(l_r, 64.0f, rock_crag * 0.28f);
                l_g = lerpf_01_fb(l_g, 72.0f, rock_crag * 0.28f);
                l_b = lerpf_01_fb(l_b, 92.0f, rock_crag * 0.28f);

                float land_rough = lerpf_01_fb(204.0f, 166.0f, frost_w);

                // 巨根侵食破砕地溝・バイオクラック高地 [ID 48] (暗紫黒玄武岩峰 + 狭小地溝深部の菌根発光)
                const float chasm_cov = clamp01f_01_fb(w_chasm * 0.96f);
                if (chasm_cov > 0.02f) {
                    const float spire_t   = clamp01f_01_fb(0.48f * rock_crag + 0.32f * rock_chip + 0.20f * n_fine);
                    const float root_vein = 1.0f - smoothstepf_01_fb(0.025f, 0.16f, std::abs(fbm2d_01_fb(rot_x * 6.4f, rot_y * 6.4f, seed_rdg ^ 0x48F1B2C3U, 3)));
                    const float cleft_glow = smoothstepf_01_fb(148.0f, 236.0f, moist_lin) * (0.38f + 0.62f * root_vein);

                    // 主体は暗色黒鉛〜燻紫玄武岩峰 (白い氷原化を禁止)
                    float c_r = lerpf_01_fb(34.0f, 128.0f, spire_t);
                    float c_g = lerpf_01_fb(32.0f, 120.0f, spire_t);
                    float c_b = lerpf_01_fb(48.0f, 152.0f, spire_t);

                    // 地溝最深部亀裂のみシアン青紫に細く発光
                    c_r = lerpf_01_fb(c_r,  68.0f, cleft_glow * 0.82f);
                    c_g = lerpf_01_fb(c_g, 174.0f, cleft_glow * 0.82f);
                    c_b = lerpf_01_fb(c_b, 206.0f, cleft_glow * 0.82f);

                    l_r = lerpf_01_fb(l_r, c_r, chasm_cov);
                    l_g = lerpf_01_fb(l_g, c_g, chasm_cov);
                    l_b = lerpf_01_fb(l_b, c_b, chasm_cov);
                    land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(234.0f, 194.0f, cleft_glow), chasm_cov * 0.85f);
                }

                // 巨大菌糸マウンドドーム・地熱オアシス [ID 47] (霧吹き廃止・谷筋と等高線に沿う深みのある有機プラム紫)
                if (w_oasis > 0.02f || volc_lin > 118.0f) {
                    const float mound_strata = domain_strata_2d_09_fb(rot_x * 2.6f, rot_y * 2.6f, seed_rdg ^ 0x47A3C19BU);
                    const float canopy_m     = 0.5f + 0.5f * fbm2d_01_fb(rot_x * 4.8f + mound_strata * 0.4f, rot_y * 4.8f, seed_m2 ^ 0x4719U, 3);
                    const float mycel_vein   = 1.0f - smoothstepf_01_fb(0.025f, 0.16f, std::abs(fbm2d_01_fb(rot_x * 5.6f, rot_y * 5.6f, seed_rdg ^ 0x47B8E211U, 3)));
                    const float mycel_e      = clamp01f_01_fb(0.46f * mound_strata + 0.34f * canopy_m + 0.20f * rock_crag);
                    const float rim_pool     = mycel_vein * smoothstepf_01_fb(152.0f, 230.0f, volc_lin) * (0.45f + 0.55f * canopy_m);

                    float m_r = lerpf_01_fb(46.0f, 126.0f, mycel_e);
                    float m_g = lerpf_01_fb(26.0f,  68.0f, mycel_e);
                    float m_b = lerpf_01_fb(66.0f, 148.0f, mycel_e);

                    // 菌糸脈間の淡いバイオルミネセンス・シアン細脈
                    m_r = lerpf_01_fb(m_r,  76.0f, rim_pool * 0.65f);
                    m_g = lerpf_01_fb(m_g, 174.0f, rim_pool * 0.65f);
                    m_b = lerpf_01_fb(m_b, 186.0f, rim_pool * 0.65f);

                    const float vol_edge = smoothstepf_01_fb(118.0f, 178.0f, volc_lin) * (0.40f + 0.60f * mound_strata);
                    const float o_mix    = clamp01f_01_fb(std::max(w_oasis * 0.94f, vol_edge * 0.58f)) * (1.0f - shore_wet * 0.75f);
                    l_r = lerpf_01_fb(l_r, m_r, o_mix);
                    l_g = lerpf_01_fb(l_g, m_g, o_mix);
                    l_b = lerpf_01_fb(l_b, m_b, o_mix);
                    land_rough = lerpf_01_fb(land_rough, lerpf_01_fb(210.0f, 166.0f, mycel_e), o_mix * 0.85f);
                }

                // 均一黒アウトラインを撤廃し、水際のみ自然なごく微弱な湿潤フェード
                const float wet_dark = shore_wet * 0.05f;
                l_r *= (1.0f - wet_dark);
                l_g *= (1.0f - wet_dark * 0.85f);
                l_b *= (1.0f - wet_dark * 0.70f);
                land_rough = lerpf_01_fb(land_rough, 184.0f, shore_wet * 0.18f);

                // 滑らかなジッタフリー 地熱発光融解河川 (ID 47 / ID 48 から海洋へ流下)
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
                const float riv_mask = riv_cov * smoothstepf_01_fb(12.0f, 45.0f, rel_elev);
                const float bnk_mask = bank_cov * smoothstepf_01_fb(10.0f, 40.0f, rel_elev);
                if (bnk_mask > 0.01f) {
                    l_r = lerpf_01_fb(l_r, l_r * 0.72f + 16.0f, bnk_mask * 0.55f);
                    l_g = lerpf_01_fb(l_g, l_g * 0.85f + 32.0f, bnk_mask * 0.55f);
                    l_b = lerpf_01_fb(l_b, l_b * 0.92f + 42.0f, bnk_mask * 0.55f);
                }
                if (riv_mask > 0.02f) {
                    const float stream_n = 0.5f + 0.5f * n_grit;
                    const float rm = clamp01f_01_fb(riv_mask * riv_blend);
                    l_r = lerpf_01_fb(l_r, lerpf_01_fb(38.0f,  94.0f, stream_n), rm);
                    l_g = lerpf_01_fb(l_g, lerpf_01_fb(176.0f, 224.0f, stream_n), rm);
                    l_b = lerpf_01_fb(l_b, lerpf_01_fb(216.0f, 244.0f, stream_n), rm);
                    land_rough = lerpf_01_fb(land_rough, 92.0f, rm * 0.85f);
                    if (riv_mask >= 0.35f) ++out_river_pixels;
                }

                rgb[0] = lerpf_01_fb(rgb[0], l_r * cavity_ao + grain * 0.65f, land_alpha);
                rgb[1] = lerpf_01_fb(rgb[1], l_g * cavity_ao + grain * 0.65f, land_alpha);
                rgb[2] = lerpf_01_fb(rgb[2], l_b * cavity_ao + grain * 0.65f, land_alpha);
                rough_val = lerpf_01_fb(rough_val, land_rough, land_alpha);
            }

            // -----------------------------------------------------------------
            // Phase C: Bit 7 パルサー異常放射線オーバーレイ (Exoticモード時)
            // -----------------------------------------------------------------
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
// 4. エントリーポイント: execute_rogue_albedo_compositor_oddq_09_fb
// ----------------------------------------------------------------------------

inline CelTexDiagCode execute_rogue_albedo_compositor_oddq_09_fb(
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

    run_rogue_subpixel_composite_core_09_fb(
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

#endif // B_SYSTEM_FB_09_FB_ROGUE_ALBEDO_COMPOSITOR_HPP
