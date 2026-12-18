// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L07_P01_CRUSTAL_DICHOTOMY_SHIELD_HPP
#define FB_S01_L07_P01_CRUSTAL_DICHOTOMY_SHIELD_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 07 (寒冷乾燥・酸化鉄惑星・火星型): 第1幕 [L07-P01]
//   - 純粋球面論理格子中心への球面座標再計算
//   - 256分位による南北地殻二分性 (北部ボレアリス低地 46% / 南部ノアキス高地 54%)
//   - 滑らかな連続二分境界スロープ (Coast Cliff >30° ゼロ化)
//   - ヘラス級巨大衝突盆地 (1箇所) + ノアキス重爆撃クレーター群 (32箇所)
//   - 4セクタ配置 タルシス・オリンポス級玄武岩巨大盾状火山 [ID 54] (全球約2.8..3.8%)
// =============================================================================

inline float smoothstep_l07_p01(float e0, float e1, float x) noexcept {
    if (e1 <= e0) {
        return (x >= e1) ? 1.0f : 0.0f;
    }
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float histogram_quantile_256_l07_p01(
    const float* values,
    size_t count,
    float min_v,
    float max_v,
    float target_fraction
) noexcept {
    uint32_t hist[256]{};
    const float span = std::max(1.0e-5f, max_v - min_v);
    for (size_t i = 0; i < count; ++i) {
        const float u = std::clamp((values[i] - min_v) / span, 0.0f, 1.0f);
        const uint32_t b = std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f));
        ++hist[b];
    }
    const uint64_t target_cnt = static_cast<uint64_t>(std::clamp(target_fraction, 0.0f, 1.0f) * static_cast<float>(count));
    uint64_t accum = 0ULL;
    uint32_t chosen_b = 128U;
    for (uint32_t b = 0U; b < 256U; ++b) {
        accum += hist[b];
        if (accum >= target_cnt) {
            chosen_b = b;
            break;
        }
    }
    return min_v + (static_cast<float>(chosen_b) + 0.5f) / 256.0f * span;
}

inline void execute_martian_crustal_dichotomy_shield_s01_l07_p01_fb(
    const MartianRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    static constexpr float PI_VAL        = 3.14159265358979323846f;
    static constexpr int32_t NUM_CRATERS = 32;
    static constexpr int32_t NUM_SHIELDS = 4;

    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x70701010ULL);
    const size_t   total  = ws.total_cells;
    const uint16_t iw_u16 = ws.width;
    const uint16_t ih_u16 = ws.height;
    (void)iw_u16;
    (void)ih_u16;

    // 1. シード依存の傾斜地殻二分軸 (北部低地 vs 南部高地)
    float tx = hash_signed_float_l00_fb(11U, seed32) * 0.28f;
    float ty = 0.92f;
    float tz = hash_signed_float_l00_fb(23U, seed32) * 0.28f;
    const float tlen = std::sqrt(tx * tx + ty * ty + tz * tz);
    tx /= tlen; ty /= tlen; tz /= tlen;

    float min_dich = 1.0e9f, max_dich = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float dw1 = fbm_noise_3d_l00_fb(x, y, z, 2.2f, 3, seed32 + 13U);
        const float dw2 = fbm_noise_3d_l00_fb(y, z, x, 5.4f, 2, seed32 + 37U);
        const float raw_d = (x * tx + y * ty + z * tz) + 0.29f * dw1 + 0.11f * dw2;
        ws.bedrock_m[i] = raw_d;
        if (raw_d < min_dich) min_dich = raw_d;
        if (raw_d > max_dich) max_dich = raw_d;
        ws.volcanic_u8[i]    = 0U;
        ws.moisture_u8[i]    = 0U;
        ws.sublimation_u8[i] = 0U;
        ws.radiation_u8[i]   = 0U;
        ws.thermal_flux[i]   = 0.0f;
    }

    // 46% 北部低地 (score > dich_cut) / 54% 南部高地 (score <= dich_cut)
    // 高地側を広めに取り、二分推移帯も含めて後半の P03 で ID 49/50 比率を厳密均衡させる
    const float dich_cut = histogram_quantile_256_l07_p01(ws.bedrock_m, total, min_dich, max_dich, 0.56f);

    // 2. 南部ヘラス級巨大衝突盆地 (1箇所)
    const float h_lon = -PI_VAL + hash_unit_float_l00_fb(71U, seed32) * (2.0f * PI_VAL);
    const float h_lat = -0.52f - hash_unit_float_l00_fb(83U, seed32) * 0.36f;
    const float hx = std::cos(h_lat) * std::cos(h_lon);
    const float hy = std::sin(h_lat);
    const float hz = std::cos(h_lat) * std::sin(h_lon);
    const float hellas_r = 0.27f;

    // 3. 32個 ノアキス紀衝突クレーター (南部高地主 + 北部埋没クレーター)
    float cx[NUM_CRATERS]{}, cy[NUM_CRATERS]{}, cz[NUM_CRATERS]{};
    float cr[NUM_CRATERS]{}, cd[NUM_CRATERS]{};
    for (int32_t k = 0; k < NUM_CRATERS; ++k) {
        const bool is_north = (k >= 24);
        const float y_c = is_north
            ? (0.10f + hash_unit_float_l00_fb(static_cast<uint32_t>(k * 29 + 5), seed32) * 0.68f)
            : (-0.80f + hash_unit_float_l00_fb(static_cast<uint32_t>(k * 29 + 5), seed32) * 0.85f);
        const float rxy = std::sqrt(std::max(0.0f, 1.0f - y_c * y_c));
        const float lon = -PI_VAL + hash_unit_float_l00_fb(static_cast<uint32_t>(k * 53 + 17), seed32) * (2.0f * PI_VAL);
        cx[k] = rxy * std::cos(lon);
        cy[k] = y_c;
        cz[k] = rxy * std::sin(lon);
        const float size_u = hash_unit_float_l00_fb(static_cast<uint32_t>(k * 79 + 31), seed32);
        cr[k] = 0.032f + std::pow(size_u, 1.45f) * 0.072f;
        cd[k] = is_north ? (260.0f + size_u * 420.0f) : (480.0f + size_u * 680.0f);
    }

    // 4. 4セクタ タルシス・オリンポス級玄武岩巨大盾状火山 [ID 54] (中緯度帯・全球約 2.5..3.5%)
    float vx[NUM_SHIELDS]{}, vy[NUM_SHIELDS]{}, vz[NUM_SHIELDS]{};
    float vr[NUM_SHIELDS]{}, vh[NUM_SHIELDS]{};
    for (int32_t s = 0; s < NUM_SHIELDS; ++s) {
        float cand_x = 1.0f, cand_y = 0.0f, cand_z = 0.0f;
        for (int32_t attempt = 0; attempt < 24; ++attempt) {
            // タルシスバルジ・南部境界付近を中心に高標高盾状火山を配置
            const float y_v = -0.38f + hash_unit_float_l00_fb(static_cast<uint32_t>(s * 101 + attempt * 19 + 3), seed32) * 0.58f;
            const float rxy = std::sqrt(std::max(0.0f, 1.0f - y_v * y_v));
            const float base_lon = (s < 3)
                ? (-0.85f + static_cast<float>(s) * 0.48f + hash_signed_float_l00_fb(static_cast<uint32_t>(s * 41 + attempt * 7), seed32) * 0.22f)
                : (2.05f + hash_signed_float_l00_fb(static_cast<uint32_t>(s * 41 + attempt * 7), seed32) * 0.45f);
            cand_x = rxy * std::cos(base_lon);
            cand_y = y_v;
            cand_z = rxy * std::sin(base_lon);
            bool too_close = false;
            for (int32_t prev = 0; prev < s; ++prev) {
                if (angular_dist_unit_sphere_l00_fb(cand_x, cand_y, cand_z, vx[prev], vy[prev], vz[prev]) < 0.40f) {
                    too_close = true;
                    break;
                }
            }
            if (!too_close) break;
        }
        vx[s] = cand_x; vy[s] = cand_y; vz[s] = cand_z;
        vr[s] = (s == 0) ? 0.268f : (0.212f + hash_unit_float_l00_fb(static_cast<uint32_t>(s * 67 + 11), seed32) * 0.030f);
        vh[s] = (s == 0) ? 9800.0f : (7600.0f + hash_unit_float_l00_fb(static_cast<uint32_t>(s * 97 + 13), seed32) * 1400.0f);
    }

    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float d_rel = ws.bedrock_m[i] - dich_cut; // 正=北部低地, 負=南部高地

        const float macro_n  = fbm_noise_3d_l00_fb(x, y, z, 3.8f, 3, seed32 + 53U);
        const float meso_n   = fbm_noise_3d_l00_fb(x, y, z, 9.2f, 3, seed32 + 89U);
        const float fine_n   = fbm_noise_3d_l00_fb(y, z, x, 17.5f, 2, seed32 + 127U);

        // 滑らかな二分性スロープ (-2,900m 北部低地 .. 緩傾斜 .. +3,100m 南部高地)
        const float hemi_s = std::tanh(-d_rel * 2.5f);
        float elev = +120.0f + hemi_s * 2450.0f
                   + macro_n * (hemi_s > 0.0f ? 620.0f : 380.0f)
                   + meso_n * (hemi_s > 0.0f ? 320.0f : 180.0f)
                   + fine_n * 90.0f;

        // ヘラス型巨大盆地
        const float h_ang = angular_dist_unit_sphere_l00_fb(x, y, z, hx, hy, hz) / (1.0f + 0.14f * meso_n);
        if (h_ang < hellas_r * 1.32f) {
            const float u_h = h_ang / hellas_r;
            if (u_h < 1.0f) {
                const float bowl = std::cos(u_h * 1.5707963f);
                elev -= bowl * bowl * 4650.0f;
            }
            const float h_rim = std::exp(-((u_h - 1.04f) * (u_h - 1.04f)) / (2.0f * 0.14f * 0.14f));
            elev += h_rim * 520.0f;
        }

        // ノアキス重爆撃クレーター群 + Ejecta 信号 (sublimation_u8)
        float ej_sig = 0.0f;
        for (int32_t k = 0; k < NUM_CRATERS; ++k) {
            const float c_ang = angular_dist_unit_sphere_l00_fb(x, y, z, cx[k], cy[k], cz[k]);
            if (c_ang > cr[k] * 1.55f) continue;
            const float u_c = c_ang / std::max(0.01f, cr[k] * (1.0f + 0.12f * meso_n));
            if (u_c < 1.0f) {
                const float bowl = std::cos(u_c * 1.5707963f);
                elev -= bowl * bowl * cd[k];
                if (cr[k] > 0.072f && u_c < 0.24f) {
                    const float c_pk = 1.0f - (u_c / 0.24f);
                    elev += c_pk * c_pk * 380.0f;
                }
            }
            const float rim_w = std::exp(-((u_c - 1.0f) * (u_c - 1.0f)) / (2.0f * 0.16f * 0.16f));
            elev += rim_w * (cd[k] * 0.56f);
            ej_sig = std::max(ej_sig, rim_w);
        }

        // 4大盾状火山・タルシスバルジ溶岩台地＋ネストカルデラ [ID 54]
        float best_shield_env = 0.0f;
        float best_lava_apron = 0.0f;
        for (int32_t s = 0; s < NUM_SHIELDS; ++s) {
            const float v_ang = angular_dist_unit_sphere_l00_fb(x, y, z, vx[s], vy[s], vz[s]);
            if (v_ang > vr[s] * 1.48f) continue;
            const float u_r = v_ang / std::max(0.02f, vr[s] * (1.0f + 0.14f * meso_n + 0.06f * fine_n));
            if (u_r < 1.0f) {
                // 低地でも裾野から滑らかに +2,200m の広大なタルシス火山台地をかさ上げし、山頂まで緩やかな盾状斜面を形成
                const float bulge  = 1.0f - smoothstep_l07_p01(0.45f, 1.00f, u_r);
                const float t_sh   = 1.0f - smoothstep_l07_p01(0.0f, 1.0f, u_r);
                const float shield = std::pow(t_sh, 1.12f);
                const float cald1  = 1.0f - smoothstep_l07_p01(0.09f, 0.22f, u_r);
                const float cald2  = 1.0f - smoothstep_l07_p01(0.03f, 0.11f, u_r);
                const float base_lift = bulge * 2600.0f;
                const float d_elev    = base_lift + shield * (vh[s] - 1800.0f) - cald1 * 580.0f - cald2 * 320.0f;
                elev += d_elev;
                best_shield_env = std::max(best_shield_env, shield);
            }
            const float apron = 1.0f - smoothstep_l07_p01(0.72f, 1.42f, u_r);
            best_lava_apron = std::max(best_lava_apron, apron);
        }

        const int32_t elev_clamped = std::clamp<int32_t>(static_cast<int32_t>(std::round(elev)), -8200, 14500);
        ws.elevation_m[i] = static_cast<int16_t>(elev_clamped);

        if (best_shield_env > 0.20f && elev_clamped >= sheet.shield_volcano_min_elev_m) {
            ws.biome_id[i] = sheet.id_basaltic_shield_volcano; // [ID 54]
            ws.volcanic_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
                static_cast<int32_t>(std::round(128.0f + best_shield_env * 124.0f)), 128, 252
            ));
        } else {
            ws.biome_id[i] = (elev_clamped >= sheet.highlands_min_elev_m)
                ? sheet.id_noachian_cratered_highlands // [ID 50]
                : sheet.id_ferric_erg_dunes;           // [ID 49]
            ws.volcanic_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(
                static_cast<int32_t>(std::round(best_lava_apron * 126.0f)), 0, 127
            ));
        }

        const float dust_v = 60.0f + 50.0f * (0.5f + 0.5f * macro_n) + ej_sig * 75.0f;
        ws.sublimation_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::round(dust_v)), 15, 185));
        // L07_P02 でマリネリス型リフト座標配置に主火山 [0..2] と高地/低地遷移情報を参照できるよう thermal_flux に記録
        ws.thermal_flux[i] = std::clamp(0.5f + 0.5f * hemi_s, 0.0f, 1.0f);
    }

    compute_planetary_slope_permille_l00_fb(ws);
}

#endif // FB_S01_L07_P01_CRUSTAL_DICHOTOMY_SHIELD_HPP
