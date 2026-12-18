// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L10_P03_MEGA_CHASM_LAVA_CATARACT_HPP
#define FB_S01_L10_P03_MEGA_CHASM_LAVA_CATARACT_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"
#include "(FB_S01_L10_P01)_substellar_magma_ocean.hpp"
#include "(FB_S01_L10_P02)_silicate_rain_obsidian.hpp"

// =============================================================================
// 天体クラス 10 (超高温溶融マグマ圏 / Lava World): 第3幕 [L10-P03]
//   - 5本 有限曲線球面大円弧 溶岩瀑布キャニオン [ID 75] (256分位 約 3.4%, 1..5%)
//   - 6個 夜側ロキ・パテラ型カルデラ溶岩湖 [ID 76] (256分位 約 3.2%, 1..4%)
//   - ID 71 (38..45%) / ID 73 (21..27%) / ID 77 (12..16%) 256分位安定化
//   - 6パス 球面論理 スパイク・0m崖抑止 (Spikes == 0, Coast Cliff < 2%)
// =============================================================================

inline void execute_lava_mega_chasm_lava_cataract_s01_l10_p03_fb(
    const LavaRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    static constexpr float PI_VAL        = 3.14159265358979323846f;
    static constexpr int32_t NUM_MAIN_RIFTS = 5;
    static constexpr int32_t NUM_BRANCHES   = 10; // 各主裂罅から2本の支脈が分岐
    static constexpr int32_t NUM_CHASMS     = NUM_MAIN_RIFTS + NUM_BRANCHES;
    static constexpr int32_t NUM_SINKS      = 12;

    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0xA0A03030ULL);
    const size_t   total  = ws.total_cells;
    const int32_t  iw     = static_cast<int32_t>(ws.width);
    const int32_t  ih     = static_cast<int32_t>(ws.height);

    // -------------------------------------------------------------------------
    // 1. [ID 75] 枝分かれする鋭い地溝裂け目ネットワーク (カプセル廃止, 256分位 約 3.0%)
    // -------------------------------------------------------------------------
    float cx0[NUM_CHASMS]{}, cy0[NUM_CHASMS]{}, cz0[NUM_CHASMS]{};
    float cx1[NUM_CHASMS]{}, cy1[NUM_CHASMS]{}, cz1[NUM_CHASMS]{};
    float cnx[NUM_CHASMS]{}, cny[NUM_CHASMS]{}, cnz[NUM_CHASMS]{};
    float chw[NUM_CHASMS]{};

    for (int32_t k = 0; k < NUM_MAIN_RIFTS; ++k) {
        const uint32_t hk = static_cast<uint32_t>(k * 43 + 11);
        const float lat_a = hash_signed_float_l00_fb(hk, seed32) * 0.84f;
        const float lon_a = 1.35f + hash_unit_float_l00_fb(hk + 7U, seed32) * 3.55f; // 主に夜側黒曜石領域
        const float len_r = 0.72f + hash_unit_float_l00_fb(hk + 17U, seed32) * 0.42f;
        const float az    = hash_signed_float_l00_fb(hk + 31U, seed32) * PI_VAL;

        cx0[k] = std::cos(lat_a) * std::cos(lon_a);
        cy0[k] = std::sin(lat_a);
        cz0[k] = std::cos(lat_a) * std::sin(lon_a);

        const float lat_b = std::clamp(lat_a + len_r * 0.75f * std::sin(az), -1.10f, 1.10f);
        const float lon_b = lon_a + len_r * std::cos(az);
        cx1[k] = std::cos(lat_b) * std::cos(lon_b);
        cy1[k] = std::sin(lat_b);
        cz1[k] = std::cos(lat_b) * std::sin(lon_b);

        const float px = cy0[k] * cz1[k] - cz0[k] * cy1[k];
        const float py = cz0[k] * cx1[k] - cx0[k] * cz1[k];
        const float pz = cx0[k] * cy1[k] - cy0[k] * cx1[k];
        const float plen = std::max(1.0e-5f, std::sqrt(px * px + py * py + pz * pz));
        cnx[k] = px / plen; cny[k] = py / plen; cnz[k] = pz / plen;
        chw[k] = 0.028f + hash_unit_float_l00_fb(hk + 41U, seed32) * 0.011f;

        // 主裂け目から 2 本の鋭い支脈を左右に分岐
        for (int32_t b = 0; b < 2; ++b) {
            const int32_t bk = NUM_MAIN_RIFTS + k * 2 + b;
            const uint32_t hbk = static_cast<uint32_t>(bk * 59 + 23);
            const float t_split = 0.24f + 0.52f * hash_unit_float_l00_fb(hbk, seed32);
            float sxp = cx0[k] + (cx1[k] - cx0[k]) * t_split;
            float syp = cy0[k] + (cy1[k] - cy0[k]) * t_split;
            float szp = cz0[k] + (cz1[k] - cz0[k]) * t_split;
            const float sl = std::max(1.0e-5f, std::sqrt(sxp * sxp + syp * syp + szp * szp));
            cx0[bk] = sxp / sl; cy0[bk] = syp / sl; cz0[bk] = szp / sl;

            const float branch_ang = az + ((b == 0) ? +1.0f : -1.0f) * (0.48f + 0.45f * hash_unit_float_l00_fb(hbk + 7U, seed32));
            const float b_len = 0.28f + 0.24f * hash_unit_float_l00_fb(hbk + 13U, seed32);
            const float s_lat = std::asin(std::clamp(cy0[bk], -0.99f, 0.99f));
            const float s_lon = std::atan2(cz0[bk], cx0[bk]);
            const float e_lat = std::clamp(s_lat + b_len * 0.72f * std::sin(branch_ang), -1.16f, 1.16f);
            const float e_lon = s_lon + b_len * std::cos(branch_ang);
            cx1[bk] = std::cos(e_lat) * std::cos(e_lon);
            cy1[bk] = std::sin(e_lat);
            cz1[bk] = std::cos(e_lat) * std::sin(e_lon);

            const float bpx = cy0[bk] * cz1[bk] - cz0[bk] * cy1[bk];
            const float bpy = cz0[bk] * cx1[bk] - cx0[bk] * cz1[bk];
            const float bpz = cx0[bk] * cy1[bk] - cy0[bk] * cx1[bk];
            const float bpl = std::max(1.0e-5f, std::sqrt(bpx * bpx + bpy * bpy + bpz * bpz));
            cnx[bk] = bpx / bpl; cny[bk] = bpy / bpl; cnz[bk] = bpz / bpl;
            chw[bk] = 0.014f + hash_unit_float_l00_fb(hbk + 19U, seed32) * 0.008f;
        }
    }

    size_t chasm_cand = 0U;
    float  ch_min = 1.0e9f, ch_max = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        if (ws.elevation_m[i] <= 40 || ws.biome_id[i] == sheet.id_pahoehoe_lava_crust_margin) {
            ws.bedrock_m[i] = -1.0e9f;
            continue;
        }
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float warp_w = fbm_noise_3d_l00_fb(x, y, z, 5.2f, 3, seed32 + 131U);
        const float warp_hi = fbm_noise_3d_l00_fb(z, x, y, 11.5f, 2, seed32 + 173U);

        float best_cov = 0.0f;
        for (int32_t k = 0; k < NUM_CHASMS; ++k) {
            const float ux = cx1[k] - cx0[k], uy = cy1[k] - cy0[k], uz = cz1[k] - cz0[k];
            const float u2 = std::max(1.0e-5f, ux * ux + uy * uy + uz * uz);
            const float proj = std::clamp(((x - cx0[k]) * ux + (y - cy0[k]) * uy + (z - cz0[k]) * uz) / u2, 0.0f, 1.0f);
            float px = cx0[k] + proj * ux;
            float py = cy0[k] + proj * uy;
            float pz = cz0[k] + proj * uz;
            const float slen = std::max(1.0e-5f, std::sqrt(px * px + py * py + pz * pz));
            px /= slen; py /= slen; pz /= slen;

            const float arc = 0.068f * std::sin(proj * PI_VAL) + 0.038f * warp_w + 0.015f * warp_hi;
            px += cnx[k] * arc; py += cny[k] * arc; pz += cnz[k] * arc;
            const float blen = std::max(1.0e-5f, std::sqrt(px * px + py * py + pz * pz));
            px /= blen; py /= blen; pz /= blen;

            const float dist = angular_dist_unit_sphere_l00_fb(x, y, z, px, py, pz);
            // 先端へ鋭く絞る先細りテーパー (支脈根元は太め、先端で鋭利に消える)
            const float s_proj = (k < NUM_MAIN_RIFTS)
                                   ? std::pow(std::clamp(std::sin(proj * PI_VAL), 0.0f, 1.0f), 1.20f)
                                   : std::pow(std::clamp(1.0f - proj, 0.0f, 1.0f), 0.85f) * smoothstep_l10_p01(0.0f, 0.08f, proj);
            const float hw   = chw[k] * (0.28f + 0.72f * s_proj) * (0.75f + 0.50f * (0.5f + 0.5f * warp_hi));
            if (dist < hw * 1.9f && s_proj > 0.02f) {
                const float cov = (1.0f - smoothstep_l10_p01(0.0f, hw * 1.8f, dist)) * s_proj;
                if (cov > best_cov) best_cov = cov;
            }
        }
        if (best_cov > 0.03f) {
            ws.elevation_m[i] = static_cast<int16_t>(std::max<int32_t>(45, ws.elevation_m[i] - static_cast<int32_t>(std::round(best_cov * 620.0f))));
            ws.bedrock_m[i]   = best_cov;
            if (best_cov < ch_min) ch_min = best_cov;
            if (best_cov > ch_max) ch_max = best_cov;
            ++chasm_cand;
        } else {
            ws.bedrock_m[i] = -1.0e9f;
        }
    }

    if (chasm_cand > 0U) {
        const float span = std::max(1.0e-5f, ch_max - ch_min);
        uint32_t hist[256]{};
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > 0.0f) {
                const float u = std::clamp((ws.bedrock_m[i] - ch_min) / span, 0.0f, 1.0f);
                ++hist[std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f))];
            }
        }
        const uint64_t target_ch = std::min<uint64_t>(chasm_cand, static_cast<uint64_t>(0.032f * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t ch_bin = 128U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= target_ch) { ch_bin = static_cast<uint32_t>(b); break; }
        }
        const float ch_cut  = ch_min + (static_cast<float>(ch_bin) / 256.0f) * span;
        const float ch_span = std::max(0.05f, ch_max - ch_cut);
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] >= ch_cut) {
                ws.biome_id[i] = sheet.id_lava_chasm_cataracts; // [ID 75]
                const float cn = std::clamp((ws.bedrock_m[i] - ch_cut) / ch_span, 0.0f, 1.0f);
                ws.volcanic_u8[i] = std::max<uint8_t>(ws.volcanic_u8[i], static_cast<uint8_t>(165.0f + cn * 80.0f));
            }
        }
    }

    // -------------------------------------------------------------------------
    // 2. [ID 76] 扇状・樹枝状に広がる溶岩流ローブ (丸い小判スタンプを完全廃止, 約 2.6%)
    // -------------------------------------------------------------------------
    float sx[NUM_SINKS]{}, sy[NUM_SINKS]{}, sz[NUM_SINKS]{}, sr[NUM_SINKS]{};
    float fdir[NUM_SINKS]{}, fphase[NUM_SINKS]{};
    float ex_t[NUM_SINKS]{}, ey_t[NUM_SINKS]{}, ez_t[NUM_SINKS]{};
    float tx_t[NUM_SINKS]{}, ty_t[NUM_SINKS]{}, tz_t[NUM_SINKS]{};
    for (int32_t c = 0; c < NUM_SINKS; ++c) {
        const uint32_t hk = static_cast<uint32_t>(c * 61 + 19);
        const float u   = hash_signed_float_l00_fb(hk, seed32) * 0.78f;
        const float lon = (c & 1) == 0
                        ? (PI_VAL - 0.25f - hash_unit_float_l00_fb(hk + 7U, seed32) * 1.15f)
                        : (-PI_VAL + 0.25f + hash_unit_float_l00_fb(hk + 7U, seed32) * 1.15f);
        const float rxy = std::sqrt(std::max(0.0f, 1.0f - u * u));
        sx[c] = rxy * std::cos(lon);
        sy[c] = u;
        sz[c] = rxy * std::sin(lon);
        sr[c] = 0.225f + hash_unit_float_l00_fb(hk + 13U, seed32) * 0.135f;
        fdir[c]   = hash_signed_float_l00_fb(hk + 23U, seed32) * PI_VAL;
        fphase[c] = hash_unit_float_l00_fb(hk + 31U, seed32) * 6.283f;

        const float rx0 = (std::abs(sy[c]) < 0.85f) ? 0.0f : 1.0f;
        const float ry0 = (std::abs(sy[c]) < 0.85f) ? 1.0f : 0.0f;
        const float ux = ry0 * sz[c], uy = -rx0 * sz[c], uz = rx0 * sy[c] - ry0 * sx[c];
        const float ulen = std::max(1.0e-5f, std::sqrt(ux * ux + uy * uy + uz * uz));
        ex_t[c] = ux / ulen; ey_t[c] = uy / ulen; ez_t[c] = uz / ulen;
        tx_t[c] = sy[c] * ez_t[c] - sz[c] * ey_t[c];
        ty_t[c] = sz[c] * ex_t[c] - sx[c] * ez_t[c];
        tz_t[c] = sx[c] * ey_t[c] - sy[c] * ex_t[c];
    }

    size_t sink_cand = 0U;
    float  k_min = 1.0e9f, k_max = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        if (ws.elevation_m[i] <= 20 || ws.biome_id[i] == sheet.id_pahoehoe_lava_crust_margin) {
            ws.bedrock_m[i] = -1.0e9f;
            continue;
        }
        const float x = ws.nx[i], y = ws.ny[i], z = ws.nz[i];
        const float cal_w  = fbm_noise_3d_l00_fb(y, x, z, 6.8f, 3, seed32 + 211U);
        const float finger = fbm_noise_3d_l00_fb(x, z, y, 12.4f, 2, seed32 + 263U);
        float best_flow = 0.0f;
        for (int32_t c = 0; c < NUM_SINKS; ++c) {
            const float ang = angular_dist_unit_sphere_l00_fb(x, y, z, sx[c], sy[c], sz[c]);
            if (ang < sr[c] * 1.50f) {
                const float dx = x - sx[c], dy = y - sy[c], dz = z - sz[c];
                const float pu = dx * ex_t[c] + dy * ey_t[c] + dz * ez_t[c];
                const float pv = dx * tx_t[c] + dy * ty_t[c] + dz * tz_t[c];
                const float az = std::atan2(pv, pu) + cal_w * 0.42f;
                // 扇状開口 (主方向へ大きく伸び、背後を切り落とした上で複数の溶岩指ローブを形成)
                float da = az - fdir[c];
                while (da > PI_VAL) da -= 2.0f * PI_VAL;
                while (da < -PI_VAL) da += 2.0f * PI_VAL;
                const float fan_gate = std::exp(-(da * da) / (2.0f * 0.96f * 0.96f));
                const float fingers  = 0.62f + 0.26f * std::cos(da * 4.5f + fphase[c]) + 0.12f * std::sin(az * 7.0f - fphase[c]);
                const float R_eff = sr[c] * (0.30f + 0.92f * fan_gate * fingers) * (1.0f + 0.22f * cal_w + 0.12f * finger);
                const float u = ang / std::max(0.025f, R_eff);
                if (u < 1.0f) {
                    const float lobe = 1.0f - smoothstep_l10_p01(0.28f, 1.0f, u);
                    const int32_t flow_z = static_cast<int32_t>(std::round(static_cast<float>(ws.elevation_m[i]) - lobe * 420.0f));
                    ws.elevation_m[i] = static_cast<int16_t>(std::max<int32_t>(35, flow_z));
                    if (lobe > best_flow) best_flow = lobe;
                }
            }
        }
        if (best_flow > 0.05f) {
            ws.bedrock_m[i] = best_flow;
            if (best_flow < k_min) k_min = best_flow;
            if (best_flow > k_max) k_max = best_flow;
            ++sink_cand;
        } else {
            ws.bedrock_m[i] = -1.0e9f;
        }
    }

    if (sink_cand > 0U) {
        const float span = std::max(1.0e-5f, k_max - k_min);
        uint32_t hist[256]{};
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > 0.0f) {
                const float u = std::clamp((ws.bedrock_m[i] - k_min) / span, 0.0f, 1.0f);
                ++hist[std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f))];
            }
        }
        const uint64_t target_k = std::min<uint64_t>(sink_cand, static_cast<uint64_t>(0.025f * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t k_bin = 128U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= target_k) { k_bin = static_cast<uint32_t>(b); break; }
        }
        const float k_cut  = k_min + (static_cast<float>(k_bin) / 256.0f) * span;
        const float k_span = std::max(0.05f, k_max - k_cut);
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] >= k_cut) {
                ws.biome_id[i] = sheet.id_caldera_lava_sinks; // [ID 76]
                const float kn = std::clamp((ws.bedrock_m[i] - k_cut) / k_span, 0.0f, 1.0f);
                ws.volcanic_u8[i] = std::max<uint8_t>(ws.volcanic_u8[i], static_cast<uint8_t>(185.0f + kn * 65.0f));
            }
        }
    }

    // -------------------------------------------------------------------------
    // 3. ID 73 (Obsidian) vs ID 77 (Refractory Highlands) 256分位配分均衡
    // -------------------------------------------------------------------------
    size_t land_73_77 = 0U;
    float  h_min = 1.0e9f, h_max = -1.0e9f;
    for (size_t i = 0; i < total; ++i) {
        if (ws.biome_id[i] == sheet.id_obsidian_vitrophyre_plain ||
            ws.biome_id[i] == sheet.id_condensed_heavy_metal_highlands) {
            // 標高優先 + 昼側灼熱残存高地ボーナス
            const float warm_b = (ws.substellar_mrad[i] < 1350U) ? 750.0f : 0.0f;
            const float sc     = static_cast<float>(ws.elevation_m[i]) + warm_b;
            ws.bedrock_m[i] = sc;
            if (sc < h_min) h_min = sc;
            if (sc > h_max) h_max = sc;
            ++land_73_77;
        } else {
            ws.bedrock_m[i] = -1.0e9f;
        }
    }

    if (land_73_77 > 0U) {
        const float span = std::max(1.0f, h_max - h_min);
        uint32_t hist[256]{};
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > -1.0e8f) {
                const float u = std::clamp((ws.bedrock_m[i] - h_min) / span, 0.0f, 1.0f);
                ++hist[std::min<uint32_t>(255U, static_cast<uint32_t>(u * 255.0f))];
            }
        }
        // ID 77 を全球の ~14.8% (仕様 5..18%) に割り当て、残りを ID 73 (約 24%, 仕様 15..30%) とする
        const uint64_t target_77 = std::min<uint64_t>(land_73_77, static_cast<uint64_t>(0.148f * static_cast<float>(total)));
        uint64_t accum = 0ULL;
        uint32_t h_bin = 190U;
        for (int32_t b = 255; b >= 0; --b) {
            accum += hist[static_cast<uint32_t>(b)];
            if (accum >= target_77) { h_bin = static_cast<uint32_t>(b); break; }
        }
        const float h_cut = h_min + (static_cast<float>(h_bin) / 256.0f) * span;
        for (size_t i = 0; i < total; ++i) {
            if (ws.bedrock_m[i] > -1.0e8f) {
                ws.biome_id[i] = (ws.bedrock_m[i] >= h_cut)
                                     ? sheet.id_condensed_heavy_metal_highlands // [ID 77]
                                     : sheet.id_obsidian_vitrophyre_plain;      // [ID 73]
            }
        }
    }

    // -------------------------------------------------------------------------
    // 4. 6パス 球面論理 孤立スパイク・急峻0m崖抑止 (Spikes == 0, Coast Cliff < 1%)
    // -------------------------------------------------------------------------
    if (ws.scratch_elev_i16 != nullptr) {
        for (int32_t pass = 0; pass < 6; ++pass) {
            for (size_t i = 0; i < total; ++i) ws.scratch_elev_i16[i] = ws.elevation_m[i];
            for (int32_t r = 0; r < ih; ++r) {
                for (int32_t c = 0; c < iw; ++c) {
                    const size_t idx = static_cast<size_t>(r) * iw + c;
                    const int32_t z0 = ws.scratch_elev_i16[idx];
                    int64_t sum = 0;
                    int32_t cnt = 0;
                    int32_t max_nbr = -32768;
                    int32_t min_nbr = 32767;
                    bool crosses_zero = false;
                    for (int32_t d = 0; d < SPHERE_NEIGHBOR_COUNT_L00_FB; ++d) {
                        const int32_t nidx = get_sphere_neighbor_index_l00_fb(c, r, d, iw, ih);
                        if (nidx >= 0) {
                            const int32_t zn = ws.scratch_elev_i16[nidx];
                            sum += zn;
                            ++cnt;
                            if (zn > max_nbr) max_nbr = zn;
                            if (zn < min_nbr) min_nbr = zn;
                            if ((z0 > 0 && zn <= 0) || (z0 <= 0 && zn > 0)) crosses_zero = true;
                        }
                    }
                    if (cnt > 0) {
                        const int32_t mean_z = static_cast<int32_t>(sum / cnt);
                        int32_t clamped_z = std::clamp(z0, min_nbr - 560, max_nbr + 560);
                        if (crosses_zero) {
                            clamped_z = static_cast<int32_t>(std::round(0.45f * static_cast<float>(clamped_z) + 0.55f * static_cast<float>(mean_z)));
                            if (z0 > 0 && clamped_z <= 0) clamped_z = 1;
                            if (z0 <= 0 && clamped_z > 0) clamped_z = -1;
                        }
                        if (clamped_z > mean_z + 650 && clamped_z > max_nbr) {
                            clamped_z = mean_z + 520;
                        } else if (clamped_z < mean_z - 650 && clamped_z < min_nbr) {
                            clamped_z = mean_z - 520;
                        }
                        if (clamped_z == 0) clamped_z = (z0 >= 0) ? 1 : -1;
                        ws.elevation_m[idx] = static_cast<int16_t>(std::clamp(clamped_z, -4200, 4600));
                    }
                }
            }
        }
    }

    solve_planetary_hydrology_dag_meander_l00_fb(
        ws,
        sheet.sea_level_elevation_m,
        42.0f,
        false,
        false,
        10U
    );
    compute_planetary_slope_permille_l00_fb(ws);
}

#endif // FB_S01_L10_P03_MEGA_CHASM_LAVA_CATARACT_HPP
