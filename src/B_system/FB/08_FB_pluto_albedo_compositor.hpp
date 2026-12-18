// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef B_SYSTEM_FB_08_FB_PLUTO_ALBEDO_COMPOSITOR_HPP
#define B_SYSTEM_FB_08_FB_PLUTO_ALBEDO_COMPOSITOR_HPP

// ============================================================================
// B_system 天体05 (Pluto 極低温揮発性氷惑星) 4K 純粋 Albedo テクスチャ合成 FB:
//   08_FB_pluto_albedo_compositor (Cycle 2: 境界鋸歯・スタンプ感根絶 + 高精密仕上げ)
// 責務:
//   - 単一 WebP 完結 (RGB = 太陽方位非依存の純粋 Albedo + 微弱無方向谷底 AO, Alpha = Roughness)
//   - 低〜中周波 0.48 hex 級滑らかドメインワープ ＋ 連続標高/属性グラデーションで鋸歯境界根絶
//   - スプートニク多角形セルの温かなアプリコット〜アイボリー色調差 [ID 35]
//   - 標高連動・破砕岩壁・谷底暗赤褐ソリン堆積を伴うアル・イドリーシー連山 [ID 36]
//   - 周縁融合型 タルタロス・ドルサ [ID 37] / 昇華ピット原 [ID 38] / 氷火山ローブ [ID 40]
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "01_FB_celestial_texture_compositor.hpp"
#include "04_FB_terran_albedo_compositor.hpp"

// ----------------------------------------------------------------------------
// 1. 動的太陽光PBR向け Pluto 純粋 Albedo パレット (Class 05: ID 35..41)
// ----------------------------------------------------------------------------

inline CelTexBiomePaletteST make_pluto_albedo_palette_08_fb() noexcept {
    CelTexBiomePaletteST pal = make_default_celestial_texture_palette_01_fb();

    // --- Class 05: Pluto (ID 35..41) --- New Horizons 調和ピュア Albedo ---
    assign_palette_slot_01_fb(pal, 35, 184, 166, 148,  222, 206, 188,  242, 232, 218,  156, 128); // Sputnik Nitrogen Ice Plains
    assign_palette_slot_01_fb(pal, 36,  92,  46,  36,  164, 152, 146,  232, 234, 240,  222, 182); // Al-Idrisi Chaos Montes
    assign_palette_slot_01_fb(pal, 37,  96,  48,  38,  156, 114,  96,  224, 204, 192,  226, 188); // Tartarus Penitentes Spires
    assign_palette_slot_01_fb(pal, 38,  72,  48,  38,  136,  96,  74,  198, 174, 152,  218, 184); // Sublimation Pit Field
    assign_palette_slot_01_fb(pal, 39,  56,  24,  18,  102,  52,  38,  164, 112,  90,  228, 194); // Dark Tholin Cthulhu Highlands
    assign_palette_slot_01_fb(pal, 40,  62,  36,  34,  132,  96,  86,  204, 186, 176,  222, 184); // Giant Cryovolcanic Dome
    assign_palette_slot_01_fb(pal, 41, 196, 184, 170,  226, 218, 208,  245, 241, 235,  182, 148); // Polar Methane Snow (Lowell Regio)
    return pal;
}

// ----------------------------------------------------------------------------
// 2. 高精細 2D セルラーピット (昇華ドリーネ用)
// ----------------------------------------------------------------------------

inline float voronoi_pit_f1_2d_08_fb(
    float px,
    float py,
    uint32_t seed32
) noexcept {
    const int32_t ix = static_cast<int32_t>(std::floor(px));
    const int32_t iy = static_cast<int32_t>(std::floor(py));
    float min_d2 = 1.0e9f;

    for (int32_t dy = -1; dy <= 1; ++dy) {
        for (int32_t dx = -1; dx <= 1; ++dx) {
            const int32_t cx = ix + dx;
            const int32_t cy = iy + dy;
            const uint32_t h1 = static_cast<uint32_t>(cx) * 374761393U
                              ^ static_cast<uint32_t>(cy) * 668265263U
                              ^ seed32;
            const uint32_t ha = h1 * 1274126177U;
            const uint32_t hb = (h1 ^ 0x9E3779B9U) * 2246822519U;
            const float jx = 0.18f + 0.64f * (static_cast<float>((ha >> 8) & 0xFFFFU) / 65535.0f);
            const float jy = 0.18f + 0.64f * (static_cast<float>((hb >> 8) & 0xFFFFU) / 65535.0f);
            const float vx = (static_cast<float>(cx) + jx) - px;
            const float vy = (static_cast<float>(cy) + jy) - py;
            const float d2 = vx * vx + vy * vy;
            if (d2 < min_d2) {
                min_d2 = d2;
            }
        }
    }
    return std::sqrt(std::max(0.0f, min_d2));
}

// ----------------------------------------------------------------------------
// 3. Pluto 4K 純粋 Albedo サブピクセル合成コア (odd-r / odd-q 両対応)
// ----------------------------------------------------------------------------

inline void run_pluto_subpixel_composite_core_08_fb(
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
    const uint32_t seed_pit = seed_lo ^ 0x6D39A2C1U;

    for (size_t py = 0U; py < tex_h; ++py) {
        const float v      = 1.0f - (static_cast<float>(py) + 0.5f) * inv_tex_h;
        const float y_step = v * layout.span_y_step + layout.y_origin_off;

        for (size_t px = 0U; px < tex_w; ++px) {
            const float u      = (static_cast<float>(px) + 0.5f) * inv_tex_w;
            const float x_step = u * layout.span_x_step + layout.x_origin_off;

            const HexTriSample01Fb tri_geo = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(x_step, y_step, width, height)
                                                 : sample_hex_triangle_01_fb(x_step, y_step, width, height);

            float gx_geo  = 0.0f;
            float gy_geo  = 0.0f;
            float lap_geo = 0.0f;
            for (int k = 0; k < 3; ++k) {
                const size_t vi = tri_geo.idx[k];
                const float  wk = tri_geo.w[k];
                gx_geo  += wk * cache[vi].gx;
                gy_geo  += wk * cache[vi].gy_img;
                lap_geo += wk * cache[vi].lap;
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

            // 十分な振幅の低〜中周波ドメインワープで6角形直線辺の鋸歯を完全曲げ消し (高周波トゲゼロ)
            const float warp_eff = std::max(0.42f, warp_amp * 2.15f);
            const float x_warp   = x_step + warp_eff * step_warp_x * (0.64f * n_macro_x + 0.36f * n_med_x);
            const float y_warp   = y_step + warp_eff * step_warp_y * (0.64f * n_macro_y + 0.36f * n_med_y);
            const HexTriSample01Fb tri_bio = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(x_warp, y_warp, width, height)
                                                 : sample_hex_triangle_01_fb(x_warp, y_warp, width, height);

            float elev_lin  = 0.0f;
            float moist_lin = 0.0f;
            float volc_lin  = 0.0f;
            float sub_lin   = 0.0f;
            float temp_lin  = 0.0f;
            float rad_lin   = 0.0f;

            float w_sputnik = 0.0f;
            float w_chaos   = 0.0f;
            float w_blade   = 0.0f;
            float w_pit     = 0.0f;
            float w_cthulhu = 0.0f;
            float w_dome    = 0.0f;
            float w_polar   = 0.0f;

            for (int k = 0; k < 3; ++k) {
                const size_t  vi  = tri_bio.idx[k];
                const float   wl  = clamp01f_01_fb(tri_bio.w[k]);
                const uint8_t bid = static_cast<uint8_t>(biome_id_array[vi] & CEL_TEX_BIOME_MASK_7BIT);

                elev_lin  += wl * static_cast<float>(elevation_m[vi]);
                moist_lin += wl * static_cast<float>(field.moisture_u8[vi]);
                volc_lin  += wl * static_cast<float>(field.volcanic_u8[vi]);
                sub_lin   += wl * static_cast<float>(field.sublimation_u8[vi]);
                temp_lin  += wl * static_cast<float>(field.temperature_u8[vi]);
                rad_lin   += wl * static_cast<float>(field.radiation_u8[vi]);

                if (bid == 35U) w_sputnik += wl;
                else if (bid == 36U) w_chaos += wl;
                else if (bid == 37U) w_blade += wl;
                else if (bid == 38U) w_pit += wl;
                else if (bid == 39U) w_cthulhu += wl;
                else if (bid == 40U) w_dome += wl;
                else if (bid == 41U) w_polar += wl;
            }

            const float elev_n = clamp01f_01_fb((elev_lin + 1850.0f) / 5200.0f);
            float base_rgb[3]{0.0f, 0.0f, 0.0f};
            float rough_val = 212.0f;
            {
                float b_r = 0.0f, min_r = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    const float wk = clamp01f_01_fb(tri_bio.w[k]);
                    uint8_t mid = static_cast<uint8_t>(biome_id_array[tri_bio.idx[k]] & CEL_TEX_BIOME_MASK_7BIT);
                    if (mid == 35U || mid == 36U) mid = 39U; // スプートニク岸辺の焦げ茶フリンジ滲みを防止
                    const CelTexBiomeColorEntryST& e = palette.entries[mid];
                    for (int c = 0; c < 3; ++c) {
                        const float col_m = static_cast<float>(e.midtone_rgb[c]);
                        const float col_h = static_cast<float>(e.highlight_rgb[c]);
                        base_rgb[c] += wk * lerpf_01_fb(col_m, col_h, elev_n * 0.45f);
                    }
                    b_r   += wk * static_cast<float>(e.base_roughness_u8);
                    min_r += wk * static_cast<float>(e.min_roughness_u8);
                }
                rough_val = lerpf_01_fb(b_r, min_r, elev_n * 0.25f);
            }

            const float cav_neg   = clamp01f_01_fb(-std::tanh(lap_geo * 1.75f));
            const float cavity_ao = 1.0f - cav_neg * std::min(0.20f, 0.11f + 0.08f * micro_str);
            float rgb[3]{
                base_rgb[0] * cavity_ao,
                base_rgb[1] * cavity_ao,
                base_rgb[2] * cavity_ao
            };

            const float grain = (0.35f * n_detail + 0.40f * n_grit + 0.25f * n_fine) * grain_amp * 0.15f;
            rgb[0] += grain; rgb[1] += grain; rgb[2] += grain;

            const float grad_hex_dz = std::sqrt(gx_geo * gx_geo + gy_geo * gy_geo)
                                    * (static_cast<float>(CEL_TEX_GRAD_SCALE_DIV) * 0.5f);

            // -----------------------------------------------------------------
            // 先にベース地殻アルベドを計算 (Cthulhu 暗色ソリン高地を基準面とし他バイオームが滑らかに融合)
            // -----------------------------------------------------------------
            {
                const float reg_n    = fbm2d_01_fb(ix * 2.1f, iy * 2.1f, seed_m1 ^ 0x39104AB1U, 3);
                const float grit_n   = ridged_fbm2d_scalar_04_fb(ix * 4.6f, iy * 4.6f, seed_rdg ^ 0x3977C205U);
                const float micro_rk = ridged_fbm2d_scalar_04_fb(ix * 9.8f, iy * 9.8f, seed_rdg ^ 0x39B841D7U);
                const float strata   = 0.5f + 0.5f * std::sin((elev_lin + 110.0f * reg_n) * 0.036f);
                const float tholin_raw = clamp01f_01_fb(rad_lin / 220.0f + 0.16f * reg_n + 0.14f * (grit_n - 0.5f) - 0.12f * strata);
                const float tholin_d = smoothstepf_01_fb(0.18f, 0.86f, tholin_raw);
                const float rim_ice  = smoothstepf_01_fb(118.0f, 218.0f, moist_lin + 14.0f * grit_n);
                const float cliff_w  = smoothstepf_01_fb(95.0f, 320.0f, grad_hex_dz);

                const float dust_v = clamp01f_01_fb(0.36f + 0.36f * grit_n + 0.28f * micro_rk);
                const float mid_r  = lerpf_01_fb(112.0f, 170.0f, dust_v);
                const float mid_g  = lerpf_01_fb( 70.0f, 122.0f, dust_v);
                const float mid_b  = lerpf_01_fb( 54.0f,  98.0f, dust_v);

                const float drk_r  = lerpf_01_fb( 50.0f,  92.0f, dust_v);
                const float drk_g  = lerpf_01_fb( 24.0f,  46.0f, dust_v);
                const float drk_b  = lerpf_01_fb( 18.0f,  34.0f, dust_v);

                float q_r = lerpf_01_fb(mid_r, drk_r, tholin_d * 0.86f);
                float q_g = lerpf_01_fb(mid_g, drk_g, tholin_d * 0.86f);
                float q_b = lerpf_01_fb(mid_b, drk_b, tholin_d * 0.86f);

                q_r = lerpf_01_fb(q_r, 62.0f, cliff_w * 0.34f);
                q_g = lerpf_01_fb(q_g, 34.0f, cliff_w * 0.34f);
                q_b = lerpf_01_fb(q_b, 26.0f, cliff_w * 0.34f);

                const float fr_t = clamp01f_01_fb(0.35f + 0.45f * micro_rk + 0.20f * n_fine);
                q_r = lerpf_01_fb(q_r, lerpf_01_fb(196.0f, 232.0f, fr_t), rim_ice * 0.84f);
                q_g = lerpf_01_fb(q_g, lerpf_01_fb(182.0f, 222.0f, fr_t), rim_ice * 0.84f);
                q_b = lerpf_01_fb(q_b, lerpf_01_fb(170.0f, 212.0f, fr_t), rim_ice * 0.84f);

                const float base_w = clamp01f_01_fb(w_cthulhu + 0.15f);
                rgb[0] = lerpf_01_fb(rgb[0], q_r * cavity_ao + grain * 0.7f, base_w * 0.92f);
                rgb[1] = lerpf_01_fb(rgb[1], q_g * cavity_ao + grain * 0.7f, base_w * 0.92f);
                rgb[2] = lerpf_01_fb(rgb[2], q_b * cavity_ao + grain * 0.7f, base_w * 0.92f);
                rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(226.0f, 188.0f, rim_ice), base_w * 0.85f);
            }

            // -----------------------------------------------------------------
            // Phase A: 揮発性昇華陥没ピット原 [ID 38] - 地殻構造に沿う段階的ドリーネ盆地群
            // -----------------------------------------------------------------
            const float pit_strata = 0.5f + 0.5f * std::sin((elev_lin + 130.0f * n_med_x) * 0.032f);
            const float sub_ramp   = smoothstepf_01_fb(72.0f, 172.0f, sub_lin + 28.0f * (n_med_x + 0.5f * n_detail) - 18.0f * pit_strata);
            const float pit_cov    = clamp01f_01_fb(std::max(w_pit * 0.90f, sub_ramp * 0.68f))
                                   * (1.0f - w_blade) * (1.0f - w_sputnik);
            if (pit_cov > 0.02f) {
                const float pw_x = ix + 0.55f * n_macro_x + 0.22f * n_med_x;
                const float pw_y = iy + 0.55f * n_macro_y + 0.22f * n_med_y;
                const float d_maj = voronoi_pit_f1_2d_08_fb(pw_x * 0.92f, pw_y * 0.92f, seed_pit);
                const float d_min = voronoi_pit_f1_2d_08_fb(pw_x * 2.10f, pw_y * 2.10f, seed_pit ^ 0x5A19U);

                const float pit_floor = std::max(
                    1.0f - smoothstepf_01_fb(0.10f, 0.24f, d_maj),
                    (1.0f - smoothstepf_01_fb(0.09f, 0.22f, d_min)) * 0.78f
                );
                const float rim_d = (d_maj - 0.25f) / 0.085f;
                const float pit_rim = std::exp(-(rim_d * rim_d)) * (0.58f + 0.42f * n_grit);

                // 地殻と自然に繋がる赤褐〜黄土シナモン壁＋シャープな陥没穴底＋細霜リム
                const float dust_p = clamp01f_01_fb(0.36f + 0.34f * pit_strata + 0.30f * n_detail);
                float p_r = lerpf_01_fb(136.0f, 176.0f, dust_p);
                float p_g = lerpf_01_fb( 90.0f, 124.0f, dust_p);
                float p_b = lerpf_01_fb( 68.0f,  96.0f, dust_p);

                p_r = lerpf_01_fb(p_r, 198.0f, pit_rim * 0.62f);
                p_g = lerpf_01_fb(p_g, 174.0f, pit_rim * 0.62f);
                p_b = lerpf_01_fb(p_b, 152.0f, pit_rim * 0.62f);

                p_r = lerpf_01_fb(p_r, 68.0f,  pit_floor * 0.85f);
                p_g = lerpf_01_fb(p_g, 40.0f,  pit_floor * 0.85f);
                p_b = lerpf_01_fb(p_b, 30.0f,  pit_floor * 0.85f);

                rgb[0] = lerpf_01_fb(rgb[0], p_r * cavity_ao, pit_cov);
                rgb[1] = lerpf_01_fb(rgb[1], p_g * cavity_ao, pit_cov);
                rgb[2] = lerpf_01_fb(rgb[2], p_b * cavity_ao, pit_cov);
                rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(196.0f, 224.0f, pit_floor), pit_cov * 0.85f);
            }

            // -----------------------------------------------------------------
            // Phase B: タルタロス・ドルサ ペニテンテス尖塔 [ID 37] - 尾根連続変調
            // -----------------------------------------------------------------
            const float blade_cov = clamp01f_01_fb(w_blade * 0.94f + clamp01f_01_fb((sub_lin - 165.0f) / 65.0f) * 0.40f)
                                  * (1.0f - w_sputnik);
            if (blade_cov > 0.02f) {
                const float bx = ix * 0.96f + iy * 0.28f + n_macro_x * 0.55f + n_med_x * 0.24f;
                const float by = -ix * 0.28f + iy * 0.96f + n_macro_y * 0.45f;
                const float rdg_main = ridged_fbm2d_scalar_04_fb(bx * 3.1f, by * 1.15f, seed_rdg ^ 0x3711D08AU);
                const float rdg_sub  = ridged_fbm2d_scalar_04_fb(bx * 5.8f + 0.35f * n_detail, by * 2.0f, seed_rdg ^ 0x3792A4F3U);
                const float blade_h  = clamp01f_01_fb(0.66f * rdg_main + 0.34f * rdg_sub);
                const float crest    = smoothstepf_01_fb(0.46f, 0.84f, blade_h);
                const float gully    = 1.0f - smoothstepf_01_fb(0.18f, 0.46f, blade_h);

                float b_r = lerpf_01_fb(132.0f, 226.0f, crest);
                float b_g = lerpf_01_fb( 86.0f, 206.0f, crest);
                float b_b = lerpf_01_fb( 70.0f, 196.0f, crest);

                b_r = lerpf_01_fb(b_r, 82.0f,  gully * 0.82f);
                b_g = lerpf_01_fb(b_g, 40.0f,  gully * 0.82f);
                b_b = lerpf_01_fb(b_b, 30.0f,  gully * 0.82f);

                const float str_fade = blade_cov * smoothstepf_01_fb(0.12f, 0.72f, crest + 0.45f * gully);
                rgb[0] = lerpf_01_fb(rgb[0], b_r * cavity_ao, str_fade);
                rgb[1] = lerpf_01_fb(rgb[1], b_g * cavity_ao, str_fade);
                rgb[2] = lerpf_01_fb(rgb[2], b_b * cavity_ao, str_fade);
                rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(222.0f, 184.0f, crest), blade_cov * 0.85f);
            }

            // -----------------------------------------------------------------
            // Phase C: アル・イドリーシー漂流水氷山塊 [ID 36]
            //   回転ドメインワープで格子直交性を排除＋低標高帯はクトゥルフ麓土と自然融合
            // -----------------------------------------------------------------
            if (w_chaos > 0.02f) {
                const float ch_rx = ix * 0.80f - iy * 0.60f + 0.48f * n_macro_x + 0.18f * n_med_x;
                const float ch_ry = ix * 0.60f + iy * 0.80f + 0.48f * n_macro_y + 0.18f * n_med_y;
                const float rock_crag  = ridged_fbm2d_scalar_04_fb(ch_rx * 3.4f, ch_ry * 3.4f, seed_rdg ^ 0x3681B109U);
                const float rock_chip  = ridged_fbm2d_scalar_04_fb(ch_rx * 7.6f, ch_ry * 7.6f, seed_rdg ^ 0x36D7E213U);
                const float ridge_expo = smoothstepf_01_fb(320.0f, 1600.0f, elev_lin + rock_crag * 540.0f);
                const float ice_cap    = clamp01f_01_fb(ridge_expo * (0.42f + 0.58f * rock_crag) * smoothstepf_01_fb(24.0f, 175.0f, moist_lin));
                const float deep_scree = clamp01f_01_fb((1.0f - ice_cap) * (0.45f + 0.55f * (1.0f - rock_chip)));
                const float shore_wash = 1.0f - smoothstepf_01_fb(80.0f, 440.0f, elev_lin);

                float c_r = lerpf_01_fb(136.0f, 236.0f, ice_cap);
                float c_g = lerpf_01_fb(102.0f, 238.0f, ice_cap);
                float c_b = lerpf_01_fb( 88.0f, 244.0f, ice_cap);

                c_r = lerpf_01_fb(c_r, 98.0f, deep_scree * 0.54f * (1.0f - shore_wash * 0.72f));
                c_g = lerpf_01_fb(c_g, 62.0f, deep_scree * 0.54f * (1.0f - shore_wash * 0.72f));
                c_b = lerpf_01_fb(c_b, 50.0f, deep_scree * 0.54f * (1.0f - shore_wash * 0.72f));

                c_r = lerpf_01_fb(c_r, 198.0f, shore_wash * 0.58f);
                c_g = lerpf_01_fb(c_g, 184.0f, shore_wash * 0.58f);
                c_b = lerpf_01_fb(c_b, 170.0f, shore_wash * 0.58f);

                const float ch_mix = smoothstepf_01_fb(0.06f, 0.78f, w_chaos);
                rgb[0] = lerpf_01_fb(rgb[0], c_r * cavity_ao + grain * 0.6f, ch_mix);
                rgb[1] = lerpf_01_fb(rgb[1], c_g * cavity_ao + grain * 0.6f, ch_mix);
                rgb[2] = lerpf_01_fb(rgb[2], c_b * cavity_ao + grain * 0.6f, ch_mix);
                rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(220.0f, 176.0f, ice_cap), ch_mix * 0.85f);
            }

            // -----------------------------------------------------------------
            // Phase D: スプートニク固体窒素対流平原 [ID 35]
            //   均一暗色縁取り＆ノコギリ歯ゼロの連続氷河海岸線 ＋ アプリコット〜アイボリー対流セル
            // -----------------------------------------------------------------
            const float shore_elev_w = 1.0f - smoothstepf_01_fb(-55.0f, 145.0f, elev_lin - 115.0f * (0.62f * n_med_x + 0.38f * n_detail));
            const float sp_blend     = clamp01f_01_fb(std::max(smoothstepf_01_fb(0.08f, 0.88f, w_sputnik),
                                                               shore_elev_w * smoothstepf_01_fb(0.01f, 0.30f, w_sputnik)));
            if (sp_blend > 0.02f) {
                const float cell_v    = clamp01f_01_fb((moist_lin - 22.0f) / 224.0f);
                const float cell_tint = clamp01f_01_fb(rad_lin / 240.0f);
                const float trough    = 1.0f - smoothstepf_01_fb(0.12f, 0.38f, cell_v + 0.042f * n_detail);
                const float core_hi   = smoothstepf_01_fb(0.50f, 0.96f, cell_v);
                const float sp_rx     = ix * 0.866f - iy * 0.500f + n_macro_x * 0.5f;
                const float sp_ry     = ix * 0.500f + iy * 0.866f + n_macro_y * 0.5f;
                const float flow_str  = ridged_fbm2d_scalar_04_fb(sp_rx * 2.0f, sp_ry * 2.0f, seed_rdg ^ 0x3501A4F1U);
                const float sub_spot  = smoothstepf_01_fb(0.72f, 0.95f, trough * (0.65f + 0.35f * n_grit));

                const float c_apri_r = lerpf_01_fb(226.0f, 240.0f, core_hi);
                const float c_apri_g = lerpf_01_fb(202.0f, 224.0f, core_hi);
                const float c_apri_b = lerpf_01_fb(182.0f, 206.0f, core_hi);

                const float c_iv_r   = lerpf_01_fb(214.0f, 238.0f, core_hi);
                const float c_iv_g   = lerpf_01_fb(206.0f, 234.0f, core_hi);
                const float c_iv_b   = lerpf_01_fb(196.0f, 226.0f, core_hi);

                float s_r = lerpf_01_fb(c_apri_r, c_iv_r, cell_tint) + n_fine * 4.5f;
                float s_g = lerpf_01_fb(c_apri_g, c_iv_g, cell_tint) + n_fine * 4.5f;
                float s_b = lerpf_01_fb(c_apri_b, c_iv_b, cell_tint) + n_fine * 4.0f;

                const float margin_flow = smoothstepf_01_fb(-900.0f, -80.0f, elev_lin) * flow_str;
                s_r = lerpf_01_fb(s_r, 238.0f, margin_flow * 0.32f);
                s_g = lerpf_01_fb(s_g, 228.0f, margin_flow * 0.32f);
                s_b = lerpf_01_fb(s_b, 214.0f, margin_flow * 0.32f);

                // 岸辺の窒素霜・浅瀬遷移グラデーション (極端な暗赤茶リムを排除)
                const float shallow_margin = smoothstepf_01_fb(-160.0f, 40.0f, elev_lin);
                s_r = lerpf_01_fb(s_r, 178.0f, trough * 0.56f * (1.0f - shallow_margin * 0.65f));
                s_g = lerpf_01_fb(s_g, 158.0f, trough * 0.56f * (1.0f - shallow_margin * 0.65f));
                s_b = lerpf_01_fb(s_b, 142.0f, trough * 0.56f * (1.0f - shallow_margin * 0.65f));

                s_r = lerpf_01_fb(s_r, 108.0f, sub_spot * 0.48f * (1.0f - shallow_margin * 0.80f));
                s_g = lerpf_01_fb(s_g,  88.0f, sub_spot * 0.48f * (1.0f - shallow_margin * 0.80f));
                s_b = lerpf_01_fb(s_b,  76.0f, sub_spot * 0.48f * (1.0f - shallow_margin * 0.80f));

                rgb[0] = lerpf_01_fb(rgb[0], s_r, sp_blend);
                rgb[1] = lerpf_01_fb(rgb[1], s_g, sp_blend);
                rgb[2] = lerpf_01_fb(rgb[2], s_b, sp_blend);
                rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(132.0f, 162.0f, trough), sp_blend * 0.90f);
            }

            // -----------------------------------------------------------------
            // Phase E: 巨大クライオ氷火山ドーム [ID 40] (Wright / Piccard Mons)
            //   非対称塊状ハモック溶岩＋地殻調和トーン (丸シール灰色排除)
            // -----------------------------------------------------------------
            if (w_dome > 0.02f || volc_lin > 22.0f) {
                const float hummock_a = ridged_fbm2d_scalar_04_fb(ix * 4.4f + n_macro_x * 0.3f, iy * 4.4f + n_macro_y * 0.3f, seed_rdg ^ 0x4012B7E1U);
                const float hummock_b = fbm2d_01_fb(ix * 8.2f, iy * 8.2f, seed_m1 ^ 0x4088F291U, 3);
                const float bumpy_t   = clamp01f_01_fb(0.55f * hummock_a + 0.25f * (0.5f + 0.5f * hummock_b) + 0.20f * n_fine);
                const float throat_w  = smoothstepf_01_fb(208.0f, 246.0f, volc_lin);
                const float rim_band  = smoothstepf_01_fb(172.0f, 210.0f, volc_lin) * (1.0f - throat_w);
                const float lobe_str  = clamp01f_01_fb((volc_lin - 22.0f) / 118.0f) * smoothstepf_01_fb(0.18f, 0.85f, hummock_a + 0.22f);

                float v_r = lerpf_01_fb(102.0f, 198.0f, bumpy_t);
                float v_g = lerpf_01_fb( 66.0f, 178.0f, bumpy_t);
                float v_b = lerpf_01_fb( 58.0f, 170.0f, bumpy_t);

                v_r = lerpf_01_fb(v_r, 224.0f, rim_band * 0.58f);
                v_g = lerpf_01_fb(v_g, 206.0f, rim_band * 0.58f);
                v_b = lerpf_01_fb(v_b, 198.0f, rim_band * 0.58f);

                v_r = lerpf_01_fb(v_r, 52.0f, throat_w * 0.86f);
                v_g = lerpf_01_fb(v_g, 32.0f, throat_w * 0.86f);
                v_b = lerpf_01_fb(v_b, 32.0f, throat_w * 0.86f);

                const float d_mix = std::max(w_dome * 0.90f, lobe_str * 0.65f);
                rgb[0] = lerpf_01_fb(rgb[0], v_r * cavity_ao, d_mix);
                rgb[1] = lerpf_01_fb(rgb[1], v_g * cavity_ao, d_mix);
                rgb[2] = lerpf_01_fb(rgb[2], v_b * cavity_ao, d_mix);
                rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(214.0f, 178.0f, rim_band), d_mix * 0.85f);
            }

            // -----------------------------------------------------------------
            // Phase F: ロウェル地域 極域積層メタン雪冠 [ID 41] (有機的雪線連続フェード)
            // -----------------------------------------------------------------
            const float snow_feather = clamp01f_01_fb((44.0f - temp_lin + 4.5f * n_detail) / 18.0f);
            const float polar_mix    = std::max(w_polar * 0.94f, snow_feather * (1.0f - w_sputnik) * (1.0f - w_dome * 0.5f));
            if (polar_mix > 0.02f) {
                const float strata   = 0.5f + 0.5f * std::sin((elev_lin + 90.0f * n_med_x) * 0.048f);
                const float sastrugi = fbm2d_01_fb(ix * 2.2f + n_macro_x * 0.3f, iy * 5.2f, seed_m1 ^ 0x4129A0B3U, 2);
                const float snow_t   = clamp01f_01_fb(0.42f + 0.32f * strata + 0.16f * sastrugi + 0.10f * n_fine);
                const float l_r = lerpf_01_fb(204.0f, 245.0f, snow_t);
                const float l_g = lerpf_01_fb(192.0f, 240.0f, snow_t);
                const float l_b = lerpf_01_fb(178.0f, 234.0f, snow_t);

                rgb[0] = lerpf_01_fb(rgb[0], l_r, polar_mix);
                rgb[1] = lerpf_01_fb(rgb[1], l_g, polar_mix);
                rgb[2] = lerpf_01_fb(rgb[2], l_b, polar_mix);
                rough_val = lerpf_01_fb(rough_val, lerpf_01_fb(182.0f, 148.0f, snow_t), polar_mix * 0.88f);
            }

            // -----------------------------------------------------------------
            // Phase G: Bit 7 パルサー異常放射線オーバーレイ
            // -----------------------------------------------------------------
            float flare_w = 0.0f;
            for (int k = 0; k < 3; ++k) {
                if ((biome_id_array[tri_bio.idx[k]] & BIOME_FLARE_RADIATION_MASK) != 0U) {
                    flare_w += clamp01f_01_fb(tri_bio.w[k]);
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
// 4. エントリーポイント: execute_pluto_albedo_compositor_oddq_08_fb
// ----------------------------------------------------------------------------

inline CelTexDiagCode execute_pluto_albedo_compositor_oddq_08_fb(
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
        field.slope_permille == nullptr || field.radiation_u8 == nullptr ||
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

    run_pluto_subpixel_composite_core_08_fb(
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

#endif // B_SYSTEM_FB_08_FB_PLUTO_ALBEDO_COMPOSITOR_HPP
