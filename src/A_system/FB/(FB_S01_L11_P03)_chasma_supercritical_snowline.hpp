// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L11_P03_CHASMA_SUPERCRITICAL_SNOWLINE_HPP
#define FB_S01_L11_P03_CHASMA_SUPERCRITICAL_SNOWLINE_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L11_P01)_polyphase_tessera_craton.hpp"

// =============================================================================
// 天体クラス 11 (超高圧温室・酸性惑星・金星型): 第3幕 [L11-P03]
//   構造リフト大峡谷 (Chasma / ID 83)・重金属硫化物蒸着峰 (ID 84) の確定と
//   全7相バイオーム比率の厳密クォンタイル均衡・スパイク抑止 (球面論理近傍)
// =============================================================================

inline void execute_venusian_chasma_supercritical_snowline_s01_l11_p03_fb(
    const VenusianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0xB0B03030ULL);
    const size_t total = ws.total_cells;
    const uint16_t w = ws.width;
    const uint16_t h = ws.height;

    // 1. 蛇行・先細りテーパー＋分岐支脈付き構造リフト大峡谷 (Devana / Diana Chasma 型) [ID 83]
    constexpr int32_t kMainRifts = 6;
    constexpr int32_t kRiftCnt   = 12; // 主幹6 + 分岐6
    float ax[kRiftCnt], ay[kRiftCnt], az[kRiftCnt];
    float bx[kRiftCnt], by[kRiftCnt], bz[kRiftCnt];
    float r_hw[kRiftCnt];
    for (int32_t r = 0; r < kMainRifts; ++r) {
        const uint32_t hk = static_cast<uint32_t>(r * 59 + 11);
        const float u1 = hash_signed_float_l00_fb(hk, seed32) * 0.80f;
        const float l1 = hash_signed_float_l00_fb(hk + 7U, seed32 ^ 0x1937U) * 3.14159265f;
        const float span_len = 0.55f + 0.45f * (0.5f + 0.5f * hash_signed_float_l00_fb(hk + 17U, seed32));
        const float az_dir   = hash_signed_float_l00_fb(hk + 29U, seed32) * 3.14159265f;
        const float u2 = std::clamp(u1 + span_len * 0.55f * std::sin(az_dir), -0.88f, 0.88f);
        const float l2 = l1 + span_len * std::cos(az_dir);
        const float r1 = std::sqrt(std::max(0.0f, 1.0f - u1 * u1));
        const float r2 = std::sqrt(std::max(0.0f, 1.0f - u2 * u2));
        ax[r] = r1 * std::cos(l1); ay[r] = u1; az[r] = r1 * std::sin(l1);
        bx[r] = r2 * std::cos(l2); by[r] = u2; bz[r] = r2 * std::sin(l2);
        r_hw[r] = 0.032f + 0.018f * (0.5f + 0.5f * hash_signed_float_l00_fb(hk + 41U, seed32));

        // 途中から分岐する鋭い支脈リフト
        const int32_t br = kMainRifts + r;
        const float tb = 0.30f + 0.42f * (0.5f + 0.5f * hash_signed_float_l00_fb(hk + 53U, seed32));
        const float sx0 = ax[r] + (bx[r] - ax[r]) * tb;
        const float sy0 = ay[r] + (by[r] - ay[r]) * tb;
        const float sz0 = az[r] + (bz[r] - az[r]) * tb;
        const float sl = std::max(1.0e-5f, std::sqrt(sx0 * sx0 + sy0 * sy0 + sz0 * sz0));
        ax[br] = sx0 / sl; ay[br] = sy0 / sl; az[br] = sz0 / sl;
        const float br_az = az_dir + ((r & 1) == 0 ? 0.65f : -0.65f);
        const float br_len = 0.28f + 0.20f * (0.5f + 0.5f * hash_signed_float_l00_fb(hk + 61U, seed32));
        const float u3 = std::clamp(ay[br] + br_len * 0.55f * std::sin(br_az), -0.90f, 0.90f);
        const float l3 = std::atan2(az[br], ax[br]) + br_len * std::cos(br_az);
        const float r3 = std::sqrt(std::max(0.0f, 1.0f - u3 * u3));
        bx[br] = r3 * std::cos(l3); by[br] = u3; bz[br] = r3 * std::sin(l3);
        r_hw[br] = r_hw[r] * 0.72f;
    }

    float*   chasma_score  = ws.scratch_f32_0;
    uint8_t* chasma_elig   = ws.scratch_u8_0;
    float*   peak_score    = ws.scratch_f32_1;
    uint8_t* peak_eligible = ws.scratch_u8_1;
    uint8_t* base_eligible = ws.scratch_u8_2;
    float*   base_elev     = ws.scratch_f32_2;
    (void)w;
    (void)h;

    uint32_t chasm_ecnt = 0U;
    for (size_t i = 0; i < total; ++i) {
        const float sx = ws.nx[i];
        const float sy = ws.ny[i];
        const float sz = ws.nz[i];
        chasma_score[i]  = 0.0f;
        chasma_elig[i]   = 0U;
        peak_score[i]    = 0.0f;
        peak_eligible[i] = 0U;
        base_eligible[i] = 0U;
        base_elev[i]     = 0.0f;

        const float w0 = fbm_noise_3d_l00_fb(sx, sy, sz, 3.6f, 3, seed32 + 17U);
        const float w1 = fbm_noise_3d_l00_fb(sy, sz, sx, 5.2f, 2, seed32 + 53U);
        const float wx_s = sx + 0.085f * w0 + 0.032f * w1;
        const float wy_s = sy + 0.085f * w1 - 0.028f * w0;
        const float wz_s = sz - 0.075f * w0 + 0.035f * w1;
        float best_chasm = 0.0f;
        for (int32_t k = 0; k < kRiftCnt; ++k) {
            const float abx = bx[k] - ax[k];
            const float aby = by[k] - ay[k];
            const float abz = bz[k] - az[k];
            const float len2 = std::max(1e-4f, abx * abx + aby * aby + abz * abz);
            const float t = std::clamp(((wx_s - ax[k]) * abx + (wy_s - ay[k]) * aby + (wz_s - az[k]) * abz) / len2, 0.0f, 1.0f);
            const float px = ax[k] + abx * t;
            const float py = ay[k] + aby * t;
            const float pz = az[k] + abz * t;
            const float dx = wx_s - px;
            const float dy = wy_s - py;
            const float dz = wz_s - pz;
            const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            const float taper = std::pow(std::clamp(std::sin(t * 3.14159265f), 0.05f, 1.0f), 0.75f);
            const float local_hw = r_hw[k] * taper * (0.65f + 0.65f * std::clamp(0.5f + 0.5f * w1, 0.0f, 1.0f));
            const float val = std::exp(-std::pow(dist / std::max(0.008f, local_hw), 2.0f)) * taper;
            if (val > best_chasm) best_chasm = val;
        }
        chasma_score[i] = best_chasm;
        if (best_chasm > 0.025f && ws.biome_id[i] != sheet.id_pancake_lava_dome_fields) {
            chasma_elig[i] = 1U;
            ++chasm_ecnt;
        }
    }

    const float chasm_frac = (chasm_ecnt > 0U) ? std::clamp((0.032f * static_cast<float>(total)) / static_cast<float>(chasm_ecnt), 0.05f, 0.98f) : 0.5f;
    const float th_chasma  = std::max(0.035f, l11_venus_detail::quantile_threshold_256(chasma_score, chasma_elig, total, 0.0f, 1.0f, chasm_frac));

    for (size_t i = 0; i < total; ++i) {
        if (chasma_elig[i] != 0U && chasma_score[i] > th_chasma) {
            const float depth_f = std::clamp((chasma_score[i] - th_chasma) / std::max(0.05f, 1.0f - th_chasma), 0.0f, 1.0f);
            const int32_t ne = static_cast<int32_t>(ws.elevation_m[i]) - static_cast<int32_t>(std::round(1150.0f + depth_f * 1350.0f));
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(ne, -3600, 4800));
            ws.biome_id[i]    = sheet.id_fluidized_impact_ejecta_flows;
            ws.volcanic_u8[i] = static_cast<uint8_t>(std::max<int32_t>(ws.volcanic_u8[i], 150));
        }

        // 重金属硫化物スノーライン候補 [ID 84]: 既存テセラ高地の最高峰のみ (極縁の帯状貼り付きを回避)
        if (ws.biome_id[i] == sheet.id_tessera_shear_highlands) {
            const float n_p = fbm_noise_3d_l00_fb(ws.nx[i], ws.ny[i], ws.nz[i], 4.8f, 2, seed32 + 127U);
            const float pol_damp = std::max(0.0f, (std::abs(ws.ny[i]) - 0.85f) * 4500.0f);
            peak_score[i]    = static_cast<float>(ws.elevation_m[i]) + 280.0f * n_p - pol_damp;
            peak_eligible[i] = 1U;
        }
    }

    // 重金属硫化物蒸着峰 [ID 84]: 全体 ~1.7% (spec 0.5-3%)
    const float total_f = static_cast<float>(total);
    uint32_t tessera_cnt = 0U;
    for (size_t i = 0; i < total; ++i) tessera_cnt += peak_eligible[i];
    const float peak_frac_of_tessera = (tessera_cnt > 0U)
        ? std::clamp((0.017f * total_f) / static_cast<float>(tessera_cnt), 0.02f, 0.25f)
        : 0.05f;
    const float th_peak = l11_venus_detail::quantile_threshold_256(peak_score, peak_eligible, total, -500.0f, 5200.0f, peak_frac_of_tessera);

    for (size_t i = 0; i < total; ++i) {
        if (peak_eligible[i] != 0U && peak_score[i] > th_peak) {
            const float lift = std::clamp((peak_score[i] - th_peak) / 650.0f, 0.0f, 1.0f);
            const int32_t ne = std::max<int32_t>(static_cast<int32_t>(ws.elevation_m[i]) + 750, 3100 + static_cast<int32_t>(std::round(lift * 1950.0f)));
            ws.elevation_m[i]    = static_cast<int16_t>(std::clamp<int32_t>(ne, 2400, 5600));
            ws.biome_id[i]       = sheet.id_metallic_frost_peak;
            ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(112 - static_cast<int32_t>(lift * 35.0f), 65, 145));
        }
    }

    // 2. 基盤二相 (ID 78 CO2低平原 35-55% / ID 80 テセラ高地 15-35%) の精密ゼロサム均衡
    uint32_t base_cnt = 0U;
    for (size_t i = 0; i < total; ++i) {
        const uint8_t b = ws.biome_id[i];
        if (b == sheet.id_dense_co2_basaltic_planitia || b == sheet.id_tessera_shear_highlands) {
            base_eligible[i] = 1U;
            base_elev[i]     = static_cast<float>(ws.elevation_m[i]);
            ++base_cnt;
        }
    }
    if (base_cnt > 0U) {
        const float target_tessera_global = 0.285f;
        const float frac_tessera = std::clamp((target_tessera_global * total_f) / static_cast<float>(base_cnt), 0.15f, 0.72f);
        const float th_base = l11_venus_detail::quantile_threshold_256(base_elev, base_eligible, total, -3200.0f, 4800.0f, frac_tessera);
        for (size_t i = 0; i < total; ++i) {
            if (base_eligible[i] == 0U) continue;
            if (base_elev[i] >= th_base) {
                ws.biome_id[i] = sheet.id_tessera_shear_highlands;
                if (ws.elevation_m[i] < 650) ws.elevation_m[i] = 650;
            } else {
                ws.biome_id[i] = sheet.id_dense_co2_basaltic_planitia;
                if (ws.elevation_m[i] > 180) ws.elevation_m[i] = 180;
            }
        }
    }

    // 3. 球面論理 スパイク・崖角 6パス抑止 (Isolated Spikes = 0, Coast Cliff < 2%)
    l11_venus_detail::clamp_sphere_spikes_and_cliffs(ws, 460, 6);
}

#endif // FB_S01_L11_P03_CHASMA_SUPERCRITICAL_SNOWLINE_HPP
