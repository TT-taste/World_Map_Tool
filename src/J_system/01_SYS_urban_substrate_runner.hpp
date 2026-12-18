// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef J_SYSTEM_01_SYS_URBAN_SUBSTRATE_RUNNER_HPP
#define J_SYSTEM_01_SYS_URBAN_SUBSTRATE_RUNNER_HPP

// ============================================================================
// J_system 表示層向けステート都市配置共通規格統括システム: 01_SYS_urban_substrate_runner
// 仕様書: src/J_system/02_SYS_docs/01_SYS_urban_substrate_runner.md
// 責務:
//   - A_system 〜 I_system と独立した純粋後段システムとして、確定済みの 'UST1'、
//     planet_border_edges.bin、生標高、バイオームを入力に 3 つの FB
//     (01_FB_env_potential_field -> 02_FB_state_urban_spec_builder ->
//      03_FB_urban_substrate_exporter) を順序厳守で直列実行する。
//   - 特定の文明固有ベイクを行わず、表示層 (Godot) が自律的に都市・道路を
//     生成するための共通規格 'USB2' バイナリ (game/) と
//     定量的評価メトリクス＆診断マップ PNG (qa/) を出力する。
// ============================================================================

#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "../ST/06_PUB_natural_borders.hpp"
#include "../ST/07_PUB_state_partition.hpp"
#include "../ST/08_PUB_planet_manifest.hpp"
#include "../ST/09_PUB_urban_substrate.hpp"
#include "FB/01_FB_env_potential_field.hpp"
#include "FB/02_FB_state_urban_spec_builder.hpp"
#include "FB/03_FB_urban_substrate_exporter.hpp"

struct UrbanSubstrateRunnerPathsST {
    std::filesystem::path ust_bin_path;
    std::filesystem::path border_edges_bin_path;
    std::filesystem::path coords_bin_path;
    std::filesystem::path biome_master_bin_path;
    std::filesystem::path output_usb_bin_path;
    std::filesystem::path output_metrics_txt_path;
    std::filesystem::path output_spec_map_png_path;
    const int16_t*        in_memory_elev_m_ptr    = nullptr;
    const uint8_t*        in_memory_biome_raw_ptr = nullptr;
    size_t                in_memory_cell_count    = 0U;
};

// 16天体バイオーム特性に基づく UrbanSubstrateConfigST 標準初期化 (L00 同期)
inline void init_j_system_urban_config_01_sys(
    uint8_t celestial_type,
    uint16_t celestial_num,
    uint16_t map_width,
    uint16_t map_height,
    uint32_t planet_seed,
    uint8_t exotic_flag,
    UrbanSubstrateConfigST& cfg
) noexcept {
    cfg = UrbanSubstrateConfigST{};
    cfg.planet_seed                  = planet_seed;
    cfg.field_width                  = URBAN_FIELD_WIDTH_DEFAULT;
    cfg.field_height                 = URBAN_FIELD_HEIGHT_DEFAULT;
    cfg.diag_img_width               = URBAN_DIAG_IMG_WIDTH_DEFAULT;
    cfg.diag_img_height              = URBAN_DIAG_IMG_HEIGHT_DEFAULT;
    cfg.r_hard_max_px                = 24.0f;
    cfg.hydro_decay_px               = 18.0f;
    cfg.hydro_guide_sample_max_px    = 22.0f;
    cfg.grade_flat_cost              = 1.0f;
    cfg.grade_max_cost               = 25.0f;
    cfg.grade_slope_scale            = 0.36f;
    cfg.grade_elev_scale             = 0.85f;
    cfg.grade_rock_hardness_harsh    = 1.80f;
    cfg.grade_rock_hardness_polar    = 2.60f;
    cfg.grade_rock_hardness_mineral  = 1.40f;
    cfg.grade_cliff_boost            = 6.50f;
    cfg.grade_ridge_boost            = 3.20f;
    cfg.flat_grade_threshold         = 3.50f;
    cfg.elongated_threshold          = 2.20f;
    cfg.max_elongation_clamp         = 20.0f;
    cfg.portal_grade_weight          = 0.015f;
    cfg.radiation_bio_penalty        = 0.45f;
    cfg.radiation_min_bonus          = 0.30f;
    cfg.grid_xy_aspect               = 0.0f; // 0=ST/04 実寸ピッチ比から自動算出

    cfg.map_width                    = map_width;
    cfg.map_height                   = map_height;
    cfg.celestial_num                = celestial_num;
    cfg.sea_level_m                  = (celestial_type == 11U) ? -600 : 0;

    cfg.celestial_type               = celestial_type;
    cfg.exotic_flag                  = (exotic_flag != 0U) ? 1U : 0U;
    cfg.is_gas_giant                 = (celestial_type >= 13U) ? 1U : 0U;
    cfg.has_ocean                    = 0U;
    cfg.flag_export_qa_diagnostics   = 1U;
    cfg.flag_strict_roundtrip        = 1U;
    cfg.flag_enable_readonly_lock    = 1U;

    auto add_oc  = [&](uint8_t b) { set_urban_biome_mask_bit_st09(cfg.ocean_biome_mask_lo, cfg.ocean_biome_mask_hi, b); cfg.has_ocean = 1U; };
    auto add_rim = [&](uint8_t b) { set_urban_biome_mask_bit_st09(cfg.coastal_rim_mask_lo, cfg.coastal_rim_mask_hi, b); };
    auto add_hab = [&](uint8_t b) { set_urban_biome_mask_bit_st09(cfg.habitable_biome_mask_lo, cfg.habitable_biome_mask_hi, b); };
    auto add_min = [&](uint8_t b) { set_urban_biome_mask_bit_st09(cfg.mineral_rich_mask_lo, cfg.mineral_rich_mask_hi, b); };
    auto add_pol = [&](uint8_t b) { set_urban_biome_mask_bit_st09(cfg.polar_ice_mask_lo, cfg.polar_ice_mask_hi, b); };
    auto add_har = [&](uint8_t b) { set_urban_biome_mask_bit_st09(cfg.harsh_biome_mask_lo, cfg.harsh_biome_mask_hi, b); };

    switch (celestial_type) {
        case 1: // Terran
            add_oc(1U); add_oc(2U); add_oc(3U); add_oc(13U);
            add_rim(4U); add_rim(5U); add_rim(6U);
            add_hab(4U); add_hab(5U); add_hab(6U); add_hab(7U); add_hab(8U); add_hab(9U);
            add_har(10U); add_har(11U);
            add_min(10U); add_min(11U); add_min(5U);
            add_pol(12U);
            break;
        case 2: // Hycean
            add_oc(14U); add_oc(15U); add_oc(16U); add_oc(20U);
            add_rim(18U); add_rim(19U);
            add_hab(17U); add_hab(18U); add_hab(19U);
            add_min(17U); add_min(20U);
            break;
        case 3: // Europa
            add_oc(24U);
            add_hab(22U); add_hab(25U); add_hab(26U); add_hab(27U);
            add_har(21U); add_har(23U);
            add_min(23U); add_min(25U); add_min(27U);
            add_pol(21U); add_pol(22U);
            break;
        case 4: // Titan
            add_oc(28U);
            add_rim(29U);
            add_hab(29U); add_hab(30U); add_hab(31U); add_hab(34U);
            add_har(32U); add_har(33U);
            add_min(32U); add_min(33U); add_min(34U);
            break;
        case 5: // Pluto
            add_hab(36U); add_hab(38U); add_hab(40U);
            add_har(35U); add_har(37U); add_har(39U);
            add_min(37U); add_min(39U); add_min(40U);
            add_pol(36U); add_pol(41U);
            break;
        case 6: // Rogue
            add_oc(42U); add_oc(45U);
            add_rim(43U);
            add_hab(43U); add_hab(44U); add_hab(47U);
            add_har(48U);
            add_min(44U); add_min(48U);
            add_pol(46U);
            break;
        case 7: // Martian
            add_hab(51U); add_hab(52U); add_hab(53U); add_hab(54U);
            add_har(49U); add_har(50U);
            add_min(51U); add_min(53U); add_min(54U);
            add_pol(55U); add_pol(56U);
            break;
        case 8: // Mercurian
            add_hab(59U); add_hab(60U); add_hab(61U); add_hab(62U);
            add_har(57U); add_har(58U);
            add_min(58U); add_min(59U); add_min(61U); add_min(62U);
            add_pol(63U);
            break;
        case 9: // Super-Mercurian
            add_hab(66U); add_hab(67U); add_hab(68U); add_hab(70U);
            add_har(64U); add_har(65U); add_har(69U);
            add_min(64U); add_min(65U); add_min(66U); add_min(68U); add_min(69U);
            break;
        case 10: // Lava
            add_oc(71U);
            add_rim(72U);
            add_hab(72U); add_hab(74U); add_hab(75U); add_hab(76U);
            add_har(73U); add_har(77U);
            add_min(71U); add_min(73U); add_min(74U); add_min(76U); add_min(77U);
            break;
        case 11: // Venusian
            add_hab(79U); add_hab(81U); add_hab(82U); add_hab(83U); add_hab(84U);
            add_har(78U); add_har(80U);
            add_min(78U); add_min(80U); add_min(82U); add_min(84U);
            break;
        case 12: // Carbon
            add_oc(88U);
            add_rim(87U);
            add_hab(86U); add_hab(89U); add_hab(90U);
            add_har(85U); add_har(87U); add_har(91U);
            add_min(85U); add_min(86U); add_min(89U); add_min(90U); add_min(91U);
            break;
        default: // Gas / Ice Giants / Chthonian (13..16)
            add_hab(97U); add_hab(99U); add_hab(104U); add_hab(113U); add_hab(120U); add_hab(124U);
            add_min(96U); add_min(98U); add_min(105U); add_min(114U); add_min(119U); add_min(121U);
            add_pol(101U); add_pol(115U); add_pol(125U);
            break;
    }
}

// 自己完結型 'UST1' ローダー (I_system 非依存、ST/07 + ST/08 契約のみ参照)
inline bool jsys_read_ust1_header_01_sys(
    const std::filesystem::path& ust_path,
    UnifiedStateHeaderST& out_hdr
) {
    std::vector<uint8_t> raw;
    if (!jsys_read_all_bytes_03_fb(ust_path, raw) || raw.size() < sizeof(UnifiedStateHeaderST)) {
        return false;
    }
    std::memcpy(&out_hdr, raw.data(), sizeof(UnifiedStateHeaderST));
    return (out_hdr.magic == UNIFIED_STATE_MAGIC_U32 &&
            out_hdr.version == UNIFIED_STATE_VERSION_U8 &&
            out_hdr.codec == UNIFIED_STATE_CODEC_RLE16_U8 &&
            out_hdr.grid_width > 0U && out_hdr.grid_height > 0U &&
            out_hdr.state_count > 0U);
}

inline bool jsys_load_ust1_payload_01_sys(
    const std::filesystem::path& ust_path,
    UnifiedStateHeaderST& out_hdr,
    std::vector<StateRecordST>& out_records,
    std::vector<StateEdgeST>& out_edges,
    std::vector<uint16_t>& out_sector_states
) {
    std::vector<uint8_t> raw;
    if (!jsys_read_all_bytes_03_fb(ust_path, raw) || raw.size() < sizeof(UnifiedStateHeaderST)) {
        return false;
    }
    std::memcpy(&out_hdr, raw.data(), sizeof(UnifiedStateHeaderST));
    if (out_hdr.magic != UNIFIED_STATE_MAGIC_U32 ||
        out_hdr.version != UNIFIED_STATE_VERSION_U8 ||
        out_hdr.codec != UNIFIED_STATE_CODEC_RLE16_U8 ||
        out_hdr.grid_width == 0U || out_hdr.grid_height == 0U ||
        out_hdr.state_count == 0U || out_hdr.rle_pair_count == 0U) {
        return false;
    }
    const size_t hdr_sz = sizeof(UnifiedStateHeaderST);
    const size_t rec_sz = static_cast<size_t>(out_hdr.state_count) * sizeof(StateRecordST);
    const size_t edg_sz = static_cast<size_t>(out_hdr.edge_count) * sizeof(StateEdgeST);
    const size_t rle_sz = static_cast<size_t>(out_hdr.rle_pair_count) * sizeof(UnifiedRleRunST);
    if (raw.size() != hdr_sz + rec_sz + edg_sz + rle_sz) {
        return false;
    }

    out_records.resize(out_hdr.state_count);
    out_edges.resize(out_hdr.edge_count);
    std::vector<UnifiedRleRunST> runs(out_hdr.rle_pair_count);
    if (rec_sz > 0U) std::memcpy(out_records.data(), raw.data() + hdr_sz, rec_sz);
    if (edg_sz > 0U) std::memcpy(out_edges.data(), raw.data() + hdr_sz + rec_sz, edg_sz);
    std::memcpy(runs.data(), raw.data() + hdr_sz + rec_sz + edg_sz, rle_sz);

    const size_t expected_sec = static_cast<size_t>(out_hdr.grid_width) *
                                static_cast<size_t>(out_hdr.grid_height) *
                                static_cast<size_t>(STATE_SECTORS_PER_CELL_U16);
    out_sector_states.clear();
    out_sector_states.reserve(expected_sec);
    for (const UnifiedRleRunST& r : runs) {
        if (r.run_len == 0U || r.state_id >= out_hdr.state_count ||
            out_sector_states.size() + static_cast<size_t>(r.run_len) > expected_sec) {
            return false;
        }
        out_sector_states.insert(out_sector_states.end(), static_cast<size_t>(r.run_len), r.state_id);
    }
    return out_sector_states.size() == expected_sec;
}

inline UrbanSubstrateDiagCode execute_urban_substrate_runner_01_sys(
    const UrbanSubstrateConfigST& cfg,
    const UrbanSubstrateRunnerPathsST& paths,
    UrbanSubstrateMetricsST& out_metrics
) {
    out_metrics = UrbanSubstrateMetricsST{};
    const auto t0 = std::chrono::steady_clock::now();

    if (cfg.map_width == 0U || cfg.map_height == 0U ||
        cfg.field_width == 0U || cfg.field_height == 0U) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_URBAN_INVALID_CONFIG);
        return FAIL_URBAN_INVALID_CONFIG;
    }
    if (paths.ust_bin_path.empty() || paths.border_edges_bin_path.empty() ||
        paths.output_usb_bin_path.empty()) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_URBAN_NULL_PTR);
        return FAIL_URBAN_NULL_PTR;
    }

    // 1. 'UST1' 読み込み・展開
    UnifiedStateHeaderST ust_hdr{};
    std::vector<StateRecordST> records;
    std::vector<StateEdgeST> edges;
    std::vector<uint16_t> sector_states;
    if (!jsys_load_ust1_payload_01_sys(paths.ust_bin_path, ust_hdr, records, edges, sector_states)) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_URBAN_UST_INVALID);
        return FAIL_URBAN_UST_INVALID;
    }
    if (ust_hdr.grid_width != cfg.map_width || ust_hdr.grid_height != cfg.map_height) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_URBAN_INVALID_CONFIG);
        return FAIL_URBAN_INVALID_CONFIG;
    }

    const size_t n_cells = static_cast<size_t>(cfg.map_width) * static_cast<size_t>(cfg.map_height);
    const size_t n_sec   = n_cells * static_cast<size_t>(STATE_SECTORS_PER_CELL_U16);

    // 2. planet_border_edges.bin (6 * W * H Bytes) 読み込み
    std::vector<uint8_t> packed_edges;
    if (!jsys_read_all_bytes_03_fb(paths.border_edges_bin_path, packed_edges) ||
        packed_edges.size() != n_sec) {
        out_metrics.diag_code = static_cast<uint8_t>(FAIL_URBAN_INPUT_READ_ERROR);
        return FAIL_URBAN_INPUT_READ_ERROR;
    }

    // 3. 生標高 (int16) & バイオーム (uint8) の用意 (インメモリ直結 または ファイル読込)
    std::vector<int16_t> elev_m;
    if (paths.in_memory_elev_m_ptr != nullptr && paths.in_memory_cell_count == n_cells) {
        elev_m.assign(paths.in_memory_elev_m_ptr, paths.in_memory_elev_m_ptr + n_cells);
    } else {
        std::vector<uint8_t> raw_coords;
        if (!jsys_read_all_bytes_03_fb(paths.coords_bin_path, raw_coords) ||
            raw_coords.size() != n_cells * sizeof(int16_t)) {
            out_metrics.diag_code = static_cast<uint8_t>(FAIL_URBAN_INPUT_READ_ERROR);
            return FAIL_URBAN_INPUT_READ_ERROR;
        }
        elev_m.resize(n_cells);
        std::memcpy(elev_m.data(), raw_coords.data(), n_cells * sizeof(int16_t));
    }

    std::vector<uint8_t> biome_raw;
    if (paths.in_memory_biome_raw_ptr != nullptr && paths.in_memory_cell_count == n_cells) {
        biome_raw.assign(paths.in_memory_biome_raw_ptr, paths.in_memory_biome_raw_ptr + n_cells);
    } else {
        if (!jsys_read_all_bytes_03_fb(paths.biome_master_bin_path, biome_raw) ||
            biome_raw.size() != n_cells) {
            out_metrics.diag_code = static_cast<uint8_t>(FAIL_URBAN_INPUT_READ_ERROR);
            return FAIL_URBAN_INPUT_READ_ERROR;
        }
    }

    // 4. FB1: 連続 4ch 環境ポテンシャル場の抽出 + Zlib/Deflate 高圧縮 (720x360)
    EnvPotentialFieldDataST env;
    UrbanSubstrateDiagCode rc = execute_env_potential_field_j01_fb(
        cfg, sector_states, records, packed_edges, elev_m, biome_raw, env
    );
    if (rc != PASS_URBAN_SUCCESS) {
        out_metrics.diag_code = static_cast<uint8_t>(rc);
        return rc;
    }

    // 5. FB2: ステート単位都市配置共通規格 (StateUrbanSpecST + StatePortalSpecST) 抽出
    StateUrbanSpecOutputST spec;
    rc = execute_state_urban_spec_builder_j02_fb(
        cfg, records, edges, sector_states, packed_edges, elev_m, env, spec
    );
    if (rc != PASS_URBAN_SUCCESS) {
        out_metrics.diag_code = static_cast<uint8_t>(rc);
        return rc;
    }

    // 6. FB3: 'USB2' 出力 + 往復監査 + QA メトリクス / 診断 PNG
    rc = execute_urban_substrate_exporter_j03_fb(
        cfg,
        ust_hdr.planet_id_dec,
        ust_hdr.state_count,
        paths.output_usb_bin_path,
        paths.output_metrics_txt_path,
        paths.output_spec_map_png_path,
        env,
        spec,
        out_metrics
    );

    const auto t1 = std::chrono::steady_clock::now();
    const auto dt = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
    out_metrics.elapsed_ms = (dt > 0) ? static_cast<uint32_t>(dt) : 0U;
    out_metrics.diag_code  = static_cast<uint8_t>(rc);
    return rc;
}

#endif // J_SYSTEM_01_SYS_URBAN_SUBSTRATE_RUNNER_HPP
