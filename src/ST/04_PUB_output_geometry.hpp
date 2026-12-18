// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef PUB_OUTPUT_GEOMETRY_04_HPP
#define PUB_OUTPUT_GEOMETRY_04_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

// =============================================================================
// 1. 全体仕様書 1項〜3項: 六角形金型・幾何格子不変定数 (B_system / C_system 専用)
//    ※ A_system (純粋物理層) からは絶対に参照・includeしないこと
// =============================================================================
static constexpr int32_t HEX_SCALE_MULTIPLIER        = 360;    // 地球基準(planet_scale=1.000)の1辺マス数
static constexpr int32_t HEX_UNIT_WIDTH_M            = 148000; // 単一金型(hex_unit.glb)横幅 (148km)
static constexpr int32_t HEX_UNIT_HEIGHT_M           = 125800; // 単一金型(hex_unit.glb)縦幅 (125.8km)
static constexpr int32_t HEX_GRID_STEP_X_M           = 222000; // 列間Xステップ (col * 222000m)
static constexpr int32_t HEX_GRID_STEP_Y_M           = 62900;  // 行間Yステップ ((H - 1 - row) * 62900m)
static constexpr int32_t HEX_GRID_ODD_ROW_OFFSET_X_M = 111000; // 奇数行千鳥Xオフセット (+111000m: 東寄り)
static constexpr int32_t HEX_GRID_ODD_COL_OFFSET_Y_M = 0;      // 互換用定数 (列千鳥なし)
static constexpr int32_t HEX_BLOCK_10X10_DIM         = 10;     // 塊ブロック1辺マス数
static constexpr int32_t HEX_MIN_GRID_DIM            = 64;     // 最小マップ格子サイズ (偶数・極低温天体等)
static constexpr int32_t HEX_MAX_GRID_DIM            = 65534;  // 最大マップ格子サイズ (uint16/int32安全性)

// 平頂・行千鳥(doubled-row) 6近傍方向 (dir 0:N, 1:NE, 2:SE, 3:S, 4:SW, 5:NW; row=偶奇別; row=0が北極+Y最大側)
static constexpr int32_t HEX_ODDQ_EVEN_DX[6]         = {  0,  0,  0,  0, -1, -1 };
static constexpr int32_t HEX_ODDQ_EVEN_DY[6]         = { -2, -1, +1, +2, +1, -1 };
static constexpr int32_t HEX_ODDQ_ODD_DX[6]          = {  0, +1, +1,  0,  0,  0 };
static constexpr int32_t HEX_ODDQ_ODD_DY[6]          = { -2, -1, +1, +2, +1, -1 };
static constexpr int32_t HEX_ROW_STAGGER_POLAR_DX[6] = {  0, +1, +1,  0, -1, -1 };

inline int32_t hex_oddq_opposite_dir_st04(int32_t dir) noexcept {
    return (dir >= 0 && dir < 6) ? ((dir + 3) % 6) : -1;
}

inline int32_t hex_row_stagger_neighbor_index_st04(
    int32_t col,
    int32_t row,
    int32_t dir,
    int32_t width,
    int32_t height
) noexcept {
    if (width <= 0 || height <= 0 || dir < 0 || dir >= 6) {
        return -1;
    }
    const bool is_odd = ((row & 1) != 0);
    const int32_t dx = is_odd ? HEX_ODDQ_ODD_DX[dir] : HEX_ODDQ_EVEN_DX[dir];
    const int32_t dy = is_odd ? HEX_ODDQ_ODD_DY[dir] : HEX_ODDQ_EVEN_DY[dir];
    int32_t nrow = row + dy;
    int32_t ncol = 0;
    if (nrow < 0) {
        nrow = -1 - nrow;
        if (nrow >= height) {
            nrow = height - 1;
        }
        ncol = col + HEX_ROW_STAGGER_POLAR_DX[dir] + (width / 2);
    } else if (nrow >= height) {
        nrow = 2 * height - 1 - nrow;
        if (nrow < 0) {
            nrow = 0;
        }
        ncol = col + HEX_ROW_STAGGER_POLAR_DX[dir] + (width / 2);
    } else {
        ncol = col + dx;
    }
    ncol = ((ncol % width) + width) % width;
    return nrow * width + ncol;
}

inline int32_t hex_oddq_neighbor_index_st04(
    int32_t col,
    int32_t row,
    int32_t dir,
    int32_t width,
    int32_t height
) noexcept {
    return hex_row_stagger_neighbor_index_st04(col, row, dir, width, height);
}

// planet_scale 連動のマップ格子辺長 (W = H = even(round(planet_scale * 360.0f)), min 64, 上限撤廃)
inline int32_t compute_planet_grid_dim_st04(float planet_scale) noexcept {
    const float safe_scale = (std::isfinite(planet_scale) && planet_scale > 0.0f) ? planet_scale : 1.0f;
    const int32_t raw_dim = static_cast<int32_t>(std::lround(safe_scale * static_cast<float>(HEX_SCALE_MULTIPLIER)));
    int32_t even_dim = (raw_dim / 2) * 2;
    return std::clamp<int32_t>(even_dim, HEX_MIN_GRID_DIM, HEX_MAX_GRID_DIM);
}

// =============================================================================
// 2. 六角形平面座標レコード (output/bin/hex_grid_coords.bin 用: 8 Bytes/セル)
// =============================================================================
struct HexGridCoordST {
    int32_t pos_x;                  // 実寸X座標 (m: col * 222000 + ((row & 1) ? 111000 : 0))
    int32_t pos_y;                  // 実寸Y座標 (m: (H - 1 - row) * 62900)
};
static_assert(sizeof(HexGridCoordST) == 8, "HexGridCoordST must be strictly 8 bytes");

// =============================================================================
// 3. B_system 出力パス定義データシート構造体 (RAWバイナリ4種 + WebPテクスチャ)
// =============================================================================
struct CelestialIoOutputSheetST {
    const char* hex_grid_coords_bin_path = "output/bin/hex_grid_coords.bin";     // ① 六角形平面座標バイナリ (int32_t[2], 8B/セル)
    const char* coords_bin_path          = "output/bin/planet_coords.bin";       // ② 頂点生標高バイナリ (int16_t, 2B/セル)
    const char* biome_master_bin_path    = "output/bin/planet_biome_master.bin"; // ③ バイオームマスターバイナリ (uint8_t, 1B/セル, Read-Only)
    const char* river_edges_bin_path     = "output/bin/planet_river_edges.bin";  // ④ 六角形河川エッジマスクバイナリ (uint8_t, 1B/セル, 6ビットマスク)
    const char* planet_texture_webp_path = "output/img/planet_texture.webp";     // ⑤ 重層彩色完成WebPテクスチャ画像 (RGBA WebP)
};

#endif // PUB_OUTPUT_GEOMETRY_04_HPP
