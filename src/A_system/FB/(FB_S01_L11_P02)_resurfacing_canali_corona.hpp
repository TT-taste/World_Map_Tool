// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L11_P02_RESURFACING_CANALI_CORONA_HPP
#define FB_S01_L11_P02_RESURFACING_CANALI_CORONA_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L11_P01)_polyphase_tessera_craton.hpp"

// =============================================================================
// 天体クラス 11 (超高圧温室・酸性惑星・金星型): 第2幕 [L11-P02]
//   コロナ環状陥没構造 [ID 79]・パンケーキ溶岩ドーム群 [ID 81]・
//   放射状ノバ断裂網 [ID 82] および 溶岩カナリ蛇行溝 (hydrology_flow_threshold)
// =============================================================================

inline void execute_venusian_resurfacing_canali_corona_s01_l11_p02_fb(
    const VenusianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0xB0B02020ULL);
    const size_t total = ws.total_cells;

    // 10個の大小非均質な歪みコロナ環状構造 (Artemis / Heng-O 型, 中緯度一列並置を廃止)
    constexpr int32_t kCoronaCnt = 10;
    float cx[kCoronaCnt], cy[kCoronaCnt], cz[kCoronaCnt], cr[kCoronaCnt], c_phase[kCoronaCnt], c_ellip[kCoronaCnt];
    for (int32_t c = 0; c < kCoronaCnt; ++c) {
        const uint32_t hk = static_cast<uint32_t>(c * 53 + 17);
        const float u = hash_signed_float_l00_fb(hk, seed32) * 0.85f;
        const float lon = hash_signed_float_l00_fb(hk + 11U, seed32 ^ 0x2468U) * 3.14159265f;
        const float r_xy = std::sqrt(std::max(0.0f, 1.0f - u * u));
        cx[c] = r_xy * std::cos(lon);
        cy[c] = u;
        cz[c] = r_xy * std::sin(lon);
        const float sz_u = 0.5f + 0.5f * hash_signed_float_l00_fb(hk + 23U, seed32);
        if (c < 2) {
            cr[c] = 0.25f + 0.07f * sz_u;        // 巨大ベイスン型
        } else if (c < 6) {
            cr[c] = 0.155f + 0.060f * sz_u;      // 中規模コロナ
        } else {
            cr[c] = 0.085f + 0.050f * sz_u;      // 小規模陥没
        }
        c_phase[c] = hash_signed_float_l00_fb(hk + 31U, seed32) * 3.14159265f;
        c_ellip[c] = 0.14f + 0.16f * (0.5f + 0.5f * hash_signed_float_l00_fb(hk + 41U, seed32));
    }

    // 8個の不規則分布ノバ放射断裂中心 (異なる腕数・規模差)
    constexpr int32_t kNovaCnt = 8;
    float nx_p[kNovaCnt], ny_p[kNovaCnt], nz_p[kNovaCnt], nr_p[kNovaCnt], n_arms[kNovaCnt];
    for (int32_t n = 0; n < kNovaCnt; ++n) {
        const uint32_t hk = static_cast<uint32_t>(n * 67 + 29);
        const float u = hash_signed_float_l00_fb(hk, seed32 ^ 0x5511U) * 0.84f;
        const float lon = hash_signed_float_l00_fb(hk + 13U, seed32 ^ 0x3377U) * 3.14159265f;
        const float r_xy = std::sqrt(std::max(0.0f, 1.0f - u * u));
        nx_p[n] = r_xy * std::cos(lon);
        ny_p[n] = u;
        nz_p[n] = r_xy * std::sin(lon);
        nr_p[n] = 0.12f + 0.12f * (0.5f + 0.5f * hash_signed_float_l00_fb(hk + 29U, seed32));
        n_arms[n] = 4.0f + std::floor(4.0f * (0.5f + 0.5f * hash_signed_float_l00_fb(hk + 37U, seed32)));
    }

    // 7個の実在 Farra 型クラスター群 × 各4個 = 28個 (大きさ分散+有機的クラスター密集)
    constexpr int32_t kClusterCnt = 7;
    constexpr int32_t kPerCluster = 4;
    constexpr int32_t kDomeCnt = kClusterCnt * kPerCluster;
    float dx_p[kDomeCnt], dy_p[kDomeCnt], dz_p[kDomeCnt], dr_p[kDomeCnt];
    for (int32_t cl = 0; cl < kClusterCnt; ++cl) {
        const uint32_t hcl = static_cast<uint32_t>(cl * 79 + 19);
        const float cu = hash_signed_float_l00_fb(hcl, seed32 ^ 0x9922U) * 0.82f;
        const float clon = hash_signed_float_l00_fb(hcl + 7U, seed32 ^ 0x4488U) * 3.14159265f;
        for (int32_t m = 0; m < kPerCluster; ++m) {
            const int32_t d = cl * kPerCluster + m;
            const uint32_t hd = static_cast<uint32_t>(d * 97 + 13);
            const float du = std::clamp(cu + hash_signed_float_l00_fb(hd, seed32) * 0.14f, -0.90f, 0.90f);
            const float dlon = clon + hash_signed_float_l00_fb(hd + 19U, seed32) * 0.22f;
            const float r_xy = std::sqrt(std::max(0.0f, 1.0f - du * du));
            dx_p[d] = r_xy * std::cos(dlon);
            dy_p[d] = du;
            dz_p[d] = r_xy * std::sin(dlon);
            dr_p[d] = 0.044f + 0.046f * (0.5f + 0.5f * hash_signed_float_l00_fb(hd + 31U, seed32));
        }
    }

    float*   corona_score = ws.scratch_f32_0;
    float*   dome_score   = ws.scratch_f32_1;
    float*   nova_score   = ws.scratch_f32_2;
    uint8_t* corona_elig  = ws.scratch_u8_0;
    uint8_t* dome_elig    = ws.scratch_u8_1;
    uint8_t* nova_elig    = ws.scratch_u8_2;

    for (size_t i = 0; i < total; ++i) {
        const float sx = ws.nx[i];
        const float sy = ws.ny[i];
        const float sz = ws.nz[i];
        corona_elig[i] = 0U;
        dome_elig[i]   = 0U;
        nova_elig[i]   = 0U;

        const float w0 = fbm_noise_3d_l00_fb(sx, sy, sz, 4.0f, 3, seed32 + 101U);
        const float w1 = fbm_noise_3d_l00_fb(sy, sz, sx, 4.0f, 3, seed32 + 193U);

        // コロナ環状スコア: 異方楕円＋破断環＋溶岩原への漸移 (オレンジ楕円スタンプを完全廃止)
        float best_cor = 0.0f;
        for (int32_t k = 0; k < kCoronaCnt; ++k) {
            const float dx = sx - cx[k];
            const float dy = sy - cy[k];
            const float dz = sz - cz[k];
            const float d0 = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (d0 < cr[k] * 1.9f) {
                const float az = std::atan2(dz, dx) + 0.45f * w0;
                const float aniso = 1.0f + c_ellip[k] * std::cos(2.0f * (az - c_phase[k])) + 0.24f * w0 + 0.14f * w1;
                const float nr = d0 / std::max(0.02f, cr[k] * aniso);
                const float ring_break = 0.72f + 0.28f * std::sin(az * 3.0f + c_phase[k] + 1.5f * w1);
                const float ring_band = std::exp(-std::pow((nr - 0.80f) / 0.28f, 2.0f)) * ring_break;
                const float inner_rift = std::exp(-std::pow(nr / 0.42f, 2.0f)) * (0.34f + 0.24f * w0);
                const float val = ring_band + inner_rift;
                if (val > best_cor) best_cor = val;
            }
        }
        corona_score[i] = std::clamp(best_cor, 0.0f, 1.4f);
        if (corona_score[i] > 0.02f) corona_elig[i] = 1U;

        // パンケーキドームスコア (歪んだ溶岩葉縁)
        float best_dome = 0.0f;
        for (int32_t k = 0; k < kDomeCnt; ++k) {
            const float dx = sx - dx_p[k];
            const float dy = sy - dy_p[k];
            const float dz = sz - dz_p[k];
            const float d  = std::sqrt(dx * dx + dy * dy + dz * dz) + 0.019f * w0 + 0.011f * w1;
            const float nr = d / dr_p[k];
            if (nr < 1.35f) {
                const float val = std::max(0.0f, 1.18f - nr * nr);
                if (val > best_dome) best_dome = val;
            }
        }
        dome_score[i] = best_dome;
        if (dome_score[i] > 0.02f) dome_elig[i] = 1U;

        // ノバ放射状断裂スコア
        float best_nova = 0.0f;
        for (int32_t k = 0; k < kNovaCnt; ++k) {
            const float dx = sx - nx_p[k];
            const float dy = sy - ny_p[k];
            const float dz = sz - nz_p[k];
            const float d  = std::sqrt(dx * dx + dy * dy + dz * dz) + 0.025f * w0;
            if (d < nr_p[k] * 2.1f) {
                const float ang = std::atan2(dz + 0.05f * w0, dx + 0.05f * w1) + 0.85f * w0;
                const float spokes = std::pow(std::abs(std::cos(ang * n_arms[k] + k * 0.7f)), 2.2f);
                const float falloff = std::exp(-std::pow(d / nr_p[k], 2.0f));
                const float val = falloff * (0.40f + 0.72f * spokes);
                if (val > best_nova) best_nova = val;
            }
        }
        nova_score[i] = std::clamp(best_nova, 0.0f, 1.4f);
        if (nova_score[i] > 0.09f) nova_elig[i] = 1U;
    }

    auto sparse_quantile = [&](const float* sc, const uint8_t* el, float fmax, float target_global, float min_floor) -> float {
        uint32_t ecnt = 0U;
        for (size_t i = 0; i < total; ++i) ecnt += el[i];
        if (ecnt == 0U) return fmax + 1.0f;
        const float target_cells = target_global * static_cast<float>(total);
        const float frac = std::clamp(target_cells / static_cast<float>(ecnt), 0.04f, 0.99f);
        return std::max(min_floor, l11_venus_detail::quantile_threshold_256(sc, el, total, 0.0f, fmax, frac));
    };

    // 目標比率: Corona (79) ~10.0% (5-15%), Pancake Domes (81) ~3.5% (1.5-6%), Nova (82) ~5.0% (2-8%)
    const float th_cor  = sparse_quantile(corona_score, corona_elig, 1.4f, 0.105f, 0.035f);
    const float th_dome = sparse_quantile(dome_score,   dome_elig,   1.2f, 0.036f, 0.035f);
    const float th_nova = sparse_quantile(nova_score,   nova_elig,   1.4f, 0.052f, 0.10f);

    for (size_t i = 0; i < total; ++i) {
        int32_t e = static_cast<int32_t>(ws.elevation_m[i]);

        if (corona_elig[i] && corona_score[i] >= th_cor * 0.72f) {
            const float rim = std::min(1.0f, (corona_score[i] - th_cor * 0.72f) / std::max(0.05f, 1.05f - th_cor * 0.72f));
            e += static_cast<int32_t>(std::round(rim * 1150.0f - 320.0f));
        }
        if (corona_elig[i] && corona_score[i] > th_cor) {
            ws.biome_id[i]    = sheet.id_corona_dynamic_complex;
            ws.volcanic_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(165.0f + 75.0f * corona_score[i]), 120, 250));
        }

        if (nova_elig[i] && nova_score[i] > th_nova) {
            e -= static_cast<int32_t>(std::round(420.0f * std::min(1.0f, nova_score[i])));
            if (ws.biome_id[i] != sheet.id_corona_dynamic_complex) {
                ws.biome_id[i] = sheet.id_nova_radial_fracture_complex;
            }
            ws.volcanic_u8[i] = static_cast<uint8_t>(std::max<int32_t>(ws.volcanic_u8[i], 195));
        }

        if (dome_elig[i] && dome_score[i] > th_dome) {
            const float plateau = std::clamp((dome_score[i] - th_dome) / 0.25f, 0.0f, 1.0f);
            const int32_t target_mesa = 460 + static_cast<int32_t>(std::round(plateau * 380.0f));
            e = std::max(e, target_mesa);
            ws.biome_id[i]    = sheet.id_pancake_lava_dome_fields;
            ws.volcanic_u8[i] = static_cast<uint8_t>(std::max<int32_t>(ws.volcanic_u8[i], 145));
        }

        ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(e, -3200, 5600));
    }

    // Baltis Vallis 型の蛇行カナリ溶岩流路 (球面論理 ゼロヒープDAG + 谷刻み込み)
    solve_planetary_hydrology_dag_meander_l00_fb(ws, -600, 42.0f, false, false, 11U);
    carve_river_channels_l00_fb(ws, -600, 11U);
}

#endif // FB_S01_L11_P02_RESURFACING_CANALI_CORONA_HPP
