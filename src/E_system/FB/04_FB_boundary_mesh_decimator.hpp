// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef E_SYSTEM_FB_04_FB_BOUNDARY_MESH_DECIMATOR_HPP
#define E_SYSTEM_FB_04_FB_BOUNDARY_MESH_DECIMATOR_HPP

// ============================================================================
// E_system 境界保護 3D ポリゴン削減機能ブロック: 04_FB_boundary_mesh_decimator
// 仕様書: src/E_system/01_FB_docs/04_FB_boundary_mesh_decimator.md
// 責務:
//   - C_system 実寸 GLB (非Draco) を無損でメモリ展開し、海面側面スカート削除を適用
//   - マップ外周エッジ + F_system 自然境界 (outer!=0 / spoke!=0) + G_system ステート国境を特定・固定
//   - 固定外頂点に対して数値正規化済み平面優先 QEM Edge Collapse (Link Condition + 反転防止) を適用
//   - C_system と完全同一の平面 UV 再投影・上向き法線再計算・非多様体/重複/変位 0 自己監査
//   - 縮小 GLB バイナリを後続スケールダウン (01_FB〜03_FB) 向けに書き出す
// ============================================================================

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <queue>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "../../ST/04_PUB_output_geometry.hpp"
#include "../../ST/05_PUB_lod_pipeline.hpp"
#include "../../ST/06_PUB_natural_borders.hpp"
#include "../../ST/07_PUB_state_partition.hpp"

struct DecimatePathsST {
    const char* border_edges_bin_path  = "output/bin/planet_border_edges.bin";
    const char* sector_states_bin_path = "output/bin/planet_sector_states.bin";
    const char* temp_decimated_glb_path = "scratch/planet_diorama_decimated.glb";
};

inline DecimatePathsST make_default_decimate_paths_e04_fb() noexcept {
    return DecimatePathsST{};
}

struct DecimateMetricsST {
    uint64_t before_glb_bytes          = 0ULL;
    uint32_t before_verts              = 0U;
    uint32_t before_tris               = 0U;
    uint32_t after_verts               = 0U;
    uint32_t after_tris                = 0U;
    uint32_t before_ocean_verts        = 0U;
    uint32_t before_ocean_tris         = 0U;
    uint32_t after_ocean_verts         = 0U;
    uint32_t after_ocean_tris          = 0U;
    uint32_t audit_locked_verts        = 0U;
    uint32_t audit_locked_edges        = 0U;
    uint32_t audit_non_manifold_edges  = 0U;
    uint32_t audit_duplicate_faces     = 0U;
    uint32_t ocean_skirt_faces_removed = 0U;
    uint32_t decimate_elapsed_ms       = 0U;
    double   audit_max_locked_disp     = 0.0;
};

namespace e04_detail {

inline constexpr uint32_t E04_GLB_MAGIC_U32      = 0x46546C67U;
inline constexpr uint32_t E04_GLB_CHUNK_JSON_U32 = 0x4E4F534AU;
inline constexpr uint32_t E04_GLB_CHUNK_BIN_U32  = 0x004E4942U;
inline constexpr uint32_t GLTF_CT_USHORT     = 5123U;
inline constexpr uint32_t GLTF_CT_UINT       = 5125U;
inline constexpr uint32_t GLTF_CT_FLOAT      = 5126U;
inline constexpr uint32_t GLTF_TRIANGLES     = 4U;

inline uint32_t read_u32_le(const uint8_t* p) noexcept {
    uint32_t v = 0U;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

inline uint16_t read_u16_le(const uint8_t* p) noexcept {
    uint16_t v = 0U;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

inline float read_f32_le(const uint8_t* p) noexcept {
    float v = 0.0f;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

inline void write_u32_le(uint8_t* p, uint32_t v) noexcept {
    std::memcpy(p, &v, sizeof(v));
}

inline void append_u32_le(std::vector<uint8_t>& dst, uint32_t v) {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
    dst.insert(dst.end(), p, p + 4U);
}

inline void append_f32_le(std::vector<uint8_t>& dst, float v) {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
    dst.insert(dst.end(), p, p + 4U);
}

inline void pad4_vec(std::vector<uint8_t>& dst, uint8_t pad_byte) {
    while ((dst.size() & 3U) != 0U) {
        dst.push_back(pad_byte);
    }
}

// ----------------------------------------------------------------------------
// Minimal order-preserving JSON AST (sufficient for glTF 2.0 round-trip)
// ----------------------------------------------------------------------------
struct JsonVal {
    enum Kind { J_NULL, J_BOOL, J_NUM, J_STR, J_ARR, J_OBJ };
    Kind kind = J_NULL;
    bool bval = false;
    double dval = 0.0;
    int64_t ival = 0;
    bool is_int = false;
    std::string sval;
    std::vector<JsonVal> arr;
    std::vector<std::pair<std::string, JsonVal>> obj;

    JsonVal* find(const std::string& key) noexcept {
        if (kind != J_OBJ) return nullptr;
        for (auto& kv : obj) {
            if (kv.first == key) return &kv.second;
        }
        return nullptr;
    }

    const JsonVal* find(const std::string& key) const noexcept {
        if (kind != J_OBJ) return nullptr;
        for (const auto& kv : obj) {
            if (kv.first == key) return &kv.second;
        }
        return nullptr;
    }

    JsonVal& set(const std::string& key, JsonVal val) {
        if (kind != J_OBJ) {
            kind = J_OBJ;
            obj.clear();
        }
        for (auto& kv : obj) {
            if (kv.first == key) {
                kv.second = std::move(val);
                return kv.second;
            }
        }
        obj.emplace_back(key, std::move(val));
        return obj.back().second;
    }

    static JsonVal make_int(int64_t v) {
        JsonVal j;
        j.kind = J_NUM;
        j.is_int = true;
        j.ival = v;
        j.dval = static_cast<double>(v);
        return j;
    }

    static JsonVal make_num(double v) {
        JsonVal j;
        j.kind = J_NUM;
        j.is_int = false;
        j.dval = v;
        return j;
    }

    static JsonVal make_str(std::string s) {
        JsonVal j;
        j.kind = J_STR;
        j.sval = std::move(s);
        return j;
    }
};

class JsonParser {
public:
    explicit JsonParser(const std::string& src) noexcept : s_(src), pos_(0U) {}

    bool parse(JsonVal& out) {
        skip_ws();
        if (!parse_val(out)) return false;
        skip_ws();
        return pos_ == s_.size();
    }

private:
    const std::string& s_;
    size_t pos_;

    void skip_ws() noexcept {
        while (pos_ < s_.size()) {
            const char c = s_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    bool parse_str_raw(std::string& out) {
        if (pos_ >= s_.size() || s_[pos_] != '"') return false;
        ++pos_;
        out.clear();
        while (pos_ < s_.size()) {
            const char c = s_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= s_.size()) return false;
                const char e = s_[pos_++];
                switch (e) {
                    case '"':  out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/'); break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    case 'u': {
                        if (pos_ + 4U > s_.size()) return false;
                        uint32_t cp = 0U;
                        for (int k = 0; k < 4; ++k) {
                            const char h = s_[pos_++];
                            cp <<= 4U;
                            if (h >= '0' && h <= '9') cp |= static_cast<uint32_t>(h - '0');
                            else if (h >= 'a' && h <= 'f') cp |= static_cast<uint32_t>(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') cp |= static_cast<uint32_t>(h - 'A' + 10);
                            else return false;
                        }
                        if (cp < 0x80U) {
                            out.push_back(static_cast<char>(cp));
                        } else if (cp < 0x800U) {
                            out.push_back(static_cast<char>(0xC0U | (cp >> 6U)));
                            out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
                        } else {
                            out.push_back(static_cast<char>(0xE0U | (cp >> 12U)));
                            out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
                            out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
                        }
                        break;
                    }
                    default: return false;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool parse_val(JsonVal& out) {
        skip_ws();
        if (pos_ >= s_.size()) return false;
        const char c = s_[pos_];
        if (c == 'n') {
            if (s_.compare(pos_, 4U, "null") != 0) return false;
            pos_ += 4U;
            out = JsonVal{};
            out.kind = JsonVal::J_NULL;
            return true;
        }
        if (c == 't') {
            if (s_.compare(pos_, 4U, "true") != 0) return false;
            pos_ += 4U;
            out = JsonVal{};
            out.kind = JsonVal::J_BOOL;
            out.bval = true;
            return true;
        }
        if (c == 'f') {
            if (s_.compare(pos_, 5U, "false") != 0) return false;
            pos_ += 5U;
            out = JsonVal{};
            out.kind = JsonVal::J_BOOL;
            out.bval = false;
            return true;
        }
        if (c == '"') {
            out = JsonVal{};
            out.kind = JsonVal::J_STR;
            return parse_str_raw(out.sval);
        }
        if (c == '[') {
            ++pos_;
            out = JsonVal{};
            out.kind = JsonVal::J_ARR;
            skip_ws();
            if (pos_ < s_.size() && s_[pos_] == ']') {
                ++pos_;
                return true;
            }
            while (true) {
                JsonVal elem;
                if (!parse_val(elem)) return false;
                out.arr.push_back(std::move(elem));
                skip_ws();
                if (pos_ >= s_.size()) return false;
                if (s_[pos_] == ']') {
                    ++pos_;
                    return true;
                }
                if (s_[pos_] != ',') return false;
                ++pos_;
            }
        }
        if (c == '{') {
            ++pos_;
            out = JsonVal{};
            out.kind = JsonVal::J_OBJ;
            skip_ws();
            if (pos_ < s_.size() && s_[pos_] == '}') {
                ++pos_;
                return true;
            }
            while (true) {
                skip_ws();
                std::string key;
                if (!parse_str_raw(key)) return false;
                skip_ws();
                if (pos_ >= s_.size() || s_[pos_] != ':') return false;
                ++pos_;
                JsonVal val;
                if (!parse_val(val)) return false;
                out.obj.emplace_back(std::move(key), std::move(val));
                skip_ws();
                if (pos_ >= s_.size()) return false;
                if (s_[pos_] == '}') {
                    ++pos_;
                    return true;
                }
                if (s_[pos_] != ',') return false;
                ++pos_;
            }
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            const size_t start = pos_;
            bool is_float = false;
            if (s_[pos_] == '-') ++pos_;
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
            if (pos_ < s_.size() && s_[pos_] == '.') {
                is_float = true;
                ++pos_;
                while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
            }
            if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
                is_float = true;
                ++pos_;
                if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
                while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
            }
            if (pos_ == start) return false;
            const std::string num_s = s_.substr(start, pos_ - start);
            out = JsonVal{};
            out.kind = JsonVal::J_NUM;
            if (!is_float) {
                out.is_int = true;
                out.ival = std::strtoll(num_s.c_str(), nullptr, 10);
                out.dval = static_cast<double>(out.ival);
            } else {
                out.is_int = false;
                out.dval = std::strtod(num_s.c_str(), nullptr);
            }
            return true;
        }
        return false;
    }
};

inline void dump_json_str(const std::string& s, std::string& out) {
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20U) {
                    char buf[8]{};
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    out.push_back('"');
}

inline void dump_json(const JsonVal& v, std::string& out) {
    switch (v.kind) {
        case JsonVal::J_NULL: out += "null"; break;
        case JsonVal::J_BOOL: out += (v.bval ? "true" : "false"); break;
        case JsonVal::J_STR:  dump_json_str(v.sval, out); break;
        case JsonVal::J_NUM: {
            if (v.is_int) {
                out += std::to_string(v.ival);
            } else {
                char buf[64]{};
                std::snprintf(buf, sizeof(buf), "%.9g", v.dval);
                out += buf;
            }
            break;
        }
        case JsonVal::J_ARR: {
            out.push_back('[');
            for (size_t i = 0U; i < v.arr.size(); ++i) {
                if (i > 0U) out.push_back(',');
                dump_json(v.arr[i], out);
            }
            out.push_back(']');
            break;
        }
        case JsonVal::J_OBJ: {
            out.push_back('{');
            for (size_t i = 0U; i < v.obj.size(); ++i) {
                if (i > 0U) out.push_back(',');
                dump_json_str(v.obj[i].first, out);
                out.push_back(':');
                dump_json(v.obj[i].second, out);
            }
            out.push_back('}');
            break;
        }
    }
}

// ----------------------------------------------------------------------------
// Garland-Heckbert 4x4 Symmetric Quadric Matrix
// ----------------------------------------------------------------------------
struct Quadric {
    double q[10]{}; // upper triangle: (00, 01, 02, 03, 11, 12, 13, 22, 23, 33)

    void add_plane(double a, double b, double c, double d, double weight) noexcept {
        q[0] += weight * a * a;
        q[1] += weight * a * b;
        q[2] += weight * a * c;
        q[3] += weight * a * d;
        q[4] += weight * b * b;
        q[5] += weight * b * c;
        q[6] += weight * b * d;
        q[7] += weight * c * c;
        q[8] += weight * c * d;
        q[9] += weight * d * d;
    }

    Quadric& operator+=(const Quadric& rhs) noexcept {
        for (int i = 0; i < 10; ++i) q[i] += rhs.q[i];
        return *this;
    }

    double eval(double x, double y, double z) const noexcept {
        const double val =
            q[0] * x * x + 2.0 * q[1] * x * y + 2.0 * q[2] * x * z + 2.0 * q[3] * x +
            q[4] * y * y + 2.0 * q[5] * y * z + 2.0 * q[6] * y +
            q[7] * z * z + 2.0 * q[8] * z + q[9];
        return (val > 0.0) ? val : 0.0;
    }

    bool solve_opt(double& ox, double& oy, double& oz) const noexcept {
        const double a00 = q[0], a01 = q[1], a02 = q[2];
        const double a11 = q[4], a12 = q[5];
        const double a22 = q[7];
        const double b0 = -q[3], b1 = -q[6], b2 = -q[8];

        const double c00 = a11 * a22 - a12 * a12;
        const double c01 = a02 * a12 - a01 * a22;
        const double c02 = a01 * a12 - a02 * a11;
        const double det = a00 * c00 + a01 * c01 + a02 * c02;
        const double scale = std::max({std::abs(a00), std::abs(a11), std::abs(a22), 1.0});
        if (std::abs(det) < 1.0e-9 * scale * scale * scale) {
            return false;
        }
        const double inv = 1.0 / det;
        const double c11 = a00 * a22 - a02 * a02;
        const double c12 = a01 * a02 - a00 * a12;
        const double c22 = a00 * a11 - a01 * a01;
        ox = (c00 * b0 + c01 * b1 + c02 * b2) * inv;
        oy = (c01 * b0 + c11 * b1 + c12 * b2) * inv;
        oz = (c02 * b0 + c12 * b1 + c22 * b2) * inv;
        return std::isfinite(ox) && std::isfinite(oy) && std::isfinite(oz);
    }
};

struct Vec3d {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

inline uint64_t make_edge_key(int32_t a, int32_t b) noexcept {
    const uint32_t lo = static_cast<uint32_t>(std::min(a, b));
    const uint32_t hi = static_cast<uint32_t>(std::max(a, b));
    return (static_cast<uint64_t>(lo) << 32U) | static_cast<uint64_t>(hi);
}

inline void map_point_to_hex_cell(
    double mx,
    double my,
    int32_t W,
    int32_t H,
    int32_t& out_row,
    int32_t& out_col
) noexcept {
    constexpr double STEP_X = static_cast<double>(HEX_GRID_STEP_X_M);
    constexpr double STEP_Y = static_cast<double>(HEX_GRID_STEP_Y_M);
    constexpr double INV_HALF_W = 3.0 / STEP_X;
    constexpr double INV_HALF_H = 1.0 / STEP_Y;

    const int32_t inv_r_est = static_cast<int32_t>(std::llrint(my / STEP_Y));
    double best_d2 = 1.0e30;
    int32_t best_r = 0;
    int32_t best_c = 0;
    for (int32_t dr = -2; dr <= 2; ++dr) {
        const int32_t inv_r = std::clamp<int32_t>(inv_r_est + dr, 0, H - 1);
        const int32_t rr = (H - 1) - inv_r;
        const double odd = ((rr & 1) != 0) ? 0.5 : 0.0;
        const double cy = static_cast<double>(inv_r) * STEP_Y;
        const double dy = (my - cy) * INV_HALF_H;
        const double dy2 = dy * dy;
        const int32_t col_base = static_cast<int32_t>(std::llrint(mx / STEP_X - odd));
        for (int32_t dc = -1; dc <= 1; ++dc) {
            const int32_t cc = std::clamp<int32_t>(col_base + dc, 0, W - 1);
            const double cx = (static_cast<double>(cc) + odd) * STEP_X;
            const double dx = (mx - cx) * INV_HALF_W;
            const double d2 = dx * dx + dy2;
            if (d2 < best_d2) {
                best_d2 = d2;
                best_r = rr;
                best_c = cc;
            }
        }
    }
    out_row = best_r;
    out_col = best_c;
}

inline int32_t planar_hex_neighbor_dir(
    int32_t r0,
    int32_t c0,
    int32_t r1,
    int32_t c1,
    int32_t W,
    int32_t H
) noexcept {
    const bool is_odd = ((r0 & 1) != 0);
    for (int32_t d = 0; d < 6; ++d) {
        const int32_t dx = is_odd ? HEX_ODDQ_ODD_DX[d] : HEX_ODDQ_EVEN_DX[d];
        const int32_t dy = is_odd ? HEX_ODDQ_ODD_DY[d] : HEX_ODDQ_EVEN_DY[d];
        const int32_t nr = r0 + dy;
        const int32_t nc = c0 + dx;
        if (nr >= 0 && nr < H && nc >= 0 && nc < W && nr == r1 && nc == c1) {
            return d;
        }
    }
    return -1;
}

inline bool read_file_bytes(const char* path, std::vector<uint8_t>& out) {
    out.clear();
    if (path == nullptr || path[0] == '\0') return false;
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs.is_open()) return false;
    const auto sz = ifs.tellg();
    if (sz <= 0) return false;
    out.resize(static_cast<size_t>(sz));
    ifs.seekg(0, std::ios::beg);
    ifs.read(reinterpret_cast<char*>(out.data()), sz);
    return ifs.good();
}

struct CollapseCandidate {
    double   cost = 0.0;
    Vec3d    opt_pos{};
    int32_t  u = -1;
    int32_t  v = -1;
    uint32_t ver_u = 0U;
    uint32_t ver_v = 0U;

    bool operator>(const CollapseCandidate& o) const noexcept {
        return cost > o.cost;
    }
};

struct MeshWorkBuffer {
    bool is_ocean = false;
    std::vector<std::array<float, 3>> orig_gltf_pos;
    std::vector<Vec3d>                pos_m; // metric (X=east, Y=north, Z=up)
    std::vector<Vec3d>                pos_n; // normalized (divided by HEX_GRID_STEP_X_M)
    std::vector<uint8_t>              v_locked;
    std::vector<uint8_t>              v_alive;
    std::vector<uint32_t>             v_ver;
    std::vector<Quadric>              v_quad;
    std::vector<std::vector<int32_t>> v_tris;
    std::vector<std::array<int32_t, 3>> tris;
    std::vector<uint8_t>              t_alive;
    std::vector<uint64_t>             locked_edge_keys;
    uint32_t                          alive_tris = 0U;
    double                            ocean_top_z_n = 0.0;
    uint32_t                          skirt_removed = 0U;

    // Compacted glTF buffers
    std::vector<float>    out_pos_gltf;
    std::vector<float>    out_nrm_gltf;
    std::vector<float>    out_uv_gltf;
    std::vector<uint32_t> out_indices;
    float                 pos_min[3]{};
    float                 pos_max[3]{};
    uint32_t              locked_verts_count = 0U;
    uint32_t              locked_edges_count = 0U;
    uint32_t              audit_nm = 0U;
    uint32_t              audit_dup = 0U;
    double                audit_max_disp = 0.0;
};

inline bool decimate_single_mesh(
    const LodPipelineConfigST& cfg,
    const std::vector<uint8_t>& f_border_bytes,
    const std::vector<uint16_t>& g_sector_states,
    bool has_f_borders,
    bool has_g_borders,
    MeshWorkBuffer& m
) {
    constexpr double NORM_SCALE = 1.0 / static_cast<double>(HEX_GRID_STEP_X_M);
    const int32_t W = static_cast<int32_t>(cfg.map_width);
    const int32_t H = static_cast<int32_t>(cfg.map_height);

    // 1. Optional ocean skirt removal (before edge incidence & locking)
    if (m.is_ocean && cfg.flag_strip_ocean_skirt != 0U && !m.tris.empty()) {
        double max_z = -1.0e30;
        for (const auto& p : m.pos_m) {
            if (p.z > max_z) max_z = p.z;
        }
        std::vector<std::array<int32_t, 3>> kept;
        kept.reserve(m.tris.size());
        for (const auto& tri : m.tris) {
            const Vec3d& a = m.pos_m[tri[0]];
            const Vec3d& b = m.pos_m[tri[1]];
            const Vec3d& c = m.pos_m[tri[2]];
            const double area2d = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
            const double dz = std::max({std::abs(a.z - max_z), std::abs(b.z - max_z), std::abs(c.z - max_z)});
            if (dz <= 1.0 && std::abs(area2d) > 1.0e-3) {
                kept.push_back(tri);
            } else {
                ++m.skirt_removed;
            }
        }
        m.tris.swap(kept);
        // Compact vertices after skirt removal
        std::vector<int32_t> remap(m.pos_m.size(), -1);
        std::vector<std::array<float, 3>> new_orig;
        std::vector<Vec3d> new_pm;
        for (auto& tri : m.tris) {
            for (int k = 0; k < 3; ++k) {
                const int32_t ov = tri[k];
                if (remap[ov] < 0) {
                    remap[ov] = static_cast<int32_t>(new_pm.size());
                    new_orig.push_back(m.orig_gltf_pos[ov]);
                    new_pm.push_back(m.pos_m[ov]);
                }
                tri[k] = remap[ov];
            }
        }
        m.orig_gltf_pos.swap(new_orig);
        m.pos_m.swap(new_pm);
    }

    const size_t V = m.pos_m.size();
    const size_t T = m.tris.size();
    if (V < 3U || T == 0U) return false;

    // 2. Enforce consistent CCW upward winding in metric (X, Y) and build normalized coordinates
    m.pos_n.resize(V);
    double ocean_z_sum = 0.0;
    for (size_t v = 0U; v < V; ++v) {
        m.pos_n[v] = {m.pos_m[v].x * NORM_SCALE, m.pos_m[v].y * NORM_SCALE, m.pos_m[v].z * NORM_SCALE};
        ocean_z_sum += m.pos_n[v].z;
    }
    if (m.is_ocean) {
        m.ocean_top_z_n = ocean_z_sum / static_cast<double>(V);
    }

    for (size_t t = 0U; t < T; ++t) {
        auto& tri = m.tris[t];
        const Vec3d& a = m.pos_n[tri[0]];
        const Vec3d& b = m.pos_n[tri[1]];
        const Vec3d& c = m.pos_n[tri[2]];
        const double area2d = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (area2d < 0.0) {
            std::swap(tri[1], tri[2]);
        }
    }

    // 3. Map triangles to (row, col) and edge incidence
    std::vector<int32_t> tri_row(T, 0);
    std::vector<int32_t> tri_col(T, 0);
    std::vector<int32_t> tri_dir(T, 0);
    for (size_t t = 0U; t < T; ++t) {
        const auto& tri = m.tris[t];
        const double mx = (m.pos_m[tri[0]].x + m.pos_m[tri[1]].x + m.pos_m[tri[2]].x) / 3.0;
        const double my = (m.pos_m[tri[0]].y + m.pos_m[tri[1]].y + m.pos_m[tri[2]].y) / 3.0;
        int32_t rr = 0, cc = 0;
        map_point_to_hex_cell(mx, my, W, H, rr, cc);
        tri_row[t] = rr;
        tri_col[t] = cc;

        const double odd = ((rr & 1) != 0) ? 0.5 : 0.0;
        const double cx = (static_cast<double>(cc) + odd) * static_cast<double>(HEX_GRID_STEP_X_M);
        const double cy = static_cast<double>((H - 1) - rr) * static_cast<double>(HEX_GRID_STEP_Y_M);
        double ang_deg = std::atan2(mx - cx, my - cy) * (180.0 / 3.14159265358979323846);
        if (ang_deg < 0.0) ang_deg += 360.0;
        // Wedge d is centered on d*60 deg -> shift by +30 deg to classify into 0..5
        const int32_t d = static_cast<int32_t>(std::floor((ang_deg + 30.0) / 60.0)) % 6;
        tri_dir[t] = std::clamp<int32_t>(d, 0, 5);
    }

    struct EdgeInc {
        int32_t t0 = -1;
        int32_t t1 = -1;
        int32_t count = 0;
    };
    std::unordered_map<uint64_t, EdgeInc> edge_map;
    edge_map.reserve(T * 2U);
    for (size_t t = 0U; t < T; ++t) {
        const auto& tri = m.tris[t];
        for (int k = 0; k < 3; ++k) {
            const uint64_t key = make_edge_key(tri[k], tri[(k + 1) % 3]);
            auto& inc = edge_map[key];
            if (inc.count == 0) inc.t0 = static_cast<int32_t>(t);
            else if (inc.count == 1) inc.t1 = static_cast<int32_t>(t);
            ++inc.count;
        }
    }

    // 4. Identify locked edges and vertices (Map Perimeter + F_system + G_system)
    m.v_locked.assign(V, 0U);
    m.locked_edge_keys.clear();
    auto lock_edge = [&](uint64_t key) {
        const int32_t a = static_cast<int32_t>(key >> 32U);
        const int32_t b = static_cast<int32_t>(key & 0xFFFFFFFFULL);
        m.v_locked[a] = 1U;
        m.v_locked[b] = 1U;
        m.locked_edge_keys.push_back(key);
    };

    for (const auto& kv : edge_map) {
        const uint64_t key = kv.first;
        const EdgeInc& inc = kv.second;
        if (inc.count != 2 || inc.t0 < 0 || inc.t1 < 0) {
            // Perimeter or non-shared boundary edge -> always locked
            lock_edge(key);
            continue;
        }
        const int32_t r0 = tri_row[inc.t0], c0 = tri_col[inc.t0];
        const int32_t r1 = tri_row[inc.t1], c1 = tri_col[inc.t1];
        if (r0 == r1 && c0 == c1) {
            continue;
        }
        const int32_t d0 = planar_hex_neighbor_dir(r0, c0, r1, c1, W, H);
        if (d0 < 0) {
            lock_edge(key);
            continue;
        }
        const int32_t d1 = hex_oddq_opposite_dir_st04(d0);
        const size_t u = static_cast<size_t>(r0) * static_cast<size_t>(W) + static_cast<size_t>(c0);
        const size_t v = static_cast<size_t>(r1) * static_cast<size_t>(W) + static_cast<size_t>(c1);
        bool should_lock = false;

        if (has_f_borders) {
            const uint8_t ot0 = static_cast<uint8_t>(unpack_outer_edge_type_st06(f_border_bytes[u * 6U + static_cast<size_t>(d0)]));
            const uint8_t ot1 = static_cast<uint8_t>(unpack_outer_edge_type_st06(f_border_bytes[v * 6U + static_cast<size_t>(d1)]));
            if (m.is_ocean) {
                if (ot0 == static_cast<uint8_t>(BorderEdgeType::LAND_SEA) ||
                    ot0 == static_cast<uint8_t>(BorderEdgeType::RADIATION) ||
                    ot1 == static_cast<uint8_t>(BorderEdgeType::LAND_SEA) ||
                    ot1 == static_cast<uint8_t>(BorderEdgeType::RADIATION)) {
                    should_lock = true;
                }
            } else {
                if (ot0 != 0U || ot1 != 0U) {
                    should_lock = true;
                }
            }
        }
        if (!should_lock && has_g_borders) {
            const uint16_t su_ccw = g_sector_states[u * 6U + static_cast<size_t>((d0 + 5) % 6)];
            const uint16_t su_cw  = g_sector_states[u * 6U + static_cast<size_t>(d0)];
            const uint16_t sv_cw  = g_sector_states[v * 6U + static_cast<size_t>(d1)];
            const uint16_t sv_ccw = g_sector_states[v * 6U + static_cast<size_t>((d1 + 5) % 6)];
            if (su_ccw != sv_cw || su_cw != sv_ccw) {
                should_lock = true;
            }
        }
        if (should_lock) {
            lock_edge(key);
        }
    }

    // Lock internal spoke / split cells on Terrain (rivers, deep valleys, sector-split states)
    if (!m.is_ocean) {
        std::unordered_set<uint64_t> locked_set(m.locked_edge_keys.begin(), m.locked_edge_keys.end());
        for (size_t t = 0U; t < T; ++t) {
            const size_t u = static_cast<size_t>(tri_row[t]) * static_cast<size_t>(W) + static_cast<size_t>(tri_col[t]);
            const int32_t d = tri_dir[t];
            bool split_wedge = false;
            if (has_f_borders) {
                const uint8_t sp = static_cast<uint8_t>(unpack_spoke_edge_type_st06(f_border_bytes[u * 6U + static_cast<size_t>(d)]));
                if (sp != 0U) split_wedge = true;
            }
            if (!split_wedge && has_g_borders) {
                const uint16_t sc0 = g_sector_states[u * 6U + static_cast<size_t>(d)];
                const uint16_t sc1 = g_sector_states[u * 6U + static_cast<size_t>((d + 5) % 6)];
                if (sc0 != sc1) split_wedge = true;
            }
            if (split_wedge) {
                const auto& tri = m.tris[t];
                for (int k = 0; k < 3; ++k) {
                    const uint64_t key = make_edge_key(tri[k], tri[(k + 1) % 3]);
                    if (locked_set.insert(key).second) {
                        lock_edge(key);
                    }
                }
            }
        }
    }

    std::sort(m.locked_edge_keys.begin(), m.locked_edge_keys.end());
    m.locked_edge_keys.erase(
        std::unique(m.locked_edge_keys.begin(), m.locked_edge_keys.end()),
        m.locked_edge_keys.end()
    );
    m.locked_edges_count = static_cast<uint32_t>(m.locked_edge_keys.size());
    m.locked_verts_count = 0U;
    for (size_t v = 0U; v < V; ++v) {
        if (m.v_locked[v] != 0U) ++m.locked_verts_count;
    }

    // 5. Initialize QEM structures & vertex-triangle incidence
    m.v_alive.assign(V, 1U);
    m.v_ver.assign(V, 0U);
    m.v_quad.assign(V, Quadric{});
    m.v_tris.assign(V, std::vector<int32_t>{});
    m.t_alive.assign(T, 1U);
    m.alive_tris = static_cast<uint32_t>(T);

    for (size_t t = 0U; t < T; ++t) {
        const auto& tri = m.tris[t];
        for (int k = 0; k < 3; ++k) {
            m.v_tris[tri[k]].push_back(static_cast<int32_t>(t));
        }
        const Vec3d& a = m.pos_n[tri[0]];
        const Vec3d& b = m.pos_n[tri[1]];
        const Vec3d& c = m.pos_n[tri[2]];
        const double ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z;
        const double vx = c.x - a.x, vy = c.y - a.y, vz = c.z - a.z;
        const double nx = uy * vz - uz * vy;
        const double ny = uz * vx - ux * vz;
        const double nz = ux * vy - uy * vx;
        const double len = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (len > 1.0e-18) {
            const double inv = 1.0 / len;
            const double pa = nx * inv;
            const double pb = ny * inv;
            const double pc = nz * inv;
            const double pd = -(pa * a.x + pb * a.y + pc * a.z);
            const double area = 0.5 * len;
            for (int k = 0; k < 3; ++k) {
                m.v_quad[tri[k]].add_plane(pa, pb, pc, pd, area);
            }
        }
    }

    auto make_candidate = [&](int32_t a, int32_t b, CollapseCandidate& cand) -> bool {
        if (a == b || m.v_alive[a] == 0U || m.v_alive[b] == 0U) return false;
        const bool la = (m.v_locked[a] != 0U);
        const bool lb = (m.v_locked[b] != 0U);
        if (la && lb) return false;
        int32_t u = a;
        int32_t v = b;
        if (la && !lb) {
            u = b;
            v = a; // always collapse free u -> locked v
        }

        const Vec3d& pu = m.pos_n[u];
        const Vec3d& pv = m.pos_n[v];
        const double dx = pv.x - pu.x, dy = pv.y - pu.y, dz = pv.z - pu.z;
        const double len2 = dx * dx + dy * dy + dz * dz;

        const Quadric Q = [&]() {
            Quadric res = m.v_quad[u];
            res += m.v_quad[v];
            return res;
        }();

        Vec3d best_p = pv;
        double best_err = Q.eval(pv.x, pv.y, pv.z);
        if (m.v_locked[v] == 0U) {
            auto try_pt = [&](const Vec3d& p) {
                const double e = Q.eval(p.x, p.y, p.z);
                if (e < best_err) {
                    best_err = e;
                    best_p = p;
                }
            };
            Vec3d mid{0.5 * (pu.x + pv.x), 0.5 * (pu.y + pv.y), m.is_ocean ? m.ocean_top_z_n : 0.5 * (pu.z + pv.z)};
            try_pt(mid);
            try_pt(pu);
            if (!m.is_ocean) {
                double ox = 0.0, oy = 0.0, oz = 0.0;
                if (Q.solve_opt(ox, oy, oz)) {
                    const double d_mid2 = (ox - mid.x) * (ox - mid.x) + (oy - mid.y) * (oy - mid.y) + (oz - mid.z) * (oz - mid.z);
                    if (d_mid2 <= 4.0 * len2 + 1.0e-12) {
                        try_pt(Vec3d{ox, oy, oz});
                    }
                }
            }
        }
        if (m.is_ocean) {
            best_p.z = m.ocean_top_z_n;
        }

        // Tiny edge-length tie-breaker so zero-error flat regions collapse strictly first
        cand.cost = best_err + 1.0e-9 * len2;
        cand.opt_pos = best_p;
        cand.u = u;
        cand.v = v;
        cand.ver_u = m.v_ver[u];
        cand.ver_v = m.v_ver[v];
        return std::isfinite(cand.cost);
    };

    std::priority_queue<CollapseCandidate, std::vector<CollapseCandidate>, std::greater<CollapseCandidate>> heap;
    for (const auto& kv : edge_map) {
        if (kv.second.count != 2) continue;
        const int32_t a = static_cast<int32_t>(kv.first >> 32U);
        const int32_t b = static_cast<int32_t>(kv.first & 0xFFFFFFFFULL);
        CollapseCandidate cand;
        if (make_candidate(a, b, cand)) {
            heap.push(cand);
        }
    }

    const uint32_t target_tris = m.is_ocean ? cfg.decimate_ocean_target_tris : cfg.decimate_target_tris;
    const double max_qem_cost = static_cast<double>(cfg.decimate_max_qem_error);

    std::vector<int32_t> shared_tris;
    std::vector<int32_t> nbrs_u;
    std::vector<int32_t> nbrs_v;
    std::vector<int32_t> union_tris;
    shared_tris.reserve(8U);
    nbrs_u.reserve(32U);
    nbrs_v.reserve(32U);
    union_tris.reserve(64U);

    auto collect_nbrs = [&](int32_t v, std::vector<int32_t>& out_nbrs) {
        out_nbrs.clear();
        for (int32_t t : m.v_tris[v]) {
            if (m.t_alive[t] == 0U) continue;
            for (int k = 0; k < 3; ++k) {
                const int32_t w = m.tris[t][k];
                if (w != v) out_nbrs.push_back(w);
            }
        }
        std::sort(out_nbrs.begin(), out_nbrs.end());
        out_nbrs.erase(std::unique(out_nbrs.begin(), out_nbrs.end()), out_nbrs.end());
    };

    // 6. Execute QEM collapse loop
    while (!heap.empty() && m.alive_tris > target_tris) {
        const CollapseCandidate top = heap.top();
        heap.pop();
        const int32_t u = top.u;
        const int32_t v = top.v;
        if (m.v_alive[u] == 0U || m.v_alive[v] == 0U) continue;
        if (m.v_ver[u] != top.ver_u || m.v_ver[v] != top.ver_v) continue;
        if (m.v_locked[u] != 0U) continue;
        if (!m.is_ocean && top.cost > max_qem_cost) break;

        // Verify shared triangles == 2
        shared_tris.clear();
        for (int32_t tu : m.v_tris[u]) {
            if (m.t_alive[tu] == 0U) continue;
            const auto& tri = m.tris[tu];
            if (tri[0] == v || tri[1] == v || tri[2] == v) {
                shared_tris.push_back(tu);
            }
        }
        if (shared_tris.size() != 2U) continue;

        // Verify exact Link Condition: |N(u) ∩ N(v)| == 2
        collect_nbrs(u, nbrs_u);
        collect_nbrs(v, nbrs_v);
        uint32_t common_cnt = 0U;
        size_t iu = 0U, iv = 0U;
        while (iu < nbrs_u.size() && iv < nbrs_v.size()) {
            if (nbrs_u[iu] < nbrs_v[iv]) ++iu;
            else if (nbrs_v[iv] < nbrs_u[iu]) ++iv;
            else {
                ++common_cnt;
                ++iu;
                ++iv;
            }
        }
        if (common_cnt != 2U) continue;

        // Geometry foldover & quality check on all surviving incident triangles
        union_tris.clear();
        for (int32_t t : m.v_tris[u]) {
            if (m.t_alive[t] != 0U && t != shared_tris[0] && t != shared_tris[1]) union_tris.push_back(t);
        }
        for (int32_t t : m.v_tris[v]) {
            if (m.t_alive[t] != 0U && t != shared_tris[0] && t != shared_tris[1]) union_tris.push_back(t);
        }

        bool geom_ok = true;
        for (int32_t t : union_tris) {
            const auto& tri = m.tris[t];
            const Vec3d& oa = m.pos_n[tri[0]];
            const Vec3d& ob = m.pos_n[tri[1]];
            const Vec3d& oc = m.pos_n[tri[2]];
            const Vec3d na = (tri[0] == u || tri[0] == v) ? top.opt_pos : oa;
            const Vec3d nb = (tri[1] == u || tri[1] == v) ? top.opt_pos : ob;
            const Vec3d nc = (tri[2] == u || tri[2] == v) ? top.opt_pos : oc;

            const double abx = nb.x - na.x, aby = nb.y - na.y;
            const double acx = nc.x - na.x, acy = nc.y - na.y;
            const double bcx = nc.x - nb.x, bcy = nc.y - nb.y;
            const double area2d = 0.5 * (abx * acy - aby * acx);
            if (area2d <= 1.0e-11) {
                geom_ok = false;
                break;
            }
            const double e2 = (abx * abx + aby * aby) + (acx * acx + acy * acy) + (bcx * bcx + bcy * bcy);
            const double qual = (e2 > 1.0e-18) ? (6.928203230275509 * area2d / e2) : 0.0;
            if (qual < (m.is_ocean ? 1.0e-4 : 1.0e-3)) {
                geom_ok = false;
                break;
            }
            if (!m.is_ocean) {
                const double oux = ob.x - oa.x, ouy = ob.y - oa.y, ouz = ob.z - oa.z;
                const double ovx = oc.x - oa.x, ovy = oc.y - oa.y, ovz = oc.z - oa.z;
                double onx = ouy * ovz - ouz * ovy, ony = ouz * ovx - oux * ovz, onz = oux * ovy - ouy * ovx;
                const double ol = std::sqrt(onx * onx + ony * ony + onz * onz);

                const double nux = nb.x - na.x, nuy = nb.y - na.y, nuz = nb.z - na.z;
                const double nvx = nc.x - na.x, nvy = nc.y - na.y, nvz = nc.z - na.z;
                double nnx = nuy * nvz - nuz * nvy, nny = nuz * nvx - nux * nvz, nnz = nux * nvy - nuy * nvx;
                const double nl = std::sqrt(nnx * nnx + nny * nny + nnz * nnz);
                if (ol > 1.0e-18 && nl > 1.0e-18) {
                    const double dot = (onx * nnx + ony * nny + onz * nnz) / (ol * nl);
                    if (dot < 0.25) {
                        geom_ok = false;
                        break;
                    }
                }
            }
        }
        if (!geom_ok) continue;

        // Perform collapse u -> v
        m.t_alive[shared_tris[0]] = 0U;
        m.t_alive[shared_tris[1]] = 0U;
        m.alive_tris -= 2U;

        if (m.v_locked[v] == 0U) {
            m.pos_n[v] = top.opt_pos;
            m.pos_m[v] = {
                top.opt_pos.x * static_cast<double>(HEX_GRID_STEP_X_M),
                top.opt_pos.y * static_cast<double>(HEX_GRID_STEP_X_M),
                top.opt_pos.z * static_cast<double>(HEX_GRID_STEP_X_M)
            };
        }
        m.v_quad[v] += m.v_quad[u];
        m.v_alive[u] = 0U;
        ++m.v_ver[v];

        std::vector<int32_t> clean_vtris;
        clean_vtris.reserve(m.v_tris[u].size() + m.v_tris[v].size());
        for (int32_t t : m.v_tris[v]) {
            if (m.t_alive[t] != 0U) clean_vtris.push_back(t);
        }
        for (int32_t t : m.v_tris[u]) {
            if (m.t_alive[t] == 0U) continue;
            auto& tri = m.tris[t];
            for (int k = 0; k < 3; ++k) {
                if (tri[k] == u) tri[k] = v;
            }
            clean_vtris.push_back(t);
        }
        m.v_tris[u].clear();
        m.v_tris[v].swap(clean_vtris);

        collect_nbrs(v, nbrs_v);
        for (int32_t nb : nbrs_v) {
            CollapseCandidate nc;
            if (make_candidate(v, nb, nc)) {
                heap.push(nc);
            }
        }
    }

    // 7. Compact surviving mesh, exact locked coords, UV re-projection & smooth upward normals
    std::vector<int32_t> out_vmap(V, -1);
    std::vector<int32_t> old_vlist;
    old_vlist.reserve(V);
    m.out_indices.clear();
    m.out_indices.reserve(static_cast<size_t>(m.alive_tris) * 3U);

    for (size_t t = 0U; t < T; ++t) {
        if (m.t_alive[t] == 0U) continue;
        const auto& tri = m.tris[t];
        for (int k = 0; k < 3; ++k) {
            const int32_t ov = tri[k];
            if (out_vmap[ov] < 0) {
                out_vmap[ov] = static_cast<int32_t>(old_vlist.size());
                old_vlist.push_back(ov);
            }
            m.out_indices.push_back(static_cast<uint32_t>(out_vmap[ov]));
        }
    }

    const size_t new_V = old_vlist.size();
    const size_t new_T = m.out_indices.size() / 3U;
    if (new_V < 3U || new_T == 0U) return false;

    m.out_pos_gltf.resize(new_V * 3U);
    m.out_uv_gltf.resize(new_V * 2U);
    m.out_nrm_gltf.assign(new_V * 3U, 0.0f);
    m.audit_max_disp = 0.0;

    m.pos_min[0] = m.pos_min[1] = m.pos_min[2] = std::numeric_limits<float>::max();
    m.pos_max[0] = m.pos_max[1] = m.pos_max[2] = -std::numeric_limits<float>::max();

    const double span_u = static_cast<double>(W) + (1.0 / 6.0);
    const double span_v = static_cast<double>(H) + 1.0;

    for (size_t nv = 0U; nv < new_V; ++nv) {
        const int32_t ov = old_vlist[nv];
        float gx, gy, gz;
        if (m.v_locked[ov] != 0U) {
            gx = m.orig_gltf_pos[ov][0];
            gy = m.orig_gltf_pos[ov][1];
            gz = m.orig_gltf_pos[ov][2];
            const double dx = static_cast<double>(gx) - static_cast<double>(m.orig_gltf_pos[ov][0]);
            const double dy = static_cast<double>(gy) - static_cast<double>(m.orig_gltf_pos[ov][1]);
            const double dz = static_cast<double>(gz) - static_cast<double>(m.orig_gltf_pos[ov][2]);
            m.audit_max_disp = std::max(m.audit_max_disp, std::sqrt(dx * dx + dy * dy + dz * dz));
        } else {
            gx = static_cast<float>(m.pos_m[ov].x);
            gy = static_cast<float>(m.pos_m[ov].z);
            gz = static_cast<float>(-m.pos_m[ov].y);
        }
        m.out_pos_gltf[nv * 3U + 0U] = gx;
        m.out_pos_gltf[nv * 3U + 1U] = gy;
        m.out_pos_gltf[nv * 3U + 2U] = gz;
        m.pos_min[0] = std::min(m.pos_min[0], gx);
        m.pos_min[1] = std::min(m.pos_min[1], gy);
        m.pos_min[2] = std::min(m.pos_min[2], gz);
        m.pos_max[0] = std::max(m.pos_max[0], gx);
        m.pos_max[1] = std::max(m.pos_max[1], gy);
        m.pos_max[2] = std::max(m.pos_max[2], gz);

        const double mx = static_cast<double>(gx);
        const double my = -static_cast<double>(gz);
        const double u_proj = (mx / static_cast<double>(HEX_GRID_STEP_X_M) + (1.0 / 3.0)) / span_u;
        const double v_bld  = (my / static_cast<double>(HEX_GRID_STEP_Y_M) + 1.0) / span_v;
        m.out_uv_gltf[nv * 2U + 0U] = static_cast<float>(u_proj);
        m.out_uv_gltf[nv * 2U + 1U] = static_cast<float>(1.0 - v_bld);
    }

    // Winding check in glTF (X=east, Y=up, Z=-north): ensure outward normal has +Y
    std::vector<double> nrm_accum(new_V * 3U, 0.0);
    for (size_t t = 0U; t < new_T; ++t) {
        uint32_t i0 = m.out_indices[t * 3U + 0U];
        uint32_t i1 = m.out_indices[t * 3U + 1U];
        uint32_t i2 = m.out_indices[t * 3U + 2U];
        const double x0 = m.out_pos_gltf[i0 * 3U + 0U], y0 = m.out_pos_gltf[i0 * 3U + 1U], z0 = m.out_pos_gltf[i0 * 3U + 2U];
        const double x1 = m.out_pos_gltf[i1 * 3U + 0U], y1 = m.out_pos_gltf[i1 * 3U + 1U], z1 = m.out_pos_gltf[i1 * 3U + 2U];
        const double x2 = m.out_pos_gltf[i2 * 3U + 0U], y2 = m.out_pos_gltf[i2 * 3U + 1U], z2 = m.out_pos_gltf[i2 * 3U + 2U];
        const double ux = x1 - x0, uy = y1 - y0, uz = z1 - z0;
        const double vx = x2 - x0, vy = y2 - y0, vz = z2 - z0;
        double nx = uy * vz - uz * vy;
        double ny = uz * vx - ux * vz;
        double nz = ux * vy - uy * vx;
        if (ny < 0.0) {
            std::swap(m.out_indices[t * 3U + 1U], m.out_indices[t * 3U + 2U]);
            std::swap(i1, i2);
            nx = -nx;
            ny = -ny;
            nz = -nz;
        }
        for (uint32_t vi : {i0, i1, i2}) {
            nrm_accum[vi * 3U + 0U] += nx;
            nrm_accum[vi * 3U + 1U] += ny;
            nrm_accum[vi * 3U + 2U] += nz;
        }
    }
    for (size_t nv = 0U; nv < new_V; ++nv) {
        if (m.is_ocean) {
            m.out_nrm_gltf[nv * 3U + 0U] = 0.0f;
            m.out_nrm_gltf[nv * 3U + 1U] = 1.0f;
            m.out_nrm_gltf[nv * 3U + 2U] = 0.0f;
        } else {
            const double nx = nrm_accum[nv * 3U + 0U];
            const double ny = nrm_accum[nv * 3U + 1U];
            const double nz = nrm_accum[nv * 3U + 2U];
            const double l = std::sqrt(nx * nx + ny * ny + nz * nz);
            if (l > 1.0e-18) {
                const double inv = 1.0 / l;
                m.out_nrm_gltf[nv * 3U + 0U] = static_cast<float>(nx * inv);
                m.out_nrm_gltf[nv * 3U + 1U] = static_cast<float>(ny * inv);
                m.out_nrm_gltf[nv * 3U + 2U] = static_cast<float>(nz * inv);
            } else {
                m.out_nrm_gltf[nv * 3U + 1U] = 1.0f;
            }
        }
    }

    // 8. Final topological audit (non-manifold edges == 0, duplicate faces == 0, all locked edges preserved)
    std::unordered_map<uint64_t, uint32_t> final_edges;
    final_edges.reserve(new_T * 2U);
    struct TriKey {
        uint32_t a, b, c;
        bool operator<(const TriKey& o) const noexcept {
            if (a != o.a) return a < o.a;
            if (b != o.b) return b < o.b;
            return c < o.c;
        }
        bool operator==(const TriKey& o) const noexcept {
            return a == o.a && b == o.b && c == o.c;
        }
    };
    std::vector<TriKey> tri_sigs;
    tri_sigs.reserve(new_T);
    for (size_t t = 0U; t < new_T; ++t) {
        const uint32_t i0 = m.out_indices[t * 3U + 0U];
        const uint32_t i1 = m.out_indices[t * 3U + 1U];
        const uint32_t i2 = m.out_indices[t * 3U + 2U];
        ++final_edges[make_edge_key(static_cast<int32_t>(i0), static_cast<int32_t>(i1))];
        ++final_edges[make_edge_key(static_cast<int32_t>(i1), static_cast<int32_t>(i2))];
        ++final_edges[make_edge_key(static_cast<int32_t>(i2), static_cast<int32_t>(i0))];
        std::array<uint32_t, 3> s{i0, i1, i2};
        std::sort(s.begin(), s.end());
        tri_sigs.push_back(TriKey{s[0], s[1], s[2]});
    }
    std::sort(tri_sigs.begin(), tri_sigs.end());
    const size_t uniq_tris = static_cast<size_t>(std::unique(tri_sigs.begin(), tri_sigs.end()) - tri_sigs.begin());
    m.audit_dup = static_cast<uint32_t>(new_T - uniq_tris);
    m.audit_nm = 0U;
    for (const auto& kv : final_edges) {
        if (kv.second != 1U && kv.second != 2U) {
            ++m.audit_nm;
        }
    }
    for (uint64_t lkey : m.locked_edge_keys) {
        const int32_t oa = static_cast<int32_t>(lkey >> 32U);
        const int32_t ob = static_cast<int32_t>(lkey & 0xFFFFFFFFULL);
        const int32_t na = out_vmap[oa];
        const int32_t nb = out_vmap[ob];
        if (na < 0 || nb < 0 || final_edges.find(make_edge_key(na, nb)) == final_edges.end()) {
            return false;
        }
    }
    return (m.audit_nm == 0U && m.audit_dup == 0U && m.audit_max_disp == 0.0);
}

} // namespace e04_detail

inline LodPipelineDiagCode e04_decimate_glb_boundary_locked_fb(
    const LodPipelineConfigST& cfg,
    const char* input_glb_path,
    const DecimatePathsST& paths,
    DecimateMetricsST& out_metrics
) {
    using namespace e04_detail;
    out_metrics = DecimateMetricsST{};
    const auto t_start = std::chrono::steady_clock::now();

    std::vector<uint8_t> raw_glb;
    if (!read_file_bytes(input_glb_path, raw_glb) || raw_glb.size() < 20U) {
        return FAIL_LOD_INPUT_GLB_MISSING;
    }
    out_metrics.before_glb_bytes = static_cast<uint64_t>(raw_glb.size());

    if (read_u32_le(raw_glb.data()) != E04_GLB_MAGIC_U32 || read_u32_le(raw_glb.data() + 4U) != 2U) {
        return FAIL_LOD_INPUT_GLB_MISSING;
    }

    size_t off = 12U;
    std::string json_str;
    std::vector<uint8_t> bin_buf;
    while (off + 8U <= raw_glb.size()) {
        const uint32_t clen = read_u32_le(raw_glb.data() + off);
        const uint32_t ctype = read_u32_le(raw_glb.data() + off + 4U);
        off += 8U;
        if (off + clen > raw_glb.size()) return FAIL_LOD_OUTPUT_VERIFY_ERROR;
        if (ctype == E04_GLB_CHUNK_JSON_U32 && json_str.empty()) {
            json_str.assign(reinterpret_cast<const char*>(raw_glb.data() + off), clen);
        } else if (ctype == E04_GLB_CHUNK_BIN_U32 && bin_buf.empty()) {
            bin_buf.assign(raw_glb.begin() + static_cast<std::ptrdiff_t>(off),
                           raw_glb.begin() + static_cast<std::ptrdiff_t>(off + clen));
        }
        off += clen;
    }
    if (json_str.empty() || bin_buf.empty()) {
        return FAIL_LOD_INPUT_GLB_MISSING;
    }

    JsonVal gltf;
    JsonParser parser(json_str);
    if (!parser.parse(gltf) || gltf.kind != JsonVal::J_OBJ) {
        return FAIL_LOD_INPUT_GLB_MISSING;
    }

    // Load F_system border edges and G_system sector states
    const size_t n_cells = static_cast<size_t>(cfg.map_width) * static_cast<size_t>(cfg.map_height);
    const size_t n_sectors = n_cells * 6U;

    std::vector<uint8_t> f_border_bytes;
    bool has_f_borders = false;
    if (cfg.flag_lock_f_borders != 0U && read_file_bytes(paths.border_edges_bin_path, f_border_bytes)) {
        if (f_border_bytes.size() == n_sectors) {
            has_f_borders = true;
        }
    }

    std::vector<uint16_t> g_sector_states;
    bool has_g_borders = false;
    std::vector<uint8_t> g_raw;
    if (cfg.flag_lock_g_borders != 0U && read_file_bytes(paths.sector_states_bin_path, g_raw)) {
        const size_t expected_hdr = sizeof(SectorStatesHeaderST) + n_sectors * sizeof(uint16_t);
        const size_t expected_raw = n_sectors * sizeof(uint16_t);
        if (g_raw.size() == expected_hdr) {
            g_sector_states.resize(n_sectors);
            std::memcpy(g_sector_states.data(), g_raw.data() + sizeof(SectorStatesHeaderST), n_sectors * sizeof(uint16_t));
            has_g_borders = true;
        } else if (g_raw.size() == expected_raw) {
            g_sector_states.resize(n_sectors);
            std::memcpy(g_sector_states.data(), g_raw.data(), n_sectors * sizeof(uint16_t));
            has_g_borders = true;
        }
    }

    JsonVal* meshes_v = gltf.find("meshes");
    JsonVal* accessors_v = gltf.find("accessors");
    JsonVal* bvs_v = gltf.find("bufferViews");
    JsonVal* bufs_v = gltf.find("buffers");
    if (!meshes_v || meshes_v->kind != JsonVal::J_ARR ||
        !accessors_v || accessors_v->kind != JsonVal::J_ARR ||
        !bvs_v || bvs_v->kind != JsonVal::J_ARR ||
        !bufs_v || bufs_v->kind != JsonVal::J_ARR || bufs_v->arr.empty()) {
        return FAIL_LOD_INPUT_GLB_MISSING;
    }

    auto append_bv_and_accessor = [&](const void* data, size_t nbytes, const char* type_str,
                                      uint32_t comp_type, size_t count,
                                      const float* mn3, const float* mx3) -> int64_t {
        pad4_vec(bin_buf, 0x00U);
        const size_t bv_off = bin_buf.size();
        const uint8_t* bp = reinterpret_cast<const uint8_t*>(data);
        bin_buf.insert(bin_buf.end(), bp, bp + nbytes);
        pad4_vec(bin_buf, 0x00U);

        JsonVal bv;
        bv.kind = JsonVal::J_OBJ;
        bv.set("buffer", JsonVal::make_int(0));
        bv.set("byteOffset", JsonVal::make_int(static_cast<int64_t>(bv_off)));
        bv.set("byteLength", JsonVal::make_int(static_cast<int64_t>(nbytes)));
        const int64_t bv_idx = static_cast<int64_t>(bvs_v->arr.size());
        bvs_v->arr.push_back(std::move(bv));

        JsonVal acc;
        acc.kind = JsonVal::J_OBJ;
        acc.set("bufferView", JsonVal::make_int(bv_idx));
        acc.set("componentType", JsonVal::make_int(static_cast<int64_t>(comp_type)));
        acc.set("count", JsonVal::make_int(static_cast<int64_t>(count)));
        acc.set("type", JsonVal::make_str(type_str));
        if (mn3 != nullptr && mx3 != nullptr) {
            JsonVal jmin, jmax;
            jmin.kind = JsonVal::J_ARR;
            jmax.kind = JsonVal::J_ARR;
            for (int k = 0; k < 3; ++k) {
                jmin.arr.push_back(JsonVal::make_num(static_cast<double>(mn3[k])));
                jmax.arr.push_back(JsonVal::make_num(static_cast<double>(mx3[k])));
            }
            acc.set("min", std::move(jmin));
            acc.set("max", std::move(jmax));
        }
        const int64_t acc_idx = static_cast<int64_t>(accessors_v->arr.size());
        accessors_v->arr.push_back(std::move(acc));
        return acc_idx;
    };

    for (auto& mesh_v : meshes_v->arr) {
        if (mesh_v.kind != JsonVal::J_OBJ) continue;
        const JsonVal* name_v = mesh_v.find("name");
        const std::string mname = (name_v && name_v->kind == JsonVal::J_STR) ? name_v->sval : "";
        const bool is_ocean = (mname == "Planet_Ocean_Surface") || (mname.find("Ocean") != std::string::npos);

        JsonVal* prims_v = mesh_v.find("primitives");
        if (!prims_v || prims_v->kind != JsonVal::J_ARR || prims_v->arr.empty()) continue;
        JsonVal& prim = prims_v->arr[0];
        if (prim.find("extensions") != nullptr && prim.find("extensions")->find("KHR_draco_mesh_compression") != nullptr) {
            return FAIL_LOD_INPUT_GLB_MISSING;
        }
        const JsonVal* mode_v = prim.find("mode");
        if (mode_v != nullptr && mode_v->kind == JsonVal::J_NUM && mode_v->ival != GLTF_TRIANGLES) {
            return FAIL_LOD_INPUT_GLB_MISSING;
        }
        JsonVal* attrs_v = prim.find("attributes");
        JsonVal* idx_v = prim.find("indices");
        if (!attrs_v || !idx_v) return FAIL_LOD_INPUT_GLB_MISSING;
        const JsonVal* pos_acc_id_v = attrs_v->find("POSITION");
        if (!pos_acc_id_v) return FAIL_LOD_INPUT_GLB_MISSING;

        const size_t pos_acc_id = static_cast<size_t>(pos_acc_id_v->ival);
        const size_t idx_acc_id = static_cast<size_t>(idx_v->ival);
        if (pos_acc_id >= accessors_v->arr.size() || idx_acc_id >= accessors_v->arr.size()) {
            return FAIL_LOD_INPUT_GLB_MISSING;
        }
        const JsonVal& pos_acc = accessors_v->arr[pos_acc_id];
        const JsonVal& idx_acc = accessors_v->arr[idx_acc_id];
        const JsonVal* pos_bvid = pos_acc.find("bufferView");
        const JsonVal* idx_bvid = idx_acc.find("bufferView");
        if (!pos_bvid || !idx_bvid) return FAIL_LOD_INPUT_GLB_MISSING;

        const JsonVal& pos_bv = bvs_v->arr[static_cast<size_t>(pos_bvid->ival)];
        const JsonVal& idx_bv = bvs_v->arr[static_cast<size_t>(idx_bvid->ival)];
        const size_t pos_cnt = static_cast<size_t>(pos_acc.find("count")->ival);
        const size_t idx_cnt = static_cast<size_t>(idx_acc.find("count")->ival);
        const uint32_t pos_ct = static_cast<uint32_t>(pos_acc.find("componentType")->ival);
        const uint32_t idx_ct = static_cast<uint32_t>(idx_acc.find("componentType")->ival);
        if (pos_ct != GLTF_CT_FLOAT || (idx_cnt % 3U) != 0U) return FAIL_LOD_INPUT_GLB_MISSING;

        const size_t pos_off = static_cast<size_t>(pos_bv.find("byteOffset") ? pos_bv.find("byteOffset")->ival : 0) +
                               static_cast<size_t>(pos_acc.find("byteOffset") ? pos_acc.find("byteOffset")->ival : 0);
        const size_t pos_stride = static_cast<size_t>(pos_bv.find("byteStride") ? pos_bv.find("byteStride")->ival : 12);
        const size_t idx_off = static_cast<size_t>(idx_bv.find("byteOffset") ? idx_bv.find("byteOffset")->ival : 0) +
                               static_cast<size_t>(idx_acc.find("byteOffset") ? idx_acc.find("byteOffset")->ival : 0);
        const size_t idx_stride = static_cast<size_t>(idx_bv.find("byteStride") ? idx_bv.find("byteStride")->ival
                                                      : ((idx_ct == GLTF_CT_USHORT) ? 2 : 4));

        if (pos_off + pos_cnt * pos_stride > bin_buf.size() || idx_off + idx_cnt * idx_stride > bin_buf.size()) {
            return FAIL_LOD_INPUT_GLB_MISSING;
        }

        MeshWorkBuffer work;
        work.is_ocean = is_ocean;
        work.orig_gltf_pos.resize(pos_cnt);
        work.pos_m.resize(pos_cnt);
        for (size_t i = 0U; i < pos_cnt; ++i) {
            const uint8_t* vp = bin_buf.data() + pos_off + i * pos_stride;
            const float gx = read_f32_le(vp + 0U);
            const float gy = read_f32_le(vp + 4U);
            const float gz = read_f32_le(vp + 8U);
            work.orig_gltf_pos[i] = {gx, gy, gz};
            work.pos_m[i] = {static_cast<double>(gx), -static_cast<double>(gz), static_cast<double>(gy)};
        }

        const size_t tri_cnt = idx_cnt / 3U;
        work.tris.resize(tri_cnt);
        for (size_t t = 0U; t < tri_cnt; ++t) {
            for (int k = 0; k < 3; ++k) {
                const uint8_t* ip = bin_buf.data() + idx_off + (t * 3U + static_cast<size_t>(k)) * idx_stride;
                const uint32_t vi = (idx_ct == GLTF_CT_USHORT) ? static_cast<uint32_t>(read_u16_le(ip)) : read_u32_le(ip);
                if (vi >= pos_cnt) return FAIL_LOD_INPUT_GLB_MISSING;
                work.tris[t][k] = static_cast<int32_t>(vi);
            }
        }

        if (is_ocean) {
            out_metrics.before_ocean_verts = static_cast<uint32_t>(pos_cnt);
            out_metrics.before_ocean_tris  = static_cast<uint32_t>(tri_cnt);
        } else {
            out_metrics.before_verts = static_cast<uint32_t>(pos_cnt);
            out_metrics.before_tris  = static_cast<uint32_t>(tri_cnt);
        }

        if (!decimate_single_mesh(cfg, f_border_bytes, g_sector_states, has_f_borders, has_g_borders, work)) {
            return FAIL_LOD_OUTPUT_VERIFY_ERROR;
        }

        const size_t new_v = work.out_pos_gltf.size() / 3U;
        const size_t new_t = work.out_indices.size() / 3U;
        if (is_ocean) {
            out_metrics.after_ocean_verts = static_cast<uint32_t>(new_v);
            out_metrics.after_ocean_tris  = static_cast<uint32_t>(new_t);
            out_metrics.ocean_skirt_faces_removed += work.skirt_removed;
        } else {
            out_metrics.after_verts              = static_cast<uint32_t>(new_v);
            out_metrics.after_tris               = static_cast<uint32_t>(new_t);
            out_metrics.audit_locked_verts       = work.locked_verts_count;
            out_metrics.audit_locked_edges       = work.locked_edges_count;
            out_metrics.audit_non_manifold_edges = work.audit_nm;
            out_metrics.audit_duplicate_faces    = work.audit_dup;
            out_metrics.audit_max_locked_disp    = work.audit_max_disp;
        }

        const int64_t new_pos_acc = append_bv_and_accessor(
            work.out_pos_gltf.data(), work.out_pos_gltf.size() * sizeof(float),
            "VEC3", GLTF_CT_FLOAT, new_v, work.pos_min, work.pos_max
        );
        const int64_t new_nrm_acc = append_bv_and_accessor(
            work.out_nrm_gltf.data(), work.out_nrm_gltf.size() * sizeof(float),
            "VEC3", GLTF_CT_FLOAT, new_v, nullptr, nullptr
        );
        const int64_t new_uv_acc = append_bv_and_accessor(
            work.out_uv_gltf.data(), work.out_uv_gltf.size() * sizeof(float),
            "VEC2", GLTF_CT_FLOAT, new_v, nullptr, nullptr
        );
        const int64_t new_idx_acc = append_bv_and_accessor(
            work.out_indices.data(), work.out_indices.size() * sizeof(uint32_t),
            "SCALAR", GLTF_CT_UINT, work.out_indices.size(), nullptr, nullptr
        );

        attrs_v->set("POSITION", JsonVal::make_int(new_pos_acc));
        attrs_v->set("NORMAL", JsonVal::make_int(new_nrm_acc));
        attrs_v->set("TEXCOORD_0", JsonVal::make_int(new_uv_acc));
        prim.set("indices", JsonVal::make_int(new_idx_acc));
    }

    pad4_vec(bin_buf, 0x00U);
    bufs_v->arr[0].set("byteLength", JsonVal::make_int(static_cast<int64_t>(bin_buf.size())));

    std::string out_json_s;
    out_json_s.reserve(json_str.size() + 2048U);
    dump_json(gltf, out_json_s);
    std::vector<uint8_t> out_json_b(out_json_s.begin(), out_json_s.end());
    pad4_vec(out_json_b, static_cast<uint8_t>(' '));

    std::vector<uint8_t> out_glb;
    const uint32_t total_len = static_cast<uint32_t>(12U + 8U + out_json_b.size() + 8U + bin_buf.size());
    out_glb.resize(12U);
    write_u32_le(out_glb.data() + 0U, E04_GLB_MAGIC_U32);
    write_u32_le(out_glb.data() + 4U, 2U);
    write_u32_le(out_glb.data() + 8U, total_len);
    append_u32_le(out_glb, static_cast<uint32_t>(out_json_b.size()));
    append_u32_le(out_glb, E04_GLB_CHUNK_JSON_U32);
    out_glb.insert(out_glb.end(), out_json_b.begin(), out_json_b.end());
    append_u32_le(out_glb, static_cast<uint32_t>(bin_buf.size()));
    append_u32_le(out_glb, E04_GLB_CHUNK_BIN_U32);
    out_glb.insert(out_glb.end(), bin_buf.begin(), bin_buf.end());

    const std::filesystem::path out_p(paths.temp_decimated_glb_path);
    std::error_code ec;
    if (!out_p.parent_path().empty()) {
        std::filesystem::create_directories(out_p.parent_path(), ec);
    }
    std::ofstream ofs(out_p, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return FAIL_LOD_OUTPUT_VERIFY_ERROR;
    ofs.write(reinterpret_cast<const char*>(out_glb.data()), static_cast<std::streamsize>(out_glb.size()));
    ofs.flush();
    if (!ofs.good()) return FAIL_LOD_OUTPUT_VERIFY_ERROR;

    const auto t_end = std::chrono::steady_clock::now();
    const auto dt = std::chrono::duration_cast<std::chrono::milliseconds>(t_end - t_start).count();
    out_metrics.decimate_elapsed_ms = (dt > 0) ? static_cast<uint32_t>(dt) : 0U;
    return PASS_LOD_SUCCESS;
}

#endif // E_SYSTEM_FB_04_FB_BOUNDARY_MESH_DECIMATOR_HPP
