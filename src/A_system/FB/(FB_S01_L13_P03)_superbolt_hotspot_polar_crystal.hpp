// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L13_P03_SUPERBOLT_HOTSPOT_POLAR_CRYSTAL_HPP
#define FB_S01_L13_P03_SUPERBOLT_HOTSPOT_POLAR_CRYSTAL_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L13_P01)_taylor_column_zones_belts.hpp"

// =============================================================================
// 天体クラス 13 (巨大ガス惑星・木星型): 第3幕 [L13-P03]
//   極域多角形サイクロン群 [ID 101]・5μm 赤外ホットスポット [ID 100]・
//   深部対流落雷煙突 [ID 99] の有機形成と スパイク/崖抑止 (球面論理近傍)
// =============================================================================

inline void execute_jovian_superbolt_hotspot_polar_crystal_s01_l13_p03_fb(
    const JovianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0xD0D03030ULL);
    const size_t total = ws.total_cells;
    const uint16_t w = ws.width;
    const uint16_t h = ws.height;

    constexpr float kAspectLonPerLat = 1.76367f;
    l13_jovian_detail::JovianStormSpec storms[5]{};
    l13_jovian_detail::build_jovian_storms(ws.seed, storms);

    // 1. 不規則配置・大小規模差・緯度ゆらぎを持つ 8個の 5ミクロン赤外ホットスポット (団子串刺し解消)
    constexpr int32_t kSpotCnt = 8;
    float h_lat[kSpotCnt], h_lon[kSpotCnt], h_rlat[kSpotCnt], h_rlon[kSpotCnt], h_tilt[kSpotCnt];
    // 不均等クラスター配列 (疎密・広いギャップを持たせる非線形ベース位置)
    const float cluster_u[kSpotCnt] = { 0.04f, 0.11f, 0.24f, 0.30f, 0.52f, 0.67f, 0.74f, 0.91f };
    const float spot_scale[kSpotCnt] = { 1.42f, 0.68f, 1.18f, 0.58f, 1.54f, 0.84f, 0.64f, 1.26f };
    for (int32_t k = 0; k < kSpotCnt; ++k) {
        const uint32_t hk = static_cast<uint32_t>(k * 31 + 17);
        const float belt_side = (hash_signed_float_l00_fb(hk + 1U, seed32) > -0.35f) ? 1.0f : -1.0f;
        h_lat[k] = belt_side * (0.11f + (0.5f + 0.5f * hash_signed_float_l00_fb(hk + 3U, seed32)) * 0.22f);
        const float phase_u = cluster_u[k] + hash_signed_float_l00_fb(hk + 5U, seed32) * 0.045f;
        h_lon[k] = l13_jovian_detail::wrap_lon_pi((phase_u - 0.5f) * 6.28318530f + hash_signed_float_l00_fb(7U, seed32) * 1.8f);
        // GRS 迂回流線帯の真上を避ける
        if (std::abs(l13_jovian_detail::wrap_lon_pi(h_lon[k] - storms[0].lon)) < storms[0].r_lon * 1.55f &&
            std::abs(h_lat[k] - storms[0].lat) < storms[0].r_lat * 2.25f) {
            h_lat[k] = -h_lat[k];
        }
        h_rlat[k] = 0.036f * spot_scale[k];
        const float asp = 1.85f + 0.80f * (0.5f + 0.5f * hash_signed_float_l00_fb(hk + 11U, seed32));
        h_rlon[k] = h_rlat[k] * asp * kAspectLonPerLat;
        h_tilt[k] = 0.32f + 0.28f * hash_signed_float_l00_fb(hk + 19U, seed32);
    }

    // 2. 16個の対流白雲・落雷積乱雲プルーム (不規則配置・大小差・横長楕円渦へ刷新)
    constexpr int32_t kChimCnt = 16;
    float ch_lat[kChimCnt], ch_lon[kChimCnt], ch_rlat[kChimCnt], ch_rlon[kChimCnt], ch_tilt[kChimCnt];
    for (int32_t k = 0; k < kChimCnt; ++k) {
        const uint32_t hk = static_cast<uint32_t>(k * 43 + 13);
        const float j_lat = hash_signed_float_l00_fb(hk, seed32 ^ 0x4123U);
        const float j_lon = hash_signed_float_l00_fb(hk + 7U, seed32 ^ 0x5219U);
        const float j_sz  = 0.5f + 0.5f * hash_signed_float_l00_fb(hk + 15U, seed32);
        ch_lat[k]  = j_lat * 0.90f;
        ch_lon[k]  = l13_jovian_detail::wrap_lon_pi(j_lon * 3.14159265f);
        if (std::abs(l13_jovian_detail::wrap_lon_pi(ch_lon[k] - storms[0].lon)) < storms[0].r_lon * 1.40f &&
            std::abs(ch_lat[k] - storms[0].lat) < storms[0].r_lat * 1.90f) {
            ch_lat[k] = -ch_lat[k];
        }
        ch_rlat[k] = 0.020f + j_sz * j_sz * 0.032f;
        const float asp = 1.95f + 0.80f * (0.5f + 0.5f * hash_signed_float_l00_fb(hk + 23U, seed32));
        ch_rlon[k] = ch_rlat[k] * asp * kAspectLonPerLat;
        ch_tilt[k] = 0.18f * hash_signed_float_l00_fb(hk + 31U, seed32);
    }

    float*   polar_score = ws.scratch_f32_0;
    uint8_t* polar_elig  = ws.scratch_u8_0;
    float*   spot_score  = ws.scratch_f32_1;
    uint8_t* spot_elig   = ws.scratch_u8_1;
    float*   chim_score  = ws.scratch_f32_2;
    uint8_t* chim_elig   = ws.scratch_u8_2;
    (void)w;
    (void)h;

    for (size_t i = 0; i < total; ++i) {
        polar_score[i] = 0.0f;
        polar_elig[i]  = 0U;
        spot_score[i]  = 0.0f;
        spot_elig[i]   = 0U;
        chim_score[i]  = 0.0f;
        chim_elig[i]   = 0U;

        const float lat = static_cast<float>(ws.lat_mrad[i]) * 0.001f;
        const float lon = static_cast<float>(ws.lon_mrad[i]) * 0.001f;
        const float sx = ws.nx[i];
        const float sy = ws.ny[i];
        const float sz = ws.nz[i];

        const float abs_sy = std::abs(sy);
        ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(148.0f - abs_sy * 110.0f), 18, 220));

        const float swirl = fbm_noise_3d_l00_fb(sx, sy * 2.4f, sz, 4.4f, 3, seed32 + 23U);

        // 極域幾何学サイクロン群 (Juno 北極8角形/南極5角形の有機極渦, |lat|>=80 deg 近傍 ~4%)
        if (abs_sy >= 0.945f) {
            const float m_sym = (sy > 0.0f) ? 8.0f : 5.0f;
            const float phase_p = (sy > 0.0f) ? 0.4f : -0.7f;
            const float ring_lat = 0.972f;
            const float r_ring = std::abs(abs_sy - ring_lat) / 0.022f;
            const float poly = 0.5f + 0.5f * std::cos(lon * m_sym + phase_p + 0.65f * swirl);
            const float eye_cap = (abs_sy >= 0.986f) ? 1.0f : 0.0f;
            const float v_ring = std::exp(-r_ring * r_ring) * poly;
            const float sc = std::max(eye_cap, v_ring) + 0.14f * swirl;
            polar_score[i] = sc;
            if (sc > 0.10f) polar_elig[i] = 1U;
        }

        if (ws.biome_id[i] == sheet.id_anticyclonic_megastorm || abs_sy >= 0.945f) continue;

        // 5μm 赤外線ホットスポット (ジェットシアで斜めに引き伸ばされた楔・渦孔)
        float best_spot = 0.0f;
        for (int32_t k = 0; k < kSpotCnt; ++k) {
            const float dl = l13_jovian_detail::wrap_lon_pi(lon - h_lon[k]);
            const float dlat = lat - h_lat[k];
            const float dy = dlat / h_rlat[k];
            const float dx = (dl - dlat * h_tilt[k]) / h_rlon[k];
            const float nr = std::sqrt(dx * dx + dy * dy) + 0.16f * swirl;
            if (nr < 1.35f) {
                const float val = std::exp(-nr * nr * 1.15f);
                if (val > best_spot) best_spot = val;
            }
        }
        spot_score[i] = best_spot;
        if (best_spot > 0.10f) spot_elig[i] = 1U;

        // 深部水蒸気落雷煙突 / 対流白雲渦 (横長楕円渦)
        float best_ch = 0.0f;
        for (int32_t k = 0; k < kChimCnt; ++k) {
            const float dl = l13_jovian_detail::wrap_lon_pi(lon - ch_lon[k]);
            const float dlat = lat - ch_lat[k];
            const float dy = dlat / ch_rlat[k];
            const float dx = (dl - dlat * ch_tilt[k]) / ch_rlon[k];
            const float nr = std::sqrt(dx * dx + dy * dy) + 0.14f * swirl;
            if (nr < 1.35f) {
                const float val = std::exp(-nr * nr * 1.10f);
                if (val > best_ch) best_ch = val;
            }
        }
        chim_score[i] = best_ch;
        if (best_ch > 0.10f) chim_elig[i] = 1U;
    }

    auto sparse_q = [&](const float* sc, const uint8_t* el, float fmax, float target_g, float min_fl) -> float {
        uint32_t cnt = 0U;
        for (size_t i = 0; i < total; ++i) cnt += el[i];
        if (cnt == 0U) return fmax + 1.0f;
        const float frac = std::clamp((target_g * static_cast<float>(total)) / static_cast<float>(cnt), 0.06f, 0.94f);
        return std::max(min_fl, l13_jovian_detail::quantile_threshold_256(sc, el, total, 0.0f, fmax, frac));
    };

    // 目標: 101 Polar Cyclones ~4.0% (2-6%), 100 IR Hot Spot ~2.1% (1-4%), 99 Chimneys ~1.5% (0.5-3%)
    const float th_polar = sparse_q(polar_score, polar_elig, 1.2f, 0.042f, 0.18f);
    const float th_spot  = sparse_q(spot_score,  spot_elig,  1.1f, 0.021f, 0.08f);
    const float th_chim  = sparse_q(chim_score,  chim_elig,  1.1f, 0.015f, 0.08f);

    for (size_t i = 0; i < total; ++i) {
        if (polar_elig[i] && polar_score[i] > th_polar) {
            const float dip = -480.0f - std::clamp(polar_score[i] - th_polar, 0.0f, 0.8f) * 550.0f;
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(dip)), -1100, -320));
            ws.biome_id[i]    = sheet.id_polar_geometric_cyclones;
            continue;
        }
        if (spot_elig[i] && spot_score[i] > th_spot) {
            const float t_sp = std::clamp((spot_score[i] - th_spot) / std::max(0.10f, 1.0f - th_spot), 0.0f, 1.0f);
            const float depth_s = -1350.0f - t_sp * 1350.0f;
            ws.elevation_m[i]    = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(depth_s)), -2900, -1100));
            ws.biome_id[i]       = sheet.id_infrared_hot_spot;
            ws.moisture_u8[i]    = 18U;
            ws.temperature_u8[i] = 240U;
            continue;
        }
        if (chim_elig[i] && chim_score[i] > th_chim) {
            const float t_ch = std::clamp((chim_score[i] - th_chim) / std::max(0.10f, 1.0f - th_chim), 0.0f, 1.0f);
            const float tower_h = 1150.0f + t_ch * 2250.0f;
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(tower_h)), 900, 3600));
            ws.biome_id[i]    = sheet.id_moist_convective_chimney;
            ws.moisture_u8[i] = 245U;
        }
    }

    // 基盤二相 (ID 94 白雲ゾーン 30-45% / ID 95 褐色ベルト 20-35%) の精密ゼロサム均衡
    uint8_t* zb_elig = ws.scratch_u8_3;
    float*   zb_elev = ws.scratch_f32_3;
    uint32_t zb_cnt  = 0U;
    for (size_t i = 0; i < total; ++i) {
        zb_elig[i] = 0U;
        zb_elev[i] = 0.0f;
        if (ws.biome_id[i] == sheet.id_ammonia_cloud_zone || ws.biome_id[i] == sheet.id_ammonium_brown_belt) {
            zb_elig[i] = 1U;
            zb_elev[i] = static_cast<float>(ws.elevation_m[i]);
            ++zb_cnt;
        }
    }
    if (zb_cnt > 0U) {
        const float frac_zone = std::clamp((0.422f * static_cast<float>(total)) / static_cast<float>(zb_cnt), 0.30f, 0.72f);
        const float th_zb = l13_jovian_detail::quantile_threshold_256(zb_elev, zb_elig, total, -1200.0f, 600.0f, frac_zone);
        for (size_t i = 0; i < total; ++i) {
            if (zb_elig[i] == 0U) continue;
            if (zb_elev[i] >= th_zb) {
                ws.biome_id[i] = sheet.id_ammonia_cloud_zone;
                if (ws.elevation_m[i] < 10) ws.elevation_m[i] = 10;
            } else {
                ws.biome_id[i] = sheet.id_ammonium_brown_belt;
                if (ws.elevation_m[i] > -120) ws.elevation_m[i] = -120;
            }
        }
    }

    // 滑らかな大気雲頂プロファイル保護 (Spikes = 0, Coast Cliff < 1%)
    l13_jovian_detail::clamp_sphere_spikes_and_cliffs(ws, 360, 6);
}

#endif // FB_S01_L13_P03_SUPERBOLT_HOTSPOT_POLAR_CRYSTAL_HPP
