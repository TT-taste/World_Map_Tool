// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef U_SYSTEM_FB_04_FB_UNIQUE_USB2_BRIDGE_HPP
#define U_SYSTEM_FB_04_FB_UNIQUE_USB2_BRIDGE_HPP

// ============================================================================
// U_system 機能ブロック: 04_FB_unique_usb2_bridge
// 仕様書: src/U_system/01_FB_docs/04_FB_unique_usb2_bridge.md
// 責務:
//   - F_system / J_system を一切編集せず、公開ヘッダ呼び出しによって
//     固有天体の 'UST1' / 'USB2' (StateUrbanSpecST, StatePortalSpecST, 4ch環境場)
//     および ID 指定アンカー/架橋/運河オーバーライド ('UAO1') を出力・往復検証する。
// ============================================================================

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <vector>

#include "../../F_system/FB/01_FB_natural_border_extractor.hpp"
#include "../../J_system/01_SYS_urban_substrate_runner.hpp"
#include "../../ST/06_PUB_natural_borders.hpp"
#include "../../ST/07_PUB_state_partition.hpp"
#include "../../ST/08_PUB_planet_manifest.hpp"
#include "../../ST/09_PUB_urban_substrate.hpp"
#include "../../ST/10_PUB_unique_celestial.hpp"

struct UniqueUsb2PathsST {
    std::filesystem::path output_ust_bin_path;
    std::filesystem::path output_border_bin_path;
    std::filesystem::path output_usb_bin_path;
    std::filesystem::path output_metrics_txt_path;
    std::filesystem::path output_spec_map_png_path;
    std::filesystem::path output_overrides_bin_path;
    std::filesystem::path output_portal_csv_path;
};

struct UniqueAnchorOverrideHeaderST {
    uint32_t magic;       // "UAO1" (0x314F4155)
    uint32_t version;     // 1
    uint32_t planet_id;
    uint32_t count;
};
static_assert(sizeof(UniqueAnchorOverrideHeaderST) == 16, "UniqueAnchorOverrideHeaderST must be strictly 16 bytes");

inline void usys_init_border_config_04_fb(
    const UniqueCelestialConfigST& cfg,
    NaturalBorderConfigST& bcfg
) noexcept {
    bcfg = NaturalBorderConfigST{};
    bcfg.map_width      = cfg.map_width;
    bcfg.map_height     = cfg.map_height;
    bcfg.celestial_type = cfg.celestial_type;

    bcfg.valley_msf_opp_wall_weight  = 0.5f;
    bcfg.escarpment_back_slope_ratio = 0.40f;
    bcfg.major_river_min_accum       = 25U;
    bcfg.ridge_min_basin_cells       = 100U;
    bcfg.ridge_outlet_mode_max_sinks = 3U;
    bcfg.bottleneck_min_half_cells   = 50U;

    bcfg.valley_min_drop_m          = 500;
    bcfg.valley_opp_wall_min_m      = 50;
    bcfg.valley_tpi1_max_m          = -80;
    bcfg.valley_tpi2_max_m          = -150;
    bcfg.valley_min_cluster_cells   = 4U;
    bcfg.escarpment_min_drop_m      = 500;
    bcfg.escarpment_tpi1_shoulder_m = 40;
    bcfg.escarpment_tpi1_foot_m     = -40;
    bcfg.ridge_opp_drop_min_m       = 50;
    bcfg.ridge_tpi1_min_m           = 40;
    bcfg.ridge_min_elev_m           = 400;
    bcfg.sea_level_m                = cfg.sea_level_m;

    bcfg.major_river_min_strahler    = 3U;
    bcfg.valley_whisker_max_len      = 2U;
    bcfg.flag_enable_major_river     = 1U;
    bcfg.flag_enable_deep_valley     = 1U;
    bcfg.flag_enable_escarpment      = 1U;
    bcfg.flag_enable_ridge           = 1U;
    bcfg.flag_enable_bottleneck      = 1U;
    bcfg.flag_enable_readonly_lock   = 0U;
    bcfg.flag_compute_sector_metrics = 1U;
    bcfg.flag_has_rivers             = 1U;

    auto add_ocean = [&](uint8_t b) {
        set_biome_mask_bit_st06(bcfg.ocean_biome_mask_lo, bcfg.ocean_biome_mask_hi, b);
        set_biome_mask_bit_st06(bcfg.valley_exclude_mask_lo, bcfg.valley_exclude_mask_hi, b);
        set_biome_mask_bit_st06(bcfg.sink_biome_mask_lo, bcfg.sink_biome_mask_hi, b);
    };
    auto add_vex = [&](uint8_t b) {
        set_biome_mask_bit_st06(bcfg.valley_exclude_mask_lo, bcfg.valley_exclude_mask_hi, b);
    };
    auto add_areal = [&](uint8_t b) {
        set_biome_mask_bit_st06(bcfg.ridge_biome_mask_lo, bcfg.ridge_biome_mask_hi, b);
        set_biome_mask_bit_st06(bcfg.bottleneck_biome_mask_lo, bcfg.bottleneck_biome_mask_hi, b);
    };

    if (cfg.celestial_type == 1U) {
        add_ocean(1U); add_ocean(2U); add_ocean(3U); add_ocean(13U);
        add_vex(5U); add_vex(6U); add_vex(11U); add_vex(12U);
        set_biome_mask_bit_st06(bcfg.ridge_biome_mask_lo, bcfg.ridge_biome_mask_hi, 4U);
        add_areal(7U); add_areal(8U); add_areal(9U); add_areal(10U);
    }
}

inline UniqueCelestialDiagCode execute_unique_usb2_bridge_04_fb(
    const UniqueCelestialConfigST& cfg,
    const UniqueUsb2PathsST& usb_paths,
    UniqueCelestialWorkspaceST& ws,
    UniqueCelestialMetricsST& io_metrics
) {
    if (cfg.export_usb2 == 0U) {
        io_metrics.diag_code = PASS_UNIQUE_SUCCESS;
        return PASS_UNIQUE_SUCCESS;
    }

    if (cfg.use_fixed_states == 0U || io_metrics.fixed_state_count == 0U ||
        ws.elev_m == nullptr || ws.biome_id == nullptr || ws.river_edges == nullptr ||
        ws.compiled_sector_states == nullptr || ws.compiled_state_records == nullptr ||
        ws.compiled_state_edges == nullptr || usb_paths.output_usb_bin_path.empty()) {
        io_metrics.diag_code = FAIL_UNIQUE_USB2_ERROR;
        return FAIL_UNIQUE_USB2_ERROR;
    }

    const uint32_t W = static_cast<uint32_t>(cfg.map_width);
    const uint32_t H = static_cast<uint32_t>(cfg.map_height);
    const size_t n_cells = static_cast<size_t>(W) * static_cast<size_t>(H);
    const size_t n_sec   = n_cells * static_cast<size_t>(STATE_SECTORS_PER_CELL_U16);
    const uint32_t M     = io_metrics.fixed_state_count;
    const uint32_t E     = io_metrics.fixed_edge_count;

    // -------------------------------------------------------------------------
    // 1. F_system 自然境界エッジ 6*W*H 抽出 (インメモリ直接渡)
    // -------------------------------------------------------------------------
    NaturalBorderConfigST bcfg{};
    usys_init_border_config_04_fb(cfg, bcfg);
    NaturalBorderInputViewST b_view{};
    b_view.biome_raw   = ws.biome_id;
    b_view.elevation_m = ws.elev_m;
    b_view.river_mask  = ws.river_edges;
    b_view.cell_count  = n_cells;

    std::vector<uint8_t> packed_edges;
    std::vector<int32_t> nbr_tbl;
    std::vector<int32_t> opp_tbl;
    NaturalBorderMetricsST b_metrics{};
    const BorderPipelineDiagCode b_rc = execute_natural_border_extractor_f01_fb(
        bcfg, b_view, packed_edges, nbr_tbl, opp_tbl, b_metrics
    );
    if (b_rc != PASS_BORDER_SUCCESS || packed_edges.size() != n_sec) {
        io_metrics.diag_code = FAIL_UNIQUE_USB2_ERROR;
        return FAIL_UNIQUE_USB2_ERROR;
    }
    if (!usb_paths.output_border_bin_path.empty()) {
        bool ro_dummy = false;
        if (!jsys_write_bytes_ro_03_fb(usb_paths.output_border_bin_path, packed_edges.data(), packed_edges.size(), false, ro_dummy)) {
            io_metrics.diag_code = FAIL_UNIQUE_USB2_ERROR;
            return FAIL_UNIQUE_USB2_ERROR;
        }
    }

    // -------------------------------------------------------------------------
    // 2. 'UST1' ベクタ構築 & 任意出力
    // -------------------------------------------------------------------------
    const StateRecordST* raw_recs = static_cast<const StateRecordST*>(ws.compiled_state_records);
    const StateEdgeST*   raw_edgs = static_cast<const StateEdgeST*>(ws.compiled_state_edges);
    std::vector<StateRecordST> records(raw_recs, raw_recs + M);
    std::vector<StateEdgeST>   edges(raw_edgs, raw_edgs + E);
    std::vector<uint16_t>      sector_states(ws.compiled_sector_states, ws.compiled_sector_states + n_sec);
    std::vector<int16_t>       elev_vec(ws.elev_m, ws.elev_m + n_cells);
    std::vector<uint8_t>       biome_vec(ws.biome_id, ws.biome_id + n_cells);

    const uint64_t pid64 = static_cast<uint64_t>(cfg.planet_id != 0U
        ? cfg.planet_id
        : compute_planet_id_st07(cfg.celestial_type, cfg.planet_seed, cfg.exotic_flag));

    if (!usb_paths.output_ust_bin_path.empty()) {
        std::vector<UnifiedRleRunST> runs;
        runs.reserve(n_sec / 6U);
        size_t i = 0U;
        while (i < n_sec) {
            const uint16_t sid = sector_states[i];
            size_t run = 1U;
            while (i + run < n_sec && sector_states[i + run] == sid && run < UST_MAX_RLE_RUN_U32) {
                ++run;
            }
            runs.push_back(UnifiedRleRunST{static_cast<uint16_t>(run), sid});
            i += run;
        }
        UnifiedStateHeaderST ust_hdr{};
        ust_hdr.planet_id_dec  = pid64;
        ust_hdr.magic          = UNIFIED_STATE_MAGIC_U32;
        ust_hdr.planet_seed    = cfg.planet_seed;
        ust_hdr.rle_pair_count = static_cast<uint32_t>(runs.size());
        ust_hdr.grid_width     = cfg.map_width;
        ust_hdr.grid_height    = cfg.map_height;
        ust_hdr.state_count    = static_cast<uint16_t>(M);
        ust_hdr.edge_count     = static_cast<uint16_t>(E);
        ust_hdr.version        = UNIFIED_STATE_VERSION_U8;
        ust_hdr.codec          = UNIFIED_STATE_CODEC_RLE16_U8;
        ust_hdr.celestial_type = cfg.celestial_type;
        ust_hdr.flags          = UST_FLAG_AUDIT_PASSED | ((io_metrics.sea_cells > 0U) ? UST_FLAG_HAS_OCEAN : 0U);

        const size_t hsz = sizeof(UnifiedStateHeaderST);
        const size_t rsz = records.size() * sizeof(StateRecordST);
        const size_t esz = edges.size() * sizeof(StateEdgeST);
        const size_t lsz = runs.size() * sizeof(UnifiedRleRunST);
        std::vector<uint8_t> ust_buf(hsz + rsz + esz + lsz);
        std::memcpy(ust_buf.data(), &ust_hdr, hsz);
        if (rsz > 0U) std::memcpy(ust_buf.data() + hsz, records.data(), rsz);
        if (esz > 0U) std::memcpy(ust_buf.data() + hsz + rsz, edges.data(), esz);
        if (lsz > 0U) std::memcpy(ust_buf.data() + hsz + rsz + esz, runs.data(), lsz);
        bool ro_dummy = false;
        if (!jsys_write_bytes_ro_03_fb(usb_paths.output_ust_bin_path, ust_buf.data(), ust_buf.size(), false, ro_dummy)) {
            io_metrics.diag_code = FAIL_UNIQUE_USB2_ERROR;
            return FAIL_UNIQUE_USB2_ERROR;
        }
    }

    // -------------------------------------------------------------------------
    // 3. J_system FB1 (720x360x4ch) + FB2 (StateUrbanSpecST + StatePortalSpecST)
    // -------------------------------------------------------------------------
    UrbanSubstrateConfigST jcfg{};
    init_j_system_urban_config_01_sys(
        cfg.celestial_type, cfg.celestial_num, cfg.map_width, cfg.map_height,
        cfg.planet_seed, cfg.exotic_flag, jcfg
    );
    jcfg.flag_enable_readonly_lock  = 0U; // 試作サイクル上書き許容 (strict roundtrip は常時 1)
    jcfg.flag_strict_roundtrip      = 1U;
    jcfg.flag_export_qa_diagnostics = (!usb_paths.output_metrics_txt_path.empty() || !usb_paths.output_spec_map_png_path.empty()) ? 1U : 0U;

    EnvPotentialFieldDataST env{};
    UrbanSubstrateDiagCode jrc = execute_env_potential_field_j01_fb(
        jcfg, sector_states, records, packed_edges, elev_vec, biome_vec, env
    );
    if (jrc != PASS_URBAN_SUCCESS) {
        io_metrics.diag_code = FAIL_UNIQUE_USB2_ERROR;
        return FAIL_UNIQUE_USB2_ERROR;
    }

    StateUrbanSpecOutputST spec{};
    jrc = execute_state_urban_spec_builder_j02_fb(
        jcfg, records, edges, sector_states, packed_edges, elev_vec, env, spec
    );
    if (jrc != PASS_URBAN_SUCCESS) {
        io_metrics.diag_code = FAIL_UNIQUE_USB2_ERROR;
        return FAIL_UNIQUE_USB2_ERROR;
    }

    // -------------------------------------------------------------------------
    // 4. ID 指定アンカー・架橋・運河オーバーライド適用 ('USB2' 確定前反映)
    // -------------------------------------------------------------------------
    uint32_t overrides_applied = 0U;
    std::vector<uint8_t>  portal_ov_kind(E, 0U);
    std::vector<uint16_t> portal_ov_preset(E, 0U);

    if (cfg.apply_anchor_overrides != 0U && cfg.anchor_override_count > 0U && ws.anchors != nullptr) {
        for (uint32_t ai = 0U; ai < cfg.anchor_override_count; ++ai) {
            UniqueAnchorOverrideST& a = ws.anchors[ai];
            if (a.is_validated == 0U) {
                continue;
            }
            if (a.target_kind == UNIQUE_ANCHOR_STATE && a.target_state_id < spec.state_specs.size()) {
                StateUrbanSpecST& sp = spec.state_specs[a.target_state_id];
                sp.pole_u = a.target_u;
                sp.pole_v = a.target_v;
                if (a.col < cfg.map_width && a.row < cfg.map_height) {
                    const size_t cu = static_cast<size_t>(a.row) * static_cast<size_t>(W) + static_cast<size_t>(a.col);
                    sp.base_elevation_m = ws.elev_m[cu];
                }
                ++overrides_applied;
            } else if (a.target_kind == UNIQUE_ANCHOR_PORTAL) {
                uint32_t matched_idx = UINT32_MAX;
                const uint16_t pair_a = static_cast<uint16_t>((a.custom_param >> 16U) & 0xFFFFU);
                const uint16_t pair_b = static_cast<uint16_t>(a.custom_param & 0xFFFFU);
                if (pair_a != pair_b) {
                    const uint16_t sa = std::min(pair_a, pair_b);
                    const uint16_t sb = std::max(pair_a, pair_b);
                    for (uint32_t ei = 0U; ei < spec.portal_specs.size(); ++ei) {
                        if (spec.portal_specs[ei].state_a == sa && spec.portal_specs[ei].state_b == sb) {
                            matched_idx = ei;
                            break;
                        }
                    }
                }
                if (matched_idx == UINT32_MAX && a.target_portal_id < spec.portal_specs.size()) {
                    matched_idx = static_cast<uint32_t>(a.target_portal_id);
                }
                if (matched_idx < spec.portal_specs.size()) {
                    a.target_portal_id = static_cast<uint16_t>(matched_idx);
                    StatePortalSpecST& ps = spec.portal_specs[matched_idx];
                    ps.gate_u = a.target_u;
                    ps.gate_v = a.target_v;
                    if (a.structure_kind == UNIQUE_STRUCT_STRAIT_BRIDGE) {
                        ps.portal_kind = static_cast<uint8_t>(UrbanPortalKind::RIVER_CROSSING);
                        ps.flags |= (URBAN_PORTAL_FLAG_PASSABLE | URBAN_PORTAL_FLAG_NEEDS_BRIDGE | URBAN_PORTAL_FLAG_NAVAL);
                    } else if (a.structure_kind == UNIQUE_STRUCT_CANAL_LOCK) {
                        ps.portal_kind = static_cast<uint8_t>(UrbanPortalKind::COASTAL_PORT);
                        ps.flags |= (URBAN_PORTAL_FLAG_PASSABLE | URBAN_PORTAL_FLAG_NAVAL);
                    }
                    portal_ov_kind[matched_idx]   = a.structure_kind;
                    portal_ov_preset[matched_idx] = a.urban_preset_id;
                    ++overrides_applied;
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 5. J_system FB3 による 'USB2' 出力 & 100% Read-Back 往復一致検証
    // -------------------------------------------------------------------------
    UrbanSubstrateMetricsST j_metrics{};
    jrc = execute_urban_substrate_exporter_j03_fb(
        jcfg, pid64, static_cast<uint16_t>(M),
        usb_paths.output_usb_bin_path,
        usb_paths.output_metrics_txt_path,
        usb_paths.output_spec_map_png_path,
        env, spec, j_metrics
    );
    if (jrc != PASS_URBAN_SUCCESS || j_metrics.roundtrip_ok == 0U) {
        io_metrics.diag_code = FAIL_UNIQUE_USB2_ERROR;
        return FAIL_UNIQUE_USB2_ERROR;
    }

    io_metrics.usb2_bin_bytes         = j_metrics.usb_bin_bytes;
    io_metrics.usb2_field_bytes       = j_metrics.compressed_field_bytes;
    io_metrics.usb2_state_count       = j_metrics.state_count;
    io_metrics.usb2_portal_count      = j_metrics.portal_count;
    io_metrics.usb2_overrides_applied = overrides_applied;
    io_metrics.usb2_exported          = 1U;
    io_metrics.usb2_roundtrip_ok      = j_metrics.roundtrip_ok;

    // -------------------------------------------------------------------------
    // 6. 'UAO1' オーバーライド副バイナリ & ポータル台帳 CSV 出力
    // -------------------------------------------------------------------------
    if (!usb_paths.output_overrides_bin_path.empty()) {
        UniqueAnchorOverrideHeaderST ohdr{};
        ohdr.magic     = UNIQUE_ANCHOR_MAGIC_U32;
        ohdr.version   = 1U;
        ohdr.planet_id = static_cast<uint32_t>(pid64);
        ohdr.count     = (cfg.apply_anchor_overrides != 0U && ws.anchors != nullptr) ? cfg.anchor_override_count : 0U;

        const size_t osz = static_cast<size_t>(ohdr.count) * sizeof(UniqueAnchorOverrideST);
        std::vector<uint8_t> obuf(sizeof(ohdr) + osz);
        std::memcpy(obuf.data(), &ohdr, sizeof(ohdr));
        if (osz > 0U) {
            std::memcpy(obuf.data() + sizeof(ohdr), ws.anchors, osz);
        }
        bool ro_dummy = false;
        if (!jsys_write_bytes_ro_03_fb(usb_paths.output_overrides_bin_path, obuf.data(), obuf.size(), false, ro_dummy)) {
            io_metrics.diag_code = FAIL_UNIQUE_USB2_ERROR;
            return FAIL_UNIQUE_USB2_ERROR;
        }
    }

    if (!usb_paths.output_portal_csv_path.empty()) {
        std::error_code ec;
        if (!usb_paths.output_portal_csv_path.parent_path().empty()) {
            std::filesystem::create_directories(usb_paths.output_portal_csv_path.parent_path(), ec);
        }
        std::ofstream pofs(usb_paths.output_portal_csv_path, std::ios::out | std::ios::trunc);
        if (!pofs.is_open()) {
            io_metrics.diag_code = FAIL_UNIQUE_USB2_ERROR;
            return FAIL_UNIQUE_USB2_ERROR;
        }
        pofs << "portal_id,state_a,state_b,portal_kind,flags,gate_u,gate_v,override_kind,urban_preset_id\n";
        for (uint32_t ei = 0U; ei < spec.portal_specs.size(); ++ei) {
            const StatePortalSpecST& ps = spec.portal_specs[ei];
            char lbuf[256]{};
            std::snprintf(
                lbuf, sizeof(lbuf),
                "%u,%u,%u,%u,0x%04X,%.6f,%.6f,%u,%u\n",
                static_cast<unsigned>(ei),
                static_cast<unsigned>(ps.state_a),
                static_cast<unsigned>(ps.state_b),
                static_cast<unsigned>(ps.portal_kind),
                static_cast<unsigned>(ps.flags),
                ps.gate_u, ps.gate_v,
                static_cast<unsigned>(portal_ov_kind[ei]),
                static_cast<unsigned>(portal_ov_preset[ei])
            );
            pofs << lbuf;
        }
    }

    io_metrics.diag_code = PASS_UNIQUE_SUCCESS;
    return PASS_UNIQUE_SUCCESS;
}

#endif // U_SYSTEM_FB_04_FB_UNIQUE_USB2_BRIDGE_HPP
