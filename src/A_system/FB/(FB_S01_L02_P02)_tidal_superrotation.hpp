// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef FB_S01_L02_P02_TIDAL_SUPERROTATION_HPP
#define FB_S01_L02_P02_TIDAL_SUPERROTATION_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "(FB_S01_L00_P01)_celestial_history_filter.hpp"

// =============================================================================
// 天体クラス 02 (全球海洋惑星・ハイセアン圏):
//   第2幕 [L02-P02] 潮汐ロック熱収支・超回転ジェットと夜側アイソスタシー氷殻
// 物理条件・判定順 (02_FB_全球海洋惑星.md):
//   1. 恒星直下点 (マップ中央 lat=0, lon=0) と夜側半球の連続熱平衡プロファイル
//   2. 水素濃密大気の赤道東向き超回転ジェットによる明暗境界の非対称シフト
//   3. 湾・半島・フィヨルドを持つ有機的な夜側永久凍結氷殻 [ID 20] と
//      海面 (Z > 0m) 上へ浮上するアイソスタシー氷床ドーム (+40m 〜 +540m) の構築
// =============================================================================

inline float smoothstep_l02_p02(float e0, float e1, float x) noexcept {
    const float span = std::max(1.0e-6f, e1 - e0);
    const float t = std::clamp((x - e0) / span, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline void execute_hycean_tidal_superrotation_s01_l02_p02_fb(
    const HyceanRuleSheetST& sheet,
    CelestialPhysicalFieldViewST& ws
) noexcept {
    const uint32_t seed32 = static_cast<uint32_t>(ws.seed ^ 0x20202020ULL);
    const size_t total = ws.total_cells;

    // 規定夜側臨界角距離 (rad)
    const float base_min_rad = static_cast<float>(sheet.nightside_substellar_min_mrad) * 0.001f;

    for (size_t i = 0; i < total; ++i) {
        const float x = ws.nx[i];
        const float y = ws.ny[i];
        const float z = ws.nz[i];
        const float sub_rad = static_cast<float>(ws.substellar_mrad[i]) * 0.001f;
        const float abs_lat = std::abs(y);

        // 赤道東向き超回転ジェット: 東側 (z > 0) へ暖流・熱気が運ばれ凍結線が外縁側へ後退、
        // 西側 (z < 0) 及び高緯度極域は放射冷却により氷縁が張り出す
        const float jet_band   = std::exp(-(abs_lat * abs_lat) / 0.16f);
        const float east_warm  = (z >= 0.0f) ? (jet_band * 0.14f) : (-jet_band * 0.06f);
        const float polar_cool = smoothstep_l02_p02(0.55f, 0.96f, abs_lat) * 0.22f;

        // 湾入・氷舌・氷縁半島を作る多重スケール 3D 球面ノイズ
        const float bay_macro  = fbm_noise_3d_l00_fb(x, y, z, 2.8f, 3, seed32 + 31U) * 0.18f;
        const float bay_detail = fbm_noise_3d_l00_fb(x, y, z, 7.6f, 2, seed32 + 67U) * 0.065f;

        // s_ice > 0 で夜側永久凍結氷殻領域、s_ice == 0 がカービング氷縁海岸線
        const float s_ice = (sub_rad - east_warm + polar_cool + bay_macro + bay_detail) - base_min_rad;

        // 表層気温 [0..255]: 夜側氷殻内 (< nightside_ice_temp_max) へ向けて滑らかに低温化
        const float therm_cos = std::max(0.0f, std::cos(std::min(3.14159f, sub_rad * 0.72f)));
        const float eddy_n    = fbm_noise_3d_l00_fb(x, y, z, 4.2f, 2, seed32 + 97U) * 14.0f;
        float base_temp = 205.0f * therm_cos + 28.0f + east_warm * 140.0f - polar_cool * 65.0f + eddy_n;
        if (s_ice > 0.0f) {
            const float chill_w = smoothstep_l02_p02(0.0f, 0.16f, s_ice);
            const float ice_t   = std::max(6.0f, static_cast<float>(sheet.nightside_ice_temp_max) * (0.62f - 0.45f * chill_w));
            base_temp = base_temp + (ice_t - base_temp) * smoothstep_l02_p02(0.0f, 0.06f, s_ice);
        }
        ws.temperature_u8[i] = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(std::lround(base_temp)), 0, 255));
        ws.moisture_u8[i]    = (s_ice > 0.0f) ? 235U : 250U;

        // アイソスタシー浮力氷床の立ち上げ:
        // 幅広の緩傾斜氷河モレーン (-0.28..-0.025 rad) -> -28m浅水氷棚段 -> 多段氷床 (+85..+2,150m)
        if (s_ice > -0.28f) {
            const float shelf_undulation = fbm_noise_3d_l00_fb(x, y, z, 6.4f, 3, seed32 + 131U);
            const float macro_fold       = fbm_noise_3d_l00_fb(x, y, z, 3.0f, 2, seed32 + 149U);
            const float ridge_glacier    = 1.0f - std::abs(fbm_noise_3d_l00_fb(x, y, z, 4.6f, 2, seed32 + 163U));
            const float valley_raw       = 1.0f - std::abs(fbm_noise_3d_l00_fb(x * 0.55f, y * 1.85f, z * 0.55f, 3.8f, 3, seed32 + 193U));

            // 階段状氷棚段丘 (+85m 棚氷 -> +480m -> +1,050m -> +1,650m -> +2,150m 氷床ドーム)
            const float s_warped = s_ice + macro_fold * 0.032f;
            const float tier1    = smoothstep_l02_p02(0.060f, 0.140f, s_warped) * 390.0f;
            const float tier2    = smoothstep_l02_p02(0.185f, 0.275f, s_warped) * 560.0f;
            const float tier3    = smoothstep_l02_p02(0.335f, 0.435f, s_warped) * 600.0f;
            const float s_in     = smoothstep_l02_p02(0.020f, 0.58f, s_ice);
            const float ew_val   = smoothstep_l02_p02(0.62f, 0.90f, valley_raw) * smoothstep_l02_p02(0.04f, 0.18f, s_ice);
            const float valley_cut = ew_val * (220.0f + 200.0f * s_in);

            const float ice_dome_z = 85.0f + s_in * 420.0f + tier1 + tier2 + tier3
                                   + shelf_undulation * 125.0f + (ridge_glacier - 0.45f) * 240.0f
                                   - valley_cut;
            const float sea_z = static_cast<float>(ws.elevation_m[i]);

            // 海中エプロン [-0.28..-0.025] で -28m 棚上に乗せた後、[-0.004..+0.095] で緩やか浮上
            const float apron_t = smoothstep_l02_p02(-0.28f, -0.025f, s_ice);
            const float dome_t  = smoothstep_l02_p02(-0.004f, +0.095f, s_ice);
            float blended_z = sea_z + (-28.0f - sea_z) * apron_t;
            blended_z = blended_z + (ice_dome_z - blended_z) * dome_t;

            int32_t zi = static_cast<int32_t>(std::lround(blended_z));
            if (zi == sheet.sea_level_elevation_m) {
                zi = (s_ice >= 0.0f) ? sheet.zero_offset_elevation_m : -4;
            }
            ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(zi, -10000, 2400));

            if (zi > sheet.sea_level_elevation_m && s_ice >= -0.012f && ws.temperature_u8[i] <= sheet.nightside_ice_temp_max) {
                ws.biome_id[i]       = sheet.id_nightside_glaciated_shell; // [ID 20] 夜側永久凍結氷殻
                ws.sublimation_u8[i] = 0U;
            }
        }

        // 氷縁から分離した大小の卓状流氷・漂流氷山群 (高緯度滑らかフェード + -24m 浅水キール襟)
        if (s_ice > -0.26f && s_ice < -0.018f) {
            const float lat_env = 1.0f - smoothstep_l02_p02(0.82f, 0.95f, abs_lat);
            const float bw_x = fbm_noise_3d_l00_fb(x, y, z, 4.2f, 2, seed32 + 211U) * 0.09f;
            const float bw_y = fbm_noise_3d_l00_fb(y, z, x, 4.2f, 2, seed32 + 223U) * 0.09f;
            const float floe_macro  = fbm_noise_3d_l00_fb(x + bw_x, y + bw_y, z, 8.2f, 2, seed32 + 229U);
            const float floe_detail = fbm_noise_3d_l00_fb(x, y, z, 12.5f, 2, seed32 + 257U);

            const float margin_env = lat_env * smoothstep_l02_p02(-0.26f, -0.11f, s_ice) *
                                     (1.0f - smoothstep_l02_p02(-0.048f, -0.018f, s_ice));
            const float floe_val   = 0.78f * floe_macro + 0.22f * floe_detail + 0.42f * margin_env - 0.14f;
            if (floe_val > -0.22f && lat_env > 0.005f) {
                const float sea_z   = static_cast<float>(ws.elevation_m[i]);
                const float skirt_t = smoothstep_l02_p02(-0.22f, 0.36f, floe_val) * lat_env;
                const float berg_t  = smoothstep_l02_p02(0.42f, 0.58f, floe_val) * lat_env;
                const float table_z = 24.0f + smoothstep_l02_p02(0.45f, 0.85f, floe_val) * 92.0f;

                float berg_z = sea_z + (-24.0f - sea_z) * skirt_t;
                berg_z = berg_z + (table_z - berg_z) * berg_t;

                if (berg_z > sea_z) {
                    int32_t zi = static_cast<int32_t>(std::lround(berg_z));
                    if (zi == sheet.sea_level_elevation_m) {
                        zi = (berg_t > 0.25f) ? sheet.zero_offset_elevation_m : -4;
                    }
                    ws.elevation_m[i] = static_cast<int16_t>(std::clamp<int32_t>(zi, -10000, 320));
                    if (zi > sheet.sea_level_elevation_m) {
                        ws.biome_id[i]       = sheet.id_nightside_glaciated_shell; // [ID 20] 流氷・氷山
                        ws.sublimation_u8[i] = 0U;
                    }
                }
            }
        }
    }
}

#endif // FB_S01_L02_P02_TIDAL_SUPERROTATION_HPP
