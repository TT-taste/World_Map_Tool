// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef B_SYSTEM_FB_05_FB_HYCEAN_ALBEDO_COMPOSITOR_HPP
#define B_SYSTEM_FB_05_FB_HYCEAN_ALBEDO_COMPOSITOR_HPP

// ============================================================================
// B_system 天体02 (Hycean 全球海洋惑星) 純粋 Albedo 4K テクスチャ合成 FB:
//   05_FB_hycean_albedo_compositor
// 責務:
//   - 単一 WebP 完結 (RGB = 太陽方位非依存の純粋 Albedo + 微弱無方向谷底 AO, Alpha = Roughness)
//   - 特定方向光源の擬似陰影 (ヒルシェード) を一切焼き込まない純粋 Albedo 設計
//   - 深海盆地 [ID 14], 海山プラトー [ID 15], エメラルド・カルデラ礁湖 [ID 16],
//     海底熱水裂罅 [ID 17], 火山群島小島 [ID 18], Ice VII 結晶底 [ID 19],
//     夜側永久凍結氷殻 [ID 20] の高精細カルトグラフィック質感合成
//   - 水際の白い反射ノイズを排除するマット海底粗さ (218..242) と滑らかな有機海岸ワープ
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "01_FB_celestial_texture_compositor.hpp"
#include "04_FB_terran_albedo_compositor.hpp"

// ----------------------------------------------------------------------------
// 1. 動的太陽光PBR向け Hycean 純粋 Albedo パレット (Class 02: ID 14..20)
// ----------------------------------------------------------------------------

inline CelTexBiomePaletteST make_hycean_albedo_palette_05_fb() noexcept {
    CelTexBiomePaletteST pal = make_default_celestial_texture_palette_01_fb();

    // --- Class 02: Hycean (ID 14..20) --- 高精細 4K 純粋 Albedo カルトグラフィック ---
    assign_palette_slot_01_fb(pal, 14,   4, 11, 26,     9, 24, 52,    18, 44, 84,   232, 216); // Abyssal Void
    assign_palette_slot_01_fb(pal, 15,  16, 62, 86,    28, 102, 128,  52, 150, 168, 224, 210); // Mega Seamount Plateau
    assign_palette_slot_01_fb(pal, 16,  24, 124, 126,  48, 178, 166, 110, 224, 204, 220, 206); // Caldera Shallows Lagoon
    assign_palette_slot_01_fb(pal, 17,  12, 15, 24,    24, 26, 36,    46, 40, 46,   228, 214); // Thermal Rift Basalt
    assign_palette_slot_01_fb(pal, 18,  34, 56, 36,    62, 98, 54,   122, 128, 118, 222, 204); // Floating Islets & Volcanic Peaks
    assign_palette_slot_01_fb(pal, 19,  12, 28, 74,    32, 74, 156,   76, 138, 218, 218, 198); // Ice VII Faceted Bedrock
    assign_palette_slot_01_fb(pal, 20, 168, 198, 226, 204, 224, 242, 228, 240, 249, 184, 154); // Nightside Glaciated Shell & Icebergs
    return pal;
}

// ----------------------------------------------------------------------------
// 2. Hycean 4K 純粋 Albedo サブピクセル合成コア (odd-r / odd-q 両対応)
// ----------------------------------------------------------------------------

inline void run_hycean_subpixel_composite_core_05_fb(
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

    const size_t tex_w = static_cast<size_t>(tex_w_u16);
    const size_t tex_h = static_cast<size_t>(tex_h_u16);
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
    const float sub_scale   = static_cast<float>(cfg.sublimation_boost_permille) * 0.001f;
    const float volc_scale  = static_cast<float>(cfg.volcanic_glow_permille) * 0.001f;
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
            float temp_geo  = 0.0f;
            float sub_geo   = 0.0f;
            float volc_geo  = 0.0f;
            float gx_geo    = 0.0f;
            float gy_geo    = 0.0f;
            float lap_geo   = 0.0f;

            for (int k = 0; k < 3; ++k) {
                const size_t vi = tri_geo.idx[k];
                const float  wk = tri_geo.w[k];
                elev_geo  += wk * static_cast<float>(elevation_m[vi]);
                slope_geo += wk * static_cast<float>(field.slope_permille[vi]);
                temp_geo  += wk * static_cast<float>(field.temperature_u8[vi]);
                sub_geo   += wk * static_cast<float>(field.sublimation_u8[vi]);
                volc_geo  += wk * static_cast<float>(field.volcanic_u8[vi]);
                gx_geo    += wk * cache[vi].gx;
                gy_geo    += wk * cache[vi].gy_img;
                lap_geo   += wk * cache[vi].lap;
            }

            const float ix = x_step * layout.noise_x_scale;
            const float iy = y_step * layout.noise_y_scale;

            const float n_macro_x = fbm2d_01_fb(ix * 0.55f, iy * 0.55f, seed_mx, 2);
            const float n_macro_y = fbm2d_01_fb(ix * 0.55f, iy * 0.55f, seed_my, 2);
            const float n_med_x   = fbm2d_01_fb(ix * 1.90f, iy * 1.90f, seed_wx, 2);
            const float n_med_y   = fbm2d_01_fb(ix * 1.90f, iy * 1.90f, seed_wy, 2);

            float dummy_dx = 0.0f, dummy_dy = 0.0f;
            const float n_detail = val_noise2d_grad_01_fb(ix * 4.4f,  iy * 4.4f,  seed_m1, dummy_dx, dummy_dy);
            const float n_grit   = val_noise2d_grad_01_fb(ix * 8.5f,  iy * 8.5f,  seed_m2 ^ 0x517CC1B7U, dummy_dx, dummy_dy);
            const float n_fine   = val_noise2d_grad_01_fb(ix * 16.0f, iy * 16.0f, seed_m2, dummy_dx, dummy_dy);

            const float warp_eff = warp_amp * 1.32f;
            const float x_warp = x_step + warp_eff * step_warp_x * (0.48f * n_macro_x + 0.34f * n_med_x + 0.18f * n_detail);
            const float y_warp = y_step + warp_eff * step_warp_y * (0.48f * n_macro_y + 0.34f * n_med_y + 0.18f * n_grit);
            const HexTriSample01Fb tri_bio = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(x_warp, y_warp, width, height)
                                                 : sample_hex_triangle_01_fb(x_warp, y_warp, width, height);

            const bool mostly_underwater = ((elev_geo - sea_level) < -25.0f);
            const float bio_pow = mostly_underwater ? 1.45f : 1.55f;
            float bw[3]{};
            float bw_sum = 0.0f;
            for (int k = 0; k < 3; ++k) {
                const float wk = clamp01f_01_fb(tri_bio.w[k]);
                const float sharp = std::pow(wk, bio_pow);
                bw[k] = sharp;
                bw_sum += sharp;
            }
            if (bw_sum > 1.0e-6f) {
                const float inv_s = 1.0f / bw_sum;
                bw[0] *= inv_s; bw[1] *= inv_s; bw[2] *= inv_s;
            } else {
                bw[0] = tri_bio.w[0]; bw[1] = tri_bio.w[1]; bw[2] = tri_bio.w[2];
            }

            // Hycean 相別の重心ウェイト算出 (ID 14..20)
            float w_seamount = 0.0f;
            float w_caldera  = 0.0f;
            float w_rift     = 0.0f;
            float w_islet    = 0.0f;
            float w_icevii   = 0.0f;
            float w_ice_cap  = 0.0f;
            for (int k = 0; k < 3; ++k) {
                const uint8_t bid = static_cast<uint8_t>(biome_id_array[tri_bio.idx[k]] & CEL_TEX_BIOME_MASK_7BIT);
                if (bid == 15U) w_seamount += bw[k];
                else if (bid == 16U) w_caldera += bw[k];
                else if (bid == 17U) w_rift += bw[k];
                else if (bid == 18U) w_islet += bw[k];
                else if (bid == 19U) w_icevii += bw[k];
                else if (bid == 20U) w_ice_cap += bw[k];
            }

            const float rel_elev = elev_geo - sea_level;
            float base_rgb[3]{};
            float rough_val  = 228.0f;
            float land_alpha = (rel_elev >= 0.0f) ? 1.0f : 0.0f;
            float coast_elev = rel_elev;

            auto blend_subset_colors = [&](bool use_filter, bool want_land, float elev_n,
                                           float out_base[3], float& out_rough,
                                           bool is_ocean_pass) noexcept {
                float w_sub[3]{0.0f, 0.0f, 0.0f};
                float w_sum = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    const size_t vi = tri_bio.idx[k];
                    const bool is_land_v = (elevation_m[vi] >= cfg.sea_level_m);
                    if (!use_filter || (is_land_v == want_land)) {
                        w_sub[k] = bw[k];
                        w_sum   += bw[k];
                    }
                }
                if (w_sum <= 1.0e-6f) {
                    w_sub[0] = bw[0]; w_sub[1] = bw[1]; w_sub[2] = bw[2];
                    w_sum = 1.0f;
                }
                const float inv_w = 1.0f / w_sum;
                float m_rgb[3]{0.0f, 0.0f, 0.0f};
                float h_rgb[3]{0.0f, 0.0f, 0.0f};
                float b_r   = 0.0f;
                float min_r = 0.0f;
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
                    out_base[c] = lerpf_01_fb(m_rgb[c], h_rgb[c], elev_n * 0.48f);
                }
                if (is_ocean_pass) {
                    // 海底は一貫してマット化し水際ギザギザ鏡面反射ノイズを抑止
                    const float depth_r = 222.0f + clamp01f_01_fb(-rel_elev / relief_div) * 20.0f;
                    out_rough = std::max(b_r, depth_r);
                } else {
                    out_rough = lerpf_01_fb(b_r, min_r, elev_n * 0.25f);
                }
            };

            // 有機的海岸線ドメインワープ (高精細4K岬・入り江・氷縁・流氷のシャープな縁取り)
            const float cw_x = x_step + 0.27f * step_warp_x * (0.55f * n_med_x + 0.30f * n_detail + 0.15f * n_grit);
            const float cw_y = y_step + 0.27f * step_warp_y * (0.55f * n_med_y + 0.30f * n_grit + 0.15f * n_fine);
            const HexTriSample01Fb tri_cw = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(cw_x, cw_y, width, height)
                                                 : sample_hex_triangle_01_fb(cw_x, cw_y, width, height);
            const float elev_cw = tri_cw.w[0] * static_cast<float>(elevation_m[tri_cw.idx[0]])
                                + tri_cw.w[1] * static_cast<float>(elevation_m[tri_cw.idx[1]])
                                + tri_cw.w[2] * static_cast<float>(elevation_m[tri_cw.idx[2]]);
            const float rel_coast_base = lerpf_01_fb(rel_elev, elev_cw - sea_level, 0.55f);
            const float gentle_coast   = std::max(0.42f, clamp01f_01_fb(1.0f - slope_geo * 0.0014f));
            const float c_noise        = 0.48f * n_med_x + 0.32f * n_detail + 0.20f * n_grit;
            coast_elev = rel_coast_base + c_noise * (46.0f * gentle_coast);

            const float grad_mag_px = std::sqrt(gx_geo * gx_geo + gy_geo * gy_geo) * m_per_px;
            const float aa_m        = std::max(6.0f, grad_mag_px * 0.58f * (1.20f - 0.65f * coast_sharp));
            land_alpha = smoothstepf_01_fb(-aa_m, +aa_m, coast_elev);

            const float land_elev_n  = clamp01f_01_fb(std::max(0.0f, rel_elev) / 2100.0f);
            const float depth_atten  = std::exp(std::min(0.0f, rel_elev) / 2800.0f);
            const float ocean_elev_n = lerpf_01_fb(0.04f, 0.94f, depth_atten);

            if (land_alpha >= 0.999f) {
                blend_subset_colors(true, true, land_elev_n, base_rgb, rough_val, false);
            } else if (land_alpha <= 0.001f) {
                blend_subset_colors(true, false, ocean_elev_n, base_rgb, rough_val, true);
            } else {
                float l_base[3]{}, l_rough = 200.0f;
                float o_base[3]{}, o_rough = 228.0f;
                blend_subset_colors(true, true, land_elev_n, l_base, l_rough, false);
                blend_subset_colors(true, false, ocean_elev_n, o_base, o_rough, true);
                for (int c = 0; c < 3; ++c) {
                    base_rgb[c] = lerpf_01_fb(o_base[c], l_base[c], land_alpha);
                }
                rough_val = lerpf_01_fb(o_rough, l_rough, land_alpha);
            }

            // 等方性 谷底・峡谷・クレバス Cavity AO のみ (特定光源方向の疑似陰影なし, 最大 22%)
            const float cav_neg   = clamp01f_01_fb(-std::tanh(lap_geo * 1.75f));
            const float cavity_ao = 1.0f - cav_neg * std::min(0.22f, 0.14f + 0.08f * micro_str);

            float rgb[3]{
                base_rgb[0] * cavity_ao,
                base_rgb[1] * cavity_ao,
                base_rgb[2] * cavity_ao
            };

            const float grain = (0.35f * n_detail + 0.40f * n_grit + 0.25f * n_fine) * grain_amp * 0.22f;
            rgb[0] += grain;
            rgb[1] += grain;
            rgb[2] += grain;

            // Phase A: 海底・浅瀬地形の高精細 4K 純粋 Albedo (段丘テラス等深線 + 岩礁・サンゴ・結晶ファセット)
            const float sub_water_w = 1.0f - land_alpha;
            if (sub_water_w > 0.02f) {
                // 段丘等深線と微細岩盤テクスチャ (曖昧なボケグラデーションを廃しテラス境界を明確化)
                const float depth_m = std::max(0.0f, -rel_elev) + 65.0f * (0.6f * n_med_x + 0.4f * n_detail);
                const float shelf_step = 0.25f * (
                    smoothstepf_01_fb(120.0f, 220.0f, depth_m) +
                    smoothstepf_01_fb(400.0f, 540.0f, depth_m) +
                    smoothstepf_01_fb(1100.0f, 1320.0f, depth_m) +
                    smoothstepf_01_fb(2600.0f, 3000.0f, depth_m)
                );
                const float deep_t = smoothstepf_01_fb(1500.0f, 5400.0f, depth_m);
                float h_r = lerpf_01_fb(48.0f, 5.0f, 0.65f * shelf_step + 0.35f * deep_t);
                float h_g = lerpf_01_fb(156.0f, 13.0f, 0.65f * shelf_step + 0.35f * deep_t);
                float h_b = lerpf_01_fb(158.0f, 34.0f, 0.65f * shelf_step + 0.35f * deep_t);

                // 熱水裂罅外で控えめに段丘等深線を調和 (28%: バイオームのシャープな輪郭を保持)
                const float bathy_mix = sub_water_w * (1.0f - w_rift * 0.90f) * 0.28f;
                rgb[0] = lerpf_01_fb(rgb[0], h_r, bathy_mix);
                rgb[1] = lerpf_01_fb(rgb[1], h_g, bathy_mix);
                rgb[2] = lerpf_01_fb(rgb[2], h_b, bathy_mix);

                // (a1) 海山プラトー (ID 15): 急崖玄武岩縞目 + 段丘珊瑚/ケルプ岩盤粒状ディテール
                const float grad_hex_dz = std::sqrt(gx_geo * gx_geo + gy_geo * gy_geo) * (static_cast<float>(CEL_TEX_GRAD_SCALE_DIV) * 0.5f);
                if (w_seamount > 0.04f) {
                    const float strata_n    = ridged_fbm2d_scalar_04_fb(ix * 3.8f, iy * 3.8f, seed_rdg ^ 0x241A8F01U);
                    const float reef_band   = fbm2d_01_fb(ix * 2.2f, iy * 2.2f, seed_m1 ^ 0x241A8F01U, 3);
                    const float rock_grit   = 0.55f * n_grit + 0.45f * n_fine;
                    const float slope_cliff = smoothstepf_01_fb(180.0f, 520.0f, grad_hex_dz);

                    float sm_r = rgb[0] * lerpf_01_fb(0.76f, 1.24f, clamp01f_01_fb(0.45f + 0.32f * reef_band + 0.23f * rock_grit));
                    float sm_g = rgb[1] * lerpf_01_fb(0.78f, 1.22f, clamp01f_01_fb(0.45f + 0.32f * reef_band + 0.23f * rock_grit));
                    float sm_b = rgb[2] * lerpf_01_fb(0.80f, 1.20f, clamp01f_01_fb(0.45f + 0.32f * reef_band + 0.23f * rock_grit));

                    // 海山斜面断崖の暗色玄武岩層理
                    const float cliff_tex = clamp01f_01_fb(0.35f + 0.50f * strata_n + 0.15f * n_grit);
                    sm_r = lerpf_01_fb(sm_r, lerpf_01_fb(14.0f, 38.0f, cliff_tex), slope_cliff * 0.72f);
                    sm_g = lerpf_01_fb(sm_g, lerpf_01_fb(34.0f, 76.0f, cliff_tex), slope_cliff * 0.72f);
                    sm_b = lerpf_01_fb(sm_b, lerpf_01_fb(50.0f, 98.0f, cliff_tex), slope_cliff * 0.72f);

                    const float sm_w = w_seamount * sub_water_w * 0.78f;
                    rgb[0] = lerpf_01_fb(rgb[0], sm_r, sm_w);
                    rgb[1] = lerpf_01_fb(rgb[1], sm_g, sm_w);
                    rgb[2] = lerpf_01_fb(rgb[2], sm_b, sm_w);
                }

                // (a2) カルデラ浅瀬礁湖 (ID 16): シャープなアイボリー環礁リム + 深いエメラルド中央礁湖
                if (w_caldera > 0.04f) {
                    const float reef_rim_w = smoothstepf_01_fb(-62.0f, -6.0f, rel_elev + 12.0f * n_detail + 6.0f * n_grit);
                    const float bommie_n   = fbm2d_01_fb(ix * 3.8f, iy * 3.8f, seed_m2 ^ 0x3F72A19CU, 3);
                    const float coral_edge = smoothstepf_01_fb(0.22f, 0.56f, bommie_n + 0.30f * n_grit);

                    // 深部礁湖色 [22, 118, 124]..[42, 168, 158] vs 外輪浅水サンゴリム [96, 214, 198]..[156, 236, 214]
                    float lag_r = lerpf_01_fb(22.0f, 52.0f, coral_edge);
                    float lag_g = lerpf_01_fb(116.0f, 178.0f, coral_edge);
                    float lag_b = lerpf_01_fb(122.0f, 164.0f, coral_edge);

                    const float rim_bright = clamp01f_01_fb(0.42f + 0.40f * bommie_n + 0.18f * n_grit);
                    lag_r = lerpf_01_fb(lag_r, lerpf_01_fb(92.0f, 164.0f, rim_bright), reef_rim_w * 0.85f);
                    lag_g = lerpf_01_fb(lag_g, lerpf_01_fb(208.0f, 238.0f, rim_bright), reef_rim_w * 0.85f);
                    lag_b = lerpf_01_fb(lag_b, lerpf_01_fb(192.0f, 216.0f, rim_bright), reef_rim_w * 0.85f);

                    const float s_w = w_caldera * sub_water_w * 0.84f;
                    rgb[0] = lerpf_01_fb(rgb[0], lag_r, s_w);
                    rgb[1] = lerpf_01_fb(rgb[1], lag_g, s_w);
                    rgb[2] = lerpf_01_fb(rgb[2], lag_b, s_w);
                }

                // (a3) 高圧結晶 Ice VII 露頭 (ID 19): 多軸異方性劈開結晶ファセット + 高コントラスト結晶段差
                if (w_icevii > 0.04f) {
                    const float ax1_x = ix * 0.848f + iy * 0.530f;
                    const float ax1_y = -ix * 0.530f + iy * 0.848f;
                    const float ax2_x = ix * 0.883f - iy * 0.469f;
                    const float ax2_y = ix * 0.469f + iy * 0.883f;
                    const float plate_1 = ridged_fbm2d_scalar_04_fb(ax1_x * 2.2f, ax1_y * 3.8f, seed_rdg ^ 0x77A19C03U);
                    const float plate_2 = ridged_fbm2d_scalar_04_fb(ax2_x * 2.6f, ax2_y * 4.4f, seed_rdg ^ 0x519D4F21U);
                    const float facet_f = fbm2d_01_fb(ax1_x * 1.9f, ax2_y * 1.9f, seed_m1 ^ 0x628A31E9U, 2);

                    const float plate_tier = clamp01f_01_fb(0.50f + 0.48f * facet_f + 0.14f * n_grit);
                    const float edge_ridge = std::max(
                        smoothstepf_01_fb(0.64f, 0.92f, plate_1),
                        smoothstepf_01_fb(0.66f, 0.93f, plate_2)
                    );
                    float cr_r = lerpf_01_fb(12.0f, 44.0f, plate_tier);
                    float cr_g = lerpf_01_fb(28.0f, 98.0f, plate_tier);
                    float cr_b = lerpf_01_fb(74.0f, 198.0f, plate_tier);

                    cr_r = lerpf_01_fb(cr_r, 118.0f, edge_ridge * 0.78f);
                    cr_g = lerpf_01_fb(cr_g, 192.0f, edge_ridge * 0.78f);
                    cr_b = lerpf_01_fb(cr_b, 246.0f, edge_ridge * 0.78f);

                    const float c_w = w_icevii * sub_water_w * 0.82f;
                    rgb[0] = lerpf_01_fb(rgb[0], cr_r, c_w);
                    rgb[1] = lerpf_01_fb(rgb[1], cr_g, c_w);
                    rgb[2] = lerpf_01_fb(rgb[2], cr_b, c_w);
                }

                // (a4) 氷縁・漂流氷山の海中氷キール浅瀬ハロー
                if (w_ice_cap > 0.04f && rel_elev > -220.0f) {
                    const float keel_t = w_ice_cap * sub_water_w * smoothstepf_01_fb(-220.0f, -2.0f, rel_elev) * 0.72f;
                    rgb[0] = lerpf_01_fb(rgb[0], 54.0f, keel_t);
                    rgb[1] = lerpf_01_fb(rgb[1], 158.0f, keel_t);
                    rgb[2] = lerpf_01_fb(rgb[2], 196.0f, keel_t);
                }
            }

            // Phase B: 海上露出地形の 4K 純粋 Albedo 質感 (火山群島山脈 ID 18 + 高密度氷原・流氷 ID 20)
            if (land_alpha > 0.02f) {
                const float grad_hex_dz = std::sqrt(gx_geo * gx_geo + gy_geo * gy_geo) * (static_cast<float>(CEL_TEX_GRAD_SCALE_DIV) * 0.5f);

                // (b1) 火山群島山脈 (ID 18): 黒玄武岩海岸 -> 苔むした中腹 -> 急峻玄武岩脊 -> 火口軽石頂上
                if (w_islet > 0.04f) {
                    const float rock_n    = ridged_fbm2d_scalar_04_fb(ix * 4.4f, iy * 4.4f, seed_rdg ^ 0x4E81B2C9U);
                    const float rock_fine = ridged_fbm2d_scalar_04_fb(ix * 9.5f, iy * 9.5f, seed_rdg ^ 0x82A3F117U);
                    const float moss_n    = fbm2d_01_fb(ix * 3.8f, iy * 3.8f, seed_m1 ^ 0x62F19D37U, 3);

                    const float shore_rock = (1.0f - smoothstepf_01_fb(8.0f, 65.0f, rel_elev)) * smoothstepf_01_fb(0.0f, 0.35f, w_islet);
                    const float steep_w    = smoothstepf_01_fb(150.0f, 440.0f, grad_hex_dz);
                    const float ridge_w    = smoothstepf_01_fb(340.0f, 900.0f, rel_elev);
                    const float ash_peak_w = smoothstepf_01_fb(1150.0f, 1850.0f, rel_elev);
                    const float rock_w     = clamp01f_01_fb(std::max(steep_w * 0.90f, ridge_w * 0.95f));

                    // 沿岸モス・熱帯シダ植生
                    const float foliage_t = clamp01f_01_fb(0.46f + 0.36f * moss_n + 0.18f * n_grit);
                    float i_r = lerpf_01_fb(36.0f, 88.0f, foliage_t);
                    float i_g = lerpf_01_fb(72.0f, 134.0f, foliage_t);
                    float i_b = lerpf_01_fb(38.0f, 68.0f, foliage_t);

                    // 急峻山腹の黒玄武岩岩脈
                    const float basalt_v = clamp01f_01_fb(0.22f + 0.46f * rock_n + 0.22f * rock_fine + 0.10f * n_fine);
                    i_r = lerpf_01_fb(i_r, lerpf_01_fb(34.0f, 88.0f, basalt_v), rock_w);
                    i_g = lerpf_01_fb(i_g, lerpf_01_fb(36.0f, 86.0f, basalt_v), rock_w);
                    i_b = lerpf_01_fb(i_b, lerpf_01_fb(40.0f, 92.0f, basalt_v), rock_w);

                    // 海岸岩礁の濡れ黒玄武岩エッジ
                    i_r = lerpf_01_fb(i_r, lerpf_01_fb(30.0f, 56.0f, n_grit * 0.5f + 0.5f), shore_rock * 0.62f);
                    i_g = lerpf_01_fb(i_g, lerpf_01_fb(34.0f, 60.0f, n_grit * 0.5f + 0.5f), shore_rock * 0.62f);
                    i_b = lerpf_01_fb(i_b, lerpf_01_fb(36.0f, 58.0f, n_grit * 0.5f + 0.5f), shore_rock * 0.62f);

                    // 高峰火山灰・軽石尾根 (> 1,150m)
                    const float ash_t = clamp01f_01_fb(0.40f + 0.42f * rock_fine + 0.18f * n_grit);
                    i_r = lerpf_01_fb(i_r, lerpf_01_fb(126.0f, 184.0f, ash_t), ash_peak_w * 0.85f);
                    i_g = lerpf_01_fb(i_g, lerpf_01_fb(124.0f, 178.0f, ash_t), ash_peak_w * 0.85f);
                    i_b = lerpf_01_fb(i_b, lerpf_01_fb(120.0f, 168.0f, ash_t), ash_peak_w * 0.85f);

                    const float is_mix = w_islet * land_alpha;
                    rgb[0] = lerpf_01_fb(rgb[0], i_r, is_mix);
                    rgb[1] = lerpf_01_fb(rgb[1], i_g, is_mix);
                    rgb[2] = lerpf_01_fb(rgb[2], i_b, is_mix);
                    rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(214.0f, 236.0f, rock_w), is_mix * 0.88f);
                }

                // (b2) 夜側永久凍結氷殻 ＆ 流氷・氷山群 (ID 20): 氷河流線 + 2重交差青白クレバス網 + 氷棚段差青氷帯
                if (w_ice_cap > 0.04f) {
                    const float flow_bend  = fbm2d_01_fb(ix * 0.45f, iy * 0.45f, seed_mx ^ 0x3C6EF372U, 2);
                    const float flow_line  = fbm2d_01_fb(ix * 0.58f + flow_bend * 0.55f, iy * 2.85f, seed_m1 ^ 0x1B93F402U, 3);
                    const float sastrugi   = fbm2d_01_fb(ix * 1.55f, iy * 5.80f, seed_m2 ^ 0x6D2B79F5U, 2);

                    const float crev_prim  = ridged_fbm2d_scalar_04_fb(ix * 1.55f + n_macro_x * 0.55f, iy * 2.25f + n_macro_y * 0.55f, seed_rdg ^ 0x5A827999U);
                    const float crev_cross = ridged_fbm2d_scalar_04_fb((ix - iy * 0.48f) * 3.10f, (iy + ix * 0.48f) * 3.10f, seed_rdg ^ 0x71D3A21BU);
                    const float crev_net   = std::max(
                        smoothstepf_01_fb(0.56f, 0.85f, crev_prim),
                        smoothstepf_01_fb(0.62f, 0.88f, crev_cross) * 0.82f
                    );
                    const float ice_cliff  = smoothstepf_01_fb(75.0f, 210.0f, grad_hex_dz);
                    const float dome_elev  = clamp01f_01_fb(rel_elev / 1850.0f);
                    const float is_berg_lo = 1.0f - smoothstepf_01_fb(65.0f, 160.0f, rel_elev);
                    const float snow_var   = clamp01f_01_fb(0.46f + 0.34f * flow_line + 0.14f * sastrugi + 0.06f * n_grit);

                    // 白飛びを抑えた流線ブルーグレイ階調 [144,182,218] -> [206,226,242]
                    float sr = lerpf_01_fb(138.0f, 206.0f, snow_var);
                    float sg = lerpf_01_fb(176.0f, 224.0f, snow_var);
                    float sb = lerpf_01_fb(214.0f, 240.0f, snow_var);

                    // 高地氷床ドームの澄んだ雪原稜線 (+208..+238 でサストルギ模様を維持)
                    sr = lerpf_01_fb(sr, lerpf_01_fb(186.0f, 228.0f, snow_var), dome_elev * 0.62f);
                    sg = lerpf_01_fb(sg, lerpf_01_fb(208.0f, 238.0f, snow_var), dome_elev * 0.62f);
                    sb = lerpf_01_fb(sb, lerpf_01_fb(228.0f, 246.0f, snow_var), dome_elev * 0.62f);

                    // 低高度の漂流卓状氷山は縁をくっきり白く際立たせる
                    sr = lerpf_01_fb(sr, 228.0f, is_berg_lo * 0.42f * (1.0f - crev_net));
                    sg = lerpf_01_fb(sg, 238.0f, is_berg_lo * 0.42f * (1.0f - crev_net));
                    sb = lerpf_01_fb(sb, 248.0f, is_berg_lo * 0.42f * (1.0f - crev_net));

                    // 氷棚段差・氷河谷壁の露出コバルト青氷帯
                    const float cliff_pat = 0.5f + 0.5f * flow_line;
                    sr = lerpf_01_fb(sr, lerpf_01_fb(72.0f, 128.0f, cliff_pat), ice_cliff * 0.80f);
                    sg = lerpf_01_fb(sg, lerpf_01_fb(134.0f, 184.0f, cliff_pat), ice_cliff * 0.80f);
                    sb = lerpf_01_fb(sb, lerpf_01_fb(196.0f, 228.0f, cliff_pat), ice_cliff * 0.80f);

                    // 深青クレバス割れ目コア [36, 94, 166]
                    sr = lerpf_01_fb(sr, 36.0f,  crev_net * 0.84f);
                    sg = lerpf_01_fb(sg, 94.0f,  crev_net * 0.80f);
                    sb = lerpf_01_fb(sb, 166.0f, crev_net * 0.66f);

                    const float cap_mix = w_ice_cap * land_alpha;
                    rgb[0] = lerpf_01_fb(rgb[0], sr, cap_mix);
                    rgb[1] = lerpf_01_fb(rgb[1], sg, cap_mix);
                    rgb[2] = lerpf_01_fb(rgb[2], sb, cap_mix);
                    rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(194.0f, 128.0f, std::max(crev_net, ice_cliff * 0.7f)), cap_mix * 0.90f);
                }
            }

            // Phase C: 浅海バリアリーフ縁取り ＆ マット波打ち際リム (白ギザギザ反射の完全抑止)
            if (coast_elev < 0.0f && coast_elev > -180.0f) {
                const float shelf_glow = sub_water_w * smoothstepf_01_fb(-180.0f, -5.0f, coast_elev) * 0.36f;
                const float ice_rim    = smoothstepf_01_fb(0.25f, 0.75f, w_ice_cap);
                const float r_sh = lerpf_01_fb(52.0f, 108.0f, ice_rim);
                const float g_sh = lerpf_01_fb(162.0f, 178.0f, ice_rim);
                const float b_sh = lerpf_01_fb(166.0f, 208.0f, ice_rim);
                rgb[0] = lerpf_01_fb(rgb[0], r_sh, shelf_glow);
                rgb[1] = lerpf_01_fb(rgb[1], g_sh, shelf_glow);
                rgb[2] = lerpf_01_fb(rgb[2], b_sh, shelf_glow);
            }
            const float shore_rim = 4.0f * land_alpha * (1.0f - land_alpha);
            if (shore_rim > 0.01f) {
                const float ink = 1.0f - shore_rim * 0.22f;
                rgb[0] *= ink;
                rgb[1] *= ink;
                rgb[2] *= (1.0f - shore_rim * 0.14f);
                rough_val = lerpf_01_fb(rough_val, std::max(rough_val, 228.0f), shore_rim);
            }

            // Phase D: Ice VII 電青ファセット結晶エッジ ＆ 熱水裂罅 [ID 17] の鉱物沈殿・亀裂地熱
            if (cfg.sublimation_boost_permille > 0U && w_icevii > 0.06f) {
                const float vein_sharp = smoothstepf_01_fb(0.54f, 0.88f, ridged_fbm2d_scalar_04_fb(ix * 4.2f, iy * 4.2f, seed_rdg ^ 0xA9E31245U));
                const float sub_mod = sub_geo + n_grit * 9.0f;
                const float sub_min = static_cast<float>(cfg.sublimation_min_u8);
                if (sub_mod > sub_min) {
                    const float s_den = std::max(1.0f, 255.0f - sub_min);
                    const float sub_t = clamp01f_01_fb(((sub_mod - sub_min) / s_den) * sub_scale * (0.45f + 0.55f * vein_sharp)) * w_icevii * 0.88f;
                    rgb[0] = lerpf_01_fb(rgb[0], 138.0f, sub_t);
                    rgb[1] = lerpf_01_fb(rgb[1], 214.0f, sub_t);
                    rgb[2] = lerpf_01_fb(rgb[2], 252.0f, sub_t);
                }
            }

            if (cfg.flag_enable_volcanic_glow != 0U && cfg.volcanic_glow_permille > 0U &&
                (w_rift > 0.08f || volc_geo > 205.0f)) {
                // 熱水噴出孔クラスター周辺の黒曜石岩壁 ＋ 局在黄土硫黄・銅青緑 鉱物沈殿パッチ
                if (w_rift > 0.08f) {
                    const float bas_ledge = ridged_fbm2d_scalar_04_fb(ix * 2.8f, iy * 2.8f, seed_rdg ^ 0x1144A89DU);
                    const float ridge_obs = smoothstepf_01_fb(0.35f, 0.85f, bas_ledge);
                    rgb[0] = lerpf_01_fb(rgb[0], lerpf_01_fb(10.0f, 34.0f, ridge_obs), w_rift * 0.75f);
                    rgb[1] = lerpf_01_fb(rgb[1], lerpf_01_fb(13.0f, 36.0f, ridge_obs), w_rift * 0.75f);
                    rgb[2] = lerpf_01_fb(rgb[2], lerpf_01_fb(20.0f, 44.0f, ridge_obs), w_rift * 0.75f);

                    const float vent_patch = fbm2d_01_fb(ix * 1.45f, iy * 1.45f, seed_m1 ^ 0xB3192C7DU, 2);
                    const float chem_t     = smoothstepf_01_fb(0.24f, 0.56f, vent_patch + 0.16f * n_detail) * w_rift * 0.58f;
                    const float copp_t     = smoothstepf_01_fb(0.28f, 0.60f, -vent_patch + 0.16f * n_grit) * w_rift * 0.52f;
                    rgb[0] = lerpf_01_fb(rgb[0], 172.0f, chem_t);
                    rgb[1] = lerpf_01_fb(rgb[1], 124.0f, chem_t);
                    rgb[2] = lerpf_01_fb(rgb[2], 42.0f,  chem_t);
                    rgb[0] = lerpf_01_fb(rgb[0], 38.0f,  copp_t);
                    rgb[1] = lerpf_01_fb(rgb[1], 148.0f, copp_t);
                    rgb[2] = lerpf_01_fb(rgb[2], 140.0f, copp_t);
                }

                // 鋭利・細密な編組熱水マグマ亀裂コア (橙 [255,118,28] -> 高温黄 [255,220,96])
                const float fiss_a      = ridged_fbm2d_scalar_04_fb(ix * 4.4f, iy * 4.4f, seed_rdg ^ 0x9C2B3D4EU);
                const float fiss_b      = ridged_fbm2d_scalar_04_fb(ix * 8.8f, iy * 8.8f, seed_rdg ^ 0x3D1F8A2CU);
                const float vein_sharp  = std::max(smoothstepf_01_fb(0.70f, 0.94f, fiss_a), smoothstepf_01_fb(0.76f, 0.96f, fiss_b) * 0.72f);
                const float core_hot    = smoothstepf_01_fb(0.80f, 0.97f, fiss_a);
                const float volc_mod    = volc_geo + n_grit * 8.0f;
                const float volc_min    = static_cast<float>(cfg.volcanic_glow_min_u8);
                if (volc_mod > volc_min) {
                    const float v_den   = std::max(1.0f, 255.0f - volc_min);
                    const float v_ratio = (volc_mod - volc_min) / v_den;
                    const float zone_w  = std::max(w_rift, smoothstepf_01_fb(205.0f, 245.0f, volc_geo) * 0.72f);
                    const float volc_t  = clamp01f_01_fb(v_ratio * vein_sharp * volc_scale) * zone_w;
                    const float gr = lerpf_01_fb(static_cast<float>(cfg.volcanic_glow_rgb[0]), 255.0f, core_hot);
                    const float gg = lerpf_01_fb(static_cast<float>(cfg.volcanic_glow_rgb[1]), 212.0f, core_hot);
                    const float gb = lerpf_01_fb(static_cast<float>(cfg.volcanic_glow_rgb[2]), 82.0f,  core_hot);
                    rgb[0] = lerpf_01_fb(rgb[0], gr, volc_t);
                    rgb[1] = lerpf_01_fb(rgb[1], gg, volc_t);
                    rgb[2] = lerpf_01_fb(rgb[2], gb, volc_t);
                    rough_val = lerpf_01_fb(rough_val, 178.0f, volc_t * 0.35f);
                }
            }

            // Phase E: 火山群島小島上の微小河川 (夜側氷殻上は完全抑止)
            const float n_rv_x    = fbm2d_01_fb(ix * 0.85f, iy * 0.85f, seed_rv1, 2);
            const float n_rv_y    = fbm2d_01_fb(ix * 0.85f, iy * 0.85f, seed_rv2, 2);
            const float flat_f    = clamp01f_01_fb(1.0f - slope_geo * 0.0022f);
            const float meand_amp = 0.12f + 0.24f * flat_f;
            const float rx_w      = x_step + meand_amp * step_warp_x * n_rv_x;
            const float ry_w      = y_step + meand_amp * step_warp_y * n_rv_y;
            const HexTriSample01Fb tri_riv = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(rx_w, ry_w, width, height)
                                                 : sample_hex_triangle_01_fb(rx_w, ry_w, width, height);

            float riv_cov = 0.0f, bank_cov = 0.0f, valley_cov = 0.0f;
            eval_terran_river_coverage_04_fb(
                rx_w, ry_w, width, height, tri_riv, elevation_m, field, cache, cfg,
                layout, riv_cov, bank_cov, valley_cov
            );
            if (riv_cov > 0.001f || valley_cov > 0.001f) {
                const float ice_block = 1.0f - smoothstepf_01_fb(0.15f, 0.45f, w_ice_cap);
                const float thaw_w    = smoothstepf_01_fb(0.08f, 0.17f, temp_geo * (1.0f / 255.0f)) * ice_block;
                const float mouth_fade = clamp01f_01_fb(land_alpha * 1.15f) * thaw_w;
                const float water_mix  = riv_cov * mouth_fade * riv_blend;
                if (water_mix > 0.001f) {
                    for (int c = 0; c < 3; ++c) {
                        rgb[c] = lerpf_01_fb(rgb[c], static_cast<float>(cfg.river_tint_rgb[c]), water_mix);
                    }
                    rough_val = lerpf_01_fb(rough_val, 80.0f, water_mix);
                    if (riv_cov * mouth_fade >= 0.35f) {
                        ++out_river_pixels;
                    }
                }
            }

            // Phase F: Bit 7 放射線励起オーバーレイ
            float flare_w = 0.0f;
            for (int k = 0; k < 3; ++k) {
                if ((biome_id_array[tri_bio.idx[k]] & BIOME_FLARE_RADIATION_MASK) != 0U) {
                    flare_w += bw[k];
                }
            }
            if (flare_w > 0.02f) {
                const float f_mix = flare_w * 0.42f;
                for (int c = 0; c < 3; ++c) {
                    rgb[c] = lerpf_01_fb(rgb[c], static_cast<float>(cfg.flare_tint_rgb[c]), f_mix);
                }
                rough_val = lerpf_01_fb(rough_val, static_cast<float>(cfg.flare_roughness_u8), flare_w * 0.50f);
                if (flare_w >= 0.35f) {
                    ++out_flare_pixels;
                }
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
// 3. エントリーポイント: execute_hycean_albedo_compositor_oddq_05_fb
// ----------------------------------------------------------------------------

inline CelTexDiagCode execute_hycean_albedo_compositor_oddq_05_fb(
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
        if (out_report != nullptr) {
            *out_report = report;
        }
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

    run_hycean_subpixel_composite_core_05_fb(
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

#endif // B_SYSTEM_FB_05_FB_HYCEAN_ALBEDO_COMPOSITOR_HPP
