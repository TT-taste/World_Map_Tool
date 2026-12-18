// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef B_SYSTEM_FB_19_FB_CHTHONIAN_ALBEDO_COMPOSITOR_HPP
#define B_SYSTEM_FB_19_FB_CHTHONIAN_ALBEDO_COMPOSITOR_HPP

// ============================================================================
// B_system 天体16 (蒸発コア惑星・クトニア型 / Chthonian) 4K 純粋 Albedo 合成 FB:
//   19_FB_chthonian_albedo_compositor
// 責務:
//   - 単一 WebP 完結 (RGB = 純粋 Albedo + 無方向渦谷 AO <= 16%, Alpha = Roughness)
//   - [ID 118] 超臨界流体剥き出し界面, [ID 119] バウショック露出金属岩石核,
//     [ID 120] 超高圧熱氷巨晶尾根, [ID 121] コリオリ湾曲プラズマ流出回廊,
//     [ID 122] 減圧沸騰マグマ海, [ID 123] 原子スパッタリング鏡面研磨平野,
//     [ID 124] 反恒星側超臨界噴出ノズル, [ID 125] 夜側重金属凝結クラスト
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "01_FB_celestial_texture_compositor.hpp"
#include "04_FB_terran_albedo_compositor.hpp"

inline CelTexBiomePaletteST make_chthonian_albedo_palette_19_fb() noexcept {
    CelTexBiomePaletteST pal = make_default_celestial_texture_palette_01_fb();

    assign_palette_slot_01_fb(pal, 118,   54,  76, 102,   74, 100, 128,  108, 138, 168,  176, 140); // Supercritical Interface
    assign_palette_slot_01_fb(pal, 119,  104,  68,  46,  172, 124,  78,  238, 208, 162,  148,  72); // Bow Shock Exposed Core (High Contrast Metallic)
    assign_palette_slot_01_fb(pal, 120,  112, 182, 212,  154, 216, 236,  214, 242, 252,  144, 102); // Hot Ice Ridge Complex
    assign_palette_slot_01_fb(pal, 121,   28,  38,  72,   44,  58, 100,   72,  94, 148,  166, 128); // Hydrodynamic Escape Corridor
    assign_palette_slot_01_fb(pal, 122,   38,  24,  28,  128,  42,  24,  214,  96,  34,  166, 124); // Decompression Magma Sea
    assign_palette_slot_01_fb(pal, 123,   44,  48,  58,   62,  68,  80,   92, 102, 118,  102,  68); // Sputtered Amorphous Plains
    assign_palette_slot_01_fb(pal, 124,  162, 224, 248,  214, 244, 255,  246, 252, 255,  122,  88); // Antistellar Escape Nozzle
    assign_palette_slot_01_fb(pal, 125,   74,  62,  52,  100,  84,  72,  136, 116,  98,  188, 150); // Nightside Refractory Crust
    return pal;
}

inline void run_chthonian_subpixel_composite_core_19_fb(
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
            float slope_geo = 0.0f;
            float fissure_geo = 0.0f;
            float luster_geo = 0.5f;
            for (int k = 0; k < 3; ++k) {
                const size_t vi = tri_geo.idx[k];
                const float  wk = tri_geo.w[k];
                elev_geo    += wk * static_cast<float>(elevation_m[vi]);
                lap_geo     += wk * cache[vi].lap;
                slope_geo   += wk * (static_cast<float>(field.slope_permille[vi]) * 0.0004f);
                fissure_geo += wk * (static_cast<float>(field.volcanic_u8[vi]) / 255.0f);
                luster_geo  += wk * (static_cast<float>(field.moisture_u8[vi]) / 255.0f - 0.5f);
            }
            luster_geo = clamp01f_01_fb(luster_geo);

            const float ix = x_step * layout.noise_x_scale;
            const float iy = y_step * layout.noise_y_scale;

            const float n_macro_x = fbm2d_01_fb(ix * 0.24f, iy * 0.48f, seed_mx, 2);
            const float n_macro_y = fbm2d_01_fb(ix * 0.24f, iy * 0.48f, seed_my, 2);
            const float n_med_x   = fbm2d_01_fb(ix * 0.55f, iy * 0.95f, seed_wx, 2);
            const float n_med_y   = fbm2d_01_fb(ix * 0.55f, iy * 0.95f, seed_wy, 2);

            float dummy_dx = 0.0f, dummy_dy = 0.0f;
            const float n_detail = val_noise2d_grad_01_fb(ix * 0.85f, iy * 1.25f, seed_m1, dummy_dx, dummy_dy);
            const float n_grit   = val_noise2d_grad_01_fb(ix * 1.45f, iy * 2.15f, seed_m2 ^ 0x517CC1B7U, dummy_dx, dummy_dy);

            const float rot_x = ix * 0.36f + 0.52f * n_macro_x + 0.16f * n_med_x;
            const float rot_y = iy * 0.78f + 0.44f * n_macro_y + 0.15f * n_med_y;

            const float warp_eff = std::max(0.50f, warp_amp * 2.2f);
            const float x_warp   = x_step + warp_eff * step_warp_x * (0.65f * n_macro_x + 0.35f * n_med_x);
            const float y_warp   = y_step + warp_eff * step_warp_y * (0.65f * n_macro_y + 0.35f * n_med_y);
            const HexTriSample01Fb tri_bio = layout.is_oddr
                                                 ? sample_hex_triangle_oddr_04_fb(x_warp, y_warp, width, height)
                                                 : sample_hex_triangle_01_fb(x_warp, y_warp, width, height);

            float w_iface = 0.0f, w_core = 0.0f, w_ice = 0.0f, w_corr = 0.0f;
            float w_magma = 0.0f, w_plain = 0.0f, w_nozzle = 0.0f, w_crust = 0.0f;

            for (int k = 0; k < 3; ++k) {
                const size_t  vi  = tri_bio.idx[k];
                const float   wl  = clamp01f_01_fb(tri_bio.w[k]);
                const uint8_t bid = static_cast<uint8_t>(biome_id_array[vi] & CEL_TEX_BIOME_MASK_7BIT);

                if (bid == 118U) w_iface += wl;
                else if (bid == 119U) w_core += wl;
                else if (bid == 120U) w_ice += wl;
                else if (bid == 121U) w_corr += wl;
                else if (bid == 122U) w_magma += wl;
                else if (bid == 123U) w_plain += wl;
                else if (bid == 124U) w_nozzle += wl;
                else if (bid == 125U) w_crust += wl;
            }

            const float elev_n = clamp01f_01_fb((elev_geo + 2400.0f) / 6800.0f);
            float base_rgb[3]{0.0f, 0.0f, 0.0f};
            float rough_val = 160.0f;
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

            const float cav_neg   = clamp01f_01_fb(-std::tanh(lap_geo * 1.25f));
            const float cavity_ao = 1.0f - cav_neg * std::min(0.16f, 0.09f + 0.07f * micro_str);
            const float grain     = (0.60f * n_detail + 0.40f * n_grit) * grain_amp * 0.045f;

            // サブナイキスト地殻亀裂・滑らかなマグマ流動紋様・イオン研磨フィラメント (砂嵐ノイズ抑制)
            const float boil_f     = 0.5f + 0.5f * fbm2d_01_fb(rot_x * 0.62f, rot_y * 0.58f, seed_m1 ^ 0xE101U, 3);
            const float smooth_swl = 0.5f + 0.5f * fbm2d_01_fb(rot_x * 0.34f, rot_y * 0.34f, seed_m2 ^ 0xE109U, 2);
            const float crack_r    = ridged_fbm2d_scalar_04_fb(rot_x * 0.62f, rot_y * 0.62f, seed_rdg ^ 0xE102U);
            const float stream_r   = ridged_fbm2d_scalar_04_fb(rot_x * 0.95f, rot_y * 0.42f, seed_rdg ^ 0xE201U);

            // 1. 基底 [ID 118] 超臨界流体剥き出し界面 (青白く沸騰する超臨界スレート面)
            const float if_t = clamp01f_01_fb(0.58f * boil_f + 0.42f * crack_r);
            float l_r = lerpf_01_fb( 54.0f, 110.0f, if_t);
            float l_g = lerpf_01_fb( 78.0f, 140.0f, if_t);
            float l_b = lerpf_01_fb(104.0f, 172.0f, if_t);
            float surf_rough = lerpf_01_fb(176.0f, 140.0f, if_t);
            (void)w_iface;

            // 2. [ID 122] 減圧沸騰マグマ海・スラグ低地 (ピクセル砂嵐を排した滑らかなスラグ鉱床・熱対流脈)
            if (w_magma > 0.02f) {
                const float magma_flow = clamp01f_01_fb(0.58f * smooth_swl + 0.42f * boil_f);
                const float melt_pool  = smoothstepf_01_fb(0.54f, 0.86f, 0.55f * crack_r + 0.45f * smooth_swl);
                const float crust_t    = clamp01f_01_fb(magma_flow * 0.85f);
                // 滑らかな暗赤褐スラグ鉱床 (32,18,22)..(82,28,24) + 滑らかな溶融対流脈 (168,52,20)..(232,114,34)
                float m_r = lerpf_01_fb( 32.0f,  90.0f, crust_t);
                float m_g = lerpf_01_fb( 18.0f,  30.0f, crust_t);
                float m_b = lerpf_01_fb( 22.0f,  26.0f, crust_t);
                m_r = lerpf_01_fb(m_r, lerpf_01_fb(148.0f, 232.0f, melt_pool), melt_pool * 0.82f);
                m_g = lerpf_01_fb(m_g, lerpf_01_fb( 40.0f, 118.0f, melt_pool), melt_pool * 0.82f);
                m_b = lerpf_01_fb(m_b, lerpf_01_fb( 20.0f,  36.0f, melt_pool), melt_pool * 0.82f);

                const float mix_m = smoothstepf_01_fb(0.0f, 1.0f, w_magma) * 0.96f;
                l_r = lerpf_01_fb(l_r, m_r, mix_m);
                l_g = lerpf_01_fb(l_g, m_g, mix_m);
                l_b = lerpf_01_fb(l_b, m_b, mix_m);
                surf_rough = lerpf_01_fb(surf_rough, lerpf_01_fb(170.0f, 120.0f, melt_pool), w_magma * 0.90f);
            }

            // 3. [ID 123] 恒星プラズマ原子スパッタリング研磨平野 (鏡面ガンメタル黒曜石)
            if (w_plain > 0.02f) {
                const float sp_t = clamp01f_01_fb(0.55f * boil_f + 0.45f * elev_n);
                const float p_r = lerpf_01_fb(42.0f,  90.0f, sp_t);
                const float p_g = lerpf_01_fb(46.0f,  98.0f, sp_t);
                const float p_b = lerpf_01_fb(56.0f, 112.0f, sp_t);
                l_r = lerpf_01_fb(l_r, p_r, w_plain * 0.96f);
                l_g = lerpf_01_fb(l_g, p_g, w_plain * 0.96f);
                l_b = lerpf_01_fb(l_b, p_b, w_plain * 0.96f);
                surf_rough = lerpf_01_fb(surf_rough, lerpf_01_fb(106.0f, 74.0f, sp_t), w_plain * 0.92f);
            }

            // 4. [ID 125] 夜側シャドウ凝結・高融点重金属クラスト (重厚なタングステン・ブロンズ装甲地殻)
            if (w_crust > 0.02f) {
                const float cr_t = clamp01f_01_fb(0.45f * crack_r + 0.55f * boil_f);
                const float c_r = lerpf_01_fb( 72.0f, 138.0f, cr_t);
                const float c_g = lerpf_01_fb( 60.0f, 118.0f, cr_t);
                const float c_b = lerpf_01_fb( 50.0f, 100.0f, cr_t);
                l_r = lerpf_01_fb(l_r, c_r, w_crust * 0.96f);
                l_g = lerpf_01_fb(l_g, c_g, w_crust * 0.96f);
                l_b = lerpf_01_fb(l_b, c_b, w_crust * 0.96f);
                surf_rough = lerpf_01_fb(surf_rough, lerpf_01_fb(188.0f, 150.0f, cr_t), w_crust * 0.90f);
            }

            // 5. [ID 121] 流体力学的散逸・彗星状プラズマ流出回廊 (深く抉られた群青プラズマ流路)
            if (w_corr > 0.02f) {
                const float co_t = clamp01f_01_fb(0.45f * boil_f + 0.55f * stream_r);
                const float e_r = lerpf_01_fb( 26.0f,  74.0f, co_t);
                const float e_g = lerpf_01_fb( 36.0f,  96.0f, co_t);
                const float e_b = lerpf_01_fb( 70.0f, 152.0f, co_t);
                l_r = lerpf_01_fb(l_r, e_r, w_corr * 0.96f);
                l_g = lerpf_01_fb(l_g, e_g, w_corr * 0.96f);
                l_b = lerpf_01_fb(l_b, e_b, w_corr * 0.96f);
                surf_rough = lerpf_01_fb(surf_rough, lerpf_01_fb(166.0f, 128.0f, co_t), w_corr * 0.90f);
            }

            // 6. [ID 120] 減圧相転移・超高圧熱氷巨晶尾根 (Ice VII/X の鋭利な銀シアン結晶ファセット)
            if (w_ice > 0.02f) {
                const float ic_t = clamp01f_01_fb(0.55f * crack_r + 0.45f * elev_n);
                const float i_r = lerpf_01_fb(110.0f, 218.0f, ic_t);
                const float i_g = lerpf_01_fb(180.0f, 244.0f, ic_t);
                const float i_b = lerpf_01_fb(210.0f, 254.0f, ic_t);
                l_r = lerpf_01_fb(l_r, i_r, w_ice * 0.97f);
                l_g = lerpf_01_fb(l_g, i_g, w_ice * 0.97f);
                l_b = lerpf_01_fb(l_b, i_b, w_ice * 0.97f);
                surf_rough = lerpf_01_fb(surf_rough, lerpf_01_fb(144.0f, 102.0f, ic_t), w_ice * 0.92f);
            }

            // 7. [ID 119] 恒星風バウショック直撃・露出金属岩石核
            //    冷却地殻亀裂・高熱脈・金属光沢の明暗起伏・衝突痕による圧倒的立体情報量
            if (w_core > 0.02f) {
                const float core_elev_n = clamp01f_01_fb((elev_geo - 900.0f) / 2700.0f);
                const float core_plate  = 0.5f + 0.5f * fbm2d_01_fb(rot_x * 0.48f, rot_y * 0.48f, seed_m1 ^ 0xF301U, 3);
                const float core_ridge  = ridged_fbm2d_scalar_04_fb(rot_x * 0.72f, rot_y * 0.72f, seed_rdg ^ 0xF302U);
                const float sub_cracks  = ridged_fbm2d_scalar_04_fb(rot_x * 1.45f, rot_y * 1.45f, seed_rdg ^ 0xF309U);
                const float crater_mic  = clamp01f_01_fb(0.5f + 0.5f * std::sin(core_elev_n * 18.0f + core_plate * 3.0f));

                // (A) 冷却・酸化焼結した Fe-Ni 地殻プレート (黒鉄影 ~ 磨かれた赤銅・黄銅金属光沢)
                const float plate_t = clamp01f_01_fb(0.44f * core_elev_n + 0.36f * core_plate + 0.20f * crater_mic);
                float k_r = lerpf_01_fb( 84.0f, 196.0f, plate_t);
                float k_g = lerpf_01_fb( 54.0f, 138.0f, plate_t);
                float k_b = lerpf_01_fb( 40.0f,  86.0f, plate_t);
                float k_rough = lerpf_01_fb(176.0f, 108.0f, plate_t);

                // (B) 衝突クレーターリム・露頭金属尾根 (高輝度・低粗さのチタン/シャンパンブロンズ光沢)
                const float rim_mask = smoothstepf_01_fb(0.46f, 0.82f, 0.45f * luster_geo + 0.30f * core_elev_n + 0.25f * clamp01f_01_fb(slope_geo * 1.3f));
                k_r = lerpf_01_fb(k_r, 246.0f, rim_mask * 0.90f);
                k_g = lerpf_01_fb(k_g, 218.0f, rim_mask * 0.90f);
                k_b = lerpf_01_fb(k_b, 170.0f, rim_mask * 0.90f);
                k_rough = lerpf_01_fb(k_rough, 62.0f, rim_mask * 0.90f);

                // (C) クレーター底・段丘影の暗化コントラスト
                const float pit_shadow = smoothstepf_01_fb(0.44f, 0.14f, luster_geo) * (1.0f - rim_mask);
                k_r = lerpf_01_fb(k_r,  58.0f, pit_shadow * 0.62f);
                k_g = lerpf_01_fb(k_g,  40.0f, pit_shadow * 0.62f);
                k_b = lerpf_01_fb(k_b,  32.0f, pit_shadow * 0.62f);

                // (D) 冷却地殻亀裂の焦げ縁 & 高熱マグマ脈 (3Dリフト谷 + 4K細脈の重ね合わせ)
                const float crack_field = clamp01f_01_fb(0.62f * fissure_geo + 0.30f * smoothstepf_01_fb(0.62f, 0.90f, core_ridge) + 0.18f * smoothstepf_01_fb(0.72f, 0.94f, sub_cracks));
                const float scorch_rim  = smoothstepf_01_fb(0.14f, 0.40f, crack_field) * (1.0f - smoothstepf_01_fb(0.36f, 0.64f, crack_field));
                const float glow_core   = smoothstepf_01_fb(0.36f, 0.78f, crack_field);

                k_r = lerpf_01_fb(k_r, 34.0f, scorch_rim * 0.80f);
                k_g = lerpf_01_fb(k_g, 22.0f, scorch_rim * 0.80f);
                k_b = lerpf_01_fb(k_b, 20.0f, scorch_rim * 0.80f);
                k_rough = lerpf_01_fb(k_rough, 196.0f, scorch_rim * 0.75f);

                k_r = lerpf_01_fb(k_r, 255.0f, glow_core * 0.97f);
                k_g = lerpf_01_fb(k_g, lerpf_01_fb(136.0f, 232.0f, glow_core), glow_core * 0.97f);
                k_b = lerpf_01_fb(k_b, lerpf_01_fb( 34.0f, 146.0f, glow_core), glow_core * 0.97f);
                k_rough = lerpf_01_fb(k_rough, 102.0f, glow_core * 0.85f);

                const float mix_c = smoothstepf_01_fb(0.0f, 1.0f, w_core) * 0.98f;
                l_r = lerpf_01_fb(l_r, k_r, mix_c);
                l_g = lerpf_01_fb(l_g, k_g, mix_c);
                l_b = lerpf_01_fb(l_b, k_b, mix_c);
                surf_rough = lerpf_01_fb(surf_rough, k_rough, w_core * 0.94f);
            }

            // 8. [ID 124] 反恒星側 L2 超臨界噴出ノズル (電離シアンホワイトの高速放出プルーム)
            if (w_nozzle > 0.02f) {
                const float nz_t = clamp01f_01_fb(0.50f * stream_r + 0.50f * elev_n);
                const float n_r = lerpf_01_fb(160.0f, 248.0f, nz_t);
                const float n_g = lerpf_01_fb(222.0f, 254.0f, nz_t);
                const float n_b = lerpf_01_fb(248.0f, 255.0f, nz_t);
                l_r = lerpf_01_fb(l_r, n_r, w_nozzle * 0.97f);
                l_g = lerpf_01_fb(l_g, n_g, w_nozzle * 0.97f);
                l_b = lerpf_01_fb(l_b, n_b, w_nozzle * 0.97f);
                surf_rough = lerpf_01_fb(surf_rough, lerpf_01_fb(122.0f, 88.0f, nz_t), w_nozzle * 0.92f);
            }

            float rgb[3]{
                lerpf_01_fb(base_rgb[0], l_r, 0.92f) * cavity_ao + grain * 0.28f,
                lerpf_01_fb(base_rgb[1], l_g, 0.92f) * cavity_ao + grain * 0.28f,
                lerpf_01_fb(base_rgb[2], l_b, 0.92f) * cavity_ao + grain * 0.28f
            };
            rough_val = lerpf_01_fb(rough_val, surf_rough, 0.92f);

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

inline CelTexDiagCode execute_chthonian_albedo_compositor_oddq_19_fb(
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

    run_chthonian_subpixel_composite_core_19_fb(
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

#endif // B_SYSTEM_FB_19_FB_CHTHONIAN_ALBEDO_COMPOSITOR_HPP
