// Copyright (C) 2026 TT-taste. All rights reserved.

#include "ST/00_PUB_celestial_physics.hpp"
#include "ST/01_PUB_celestial_biome.hpp"
#include "ST/02_PUB_blender_pipeline.hpp"
#include "ST/03_PUB_pipe.hpp"
#include "ST/04_PUB_output_geometry.hpp"
#include "ST/05_PUB_lod_pipeline.hpp"
#include "ST/07_PUB_state_partition.hpp"
#include "ST/10_PUB_unique_celestial.hpp"

#include "(FB_S01_L00)_celestial_io_input.hpp"
#include "B_system/01_SYS_output_runner.hpp"
#include "C_system/01_SYS_process_runner.hpp"
#include "E_system/01_SYS_lod_runner.hpp"
#include "U_system/01_SYS_unique_celestial_runner.hpp"
#include "U_system/FB/05_FB_unique_blender_sculptor.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <queue>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

namespace {

constexpr float PI_F = 3.14159265358979323846f;

void print_usage(const char* prog_name) {
    std::printf(
        "================================================================================\n"
        " Unique_Planet_Tool - Thin RAW-to-Diorama SYS Driver (B_system -> C_system)\n"
        "================================================================================\n"
        "Usage:\n"
        "  %s --raw-dir <dir> --out-dir <dir> [options]\n\n"
        "Options:\n"
        "  --raw-dir <dir>        Input directory containing planet_coords.bin,\n"
        "                         planet_biome_master.bin, planet_river_edges.bin\n"
        "  --out-dir <dir>        Output directory for planet_texture.webp,\n"
        "                         planet_diorama.glb, preview/closeup PNGs\n"
        "  --celestial-type <1..16> Celestial class ID (default: 1)\n"
        "  --celestial-num <1..999> Celestial number for filename prefix 天体<NN>_ (default: celestial-type)\n"
        "  --planet-name <name>   Planet label for logs/filename prefix (default: UniquePlanet)\n"
        "  --seed <hex_or_dec>    32-bit seed for texture noise (default: 0xE4771001)\n"
        "  --width <W>            Grid width  (0 = auto square from planet_coords.bin)\n"
        "  --height <H>           Grid height (0 = auto square from planet_coords.bin)\n"
        "  --tex-scale <1..64>    Texture subpixel scale (default: 12)\n"
        "  --patch-csv <file>     Apply deterministic terrain patch CSV\n"
        "  --anchor-csv <file>    Apply state/portal anchor override CSV\n"
        "  --fixed-states <file>  Use fixed_states.bin (bypass random partitioning)\n"
        "  --verify-chokepoints   Verify Earth 17 waterways & isthmuses topology\n"
        "  --sculpt-csv <file>    Apply Blender bmesh vertex sculpting CSV (U_system FB5)\n"
        "  --refine-surface       Synthesize organic bathymetry/rivers WebP surface\n"
        "  --export-usb2          Export 'UST1'/'USB2'/'UAO1' & QA metrics via U_system\n"
        "  --export-lod           Run boundary-locked E_system LOD decimation to lod/\n"
        "  --preview-only         Run U_system -> B_system -> C_system only, skip E..J\n"
        "  -h, --help             Show this help message\n"
        "================================================================================\n",
        prog_name != nullptr ? prog_name : "Unique_Planet_Tool.exe"
    );
}

void populate_sphere_and_slope(
    uint16_t w,
    uint16_t h,
    CelestialPhysicalFieldViewST& field
) noexcept {
    const float inv_w = 1.0f / static_cast<float>(std::max<uint16_t>(1U, w));
    const float inv_h = 1.0f / static_cast<float>(std::max<uint16_t>(1U, h));

    for (uint16_t r = 0U; r < h; ++r) {
        const float row_stagger = ((r & 1U) != 0U) ? 0.5f : 0.0f;
        const float v = std::clamp((static_cast<float>(r) + 0.5f) * inv_h, 0.001f, 0.999f);
        const float lat = (0.5f - v) * PI_F;
        const float cos_lat = std::cos(lat);
        const float sin_lat = std::sin(lat);

        for (uint16_t c = 0U; c < w; ++c) {
            const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(w) + static_cast<size_t>(c);
            const float u = (static_cast<float>(c) + row_stagger + 0.5f) * inv_w;
            const float lon = (u * 2.0f - 1.0f) * PI_F;

            const float x = cos_lat * std::cos(lon);
            const float y = sin_lat;
            const float z = cos_lat * std::sin(lon);

            field.nx[idx] = x;
            field.ny[idx] = y;
            field.nz[idx] = z;
            field.lat_mrad[idx] = static_cast<int16_t>(std::lround(lat * 1000.0f));
            field.lon_mrad[idx] = static_cast<int16_t>(std::lround(lon * 1000.0f));

            const float sub_rad = std::acos(std::clamp(x, -1.0f, 1.0f));
            field.substellar_mrad[idx] = static_cast<uint16_t>(
                std::clamp<int32_t>(static_cast<int32_t>(std::lround(sub_rad * 1000.0f)), 0, 3142)
            );
        }
    }

    const int32_t iw = static_cast<int32_t>(w);
    const int32_t ih = static_cast<int32_t>(h);
    const float run_m = std::max(1000.0f, field.slope_reference_run_m);
    for (int32_t r = 0; r < ih; ++r) {
        for (int32_t c = 0; c < iw; ++c) {
            const size_t idx = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
            const int32_t z0 = field.elevation_m[idx];
            int32_t max_dz = 0;
            for (int32_t d = 0; d < 6; ++d) {
                const int32_t nidx = hex_row_stagger_neighbor_index_st04(c, r, d, iw, ih);
                if (nidx >= 0) {
                    const int32_t dz = std::abs(z0 - static_cast<int32_t>(field.elevation_m[static_cast<size_t>(nidx)]));
                    if (dz > max_dz) {
                        max_dz = dz;
                    }
                }
            }
            const int32_t pm = static_cast<int32_t>((static_cast<float>(max_dz) * 1000.0f) / run_m);
            field.slope_permille[idx] = static_cast<uint16_t>(std::clamp(pm, 0, 65535));
        }
    }
}

void synthesize_climate_channels(
    uint8_t celestial_type,
    uint16_t w,
    uint16_t h,
    CelestialPhysicalFieldViewST& field
) noexcept {
    const size_t total = static_cast<size_t>(w) * static_cast<size_t>(h);
    for (size_t i = 0; i < total; ++i) {
        const uint8_t raw_b = field.biome_id[i];
        const uint8_t bid   = static_cast<uint8_t>(raw_b & 0x7FU);
        const bool is_rad   = ((raw_b & BIOME_FLARE_RADIATION_MASK) != 0U);
        const float abs_lat_deg =
            std::abs(static_cast<float>(field.lat_mrad[i])) * (180.0f / (PI_F * 1000.0f));
        const float elev_m = static_cast<float>(field.elevation_m[i]);

        float t_u8 = 128.0f;
        float m_u8 = 128.0f;
        uint8_t volc_u8 = 0U;
        uint8_t sub_u8  = 0U;

        if (celestial_type == 1U) {
            switch (bid) {
                case 1:
                case 2:
                case 3:
                    t_u8 = std::clamp(220.0f - 1.9f * abs_lat_deg, 45.0f, 225.0f);
                    m_u8 = 220.0f;
                    break;
                case 4: // Sandy Beach Coast
                    t_u8 = std::clamp(210.0f - 1.5f * abs_lat_deg, 70.0f, 220.0f);
                    m_u8 = 115.0f;
                    break;
                case 5: // Cliff Coast
                    t_u8 = std::clamp(185.0f - 1.4f * abs_lat_deg, 55.0f, 200.0f);
                    m_u8 = 120.0f;
                    break;
                case 6: // Delta Wetland
                    t_u8 = std::clamp(210.0f - 1.4f * abs_lat_deg, 75.0f, 220.0f);
                    m_u8 = 185.0f;
                    break;
                case 7: // Tropical Rainforest
                    t_u8 = std::clamp(225.0f - 0.8f * abs_lat_deg, 175.0f, 232.0f);
                    m_u8 = 225.0f;
                    break;
                case 8: // Temperate Forest (keep t_u8 >= 62 to avoid false polar snow)
                    t_u8 = std::clamp(172.0f - 1.1f * abs_lat_deg, 62.0f, 185.0f);
                    m_u8 = 165.0f;
                    break;
                case 9: // Savanna / Steppe / Tundra
                    t_u8 = std::clamp(195.0f - 1.45f * abs_lat_deg, 56.0f, 205.0f);
                    m_u8 = 104.0f;
                    break;
                case 10: // Erg Dune Desert
                    t_u8 = std::clamp(225.0f - 1.1f * abs_lat_deg, 115.0f, 235.0f);
                    m_u8 = 42.0f;
                    break;
                case 11: // Orogenic Alpine (natural snowline above ~2300m)
                    t_u8 = std::clamp(140.0f - 0.9f * abs_lat_deg - std::max(0.0f, elev_m - 1500.0f) * 0.022f, 44.0f, 150.0f);
                    m_u8 = 95.0f;
                    break;
                case 12: // Polar Ice Sheet
                    t_u8 = 14.0f;
                    m_u8 = 90.0f;
                    break;
                case 13: // Polar Sea Ice
                    t_u8 = 18.0f;
                    m_u8 = 140.0f;
                    break;
                default:
                    t_u8 = std::clamp(200.0f - 1.5f * abs_lat_deg, 55.0f, 210.0f);
                    m_u8 = 128.0f;
                    break;
            }
        } else if (celestial_type == 7U) { // Martian (ID 49..56)
            t_u8 = std::clamp(180.0f - 1.7f * abs_lat_deg, 18.0f, 195.0f);
            m_u8 = 24.0f;
            if (bid == 54U) {
                volc_u8 = 150U;
                sub_u8  = 40U;
            } else if (bid == 55U) {
                sub_u8 = 145U;
            } else if (bid == 56U) {
                sub_u8 = 210U;
            } else if (bid == 52U) {
                sub_u8 = 70U;
            } else if (bid == 50U) {
                sub_u8 = 80U;
            } else {
                sub_u8 = 55U;
            }
        } else if (celestial_type == 8U) { // Mercurian / Moon (ID 57..63)
            t_u8 = std::clamp(190.0f - 1.8f * abs_lat_deg, 16.0f, 210.0f);
            m_u8 = 8.0f;
            if (bid == 60U) {
                sub_u8 = 135U;
            } else if (bid == 63U) {
                sub_u8 = 160U;
            } else if (bid == 58U) {
                sub_u8 = 75U;
            } else {
                sub_u8 = 20U;
            }
        } else {
            t_u8 = std::clamp(220.0f - 2.0f * abs_lat_deg, 20.0f, 240.0f);
            m_u8 = 128.0f;
        }

        const uint8_t tu = static_cast<uint8_t>(std::clamp(std::lround(t_u8), 0L, 255L));
        const uint8_t mu = static_cast<uint8_t>(std::clamp(std::lround(m_u8), 0L, 255L));
        field.temperature_u8[i] = tu;
        field.moisture_u8[i]    = mu;
        field.temp_k[i]         = 190.0f + (static_cast<float>(tu) / 255.0f) * 140.0f;
        field.humidity[i]       = static_cast<float>(mu) / 255.0f;
        field.volcanic_u8[i]    = volc_u8;
        field.sublimation_u8[i] = sub_u8;
        field.radiation_u8[i]   = is_rad ? 220U : 0U;
        field.radiation_dose[i] = is_rad ? 1.0f : 0.0f;
    }
}

bool is_polar_ice_for_river(uint8_t celestial_type, uint8_t raw_biome_id) noexcept {
    const uint8_t b = static_cast<uint8_t>(raw_biome_id & 0x7FU);
    if (celestial_type == 1U) {
        return (b == 12U || b == 13U);
    }
    if (celestial_type == 2U) {
        return (b == 20U);
    }
    return false;
}

void reconstruct_river_dag_from_edges(
    uint16_t w,
    uint16_t h,
    uint8_t celestial_type,
    const std::vector<uint8_t>& in_river_edges,
    CelestialPhysicalFieldViewST& field,
    uint32_t& out_sym_edge_count,
    uint32_t& out_river_cells
) {
    const int32_t iw = static_cast<int32_t>(w);
    const int32_t ih = static_cast<int32_t>(h);
    const size_t total = static_cast<size_t>(iw) * static_cast<size_t>(ih);

    std::vector<uint8_t> sym_mask(total, 0U);
    for (int32_t r = 0; r < ih; ++r) {
        for (int32_t c = 0; c < iw; ++c) {
            const size_t u = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
            const uint8_t m = in_river_edges[u];
            if (m == 0U) {
                continue;
            }
            if (is_polar_ice_for_river(celestial_type, field.biome_id[u])) {
                continue;
            }
            for (int32_t d = 0; d < 6; ++d) {
                if ((m & static_cast<uint8_t>(1U << static_cast<uint32_t>(d))) == 0U) {
                    continue;
                }
                const int32_t v = hex_row_stagger_neighbor_index_st04(c, r, d, iw, ih);
                if (v < 0 || static_cast<size_t>(v) == u) {
                    continue;
                }
                if (is_polar_ice_for_river(celestial_type, field.biome_id[static_cast<size_t>(v)])) {
                    continue;
                }
                const int32_t vr = v / iw;
                const int32_t vc = v % iw;
                int32_t opp_d = hex_oddq_opposite_dir_st04(d);
                if (hex_row_stagger_neighbor_index_st04(vc, vr, opp_d, iw, ih) != static_cast<int32_t>(u)) {
                    opp_d = -1;
                    for (int32_t d2 = 0; d2 < 6; ++d2) {
                        if (hex_row_stagger_neighbor_index_st04(vc, vr, d2, iw, ih) == static_cast<int32_t>(u)) {
                            opp_d = d2;
                            break;
                        }
                    }
                }
                if (opp_d < 0) {
                    continue;
                }
                sym_mask[u] |= static_cast<uint8_t>(1U << static_cast<uint32_t>(d));
                sym_mask[static_cast<size_t>(v)] |= static_cast<uint8_t>(1U << static_cast<uint32_t>(opp_d));
            }
        }
    }

    out_sym_edge_count = 0U;
    out_river_cells = 0U;
    for (size_t u = 0; u < total; ++u) {
        field.flow_accum[u] = 0.0f;
        field.downslope_index[u] = -1;
        field.downslope_dir[u] = 255U;
        if (sym_mask[u] != 0U) {
            ++out_river_cells;
            for (int32_t d = 0; d < 6; ++d) {
                if ((sym_mask[u] & static_cast<uint8_t>(1U << static_cast<uint32_t>(d))) != 0U) {
                    ++out_sym_edge_count;
                }
            }
        }
    }
    out_sym_edge_count /= 2U;

    const int16_t base_z = field.hydrology_base_level_m;
    const float init_flow = std::max(10.0f, field.hydrology_flow_threshold + 2.0f);

    std::vector<uint8_t> comp_visited(total, 0U);
    std::vector<int32_t> parent(total, -1);
    std::vector<uint8_t> parent_dir(total, 255U);
    std::vector<size_t> comp_nodes;
    std::vector<size_t> bfs_order;
    std::queue<size_t> q;

    for (size_t seed_u = 0; seed_u < total; ++seed_u) {
        if (sym_mask[seed_u] == 0U || comp_visited[seed_u] != 0U) {
            continue;
        }
        comp_nodes.clear();
        bfs_order.clear();
        comp_visited[seed_u] = 1U;
        q.push(seed_u);

        while (!q.empty()) {
            const size_t u = q.front();
            q.pop();
            comp_nodes.push_back(u);

            const int32_t ur = static_cast<int32_t>(u / static_cast<size_t>(iw));
            const int32_t uc = static_cast<int32_t>(u % static_cast<size_t>(iw));
            for (int32_t d = 0; d < 6; ++d) {
                if ((sym_mask[u] & static_cast<uint8_t>(1U << static_cast<uint32_t>(d))) == 0U) {
                    continue;
                }
                const int32_t v = hex_row_stagger_neighbor_index_st04(uc, ur, d, iw, ih);
                if (v >= 0 && comp_visited[static_cast<size_t>(v)] == 0U) {
                    comp_visited[static_cast<size_t>(v)] = 1U;
                    q.push(static_cast<size_t>(v));
                }
            }
        }

        // Seed downstream BFS from all sea/below-base sinks in component, or lowest land cell
        std::vector<size_t> roots;
        for (size_t u : comp_nodes) {
            if (field.elevation_m[u] <= base_z) {
                roots.push_back(u);
            }
        }
        if (roots.empty()) {
            size_t min_u = comp_nodes[0];
            for (size_t u : comp_nodes) {
                if (field.elevation_m[u] < field.elevation_m[min_u]) {
                    min_u = u;
                }
            }
            roots.push_back(min_u);
        }

        for (size_t u : comp_nodes) {
            comp_visited[u] = 2U; // queued/unassigned mark reset for DAG BFS
        }
        for (size_t rt : roots) {
            comp_visited[rt] = 3U;
            parent[rt] = -1;
            parent_dir[rt] = 255U;
            bfs_order.push_back(rt);
            q.push(rt);
        }

        while (!q.empty()) {
            const size_t u = q.front();
            q.pop();
            const int32_t ur = static_cast<int32_t>(u / static_cast<size_t>(iw));
            const int32_t uc = static_cast<int32_t>(u % static_cast<size_t>(iw));
            for (int32_t d = 0; d < 6; ++d) {
                if ((sym_mask[u] & static_cast<uint8_t>(1U << static_cast<uint32_t>(d))) == 0U) {
                    continue;
                }
                const int32_t v_i = hex_row_stagger_neighbor_index_st04(uc, ur, d, iw, ih);
                if (v_i < 0) {
                    continue;
                }
                const size_t v = static_cast<size_t>(v_i);
                if (comp_visited[v] == 3U) {
                    continue;
                }
                comp_visited[v] = 3U;
                parent[v] = static_cast<int32_t>(u);
                // Find direction from v to u
                const int32_t vr = static_cast<int32_t>(v / static_cast<size_t>(iw));
                const int32_t vc = static_cast<int32_t>(v % static_cast<size_t>(iw));
                int32_t d_vu = hex_oddq_opposite_dir_st04(d);
                if (hex_row_stagger_neighbor_index_st04(vc, vr, d_vu, iw, ih) != static_cast<int32_t>(u)) {
                    for (int32_t d2 = 0; d2 < 6; ++d2) {
                        if (hex_row_stagger_neighbor_index_st04(vc, vr, d2, iw, ih) == static_cast<int32_t>(u)) {
                            d_vu = d2;
                            break;
                        }
                    }
                }
                parent_dir[v] = static_cast<uint8_t>(d_vu);
                bfs_order.push_back(v);
                q.push(v);
            }
        }

        // Accumulate flow upstream -> downstream in reverse BFS order
        for (size_t u : bfs_order) {
            field.flow_accum[u] = init_flow;
        }
        for (size_t k = bfs_order.size(); k > 0U; --k) {
            const size_t u = bfs_order[k - 1U];
            const int32_t p = parent[u];
            if (p >= 0) {
                field.flow_accum[static_cast<size_t>(p)] += field.flow_accum[u];
                field.downslope_index[u] = p;
                field.downslope_dir[u]   = parent_dir[u];
            }
        }

        // For an endorheic land sink (elevation > base_z) that has no downstream parent,
        // keep its edge representation intact by linking to its highest-flow neighbor inside comp
        for (size_t rt : roots) {
            if (field.elevation_m[rt] > base_z && field.downslope_index[rt] < 0) {
                const int32_t rtr = static_cast<int32_t>(rt / static_cast<size_t>(iw));
                const int32_t rtc = static_cast<int32_t>(rt % static_cast<size_t>(iw));
                int32_t best_nb = -1;
                uint8_t best_d  = 255U;
                float best_flow = -1.0f;
                for (int32_t d = 0; d < 6; ++d) {
                    if ((sym_mask[rt] & static_cast<uint8_t>(1U << static_cast<uint32_t>(d))) == 0U) {
                        continue;
                    }
                    const int32_t v = hex_row_stagger_neighbor_index_st04(rtc, rtr, d, iw, ih);
                    if (v >= 0 && field.flow_accum[static_cast<size_t>(v)] > best_flow) {
                        best_flow = field.flow_accum[static_cast<size_t>(v)];
                        best_nb   = v;
                        best_d    = static_cast<uint8_t>(d);
                    }
                }
                if (best_nb >= 0) {
                    field.downslope_index[rt] = best_nb;
                    field.downslope_dir[rt]   = best_d;
                }
            }
        }
    }
}

std::string sanitize_planet_name_token(const std::string& raw_name) {
    std::string out;
    out.reserve(raw_name.size());
    for (size_t i = 0; i < raw_name.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(raw_name[i]);
        if (c == ' ' || c == '\t' || c == '/' || c == '\\' || c == ':' || c == '*' ||
            c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
            out.push_back('_');
        } else if (c >= 0x20U && c != 0x7FU) {
            out.push_back(static_cast<char>(c));
        }
    }
    if (out.empty()) {
        out = "UniquePlanet";
    }
    return out;
}

std::filesystem::path make_prefixed_output_path(
    const std::filesystem::path& out_dir,
    uint16_t celestial_num,
    const std::string& safe_planet_name,
    const char* suffix
) {
    char num_buf[16]{};
    std::snprintf(num_buf, sizeof(num_buf), "%02u", static_cast<unsigned>(celestial_num));
    std::string u8_str = "\xE5\xA4\xA9\xE4\xBD\x93"; // UTF-8 "天体"
    u8_str += num_buf;
    u8_str.push_back('_');
    u8_str += safe_planet_name;
    u8_str.push_back('_');
    u8_str += suffix;
    std::u8string u8_fname(reinterpret_cast<const char8_t*>(u8_str.data()), u8_str.size());
    return out_dir / std::filesystem::path(u8_fname);
}

bool move_replace_file(const std::filesystem::path& src, const std::filesystem::path& dst) noexcept {
    std::error_code ec;
    if (std::filesystem::exists(dst, ec)) {
        std::filesystem::remove(dst, ec);
        if (ec) {
            return false;
        }
    }
    std::filesystem::rename(src, dst, ec);
    return !ec;
}

bool load_patch_csv(const std::filesystem::path& csv_path, std::vector<UniqueGeoPatchRecordST>& out_patches) {
    std::ifstream ifs(csv_path);
    if (!ifs.is_open()) {
        std::fprintf(stderr, "Error: Could not open patch CSV: %s\n", csv_path.string().c_str());
        return false;
    }
    std::string line;
    while (std::getline(ifs, line)) {
        if (line.empty() || line[0] == '#' || !std::isdigit(static_cast<unsigned char>(line[0]))) {
            continue;
        }
        std::stringstream ss(line);
        std::string tok;
        std::vector<std::string> cols;
        while (std::getline(ss, tok, ',')) {
            cols.push_back(tok);
        }
        if (cols.size() < 12U) {
            continue;
        }
        UniqueGeoPatchRecordST p{};
        p.shape_kind     = static_cast<uint8_t>(std::atoi(cols[0].c_str()));
        p.col_start      = static_cast<uint16_t>(std::atoi(cols[1].c_str()));
        p.row_start      = static_cast<uint16_t>(std::atoi(cols[2].c_str()));
        p.col_end        = static_cast<uint16_t>(std::atoi(cols[3].c_str()));
        p.row_end        = static_cast<uint16_t>(std::atoi(cols[4].c_str()));
        p.radius_cells   = static_cast<uint16_t>(std::atoi(cols[5].c_str()));
        p.condition_kind = static_cast<uint8_t>(std::atoi(cols[6].c_str()));
        p.patch_op       = static_cast<uint8_t>(std::atoi(cols[7].c_str()));
        p.elev_value_m   = static_cast<int32_t>(std::atoi(cols[8].c_str()));
        p.elev_delta_m   = static_cast<int16_t>(std::atoi(cols[9].c_str()));
        p.biome_id       = static_cast<uint8_t>(std::atoi(cols[10].c_str()));
        p.river_mask     = static_cast<uint8_t>(std::atoi(cols[11].c_str()));
        out_patches.push_back(p);
    }
    return true;
}

bool load_anchor_csv(const std::filesystem::path& csv_path, std::vector<UniqueAnchorOverrideST>& out_anchors) {
    std::ifstream ifs(csv_path);
    if (!ifs.is_open()) {
        std::fprintf(stderr, "Error: Could not open anchor CSV: %s\n", csv_path.string().c_str());
        return false;
    }
    std::string line;
    while (std::getline(ifs, line)) {
        if (line.empty() || line[0] == '#' || !std::isdigit(static_cast<unsigned char>(line[0]))) {
            continue;
        }
        std::stringstream ss(line);
        std::string tok;
        std::vector<std::string> cols;
        while (std::getline(ss, tok, ',')) {
            cols.push_back(tok);
        }
        if (cols.size() < 11U) {
            continue;
        }
        UniqueAnchorOverrideST a{};
        a.target_kind      = static_cast<uint8_t>(std::atoi(cols[0].c_str()));
        a.col              = static_cast<uint16_t>(std::atoi(cols[1].c_str()));
        a.row              = static_cast<uint16_t>(std::atoi(cols[2].c_str()));
        a.target_u         = std::strtof(cols[3].c_str(), nullptr);
        a.target_v         = std::strtof(cols[4].c_str(), nullptr);
        a.target_state_id  = static_cast<uint16_t>(std::atoi(cols[5].c_str()));
        a.target_portal_id = static_cast<uint16_t>(std::atoi(cols[6].c_str()));
        a.structure_kind   = static_cast<uint8_t>(std::atoi(cols[7].c_str()));
        a.urban_preset_id  = static_cast<uint16_t>(std::atoi(cols[8].c_str()));
        a.priority         = static_cast<uint8_t>(std::atoi(cols[9].c_str()));
        a.custom_param     = static_cast<uint32_t>(std::strtoul(cols[10].c_str(), nullptr, 0));
        out_anchors.push_back(a);
    }
    return true;
}

bool load_sculpt_csv(const std::filesystem::path& csv_path, std::vector<UniqueVertexSculptRecordST>& out_sculpts) {
    std::ifstream ifs(csv_path);
    if (!ifs.is_open()) {
        std::fprintf(stderr, "Error: Could not open sculpt CSV: %s\n", csv_path.string().c_str());
        return false;
    }
    std::string line;
    while (std::getline(ifs, line)) {
        if (line.empty() || line[0] == '#' || !std::isdigit(static_cast<unsigned char>(line[0]))) {
            continue;
        }
        std::stringstream ss(line);
        std::string tok;
        std::vector<std::string> cols;
        while (std::getline(ss, tok, ',')) {
            cols.push_back(tok);
        }
        if (cols.size() < 10U) {
            continue;
        }
        UniqueVertexSculptRecordST s{};
        s.op_kind        = static_cast<uint8_t>(std::atoi(cols[0].c_str()));
        s.lon_deg        = std::strtof(cols[1].c_str(), nullptr);
        s.lat_deg        = std::strtof(cols[2].c_str(), nullptr);
        s.radius_deg     = std::strtof(cols[3].c_str(), nullptr);
        s.target_elev_m  = std::strtof(cols[4].c_str(), nullptr);
        s.max_slope_deg  = std::strtof(cols[5].c_str(), nullptr);
        s.strength       = std::strtof(cols[6].c_str(), nullptr);
        s.iterations     = static_cast<uint32_t>(std::strtoul(cols[7].c_str(), nullptr, 10));
        s.domain_mask    = static_cast<uint8_t>(std::atoi(cols[8].c_str()));
        s.preserve_peaks = static_cast<uint8_t>(std::atoi(cols[9].c_str()));
        out_sculpts.push_back(s);
    }
    return true;
}

CelTexBiomePaletteST select_palette_for_celestial(uint8_t celestial_type) noexcept {
    switch (celestial_type) {
        case 1U:  return make_terran_albedo_palette_04_fb();
        case 2U:  return make_hycean_albedo_palette_05_fb();
        case 3U:  return make_europa_albedo_palette_06_fb();
        case 4U:  return make_titan_albedo_palette_07_fb();
        case 5U:  return make_pluto_albedo_palette_08_fb();
        case 6U:  return make_rogue_albedo_palette_09_fb();
        case 7U:  return make_martian_albedo_palette_10_fb();
        case 8U:  return make_mercurian_albedo_palette_11_fb();
        case 9U:  return make_super_mercurian_albedo_palette_12_fb();
        case 10U: return make_lava_albedo_palette_13_fb();
        case 11U: return make_venusian_albedo_palette_14_fb();
        case 12U: return make_carbon_albedo_palette_15_fb();
        case 13U: return make_jovian_albedo_palette_16_fb();
        case 14U: return make_ultra_hot_jovian_albedo_palette_17_fb();
        case 15U: return make_uranian_albedo_palette_18_fb();
        case 16U: return make_chthonian_albedo_palette_19_fb();
        default:  return make_default_celestial_texture_palette_01_fb();
    }
}

} // namespace

int main(int argc, char* argv[]) {
    std::string raw_dir_str;
    std::string out_dir_str;
    std::string patch_csv_str;
    std::string anchor_csv_str;
    std::string sculpt_csv_str;
    std::string fixed_states_str;
    std::string planet_name = "UniquePlanet";
    uint8_t     celestial_type = 1U;
    uint16_t    celestial_num  = 0U;
    uint32_t    seed32 = 0xE4771001U;
    uint16_t    req_width = 0U;
    uint16_t    req_height = 0U;
    uint16_t    req_tex_scale = 12U;
    bool        verify_chokepoints = false;
    bool        refine_surface = false;
    bool        export_usb2 = false;
    bool        export_lod = false;
    bool        preview_only = false;

    for (int i = 1; i < argc; ++i) {
        const char* arg = argv[i];
        if (arg == nullptr) {
            continue;
        }
        if (std::strcmp(arg, "-h") == 0 || std::strcmp(arg, "--help") == 0) {
            print_usage(argv[0]);
            return 0;
        }
        auto require_value = [&](const char* opt_name) -> const char* {
            if (i + 1 >= argc || argv[i + 1] == nullptr || argv[i + 1][0] == '\0') {
                std::fprintf(stderr, "Error: %s requires a value.\n", opt_name);
                return nullptr;
            }
            return argv[++i];
        };

        if (std::strcmp(arg, "--raw-dir") == 0) {
            const char* v = require_value("--raw-dir");
            if (v == nullptr) return 1;
            raw_dir_str = v;
        } else if (std::strcmp(arg, "--out-dir") == 0) {
            const char* v = require_value("--out-dir");
            if (v == nullptr) return 1;
            out_dir_str = v;
        } else if (std::strcmp(arg, "--celestial-type") == 0) {
            const char* v = require_value("--celestial-type");
            if (v == nullptr) return 1;
            const int ct = std::atoi(v);
            if (ct < 1 || ct > 16) {
                std::fprintf(stderr, "Error: --celestial-type must be 1..16 (got %d).\n", ct);
                return 1;
            }
            celestial_type = static_cast<uint8_t>(ct);
        } else if (std::strcmp(arg, "--celestial-num") == 0) {
            const char* v = require_value("--celestial-num");
            if (v == nullptr) return 1;
            const int cn = std::atoi(v);
            if (cn < 1 || cn > 999) {
                std::fprintf(stderr, "Error: --celestial-num must be 1..999 (got %d).\n", cn);
                return 1;
            }
            celestial_num = static_cast<uint16_t>(cn);
        } else if (std::strcmp(arg, "--planet-name") == 0) {
            const char* v = require_value("--planet-name");
            if (v == nullptr) return 1;
            planet_name = v;
        } else if (std::strcmp(arg, "--seed") == 0) {
            const char* v = require_value("--seed");
            if (v == nullptr) return 1;
            seed32 = static_cast<uint32_t>(std::strtoul(v, nullptr, 0));
        } else if (std::strcmp(arg, "--width") == 0) {
            const char* v = require_value("--width");
            if (v == nullptr) return 1;
            const int w = std::atoi(v);
            if (w < 0 || w > HEX_MAX_GRID_DIM) {
                std::fprintf(stderr, "Error: invalid --width %d.\n", w);
                return 1;
            }
            req_width = static_cast<uint16_t>(w);
        } else if (std::strcmp(arg, "--height") == 0) {
            const char* v = require_value("--height");
            if (v == nullptr) return 1;
            const int h = std::atoi(v);
            if (h < 0 || h > HEX_MAX_GRID_DIM) {
                std::fprintf(stderr, "Error: invalid --height %d.\n", h);
                return 1;
            }
            req_height = static_cast<uint16_t>(h);
        } else if (std::strcmp(arg, "--tex-scale") == 0) {
            const char* v = require_value("--tex-scale");
            if (v == nullptr) return 1;
            const int ts = std::atoi(v);
            if (ts < 1 || ts > 64) {
                std::fprintf(stderr, "Error: --tex-scale must be 1..64 (got %d).\n", ts);
                return 1;
            }
            req_tex_scale = static_cast<uint16_t>(ts);
        } else if (std::strcmp(arg, "--patch-csv") == 0) {
            const char* v = require_value("--patch-csv");
            if (v == nullptr) return 1;
            patch_csv_str = v;
        } else if (std::strcmp(arg, "--anchor-csv") == 0) {
            const char* v = require_value("--anchor-csv");
            if (v == nullptr) return 1;
            anchor_csv_str = v;
        } else if (std::strcmp(arg, "--fixed-states") == 0) {
            const char* v = require_value("--fixed-states");
            if (v == nullptr) return 1;
            fixed_states_str = v;
        } else if (std::strcmp(arg, "--sculpt-csv") == 0) {
            const char* v = require_value("--sculpt-csv");
            if (v == nullptr) return 1;
            sculpt_csv_str = v;
        } else if (std::strcmp(arg, "--refine-surface") == 0) {
            refine_surface = true;
        } else if (std::strcmp(arg, "--verify-chokepoints") == 0) {
            verify_chokepoints = true;
        } else if (std::strcmp(arg, "--export-usb2") == 0) {
            export_usb2 = true;
        } else if (std::strcmp(arg, "--export-lod") == 0) {
            export_lod = true;
        } else if (std::strcmp(arg, "--preview-only") == 0) {
            preview_only = true;
        } else {
            std::fprintf(stderr, "Error: Unknown argument: %s\n", arg);
            print_usage(argv[0]);
            return 1;
        }
    }

    if (raw_dir_str.empty() || out_dir_str.empty()) {
        std::fprintf(stderr, "Error: --raw-dir and --out-dir are required.\n");
        print_usage(argv[0]);
        return 1;
    }
    if (celestial_num == 0U) {
        celestial_num = static_cast<uint16_t>(celestial_type);
    }
    const std::string safe_planet_name = sanitize_planet_name_token(planet_name);

    const std::filesystem::path raw_dir(raw_dir_str);
    const std::filesystem::path out_dir(out_dir_str);
    const std::filesystem::path out_bin_dir = out_dir / "bin";
    std::error_code dir_ec;
    std::filesystem::create_directories(out_bin_dir, dir_ec);
    if (dir_ec) {
        std::fprintf(stderr, "Error: Failed to create output directory %s\n", out_bin_dir.string().c_str());
        return 2;
    }

    const std::filesystem::path in_coords_path = raw_dir / "planet_coords.bin";

    uint16_t map_w = req_width;
    uint16_t map_h = req_height;
    if (map_w == 0U || map_h == 0U) {
        std::error_code sz_ec;
        const uintmax_t bytes = std::filesystem::file_size(in_coords_path, sz_ec);
        if (sz_ec || bytes == 0U || (bytes % 2U) != 0U) {
            std::fprintf(stderr, "Error: Cannot infer grid dimensions from %s\n", in_coords_path.string().c_str());
            return 2;
        }
        const uintmax_t cells = bytes / 2U;
        const uint16_t side = static_cast<uint16_t>(std::lround(std::sqrt(static_cast<double>(cells))));
        if (static_cast<uintmax_t>(side) * static_cast<uintmax_t>(side) != cells || side == 0U) {
            std::fprintf(stderr, "Error: Non-square cell count (%llu); specify --width and --height.\n",
                         static_cast<unsigned long long>(cells));
            return 2;
        }
        map_w = side;
        map_h = side;
    }

    const size_t total_cells = static_cast<size_t>(map_w) * static_cast<size_t>(map_h);

    // -------------------------------------------------------------------------
    // 1. Initialize ST Bridge & Allocate SoA Physical Field Buffers
    // -------------------------------------------------------------------------
    CelestialPipelineBridgeST bridge{};
    init_pipeline_bridge_input_fb(bridge);
    bridge.celestial_type = celestial_type;
    bridge.planet_seed    = seed32;
    bridge.planet_scale   = static_cast<float>(map_w) / static_cast<float>(HEX_SCALE_MULTIPLIER);
    bridge.map_width      = map_w;
    bridge.map_height     = map_h;
    bridge.total_cell_count = static_cast<uint32_t>(total_cells);
    if (bridge.total_cell_count > 200000U) {
        bridge.timeout_limit_ms = 900000U;
    }

    std::vector<float>    buf_nx(total_cells, 0.0f);
    std::vector<float>    buf_ny(total_cells, 0.0f);
    std::vector<float>    buf_nz(total_cells, 0.0f);
    std::vector<int16_t>  buf_lat_mrad(total_cells, 0);
    std::vector<int16_t>  buf_lon_mrad(total_cells, 0);
    std::vector<uint16_t> buf_substellar_mrad(total_cells, 0U);

    std::vector<float>    buf_temp_k(total_cells, 288.0f);
    std::vector<float>    buf_humidity(total_cells, 0.5f);
    std::vector<float>    buf_flow_accum(total_cells, 0.0f);
    std::vector<float>    buf_bedrock_m(total_cells, 0.0f);
    std::vector<float>    buf_sediment_m(total_cells, 0.0f);
    std::vector<float>    buf_thermal_flux(total_cells, 0.0f);
    std::vector<float>    buf_radiation_dose(total_cells, 0.0f);

    std::vector<int16_t>  buf_elevation_m(total_cells, 0);
    std::vector<uint16_t> buf_slope_permille(total_cells, 0U);
    std::vector<uint16_t> buf_tidal_stress_kpa(total_cells, 0U);
    std::vector<int32_t>  buf_aux_metric_m(total_cells, 0);
    std::vector<int32_t>  buf_coastal_dist_m(total_cells, 1000000);

    std::vector<uint8_t>  buf_biome_id(total_cells, 1U);
    std::vector<uint8_t>  buf_temperature_u8(total_cells, 128U);
    std::vector<uint8_t>  buf_moisture_u8(total_cells, 128U);
    std::vector<uint8_t>  buf_volcanic_u8(total_cells, 0U);
    std::vector<uint8_t>  buf_sublimation_u8(total_cells, 0U);
    std::vector<uint8_t>  buf_radiation_u8(total_cells, 0U);

    std::vector<int32_t>  buf_downslope_index(total_cells, -1);
    std::vector<uint8_t>  buf_downslope_dir(total_cells, 255U);
    std::vector<uint32_t> buf_scratch_order_u32(total_cells, 0U);
    std::vector<uint32_t> buf_scratch_aux_u32(total_cells, 0U);
    std::vector<int16_t>  buf_scratch_elev_i16(total_cells, 0);
    std::vector<float>    buf_scratch_f32_0(total_cells, 0.0f);
    std::vector<float>    buf_scratch_f32_1(total_cells, 0.0f);
    std::vector<float>    buf_scratch_f32_2(total_cells, 0.0f);
    std::vector<float>    buf_scratch_f32_3(total_cells, 0.0f);
    std::vector<uint8_t>  buf_scratch_u8_0(total_cells, 0U);
    std::vector<uint8_t>  buf_scratch_u8_1(total_cells, 0U);
    std::vector<uint8_t>  buf_scratch_u8_2(total_cells, 0U);
    std::vector<uint8_t>  buf_scratch_u8_3(total_cells, 0U);

    std::vector<uint8_t>  in_river_edges(total_cells, 0U);
    std::vector<uint8_t>  river_edge_mask(total_cells, 0U);
    std::vector<uint16_t> fixed_cell_states;
    std::vector<uint16_t> compiled_sector_states;
    std::vector<StateRecordST> compiled_records;
    std::vector<StateEdgeST>   compiled_edges;
    std::vector<UniqueGeoPatchRecordST> patches;
    std::vector<UniqueAnchorOverrideST> anchors;
    std::vector<UniqueVertexSculptRecordST> sculpts;

    if (!patch_csv_str.empty() && !load_patch_csv(patch_csv_str, patches)) {
        return 3;
    }
    if (!anchor_csv_str.empty() && !load_anchor_csv(anchor_csv_str, anchors)) {
        return 3;
    }
    if (!sculpt_csv_str.empty() && !load_sculpt_csv(sculpt_csv_str, sculpts)) {
        return 3;
    }

    RawBinHexGeometryST      hex_geom{};
    CelTexConfigSheetST      tex_cfg{};
    CelestialIoOutputSheetST io_sheet{};
    init_b_system_output_input_fb(celestial_type, hex_geom, tex_cfg, io_sheet);
    tex_cfg.tex_subpixel_scale = req_tex_scale;

    // -------------------------------------------------------------------------
    // 1.5 U_system SYS (マスターRAW読込・海峡検証・パッチ/アンカー・固定ステートコンパイル)
    // -------------------------------------------------------------------------
    UniqueCelestialConfigST u_cfg{};
    u_cfg.planet_seed              = seed32;
    u_cfg.planet_id                = compute_planet_id_st07(celestial_type, seed32, 0U);
    u_cfg.patch_count              = static_cast<uint32_t>(patches.size());
    u_cfg.anchor_override_count    = static_cast<uint32_t>(anchors.size());
    u_cfg.max_chokepoint_bfs_hops  = 48U;
    u_cfg.map_width                = map_w;
    u_cfg.map_height               = map_h;
    u_cfg.celestial_num            = celestial_num;
    u_cfg.sea_level_m              = tex_cfg.sea_level_m;
    u_cfg.celestial_type           = celestial_type;
    u_cfg.exotic_flag              = 0U;
    u_cfg.use_fixed_states         = fixed_states_str.empty() ? 0U : 1U;
    u_cfg.verify_chokepoints       = verify_chokepoints ? 1U : 0U;
    u_cfg.apply_geo_patches        = patches.empty() ? 0U : 1U;
    const bool post_sculpt_active = (!sculpts.empty() || refine_surface);
    u_cfg.apply_anchor_overrides   = anchors.empty() ? 0U : 1U;
    u_cfg.export_fixed_state_bins  = fixed_states_str.empty() ? 0U : 1U;
    u_cfg.export_usb2              = (export_usb2 && !post_sculpt_active) ? 1U : 0U;
    u_cfg.sculpt_record_count      = static_cast<uint32_t>(sculpts.size());
    std::snprintf(u_cfg.raw_dir, sizeof(u_cfg.raw_dir), "%s", raw_dir_str.c_str());

    if (u_cfg.use_fixed_states != 0U) {
        fixed_cell_states.assign(total_cells, 0U);
        compiled_sector_states.assign(total_cells * STATE_SECTORS_PER_CELL_U16, 0U);
        compiled_records.resize(8192U);
        compiled_edges.resize(32768U);
    }

    UniqueCelestialWorkspaceST u_ws{};
    u_ws.elev_m                 = buf_elevation_m.data();
    u_ws.biome_id               = buf_biome_id.data();
    u_ws.river_edges            = in_river_edges.data();
    u_ws.fixed_cell_states      = fixed_cell_states.empty() ? nullptr : fixed_cell_states.data();
    u_ws.compiled_sector_states = compiled_sector_states.empty() ? nullptr : compiled_sector_states.data();
    u_ws.patches                = patches.empty() ? nullptr : patches.data();
    u_ws.anchors                = anchors.empty() ? nullptr : anchors.data();
    u_ws.compiled_state_records = compiled_records.empty() ? nullptr : compiled_records.data();
    u_ws.compiled_state_edges   = compiled_edges.empty() ? nullptr : compiled_edges.data();
    u_ws.bfs_queue_u32          = buf_scratch_order_u32.data();
    u_ws.bfs_stamp_u32          = buf_scratch_aux_u32.data();
    u_ws.scratch_u8             = buf_scratch_u8_0.data();
    u_ws.cell_capacity          = static_cast<uint32_t>(total_cells);
    u_ws.max_state_records      = static_cast<uint32_t>(compiled_records.size());
    u_ws.max_state_edges        = static_cast<uint32_t>(compiled_edges.size());

    char pid_hex[9]{};
    format_planet_id_hex_st07(u_cfg.planet_id, pid_hex);
    UniqueCelestialRunnerPathsST u_paths{};
    u_paths.fixed_states_bin_path = std::filesystem::path(fixed_states_str);
    u_paths.output_sst_bin_path   = out_bin_dir / (std::string("planet_") + pid_hex + "_sector_states.bin");
    u_paths.output_gst_bin_path   = out_bin_dir / (std::string("planet_") + pid_hex + "_state_graph.bin");

    if (u_cfg.export_usb2 != 0U || (export_usb2 && post_sculpt_active)) {
        const std::filesystem::path sub_dir = out_dir / "substrate";
        const std::filesystem::path qa_dir  = out_dir / "qa";
        char usb_fname[URBAN_FILENAME_BUF_LEN]{};
        format_urban_substrate_filename_st09(
            static_cast<uint64_t>(u_cfg.planet_id), celestial_num, safe_planet_name.c_str(), usb_fname
        );
        char ust_fname[MANIFEST_FILE_BUF_LEN]{};
        std::snprintf(
            ust_fname, sizeof(ust_fname), "(ID%llu_P%02u_S)_fixed_%s.bin",
            static_cast<unsigned long long>(u_cfg.planet_id),
            static_cast<unsigned>(celestial_num),
            safe_planet_name.c_str()
        );
        char uao_fname[MANIFEST_FILE_BUF_LEN]{};
        std::snprintf(
            uao_fname, sizeof(uao_fname), "(ID%llu_P%02u_O)_%s_overrides.bin",
            static_cast<unsigned long long>(u_cfg.planet_id),
            static_cast<unsigned>(celestial_num),
            safe_planet_name.c_str()
        );
        const std::filesystem::path metrics_p = make_prefixed_output_path(qa_dir, celestial_num, safe_planet_name, "urban_spec_metrics.txt");
        const std::filesystem::path map_p     = make_prefixed_output_path(qa_dir, celestial_num, safe_planet_name, "urban_spec_map.png");
        const std::filesystem::path portal_p  = make_prefixed_output_path(qa_dir, celestial_num, safe_planet_name, "portal_manifest.csv");

        u_paths.usb2_paths.output_ust_bin_path       = sub_dir / ust_fname;
        u_paths.usb2_paths.output_border_bin_path    = out_bin_dir / "planet_border_edges.bin";
        u_paths.usb2_paths.output_usb_bin_path       = sub_dir / usb_fname;
        u_paths.usb2_paths.output_metrics_txt_path   = metrics_p;
        u_paths.usb2_paths.output_spec_map_png_path  = map_p;
        u_paths.usb2_paths.output_overrides_bin_path = sub_dir / uao_fname;
        u_paths.usb2_paths.output_portal_csv_path    = portal_p;
    }

    UniqueCelestialMetricsST u_metrics{};
    const UniqueCelestialDiagCode status_u = execute_unique_celestial_runner_01_sys(
        u_cfg, u_paths, u_ws, u_metrics
    );
    std::printf(
        "[UniquePlanet] U_system Diag=%u (Land=%u, Sea=%u, Elev=[%d,%d]m, RiverCells=%u, Patches=%u, Anchors=%u, Chokepoints=%u/%u, FixedStates=%u [Edges=%u, MixErr=%u, Disconn=%u], USB2=%llu B [States=%u, Portals=%u, Ov=%u, RT=%u], %u ms)\n",
        static_cast<unsigned>(status_u),
        u_metrics.land_cells,
        u_metrics.sea_cells,
        u_metrics.elev_min_m,
        u_metrics.elev_max_m,
        u_metrics.river_cells,
        u_metrics.patches_applied,
        u_metrics.anchors_validated,
        u_metrics.chokepoints_passed,
        u_metrics.chokepoints_checked,
        u_metrics.fixed_state_count,
        u_metrics.fixed_edge_count,
        u_metrics.fixed_mix_errors,
        u_metrics.fixed_disconnected_states,
        static_cast<unsigned long long>(u_metrics.usb2_bin_bytes),
        u_metrics.usb2_state_count,
        u_metrics.usb2_portal_count,
        u_metrics.usb2_overrides_applied,
        static_cast<unsigned>(u_metrics.usb2_roundtrip_ok),
        u_metrics.elapsed_ms
    );
    if (u_cfg.verify_chokepoints != 0U && u_cfg.celestial_type == 1U) {
        for (uint32_t k = 0U; k < UNIQUE_CHOKEPOINT_COUNT_U32; ++k) {
            const uint32_t bit = (uint32_t{1} << k);
            const bool passed = ((u_metrics.chokepoint_pass_mask & bit) != 0U);
            std::printf("  [Chokepoint] %-18s : %s\n", usys_chokepoint_name_01_fb(static_cast<uint8_t>(k)), passed ? "PASS" : "FAIL");
        }
    }
    if (status_u != PASS_UNIQUE_SUCCESS) {
        std::fprintf(stderr, "[UniquePlanet] U_system failed (Diag=%u)\n", static_cast<unsigned>(status_u));
        return static_cast<int>(status_u) + 10;
    }

    CelestialPhysicalFieldViewST field{};
    field.nx                = buf_nx.data();
    field.ny                = buf_ny.data();
    field.nz                = buf_nz.data();
    field.lat_mrad          = buf_lat_mrad.data();
    field.lon_mrad          = buf_lon_mrad.data();
    field.substellar_mrad   = buf_substellar_mrad.data();
    field.temp_k            = buf_temp_k.data();
    field.humidity          = buf_humidity.data();
    field.flow_accum        = buf_flow_accum.data();
    field.bedrock_m         = buf_bedrock_m.data();
    field.sediment_m        = buf_sediment_m.data();
    field.thermal_flux      = buf_thermal_flux.data();
    field.radiation_dose    = buf_radiation_dose.data();
    field.elevation_m       = buf_elevation_m.data();
    field.slope_permille    = buf_slope_permille.data();
    field.tidal_stress_kpa  = buf_tidal_stress_kpa.data();
    field.aux_metric_m      = buf_aux_metric_m.data();
    field.coastal_dist_m    = buf_coastal_dist_m.data();
    field.biome_id          = buf_biome_id.data();
    field.temperature_u8    = buf_temperature_u8.data();
    field.moisture_u8       = buf_moisture_u8.data();
    field.volcanic_u8       = buf_volcanic_u8.data();
    field.sublimation_u8    = buf_sublimation_u8.data();
    field.radiation_u8      = buf_radiation_u8.data();
    field.downslope_index   = buf_downslope_index.data();
    field.downslope_dir     = buf_downslope_dir.data();
    field.scratch_order_u32 = buf_scratch_order_u32.data();
    field.scratch_aux_u32   = buf_scratch_aux_u32.data();
    field.scratch_elev_i16  = buf_scratch_elev_i16.data();
    field.scratch_f32_0     = buf_scratch_f32_0.data();
    field.scratch_f32_1     = buf_scratch_f32_1.data();
    field.scratch_f32_2     = buf_scratch_f32_2.data();
    field.scratch_f32_3     = buf_scratch_f32_3.data();
    field.scratch_u8_0      = buf_scratch_u8_0.data();
    field.scratch_u8_1      = buf_scratch_u8_1.data();
    field.scratch_u8_2      = buf_scratch_u8_2.data();
    field.scratch_u8_3      = buf_scratch_u8_3.data();
    field.seed              = static_cast<uint64_t>(seed32);
    field.total_cells       = static_cast<uint32_t>(total_cells);
    field.planet_scale      = bridge.planet_scale;
    field.hydrology_base_level_m   = tex_cfg.sea_level_m;
    field.hydrology_flow_threshold = 8.0f;
    field.width             = map_w;
    field.height            = map_h;

    const float res_factor = std::sqrt(360.0f / std::max(32.0f, static_cast<float>(map_w)));
    field.slope_reference_run_m = std::clamp(
        7500.0f * std::clamp(field.planet_scale, 0.5f, 2.0f) * res_factor,
        6500.0f,
        11500.0f
    );

    populate_sphere_and_slope(map_w, map_h, field);
    synthesize_climate_channels(celestial_type, map_w, map_h, field);

    uint32_t sym_river_edges = 0U;
    uint32_t sym_river_cells = 0U;
    reconstruct_river_dag_from_edges(
        map_w, map_h, celestial_type, in_river_edges, field, sym_river_edges, sym_river_cells
    );

    std::printf(
        "[UniquePlanet] Start: '%s' (Type=%u, Seed=0x%08X, Grid=%ux%u, TexScale=%u, PreviewOnly=%u, RiverCells=%u, RiverEdges=%u)\n",
        planet_name.c_str(),
        static_cast<unsigned>(celestial_type),
        seed32,
        map_w,
        map_h,
        static_cast<unsigned>(tex_cfg.tex_subpixel_scale),
        preview_only ? 1U : 1U,
        sym_river_cells,
        sym_river_edges
    );

    // -------------------------------------------------------------------------
    // 2. B_system SYS (RAW Binary Dump to <out-dir>/bin + WebP Composite)
    // -------------------------------------------------------------------------
    const std::string out_hex_coords_str = (out_bin_dir / "hex_grid_coords.bin").string();
    const std::string out_coords_str     = (out_bin_dir / "planet_coords.bin").string();
    const std::string out_biome_str      = (out_bin_dir / "planet_biome_master.bin").string();
    const std::string out_river_str      = (out_bin_dir / "planet_river_edges.bin").string();
    const std::filesystem::path tmp_webp_path = out_dir / "_tmp_planet_texture.webp";
    const std::string out_webp_str       = tmp_webp_path.string();

    io_sheet.hex_grid_coords_bin_path = out_hex_coords_str.c_str();
    io_sheet.coords_bin_path          = out_coords_str.c_str();
    io_sheet.biome_master_bin_path    = out_biome_str.c_str();
    io_sheet.river_edges_bin_path     = out_river_str.c_str();
    io_sheet.planet_texture_webp_path = out_webp_str.c_str();

    uint16_t tex_w = 0U;
    uint16_t tex_h = 0U;
    if (!bsys_resolve_output_tex_dims_01_sys(
            map_w, map_h, celestial_type, tex_cfg.tex_subpixel_scale, tex_w, tex_h)) {
        std::fprintf(stderr, "Error: Failed to resolve texture dimensions.\n");
        return static_cast<int>(FAIL_BSYS_OUT_INVALID_DIMENSIONS);
    }

    std::vector<uint8_t> rgba_buffer(
        static_cast<size_t>(static_cast<uint64_t>(tex_w) * static_cast<uint64_t>(tex_h)) * CEL_TEX_RGBA_STRIDE,
        0U
    );
    const CelTexBiomePaletteST tex_palette = select_palette_for_celestial(celestial_type);

    BSystemOutputReportST out_report{};
    const BSystemOutputDiagCode status_b = execute_output_runner_01_sys(
        map_w,
        map_h,
        celestial_type,
        hex_geom,
        field,
        tex_cfg,
        tex_palette,
        river_edge_mask,
        rgba_buffer,
        io_sheet,
        &out_report
    );
    if (status_b != PASS_BSYS_OUT_SUCCESS) {
        std::fprintf(stderr,
                     "[UniquePlanet] B_system failed (Runner=%u, RawBin=%u, TexComp=%u)\n",
                     static_cast<unsigned>(status_b),
                     static_cast<unsigned>(out_report.raw_bin_diag_code),
                     static_cast<unsigned>(out_report.tex_comp_diag_code));
        return static_cast<int>(status_b);
    }

    std::printf(
        "[UniquePlanet] B_system OK (Tex: %ux%u, WebP: %llu bytes, RiverPx: %u)\n",
        out_report.tex_comp_report.width,
        out_report.tex_comp_report.height,
        static_cast<unsigned long long>(out_report.tex_comp_report.webp_bytes_written),
        out_report.tex_comp_report.river_pixel_count
    );

    // -------------------------------------------------------------------------
    // 3. C_system SYS (Blender 3D Hex Diorama Build + Preview/Closeup PNG + GLB)
    // -------------------------------------------------------------------------
    ProcessRunnerConfigST runner_cfg{};
    init_c_system_process_input_fb(
        celestial_type,
        runner_cfg,
        io_sheet,
        tex_cfg.tex_subpixel_scale,
        map_w,
        map_h
    );

    const std::filesystem::path tmp_preview_path = out_dir / "_tmp_planet_diorama_preview.png";
    const std::filesystem::path tmp_closeup_path = out_dir / "_tmp_planet_diorama_closeup.png";
    const std::filesystem::path tmp_glb_path     = out_dir / "_tmp_planet_diorama.glb";

    const std::string py_script_str   = (out_dir / "build_terrain.py").string();
    const std::string preview_png_str = tmp_preview_path.string();
    const std::string closeup_png_str = tmp_closeup_path.string();
    const std::string final_glb_str   = tmp_glb_path.string();

    runner_cfg.temp_script_path               = py_script_str.c_str();
    runner_cfg.dio_cfg.verification_png_path  = preview_png_str.c_str();
    runner_cfg.dio_cfg.closeup_png_path       = closeup_png_str.c_str();
    runner_cfg.dio_cfg.final_glb_path         = final_glb_str.c_str();

    BlenderPipelineConfigST bld_cfg{};
    bld_cfg.timeout_limit_ms                = bridge.timeout_limit_ms;
    bld_cfg.exec_elapsed_time_ms            = 0U;
    bld_cfg.planet_seed                     = bridge.planet_seed;
    bld_cfg.map_width                       = map_w;
    bld_cfg.map_height                      = map_h;
    bld_cfg.merge_distance_mm               = bridge.merge_distance_mm;
    bld_cfg.block_batch_size                = bridge.block_batch_size;
    bld_cfg.exit_code                       = 0U;
    bld_cfg.reserved_u16                    = 0U;
    bld_cfg.celestial_type                  = celestial_type;
    bld_cfg.handshake_stage                 = bridge.handshake_stage;
    bld_cfg.flag_use_hex_block_mold         = bridge.flag_use_hex_block_mold;
    bld_cfg.flag_keep_blender_open          = 0U;
    bld_cfg.flag_export_verification_images = 1U;
    bld_cfg.flag_export_final_glb           = 1U;
    bld_cfg.flag_handshake_verified         = 0U;
    bld_cfg.pipeline_diag_code              = 0U;

    const BlenderPipelineDiagCode status_c = execute_process_runner_01_sys(bld_cfg, runner_cfg);
    if (status_c != PASS_BLD_PIPELINE_SUCCESS) {
        std::fprintf(stderr,
                     "[UniquePlanet] C_system failed (Diag=%u, ExitCode=%u, Stage=%u)\n",
                     static_cast<unsigned>(status_c),
                     static_cast<unsigned>(bld_cfg.exit_code),
                     static_cast<unsigned>(bld_cfg.handshake_stage));
        return static_cast<int>(status_c) + 50;
    }

    const std::filesystem::path dst_webp_path    = make_prefixed_output_path(out_dir, celestial_num, safe_planet_name, "planet_texture.webp");
    const std::filesystem::path dst_glb_path     = make_prefixed_output_path(out_dir, celestial_num, safe_planet_name, "planet_diorama.glb");
    const std::filesystem::path dst_preview_path = make_prefixed_output_path(out_dir, celestial_num, safe_planet_name, "planet_diorama_preview.png");
    const std::filesystem::path dst_closeup_path = make_prefixed_output_path(out_dir, celestial_num, safe_planet_name, "planet_diorama_closeup.png");

    if (!move_replace_file(tmp_webp_path, dst_webp_path) ||
        !move_replace_file(tmp_glb_path, dst_glb_path) ||
        !move_replace_file(tmp_preview_path, dst_preview_path) ||
        !move_replace_file(tmp_closeup_path, dst_closeup_path)) {
        std::fprintf(stderr, "[UniquePlanet] Error: Failed to apply celestial prefix filenames in %s\n", out_dir.string().c_str());
        return 4;
    }

    std::printf(
        "[UniquePlanet] C_system OK (Blender: %u ms, Stage: %u, Verified: %u, Prefix: P%02u_%s)\n",
        bld_cfg.exec_elapsed_time_ms,
        static_cast<unsigned>(bld_cfg.handshake_stage),
        static_cast<unsigned>(bld_cfg.flag_handshake_verified),
        static_cast<unsigned>(celestial_num),
        safe_planet_name.c_str()
    );

    // -------------------------------------------------------------------------
    // 4. Post-C U_system FB5 (Blender bmesh 頂点スカルプト & 高精細サーフェス再合成)
    // -------------------------------------------------------------------------
    if (post_sculpt_active) {
        UniqueBlenderSculptPathsST s_paths{};
        s_paths.blender_bin_path     = std::filesystem::path("app/blender/blender.exe");
        s_paths.refine_script_path   = std::filesystem::path("data/unique_planets/tools/refine_earth_surface_and_mesh.py");
        s_paths.out_dir              = out_dir;
        s_paths.out_coords_bin_path  = out_bin_dir / "planet_coords.bin";
        s_paths.out_glb_path         = dst_glb_path;
        s_paths.out_webp_path        = dst_webp_path;
        s_paths.out_preview_png_path = dst_preview_path;
        s_paths.out_closeup_png_path = dst_closeup_path;
        s_paths.sculpt_bin_path      = out_bin_dir / "unique_sculpt_spec.bin";

        const UniqueCelestialDiagCode status_s = execute_unique_blender_sculptor_05_fb(
            u_cfg, s_paths,
            sculpts.empty() ? nullptr : sculpts.data(),
            static_cast<uint32_t>(sculpts.size()),
            refine_surface,
            u_ws,
            u_metrics
        );
        if (status_s != PASS_UNIQUE_SUCCESS) {
            std::fprintf(stderr, "[UniquePlanet] U_system FB5 Sculpt failed (Diag=%u)\n", static_cast<unsigned>(status_s));
            return static_cast<int>(status_s) + 80;
        }
        std::printf("[UniquePlanet] U_system FB5 Sculpt OK (Records=%u, SurfaceRefined=%u)\n",
                    u_metrics.sculpt_records_applied, refine_surface ? 1U : 0U);

        // スカルプト後 17 海峡/地峡 再監査
        if (verify_chokepoints && celestial_type == 1U) {
            for (uint32_t idx = 0U; idx < total_cells; ++idx) {
                u_ws.bfs_stamp_u32[idx] = 0U;
            }
            uint32_t epoch = 0U;
            uint32_t cp_passed = 0U;
            for (uint32_t k = 0U; k < UNIQUE_CHOKEPOINT_COUNT_U32; ++k) {
                const UniqueChokepointSpec01FbST& cp = UNIQUE_EARTH_CHOKEPOINTS_01_FB[k];
                const uint32_t src = usys_lonlat_to_hex_01_fb(cp.src_lon, cp.src_lat, map_w, map_h);
                const uint32_t dst = usys_lonlat_to_hex_01_fb(cp.dst_lon, cp.dst_lat, map_w, map_h);
                bool ok = false;
                if (cp.is_isthmus == 0U) {
                    ok = usys_bfs_reach_01_fb(
                        src, dst, false, u_cfg.sea_level_m, map_w, map_h,
                        cp.max_hops, u_ws.elev_m, u_ws.bfs_queue_u32, u_ws.bfs_stamp_u32, epoch
                    );
                } else {
                    const bool l_ok = usys_bfs_reach_01_fb(
                        src, dst, true, u_cfg.sea_level_m, map_w, map_h,
                        cp.max_hops, u_ws.elev_m, u_ws.bfs_queue_u32, u_ws.bfs_stamp_u32, epoch
                    );
                    const uint32_t sa = usys_lonlat_to_hex_01_fb(cp.sep_a_lon, cp.sep_a_lat, map_w, map_h);
                    const uint32_t sb = usys_lonlat_to_hex_01_fb(cp.sep_b_lon, cp.sep_b_lat, map_w, map_h);
                    const bool s_conn = usys_bfs_reach_01_fb(
                        sa, sb, false, u_cfg.sea_level_m, map_w, map_h,
                        cp.max_hops, u_ws.elev_m, u_ws.bfs_queue_u32, u_ws.bfs_stamp_u32, epoch
                    );
                    ok = l_ok && !s_conn;
                }
                if (ok) ++cp_passed;
                else std::fprintf(stderr, "  [Post-Sculpt Chokepoint FAIL] %s\n", usys_chokepoint_name_01_fb(cp.cp_id));
            }
            std::printf("[UniquePlanet] Post-Sculpt Chokepoints: %u / %u\n", cp_passed, UNIQUE_CHOKEPOINT_COUNT_U32);
            if (cp_passed != UNIQUE_CHOKEPOINT_COUNT_U32) {
                return 85;
            }
        }

        // スカルプト後最終標高で USB2 & F_system 境界更新
        if (export_usb2) {
            UniqueCelestialConfigST post_cfg = u_cfg;
            post_cfg.export_usb2 = 1U;
            const UniqueCelestialDiagCode rc_usb = execute_unique_usb2_bridge_04_fb(
                post_cfg, u_paths.usb2_paths, u_ws, u_metrics
            );
            if (rc_usb != PASS_UNIQUE_SUCCESS) {
                std::fprintf(stderr, "[UniquePlanet] Post-Sculpt USB2 failed (Diag=%u)\n", static_cast<unsigned>(rc_usb));
                return static_cast<int>(rc_usb) + 90;
            }
            std::printf("[UniquePlanet] Post-Sculpt USB2 OK (%llu B, States=%u, Portals=%u, Ov=%u, RT=%u)\n",
                        static_cast<unsigned long long>(u_metrics.usb2_bin_bytes),
                        u_metrics.usb2_state_count,
                        u_metrics.usb2_portal_count,
                        u_metrics.usb2_overrides_applied,
                        static_cast<unsigned>(u_metrics.usb2_roundtrip_ok));
        }
    }

    // -------------------------------------------------------------------------
    // 5. E_system 境界保護ポリゴン削減 LOD 出力 (lod/)
    // -------------------------------------------------------------------------
    if (export_lod) {
        if (!export_usb2 || u_cfg.use_fixed_states == 0U) {
            std::fprintf(stderr, "[UniquePlanet] --export-lod requires --fixed-states and --export-usb2 (for border/state lock bins).\n");
            return 95;
        }
        const std::filesystem::path lod_dir = out_dir / "lod";
        std::filesystem::create_directories(lod_dir, dir_ec);

        LodPipelineConfigST lod_cfg{};
        LodRunnerPathsST    lod_paths{};
        init_e_system_lod_input_fb(bridge, lod_cfg, lod_paths);
        lod_cfg.flag_enable_decimate     = 1U;
        lod_cfg.flag_enable_draco        = 1U;
        lod_cfg.flag_export_preview_png  = 1U;
        lod_cfg.flag_export_closeup_png  = 1U;

        const std::filesystem::path tmp_in_lod_glb = lod_dir / "_tmp_in_diorama.glb";
        std::filesystem::copy_file(dst_glb_path, tmp_in_lod_glb, std::filesystem::copy_options::overwrite_existing, dir_ec);
        const std::string in_glb_s        = tmp_in_lod_glb.string();
        const std::string tmp_dec_glb_s   = (lod_dir / "_tmp_decimated.glb").string();
        const std::string lod_script_s    = (lod_dir / "build_lod.py").string();
        const std::string brd_bin_s       = u_paths.usb2_paths.output_border_bin_path.string();
        const std::string sst_bin_s       = u_paths.output_sst_bin_path.string();
        const std::filesystem::path tmp_lod_glb_p  = lod_dir / "_tmp_planet_lod.glb";
        const std::filesystem::path tmp_lod_webp_p = lod_dir / "_tmp_planet_lod_texture.webp";
        const std::filesystem::path tmp_lod_met_p  = lod_dir / "_tmp_planet_lod_metrics.txt";
        const std::filesystem::path tmp_lod_prv_p  = lod_dir / "_tmp_planet_lod_preview.png";
        const std::filesystem::path tmp_lod_cls_p  = lod_dir / "_tmp_planet_lod_closeup.png";
        const std::string tmp_lod_glb_s   = tmp_lod_glb_p.string();
        const std::string tmp_lod_webp_s  = tmp_lod_webp_p.string();
        const std::string tmp_lod_met_s   = tmp_lod_met_p.string();
        const std::string tmp_lod_prv_s   = tmp_lod_prv_p.string();
        const std::string tmp_lod_cls_s   = tmp_lod_cls_p.string();

        lod_paths.scaledown_paths.input_glb_path     = in_glb_s.c_str();
        lod_paths.decimate_paths.border_edges_bin_path = brd_bin_s.c_str();
        lod_paths.decimate_paths.sector_states_bin_path = sst_bin_s.c_str();
        lod_paths.decimate_paths.temp_decimated_glb_path = tmp_dec_glb_s.c_str();
        lod_paths.temp_script_path                   = lod_script_s.c_str();
        lod_paths.export_paths.output_lod_glb_path   = tmp_lod_glb_s.c_str();
        lod_paths.export_paths.output_scaled_webp_path = tmp_lod_webp_s.c_str();
        lod_paths.export_paths.output_metrics_txt_path = tmp_lod_met_s.c_str();
        lod_paths.render_cfg.output_preview_png_path = tmp_lod_prv_s.c_str();
        lod_paths.render_cfg.output_closeup_png_path = tmp_lod_cls_s.c_str();

        LodMetricsReportST lod_m{};
        const LodPipelineDiagCode rc_e = execute_lod_runner_01_sys(lod_cfg, lod_paths, &lod_m);
        if (rc_e != PASS_LOD_SUCCESS) {
            std::fprintf(stderr, "[UniquePlanet] E_system LOD failed (Diag=%u, Exit=%u)\n",
                         static_cast<unsigned>(rc_e), static_cast<unsigned>(lod_cfg.exit_code));
            return static_cast<int>(rc_e) + 100;
        }
        const std::filesystem::path out_lod_glb_p  = make_prefixed_output_path(lod_dir, celestial_num, safe_planet_name, "planet_lod.glb");
        const std::filesystem::path out_lod_webp_p = make_prefixed_output_path(lod_dir, celestial_num, safe_planet_name, "planet_lod_texture.webp");
        const std::filesystem::path out_lod_met_p  = make_prefixed_output_path(lod_dir, celestial_num, safe_planet_name, "planet_lod_metrics.txt");
        const std::filesystem::path out_lod_prv_p  = make_prefixed_output_path(lod_dir, celestial_num, safe_planet_name, "planet_lod_preview.png");
        const std::filesystem::path out_lod_cls_p  = make_prefixed_output_path(lod_dir, celestial_num, safe_planet_name, "planet_lod_closeup.png");
        if (!move_replace_file(tmp_lod_glb_p, out_lod_glb_p) ||
            !move_replace_file(tmp_lod_webp_p, out_lod_webp_p) ||
            !move_replace_file(tmp_lod_met_p, out_lod_met_p) ||
            !move_replace_file(tmp_lod_prv_p, out_lod_prv_p) ||
            !move_replace_file(tmp_lod_cls_p, out_lod_cls_p)) {
            std::fprintf(stderr, "[UniquePlanet] Error: Failed to rename LOD outputs in %s\n", lod_dir.string().c_str());
            return 109;
        }
        u_metrics.lod_tris_after = lod_m.after_tris;
        std::printf(
            "[UniquePlanet] E_system LOD OK (Tris: %u->%u [Ocean:%u->%u], Tex: %ux%u->%ux%u, LockDisp: %.1e, GLB: %.2f->%.2f MB, Draco: %u, %u ms)\n",
            lod_m.before_tris, lod_m.after_tris,
            lod_m.before_ocean_tris, lod_m.after_ocean_tris,
            lod_m.before_tex_w, lod_m.before_tex_h, lod_m.after_tex_w, lod_m.after_tex_h,
            lod_m.audit_max_locked_disp,
            static_cast<double>(lod_m.before_glb_bytes) / (1024.0 * 1024.0),
            static_cast<double>(lod_m.after_glb_bytes) / (1024.0 * 1024.0),
            static_cast<unsigned>(lod_m.draco_verified),
            lod_cfg.exec_elapsed_time_ms
        );
    }
    (void)preview_only;

    return 0;
}
