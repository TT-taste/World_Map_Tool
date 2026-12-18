// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef D_SYSTEM_04_FB_STATE_EVAL_ANALYZER_HPP
#define D_SYSTEM_04_FB_STATE_EVAL_ANALYZER_HPP

// ============================================================================
// D_system ステート定量評価＆多角診断画像生成ブロック: 04_FB_state_eval_analyzer
// 責務:
//   - 確定済み G_system / F_system の Read-Only アーカイブバイナリ
//     (*_sector_states.bin / *_state_graph.bin / *_planet_border_edges.bin)
//     を無破壊ロードし、7評価軸で定量解析を実行する
//   - 4種類の高精細診断 PNG (品質ヒートマップ / HoI4戦略グラフ / 球面実面積歪み /
//     2x2 局所拡大監査) を純粋 C++23 で生成する
// ============================================================================

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <numbers>
#include <numeric>
#include <queue>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "../ST/04_PUB_output_geometry.hpp"
#include "../ST/06_PUB_natural_borders.hpp"
#include "../ST/07_PUB_state_partition.hpp"
#include "../F_system/FB/01_FB_natural_border_extractor.hpp"
#include "../G_system/FB/03_FB_state_map_renderer.hpp"

// ----------------------------------------------------------------------------
// 1. 評価定数・天体メタデータ
// ----------------------------------------------------------------------------
struct StateEvalThresholdsST {
    double   equator_lat_deg_max          = 30.0;
    double   polar_lat_deg_min            = 60.0;
    double   sph_min_cos_weight           = 0.02;
    double   tiny_land_cells_max          = 10.0;
    double   huge_land_cells_min          = 120.0;
    double   tiny_sea_cells_max           = 15.0;
    double   huge_sea_cells_min           = 450.0;
    double   slender_core_ratio_max       = 0.15;
    double   slender_min_cells            = 4.0;
    double   low_compact_thresh           = 0.45;
    double   low_compact_min_cells        = 6.0;
    double   high_aspect_thresh           = 4.0;
    double   warn_polar_distortion_ratio  = 2.5;
    double   warn_slender_ratio           = 0.05;
    double   warn_high_aspect_ratio       = 0.05;
    double   warn_low_intact_ratio        = 0.10;
    uint16_t low_intact_hex_max           = 3U;
    uint16_t full_img_width               = 1800U;
    uint16_t full_img_height              = 525U;
    uint16_t zoom_tile_width              = 600U;
    uint16_t zoom_tile_height             = 450U;
    double   zoom_window_cols             = 40.0;
};

struct EvalCelestialMetaST {
    uint8_t     type_id;
    const char* dir_name;
    const char* display_name;
};

inline constexpr EvalCelestialMetaST D_EVAL_CELESTIAL_CATALOG[16] = {
    {  1U, "Terran",           "Terran" },
    {  2U, "Hycean",           "Hycean" },
    {  3U, "Europa",           "Europa" },
    {  4U, "Titan",            "Titan" },
    {  5U, "Pluto",            "Pluto" },
    {  6U, "Rogue",            "Rogue" },
    {  7U, "Martian",          "Martian" },
    {  8U, "Mercurian",        "Mercurian" },
    {  9U, "Super-Mercurian",  "Super-Mercurian" },
    { 10U, "Lava",             "Lava" },
    { 11U, "Venusian",         "Venusian" },
    { 12U, "Carbon",           "Carbon" },
    { 13U, "Jovian",           "Jovian" },
    { 14U, "Ultra-Hot_Jovian", "Ultra-Hot Jovian" },
    { 15U, "Uranian",          "Uranian" },
    { 16U, "Chthonian",        "Chthonian" }
};

inline const EvalCelestialMetaST* dsys_find_eval_celestial_04_fb(uint8_t tid) noexcept {
    if (tid < 1U || tid > 16U) return nullptr;
    return &D_EVAL_CELESTIAL_CATALOG[tid - 1U];
}

// ----------------------------------------------------------------------------
// 2. 評価データ構造体
// ----------------------------------------------------------------------------
struct PlanetLoadedArchiveEvalST {
    std::filesystem::path   planet_dir;
    std::string             folder_label;
    SectorStatesHeaderST    sec_hdr{};
    StateGraphHeaderST      grp_hdr{};
    std::vector<uint16_t>   sector_states;
    std::vector<StateRecordST> records;
    std::vector<StateEdgeST>   edges;
    std::vector<uint8_t>    packed_edges;
    std::vector<int32_t>    nbr_tbl;
    std::vector<int32_t>    opp_tbl;
    std::vector<double>     cell_xyz;
};

struct StateShapeMetricsEvalST {
    uint16_t state_id            = 0U;
    double   area_cells          = 0.0;
    double   sph_area_eq_cells   = 0.0;
    double   centroid_lat_deg    = 0.0;
    double   core_ratio          = 0.0;
    double   compactness         = 0.0;
    double   aspect_ratio        = 1.0;
    double   perimeter_sides     = 0.0;
    double   rep_dist_deg        = 0.0;
    double   max_span_deg        = 0.0;
    uint32_t unique_cell_count   = 0U;
    uint32_t island_comp_count   = 0U;
    uint16_t intact_hex_count    = 0U;
    uint16_t split_hex_count     = 0U;
    uint16_t adj_degree          = 0U;
    uint16_t land_adj_degree     = 0U;
    uint16_t land_pass_degree    = 0U;
    int32_t  rep_col             = 0;
    int32_t  rep_row             = 0;
    uint8_t  dominant_biome      = 0U;
    uint8_t  domain_flags        = 0U;
    uint8_t  urban_tier_hint     = 0U;
    bool     is_ocean            = false;
    bool     is_coastal_sea      = false;
    bool     is_slender          = false;
    bool     is_low_compact      = false;
    bool     is_high_aspect      = false;
    bool     is_cliff_locked     = false;
    bool     is_polar_only       = false;
};

struct AreaDistStatsEvalST {
    uint32_t count = 0U;
    double   min_v = 0.0;
    double   p10_v = 0.0;
    double   med_v = 0.0;
    double   p90_v = 0.0;
    double   max_v = 0.0;
    double   avg_v = 0.0;
    double   cv    = 0.0;
};

struct PlanetStateEvalSummaryST {
    std::string folder_label;
    std::string celestial_name;
    uint32_t    planet_id        = 0U;
    uint32_t    planet_seed      = 0U;
    uint16_t    celestial_type   = 0U;
    uint16_t    grid_w           = 0U;
    uint16_t    grid_h           = 0U;
    uint8_t     exotic_flag      = 0U;
    uint8_t     hdr_flags        = 0U;

    uint32_t total_states        = 0U;
    uint32_t land_states         = 0U;
    uint32_t sea_states          = 0U;
    uint32_t coastal_sea_states  = 0U;
    uint32_t open_ocean_states   = 0U;
    uint32_t total_edges         = 0U;

    // 軸1: 契約・内部整合性
    uint32_t header_mismatch_count       = 0U;
    uint32_t record_mismatch_count       = 0U;
    uint32_t rep_invalid_count           = 0U;
    uint32_t rep_not_intact_count        = 0U;
    uint32_t disconnected_non_arch_count = 0U;
    uint32_t coastal_islet_annex_count   = 0U;
    double   rep_dist_avg_deg            = 0.0;
    double   rep_dist_max_deg            = 0.0;

    // 軸2: 面積分布・球面実面積歪み
    AreaDistStatsEvalST land_area{};
    AreaDistStatsEvalST coastal_sea_area{};
    AreaDistStatsEvalST open_ocean_area{};
    uint32_t eq_land_count        = 0U;
    uint32_t pol_land_count       = 0U;
    double   eq_grid_med          = 0.0;
    double   pol_grid_med         = 0.0;
    double   eq_sph_med           = 0.0;
    double   pol_sph_med          = 0.0;
    double   eq_to_pol_sph_ratio  = 1.0;
    uint32_t tiny_land_non_island = 0U;
    uint32_t huge_land            = 0U;
    uint32_t tiny_sea             = 0U;
    uint32_t huge_sea             = 0U;

    // 軸3: 形状品質
    double   land_core_ratio_avg  = 0.0;
    double   land_compact_avg     = 0.0;
    double   land_compact_p10     = 0.0;
    double   land_aspect_avg      = 0.0;
    double   land_aspect_p90      = 0.0;
    double   land_aspect_max      = 0.0;
    uint32_t slender_land_count   = 0U;
    uint32_t low_compact_count    = 0U;
    uint32_t high_aspect_count    = 0U;
    std::vector<StateShapeMetricsEvalST> worst_shape_top5;

    // 軸4: 境界・極点監査
    uint64_t land_land_sector_edges    = 0ULL;
    std::array<uint64_t, 9> bt_counts{};
    double   natural_snap_rate_pct     = 0.0;
    double   strong_snap_rate_pct      = 0.0;
    uint64_t total_river_spokes        = 0ULL;
    uint64_t used_river_spokes         = 0ULL;
    double   river_util_pct            = 0.0;
    uint64_t total_valley_spokes       = 0ULL;
    uint64_t used_valley_spokes        = 0ULL;
    double   valley_util_pct           = 0.0;
    uint32_t sandwiched_cells          = 0U;
    uint32_t polar_cross_state_edges   = 0U;
    uint32_t polar_split_cells         = 0U;
    uint32_t polar_only_states         = 0U;
    uint32_t land_land_edge_pairs      = 0U;
    uint32_t mixed_edge_pairs          = 0U;
    uint32_t mixed_edge_pairs_raw      = 0U;
    double   mixed_edge_ratio_pct      = 0.0;
    double   mixed_edge_raw_ratio_pct  = 0.0;

    // 軸5: HoI4 戦略グラフ＆プレイアビリティ
    double   deg_avg                   = 0.0;
    uint32_t deg_max                   = 0U;
    double   land_deg_avg              = 0.0;
    uint32_t land_deg_max              = 0U;
    std::array<uint32_t, 9> edge_type_counts{};
    uint32_t cliff_locked_land_states  = 0U;
    uint32_t land_components_passable  = 0U;
    double   largest_land_comp_pct     = 0.0;
    uint32_t isolated_island_states    = 0U;
    uint32_t zero_land_deg_states      = 0U;
    uint32_t archipelago_states        = 0U;
    uint32_t archipelago_max_comps     = 0U;
    double   archipelago_max_span_deg  = 0.0;
    uint32_t intact_min                = 0U;
    double   intact_p10                = 0.0;
    double   intact_med                = 0.0;
    uint32_t intact_max                = 0U;
    uint32_t low_intact_land_states    = 0U;

    // 軸6: 自動警告フラグ
    std::vector<std::string> warnings;

    // 個別ステート統計（画像出力・集計用）
    std::vector<StateShapeMetricsEvalST> per_state;
};

// ----------------------------------------------------------------------------
// 3. ファイル読込・統計補助ヘルパー
// ----------------------------------------------------------------------------
inline bool dsys_ends_with_ascii_04_fb(const std::string& str, const char* suffix) noexcept {
    const size_t slen = std::strlen(suffix);
    if (str.size() < slen) return false;
    return str.compare(str.size() - slen, slen, suffix) == 0;
}

inline bool dsys_read_path_bytes_04_fb(
    const std::filesystem::path& p,
    std::vector<uint8_t>& out_bytes
) noexcept {
    std::error_code ec;
    const uintmax_t fsz = std::filesystem::file_size(p, ec);
    if (ec || fsz == 0ULL) return false;
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs.is_open()) return false;
    out_bytes.resize(static_cast<size_t>(fsz));
    ifs.read(reinterpret_cast<char*>(out_bytes.data()), static_cast<std::streamsize>(fsz));
    return static_cast<bool>(ifs) && static_cast<uintmax_t>(ifs.gcount()) == fsz;
}

inline bool dsys_load_archive_planet_04_fb(
    const std::filesystem::path& planet_dir,
    PlanetLoadedArchiveEvalST& out_arch,
    std::string& out_err
) {
    out_arch = PlanetLoadedArchiveEvalST{};
    out_arch.planet_dir = planet_dir;
    out_arch.folder_label = planet_dir.filename().string();

    std::filesystem::path sec_path, grp_path, edg_path;
    std::error_code ec;
    auto scan_dir_for_bins = [&](const std::filesystem::path& dir_p) -> bool {
        std::error_code dec;
        if (!std::filesystem::exists(dir_p, dec) || !std::filesystem::is_directory(dir_p, dec)) {
            return false;
        }
        for (const auto& entry : std::filesystem::directory_iterator(dir_p, dec)) {
            if (!entry.is_regular_file()) continue;
            const std::u8string u8name = entry.path().filename().u8string();
            std::string fname;
            fname.reserve(u8name.size());
            for (char8_t ch : u8name) fname.push_back(static_cast<char>(ch));
            if (sec_path.empty() && dsys_ends_with_ascii_04_fb(fname, "_sector_states.bin")) {
                sec_path = entry.path();
            } else if (grp_path.empty() && dsys_ends_with_ascii_04_fb(fname, "_state_graph.bin")) {
                grp_path = entry.path();
            } else if (edg_path.empty() && dsys_ends_with_ascii_04_fb(fname, "_planet_border_edges.bin")) {
                edg_path = entry.path();
            }
        }
        return !dec;
    };
    if (!scan_dir_for_bins(planet_dir)) {
        out_err = "directory_iterator failed";
        return false;
    }
    if (sec_path.empty() || grp_path.empty() || edg_path.empty()) {
        (void)scan_dir_for_bins(planet_dir / "qa");
    }
    if (sec_path.empty() || grp_path.empty() || edg_path.empty()) {
        out_err = "missing required .bin files in archive";
        return false;
    }

    std::vector<uint8_t> sec_raw, grp_raw, edg_raw;
    if (!dsys_read_path_bytes_04_fb(sec_path, sec_raw) || sec_raw.size() < sizeof(SectorStatesHeaderST)) {
        out_err = "failed reading sector_states.bin";
        return false;
    }
    std::memcpy(&out_arch.sec_hdr, sec_raw.data(), sizeof(SectorStatesHeaderST));
    if (out_arch.sec_hdr.magic != SECTOR_STATES_MAGIC_U32 ||
        out_arch.sec_hdr.version != STATE_BINARY_VERSION_U32 ||
        out_arch.sec_hdr.grid_width == 0U || out_arch.sec_hdr.grid_height == 0U ||
        out_arch.sec_hdr.sectors_per_cell != STATE_SECTORS_PER_CELL_U16 ||
        out_arch.sec_hdr.state_count == 0U) {
        out_err = "invalid SectorStatesHeaderST";
        return false;
    }
    const size_t n = static_cast<size_t>(out_arch.sec_hdr.grid_width) * static_cast<size_t>(out_arch.sec_hdr.grid_height);
    const size_t n_sec = n * static_cast<size_t>(STATE_SECTORS_PER_CELL_U16);
    if (sec_raw.size() != sizeof(SectorStatesHeaderST) + n_sec * sizeof(uint16_t)) {
        out_err = "sector_states.bin byte length mismatch";
        return false;
    }
    out_arch.sector_states.resize(n_sec);
    std::memcpy(out_arch.sector_states.data(), sec_raw.data() + sizeof(SectorStatesHeaderST), n_sec * sizeof(uint16_t));
    for (uint16_t sid : out_arch.sector_states) {
        if (sid >= out_arch.sec_hdr.state_count) {
            out_err = "sector_states out-of-range state_id";
            return false;
        }
    }

    if (!dsys_read_path_bytes_04_fb(grp_path, grp_raw) || grp_raw.size() < sizeof(StateGraphHeaderST)) {
        out_err = "failed reading state_graph.bin";
        return false;
    }
    std::memcpy(&out_arch.grp_hdr, grp_raw.data(), sizeof(StateGraphHeaderST));
    if (out_arch.grp_hdr.magic != STATE_GRAPH_MAGIC_U32 ||
        out_arch.grp_hdr.version != STATE_BINARY_VERSION_U32 ||
        out_arch.grp_hdr.grid_width == 0U || out_arch.grp_hdr.grid_height == 0U ||
        out_arch.grp_hdr.sectors_per_cell != STATE_SECTORS_PER_CELL_U16 ||
        out_arch.grp_hdr.state_count == 0U) {
        out_err = "invalid StateGraphHeaderST";
        return false;
    }
    const size_t rec_bytes = static_cast<size_t>(out_arch.grp_hdr.state_count) * sizeof(StateRecordST);
    const size_t edg_bytes = static_cast<size_t>(out_arch.grp_hdr.edge_count) * sizeof(StateEdgeST);
    if (grp_raw.size() != sizeof(StateGraphHeaderST) + rec_bytes + edg_bytes) {
        out_err = "state_graph.bin byte length mismatch";
        return false;
    }
    out_arch.records.resize(out_arch.grp_hdr.state_count);
    out_arch.edges.resize(out_arch.grp_hdr.edge_count);
    if (rec_bytes > 0U) {
        std::memcpy(out_arch.records.data(), grp_raw.data() + sizeof(StateGraphHeaderST), rec_bytes);
    }
    if (edg_bytes > 0U) {
        std::memcpy(out_arch.edges.data(), grp_raw.data() + sizeof(StateGraphHeaderST) + rec_bytes, edg_bytes);
    }

    if (!dsys_read_path_bytes_04_fb(edg_path, edg_raw) || edg_raw.size() != n_sec) {
        out_err = "planet_border_edges.bin missing or byte length mismatch";
        return false;
    }
    out_arch.packed_edges = std::move(edg_raw);

    if (!fsys_build_topology_tables_01_fb(
            out_arch.sec_hdr.grid_width,
            out_arch.sec_hdr.grid_height,
            out_arch.nbr_tbl,
            out_arch.opp_tbl)) {
        out_err = "topology build failed";
        return false;
    }

    const int32_t w = static_cast<int32_t>(out_arch.sec_hdr.grid_width);
    const int32_t h = static_cast<int32_t>(out_arch.sec_hdr.grid_height);
    out_arch.cell_xyz.resize(n * 3U);
    for (int32_t r = 0; r < h; ++r) {
        const double odd_f = ((r & 1) != 0) ? 0.5 : 0.0;
        const double lat = (0.5 - (static_cast<double>(r) + 0.5) / static_cast<double>(h)) * std::numbers::pi;
        const double cos_lat = std::cos(lat);
        const double sin_lat = std::sin(lat);
        for (int32_t c = 0; c < w; ++c) {
            const size_t u = static_cast<size_t>(r) * static_cast<size_t>(w) + static_cast<size_t>(c);
            const double lon = (static_cast<double>(c) + odd_f) * (2.0 * std::numbers::pi / static_cast<double>(w));
            out_arch.cell_xyz[u * 3U + 0U] = cos_lat * std::cos(lon);
            out_arch.cell_xyz[u * 3U + 1U] = cos_lat * std::sin(lon);
            out_arch.cell_xyz[u * 3U + 2U] = sin_lat;
        }
    }
    return true;
}

inline constexpr uint8_t dsys_canon_border_type_04_fb(uint8_t raw_bt) noexcept {
    if (raw_bt == 2U || raw_bt == 3U || raw_bt > 8U) return 0U;
    return raw_bt;
}

inline AreaDistStatsEvalST dsys_calc_dist_stats_04_fb(std::vector<double> vals) {
    AreaDistStatsEvalST st{};
    if (vals.empty()) return st;
    std::sort(vals.begin(), vals.end());
    st.count = static_cast<uint32_t>(vals.size());
    st.min_v = vals.front();
    st.max_v = vals.back();

    auto quantile = [&](double q) -> double {
        if (vals.size() == 1U) return vals[0];
        const double idx = q * static_cast<double>(vals.size() - 1U);
        const size_t lo = static_cast<size_t>(std::floor(idx));
        const size_t hi = std::min(lo + 1U, vals.size() - 1U);
        const double t = idx - static_cast<double>(lo);
        return vals[lo] * (1.0 - t) + vals[hi] * t;
    };
    st.p10_v = quantile(0.10);
    st.med_v = quantile(0.50);
    st.p90_v = quantile(0.90);

    const double sum = std::accumulate(vals.begin(), vals.end(), 0.0);
    st.avg_v = sum / static_cast<double>(vals.size());
    double var = 0.0;
    for (double v : vals) {
        const double d = v - st.avg_v;
        var += d * d;
    }
    var /= static_cast<double>(vals.size());
    st.cv = (st.avg_v > 1.0e-12) ? (std::sqrt(var) / st.avg_v) : 0.0;
    return st;
}

// ----------------------------------------------------------------------------
// 4. 7軸定量解析エンジン
// ----------------------------------------------------------------------------
inline PlanetStateEvalSummaryST dsys_analyze_planet_states_04_fb(
    const PlanetLoadedArchiveEvalST& arch,
    const StateEvalThresholdsST& th = StateEvalThresholdsST{}
) {
    PlanetStateEvalSummaryST sum{};
    sum.folder_label   = arch.folder_label;
    sum.planet_id      = arch.grp_hdr.planet_id;
    sum.planet_seed    = arch.grp_hdr.planet_seed;
    sum.celestial_type = arch.grp_hdr.celestial_type;
    sum.grid_w         = arch.grp_hdr.grid_width;
    sum.grid_h         = arch.grp_hdr.grid_height;
    sum.exotic_flag    = arch.grp_hdr.exotic_flag;
    sum.hdr_flags      = arch.grp_hdr.flags;

    const EvalCelestialMetaST* meta = dsys_find_eval_celestial_04_fb(static_cast<uint8_t>(sum.celestial_type));
    sum.celestial_name = (meta != nullptr) ? meta->display_name : "Unknown";

    const size_t n_states = arch.records.size();
    const int32_t W = static_cast<int32_t>(sum.grid_w);
    const int32_t H = static_cast<int32_t>(sum.grid_h);
    const size_t n = static_cast<size_t>(W) * static_cast<size_t>(H);
    sum.total_states = static_cast<uint32_t>(n_states);
    sum.total_edges  = static_cast<uint32_t>(arch.edges.size());
    sum.per_state.resize(n_states);

    // 軸1: ヘッダ整合性確認
    if (arch.sec_hdr.planet_id != arch.grp_hdr.planet_id)       ++sum.header_mismatch_count;
    if (arch.sec_hdr.planet_seed != arch.grp_hdr.planet_seed)   ++sum.header_mismatch_count;
    if (arch.sec_hdr.celestial_type != arch.grp_hdr.celestial_type) ++sum.header_mismatch_count;
    if (arch.sec_hdr.grid_width != arch.grp_hdr.grid_width)     ++sum.header_mismatch_count;
    if (arch.sec_hdr.grid_height != arch.grp_hdr.grid_height)   ++sum.header_mismatch_count;
    if (arch.sec_hdr.state_count != arch.grp_hdr.state_count)   ++sum.header_mismatch_count;
    if (arch.sec_hdr.exotic_flag != arch.grp_hdr.exotic_flag)   ++sum.header_mismatch_count;

    // セルごとのステート統計準備
    std::vector<uint32_t> calc_area_sec(n_states, 0U);
    std::vector<uint32_t> calc_intact(n_states, 0U);
    std::vector<uint32_t> calc_split_touch(n_states, 0U);
    std::vector<uint16_t> calc_adj_deg(n_states, 0U);
    std::vector<uint16_t> calc_land_deg(n_states, 0U);
    std::vector<uint16_t> calc_land_pass_deg(n_states, 0U);
    std::vector<double>   sph_area_sec_sum(n_states, 0.0);
    std::vector<uint32_t> core_cell_cnt(n_states, 0U);
    std::vector<uint32_t> unique_cell_cnt(n_states, 0U);
    std::vector<double>   perim_side_units(n_states, 0.0);
    std::vector<uint8_t>  polar_only_flag(n_states, 1U);
    std::vector<uint8_t>  cell_is_intact(n, 0U);
    std::vector<uint16_t> cell_intact_sid(n, INVALID_STATE_ID_U16);
    std::vector<std::vector<uint32_t>> state_cells(n_states);

    std::vector<double> row_sph_weight(static_cast<size_t>(H), 1.0);
    for (int32_t r = 0; r < H; ++r) {
        const double lat = (0.5 - (static_cast<double>(r) + 0.5) / static_cast<double>(H)) * std::numbers::pi;
        row_sph_weight[static_cast<size_t>(r)] = std::max(th.sph_min_cos_weight, std::cos(lat));
    }

    for (size_t u = 0U; u < n; ++u) {
        const size_t base = u * 6U;
        const uint16_t s0 = arch.sector_states[base];
        bool all_same = true;
        std::array<uint16_t, 6> seen{};
        int seen_n = 0;
        const int32_t r = static_cast<int32_t>(u) / W;
        const double w_sph = row_sph_weight[static_cast<size_t>(r)];
        const bool is_polar_row = (r == 0 || r == H - 1);

        for (int s = 0; s < 6; ++s) {
            const uint16_t sid = arch.sector_states[base + static_cast<size_t>(s)];
            ++calc_area_sec[sid];
            sph_area_sec_sum[sid] += w_sph;
            if (!is_polar_row) polar_only_flag[sid] = 0U;
            if (sid != s0) all_same = false;
            bool dup = false;
            for (int i = 0; i < seen_n; ++i) {
                if (seen[i] == sid) { dup = true; break; }
            }
            if (!dup) {
                seen[seen_n++] = sid;
                state_cells[sid].push_back(static_cast<uint32_t>(u));
            }
        }
        if (all_same) {
            cell_is_intact[u] = 1U;
            cell_intact_sid[u] = s0;
            ++calc_intact[s0];
        } else {
            if (is_polar_row) ++sum.polar_split_cells;
            for (int i = 0; i < seen_n; ++i) {
                ++calc_split_touch[seen[i]];
            }
        }
    }

    // 内部コアセル数
    for (size_t u = 0U; u < n; ++u) {
        if (cell_is_intact[u] == 0U) continue;
        const uint16_t sid = cell_intact_sid[u];
        bool all_nb_same = true;
        for (int d = 0; d < 6; ++d) {
            const size_t nb = static_cast<size_t>(arch.nbr_tbl[u * 6U + static_cast<size_t>(d)]);
            if (cell_is_intact[nb] == 0U || cell_intact_sid[nb] != sid) {
                all_nb_same = false;
                break;
            }
        }
        if (all_nb_same) ++core_cell_cnt[sid];
    }

    // 外周長＋境界種別＋大河/深谷活用＋極点＋挟み込み監査
    constexpr double kRad3Half = 0.86602540378443864676; // sqrt(3)/2
    for (size_t u = 0U; u < n; ++u) {
        const size_t base = u * 6U;
        const int32_t r = static_cast<int32_t>(u) / W;

        bool has_nat_edge_u = false;
        bool has_flat_land_border_u = false;
        bool u_is_all_land = true;
        for (int s = 0; s < 6; ++s) {
            if ((arch.records[arch.sector_states[base + static_cast<size_t>(s)]].domain_flags & STATE_DOMAIN_OCEAN) != 0U) {
                u_is_all_land = false;
                break;
            }
        }

        // 外周辺 (d = 0..5, 隣接セルと無向一意判定)
        for (int d = 0; d < 6; ++d) {
            const size_t idx_u = base + static_cast<size_t>(d);
            const size_t v = static_cast<size_t>(arch.nbr_tbl[idx_u]);
            const int32_t od = arch.opp_tbl[idx_u];
            const uint8_t bt = static_cast<uint8_t>(unpack_outer_edge_type_st06(arch.packed_edges[idx_u]));
            if (bt >= 4U && bt <= 7U) has_nat_edge_u = true;

            const size_t s_u_ccw = base + static_cast<size_t>((d + 5) % 6);
            const size_t s_u_cw  = base + static_cast<size_t>(d);
            const size_t s_v_ccw = v * 6U + static_cast<size_t>((od + 5) % 6);
            const size_t s_v_cw  = v * 6U + static_cast<size_t>(od);

            const uint16_t a0 = arch.sector_states[s_u_ccw];
            const uint16_t b0 = arch.sector_states[s_v_cw];
            const uint16_t a1 = arch.sector_states[s_u_cw];
            const uint16_t b1 = arch.sector_states[s_v_ccw];

            if (u_is_all_land && bt == 0U) {
                const bool b0_land = (arch.records[b0].domain_flags & STATE_DOMAIN_OCEAN) == 0U;
                const bool b1_land = (arch.records[b1].domain_flags & STATE_DOMAIN_OCEAN) == 0U;
                if ((a0 != b0 && b0_land) || (a1 != b1 && b1_land)) {
                    has_flat_land_border_u = true;
                }
            }

            if (u < v) {
                if (a0 != b0) {
                    perim_side_units[a0] += 0.5;
                    perim_side_units[b0] += 0.5;
                    const bool land_land = ((arch.records[a0].domain_flags & STATE_DOMAIN_OCEAN) == 0U) &&
                                           ((arch.records[b0].domain_flags & STATE_DOMAIN_OCEAN) == 0U);
                    if (land_land) {
                        ++sum.land_land_sector_edges;
                        ++sum.bt_counts[std::min<uint8_t>(bt, 8U)];
                    }
                    const int32_t rv = static_cast<int32_t>(v) / W;
                    if ((r == 0 && rv == 0 && (d == 0 || d == 1 || d == 5)) ||
                        (r == H - 1 && rv == H - 1 && (d == 2 || d == 3 || d == 4))) {
                        ++sum.polar_cross_state_edges;
                    }
                }
                if (a1 != b1) {
                    perim_side_units[a1] += 0.5;
                    perim_side_units[b1] += 0.5;
                    const bool land_land = ((arch.records[a1].domain_flags & STATE_DOMAIN_OCEAN) == 0U) &&
                                           ((arch.records[b1].domain_flags & STATE_DOMAIN_OCEAN) == 0U);
                    if (land_land) {
                        ++sum.land_land_sector_edges;
                        ++sum.bt_counts[std::min<uint8_t>(bt, 8U)];
                    }
                    const int32_t rv = static_cast<int32_t>(v) / W;
                    if ((r == 0 && rv == 0 && (d == 0 || d == 1 || d == 5)) ||
                        (r == H - 1 && rv == H - 1 && (d == 2 || d == 3 || d == 4))) {
                        ++sum.polar_cross_state_edges;
                    }
                }
            }
        }

        // 内部スポーク (d = 0..5)
        for (int d = 0; d < 6; ++d) {
            const uint8_t sp_bt = static_cast<uint8_t>(unpack_spoke_edge_type_st06(arch.packed_edges[base + static_cast<size_t>(d)]));
            if (sp_bt == static_cast<uint8_t>(BorderEdgeType::MAJOR_RIVER)) {
                ++sum.total_river_spokes;
                has_nat_edge_u = true;
            } else if (sp_bt == static_cast<uint8_t>(BorderEdgeType::DEEP_VALLEY)) {
                ++sum.total_valley_spokes;
                has_nat_edge_u = true;
            }
            const uint16_t a = arch.sector_states[base + static_cast<size_t>((d + 5) % 6)];
            const uint16_t b = arch.sector_states[base + static_cast<size_t>(d)];
            if (a != b) {
                perim_side_units[a] += kRad3Half;
                perim_side_units[b] += kRad3Half;
                const bool land_land = ((arch.records[a].domain_flags & STATE_DOMAIN_OCEAN) == 0U) &&
                                       ((arch.records[b].domain_flags & STATE_DOMAIN_OCEAN) == 0U);
                if (land_land) {
                    ++sum.land_land_sector_edges;
                    ++sum.bt_counts[std::min<uint8_t>(sp_bt, 8U)];
                    if (sp_bt == static_cast<uint8_t>(BorderEdgeType::MAJOR_RIVER)) ++sum.used_river_spokes;
                    if (sp_bt == static_cast<uint8_t>(BorderEdgeType::DEEP_VALLEY)) ++sum.used_valley_spokes;
                }
            }
        }

        if (u_is_all_land && has_nat_edge_u && has_flat_land_border_u) {
            ++sum.sandwiched_cells;
        }
    }

    if (sum.land_land_sector_edges > 0ULL) {
        const uint64_t nat = sum.land_land_sector_edges - sum.bt_counts[0];
        const uint64_t strong = sum.bt_counts[4] + sum.bt_counts[5] + sum.bt_counts[6] + sum.bt_counts[7] + sum.bt_counts[8];
        sum.natural_snap_rate_pct = 100.0 * static_cast<double>(nat) / static_cast<double>(sum.land_land_sector_edges);
        sum.strong_snap_rate_pct  = 100.0 * static_cast<double>(strong) / static_cast<double>(sum.land_land_sector_edges);
    }
    sum.river_util_pct  = (sum.total_river_spokes > 0ULL)  ? (100.0 * static_cast<double>(sum.used_river_spokes)  / static_cast<double>(sum.total_river_spokes))  : 0.0;
    sum.valley_util_pct = (sum.total_valley_spokes > 0ULL) ? (100.0 * static_cast<double>(sum.used_valley_spokes) / static_cast<double>(sum.total_valley_spokes)) : 0.0;

    // 異種混合境界 (MixedEdges) 全数監査: 陸-陸ステートペアの共有セクタ辺列に対する単一種別判定
    {
        struct EvalBorderSeg {
            uint32_t pair_key;
            uint64_t end0;
            uint64_t end1;
            uint8_t  canon_bt;
        };
        auto make_mid_vtx = [&](size_t u, int32_t d) noexcept -> uint64_t {
            const size_t idx_u = u * 6U + static_cast<size_t>(d);
            const size_t v = static_cast<size_t>(arch.nbr_tbl[idx_u]);
            const int32_t od = arch.opp_tbl[idx_u];
            const size_t idx_v = v * 6U + static_cast<size_t>(od);
            const uint64_t min_idx = static_cast<uint64_t>(std::min(idx_u, idx_v));
            return (uint64_t{1} << 60U) | min_idx;
        };
        auto make_center_vtx = [&](size_t u) noexcept -> uint64_t {
            return (uint64_t{2} << 60U) | static_cast<uint64_t>(u);
        };
        auto make_corner_vtx = [&](size_t u, int32_t corner_k) noexcept -> uint64_t {
            std::array<uint32_t, 3> cids = {{
                static_cast<uint32_t>(u),
                static_cast<uint32_t>(arch.nbr_tbl[u * 6U + static_cast<size_t>(corner_k)]),
                static_cast<uint32_t>(arch.nbr_tbl[u * 6U + static_cast<size_t>((corner_k + 1) % 6)])
            }};
            std::sort(cids.begin(), cids.end());
            return (uint64_t{3} << 60U) |
                   (static_cast<uint64_t>(cids[0]) << 40U) |
                   (static_cast<uint64_t>(cids[1]) << 20U) |
                   static_cast<uint64_t>(cids[2]);
        };

        std::vector<EvalBorderSeg> ll_segs;
        ll_segs.reserve(n / 2U);

        for (size_t u = 0U; u < n; ++u) {
            const size_t base = u * 6U;
            for (int32_t d = 0; d < 6; ++d) {
                const size_t idx_u = base + static_cast<size_t>(d);
                const size_t v = static_cast<size_t>(arch.nbr_tbl[idx_u]);
                const int32_t od = arch.opp_tbl[idx_u];
                if (u < v) {
                    const uint8_t bt = dsys_canon_border_type_04_fb(
                        static_cast<uint8_t>(unpack_outer_edge_type_st06(arch.packed_edges[idx_u])));
                    const uint16_t a0 = arch.sector_states[base + static_cast<size_t>((d + 5) % 6)];
                    const uint16_t b0 = arch.sector_states[v * 6U + static_cast<size_t>(od)];
                    if (a0 != b0 &&
                        (arch.records[a0].domain_flags & STATE_DOMAIN_OCEAN) == 0U &&
                        (arch.records[b0].domain_flags & STATE_DOMAIN_OCEAN) == 0U) {
                        const uint32_t lo = std::min(a0, b0);
                        const uint32_t hi = std::max(a0, b0);
                        ll_segs.push_back(EvalBorderSeg{
                            (lo << 16U) | hi,
                            make_corner_vtx(u, (d + 5) % 6),
                            make_mid_vtx(u, d),
                            bt
                        });
                    }
                    const uint16_t a1 = arch.sector_states[base + static_cast<size_t>(d)];
                    const uint16_t b1 = arch.sector_states[v * 6U + static_cast<size_t>((od + 5) % 6)];
                    if (a1 != b1 &&
                        (arch.records[a1].domain_flags & STATE_DOMAIN_OCEAN) == 0U &&
                        (arch.records[b1].domain_flags & STATE_DOMAIN_OCEAN) == 0U) {
                        const uint32_t lo = std::min(a1, b1);
                        const uint32_t hi = std::max(a1, b1);
                        ll_segs.push_back(EvalBorderSeg{
                            (lo << 16U) | hi,
                            make_mid_vtx(u, d),
                            make_corner_vtx(u, d),
                            bt
                        });
                    }
                }
                const uint8_t sp_bt = dsys_canon_border_type_04_fb(
                    static_cast<uint8_t>(unpack_spoke_edge_type_st06(arch.packed_edges[idx_u])));
                const uint16_t sa = arch.sector_states[base + static_cast<size_t>((d + 5) % 6)];
                const uint16_t sb = arch.sector_states[base + static_cast<size_t>(d)];
                if (sa != sb &&
                    (arch.records[sa].domain_flags & STATE_DOMAIN_OCEAN) == 0U &&
                    (arch.records[sb].domain_flags & STATE_DOMAIN_OCEAN) == 0U) {
                    const uint32_t lo = std::min(sa, sb);
                    const uint32_t hi = std::max(sa, sb);
                    ll_segs.push_back(EvalBorderSeg{
                        (lo << 16U) | hi,
                        make_center_vtx(u),
                        make_mid_vtx(u, d),
                        sp_bt
                    });
                }
            }
        }

        std::sort(ll_segs.begin(), ll_segs.end(), [](const EvalBorderSeg& x, const EvalBorderSeg& y) {
            return x.pair_key < y.pair_key;
        });

        constexpr size_t kSmoothLen = 2U;
        size_t pi = 0U;
        while (pi < ll_segs.size()) {
            const uint32_t pk = ll_segs[pi].pair_key;
            size_t pj = pi;
            uint16_t raw_mask = 0U;
            while (pj < ll_segs.size() && ll_segs[pj].pair_key == pk) {
                raw_mask |= static_cast<uint16_t>(1U << ll_segs[pj].canon_bt);
                ++pj;
            }
            ++sum.land_land_edge_pairs;
            if ((raw_mask & static_cast<uint16_t>(raw_mask - 1U)) != 0U) {
                ++sum.mixed_edge_pairs_raw;
                const size_t k_len = pj - pi;
                std::vector<uint8_t> eff_bt(k_len);
                for (size_t i = 0U; i < k_len; ++i) eff_bt[i] = ll_segs[pi + i].canon_bt;

                // 端点共有リンクによるチェーン探索 & 両端同種に挟まれた <=2 セクタ微小混入の正規化
                std::vector<std::pair<uint64_t, uint32_t>> vmap;
                vmap.reserve(k_len * 2U);
                for (size_t i = 0U; i < k_len; ++i) {
                    vmap.emplace_back(ll_segs[pi + i].end0, static_cast<uint32_t>(i));
                    vmap.emplace_back(ll_segs[pi + i].end1, static_cast<uint32_t>(i));
                }
                std::sort(vmap.begin(), vmap.end());

                std::vector<std::array<int32_t, 2>> end_deg_nbr(k_len, {{-1, -1}});
                for (size_t vi = 0U; vi < vmap.size(); ) {
                    size_t vj = vi;
                    while (vj < vmap.size() && vmap[vj].first == vmap[vi].first) ++vj;
                    if (vj - vi == 2U) {
                        const uint32_t e0 = vmap[vi].second;
                        const uint32_t e1 = vmap[vi + 1U].second;
                        if (e0 != e1) {
                            const int slot0 = (ll_segs[pi + e0].end0 == vmap[vi].first) ? 0 : 1;
                            const int slot1 = (ll_segs[pi + e1].end0 == vmap[vi].first) ? 0 : 1;
                            end_deg_nbr[e0][slot0] = static_cast<int32_t>(e1);
                            end_deg_nbr[e1][slot1] = static_cast<int32_t>(e0);
                        }
                    }
                    vi = vj;
                }

                std::vector<uint8_t> used_edge(k_len, 0U);
                auto trace_chain = [&](uint32_t start_e, std::vector<uint32_t>& out_chain, bool& out_cycle) {
                    out_chain.clear();
                    out_cycle = false;
                    int32_t prev = -1;
                    int32_t cur = static_cast<int32_t>(start_e);
                    while (cur >= 0) {
                        if (used_edge[static_cast<size_t>(cur)] != 0U) {
                            if (static_cast<uint32_t>(cur) == start_e && out_chain.size() >= 3U) {
                                out_cycle = true;
                            }
                            break;
                        }
                        used_edge[static_cast<size_t>(cur)] = 1U;
                        out_chain.push_back(static_cast<uint32_t>(cur));
                        const int32_t n0 = end_deg_nbr[static_cast<size_t>(cur)][0];
                        const int32_t n1 = end_deg_nbr[static_cast<size_t>(cur)][1];
                        const int32_t nxt = (n0 != prev) ? n0 : n1;
                        prev = cur;
                        cur = nxt;
                    }
                };

                std::vector<uint32_t> chain;
                auto smooth_chain = [&](const std::vector<uint32_t>& ch, bool is_cyc) {
                    if (ch.size() < 3U) return;
                    for (int pass = 0; pass < 2; ++pass) {
                        struct Run { uint8_t c; size_t l; size_t r; };
                        std::vector<Run> runs;
                        size_t i = 0U;
                        while (i < ch.size()) {
                            const uint8_t c = eff_bt[ch[i]];
                            size_t j = i + 1U;
                            while (j < ch.size() && eff_bt[ch[j]] == c) ++j;
                            runs.push_back(Run{c, i, j});
                            i = j;
                        }
                        if (is_cyc && runs.size() >= 2U && runs.front().c == runs.back().c) {
                            const size_t tail_len = runs.back().r - runs.back().l;
                            runs.front().l = 0U;
                            // Rotate conceptual check: handle cycle seamlessly via modulo indexing below
                            (void)tail_len;
                        }
                        if (runs.size() < 3U) break;
                        bool changed = false;
                        for (size_t ri = 0U; ri < runs.size(); ++ri) {
                            if (!is_cyc && (ri == 0U || ri + 1U == runs.size())) continue;
                            const size_t prev_ri = (ri == 0U) ? (runs.size() - 1U) : (ri - 1U);
                            const size_t next_ri = (ri + 1U == runs.size()) ? 0U : (ri + 1U);
                            const size_t rlen = runs[ri].r - runs[ri].l;
                            if (rlen <= kSmoothLen && runs[prev_ri].c == runs[next_ri].c && runs[ri].c != runs[prev_ri].c) {
                                for (size_t p = runs[ri].l; p < runs[ri].r; ++p) {
                                    eff_bt[ch[p]] = runs[prev_ri].c;
                                }
                                changed = true;
                            }
                        }
                        if (!changed) break;
                    }
                };

                for (size_t i = 0U; i < k_len; ++i) {
                    if (used_edge[i] != 0U) continue;
                    const int d0 = (end_deg_nbr[i][0] >= 0) ? 1 : 0;
                    const int d1 = (end_deg_nbr[i][1] >= 0) ? 1 : 0;
                    if (d0 + d1 <= 1) {
                        bool cyc = false;
                        trace_chain(static_cast<uint32_t>(i), chain, cyc);
                        smooth_chain(chain, cyc);
                    }
                }
                for (size_t i = 0U; i < k_len; ++i) {
                    if (used_edge[i] == 0U) {
                        bool cyc = false;
                        trace_chain(static_cast<uint32_t>(i), chain, cyc);
                        smooth_chain(chain, cyc);
                    }
                }

                uint16_t eff_mask = 0U;
                for (uint8_t c : eff_bt) eff_mask |= static_cast<uint16_t>(1U << c);
                if ((eff_mask & static_cast<uint16_t>(eff_mask - 1U)) != 0U) {
                    ++sum.mixed_edge_pairs;
                }
            }
            pi = pj;
        }
        if (sum.land_land_edge_pairs > 0U) {
            sum.mixed_edge_ratio_pct =
                100.0 * static_cast<double>(sum.mixed_edge_pairs) / static_cast<double>(sum.land_land_edge_pairs);
            sum.mixed_edge_raw_ratio_pct =
                100.0 * static_cast<double>(sum.mixed_edge_pairs_raw) / static_cast<double>(sum.land_land_edge_pairs);
        }
    }

    // グラフエッジ集計
    std::vector<std::vector<uint32_t>> land_pass_adj(n_states);
    for (const StateEdgeST& e : arch.edges) {
        ++calc_adj_deg[e.state_a];
        ++calc_adj_deg[e.state_b];
        ++sum.edge_type_counts[std::min<uint8_t>(e.primary_edge_type, 8U)];
        const bool oc_a = (arch.records[e.state_a].domain_flags & STATE_DOMAIN_OCEAN) != 0U;
        const bool oc_b = (arch.records[e.state_b].domain_flags & STATE_DOMAIN_OCEAN) != 0U;
        if (!oc_a && !oc_b) {
            ++calc_land_deg[e.state_a];
            ++calc_land_deg[e.state_b];
            if ((e.crossable_flags & STATE_EDGE_FLAG_LAND_PASSABLE) != 0U) {
                ++calc_land_pass_deg[e.state_a];
                ++calc_land_pass_deg[e.state_b];
                land_pass_adj[e.state_a].push_back(e.state_b);
                land_pass_adj[e.state_b].push_back(e.state_a);
            }
        }
    }

    // 独立セクタ連結性監査（非諸島ステートは単一連結であること）
    std::vector<uint8_t> sec_vis(n * 6U, 0U);
    std::vector<uint32_t> state_sec_comps(n_states, 0U);
    std::vector<uint32_t> bfs_sec;
    bfs_sec.reserve(1024U);
    for (size_t s_idx = 0U; s_idx < n * 6U; ++s_idx) {
        if (sec_vis[s_idx] != 0U) continue;
        const uint16_t sid = arch.sector_states[s_idx];
        ++state_sec_comps[sid];
        sec_vis[s_idx] = 1U;
        bfs_sec.clear();
        bfs_sec.push_back(static_cast<uint32_t>(s_idx));
        size_t head = 0U;
        while (head < bfs_sec.size()) {
            const size_t cur = static_cast<size_t>(bfs_sec[head++]);
            const size_t u = cur / 6U;
            const int32_t s = static_cast<int32_t>(cur % 6U);
            const size_t base = u * 6U;
            const int32_t d_ccw = s;
            const int32_t d_cw  = (s + 1) % 6;
            const size_t v2 = static_cast<size_t>(arch.nbr_tbl[base + static_cast<size_t>(d_ccw)]);
            const int32_t o2 = arch.opp_tbl[base + static_cast<size_t>(d_ccw)];
            const size_t v3 = static_cast<size_t>(arch.nbr_tbl[base + static_cast<size_t>(d_cw)]);
            const int32_t o3 = arch.opp_tbl[base + static_cast<size_t>(d_cw)];
            const std::array<size_t, 4> nbs = {
                base + static_cast<size_t>((s + 5) % 6),
                base + static_cast<size_t>(d_cw),
                v2 * 6U + static_cast<size_t>((o2 + 5) % 6),
                v3 * 6U + static_cast<size_t>(o3)
            };
            for (size_t nb : nbs) {
                if (sec_vis[nb] == 0U && arch.sector_states[nb] == sid) {
                    sec_vis[nb] = 1U;
                    bfs_sec.push_back(static_cast<uint32_t>(nb));
                }
            }
        }
    }

    // 諸島ステートの空間スパン・成分集計 + 各ステート詳細計算
    std::vector<double> land_areas, coast_areas, open_areas;
    std::vector<double> eq_grid_areas, eq_sph_areas, pol_grid_areas, pol_sph_areas;
    std::vector<double> land_cores, land_compacts, land_aspects, intact_vals;

    double rep_dist_sum = 0.0;
    uint32_t deg_sum = 0U, land_deg_sum = 0U;

    for (size_t s = 0U; s < n_states; ++s) {
        const StateRecordST& rec = arch.records[s];
        StateShapeMetricsEvalST& sm = sum.per_state[s];
        sm.state_id         = rec.state_id;
        sm.area_cells       = static_cast<double>(rec.area_sectors) / 6.0;
        sm.sph_area_eq_cells= sph_area_sec_sum[s] / 6.0;
        sm.intact_hex_count = rec.intact_hex_count;
        sm.split_hex_count  = rec.split_hex_count;
        sm.adj_degree       = rec.adj_degree;
        sm.land_adj_degree  = calc_land_deg[s];
        sm.land_pass_degree = calc_land_pass_deg[s];
        sm.dominant_biome   = rec.dominant_biome;
        sm.domain_flags     = rec.domain_flags;
        sm.urban_tier_hint  = rec.urban_tier_hint;
        sm.is_ocean         = (rec.domain_flags & STATE_DOMAIN_OCEAN) != 0U;
        sm.is_coastal_sea   = (rec.domain_flags & STATE_DOMAIN_COASTAL_SEA) != 0U;
        sm.perimeter_sides  = perim_side_units[s];
        sm.unique_cell_count= static_cast<uint32_t>(state_cells[s].size());
        sm.island_comp_count= state_sec_comps[s];
        sm.is_polar_only    = (!sm.is_ocean && polar_only_flag[s] != 0U);
        if (sm.is_polar_only) ++sum.polar_only_states;

        if (rec.state_id != static_cast<uint16_t>(s) ||
            rec.area_sectors != calc_area_sec[s] ||
            rec.intact_hex_count != static_cast<uint16_t>(std::min<uint32_t>(calc_intact[s], 65535U)) ||
            rec.split_hex_count != static_cast<uint16_t>(std::min<uint32_t>(calc_split_touch[s], 65535U)) ||
            rec.adj_degree != calc_adj_deg[s]) {
            ++sum.record_mismatch_count;
        }

        const bool is_arch  = (rec.domain_flags & STATE_DOMAIN_ARCHIPELAGO) != 0U;
        const bool is_islet = (rec.domain_flags & STATE_DOMAIN_HAS_COASTAL_ISLET) != 0U;
        if (is_islet && state_sec_comps[s] > 1U) {
            ++sum.coastal_islet_annex_count;
        }
        if (!is_arch && !is_islet && state_sec_comps[s] != 1U) {
            ++sum.disconnected_non_arch_count;
        }

        // 重心緯度・代表セル監査
        const double clen = std::sqrt(
            static_cast<double>(rec.centroid_x) * static_cast<double>(rec.centroid_x) +
            static_cast<double>(rec.centroid_y) * static_cast<double>(rec.centroid_y) +
            static_cast<double>(rec.centroid_z) * static_cast<double>(rec.centroid_z));
        const double cz_norm = (clen > 1.0e-12) ? std::clamp(static_cast<double>(rec.centroid_z) / clen, -1.0, 1.0) : 0.0;
        sm.centroid_lat_deg = std::asin(cz_norm) * (180.0 / std::numbers::pi);

        if (rec.representative_cell < n) {
            sm.rep_row = static_cast<int32_t>(rec.representative_cell) / W;
            sm.rep_col = static_cast<int32_t>(rec.representative_cell) % W;
            bool belongs = false;
            for (int k = 0; k < 6; ++k) {
                if (arch.sector_states[static_cast<size_t>(rec.representative_cell) * 6U + static_cast<size_t>(k)] == rec.state_id) {
                    belongs = true;
                    break;
                }
            }
            if (!belongs) ++sum.rep_invalid_count;
            if (!sm.is_ocean && cell_is_intact[rec.representative_cell] == 0U) {
                ++sum.rep_not_intact_count;
            }
            const double rx = arch.cell_xyz[static_cast<size_t>(rec.representative_cell) * 3U + 0U];
            const double ry = arch.cell_xyz[static_cast<size_t>(rec.representative_cell) * 3U + 1U];
            const double rz = arch.cell_xyz[static_cast<size_t>(rec.representative_cell) * 3U + 2U];
            if (clen > 1.0e-12) {
                const double dot = std::clamp(
                    (rx * rec.centroid_x + ry * rec.centroid_y + rz * rec.centroid_z) / clen, -1.0, 1.0);
                sm.rep_dist_deg = std::acos(dot) * (180.0 / std::numbers::pi);
                rep_dist_sum += sm.rep_dist_deg;
                sum.rep_dist_max_deg = std::max(sum.rep_dist_max_deg, sm.rep_dist_deg);
            }
        } else {
            ++sum.rep_invalid_count;
        }

        // 形状指標: core_ratio, compactness, aspect_ratio (3D単位球接平面 PCA)
        unique_cell_cnt[s] = static_cast<uint32_t>(state_cells[s].size());
        sm.core_ratio = (unique_cell_cnt[s] > 0U)
            ? (static_cast<double>(core_cell_cnt[s]) / static_cast<double>(unique_cell_cnt[s]))
            : 0.0;
        if (sm.perimeter_sides > 1.0e-6) {
            sm.compactness = std::min(1.0, (6.0 * std::sqrt(std::max(1.0 / 6.0, sm.area_cells))) / sm.perimeter_sides);
        } else {
            sm.compactness = 1.0;
        }

        if (state_cells[s].size() >= 2U) {
            double nx = static_cast<double>(rec.centroid_x);
            double ny = static_cast<double>(rec.centroid_y);
            double nz = static_cast<double>(rec.centroid_z);
            if (clen > 1.0e-12) {
                nx /= clen; ny /= clen; nz /= clen;
            } else {
                const size_t cu0 = static_cast<size_t>(state_cells[s][0]);
                nx = arch.cell_xyz[cu0 * 3U + 0U];
                ny = arch.cell_xyz[cu0 * 3U + 1U];
                nz = arch.cell_xyz[cu0 * 3U + 2U];
            }
            const double ux = (std::abs(nz) < 0.9) ? 0.0 : 1.0;
            const double uy = 0.0;
            const double uz = (std::abs(nz) < 0.9) ? 1.0 : 0.0;
            double t1x = uy * nz - uz * ny;
            double t1y = uz * nx - ux * nz;
            double t1z = ux * ny - uy * nx;
            const double t1n = std::sqrt(t1x * t1x + t1y * t1y + t1z * t1z);
            if (t1n > 1.0e-12) {
                t1x /= t1n; t1y /= t1n; t1z /= t1n;
            }
            const double t2x = ny * t1z - nz * t1y;
            const double t2y = nz * t1x - nx * t1z;
            const double t2z = nx * t1y - ny * t1x;

            const double cell_scale = static_cast<double>(H) / std::numbers::pi;
            double mx = 0.0, my = 0.0;
            for (uint32_t cu : state_cells[s]) {
                const double x = arch.cell_xyz[static_cast<size_t>(cu) * 3U + 0U];
                const double y = arch.cell_xyz[static_cast<size_t>(cu) * 3U + 1U];
                const double z = arch.cell_xyz[static_cast<size_t>(cu) * 3U + 2U];
                mx += (x * t1x + y * t1y + z * t1z) * cell_scale;
                my += (x * t2x + y * t2y + z * t2z) * cell_scale;
            }
            const double inv_m = 1.0 / static_cast<double>(state_cells[s].size());
            mx *= inv_m;
            my *= inv_m;
            double sxx = 0.0, syy = 0.0, sxy = 0.0;
            for (uint32_t cu : state_cells[s]) {
                const double x = arch.cell_xyz[static_cast<size_t>(cu) * 3U + 0U];
                const double y = arch.cell_xyz[static_cast<size_t>(cu) * 3U + 1U];
                const double z = arch.cell_xyz[static_cast<size_t>(cu) * 3U + 2U];
                const double dx = (x * t1x + y * t1y + z * t1z) * cell_scale - mx;
                const double dy = (x * t2x + y * t2y + z * t2z) * cell_scale - my;
                sxx += dx * dx;
                syy += dy * dy;
                sxy += dx * dy;
            }
            sxx *= inv_m;
            syy *= inv_m;
            sxy *= inv_m;
            const double tr = sxx + syy;
            const double diff = sxx - syy;
            const double disc = std::sqrt(std::max(0.0, diff * diff + 4.0 * sxy * sxy));
            const double lmax = 0.5 * (tr + disc);
            const double lmin = std::max(0.25, 0.5 * (tr - disc));
            sm.aspect_ratio = std::sqrt(std::max(1.0, lmax / lmin));
        }

        // 諸島スパン（代表セル vs 全セルの最大3D球面角 * 2 近似 or 厳密ペア間最大角）
        if (is_arch && !state_cells[s].empty()) {
            ++sum.archipelago_states;
            sum.archipelago_max_comps = std::max(sum.archipelago_max_comps, sm.island_comp_count);
            double max_ang = 0.0;
            // O(K^2) でも K<=50 程度なので十分高速 (念のため 200 点までに上限)
            const size_t kmax = std::min<size_t>(state_cells[s].size(), 200U);
            const size_t step = std::max<size_t>(1U, state_cells[s].size() / kmax);
            for (size_t i = 0U; i < state_cells[s].size(); i += step) {
                const size_t ui = static_cast<size_t>(state_cells[s][i]);
                for (size_t j = i + step; j < state_cells[s].size(); j += step) {
                    const size_t uj = static_cast<size_t>(state_cells[s][j]);
                    const double dot = std::clamp(
                        arch.cell_xyz[ui * 3U + 0U] * arch.cell_xyz[uj * 3U + 0U] +
                        arch.cell_xyz[ui * 3U + 1U] * arch.cell_xyz[uj * 3U + 1U] +
                        arch.cell_xyz[ui * 3U + 2U] * arch.cell_xyz[uj * 3U + 2U], -1.0, 1.0);
                    max_ang = std::max(max_ang, std::acos(dot) * (180.0 / std::numbers::pi));
                }
            }
            sm.max_span_deg = max_ang;
            sum.archipelago_max_span_deg = std::max(sum.archipelago_max_span_deg, max_ang);
        }

        deg_sum += rec.adj_degree;
        sum.deg_max = std::max<uint32_t>(sum.deg_max, rec.adj_degree);

        if (sm.is_ocean) {
            ++sum.sea_states;
            if (sm.is_coastal_sea) {
                ++sum.coastal_sea_states;
                coast_areas.push_back(sm.area_cells);
            } else {
                ++sum.open_ocean_states;
                open_areas.push_back(sm.area_cells);
            }
            if (sm.area_cells < th.tiny_sea_cells_max) ++sum.tiny_sea;
            if (sm.area_cells > th.huge_sea_cells_min) ++sum.huge_sea;
        } else {
            ++sum.land_states;
            land_areas.push_back(sm.area_cells);
            land_cores.push_back(sm.core_ratio);
            land_compacts.push_back(sm.compactness);
            land_aspects.push_back(sm.aspect_ratio);
            intact_vals.push_back(static_cast<double>(sm.intact_hex_count));
            land_deg_sum += sm.land_adj_degree;
            sum.land_deg_max = std::max<uint32_t>(sum.land_deg_max, sm.land_adj_degree);

            const bool is_island_flag = (rec.domain_flags & STATE_DOMAIN_ISLAND) != 0U;
            if (is_island_flag) ++sum.isolated_island_states;
            if (sm.land_adj_degree == 0U) ++sum.zero_land_deg_states;
            if (sm.land_adj_degree > 0U && sm.land_pass_degree == 0U) {
                sm.is_cliff_locked = true;
                ++sum.cliff_locked_land_states;
            }
            if (sm.intact_hex_count <= th.low_intact_hex_max) ++sum.low_intact_land_states;

            if (!is_island_flag && !is_arch && sm.area_cells < th.tiny_land_cells_max) {
                ++sum.tiny_land_non_island;
            }
            if (sm.area_cells > th.huge_land_cells_min) {
                ++sum.huge_land;
            }
            if (!is_island_flag && !is_arch &&
                sm.area_cells >= th.slender_min_cells &&
                sm.core_ratio < th.slender_core_ratio_max) {
                sm.is_slender = true;
                ++sum.slender_land_count;
            }
            if (!is_island_flag && !is_arch &&
                sm.area_cells >= th.low_compact_min_cells &&
                sm.compactness < th.low_compact_thresh) {
                sm.is_low_compact = true;
                ++sum.low_compact_count;
            }
            if (!is_arch && sm.aspect_ratio > th.high_aspect_thresh) {
                sm.is_high_aspect = true;
                ++sum.high_aspect_count;
            }

            if (std::abs(sm.centroid_lat_deg) < th.equator_lat_deg_max) {
                ++sum.eq_land_count;
                eq_grid_areas.push_back(sm.area_cells);
                eq_sph_areas.push_back(sm.sph_area_eq_cells);
            } else if (std::abs(sm.centroid_lat_deg) >= th.polar_lat_deg_min) {
                ++sum.pol_land_count;
                pol_grid_areas.push_back(sm.area_cells);
                pol_sph_areas.push_back(sm.sph_area_eq_cells);
            }
        }
    }

    sum.rep_dist_avg_deg = (n_states > 0U) ? (rep_dist_sum / static_cast<double>(n_states)) : 0.0;
    sum.deg_avg          = (n_states > 0U) ? (static_cast<double>(deg_sum) / static_cast<double>(n_states)) : 0.0;
    sum.land_deg_avg     = (sum.land_states > 0U) ? (static_cast<double>(land_deg_sum) / static_cast<double>(sum.land_states)) : 0.0;

    sum.land_area        = dsys_calc_dist_stats_04_fb(land_areas);
    sum.coastal_sea_area = dsys_calc_dist_stats_04_fb(coast_areas);
    sum.open_ocean_area  = dsys_calc_dist_stats_04_fb(open_areas);

    if (!eq_grid_areas.empty() && !pol_grid_areas.empty()) {
        const AreaDistStatsEvalST eq_g  = dsys_calc_dist_stats_04_fb(eq_grid_areas);
        const AreaDistStatsEvalST pol_g = dsys_calc_dist_stats_04_fb(pol_grid_areas);
        const AreaDistStatsEvalST eq_s  = dsys_calc_dist_stats_04_fb(eq_sph_areas);
        const AreaDistStatsEvalST pol_s = dsys_calc_dist_stats_04_fb(pol_sph_areas);
        sum.eq_grid_med  = eq_g.med_v;
        sum.pol_grid_med = pol_g.med_v;
        sum.eq_sph_med   = eq_s.med_v;
        sum.pol_sph_med  = pol_s.med_v;
        if (pol_s.med_v > 1.0e-6) {
            sum.eq_to_pol_sph_ratio = eq_s.med_v / pol_s.med_v;
        }
    }

    if (!land_cores.empty()) {
        sum.land_core_ratio_avg = std::accumulate(land_cores.begin(), land_cores.end(), 0.0) / static_cast<double>(land_cores.size());
        const AreaDistStatsEvalST cst = dsys_calc_dist_stats_04_fb(land_compacts);
        const AreaDistStatsEvalST ast = dsys_calc_dist_stats_04_fb(land_aspects);
        const AreaDistStatsEvalST ist = dsys_calc_dist_stats_04_fb(intact_vals);
        sum.land_compact_avg = cst.avg_v;
        sum.land_compact_p10 = cst.p10_v;
        sum.land_aspect_avg  = ast.avg_v;
        sum.land_aspect_p90  = ast.p90_v;
        sum.land_aspect_max  = ast.max_v;
        sum.intact_min       = static_cast<uint32_t>(std::llround(ist.min_v));
        sum.intact_p10       = ist.p10_v;
        sum.intact_med       = ist.med_v;
        sum.intact_max       = static_cast<uint32_t>(std::llround(ist.max_v));
    }

    // 陸路通行可能グラフ連結成分
    std::vector<uint8_t> lp_vis(n_states, 0U);
    uint32_t max_comp_sz = 0U;
    std::vector<uint32_t> q_lp;
    for (size_t s = 0U; s < n_states; ++s) {
        if (sum.per_state[s].is_ocean || lp_vis[s] != 0U) continue;
        ++sum.land_components_passable;
        lp_vis[s] = 1U;
        q_lp.clear();
        q_lp.push_back(static_cast<uint32_t>(s));
        size_t head = 0U;
        while (head < q_lp.size()) {
            const uint32_t cur = q_lp[head++];
            for (uint32_t nb : land_pass_adj[cur]) {
                if (lp_vis[nb] == 0U && !sum.per_state[nb].is_ocean) {
                    lp_vis[nb] = 1U;
                    q_lp.push_back(nb);
                }
            }
        }
        max_comp_sz = std::max<uint32_t>(max_comp_sz, static_cast<uint32_t>(q_lp.size()));
    }
    if (sum.land_states > 0U) {
        sum.largest_land_comp_pct = 100.0 * static_cast<double>(max_comp_sz) / static_cast<double>(sum.land_states);
    }

    // ワースト形状 Top 5 (陸ステート・非諸島を badness = aspect_ratio / max(0.15, compactness) + (is_slender ? 5.0 : 0.0) で順位付け)
    std::vector<StateShapeMetricsEvalST> land_candidates;
    for (const auto& sm : sum.per_state) {
        if (!sm.is_ocean && (sm.domain_flags & STATE_DOMAIN_ARCHIPELAGO) == 0U && sm.area_cells >= 2.0) {
            land_candidates.push_back(sm);
        }
    }
    auto badness = [](const StateShapeMetricsEvalST& sm) -> double {
        const double comp_pen = 1.0 / std::max(0.15, sm.compactness);
        const double core_pen = (sm.core_ratio < 0.05) ? 2.5 : (sm.core_ratio < 0.15 ? 1.2 : 0.0);
        return sm.aspect_ratio * comp_pen + core_pen;
    };
    std::sort(land_candidates.begin(), land_candidates.end(), [&](const StateShapeMetricsEvalST& a, const StateShapeMetricsEvalST& b) {
        return badness(a) > badness(b);
    });
    for (size_t i = 0U; i < std::min<size_t>(5U, land_candidates.size()); ++i) {
        sum.worst_shape_top5.push_back(land_candidates[i]);
    }

    // 軸6: 自動警告フラグ判定
    if (sum.header_mismatch_count > 0U || sum.record_mismatch_count > 0U ||
        sum.rep_invalid_count > 0U || sum.disconnected_non_arch_count > 0U) {
        sum.warnings.push_back("CONTRACT_ERR");
    }
    if (sum.eq_land_count > 0U && sum.pol_land_count > 0U &&
        sum.eq_to_pol_sph_ratio >= th.warn_polar_distortion_ratio) {
        sum.warnings.push_back("POLAR_DISTORTION");
    }
    if (sum.land_states > 0U &&
        static_cast<double>(sum.slender_land_count) / static_cast<double>(sum.land_states) > th.warn_slender_ratio) {
        sum.warnings.push_back("SLENDER_BANDS");
    }
    if (sum.land_states > 0U &&
        static_cast<double>(sum.high_aspect_count) / static_cast<double>(sum.land_states) > th.warn_high_aspect_ratio) {
        sum.warnings.push_back("HIGH_ASPECT_BANDS");
    }
    if (sum.cliff_locked_land_states > 0U) {
        sum.warnings.push_back("CLIFF_LOCKED_STATES");
    }
    if (sum.mixed_edge_pairs > 0U) {
        sum.warnings.push_back("MIXED_BORDER_EDGES");
    }
    if (sum.total_states > 0U &&
        static_cast<double>(sum.sea_states) / static_cast<double>(sum.total_states) > 0.65) {
        sum.warnings.push_back("SEA_HEAVY_BUDGET");
    }
    if (sum.land_states > 0U &&
        static_cast<double>(sum.low_intact_land_states) / static_cast<double>(sum.land_states) > th.warn_low_intact_ratio) {
        sum.warnings.push_back("LOW_INTACT_STATES");
    }
    if (sum.polar_only_states > 0U) {
        sum.warnings.push_back("POLAR_ROW_FRAGMENT");
    }
    if (sum.celestial_type == 10U || sum.celestial_type == 12U) {
        sum.warnings.push_back("MAP_COAST_PALETTE_NOTE");
    }

    return sum;
}

// ----------------------------------------------------------------------------
// 5. 画像描画補助 (5x7 ビットマップフォント・線分・円・PNG出力)
// ----------------------------------------------------------------------------
inline std::array<uint8_t, 7> dsys_glyph_5x7_04_fb(char ch) noexcept {
    if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - ('a' - 'A'));
    switch (ch) {
        case 'A': return {{0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}};
        case 'B': return {{0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}};
        case 'C': return {{0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}};
        case 'D': return {{0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E}};
        case 'E': return {{0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}};
        case 'F': return {{0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}};
        case 'G': return {{0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}};
        case 'H': return {{0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}};
        case 'I': return {{0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}};
        case 'J': return {{0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}};
        case 'K': return {{0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}};
        case 'L': return {{0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}};
        case 'M': return {{0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}};
        case 'N': return {{0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}};
        case 'O': return {{0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}};
        case 'P': return {{0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}};
        case 'Q': return {{0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}};
        case 'R': return {{0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}};
        case 'S': return {{0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}};
        case 'T': return {{0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}};
        case 'U': return {{0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}};
        case 'V': return {{0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}};
        case 'W': return {{0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11}};
        case 'X': return {{0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}};
        case 'Y': return {{0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}};
        case 'Z': return {{0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}};
        case '0': return {{0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}};
        case '1': return {{0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}};
        case '2': return {{0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F}};
        case '3': return {{0x1F, 0x02, 0x04, 0x06, 0x01, 0x11, 0x0E}};
        case '4': return {{0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}};
        case '5': return {{0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}};
        case '6': return {{0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}};
        case '7': return {{0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}};
        case '8': return {{0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}};
        case '9': return {{0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}};
        case ':': return {{0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x00}};
        case '-': return {{0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}};
        case '_': return {{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F}};
        case '.': return {{0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}};
        case '/': return {{0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10}};
        case '=': return {{0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00}};
        case '+': return {{0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00}};
        case '(': return {{0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02}};
        case ')': return {{0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08}};
        case ',': return {{0x00, 0x00, 0x00, 0x00, 0x04, 0x04, 0x08}};
        case '>': return {{0x10, 0x08, 0x04, 0x02, 0x04, 0x08, 0x10}};
        case '<': return {{0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02}};
        default:  return {{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}};
    }
}

inline void dsys_draw_pixel_04_fb(
    std::vector<uint8_t>& rgb,
    uint32_t w,
    uint32_t h,
    int32_t x,
    int32_t y,
    std::array<uint8_t, 3> col
) noexcept {
    if (x < 0 || y < 0 || static_cast<uint32_t>(x) >= w || static_cast<uint32_t>(y) >= h) return;
    const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 3U;
    rgb[idx + 0U] = col[0];
    rgb[idx + 1U] = col[1];
    rgb[idx + 2U] = col[2];
}

inline void dsys_draw_rect_fill_04_fb(
    std::vector<uint8_t>& rgb,
    uint32_t w,
    uint32_t h,
    int32_t x0,
    int32_t y0,
    int32_t rw,
    int32_t rh,
    std::array<uint8_t, 3> col
) noexcept {
    for (int32_t y = y0; y < y0 + rh; ++y) {
        for (int32_t x = x0; x < x0 + rw; ++x) {
            dsys_draw_pixel_04_fb(rgb, w, h, x, y, col);
        }
    }
}

inline void dsys_draw_text_04_fb(
    std::vector<uint8_t>& rgb,
    uint32_t w,
    uint32_t h,
    int32_t x0,
    int32_t y0,
    const std::string& text,
    int32_t scale,
    std::array<uint8_t, 3> fg,
    bool draw_bg = true
) noexcept {
    if (text.empty() || scale <= 0) return;
    if (draw_bg) {
        const int32_t bw = static_cast<int32_t>(text.size()) * 6 * scale + 4;
        const int32_t bh = 7 * scale + 4;
        dsys_draw_rect_fill_04_fb(rgb, w, h, x0 - 2, y0 - 2, bw, bh, {{14, 16, 22}});
    }
    int32_t cx = x0;
    for (char ch : text) {
        const auto rows = dsys_glyph_5x7_04_fb(ch);
        for (int gy = 0; gy < 7; ++gy) {
            const uint8_t bits = rows[static_cast<size_t>(gy)];
            for (int gx = 0; gx < 5; ++gx) {
                if (((bits >> (4 - gx)) & 1U) != 0U) {
                    dsys_draw_rect_fill_04_fb(rgb, w, h, cx + gx * scale, y0 + gy * scale, scale, scale, fg);
                }
            }
        }
        cx += 6 * scale;
    }
}

inline void dsys_draw_disk_04_fb(
    std::vector<uint8_t>& rgb,
    uint32_t w,
    uint32_t h,
    double cx,
    double cy,
    double rad,
    std::array<uint8_t, 3> col
) noexcept {
    const int32_t x0 = static_cast<int32_t>(std::floor(cx - rad));
    const int32_t x1 = static_cast<int32_t>(std::ceil(cx + rad));
    const int32_t y0 = static_cast<int32_t>(std::floor(cy - rad));
    const int32_t y1 = static_cast<int32_t>(std::ceil(cy + rad));
    const double r2 = rad * rad;
    for (int32_t y = y0; y <= y1; ++y) {
        for (int32_t x = x0; x <= x1; ++x) {
            const double dx = static_cast<double>(x) - cx;
            const double dy = static_cast<double>(y) - cy;
            if (dx * dx + dy * dy <= r2) {
                dsys_draw_pixel_04_fb(rgb, w, h, x, y, col);
            }
        }
    }
}

inline void dsys_draw_thick_line_04_fb(
    std::vector<uint8_t>& rgb,
    uint32_t w,
    uint32_t h,
    double x0,
    double y0,
    double x1,
    double y1,
    double half_w,
    std::array<uint8_t, 3> col
) noexcept {
    const double dx = x1 - x0;
    const double dy = y1 - y0;
    const double len = std::sqrt(dx * dx + dy * dy);
    const int32_t steps = std::max<int32_t>(1, static_cast<int32_t>(std::ceil(len * 1.5)));
    for (int32_t i = 0; i <= steps; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(steps);
        const double px = x0 + dx * t;
        const double py = y0 + dy * t;
        if (half_w <= 0.6) {
            dsys_draw_pixel_04_fb(rgb, w, h, static_cast<int32_t>(std::llround(px)), static_cast<int32_t>(std::llround(py)), col);
        } else {
            dsys_draw_disk_04_fb(rgb, w, h, px, py, half_w, col);
        }
    }
}

inline void dsys_cell_to_full_px_04_fb(
    int32_t col,
    int32_t row,
    int32_t W,
    int32_t H,
    uint32_t img_w,
    uint32_t img_h,
    double& out_px,
    double& out_py
) noexcept {
    const double span_x_step = static_cast<double>(W) + (1.0 / 6.0);
    const double span_y_step = static_cast<double>(H) + 1.0;
    const double x_step = static_cast<double>(col) + (((row & 1) != 0) ? 0.5 : 0.0);
    const double y_step = static_cast<double>((H - 1) - row);
    const double u = (x_step + (1.0 / 3.0)) / span_x_step;
    const double v = (y_step + 1.0) / span_y_step;
    out_px = u * static_cast<double>(img_w) - 0.5;
    out_py = (1.0 - v) * static_cast<double>(img_h) - 0.5;
}

inline bool dsys_write_png_file_04_fb(
    const std::filesystem::path& out_path,
    uint32_t w,
    uint32_t h,
    const std::vector<uint8_t>& rgb
) {
    std::vector<uint8_t> png_bytes;
    gsys_encode_png_rgb_03_fb(w, h, rgb, png_bytes);
    std::error_code ec;
    if (!out_path.parent_path().empty()) {
        std::filesystem::create_directories(out_path.parent_path(), ec);
    }
    std::ofstream ofs(out_path, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return false;
    ofs.write(reinterpret_cast<const char*>(png_bytes.data()), static_cast<std::streamsize>(png_bytes.size()));
    return static_cast<bool>(ofs);
}

// ----------------------------------------------------------------------------
// 6. 4種診断画像レンダリング
// ----------------------------------------------------------------------------
struct EvalRasterPixelCacheST {
    uint16_t st0       = 0U;
    uint16_t st_outer  = 0U;
    uint8_t  otype     = 0U;
    uint8_t  is_st_out = 0U;
    uint8_t  is_sp_riv = 0U;
    uint8_t  is_sp_val = 0U;
    uint8_t  st_sp_riv = 0U;
    uint8_t  st_sp_val = 0U;
    float    d_out_px  = 99.0f;
};

inline void dsys_render_tile_projection_04_fb(
    const PlanetLoadedArchiveEvalST& arch,
    int32_t W,
    int32_t H,
    uint32_t out_w,
    uint32_t out_h,
    double x_step_min,
    double x_step_span,
    double y_step_min,
    double y_step_span,
    std::vector<EvalRasterPixelCacheST>& out_cache
) {
    out_cache.resize(static_cast<size_t>(out_w) * static_cast<size_t>(out_h));
    const double hy_scale     = std::sqrt(3.0) * 0.5;
    const double inv_2sqrt3   = 1.0 / (2.0 * std::sqrt(3.0));
    const double spoke_len    = hy_scale;
    const double px_per_hex   = (static_cast<double>(out_w) / x_step_span) / 3.0;
    const double span_hx      = static_cast<double>(W) * 3.0;
    const double half_span_hx = 0.5 * span_hx;
    const double inv_60_rad   = 3.0 / std::numbers::pi;
    const double two_pi       = 2.0 * std::numbers::pi;

    std::array<double, 6> spoke_ux{}, spoke_uy{};
    for (int d = 0; d < 6; ++d) {
        const double ang = static_cast<double>(d) * (std::numbers::pi / 3.0);
        spoke_ux[d] = std::sin(ang);
        spoke_uy[d] = std::cos(ang);
    }

    auto wrap_mod = [](int32_t a, int32_t m) noexcept -> int32_t {
        const int32_t r = a % m;
        return (r < 0) ? (r + m) : r;
    };

    std::vector<double> hx_1d(out_w), x_step_1d(out_w);
    for (uint32_t px = 0U; px < out_w; ++px) {
        const double u = (static_cast<double>(px) + 0.5) / static_cast<double>(out_w);
        double xs = x_step_min + u * x_step_span;
        while (xs < -0.5) xs += static_cast<double>(W);
        while (xs >= static_cast<double>(W) - 0.5) xs -= static_cast<double>(W);
        x_step_1d[px] = xs;
        hx_1d[px] = xs * 3.0;
    }

    for (uint32_t py = 0U; py < out_h; ++py) {
        const double v = 1.0 - (static_cast<double>(py) + 0.5) / static_cast<double>(out_h);
        const double y_step = y_step_min + v * y_step_span;
        const double hy = y_step * hy_scale;
        const int32_t inv_r_est = static_cast<int32_t>(std::llrint(y_step));
        const size_t row_off = static_cast<size_t>(py) * static_cast<size_t>(out_w);

        for (uint32_t px = 0U; px < out_w; ++px) {
            const double hx = hx_1d[px];
            const double x_step = x_step_1d[px];
            double d2_0 = 1.0e30, d2_1 = 1.0e30;
            int32_t id_0 = 0, id_1 = 0;
            double cx_0 = 0.0, cy_0 = 0.0;

            for (int32_t dr = -2; dr <= 2; ++dr) {
                const int32_t inv_rk = std::clamp<int32_t>(inv_r_est + dr, 0, H - 1);
                const int32_t rrk = (H - 1) - inv_rk;
                const double oddk = ((rrk & 1) != 0) ? 1.0 : 0.0;
                const int32_t col_base = static_cast<int32_t>(std::llrint(x_step - 0.5 * oddk));
                const double cy_h = static_cast<double>(inv_rk) * hy_scale;
                const double dy = hy - cy_h;
                const double dy2 = dy * dy;

                for (int32_t dc = -1; dc <= 1; ++dc) {
                    const int32_t cck = wrap_mod(col_base + dc, W);
                    const int32_t cid = rrk * W + cck;
                    const double cx_h = (static_cast<double>(cck) + 0.5 * oddk) * 3.0;
                    double dx = hx - cx_h;
                    if (dx > half_span_hx) dx -= span_hx;
                    else if (dx < -half_span_hx) dx += span_hx;
                    const double d2 = dx * dx + dy2;
                    if (d2 < d2_0) {
                        if (cid != id_0) {
                            d2_1 = d2_0;
                            id_1 = id_0;
                        }
                        d2_0 = d2;
                        id_0 = cid;
                        cx_0 = hx - dx;
                        cy_0 = cy_h;
                    } else if (cid != id_0 && d2 < d2_1) {
                        d2_1 = d2;
                        id_1 = cid;
                    }
                }
            }

            const double rx = hx - cx_0;
            const double ry = hy - cy_0;
            double ang0 = std::atan2(rx, ry);
            if (ang0 < 0.0) ang0 += two_pi;
            const int32_t sec0 = std::clamp<int32_t>(static_cast<int32_t>(ang0 * inv_60_rad), 0, 5);
            const size_t base0 = static_cast<size_t>(id_0) * 6U;
            const uint16_t st_0 = arch.sector_states[base0 + static_cast<size_t>(sec0)];

            uint8_t otype = 0U;
            if (id_0 != id_1) {
                for (int d = 0; d < 6; ++d) {
                    if (arch.nbr_tbl[base0 + static_cast<size_t>(d)] == id_1) {
                        otype = static_cast<uint8_t>(unpack_outer_edge_type_st06(arch.packed_edges[base0 + static_cast<size_t>(d)]));
                        break;
                    }
                }
            }

            const int32_t rr1 = id_1 / W;
            const int32_t cc1 = id_1 % W;
            const double odd1 = ((rr1 & 1) != 0) ? 1.0 : 0.0;
            const double cx_1 = (static_cast<double>(cc1) + 0.5 * odd1) * 3.0;
            const double cy_1 = static_cast<double>((H - 1) - rr1) * hy_scale;
            double dx_1 = hx - cx_1;
            if (dx_1 > half_span_hx) dx_1 -= span_hx;
            else if (dx_1 < -half_span_hx) dx_1 += span_hx;
            const double dy_1 = hy - cy_1;
            double ang1 = std::atan2(dx_1, dy_1);
            if (ang1 < 0.0) ang1 += two_pi;
            const int32_t sec1 = std::clamp<int32_t>(static_cast<int32_t>(ang1 * inv_60_rad), 0, 5);
            const uint16_t st_outer = arch.sector_states[static_cast<size_t>(id_1) * 6U + static_cast<size_t>(sec1)];

            EvalRasterPixelCacheST cp{};
            cp.st0       = st_0;
            cp.st_outer  = st_outer;
            cp.otype     = otype;
            cp.is_st_out = (st_0 != st_outer) ? 1U : 0U;
            cp.d_out_px  = static_cast<float>((d2_1 - d2_0) * inv_2sqrt3 * px_per_hex);

            double d_riv_st = 1.0e9, d_val_st = 1.0e9, d_riv_in = 1.0e9, d_val_in = 1.0e9;
            for (int d = 0; d < 6; ++d) {
                const uint8_t sp_bt = static_cast<uint8_t>(unpack_spoke_edge_type_st06(arch.packed_edges[base0 + static_cast<size_t>(d)]));
                if (sp_bt == 0U) continue;
                const bool diff_sp = (arch.sector_states[base0 + static_cast<size_t>((d + 5) % 6)] !=
                                      arch.sector_states[base0 + static_cast<size_t>(d)]);
                const double proj = std::clamp(rx * spoke_ux[d] + ry * spoke_uy[d], 0.0, spoke_len);
                const double dxs = rx - proj * spoke_ux[d];
                const double dys = ry - proj * spoke_uy[d];
                const double d_px_s = std::sqrt(dxs * dxs + dys * dys) * px_per_hex;
                if (sp_bt == static_cast<uint8_t>(BorderEdgeType::MAJOR_RIVER)) {
                    if (diff_sp) d_riv_st = std::min(d_riv_st, d_px_s);
                    else d_riv_in = std::min(d_riv_in, d_px_s);
                } else if (sp_bt == static_cast<uint8_t>(BorderEdgeType::DEEP_VALLEY)) {
                    if (diff_sp) d_val_st = std::min(d_val_st, d_px_s);
                    else d_val_in = std::min(d_val_in, d_px_s);
                }
            }
            cp.st_sp_riv = (d_riv_st <= 1.45) ? 1U : 0U;
            cp.st_sp_val = (d_val_st <= 1.40) ? 1U : 0U;
            cp.is_sp_riv = (d_riv_in <= 0.65) ? 1U : 0U;
            cp.is_sp_val = (d_val_in <= 0.65) ? 1U : 0U;
            out_cache[row_off + px] = cp;
        }
    }
}

inline std::array<uint8_t, 3> dsys_lerp_color_04_fb(
    std::array<uint8_t, 3> a,
    std::array<uint8_t, 3> b,
    double t
) noexcept {
    const double u = std::clamp(t, 0.0, 1.0);
    return {{
        static_cast<uint8_t>(std::llround(a[0] * (1.0 - u) + b[0] * u)),
        static_cast<uint8_t>(std::llround(a[1] * (1.0 - u) + b[1] * u)),
        static_cast<uint8_t>(std::llround(a[2] * (1.0 - u) + b[2] * u))
    }};
}

inline bool dsys_render_state_eval_images_04_fb(
    const PlanetLoadedArchiveEvalST& arch,
    const PlanetStateEvalSummaryST& sum,
    const std::filesystem::path& out_dir,
    const StateEvalThresholdsST& th = StateEvalThresholdsST{}
) {
    const int32_t W = static_cast<int32_t>(sum.grid_w);
    const int32_t H = static_cast<int32_t>(sum.grid_h);
    const uint32_t fw = th.full_img_width;
    const uint32_t fh = th.full_img_height;

    const double full_x_span = static_cast<double>(W) + (1.0 / 6.0);
    const double full_y_span = static_cast<double>(H) + 1.0;

    std::vector<EvalRasterPixelCacheST> cache;
    dsys_render_tile_projection_04_fb(arch, W, H, fw, fh, -(1.0 / 3.0), full_x_span, -1.0, full_y_span, cache);

    const size_t n_px = static_cast<size_t>(fw) * static_cast<size_t>(fh);

    // ------------------------------------------------------------------------
    // 画像1: eval_state_quality_heatmap.png (形状・面積異常ヒートマップ)
    // ------------------------------------------------------------------------
    {
        std::vector<std::array<uint8_t, 3>> q_pal(sum.total_states, {{58, 128, 72}});
        for (size_t s = 0U; s < sum.total_states; ++s) {
            const auto& sm = sum.per_state[s];
            if (sm.is_ocean) {
                q_pal[s] = sm.is_coastal_sea ? std::array<uint8_t, 3>{{46, 84, 124}}
                                             : std::array<uint8_t, 3>{{24, 42, 74}};
            } else if (sm.is_cliff_locked) {
                q_pal[s] = {{255, 42, 42}};   // 断崖封鎖: 鮮赤
            } else if (sm.is_slender || sm.is_low_compact) {
                q_pal[s] = {{228, 48, 212}};  // 細長/低コンパクト: 鮮マゼンタ
            } else if (sm.is_high_aspect) {
                q_pal[s] = {{240, 88, 38}};   // 高アスペクト: 赤橙
            } else if ((sm.domain_flags & STATE_DOMAIN_ISLAND) == 0U &&
                       (sm.domain_flags & STATE_DOMAIN_ARCHIPELAGO) == 0U &&
                       sm.area_cells < th.tiny_land_cells_max) {
                q_pal[s] = {{48, 208, 218}};  // 極小陸: シアン
            } else if (sm.area_cells > th.huge_land_cells_min) {
                q_pal[s] = {{228, 196, 56}};  // 過大陸: 黄
            } else if ((sm.domain_flags & STATE_DOMAIN_ARCHIPELAGO) != 0U) {
                q_pal[s] = {{116, 194, 126}}; // 諸島: 淡緑
            }
        }

        std::vector<uint8_t> rgb(n_px * 3U);
        for (size_t i = 0U; i < n_px; ++i) {
            const auto& cp = cache[i];
            auto c = q_pal[cp.st0];
            if (cp.st_sp_riv != 0U || cp.st_sp_val != 0U) {
                c = {{255, 255, 255}};
            } else if (cp.is_st_out != 0U && cp.d_out_px <= 1.25f) {
                const bool b_sea = sum.per_state[cp.st0].is_ocean && sum.per_state[cp.st_outer].is_ocean;
                c = (cp.otype == 1U) ? std::array<uint8_t, 3>{{10, 12, 16}}
                    : (b_sea ? std::array<uint8_t, 3>{{70, 108, 148}} : std::array<uint8_t, 3>{{20, 22, 26}});
            }
            rgb[i * 3U + 0U] = c[0];
            rgb[i * 3U + 1U] = c[1];
            rgb[i * 3U + 2U] = c[2];
        }

        // 代表セル白点＆諸島ラベル強調
        for (const auto& sm : sum.per_state) {
            double px = 0.0, py = 0.0;
            dsys_cell_to_full_px_04_fb(sm.rep_col, sm.rep_row, W, H, fw, fh, px, py);
            const auto dot_c = sm.is_ocean ? std::array<uint8_t, 3>{{150, 185, 220}}
                                           : std::array<uint8_t, 3>{{245, 245, 245}};
            dsys_draw_disk_04_fb(rgb, fw, fh, px, py, sm.is_ocean ? 1.1 : 1.4, dot_c);
        }

        std::string hdr = sum.celestial_name + " QUALITY: GREEN=OK MAGENTA=SLENDER/LOWCOMP ORANGE=ASPECT CYAN=TINY YELLOW=HUGE";
        dsys_draw_text_04_fb(rgb, fw, fh, 10, 8, hdr, 2, {{240, 240, 240}});

        if (!dsys_write_png_file_04_fb(out_dir / "eval_state_quality_heatmap.png", fw, fh, rgb)) {
            return false;
        }
    }

    // ------------------------------------------------------------------------
    // 画像2: eval_strategic_graph.png (HoI4 隣接戦略グラフ)
    // ------------------------------------------------------------------------
    {
        std::vector<uint8_t> rgb(n_px * 3U);
        for (size_t i = 0U; i < n_px; ++i) {
            const auto& cp = cache[i];
            std::array<uint8_t, 3> c = sum.per_state[cp.st0].is_ocean
                ? std::array<uint8_t, 3>{{18, 28, 46}}
                : std::array<uint8_t, 3>{{44, 52, 46}};
            if (cp.is_st_out != 0U && cp.d_out_px <= 1.0f) {
                c = (cp.otype == 1U) ? std::array<uint8_t, 3>{{85, 115, 145}} : std::array<uint8_t, 3>{{28, 32, 34}};
            }
            rgb[i * 3U + 0U] = c[0];
            rgb[i * 3U + 1U] = c[1];
            rgb[i * 3U + 2U] = c[2];
        }

        const double half_w_px = 0.5 * static_cast<double>(fw);
        auto edge_style = [](uint8_t et, std::array<uint8_t, 3>& col, double& hw) {
            switch (static_cast<StatePrimaryEdgeType>(et)) {
                case StatePrimaryEdgeType::SEA_TO_SEA:         col = {{58, 92, 138}};  hw = 0.65; break;
                case StatePrimaryEdgeType::LAND_SEA_COAST:     col = {{72, 168, 214}}; hw = 0.75; break;
                case StatePrimaryEdgeType::OPEN_LAND:          col = {{96, 204, 108}}; hw = 0.90; break;
                case StatePrimaryEdgeType::MOUNTAIN_RIDGE:     col = {{238, 168, 48}}; hw = 1.20; break;
                case StatePrimaryEdgeType::BOTTLENECK_CHOKE:   col = {{246, 232, 74}}; hw = 1.30; break;
                case StatePrimaryEdgeType::BRIDGE_MAJOR_RIVER: col = {{52, 148, 255}}; hw = 1.40; break;
                case StatePrimaryEdgeType::BRIDGE_DEEP_VALLEY: col = {{198, 72, 248}}; hw = 1.40; break;
                case StatePrimaryEdgeType::BLOCKED_ESCARPMENT: col = {{248, 52, 52}};  hw = 1.55; break;
                default:                                       col = {{160, 160, 160}}; hw = 0.80; break;
            }
        };

        // 海エッジを先に描き、陸・障害エッジを上に重ねる
        for (int pass = 0; pass < 2; ++pass) {
            for (const StateEdgeST& e : arch.edges) {
                const bool is_sea_edge =
                    (e.primary_edge_type == static_cast<uint8_t>(StatePrimaryEdgeType::SEA_TO_SEA)) ||
                    (e.primary_edge_type == static_cast<uint8_t>(StatePrimaryEdgeType::LAND_SEA_COAST));
                if ((pass == 0 && !is_sea_edge) || (pass == 1 && is_sea_edge)) continue;
                const auto& a = sum.per_state[e.state_a];
                const auto& b = sum.per_state[e.state_b];
                double ax = 0.0, ay = 0.0, bx = 0.0, by = 0.0;
                dsys_cell_to_full_px_04_fb(a.rep_col, a.rep_row, W, H, fw, fh, ax, ay);
                dsys_cell_to_full_px_04_fb(b.rep_col, b.rep_row, W, H, fw, fh, bx, by);
                if (std::abs(bx - ax) > half_w_px) {
                    if (bx > ax) bx -= static_cast<double>(fw);
                    else         bx += static_cast<double>(fw);
                }
                std::array<uint8_t, 3> ec{};
                double hw = 0.8;
                edge_style(e.primary_edge_type, ec, hw);
                dsys_draw_thick_line_04_fb(rgb, fw, fh, ax, ay, bx, by, hw, ec);
            }
        }
        for (const auto& sm : sum.per_state) {
            double px = 0.0, py = 0.0;
            dsys_cell_to_full_px_04_fb(sm.rep_col, sm.rep_row, W, H, fw, fh, px, py);
            const auto nc = sm.is_ocean ? std::array<uint8_t, 3>{{130, 175, 225}}
                                        : (sm.is_cliff_locked ? std::array<uint8_t, 3>{{255, 60, 60}}
                                                              : std::array<uint8_t, 3>{{245, 245, 245}});
            dsys_draw_disk_04_fb(rgb, fw, fh, px, py, sm.is_ocean ? 1.5 : 2.1, nc);
        }

        std::string hdr = sum.celestial_name + " GRAPH: GREEN=OPEN BLUE=RIVER PURPLE=VALLEY RED=CLIFF ORANGE=RIDGE CYAN=COAST";
        dsys_draw_text_04_fb(rgb, fw, fh, 10, 8, hdr, 2, {{240, 240, 240}});

        if (!dsys_write_png_file_04_fb(out_dir / "eval_strategic_graph.png", fw, fh, rgb)) {
            return false;
        }
    }

    // ------------------------------------------------------------------------
    // 画像3: eval_spherical_area_distortion.png (球面実面積・極地歪みマップ)
    // ------------------------------------------------------------------------
    {
        auto sph_color = [](double sph_cells, bool is_ocean) -> std::array<uint8_t, 3> {
            if (is_ocean) {
                const double t = std::clamp(sph_cells / 250.0, 0.0, 1.0);
                return dsys_lerp_color_04_fb({{28, 74, 132}}, {{14, 24, 52}}, t);
            }
            // 赤道等価球面面積: <10 青, 10..25 シアン->緑, 25..70 緑, 70..130 黄, 130+ 赤
            if (sph_cells < 10.0) {
                return dsys_lerp_color_04_fb({{40, 72, 235}}, {{42, 198, 228}}, sph_cells / 10.0);
            }
            if (sph_cells < 30.0) {
                return dsys_lerp_color_04_fb({{42, 198, 228}}, {{62, 192, 86}}, (sph_cells - 10.0) / 20.0);
            }
            if (sph_cells < 75.0) {
                return dsys_lerp_color_04_fb({{62, 192, 86}}, {{232, 212, 58}}, (sph_cells - 30.0) / 45.0);
            }
            return dsys_lerp_color_04_fb({{232, 212, 58}}, {{235, 52, 42}}, (sph_cells - 75.0) / 100.0);
        };

        std::vector<std::array<uint8_t, 3>> s_pal(sum.total_states);
        for (size_t s = 0U; s < sum.total_states; ++s) {
            s_pal[s] = sph_color(sum.per_state[s].sph_area_eq_cells, sum.per_state[s].is_ocean);
        }

        std::vector<uint8_t> rgb(n_px * 3U);
        for (size_t i = 0U; i < n_px; ++i) {
            const auto& cp = cache[i];
            auto c = s_pal[cp.st0];
            if (cp.is_st_out != 0U && cp.d_out_px <= 1.15f) {
                c = (cp.otype == 1U) ? std::array<uint8_t, 3>{{12, 14, 18}} : std::array<uint8_t, 3>{{26, 28, 32}};
            }
            rgb[i * 3U + 0U] = c[0];
            rgb[i * 3U + 1U] = c[1];
            rgb[i * 3U + 2U] = c[2];
        }

        char buf[160]{};
        std::snprintf(buf, sizeof(buf), "%s SPHERICAL AREA EQ(CELLS): BLUE<10 GREEN=25-75 YELLOW=100 RED>150 RATIO=%.2fX",
                      sum.celestial_name.c_str(), sum.eq_to_pol_sph_ratio);
        dsys_draw_text_04_fb(rgb, fw, fh, 10, 8, buf, 2, {{245, 245, 245}});

        if (!dsys_write_png_file_04_fb(out_dir / "eval_spherical_area_distortion.png", fw, fh, rgb)) {
            return false;
        }
    }

    // ------------------------------------------------------------------------
    // 画像4: eval_border_audit_zoom.png (2x2 問題領域オートクロップ拡大)
    // ------------------------------------------------------------------------
    {
        const uint32_t tw = th.zoom_tile_width;
        const uint32_t th_px = th.zoom_tile_height;
        const uint32_t zw = tw * 2U;
        const uint32_t zh = th_px * 2U;
        std::vector<uint8_t> z_rgb(static_cast<size_t>(zw) * static_cast<size_t>(zh) * 3U, 0U);

        // タイル1中心: ワースト形状ステート (なければ最大面積陸ステート)
        int32_t c1 = W / 2, r1 = H / 2;
        uint16_t highlight_sid = INVALID_STATE_ID_U16;
        if (!sum.worst_shape_top5.empty()) {
            c1 = sum.worst_shape_top5[0].rep_col;
            r1 = sum.worst_shape_top5[0].rep_row;
            highlight_sid = sum.worst_shape_top5[0].state_id;
        }

        // タイル2中心: 20x15ブロック内で大河/深谷/挟み込みが最も密集するブロック
        const int32_t bsz = 20;
        const int32_t bw = std::max(1, W / bsz);
        const int32_t bh = std::max(1, H / bsz);
        std::vector<int32_t> blk_score(static_cast<size_t>(bw * bh), 0);
        for (size_t u = 0U; u < static_cast<size_t>(W) * static_cast<size_t>(H); ++u) {
            const int32_t r = static_cast<int32_t>(u) / W;
            const int32_t c = static_cast<int32_t>(u) % W;
            const int32_t br = std::min(bh - 1, r / bsz);
            const int32_t bc = std::min(bw - 1, c / bsz);
            int32_t sc = 0;
            for (int d = 0; d < 6; ++d) {
                const uint8_t p = arch.packed_edges[u * 6U + static_cast<size_t>(d)];
                const uint8_t ot = static_cast<uint8_t>(unpack_outer_edge_type_st06(p));
                const uint8_t st = static_cast<uint8_t>(unpack_spoke_edge_type_st06(p));
                if (st == 4U || st == 5U) sc += 3;
                if (ot == 6U || ot == 7U) sc += 1;
            }
            blk_score[static_cast<size_t>(br * bw + bc)] += sc;
        }
        int32_t best_blk = 0;
        for (size_t i = 1U; i < blk_score.size(); ++i) {
            if (blk_score[i] > blk_score[static_cast<size_t>(best_blk)]) best_blk = static_cast<int32_t>(i);
        }
        const int32_t c2 = std::clamp((best_blk % bw) * bsz + bsz / 2, 0, W - 1);
        const int32_t r2 = std::clamp((best_blk / bw) * bsz + bsz / 2, 12, std::max(12, H - 13));

        // タイル3中心: 極点行 (r=0 か r=H-1 で境界数/分割数が多い方)
        int32_t r0_cnt = 0, rh_cnt = 0;
        for (int32_t c = 0; c < W; ++c) {
            const size_t u0 = static_cast<size_t>(c);
            const size_t uh = static_cast<size_t>((H - 1) * W + c);
            if (arch.sector_states[u0 * 6U] != arch.sector_states[u0 * 6U + 3U]) ++r0_cnt;
            if (arch.sector_states[uh * 6U] != arch.sector_states[uh * 6U + 3U]) ++rh_cnt;
        }
        const int32_t r3 = (rh_cnt >= r0_cnt) ? std::max(14, H - 14) : 13;
        const int32_t c3 = W / 2;

        // タイル4中心: 諸島ステート または 最大次数ハブ陸ステート
        int32_t c4 = W / 3, r4 = H / 2;
        bool found_t4 = false;
        for (const auto& sm : sum.per_state) {
            if ((sm.domain_flags & STATE_DOMAIN_ARCHIPELAGO) != 0U) {
                c4 = sm.rep_col;
                r4 = sm.rep_row;
                found_t4 = true;
                break;
            }
        }
        if (!found_t4) {
            uint16_t best_deg = 0U;
            for (const auto& sm : sum.per_state) {
                if (!sm.is_ocean && sm.adj_degree >= best_deg) {
                    best_deg = sm.adj_degree;
                    c4 = sm.rep_col;
                    r4 = sm.rep_row;
                }
            }
        }

        struct ZoomTileSpec {
            uint32_t    tx;
            uint32_t    ty;
            int32_t     cc;
            int32_t     rc;
            const char* title;
            uint16_t    hl_sid;
        };
        const std::array<ZoomTileSpec, 4> tiles = {{
            {0U, 0U, c1, r1, "TL: WORST SHAPE STATE", highlight_sid},
            {1U, 0U, c2, r2, "TR: NATURAL BORDER HUB", INVALID_STATE_ID_U16},
            {0U, 1U, c3, r3, "BL: POLAR ROW AUDIT", INVALID_STATE_ID_U16},
            {1U, 1U, c4, r4, "BR: ARCHIPELAGO OR HUB", INVALID_STATE_ID_U16}
        }};

        std::vector<std::array<uint8_t, 3>> z_pal(sum.total_states);
        for (size_t s = 0U; s < sum.total_states; ++s) {
            if (sum.per_state[s].is_ocean) {
                z_pal[s] = sum.per_state[s].is_coastal_sea ? std::array<uint8_t, 3>{{64, 128, 178}}
                                                           : std::array<uint8_t, 3>{{26, 52, 96}};
            } else {
                const uint32_t hcol = static_cast<uint32_t>(s) * 2654435761U;
                z_pal[s] = {{
                    static_cast<uint8_t>(110U + ((hcol >> 0U) & 0x5FU)),
                    static_cast<uint8_t>(120U + ((hcol >> 8U) & 0x5FU)),
                    static_cast<uint8_t>(95U  + ((hcol >> 16U) & 0x5FU))
                }};
            }
        }

        const double span_xs = th.zoom_window_cols;
        const double hy_scale = std::sqrt(3.0) * 0.5;
        const double span_ys = (span_xs * (static_cast<double>(th_px) / static_cast<double>(tw))) * (1.0 / hy_scale);
        std::vector<EvalRasterPixelCacheST> tcache;

        for (const auto& tl : tiles) {
            const double xc = static_cast<double>(tl.cc) + (((tl.rc & 1) != 0) ? 0.5 : 0.0);
            const double yc = static_cast<double>((H - 1) - tl.rc);
            double ymin = std::clamp(yc - 0.5 * span_ys, -1.0, std::max(-1.0, static_cast<double>(H) - span_ys));
            dsys_render_tile_projection_04_fb(arch, W, H, tw, th_px, xc - 0.5 * span_xs, span_xs, ymin, span_ys, tcache);

            const uint32_t ox = tl.tx * tw;
            const uint32_t oy = tl.ty * th_px;
            for (uint32_t py = 0U; py < th_px; ++py) {
                for (uint32_t px = 0U; px < tw; ++px) {
                    const auto& cp = tcache[static_cast<size_t>(py) * static_cast<size_t>(tw) + static_cast<size_t>(px)];
                    auto c = z_pal[cp.st0];
                    if (tl.hl_sid != INVALID_STATE_ID_U16 && cp.st0 == tl.hl_sid) {
                        c = {{238, 92, 198}};
                    }
                    // 内部細線 (自然境界)
                    if (cp.is_sp_riv != 0U)      c = {{42, 132, 245}};
                    else if (cp.is_sp_val != 0U) c = {{172, 92, 224}};
                    else if (cp.is_st_out == 0U && cp.d_out_px <= 1.2f) {
                        if (cp.otype == 6U || cp.otype == 7U || cp.otype == 8U) c = {{168, 108, 48}};
                        else if (cp.otype == 2U) c = {{100, 104, 112}};
                    }
                    // ステート国境太線
                    if (cp.st_sp_riv != 0U)      c = {{240, 32, 42}};
                    else if (cp.st_sp_val != 0U) c = {{196, 36, 250}};
                    else if (cp.is_st_out != 0U && cp.d_out_px <= 1.9f) {
                        if (cp.otype == 1U)      c = {{10, 12, 18}};
                        else if (cp.otype == 6U || cp.otype == 7U || cp.otype == 8U) c = {{245, 148, 22}};
                        else if (sum.per_state[cp.st0].is_ocean && sum.per_state[cp.st_outer].is_ocean) c = {{130, 190, 245}};
                        else c = {{20, 22, 28}};
                    }
                    const size_t dst = (static_cast<size_t>(oy + py) * static_cast<size_t>(zw) + static_cast<size_t>(ox + px)) * 3U;
                    z_rgb[dst + 0U] = c[0];
                    z_rgb[dst + 1U] = c[1];
                    z_rgb[dst + 2U] = c[2];
                }
            }
            char tbuf[96]{};
            std::snprintf(tbuf, sizeof(tbuf), "%s (C=%d R=%d)", tl.title, tl.cc, tl.rc);
            dsys_draw_text_04_fb(z_rgb, zw, zh, static_cast<int32_t>(ox + 8U), static_cast<int32_t>(oy + 8U), tbuf, 2, {{245, 245, 245}});
        }

        // 2x2 仕切り線
        dsys_draw_rect_fill_04_fb(z_rgb, zw, zh, static_cast<int32_t>(tw - 1U), 0, 2, static_cast<int32_t>(zh), {{240, 240, 240}});
        dsys_draw_rect_fill_04_fb(z_rgb, zw, zh, 0, static_cast<int32_t>(th_px - 1U), static_cast<int32_t>(zw), 2, {{240, 240, 240}});

        if (!dsys_write_png_file_04_fb(out_dir / "eval_border_audit_zoom.png", zw, zh, z_rgb)) {
            return false;
        }
    }

    return true;
}

// ----------------------------------------------------------------------------
// 7. レポート＆CSV 書き出し
// ----------------------------------------------------------------------------
inline bool dsys_write_eval_reports_04_fb(
    const std::vector<PlanetStateEvalSummaryST>& summaries,
    const std::filesystem::path& out_dir
) {
    std::error_code ec;
    std::filesystem::create_directories(out_dir, ec);

    // CSV 出力
    {
        std::ofstream csv(out_dir / "state_eval_summary.csv", std::ios::trunc);
        if (!csv.is_open()) return false;
        csv << "folder,celestial_type,celestial_name,planet_id,exotic_flag,total_states,land_states,sea_states,"
            << "coastal_sea_states,open_ocean_states,total_edges,header_mismatch,record_mismatch,rep_invalid,"
            << "rep_not_intact,disconnected_non_arch,rep_dist_avg_deg,rep_dist_max_deg,"
            << "land_min,land_p10,land_med,land_p90,land_max,land_cv,coastal_med,open_ocean_med,"
            << "eq_land_cnt,pol_land_cnt,eq_grid_med,pol_grid_med,eq_sph_med,pol_sph_med,eq_to_pol_sph_ratio,"
            << "tiny_land_non_island,huge_land,tiny_sea,huge_sea,"
            << "core_ratio_avg,compact_avg,compact_p10,aspect_avg,aspect_p90,aspect_max,"
            << "slender_land,low_compact,high_aspect,nat_snap_pct,strong_snap_pct,river_util_pct,valley_util_pct,"
            << "sandwiched_cells,polar_cross_edges,polar_split_cells,polar_only_states,"
            << "land_land_pairs,mixed_edge_pairs,mixed_edge_ratio_pct,mixed_edge_pairs_raw,mixed_edge_raw_ratio_pct,"
            << "deg_avg,deg_max,land_deg_avg,land_deg_max,cliff_locked_states,land_pass_comps,largest_land_pct,"
            << "isolated_islands,zero_land_deg,archipelago_states,arch_max_comps,arch_max_span_deg,"
            << "intact_min,intact_p10,intact_med,intact_max,low_intact_states,warnings\n";

        for (const auto& s : summaries) {
            std::string warn_joined;
            for (size_t i = 0U; i < s.warnings.size(); ++i) {
                if (i > 0U) warn_joined += "|";
                warn_joined += s.warnings[i];
            }
            if (warn_joined.empty()) warn_joined = "NONE";
            char pid_hex[16]{};
            std::snprintf(pid_hex, sizeof(pid_hex), "0x%08X", s.planet_id);
            csv << s.folder_label << "," << s.celestial_type << "," << s.celestial_name << ","
                << pid_hex << "," << static_cast<unsigned>(s.exotic_flag) << ","
                << s.total_states << "," << s.land_states << "," << s.sea_states << ","
                << s.coastal_sea_states << "," << s.open_ocean_states << "," << s.total_edges << ","
                << s.header_mismatch_count << "," << s.record_mismatch_count << "," << s.rep_invalid_count << ","
                << s.rep_not_intact_count << "," << s.disconnected_non_arch_count << ","
                << s.rep_dist_avg_deg << "," << s.rep_dist_max_deg << ","
                << s.land_area.min_v << "," << s.land_area.p10_v << "," << s.land_area.med_v << ","
                << s.land_area.p90_v << "," << s.land_area.max_v << "," << s.land_area.cv << ","
                << s.coastal_sea_area.med_v << "," << s.open_ocean_area.med_v << ","
                << s.eq_land_count << "," << s.pol_land_count << ","
                << s.eq_grid_med << "," << s.pol_grid_med << ","
                << s.eq_sph_med << "," << s.pol_sph_med << "," << s.eq_to_pol_sph_ratio << ","
                << s.tiny_land_non_island << "," << s.huge_land << "," << s.tiny_sea << "," << s.huge_sea << ","
                << s.land_core_ratio_avg << "," << s.land_compact_avg << "," << s.land_compact_p10 << ","
                << s.land_aspect_avg << "," << s.land_aspect_p90 << "," << s.land_aspect_max << ","
                << s.slender_land_count << "," << s.low_compact_count << "," << s.high_aspect_count << ","
                << s.natural_snap_rate_pct << "," << s.strong_snap_rate_pct << ","
                << s.river_util_pct << "," << s.valley_util_pct << ","
                << s.sandwiched_cells << "," << s.polar_cross_state_edges << ","
                << s.polar_split_cells << "," << s.polar_only_states << ","
                << s.land_land_edge_pairs << "," << s.mixed_edge_pairs << "," << s.mixed_edge_ratio_pct << ","
                << s.mixed_edge_pairs_raw << "," << s.mixed_edge_raw_ratio_pct << ","
                << s.deg_avg << "," << s.deg_max << "," << s.land_deg_avg << "," << s.land_deg_max << ","
                << s.cliff_locked_land_states << "," << s.land_components_passable << ","
                << s.largest_land_comp_pct << "," << s.isolated_island_states << "," << s.zero_land_deg_states << ","
                << s.archipelago_states << "," << s.archipelago_max_comps << "," << s.archipelago_max_span_deg << ","
                << s.intact_min << "," << s.intact_p10 << "," << s.intact_med << "," << s.intact_max << ","
                << s.low_intact_land_states << "," << warn_joined << "\n";
        }
    }

    // 詳細テキストレポート出力
    std::ofstream rep(out_dir / "state_eval_report.txt", std::ios::trunc);
    if (!rep.is_open()) return false;
    auto line = [&](const char* fmt, auto... args) {
        char buf[1024]{};
        std::snprintf(buf, sizeof(buf), fmt, args...);
        rep << buf << "\n";
    };

    rep << "================================================================================\n";
    rep << " D_system State Evaluation Report (16 Celestials Production Archive Audit)\n";
    rep << "================================================================================\n\n";

    rep << "[1] Contract & Basic Overview\n";
    rep << "Folder               | PlanetID   | St(L/CS/OO)      | Edges | HdrM RecM RepI RepNI Dis IslAnx | RepDeg(Avg/Max)\n";
    rep << "---------------------+------------+------------------+-------+---------------------------------+----------------\n";
    for (const auto& s : summaries) {
        line("%-20s | 0x%08X | %4u(%4u/%3u/%3u) | %5u | %4u %4u %4u %5u %3u %6u | %5.2f / %5.2f",
             s.folder_label.c_str(), s.planet_id,
             s.total_states, s.land_states, s.coastal_sea_states, s.open_ocean_states,
             s.total_edges,
             s.header_mismatch_count, s.record_mismatch_count, s.rep_invalid_count,
             s.rep_not_intact_count, s.disconnected_non_arch_count, s.coastal_islet_annex_count,
             s.rep_dist_avg_deg, s.rep_dist_max_deg);
    }

    rep << "\n[2] Area Distribution & Spherical Latitude Distortion (Cells)\n";
    rep << "Folder               | Land(Min/Med/P90/Max,CV)      | SeaMed(CS/OO) | EqSph/PolSph (Ratio) | Outl(TL/HL/TS/HS)\n";
    rep << "---------------------+-------------------------------+---------------+----------------------+------------------\n";
    for (const auto& s : summaries) {
        line("%-20s | %4.1f/%5.1f/%5.1f/%5.1f (%.2f) | %5.1f / %5.1f | %5.1f / %5.1f (%5.2fx) | %3u / %2u / %2u / %2u",
             s.folder_label.c_str(),
             s.land_area.min_v, s.land_area.med_v, s.land_area.p90_v, s.land_area.max_v, s.land_area.cv,
             s.coastal_sea_area.med_v, s.open_ocean_area.med_v,
             s.eq_sph_med, s.pol_sph_med, s.eq_to_pol_sph_ratio,
             s.tiny_land_non_island, s.huge_land, s.tiny_sea, s.huge_sea);
    }

    rep << "\n[3] Shape Quality & Border Alignment / Polar Audit\n";
    rep << "Folder               | CoreAvg Comp(Avg/P10) Asp(Avg/Max) | Slnd LowC HiAsp | NatSnap StrSnap RivU% ValU% | MixEdg(Eff/Raw,%)     | Sandw PolEdge PolSpl PolSt\n";
    rep << "---------------------+------------------------------------+-----------------+-----------------------------+-----------------------+---------------------------\n";
    for (const auto& s : summaries) {
        line("%-20s |  %.2f   %.2f / %.2f  %.2f/%5.1f | %4u %4u %5u |  %5.1f%%  %5.1f%% %4.1f%% %4.1f%% | %4u/%4u (%5.2f%%)    | %5u %7u %6u %5u",
             s.folder_label.c_str(),
             s.land_core_ratio_avg, s.land_compact_avg, s.land_compact_p10,
             s.land_aspect_avg, s.land_aspect_max,
             s.slender_land_count, s.low_compact_count, s.high_aspect_count,
             s.natural_snap_rate_pct, s.strong_snap_rate_pct, s.river_util_pct, s.valley_util_pct,
             s.mixed_edge_pairs, s.mixed_edge_pairs_raw, s.mixed_edge_ratio_pct,
             s.sandwiched_cells, s.polar_cross_state_edges, s.polar_split_cells, s.polar_only_states);
    }

    rep << "\n[4] HoI4 Strategic Graph & Playability + Warnings\n";
    rep << "Folder               | Deg(All/L) | Edges(Open/Riv/Val/Clf/Rdg/Btl/Cst/Sea)   | ClfLk LComp MaxC% Iso Arch(MaxC/Deg) | Intact(Min/Med/Max,<=3) | Warnings\n";
    rep << "---------------------+------------+-------------------------------------------+--------------------------------------+-------------------------+---------\n";
    for (const auto& s : summaries) {
        std::string w;
        for (size_t i = 0U; i < s.warnings.size(); ++i) {
            if (i > 0U) w += ",";
            w += s.warnings[i];
        }
        if (w.empty()) w = "NONE";
        line("%-20s | %4.1f/%4.1f  | %4u/%3u/%3u/%3u/%3u/%3u/%4u/%4u        | %5u %5u %4.0f%% %3u %4u(%2u/%4.1f)  | %3u / %5.1f / %4u (%3u) | %s",
             s.folder_label.c_str(), s.deg_avg, s.land_deg_avg,
             s.edge_type_counts[0], s.edge_type_counts[4], s.edge_type_counts[5],
             s.edge_type_counts[6], s.edge_type_counts[7], s.edge_type_counts[8],
             s.edge_type_counts[1], s.edge_type_counts[2],
             s.cliff_locked_land_states, s.land_components_passable, s.largest_land_comp_pct,
             s.isolated_island_states, s.archipelago_states, s.archipelago_max_comps, s.archipelago_max_span_deg,
             s.intact_min, s.intact_med, s.intact_max, s.low_intact_land_states,
             w.c_str());
    }

    rep << "\n[5] Worst Shape Land States Top 5 per Celestial\n";
    for (const auto& s : summaries) {
        rep << "  * " << s.folder_label << ":\n";
        for (const auto& ws : s.worst_shape_top5) {
            line("      sid=%4u area=%5.1fc core=%.2f comp=%.2f asp=%.2f rep=(%3d,%3d) intact=%3u split=%2u dom=0x%02X",
                 ws.state_id, ws.area_cells, ws.core_ratio, ws.compactness, ws.aspect_ratio,
                 ws.rep_col, ws.rep_row, ws.intact_hex_count, ws.split_hex_count, ws.domain_flags);
        }
    }

    return true;
}

#endif // D_SYSTEM_04_FB_STATE_EVAL_ANALYZER_HPP
