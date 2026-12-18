// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef B_SYSTEM_FB_01_FB_CELESTIAL_TEXTURE_COMPOSITOR_HPP
#define B_SYSTEM_FB_01_FB_CELESTIAL_TEXTURE_COMPOSITOR_HPP

// ============================================================================
// B_system 重層彩色テクスチャ統合・WebP生成機能ブロック: 01_FB_celestial_texture_compositor
// 仕様書: src/B_system/01_FB_docs/01_FB_celestial_texture_compositor.md
// 責務:
//   - 作業用RGBAバッファへの4フェーズ in-place 重層彩色パイプライン
//     * Phase 1: Underpainting (生標高比による地色/明暗層混色 + 環境閉塞AO)
//     * Phase 2: Directional Relief Shading (東西円周ループ・南北端クランプ法線勾配)
//     * Phase 3: Climate / Volcanism / Sublimation / River Moisture Overlays (SoA連携)
//     * Phase 4: Bit 7 放射線励起オーバーレイ・最終クランプ正規化
//   - AlphaチャンネルへのPBR粗さ度 (Channel-Packed Roughness) 直接格納
//   - 外部ライブラリ非依存の純粋C++23 ロスレスWebP (RIFF / VP8L) エンコード出力
// ============================================================================

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <queue>
#include <system_error>
#include <utility>
#include <vector>

#include "../../ST/00_PUB_celestial_physics.hpp"
#include "../../ST/01_PUB_celestial_biome.hpp"
#include "../../ST/04_PUB_output_geometry.hpp"

// ----------------------------------------------------------------------------
// 診断コード・設定データシート・3層パレット構造体
// ----------------------------------------------------------------------------

enum CelTexDiagCode : uint8_t {
    PASS_CEL_TEX_SUCCESS              = 0,
    FAIL_CEL_TEX_NULL_PTR             = 1,
    FAIL_CEL_TEX_INVALID_DIMENSIONS   = 2,
    FAIL_CEL_TEX_BUFFER_SIZE_MISMATCH = 3,
    FAIL_CEL_TEX_SOA_SIZE_MISMATCH    = 4,
    FAIL_CEL_TEX_ENCODE_ERROR         = 5,
    FAIL_CEL_TEX_DIR_CREATE_ERROR     = 6,
    FAIL_CEL_TEX_FILE_OPEN_ERROR      = 7,
    FAIL_CEL_TEX_FILE_WRITE_ERROR     = 8
};

struct CelTexBiomeColorEntryST {
    uint8_t base_shadow_rgb[3] = {32, 34, 38};
    uint8_t midtone_rgb[3]     = {96, 98, 102};
    uint8_t highlight_rgb[3]   = {180, 184, 190};
    uint8_t base_roughness_u8  = 210;
    uint8_t min_roughness_u8   = 140;
    uint8_t pad_u8[2]          = {0, 0};
};

struct CelTexBiomePaletteST {
    static constexpr size_t ENTRY_COUNT = 128U; // Masked 7-bit biome ID [0..127]
    std::array<CelTexBiomeColorEntryST, ENTRY_COUNT> entries{};
};

struct CelTexConfigSheetST {
    int16_t  sea_level_m                    = 0;
    int16_t  relief_scale_m                 = 4000;
    uint16_t shading_strength_permille      = 520;
    uint16_t slope_darken_permille          = 340;
    uint16_t sublimation_boost_permille     = 450;
    uint16_t volcanic_glow_permille         = 680;
    uint16_t biome_noise_amp_permille       = 90;
    uint16_t river_carve_blend_permille     = 750;
    uint16_t tex_subpixel_scale             = 12;  // 1セルあたりテクスチャ解像度倍率 (1=1:1, 12=4K相当)
    uint16_t subpixel_warp_permille         = 220; // 境界補間 fBm ドメインワープ振幅 (‰)
    uint16_t subpixel_micro_relief_permille = 320; // 4K サブピクセル微細凹凸陰影強度 (‰)
    uint16_t coastline_sharpness_permille   = 820; // 海陸境界シャープネス (‰)
    uint16_t river_width_permille           = 100; // 細線河川基準幅スケール (‰)
    uint8_t  river_roughness_u8             = 36;
    uint8_t  ocean_roughness_u8             = 58;
    uint8_t  flare_roughness_u8             = 92;
    uint8_t  odd_col_stagger_factor_u8      = 50;  // percentage of row pitch (50% = 0.5)
    uint8_t  flag_enable_bioclimatic_tint   = 1;   // 1: 有効 (地球型), 0: 無効 (無生物/ガス天体)
    uint8_t  flag_enable_volcanic_glow      = 1;   // 1: 有効, 0: 無効
    uint8_t  flag_enable_beer_lambert_ocean = 1;   // 1: 海底Beer-Lambert減衰有効
    uint8_t  volcanic_glow_min_u8           = 48;  // 火山活性グロー最小閾値 [0..255]
    uint8_t  sublimation_min_u8             = 32;  // 昇華ハイライト最小閾値 [0..255]
    uint8_t  river_tint_rgb[3]              = {34, 96, 152};
    uint8_t  volcanic_glow_rgb[3]           = {238, 76, 22};
    uint8_t  sublimation_tint_rgb[3]        = {222, 236, 248};
    uint8_t  flare_tint_rgb[3]              = {208, 112, 236};
    uint8_t  shadow_tint_rgb[3]             = {16, 20, 32};
};

struct CelTexCompositeReportST {
    uint64_t webp_bytes_written = 0;
    uint32_t pixel_count        = 0;
    uint32_t flare_pixel_count  = 0;
    uint32_t river_pixel_count  = 0;
    uint16_t width              = 0;
    uint16_t height             = 0;
    uint8_t  diag_code          = PASS_CEL_TEX_SUCCESS;
};

// ----------------------------------------------------------------------------
// 物理定数・色演算ヘルパー群
// ----------------------------------------------------------------------------

inline constexpr uint8_t  CEL_TEX_BIOME_MASK_7BIT     = 0x7FU;
inline constexpr size_t   CEL_TEX_RGBA_STRIDE         = 4U;
inline constexpr uint16_t CEL_TEX_MAX_VP8L_DIM        = 16384U; // 14-bit width/height - 1 limit
inline constexpr double   CEL_TEX_LIGHT_DIR_X         = -0.62;
inline constexpr double   CEL_TEX_LIGHT_DIR_Y         = -0.52;
inline constexpr double   CEL_TEX_LIGHT_DIR_Z         =  0.587;
inline constexpr double   CEL_TEX_GRAD_SCALE_DIV      = 1400.0;
inline constexpr uint32_t CEL_TEX_GRAIN_HASH_A        = 0x9E3779B1U;
inline constexpr uint32_t CEL_TEX_GRAIN_HASH_B        = 0x85EBCA77U;
inline constexpr uint32_t CEL_TEX_GRAIN_HASH_C        = 0xC2B2AE3DU;
inline constexpr uint8_t  CEL_TEX_VP8L_SIGNATURE      = 0x2FU;

inline uint8_t clamp_u8_01_fb(double v) noexcept {
    if (v <= 0.0) {
        return 0;
    }
    if (v >= 255.0) {
        return 255;
    }
    return static_cast<uint8_t>(std::lround(v));
}

inline double clamp01_01_fb(double v) noexcept {
    if (v < 0.0) {
        return 0.0;
    }
    if (v > 1.0) {
        return 1.0;
    }
    return v;
}

inline double lerp_01_fb(double a, double b, double t) noexcept {
    return a + (b - a) * clamp01_01_fb(t);
}

inline double deterministic_grain_signed_01_fb(uint16_t x, uint16_t y, uint64_t seed) noexcept {
    uint32_t h = static_cast<uint32_t>(x) * CEL_TEX_GRAIN_HASH_A ^
                 static_cast<uint32_t>(y) * CEL_TEX_GRAIN_HASH_B ^
                 static_cast<uint32_t>(seed ^ (seed >> 32));
    h ^= (h >> 16);
    h *= CEL_TEX_GRAIN_HASH_C;
    h ^= (h >> 15);
    const double unit = static_cast<double>(h & 0xFFFFU) / 32767.5; // [0, 2)
    return unit - 1.0; // [-1, +1)
}

inline CelTexConfigSheetST make_default_celestial_texture_config_01_fb() noexcept {
    return CelTexConfigSheetST{};
}

inline void assign_palette_slot_01_fb(
    CelTexBiomePaletteST& pal,
    size_t idx,
    uint8_t sr, uint8_t sg, uint8_t sb,
    uint8_t mr, uint8_t mg, uint8_t mb,
    uint8_t hr, uint8_t hg, uint8_t hb,
    uint8_t base_rough,
    uint8_t min_rough
) noexcept {
    if (idx >= CelTexBiomePaletteST::ENTRY_COUNT) {
        return;
    }
    CelTexBiomeColorEntryST& e = pal.entries[idx];
    e.base_shadow_rgb[0] = sr; e.base_shadow_rgb[1] = sg; e.base_shadow_rgb[2] = sb;
    e.midtone_rgb[0]     = mr; e.midtone_rgb[1]     = mg; e.midtone_rgb[2]     = mb;
    e.highlight_rgb[0]   = hr; e.highlight_rgb[1]   = hg; e.highlight_rgb[2]   = hb;
    e.base_roughness_u8  = base_rough;
    e.min_roughness_u8   = min_rough;
}

inline CelTexBiomePaletteST make_default_celestial_texture_palette_01_fb() noexcept {
    CelTexBiomePaletteST pal{};
    // 0: Fallback Void
    assign_palette_slot_01_fb(pal, 0,    6, 14, 34,   12, 28, 66,   24, 54, 108,  88, 52);

    // --- Class 01: Terran (ID 01..13) ---
    assign_palette_slot_01_fb(pal, 1,    6, 20, 50,   12, 38, 88,   24, 66, 124,  70, 44); // Abyssal Ocean
    assign_palette_slot_01_fb(pal, 2,   16, 58, 100,  29, 102, 152, 56, 146, 190, 60, 38); // Continental Shelf
    assign_palette_slot_01_fb(pal, 3,   22, 84, 124,  40, 140, 166, 82, 184, 202, 52, 34); // Coastal Waters
    assign_palette_slot_01_fb(pal, 4,  158, 142, 100, 220, 203, 154,239, 227, 189,190,150); // Sandy Beach Coast
    assign_palette_slot_01_fb(pal, 5,   54, 52, 56,   94, 90, 94,  144, 139, 142,228,184); // Cliff Coast
    assign_palette_slot_01_fb(pal, 6,   34, 74, 52,   62, 124, 82, 104, 166, 114,120, 76); // Delta Wetland
    assign_palette_slot_01_fb(pal, 7,   18, 52, 24,   34, 92, 42,   62, 130, 66, 182,140); // Tropical Rainforest
    assign_palette_slot_01_fb(pal, 8,   28, 58, 30,   52, 102, 52,  88, 146, 80, 196,154); // Temperate Forest
    assign_palette_slot_01_fb(pal, 9,   90, 88, 40,  146, 140, 66, 190, 182, 104,210,172); // Savanna / Steppe
    assign_palette_slot_01_fb(pal, 10, 138, 98, 52,  206, 154, 86, 235, 192, 130,226,188); // Erg Dune Desert
    assign_palette_slot_01_fb(pal, 11,  62, 60, 66,  122, 118, 126,204, 208, 214,224,168); // Orogenic Alpine
    assign_palette_slot_01_fb(pal, 12, 176, 196, 216,220, 232, 244,246, 250, 255,124, 72); // Polar Ice Sheet
    assign_palette_slot_01_fb(pal, 13, 140, 168, 196,194, 216, 236,230, 242, 250,108, 62); // Polar Sea Ice

    // --- Class 02: Hycean (ID 14..20) ---
    assign_palette_slot_01_fb(pal, 14,   5, 12, 36,   11, 26, 68,   24, 50, 104,  76, 46); // Abyssal Void
    assign_palette_slot_01_fb(pal, 15,  20, 72, 88,   34, 116, 130, 60, 164, 173, 92, 56); // Mega Seamount Plateau
    assign_palette_slot_01_fb(pal, 16,  28, 120, 118, 52, 182, 170,116, 224, 202, 64, 38); // Caldera Shallows Lagoon
    assign_palette_slot_01_fb(pal, 17,  30, 24, 36,   62, 48, 58,  126, 76, 54,  188,128); // Thermal Rift
    assign_palette_slot_01_fb(pal, 18,  44, 68, 46,   80, 114, 76, 126, 162, 108,194,148); // Floating Islets
    assign_palette_slot_01_fb(pal, 19,  58, 70, 106, 102, 120, 158,158, 176, 210,138, 86); // Ice VII Bedrock
    assign_palette_slot_01_fb(pal, 20, 120, 148, 180,178, 202, 226,220, 236, 248,118, 68); // Nightside Glaciated Shell

    // --- Class 03: Europa (ID 21..27) ---
    assign_palette_slot_01_fb(pal, 21, 174, 184, 194,220, 228, 236,245, 248, 252,130, 78); // Ridged Plains
    assign_palette_slot_01_fb(pal, 22, 124, 114, 104,176, 162, 148,220, 208, 194,176,120); // Ancient Stable Terra
    assign_palette_slot_01_fb(pal, 23, 110, 56, 40,  168, 92, 66,  212, 138, 104,186,132); // Tiger Stripe Fractures
    assign_palette_slot_01_fb(pal, 24,  26, 62, 92,   46, 104, 146, 82, 150, 194, 58, 34); // Exposed Ocean Lead
    assign_palette_slot_01_fb(pal, 25, 138, 168, 196,194, 220, 240,238, 248, 255,148, 92); // Vapor Plume Vent
    assign_palette_slot_01_fb(pal, 26, 108, 88, 74,  164, 136, 114,206, 182, 158,204,154); // Chaos Terrain
    assign_palette_slot_01_fb(pal, 27, 148, 154, 162,196, 204, 212,230, 236, 242,162,110); // Palimpsest Basin

    // --- Class 04: Titan (ID 28..34) ---
    assign_palette_slot_01_fb(pal, 28,  28, 38, 46,   46, 62, 72,   78, 100, 110, 52, 28); // Liquid Hydrocarbon Sea
    assign_palette_slot_01_fb(pal, 29,  40, 52, 60,   66, 86, 94,  106, 130, 136, 96, 54); // Methane Fluvial Network
    assign_palette_slot_01_fb(pal, 30,  92, 70, 48,  146, 114, 78, 190, 160, 118,214,170); // Labyrinth Karst
    assign_palette_slot_01_fb(pal, 31, 122, 94, 62,  180, 140, 94, 220, 184, 138,196,144); // Organic Evaporite Playa
    assign_palette_slot_01_fb(pal, 32,  78, 44, 30,  126, 72, 50,  170, 108, 78, 226,184); // Tholin Erg Dune
    assign_palette_slot_01_fb(pal, 33, 100, 106, 112,156, 164, 170,204, 212, 218,200,148); // Water-Ice Highlands
    assign_palette_slot_01_fb(pal, 34,  86, 92, 104, 136, 146, 158,186, 196, 206,178,124); // Cryovolcanic Outflow

    // --- Class 05: Pluto (ID 35..41) ---
    assign_palette_slot_01_fb(pal, 35, 158, 152, 142,214, 207, 194,240, 236, 224,132, 82); // Nitrogen Ice Plains
    assign_palette_slot_01_fb(pal, 36,  88, 82, 78,  138, 130, 122,184, 176, 166,216,166); // Floating Chaos Ranges
    assign_palette_slot_01_fb(pal, 37, 122, 126, 134,180, 186, 194,224, 230, 238,192,138); // Penitentes Blade Spires
    assign_palette_slot_01_fb(pal, 38, 104, 98, 92,  156, 148, 138,198, 190, 178,202,152); // Sublimation Pit Field
    assign_palette_slot_01_fb(pal, 39,  52, 30, 26,   90, 52, 44,  132, 82, 70, 222,178); // Dark Tholin Highlands
    assign_palette_slot_01_fb(pal, 40, 100, 90, 96,  152, 138, 146,196, 182, 190,196,144); // Cryovolcanic Dome
    assign_palette_slot_01_fb(pal, 41, 178, 168, 156,224, 214, 198,248, 240, 226,142, 88); // Polar Methane Snow

    // --- Class 06: Rogue (ID 42..48) ---
    assign_palette_slot_01_fb(pal, 42,   4,  6, 14,   10, 16, 32,   22, 34, 60,  76, 46); // Abyssal Dark Ocean
    assign_palette_slot_01_fb(pal, 43,  26, 76, 82,   44, 132, 136, 82, 196, 192,136, 82); // Fungal Seamount
    assign_palette_slot_01_fb(pal, 44,  36, 40, 48,   70, 78, 90,  116, 128, 142,208,156); // Chimney Field
    assign_palette_slot_01_fb(pal, 45,  66, 84, 100, 112, 136, 156,166, 190, 208,150, 98); // Mycelial Sea Ice
    assign_palette_slot_01_fb(pal, 46, 122, 140, 158,182, 200, 218,228, 240, 250,164,108); // Frozen Noble Gas
    assign_palette_slot_01_fb(pal, 47,  46, 72, 88,   78, 126, 144,122, 182, 196,174,118); // Macro-Mycelial Dome
    assign_palette_slot_01_fb(pal, 48,  42, 50, 68,   72, 86, 114, 118, 136, 168,202,150); // Bio-Chasm Highlands

    // --- Class 07: Martian (ID 49..56) ---
    assign_palette_slot_01_fb(pal, 49, 122, 56, 32,  186, 92, 54,  222, 134, 88, 228,190); // Ferric Erg Dunes
    assign_palette_slot_01_fb(pal, 50, 100, 52, 36,  154, 84, 60,  196, 122, 94, 232,192); // Noachian Highlands
    assign_palette_slot_01_fb(pal, 51,  66, 30, 22,  112, 54, 40,  158, 86, 68, 234,196); // Tectonic Rift Chasm
    assign_palette_slot_01_fb(pal, 52,  88, 50, 38,  140, 84, 64,  184, 126, 100,214,174); // Outflow Channels
    assign_palette_slot_01_fb(pal, 53, 154, 124, 98, 210, 174, 140,240, 212, 182,192,140); // Evaporite Salt Playa
    assign_palette_slot_01_fb(pal, 54,  54, 40, 38,   90, 68, 64,  132, 102, 96, 224,180); // Basaltic Shield
    assign_palette_slot_01_fb(pal, 55, 150, 158, 166,204, 212, 220,237, 242, 248,144, 92); // Basal H2O Ice
    assign_palette_slot_01_fb(pal, 56, 182, 186, 192,228, 232, 238,250, 252, 255,134, 84); // CO2 Polar Cap

    // --- Class 08: Mercurian (ID 57..63) ---
    assign_palette_slot_01_fb(pal, 57,  46, 46, 50,   76, 76, 82,  114, 114, 122,226,184); // Mare Basalt Plains
    assign_palette_slot_01_fb(pal, 58,  86, 84, 82,  136, 134, 130,184, 180, 174,234,194); // Anorthositic Highlands
    assign_palette_slot_01_fb(pal, 59,  58, 58, 62,   96, 96, 102, 138, 138, 144,220,178); // Multi-Ring Floor
    assign_palette_slot_01_fb(pal, 60, 126, 126, 124,190, 188, 184,232, 230, 224,206,158); // Ray Ejecta Rim
    assign_palette_slot_01_fb(pal, 61,  72, 70, 68,  116, 112, 108,164, 158, 152,230,188); // Lobate Thrust Scarp
    assign_palette_slot_01_fb(pal, 62, 110, 108, 102,171, 168, 158,220, 216, 206,198,148); // Sublimation Hollow
    assign_palette_slot_01_fb(pal, 63, 140, 160, 178,194, 212, 228,232, 242, 250,126, 76); // Polar Cold Trap Ice

    // --- Class 09: Super-Mercurian (ID 64..70) ---
    assign_palette_slot_01_fb(pal, 64,  68, 74, 84,  116, 126, 140,172, 182, 198,142, 76); // Metallic Bedrock
    assign_palette_slot_01_fb(pal, 65,  44, 40, 42,   78, 68, 72,  122, 106, 112,176,120); // Heavy Metal Slag
    assign_palette_slot_01_fb(pal, 66,  88, 94, 104, 142, 150, 164,196, 204, 224,148, 84); // Metallic Megacliffs
    assign_palette_slot_01_fb(pal, 67,  32, 36, 42,   56, 62, 74,   88, 98, 116, 134, 72); // Impact Melt Floor
    assign_palette_slot_01_fb(pal, 68,  78, 84, 96,  130, 139, 156,182, 192, 210,158, 94); // Ductile Rim Crater
    assign_palette_slot_01_fb(pal, 69,  62, 52, 48,  104, 86, 80,  148, 124, 116,196,144); // Iron Regolith Plains
    assign_palette_slot_01_fb(pal, 70,  98, 70, 58,  152, 110, 92, 202, 158, 136,214,166); // Thermal Shock Terrace

    // --- Class 10: Lava (ID 71..77) ---
    assign_palette_slot_01_fb(pal, 71, 166, 36,  8,  235, 74, 18,  255, 154, 46,  80, 40); // Magma Ocean
    assign_palette_slot_01_fb(pal, 72,  78, 26, 18,  142, 48, 26,  202, 82, 38,  154, 96); // Pahoehoe Margin
    assign_palette_slot_01_fb(pal, 73,  18, 18, 22,   36, 36, 44,   64, 66, 78,  132, 72); // Obsidian Plain
    assign_palette_slot_01_fb(pal, 74,  82, 36, 24,  140, 62, 36,  200, 100, 52, 206,154); // Pyroclastic Rock Rain
    assign_palette_slot_01_fb(pal, 75, 196, 52, 12,  248, 100, 24, 255, 184, 64,  92, 48); // Lava Chasm Cataracts
    assign_palette_slot_01_fb(pal, 76, 158, 30,  8,  226, 68, 16,  255, 140, 40,  86, 44); // Caldera Lava Sinks
    assign_palette_slot_01_fb(pal, 77,  58, 56, 64,  100, 96, 110, 148, 142, 160,164,108); // Heavy Metal Highlands

    // --- Class 11: Venusian (ID 78..84) ---
    assign_palette_slot_01_fb(pal, 78,  74, 54, 32,  124, 92, 54,  174, 132, 82, 212,168); // CO2 Basaltic Planitia
    assign_palette_slot_01_fb(pal, 79, 106, 72, 36,  166, 114, 60, 216, 156, 92, 208,160); // Corona Complex
    assign_palette_slot_01_fb(pal, 80,  90, 70, 44,  142, 110, 70, 190, 152, 104,224,180); // Tessera Shear
    assign_palette_slot_01_fb(pal, 81, 116, 84, 46,  178, 132, 72, 222, 176, 108,202,154); // Pancake Lava Dome
    assign_palette_slot_01_fb(pal, 82,  98, 60, 34,  156, 98, 56,  206, 142, 86, 216,170); // Nova Fracture
    assign_palette_slot_01_fb(pal, 83,  62, 40, 24,  104, 68, 40,  152, 102, 62, 228,184); // Sulfuric Trough
    assign_palette_slot_01_fb(pal, 84, 148, 148, 156,202, 202, 210,240, 240, 248,144, 86); // Metallic Frost Peak

    // --- Class 12: Carbon (ID 85..91) ---
    assign_palette_slot_01_fb(pal, 85,  26, 27, 30,   46, 48, 54,   72, 76, 84,  212,168); // Graphite Plains
    assign_palette_slot_01_fb(pal, 86,  34, 50, 58,   60, 88, 100,  98, 136, 152,196,142); // Silicon Carbide Crag
    assign_palette_slot_01_fb(pal, 87,  84, 98, 110, 142, 162, 178,200, 220, 232,124, 68); // Diamond Bedrock
    assign_palette_slot_01_fb(pal, 88,  10, 10, 12,   22, 22, 26,   42, 43, 50,   52, 28); // Viscous Tar Sea
    assign_palette_slot_01_fb(pal, 89,  30, 42, 50,   52, 74, 86,   82, 114, 130, 92, 50); // Hydrocarbon Fluvial
    assign_palette_slot_01_fb(pal, 90,  78, 74, 60,  130, 124, 98, 182, 174, 140,174,118); // Titanium Carbide
    assign_palette_slot_01_fb(pal, 91,  20, 18, 20,   38, 34, 36,   64, 58, 60,  228,188); // Black Erg Dunes

    // --- Reserved (ID 92..93) ---
    assign_palette_slot_01_fb(pal, 92,  40, 40, 44,   72, 72, 78,  110, 110, 118,218,172);
    assign_palette_slot_01_fb(pal, 93,  44, 44, 48,   78, 78, 84,  118, 118, 126,218,172);

    // --- Class 13: Jovian (ID 94..101) ---
    assign_palette_slot_01_fb(pal, 94, 166, 146, 116,223, 200, 162,248, 232, 204,168,120); // Ammonia Cloud Zone
    assign_palette_slot_01_fb(pal, 95, 104, 66, 42,  158, 102, 66, 204, 142, 100,182,134); // Ammonium Brown Belt
    assign_palette_slot_01_fb(pal, 96, 140, 110, 82, 198, 158, 120,236, 208, 174,174,128); // Supersonic Jet Shear
    assign_palette_slot_01_fb(pal, 97, 138, 46, 30,  198, 74, 50,  236, 118, 88, 172,126); // Great Red Spot
    assign_palette_slot_01_fb(pal, 98,  78, 50, 38,  124, 80, 60,  168, 116, 90, 188,142); // Cyclonic Barge
    assign_palette_slot_01_fb(pal, 99, 158, 166, 178,214, 222, 232,248, 252, 255,154,104); // Convective Chimney
    assign_palette_slot_01_fb(pal,100,  54, 26, 24,  102, 46, 38,  162, 74, 56,  166,118); // Infrared Hot Spot
    assign_palette_slot_01_fb(pal,101,  82, 100, 120,130, 156, 182,178, 204, 226,176,128); // Polar Cyclones

    // --- Class 14: Ultra-Hot Jovian (ID 102..109) ---
    assign_palette_slot_01_fb(pal,102, 122, 46, 26,  190, 76, 42,  236, 120, 70, 164,116); // Atomic Hydrogen Deck
    assign_palette_slot_01_fb(pal,103, 148, 66, 34,  212, 102, 54, 250, 150, 88, 160,112); // TiO Inversion Veil
    assign_palette_slot_01_fb(pal,104, 198, 102, 30, 246, 156, 56, 255, 224, 120,142, 96); // Substellar Thermal Peak
    assign_palette_slot_01_fb(pal,105, 164, 72, 42,  222, 108, 64, 252, 156, 100,162,114); // Vaporized Metal Jet
    assign_palette_slot_01_fb(pal,106,  78, 34, 32,  130, 56, 52,  186, 84, 76,  148, 98); // Liquid Iron Rain
    assign_palette_slot_01_fb(pal,107,  36, 26, 36,   66, 48, 66,  106, 80, 104, 196,152); // Nightside Silicate Deck
    assign_palette_slot_01_fb(pal,108, 110, 36, 28,  176, 62, 46,  230, 102, 76, 156,108); // Morning Evap Chasm
    assign_palette_slot_01_fb(pal,109, 166, 140, 110,226, 196, 154,255, 242, 200,136, 88); // Roche Lobe Escape

    // --- Class 15: Uranian (ID 110..117) ---
    assign_palette_slot_01_fb(pal,110,  58, 124, 156,100, 178, 210,156, 216, 238,158,110); // Methane Haze
    assign_palette_slot_01_fb(pal,111, 120, 178, 200,182, 223, 238,232, 248, 255,146, 98); // Methane Cirrus Spires
    assign_palette_slot_01_fb(pal,112,  44, 96, 128,  78, 146, 182,120, 189, 216,170,122); // H2S Cloud Deck
    assign_palette_slot_01_fb(pal,113,  20, 46, 84,   36, 78, 134,  62, 118, 184,166,118); // Great Dark Spot
    assign_palette_slot_01_fb(pal,114,  46, 112, 148, 82, 164, 204,130, 204, 232,162,114); // Retrograde Jet
    assign_palette_slot_01_fb(pal,115,  76, 140, 164,126, 192, 214,178, 228, 242,158,110); // Polar Collar Vortex
    assign_palette_slot_01_fb(pal,116,  40, 62, 98,   72, 106, 156,114, 152, 200,132, 82); // Diamond Rain Layer
    assign_palette_slot_01_fb(pal,117,  16, 38, 72,   30, 70, 122,  52, 110, 168, 92, 52); // Supercritical Ocean

    // --- Class 16: Chthonian (ID 118..125) ---
    assign_palette_slot_01_fb(pal,118,  54, 52, 66,   94, 90, 114, 146, 140, 172,162,108); // Supercritical Interface
    assign_palette_slot_01_fb(pal,119, 122, 70, 42,  190, 114, 70, 240, 164, 108,144, 86); // Bow Shock Exposed Core
    assign_palette_slot_01_fb(pal,120,  70, 88, 116, 116, 142, 182,170, 196, 228,158,104); // Hot Ice Ridge
    assign_palette_slot_01_fb(pal,121,  88, 66, 94,  142, 108, 150,194, 158, 200,174,122); // Escape Corridor
    assign_palette_slot_01_fb(pal,122, 140, 36, 16,  210, 70, 28,  250, 126, 52,  96, 52); // Decompression Magma Sea
    assign_palette_slot_01_fb(pal,123,  74, 68, 72,  122, 112, 118,172, 160, 166,184,132); // Sputtered Plains
    assign_palette_slot_01_fb(pal,124, 104, 126, 152,158, 184, 212,208, 228, 248,150, 96); // Antistellar L2 Nozzle
    assign_palette_slot_01_fb(pal,125,  46, 48, 58,   80, 84, 102, 126, 132, 156,142, 82); // Nightside Mirror Crust

    // --- Exotic Singularity (ID 126) & Fallback (ID 127) ---
    assign_palette_slot_01_fb(pal,126,  62, 34, 114, 114, 68, 196, 180, 140, 248,110, 60); // Arc Discharge Canyon
    assign_palette_slot_01_fb(pal,127,  58, 58, 64,   98, 98, 106, 148, 148, 158,218,172); // Reserved
    return pal;
}

// ----------------------------------------------------------------------------
// 4フェーズ 重層彩色パイプライン
// ----------------------------------------------------------------------------

inline void run_phase1_underpainting_01_fb(
    uint16_t width,
    uint16_t height,
    const int16_t* elevation_m,
    const uint8_t* biome_id_array,
    const CelestialPhysicalFieldViewST& field,
    const CelTexConfigSheetST& cfg,
    const CelTexBiomePaletteST& palette,
    std::vector<uint8_t>& rgba
) noexcept {
    const double relief_div = std::max(1.0, static_cast<double>(cfg.relief_scale_m));
    const double grain_amp  = static_cast<double>(cfg.biome_noise_amp_permille) * 0.001 * 255.0;
    const double slope_dark = static_cast<double>(cfg.slope_darken_permille) * 0.001;

    for (uint16_t y = 0; y < height; ++y) {
        for (uint16_t x = 0; x < width; ++x) {
            const size_t idx = static_cast<size_t>(y) * static_cast<size_t>(width) +
                               static_cast<size_t>(x);
            const uint8_t masked_biome =
                static_cast<uint8_t>(biome_id_array[idx] & CEL_TEX_BIOME_MASK_7BIT);
            const CelTexBiomeColorEntryST& entry = palette.entries[masked_biome];

            const double rel_elev =
                static_cast<double>(elevation_m[idx]) - static_cast<double>(cfg.sea_level_m);
            double elev_norm = clamp01_01_fb(0.5 + 0.5 * (rel_elev / relief_div));

            // Beer-Lambert 海底深度光減衰 (浅瀬の鮮やかさと深海溝の沈静を自然に接続)
            if (cfg.flag_enable_beer_lambert_ocean != 0U && rel_elev < 0.0) {
                const double depth_atten = std::exp(rel_elev / 1800.0);
                elev_norm = lerp_01_fb(0.05, 0.92, depth_atten);
            }

            const double grain =
                deterministic_grain_signed_01_fb(x, y, field.seed) * grain_amp;
            const double slope_norm =
                clamp01_01_fb(static_cast<double>(field.slope_permille[idx]) * 0.001);
            const double ao_factor = 1.0 - slope_norm * slope_dark;

            const size_t px = idx * CEL_TEX_RGBA_STRIDE;
            for (size_t c = 0; c < 3U; ++c) {
                const double base_col = lerp_01_fb(
                    static_cast<double>(entry.base_shadow_rgb[c]),
                    static_cast<double>(entry.midtone_rgb[c]),
                    elev_norm
                );
                const double shaded = base_col * ao_factor + grain;
                rgba[px + c] = clamp_u8_01_fb(shaded);
            }

            const double rough = (rel_elev < 0.0)
                                     ? std::min(static_cast<double>(entry.base_roughness_u8),
                                                static_cast<double>(cfg.ocean_roughness_u8) +
                                                    clamp01_01_fb(-rel_elev / relief_div) * 28.0)
                                     : lerp_01_fb(static_cast<double>(entry.base_roughness_u8),
                                                  static_cast<double>(entry.min_roughness_u8),
                                                  elev_norm * 0.5);
            rgba[px + 3U] = clamp_u8_01_fb(rough);
        }
    }
}

inline void run_phase2_relief_shading_01_fb(
    uint16_t width,
    uint16_t height,
    const int16_t* elevation_m,
    const uint8_t* biome_id_array,
    const CelTexConfigSheetST& cfg,
    const CelTexBiomePaletteST& palette,
    std::vector<uint8_t>& rgba
) noexcept {
    const double strength = static_cast<double>(cfg.shading_strength_permille) * 0.001;
    const double l_len = std::sqrt(
        CEL_TEX_LIGHT_DIR_X * CEL_TEX_LIGHT_DIR_X +
        CEL_TEX_LIGHT_DIR_Y * CEL_TEX_LIGHT_DIR_Y +
        CEL_TEX_LIGHT_DIR_Z * CEL_TEX_LIGHT_DIR_Z
    );
    const double lx = CEL_TEX_LIGHT_DIR_X / l_len;
    const double ly = CEL_TEX_LIGHT_DIR_Y / l_len;
    const double lz = CEL_TEX_LIGHT_DIR_Z / l_len;

    const uint16_t max_y = static_cast<uint16_t>(height - 1U);

    for (uint16_t y = 0; y < height; ++y) {
        const uint16_t y_up = (y > 0U) ? static_cast<uint16_t>(y - 1U) : 0U;
        const uint16_t y_dn = (y < max_y) ? static_cast<uint16_t>(y + 1U) : max_y;

        for (uint16_t x = 0; x < width; ++x) {
            const uint16_t x_lt = static_cast<uint16_t>((x + width - 1U) % width);
            const uint16_t x_rt = static_cast<uint16_t>((x + 1U) % width);

            const size_t idx_c  = static_cast<size_t>(y) * width + x;
            const size_t idx_lt = static_cast<size_t>(y) * width + x_lt;
            const size_t idx_rt = static_cast<size_t>(y) * width + x_rt;
            const size_t idx_up = static_cast<size_t>(y_up) * width + x;
            const size_t idx_dn = static_cast<size_t>(y_dn) * width + x;

            const double dz_dx = static_cast<double>(elevation_m[idx_rt] - elevation_m[idx_lt]) /
                                 CEL_TEX_GRAD_SCALE_DIV;
            const double dz_dy = static_cast<double>(elevation_m[idx_dn] - elevation_m[idx_up]) /
                                 CEL_TEX_GRAD_SCALE_DIV;

            // ラプラシアン曲率による尾根ハイライト / 峡谷クレバス陰影強調
            const double avg_n = 0.25 * (static_cast<double>(elevation_m[idx_lt]) +
                                         static_cast<double>(elevation_m[idx_rt]) +
                                         static_cast<double>(elevation_m[idx_up]) +
                                         static_cast<double>(elevation_m[idx_dn]));
            const double lap_ridge = (static_cast<double>(elevation_m[idx_c]) - avg_n) / CEL_TEX_GRAD_SCALE_DIV;

            double nx = -dz_dx;
            double ny = -dz_dy;
            double nz = 1.0;
            const double inv_n = 1.0 / std::sqrt(nx * nx + ny * ny + nz * nz);
            nx *= inv_n;
            ny *= inv_n;
            nz *= inv_n;

            const double ndotl = nx * lx + ny * ly + nz * lz;
            const double rel_light = ((ndotl - lz) + lap_ridge * 0.25) * strength;

            const uint8_t masked_biome =
                static_cast<uint8_t>(biome_id_array[idx_c] & CEL_TEX_BIOME_MASK_7BIT);
            const CelTexBiomeColorEntryST& entry = palette.entries[masked_biome];

            const size_t px = idx_c * CEL_TEX_RGBA_STRIDE;
            if (rel_light >= 0.0) {
                const double t = clamp01_01_fb(rel_light * 1.45);
                for (size_t c = 0; c < 3U; ++c) {
                    const double cur = static_cast<double>(rgba[px + c]);
                    const double hi  = static_cast<double>(entry.highlight_rgb[c]);
                    rgba[px + c] = clamp_u8_01_fb(lerp_01_fb(cur, hi, t));
                }
            } else {
                const double t = clamp01_01_fb(-rel_light * 1.55);
                for (size_t c = 0; c < 3U; ++c) {
                    const double cur = static_cast<double>(rgba[px + c]);
                    const double sh  = static_cast<double>(cfg.shadow_tint_rgb[c]);
                    rgba[px + c] = clamp_u8_01_fb(lerp_01_fb(cur, sh, t));
                }
            }
        }
    }
}

inline void run_phase3_climate_volcanic_river_overlays_01_fb(
    uint16_t width,
    uint16_t height,
    const int16_t* elevation_m,
    const uint8_t* river_edge_mask_array,
    const CelestialPhysicalFieldViewST& field,
    const CelTexConfigSheetST& cfg,
    std::vector<uint8_t>& rgba,
    uint32_t& out_river_pixels
) noexcept {
    out_river_pixels = 0;
    const size_t total_cells = static_cast<size_t>(width) * static_cast<size_t>(height);
    const double sub_scale   = static_cast<double>(cfg.sublimation_boost_permille) * 0.001;
    const double volc_scale  = static_cast<double>(cfg.volcanic_glow_permille) * 0.001;
    const double riv_blend   = static_cast<double>(cfg.river_carve_blend_permille) * 0.001;

    for (size_t idx = 0; idx < total_cells; ++idx) {
        const size_t px = idx * CEL_TEX_RGBA_STRIDE;
        double r = static_cast<double>(rgba[px + 0U]);
        double g = static_cast<double>(rgba[px + 1U]);
        double b = static_cast<double>(rgba[px + 2U]);
        double a = static_cast<double>(rgba[px + 3U]);

        // 3a. 生気候ティント (温暖生命天体のみ有効化、砂漠・ガス惑星等ではOFF可)
        if (cfg.flag_enable_bioclimatic_tint != 0U && elevation_m[idx] >= cfg.sea_level_m) {
            const double moist_norm = static_cast<double>(field.moisture_u8[idx]) / 255.0;
            const double temp_norm  = static_cast<double>(field.temperature_u8[idx]) / 255.0;
            const double lush_gain = moist_norm * 0.14;
            g = lerp_01_fb(g, g + 18.0, lush_gain);
            const double arid_gain = clamp01_01_fb((temp_norm - moist_norm) * 0.22);
            r = lerp_01_fb(r, r + 16.0, arid_gain);
        }

        // 3b. 昇華活性オーバーレイ (閾値 sublimation_min_u8 以上のみ適用し疑似白濁を防止)
        if (cfg.sublimation_boost_permille > 0U && field.sublimation_u8[idx] >= cfg.sublimation_min_u8) {
            const double s_den = std::max(1.0, 255.0 - static_cast<double>(cfg.sublimation_min_u8));
            const double s_ratio = static_cast<double>(field.sublimation_u8[idx] - cfg.sublimation_min_u8) / s_den;
            const double sub_t = clamp01_01_fb(s_ratio * sub_scale);
            r = lerp_01_fb(r, static_cast<double>(cfg.sublimation_tint_rgb[0]), sub_t);
            g = lerp_01_fb(g, static_cast<double>(cfg.sublimation_tint_rgb[1]), sub_t);
            b = lerp_01_fb(b, static_cast<double>(cfg.sublimation_tint_rgb[2]), sub_t);
            a = lerp_01_fb(a, std::min(a, 112.0), sub_t);
        }

        // 3c. 地熱・火山活性オーバーレイ (volcanic_glow_min_u8 以上のみ発光)
        if (cfg.flag_enable_volcanic_glow != 0U &&
            cfg.volcanic_glow_permille > 0U &&
            field.volcanic_u8[idx] >= cfg.volcanic_glow_min_u8) {
            const double v_den = std::max(1.0, 255.0 - static_cast<double>(cfg.volcanic_glow_min_u8));
            const double v_ratio = static_cast<double>(field.volcanic_u8[idx] - cfg.volcanic_glow_min_u8) / v_den;
            const double volc_t  = clamp01_01_fb(v_ratio * v_ratio * volc_scale);
            r = lerp_01_fb(r, static_cast<double>(cfg.volcanic_glow_rgb[0]), volc_t);
            g = lerp_01_fb(g, static_cast<double>(cfg.volcanic_glow_rgb[1]), volc_t);
            b = lerp_01_fb(b, static_cast<double>(cfg.volcanic_glow_rgb[2]), volc_t);
            a = lerp_01_fb(a, 96.0, volc_t * 0.5);
        }

        // 3d. 河川エッジ湿潤オーバーレイ
        const bool has_river = (river_edge_mask_array != nullptr) && (river_edge_mask_array[idx] != 0U);
        if (has_river && elevation_m[idx] >= cfg.sea_level_m) {
            ++out_river_pixels;
            r = lerp_01_fb(r, static_cast<double>(cfg.river_tint_rgb[0]), riv_blend);
            g = lerp_01_fb(g, static_cast<double>(cfg.river_tint_rgb[1]), riv_blend);
            b = lerp_01_fb(b, static_cast<double>(cfg.river_tint_rgb[2]), riv_blend);
            a = lerp_01_fb(a, static_cast<double>(cfg.river_roughness_u8), riv_blend);
        }

        rgba[px + 0U] = clamp_u8_01_fb(r);
        rgba[px + 1U] = clamp_u8_01_fb(g);
        rgba[px + 2U] = clamp_u8_01_fb(b);
        rgba[px + 3U] = clamp_u8_01_fb(a);
    }
}

inline void run_phase4_radiation_and_normalize_01_fb(
    size_t total_cells,
    const uint8_t* biome_id_array,
    const CelTexConfigSheetST& cfg,
    std::vector<uint8_t>& rgba,
    uint32_t& out_flare_pixels
) noexcept {
    out_flare_pixels = 0;
    constexpr double FLARE_COLOR_MIX = 0.42;
    constexpr double FLARE_ROUGH_MIX = 0.50;

    for (size_t idx = 0; idx < total_cells; ++idx) {
        const size_t px = idx * CEL_TEX_RGBA_STRIDE;
        if ((biome_id_array[idx] & BIOME_FLARE_RADIATION_MASK) != 0U) {
            ++out_flare_pixels;
            rgba[px + 0U] = clamp_u8_01_fb(
                lerp_01_fb(static_cast<double>(rgba[px + 0U]),
                           static_cast<double>(cfg.flare_tint_rgb[0]), FLARE_COLOR_MIX)
            );
            rgba[px + 1U] = clamp_u8_01_fb(
                lerp_01_fb(static_cast<double>(rgba[px + 1U]),
                           static_cast<double>(cfg.flare_tint_rgb[1]), FLARE_COLOR_MIX)
            );
            rgba[px + 2U] = clamp_u8_01_fb(
                lerp_01_fb(static_cast<double>(rgba[px + 2U]),
                           static_cast<double>(cfg.flare_tint_rgb[2]), FLARE_COLOR_MIX)
            );
            rgba[px + 3U] = clamp_u8_01_fb(
                lerp_01_fb(static_cast<double>(rgba[px + 3U]),
                           static_cast<double>(cfg.flare_roughness_u8), FLARE_ROUGH_MIX)
            );
        }
    }
}

// ----------------------------------------------------------------------------
// 外部依存ゼロ 純粋C++23 VP8L ロスレスWebPエンコーダ
// ----------------------------------------------------------------------------

class Vp8lBitWriter01Fb {
public:
    void reserve(size_t byte_cap) {
        bytes_.reserve(byte_cap);
    }

    void write_bits(uint32_t value, int bit_count) {
        if (bit_count <= 0) {
            return;
        }
        const uint64_t mask = (bit_count >= 32)
                                  ? 0xFFFFFFFFULL
                                  : ((1ULL << static_cast<unsigned>(bit_count)) - 1ULL);
        bit_buf_ |= (static_cast<uint64_t>(value) & mask) << bit_cnt_;
        bit_cnt_ += bit_count;
        while (bit_cnt_ >= 8) {
            bytes_.push_back(static_cast<uint8_t>(bit_buf_ & 0xFFULL));
            bit_buf_ >>= 8U;
            bit_cnt_ -= 8;
        }
    }

    void flush_byte() {
        if (bit_cnt_ > 0) {
            bytes_.push_back(static_cast<uint8_t>(bit_buf_ & 0xFFULL));
            bit_buf_ = 0ULL;
            bit_cnt_ = 0;
        }
    }

    const std::vector<uint8_t>& data() const noexcept { return bytes_; }

private:
    std::vector<uint8_t> bytes_{};
    uint64_t bit_buf_ = 0ULL;
    int      bit_cnt_ = 0;
};

inline uint32_t reverse_bits_01_fb(uint32_t code, int len) noexcept {
    uint32_t rev = 0;
    for (int i = 0; i < len; ++i) {
        rev = (rev << 1U) | ((code >> i) & 1U);
    }
    return rev;
}

inline void build_bounded_huffman_lengths_01_fb(
    const uint32_t* freqs,
    size_t alphabet_size,
    int max_bits,
    std::vector<uint8_t>& out_lengths
) {
    out_lengths.assign(alphabet_size, 0U);
    std::vector<size_t> active_syms;
    active_syms.reserve(alphabet_size);
    for (size_t s = 0; s < alphabet_size; ++s) {
        if (freqs[s] > 0U) {
            active_syms.push_back(s);
        }
    }
    if (active_syms.empty()) {
        out_lengths[0] = 1U;
        return;
    }
    if (active_syms.size() == 1U) {
        out_lengths[active_syms[0]] = 1U;
        return;
    }

    struct HNode {
        uint64_t freq;
        int32_t  left;
        int32_t  right;
        int32_t  sym;
    };

    for (int shift = 0; shift < 32; ++shift) {
        std::vector<HNode> nodes;
        nodes.reserve(active_syms.size() * 2U);

        using QItem = std::pair<uint64_t, int32_t>;
        auto cmp = [](const QItem& a, const QItem& b) noexcept {
            return (a.first != b.first) ? (a.first > b.first) : (a.second > b.second);
        };
        std::priority_queue<QItem, std::vector<QItem>, decltype(cmp)> pq(cmp);

        for (size_t s : active_syms) {
            const uint64_t scaled = std::max<uint64_t>(
                1ULL, static_cast<uint64_t>(freqs[s] >> shift)
            );
            const int32_t nid = static_cast<int32_t>(nodes.size());
            nodes.push_back(HNode{scaled, -1, -1, static_cast<int32_t>(s)});
            pq.push({scaled, nid});
        }

        while (pq.size() > 1U) {
            const QItem a = pq.top(); pq.pop();
            const QItem b = pq.top(); pq.pop();
            const int32_t nid = static_cast<int32_t>(nodes.size());
            const uint64_t sum = a.first + b.first;
            nodes.push_back(HNode{sum, a.second, b.second, -1});
            pq.push({sum, nid});
        }

        const int32_t root = pq.top().second;
        int observed_max_depth = 0;
        std::vector<uint8_t> trial_lens(alphabet_size, 0U);

        // Iterative DFS to compute symbol depths
        std::vector<std::pair<int32_t, int>> stack;
        stack.reserve(active_syms.size() * 2U);
        stack.push_back({root, 0});
        while (!stack.empty()) {
            const auto [nid, depth] = stack.back();
            stack.pop_back();
            const HNode& nd = nodes[static_cast<size_t>(nid)];
            if (nd.sym >= 0) {
                const int d = (depth == 0) ? 1 : depth;
                trial_lens[static_cast<size_t>(nd.sym)] = static_cast<uint8_t>(d);
                if (d > observed_max_depth) {
                    observed_max_depth = d;
                }
            } else {
                stack.push_back({nd.left,  depth + 1});
                stack.push_back({nd.right, depth + 1});
            }
        }

        if (observed_max_depth <= max_bits) {
            out_lengths = std::move(trial_lens);
            return;
        }
    }

    // Fallback: flat uniform depth over active symbols (guaranteed valid for any count <= 512)
    int flat_bits = 1;
    while ((1ULL << flat_bits) < active_syms.size() && flat_bits < max_bits) {
        ++flat_bits;
    }
    for (size_t s : active_syms) {
        out_lengths[s] = static_cast<uint8_t>(flat_bits);
    }
}

inline void build_reversed_canonical_codes_01_fb(
    const std::vector<uint8_t>& lengths,
    int max_bits,
    std::vector<uint32_t>& out_rev_codes
) {
    out_rev_codes.assign(lengths.size(), 0U);
    std::array<uint32_t, 16> bl_count{};
    for (uint8_t len : lengths) {
        if (len > 0U && len <= static_cast<uint8_t>(max_bits)) {
            ++bl_count[len];
        }
    }

    std::array<uint32_t, 16> next_code{};
    uint32_t code = 0U;
    for (int bits = 1; bits <= max_bits; ++bits) {
        code = (code + bl_count[static_cast<size_t>(bits - 1)]) << 1U;
        next_code[static_cast<size_t>(bits)] = code;
    }

    for (size_t sym = 0; sym < lengths.size(); ++sym) {
        const uint8_t len = lengths[sym];
        if (len > 0U) {
            const uint32_t canonical = next_code[len]++;
            out_rev_codes[sym] = reverse_bits_01_fb(canonical, static_cast<int>(len));
        }
    }
}

inline void write_vp8l_prefix_code_01_fb(
    Vp8lBitWriter01Fb& bw,
    const uint32_t* freqs,
    size_t alphabet_size,
    std::vector<uint32_t>& out_rev_codes,
    std::vector<uint8_t>& out_lens
) {
    out_lens.assign(alphabet_size, 0U);
    out_rev_codes.assign(alphabet_size, 0U);

    std::vector<size_t> active;
    active.reserve(alphabet_size);
    for (size_t s = 0; s < alphabet_size; ++s) {
        if (freqs[s] > 0U) {
            active.push_back(s);
        }
    }
    if (active.empty()) {
        active.push_back(0U);
    }

    // Simple prefix code: 1 or 2 symbols in range [0..255]
    if (active.size() == 1U && active[0] < 256U) {
        const uint32_t s0 = static_cast<uint32_t>(active[0]);
        bw.write_bits(1U, 1); // simple_code = 1
        bw.write_bits(0U, 1); // num_symbols - 1 = 0
        if (s0 <= 1U) {
            bw.write_bits(0U, 1);
            bw.write_bits(s0, 1);
        } else {
            bw.write_bits(1U, 1);
            bw.write_bits(s0, 8);
        }
        // Code length 0 -> emit zero bits per pixel
        return;
    }

    if (active.size() == 2U && active[0] < 256U && active[1] < 256U) {
        const uint32_t s0 = static_cast<uint32_t>(active[0]);
        const uint32_t s1 = static_cast<uint32_t>(active[1]);
        bw.write_bits(1U, 1); // simple_code = 1
        bw.write_bits(1U, 1); // num_symbols - 1 = 1
        if (s0 <= 1U) {
            bw.write_bits(0U, 1);
            bw.write_bits(s0, 1);
        } else {
            bw.write_bits(1U, 1);
            bw.write_bits(s0, 8);
        }
        bw.write_bits(s1, 8);
        out_lens[s0]      = 1U;
        out_rev_codes[s0] = 0U;
        out_lens[s1]      = 1U;
        out_rev_codes[s1] = 1U;
        return;
    }

    // Normal prefix code: build canonical lengths <= 15
    static constexpr int MAX_SYM_BITS = 15;
    static constexpr int MAX_CL_BITS  = 7;
    static constexpr std::array<uint8_t, 19> VP8L_CL_ORDER = {
        17, 18, 0, 1, 2, 3, 4, 5, 16, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15
    };

    build_bounded_huffman_lengths_01_fb(freqs, alphabet_size, MAX_SYM_BITS, out_lens);
    build_reversed_canonical_codes_01_fb(out_lens, MAX_SYM_BITS, out_rev_codes);

    struct ClToken {
        uint8_t sym;
        uint8_t extra_bits;
        uint8_t extra_val;
    };
    std::vector<ClToken> tokens;
    tokens.reserve(alphabet_size);

    for (size_t i = 0; i < alphabet_size;) {
        if (out_lens[i] == 0U) {
            size_t run = 1U;
            while (i + run < alphabet_size && out_lens[i + run] == 0U && run < 138U) {
                ++run;
            }
            if (run >= 11U) {
                tokens.push_back(ClToken{18U, 7U, static_cast<uint8_t>(run - 11U)});
                i += run;
                continue;
            }
            if (run >= 3U) {
                tokens.push_back(ClToken{17U, 3U, static_cast<uint8_t>(run - 3U)});
                i += run;
                continue;
            }
        }
        tokens.push_back(ClToken{out_lens[i], 0U, 0U});
        ++i;
    }

    std::array<uint32_t, 19> cl_freqs{};
    size_t cl_distinct = 0U;
    size_t first_cl_tok = 0U;
    for (const ClToken& t : tokens) {
        if (cl_freqs[t.sym] == 0U) {
            ++cl_distinct;
            first_cl_tok = t.sym;
        }
        ++cl_freqs[t.sym];
    }

    std::vector<uint8_t>  cl_lens;
    std::vector<uint32_t> cl_rev_codes;
    if (cl_distinct == 1U) {
        // Ensure a 2-symbol Kraft-complete code-length tree (avoids single-sym edge case)
        const size_t partner_tok = (first_cl_tok == 0U) ? 8U : 0U;
        cl_lens.assign(19U, 0U);
        cl_lens[first_cl_tok] = 1U;
        cl_lens[partner_tok]  = 1U;
    } else {
        build_bounded_huffman_lengths_01_fb(cl_freqs.data(), 19U, MAX_CL_BITS, cl_lens);
    }
    build_reversed_canonical_codes_01_fb(cl_lens, MAX_CL_BITS, cl_rev_codes);

    size_t num_code_lengths = 4U;
    for (size_t k = 19U; k > 4U; --k) {
        if (cl_lens[VP8L_CL_ORDER[k - 1U]] != 0U) {
            num_code_lengths = k;
            break;
        }
    }

    bw.write_bits(0U, 1); // simple_code = 0
    bw.write_bits(static_cast<uint32_t>(num_code_lengths - 4U), 4);
    for (size_t k = 0; k < num_code_lengths; ++k) {
        bw.write_bits(static_cast<uint32_t>(cl_lens[VP8L_CL_ORDER[k]]), 3);
    }
    bw.write_bits(0U, 1); // max_symbol_flag = 0 (use full alphabet_size)

    for (const ClToken& t : tokens) {
        bw.write_bits(cl_rev_codes[t.sym], static_cast<int>(cl_lens[t.sym]));
        if (t.extra_bits > 0U) {
            bw.write_bits(t.extra_val, static_cast<int>(t.extra_bits));
        }
    }
}

inline bool encode_rgba_to_lossless_webp_01_fb(
    uint16_t width,
    uint16_t height,
    const std::vector<uint8_t>& rgba,
    std::vector<uint8_t>& out_webp_bytes
) {
    out_webp_bytes.clear();
    if (width == 0U || height == 0U ||
        width > CEL_TEX_MAX_VP8L_DIM || height > CEL_TEX_MAX_VP8L_DIM) {
        return false;
    }
    const size_t w_sz = static_cast<size_t>(width);
    const size_t h_sz = static_cast<size_t>(height);
    const size_t pixel_count = w_sz * h_sz;
    if (rgba.size() < pixel_count * CEL_TEX_RGBA_STRIDE) {
        return false;
    }

    // 1. Forward transforms: Subtract Green -> Predictor Mode 7 (Average2(L, T))
    std::vector<uint8_t> residual(pixel_count * CEL_TEX_RGBA_STRIDE, 0U);
    std::vector<uint8_t> prev_row_sg(w_sz * CEL_TEX_RGBA_STRIDE, 0U);

    std::array<uint32_t, 280> hist_g{};
    std::array<uint32_t, 256> hist_r{};
    std::array<uint32_t, 256> hist_b{};
    std::array<uint32_t, 256> hist_a{};

    for (size_t y = 0U; y < h_sz; ++y) {
        std::array<uint8_t, 4> left_sg{0U, 0U, 0U, 0U};
        for (size_t x = 0U; x < w_sz; ++x) {
            const size_t px     = (y * w_sz + x) * CEL_TEX_RGBA_STRIDE;
            const size_t row_px = x * CEL_TEX_RGBA_STRIDE;

            const uint8_t r = rgba[px + 0U];
            const uint8_t g = rgba[px + 1U];
            const uint8_t b = rgba[px + 2U];
            const uint8_t a = rgba[px + 3U];

            const std::array<uint8_t, 4> sg{
                static_cast<uint8_t>(r - g),
                g,
                static_cast<uint8_t>(b - g),
                a
            };

            std::array<uint8_t, 4> pred{};
            if (x == 0U && y == 0U) {
                pred = {0U, 0U, 0U, 255U};
            } else if (y == 0U) {
                pred = left_sg;
            } else if (x == 0U) {
                pred = {
                    prev_row_sg[row_px + 0U],
                    prev_row_sg[row_px + 1U],
                    prev_row_sg[row_px + 2U],
                    prev_row_sg[row_px + 3U]
                };
            } else {
                for (size_t c = 0U; c < 4U; ++c) {
                    pred[c] = static_cast<uint8_t>(
                        (static_cast<uint32_t>(left_sg[c]) + static_cast<uint32_t>(prev_row_sg[row_px + c])) >> 1U
                    );
                }
            }

            const uint8_t rr = static_cast<uint8_t>(sg[0] - pred[0]);
            const uint8_t rg = static_cast<uint8_t>(sg[1] - pred[1]);
            const uint8_t rb = static_cast<uint8_t>(sg[2] - pred[2]);
            const uint8_t ra = static_cast<uint8_t>(sg[3] - pred[3]);

            residual[px + 0U] = rr;
            residual[px + 1U] = rg;
            residual[px + 2U] = rb;
            residual[px + 3U] = ra;

            ++hist_r[rr];
            ++hist_g[rg];
            ++hist_b[rb];
            ++hist_a[ra];

            for (size_t c = 0U; c < 4U; ++c) {
                left_sg[c]             = sg[c];
                prev_row_sg[row_px + c] = sg[c];
            }
        }
    }

    // 2. VP8L bitstream header + SubtractGreen + Predictor(Mode 7) + 5 Huffman trees + residuals
    Vp8lBitWriter01Fb bw;
    bw.reserve(pixel_count * 2U + 4096U);
    bw.write_bits(CEL_TEX_VP8L_SIGNATURE, 8);
    bw.write_bits(static_cast<uint32_t>(width - 1U), 14);
    bw.write_bits(static_cast<uint32_t>(height - 1U), 14);
    bw.write_bits(1U, 1); // alpha_is_used = 1 (channel-packed roughness)
    bw.write_bits(0U, 3); // version = 0

    // Transform 0: SUBTRACT_GREEN (type = 2; decoder applies transforms in reverse order)
    bw.write_bits(1U, 1); // transform_present = 1
    bw.write_bits(2U, 2); // SUBTRACT_GREEN

    // Transform 1: PREDICTOR_TRANSFORM (type = 0, size_bits = 7 => 128x128 blocks, uniform Mode 7)
    bw.write_bits(1U, 1); // transform_present = 1
    bw.write_bits(0U, 2); // PREDICTOR_TRANSFORM
    bw.write_bits(5U, 3); // size_bits - 2 = 5 (size_bits = 7)
    {
        bw.write_bits(0U, 1); // color_cache_present = 0 (sub-image has no meta_huffman bit per RFC 9649)
        std::array<uint32_t, 280> pm_g{}; pm_g[7]   = 1U;
        std::array<uint32_t, 256> pm_z{}; pm_z[0]   = 1U;
        std::array<uint32_t, 256> pm_a{}; pm_a[255] = 1U;
        std::array<uint32_t, 40>  pm_d{}; pm_d[0]   = 1U;
        std::vector<uint32_t> rc_tmp;
        std::vector<uint8_t>  ln_tmp;
        write_vp8l_prefix_code_01_fb(bw, pm_g.data(), 280U, rc_tmp, ln_tmp);
        write_vp8l_prefix_code_01_fb(bw, pm_z.data(), 256U, rc_tmp, ln_tmp);
        write_vp8l_prefix_code_01_fb(bw, pm_z.data(), 256U, rc_tmp, ln_tmp);
        write_vp8l_prefix_code_01_fb(bw, pm_a.data(), 256U, rc_tmp, ln_tmp);
        write_vp8l_prefix_code_01_fb(bw, pm_d.data(), 40U,  rc_tmp, ln_tmp);
    }

    bw.write_bits(0U, 1); // transform_present = 0 (end of transforms)
    bw.write_bits(0U, 1); // color_cache_present = 0
    bw.write_bits(0U, 1); // meta_huffman = 0

    std::vector<uint32_t> code_g, code_r, code_b, code_a, code_d;
    std::vector<uint8_t>  len_g,  len_r,  len_b,  len_a,  len_d;
    std::array<uint32_t, 40> dummy_dist_hist{};
    dummy_dist_hist[0] = 1U;

    write_vp8l_prefix_code_01_fb(bw, hist_g.data(), 280U, code_g, len_g);
    write_vp8l_prefix_code_01_fb(bw, hist_r.data(), 256U, code_r, len_r);
    write_vp8l_prefix_code_01_fb(bw, hist_b.data(), 256U, code_b, len_b);
    write_vp8l_prefix_code_01_fb(bw, hist_a.data(), 256U, code_a, len_a);
    write_vp8l_prefix_code_01_fb(bw, dummy_dist_hist.data(), 40U, code_d, len_d);

    for (size_t i = 0U; i < pixel_count; ++i) {
        const size_t px = i * CEL_TEX_RGBA_STRIDE;
        const uint8_t r = residual[px + 0U];
        const uint8_t g = residual[px + 1U];
        const uint8_t b = residual[px + 2U];
        const uint8_t a = residual[px + 3U];
        if (len_g[g] > 0U) bw.write_bits(code_g[g], static_cast<int>(len_g[g]));
        if (len_r[r] > 0U) bw.write_bits(code_r[r], static_cast<int>(len_r[r]));
        if (len_b[b] > 0U) bw.write_bits(code_b[b], static_cast<int>(len_b[b]));
        if (len_a[a] > 0U) bw.write_bits(code_a[a], static_cast<int>(len_a[a]));
    }
    bw.flush_byte();

    // 3. Wrap VP8L payload in standard RIFF/WEBP container
    const std::vector<uint8_t>& vp8l_data = bw.data();
    const uint32_t vp8l_size = static_cast<uint32_t>(vp8l_data.size());
    const uint32_t pad_byte  = vp8l_size & 1U;
    const uint32_t riff_size = 4U + 8U + vp8l_size + pad_byte;

    auto append_u32_le = [&](uint32_t v) {
        out_webp_bytes.push_back(static_cast<uint8_t>(v & 0xFFU));
        out_webp_bytes.push_back(static_cast<uint8_t>((v >> 8U) & 0xFFU));
        out_webp_bytes.push_back(static_cast<uint8_t>((v >> 16U) & 0xFFU));
        out_webp_bytes.push_back(static_cast<uint8_t>((v >> 24U) & 0xFFU));
    };

    out_webp_bytes.reserve(static_cast<size_t>(riff_size) + 8U);
    out_webp_bytes.insert(out_webp_bytes.end(), {'R', 'I', 'F', 'F'});
    append_u32_le(riff_size);
    out_webp_bytes.insert(out_webp_bytes.end(), {'W', 'E', 'B', 'P'});
    out_webp_bytes.insert(out_webp_bytes.end(), {'V', 'P', '8', 'L'});
    append_u32_le(vp8l_size);
    out_webp_bytes.insert(out_webp_bytes.end(), vp8l_data.begin(), vp8l_data.end());
    if (pad_byte != 0U) {
        out_webp_bytes.push_back(0x00U);
    }
    return true;
}

inline CelTexDiagCode write_webp_bytes_to_disk_01_fb(
    const char* webp_output_path,
    const std::vector<uint8_t>& webp_bytes
) noexcept {
    if (webp_output_path == nullptr || webp_output_path[0] == '\0') {
        return FAIL_CEL_TEX_NULL_PTR;
    }

    std::error_code ec;
    const std::filesystem::path target_path(webp_output_path);
    const std::filesystem::path parent_dir = target_path.parent_path();
    if (!parent_dir.empty() && !std::filesystem::exists(parent_dir, ec)) {
        if (!std::filesystem::create_directories(parent_dir, ec) && ec) {
            return FAIL_CEL_TEX_DIR_CREATE_ERROR;
        }
    }

    std::FILE* fp = std::fopen(webp_output_path, "wb");
    if (fp == nullptr) {
        return FAIL_CEL_TEX_FILE_OPEN_ERROR;
    }
    if (!webp_bytes.empty()) {
        const size_t written = std::fwrite(webp_bytes.data(), 1U, webp_bytes.size(), fp);
        if (written != webp_bytes.size()) {
            (void)std::fclose(fp);
            return FAIL_CEL_TEX_FILE_WRITE_ERROR;
        }
    }
    if (std::fflush(fp) != 0) {
        (void)std::fclose(fp);
        return FAIL_CEL_TEX_FILE_WRITE_ERROR;
    }
    if (std::fclose(fp) != 0) {
        return FAIL_CEL_TEX_FILE_WRITE_ERROR;
    }
    return PASS_CEL_TEX_SUCCESS;
}

// ----------------------------------------------------------------------------
// 4K サブピクセル合成エンジン (Delaunay六角重心補間・連続fBm・ベクター曲線河川)
// ----------------------------------------------------------------------------

struct HexTriSample01Fb {
    size_t idx[3]{0U, 0U, 0U};
    float  w[3]{1.0f, 0.0f, 0.0f};
};

struct SubpixelCellCache01Fb {
    float   gx;
    float   gy_img;
    float   lap;
    float   riv_half_w;
    float   riv_jx;
    float   riv_jy;
    uint8_t clean_riv_mask;
    uint8_t near_riv;
};

inline float clamp01f_01_fb(float v) noexcept {
    if (v <= 0.0f) return 0.0f;
    if (v >= 1.0f) return 1.0f;
    return v;
}

inline float lerpf_01_fb(float a, float b, float t) noexcept {
    return a + (b - a) * clamp01f_01_fb(t);
}

inline float smoothstepf_01_fb(float edge0, float edge1, float x) noexcept {
    if (edge1 <= edge0) {
        return (x >= edge1) ? 1.0f : 0.0f;
    }
    const float t = clamp01f_01_fb((x - edge0) / (edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

inline float hash_i2_unit_01_fb(int32_t ix, int32_t iy, uint32_t seed32) noexcept {
    uint32_t h = static_cast<uint32_t>(ix) * 0x9E3779B1U ^
                 static_cast<uint32_t>(iy) * 0x85EBCA77U ^
                 seed32;
    h ^= (h >> 16U);
    h *= 0xC2B2AE3DU;
    h ^= (h >> 15U);
    h *= 0x27D4EB2FU;
    h ^= (h >> 16U);
    return static_cast<float>(h & 0xFFFFU) * (1.0f / 65535.0f);
}

// C1連続な五次補間バリューノイズとその解析勾配を1パスで算出 (value in [-1, 1])
inline float val_noise2d_grad_01_fb(
    float x,
    float y,
    uint32_t seed32,
    float& out_dx,
    float& out_dy
) noexcept {
    const float fx_fl = std::floor(x);
    const float fy_fl = std::floor(y);
    const int32_t ix = static_cast<int32_t>(fx_fl);
    const int32_t iy = static_cast<int32_t>(fy_fl);
    const float fx = x - fx_fl;
    const float fy = y - fy_fl;

    const float a00 = hash_i2_unit_01_fb(ix,      iy,      seed32);
    const float a10 = hash_i2_unit_01_fb(ix + 1,  iy,      seed32);
    const float a01 = hash_i2_unit_01_fb(ix,      iy + 1,  seed32);
    const float a11 = hash_i2_unit_01_fb(ix + 1,  iy + 1,  seed32);

    const float ux  = fx * fx * fx * (fx * (fx * 6.0f - 15.0f) + 10.0f);
    const float uy  = fy * fy * fy * (fy * (fy * 6.0f - 15.0f) + 10.0f);
    const float fx1 = fx - 1.0f;
    const float fy1 = fy - 1.0f;
    const float dux = 30.0f * fx * fx * fx1 * fx1;
    const float duy = 30.0f * fy * fy * fy1 * fy1;

    const float k1 = a10 - a00;
    const float k2 = a01 - a00;
    const float k3 = a00 - a10 - a01 + a11;

    const float val = a00 + k1 * ux + k2 * uy + k3 * ux * uy;
    out_dx = 2.0f * dux * (k1 + k3 * uy);
    out_dy = 2.0f * duy * (k2 + k3 * ux);
    return val * 2.0f - 1.0f;
}

inline float fbm2d_01_fb(float x, float y, uint32_t seed32, int octaves) noexcept {
    float sum  = 0.0f;
    float amp  = 0.5f;
    float norm = 0.0f;
    float freq = 1.0f;
    for (int o = 0; o < octaves; ++o) {
        float gx = 0.0f;
        float gy = 0.0f;
        sum  += amp * val_noise2d_grad_01_fb(x * freq, y * freq, seed32 + static_cast<uint32_t>(o) * 0x6C078965U, gx, gy);
        norm += amp;
        amp  *= 0.5f;
        freq *= 2.03f;
    }
    return (norm > 0.0f) ? (sum / norm) : 0.0f;
}

inline HexTriSample01Fb sample_hex_triangle_01_fb(
    float x_step,
    float y_step,
    uint16_t width,
    uint16_t height
) noexcept {
    HexTriSample01Fb tri{};
    const int32_t iw = static_cast<int32_t>(width);
    const int32_t ih = static_cast<int32_t>(height);

    auto cell_idx_at = [&](int32_t q, int32_t inv_r) noexcept -> size_t {
        const int32_t rr  = std::clamp((ih - 1) - inv_r, 0, ih - 1);
        const int32_t num = q - (rr & 1);
        const int32_t col = (num >= 0) ? (num / 2) : -((1 - num) / 2);
        const int32_t cc  = std::clamp(col, 0, iw - 1);
        return static_cast<size_t>(rr) * static_cast<size_t>(iw) + static_cast<size_t>(cc);
    };

    const float u_h     = 2.0f * x_step;
    const int32_t q0    = static_cast<int32_t>(std::floor(u_h));
    const float fq      = u_h - static_cast<float>(q0);
    const int32_t p0    = q0 & 1;
    const int32_t k_par = ((ih - 1) ^ p0) & 1;

    const float y_half  = (y_step - static_cast<float>(k_par)) * 0.5f;
    const int32_t m0    = static_cast<int32_t>(std::floor(y_half));
    const float f0      = y_half - static_cast<float>(m0);

    const int32_t ka  = 2 * m0 + k_par;
    const int32_t kb  = ka + 2;
    const int32_t q1  = q0 + 1;
    const int32_t km  = ka + 1;
    const int32_t kmd = ka - 1;
    const int32_t kmu = ka + 3;

    if (f0 < 0.5f * fq) {
        tri.idx[0] = cell_idx_at(q0, ka);
        tri.idx[1] = cell_idx_at(q1, kmd);
        tri.idx[2] = cell_idx_at(q1, km);
        tri.w[0]   = 1.0f - fq;
        tri.w[1]   = 0.5f * fq - f0;
        tri.w[2]   = f0 + 0.5f * fq;
    } else if (f0 > 1.0f - 0.5f * fq) {
        tri.idx[0] = cell_idx_at(q0, kb);
        tri.idx[1] = cell_idx_at(q1, km);
        tri.idx[2] = cell_idx_at(q1, kmu);
        tri.w[0]   = 1.0f - fq;
        tri.w[1]   = (1.0f - f0) + 0.5f * fq;
        tri.w[2]   = f0 + 0.5f * fq - 1.0f;
    } else {
        tri.idx[0] = cell_idx_at(q0, ka);
        tri.idx[1] = cell_idx_at(q0, kb);
        tri.idx[2] = cell_idx_at(q1, km);
        tri.w[0]   = (1.0f - f0) - 0.5f * fq;
        tri.w[1]   = f0 - 0.5f * fq;
        tri.w[2]   = fq;
    }
    return tri;
}

inline float point_segment_dist_t_phys_01_fb(
    float px, float py,
    float ax, float ay,
    float bx, float by,
    float aspect_xy,
    float& out_t
) noexcept {
    const float abx = (bx - ax) * aspect_xy;
    const float aby = (by - ay);
    const float apx = (px - ax) * aspect_xy;
    const float apy = (py - ay);
    const float ab_len2 = abx * abx + aby * aby;
    float t = 0.0f;
    if (ab_len2 > 1.0e-10f) {
        t = std::clamp((apx * abx + apy * aby) / ab_len2, 0.0f, 1.0f);
    }
    out_t = t;
    const float dx = apx - t * abx;
    const float dy = apy - t * aby;
    return std::sqrt(dx * dx + dy * dy);
}

inline void build_subpixel_cell_cache_01_fb(
    uint16_t width,
    uint16_t height,
    const int16_t* elevation_m,
    const uint8_t* river_edge_mask_array,
    const CelestialPhysicalFieldViewST& field,
    const CelTexConfigSheetST& cfg,
    float aspect_xy,
    std::vector<SubpixelCellCache01Fb>& out_cache
) {
    static constexpr int32_t EVEN_DX[6] = {  0,  0,  0,  0, -1, -1 };
    static constexpr int32_t EVEN_DY[6] = { -2, -1, +1, +2, +1, -1 };
    static constexpr int32_t ODD_DX[6]  = {  0, +1, +1,  0,  0,  0 };
    static constexpr int32_t ODD_DY[6]  = { -2, -1, +1, +2, +1, -1 };

    const int32_t iw = static_cast<int32_t>(width);
    const int32_t ih = static_cast<int32_t>(height);
    const size_t total = static_cast<size_t>(iw) * static_cast<size_t>(ih);
    out_cache.assign(total, SubpixelCellCache01Fb{});

    const float flow_thresh = std::max(1.0f, field.hydrology_flow_threshold);
    const float riv_scale   = std::max(0.02f, static_cast<float>(cfg.river_width_permille) * 0.001f) / 0.10f;
    const float grad_x_div  = static_cast<float>(CEL_TEX_GRAD_SCALE_DIV) * (aspect_xy * 0.5f);
    const float grad_y_div  = static_cast<float>(CEL_TEX_GRAD_SCALE_DIV);

    for (int32_t r = 0; r < ih; ++r) {
        const int32_t r_up = (r >= 2) ? (r - 2) : r;
        const int32_t r_dn = (r + 2 < ih) ? (r + 2) : r;
        for (int32_t c = 0; c < iw; ++c) {
            const int32_t c_lt = (c + iw - 1) % iw;
            const int32_t c_rt = (c + 1) % iw;

            const size_t idx_c  = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c);
            const size_t idx_lt = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c_lt);
            const size_t idx_rt = static_cast<size_t>(r) * static_cast<size_t>(iw) + static_cast<size_t>(c_rt);
            const size_t idx_up = static_cast<size_t>(r_up) * static_cast<size_t>(iw) + static_cast<size_t>(c);
            const size_t idx_dn = static_cast<size_t>(r_dn) * static_cast<size_t>(iw) + static_cast<size_t>(c);

            SubpixelCellCache01Fb& cc = out_cache[idx_c];
            cc.gx     = static_cast<float>(elevation_m[idx_rt] - elevation_m[idx_lt]) / grad_x_div;
            cc.gy_img = static_cast<float>(elevation_m[idx_dn] - elevation_m[idx_up]) / grad_y_div;
            const float avg_n = 0.25f * static_cast<float>(
                elevation_m[idx_lt] + elevation_m[idx_rt] + elevation_m[idx_up] + elevation_m[idx_dn]
            );
            cc.lap = (static_cast<float>(elevation_m[idx_c]) - avg_n) / grad_y_div;

            if (river_edge_mask_array != nullptr && river_edge_mask_array[idx_c] != 0U) {
                const uint8_t raw_mask = river_edge_mask_array[idx_c];
                const bool is_odd = ((r & 1) != 0);
                uint8_t clean = 0U;
                for (int32_t d = 0; d < 6; ++d) {
                    if ((raw_mask & static_cast<uint8_t>(1U << static_cast<unsigned>(d))) == 0U) {
                        continue;
                    }
                    const int32_t nc = c + (is_odd ? ODD_DX[d] : EVEN_DX[d]);
                    const int32_t nr = r + (is_odd ? ODD_DY[d] : EVEN_DY[d]);
                    if (nc >= 0 && nc < iw && nr >= 0 && nr < ih) {
                        clean |= static_cast<uint8_t>(1U << static_cast<unsigned>(d));
                        const size_t nidx = static_cast<size_t>(nr) * static_cast<size_t>(iw) + static_cast<size_t>(nc);
                        out_cache[nidx].near_riv = 1U;
                    }
                }
                if (clean != 0U) {
                    cc.clean_riv_mask = clean;
                    cc.near_riv       = 1U;
                    const float q = std::log2(1.0f + std::max(0.0f, field.flow_accum[idx_c]) / flow_thresh);
                    cc.riv_half_w = std::clamp((0.055f + 0.030f * q) * riv_scale, 0.045f, 0.21f);
                    cc.riv_jx = static_cast<float>(
                        deterministic_grain_signed_01_fb(static_cast<uint16_t>(c), static_cast<uint16_t>(r), field.seed ^ 0x51F0A1B2ULL)
                    ) * 0.13f;
                    cc.riv_jy = static_cast<float>(
                        deterministic_grain_signed_01_fb(static_cast<uint16_t>(c), static_cast<uint16_t>(r), field.seed ^ 0x9C3D7E81ULL)
                    ) * 0.13f;
                }
            }
        }
    }
}

inline void eval_river_coverage_01_fb(
    float x_step,
    float y_step,
    uint16_t width,
    uint16_t height,
    const HexTriSample01Fb& tri,
    const int16_t* elevation_m,
    const std::vector<SubpixelCellCache01Fb>& cache,
    const CelTexConfigSheetST& cfg,
    float aspect_xy,
    float aa_riv,
    float& out_riv_cov,
    float& out_bank_cov
) noexcept {
    static constexpr int32_t EVEN_DX[6] = {  0,  0,  0,  0, -1, -1 };
    static constexpr int32_t EVEN_DY[6] = { -2, -1, +1, +2, +1, -1 };
    static constexpr int32_t ODD_DX[6]  = {  0, +1, +1,  0,  0,  0 };
    static constexpr int32_t ODD_DY[6]  = { -2, -1, +1, +2, +1, -1 };
    static constexpr float   DIR_DX[6]  = {  0.0f, +0.5f, +0.5f,  0.0f, -0.5f, -0.5f };
    static constexpr float   DIR_DY[6]  = { +2.0f, +1.0f, -1.0f, -2.0f, -1.0f, +1.0f };

    out_riv_cov  = 0.0f;
    out_bank_cov = 0.0f;

    if (cache[tri.idx[0]].near_riv == 0U &&
        cache[tri.idx[1]].near_riv == 0U &&
        cache[tri.idx[2]].near_riv == 0U) {
        return;
    }

    const int32_t iw = static_cast<int32_t>(width);
    const int32_t ih = static_cast<int32_t>(height);

    float best_signed_d = 10.0f;
    float best_half_w   = 0.07f;

    for (int k = 0; k < 3; ++k) {
        const size_t u = tri.idx[k];
        bool dup = false;
        for (int p = 0; p < k; ++p) {
            if (tri.idx[p] == u) {
                dup = true;
                break;
            }
        }
        if (dup || cache[u].clean_riv_mask == 0U) {
            continue;
        }

        const int32_t r = static_cast<int32_t>(u / static_cast<size_t>(iw));
        const int32_t c = static_cast<int32_t>(u % static_cast<size_t>(iw));
        const bool is_odd = ((r & 1) != 0);

        const float cx0 = static_cast<float>(c) + (is_odd ? 0.5f : 0.0f);
        const float cy0 = static_cast<float>(ih - 1 - r);
        const float px_c = cx0 + cache[u].riv_jx;
        const float py_c = cy0 + cache[u].riv_jy;
        const float w_c  = cache[u].riv_half_w;

        int   dirs[6]{};
        int   n_dirs = 0;
        float mx[6]{}, my[6]{}, wm[6]{};
        for (int d = 0; d < 6; ++d) {
            if ((cache[u].clean_riv_mask & static_cast<uint8_t>(1U << static_cast<unsigned>(d))) == 0U) {
                continue;
            }
            const int32_t nc = c + (is_odd ? ODD_DX[d] : EVEN_DX[d]);
            const int32_t nr = r + (is_odd ? ODD_DY[d] : EVEN_DY[d]);
            const size_t  nb = static_cast<size_t>(nr) * static_cast<size_t>(iw) + static_cast<size_t>(nc);
            dirs[n_dirs] = d;
            mx[n_dirs]   = cx0 + 0.5f * DIR_DX[d];
            my[n_dirs]   = cy0 + 0.5f * DIR_DY[d];
            const float w_nb = (cache[nb].clean_riv_mask != 0U) ? cache[nb].riv_half_w : w_c;
            wm[n_dirs]   = 0.5f * (w_c + w_nb);
            ++n_dirs;
        }

        if (n_dirs == 2) {
            float prev_x = mx[0];
            float prev_y = my[0];
            float prev_w = wm[0];
            for (int seg = 1; seg <= 4; ++seg) {
                const float bt  = static_cast<float>(seg) * 0.25f;
                const float obt = 1.0f - bt;
                const float qx  = obt * obt * mx[0] + 2.0f * obt * bt * px_c + bt * bt * mx[1];
                const float qy  = obt * obt * my[0] + 2.0f * obt * bt * py_c + bt * bt * my[1];
                const float qw  = (bt <= 0.5f)
                                      ? lerpf_01_fb(wm[0], w_c, bt * 2.0f)
                                      : lerpf_01_fb(w_c, wm[1], (bt - 0.5f) * 2.0f);
                float seg_t = 0.0f;
                const float d_seg = point_segment_dist_t_phys_01_fb(
                    x_step, y_step, prev_x, prev_y, qx, qy, aspect_xy, seg_t
                );
                const float w_here = lerpf_01_fb(prev_w, qw, seg_t);
                const float sd = d_seg - w_here;
                if (sd < best_signed_d) {
                    best_signed_d = sd;
                    best_half_w   = w_here;
                }
                prev_x = qx;
                prev_y = qy;
                prev_w = qw;
            }
        } else if (n_dirs == 1) {
            float seg_t = 0.0f;
            const float d_seg = point_segment_dist_t_phys_01_fb(
                x_step, y_step, mx[0], my[0], px_c, py_c, aspect_xy, seg_t
            );
            const float end_w  = (elevation_m[u] >= cfg.sea_level_m) ? (w_c * 0.35f) : (w_c * 0.85f);
            const float w_here = lerpf_01_fb(wm[0], end_w, seg_t);
            const float sd = d_seg - w_here;
            if (sd < best_signed_d) {
                best_signed_d = sd;
                best_half_w   = w_here;
            }
        } else {
            for (int e = 0; e < n_dirs; ++e) {
                float seg_t = 0.0f;
                const float d_seg = point_segment_dist_t_phys_01_fb(
                    x_step, y_step, mx[e], my[e], px_c, py_c, aspect_xy, seg_t
                );
                const float w_here = lerpf_01_fb(wm[e], w_c, seg_t);
                const float sd = d_seg - w_here;
                if (sd < best_signed_d) {
                    best_signed_d = sd;
                    best_half_w   = w_here;
                }
            }
        }
    }

    if (best_signed_d < best_half_w * 1.6f + aa_riv) {
        out_riv_cov  = 1.0f - smoothstepf_01_fb(-aa_riv, +aa_riv, best_signed_d);
        if (best_signed_d > 0.0f) {
            out_bank_cov = 1.0f - smoothstepf_01_fb(0.0f, best_half_w * 1.15f + aa_riv, best_signed_d);
        } else {
            out_bank_cov = 1.0f;
        }
    }
}

inline void run_subpixel_composite_01_fb(
    uint16_t width,
    uint16_t height,
    const int16_t* elevation_m,
    const uint8_t* biome_id_array,
    const uint8_t* river_edge_mask_array,
    const CelestialPhysicalFieldViewST& field,
    const CelTexConfigSheetST& cfg,
    const CelTexBiomePaletteST& palette,
    std::vector<uint8_t>& rgba,
    uint32_t& out_river_pixels,
    uint32_t& out_flare_pixels
) {
    out_river_pixels = 0U;
    out_flare_pixels = 0U;

    const uint16_t scale = cfg.tex_subpixel_scale;
    const size_t tex_w = static_cast<size_t>(width) * static_cast<size_t>(scale);
    const size_t tex_h = static_cast<size_t>(height) * static_cast<size_t>(scale);
    const float  inv_tex_w = 1.0f / static_cast<float>(tex_w);
    const float  inv_tex_h = 1.0f / static_cast<float>(tex_h);
    const float  span_x_step = static_cast<float>(width) + (1.0f / 6.0f);
    const float  span_y_step = static_cast<float>(height) + 1.0f;
    const float  aspect_xy = static_cast<float>(HEX_GRID_STEP_X_M) / static_cast<float>(HEX_GRID_STEP_Y_M);

    std::vector<SubpixelCellCache01Fb> cache;
    build_subpixel_cell_cache_01_fb(
        width, height, elevation_m, river_edge_mask_array, field, cfg, aspect_xy, cache
    );

    const float relief_div  = std::max(1.0f, static_cast<float>(cfg.relief_scale_m));
    const float sea_level   = static_cast<float>(cfg.sea_level_m);
    const float slope_dark  = static_cast<float>(cfg.slope_darken_permille) * 0.001f;
    const float grain_amp   = static_cast<float>(cfg.biome_noise_amp_permille) * 0.001f * 255.0f;
    const float shade_str   = static_cast<float>(cfg.shading_strength_permille) * 0.001f;
    const float warp_amp    = static_cast<float>(cfg.subpixel_warp_permille) * 0.001f;
    const float micro_str   = static_cast<float>(cfg.subpixel_micro_relief_permille) * 0.001f;
    const float coast_sharp = clamp01f_01_fb(static_cast<float>(cfg.coastline_sharpness_permille) * 0.001f);
    const float sub_scale   = static_cast<float>(cfg.sublimation_boost_permille) * 0.001f;
    const float volc_scale  = static_cast<float>(cfg.volcanic_glow_permille) * 0.001f;
    const float riv_blend   = static_cast<float>(cfg.river_carve_blend_permille) * 0.001f;
    const float aa_riv      = 1.05f / static_cast<float>(scale);
    const float m_per_px    = 1400.0f / static_cast<float>(scale);

    const float l_len = std::sqrt(
        static_cast<float>(CEL_TEX_LIGHT_DIR_X * CEL_TEX_LIGHT_DIR_X +
                           CEL_TEX_LIGHT_DIR_Y * CEL_TEX_LIGHT_DIR_Y +
                           CEL_TEX_LIGHT_DIR_Z * CEL_TEX_LIGHT_DIR_Z)
    );
    const float lx = static_cast<float>(CEL_TEX_LIGHT_DIR_X) / l_len;
    const float ly = static_cast<float>(CEL_TEX_LIGHT_DIR_Y) / l_len;
    const float lz = static_cast<float>(CEL_TEX_LIGHT_DIR_Z) / l_len;

    const uint32_t seed_lo = static_cast<uint32_t>(field.seed ^ (field.seed >> 32));
    const uint32_t seed_wx = seed_lo ^ 0xA341316CU;
    const uint32_t seed_wy = seed_lo ^ 0xC8013EA4U;
    const uint32_t seed_m1 = seed_lo ^ 0xAD90777DU;
    const uint32_t seed_m2 = seed_lo ^ 0x7E95761EU;

    for (size_t py = 0U; py < tex_h; ++py) {
        const float v = 1.0f - (static_cast<float>(py) + 0.5f) * inv_tex_h;
        const float y_step = v * span_y_step - 1.0f;

        for (size_t px = 0U; px < tex_w; ++px) {
            const float u = (static_cast<float>(px) + 0.5f) * inv_tex_w;
            const float x_step = u * span_x_step - (1.0f / 3.0f);

            const HexTriSample01Fb tri_geo = sample_hex_triangle_01_fb(x_step, y_step, width, height);

            float elev_geo  = 0.0f;
            float slope_geo = 0.0f;
            float moist_geo = 0.0f;
            float temp_geo  = 0.0f;
            float sub_geo   = 0.0f;
            float volc_geo  = 0.0f;
            float gx_geo    = 0.0f;
            float gy_geo    = 0.0f;
            float lap_geo   = 0.0f;

            for (int k = 0; k < 3; ++k) {
                const size_t vi = tri_geo.idx[k];
                const float  wk = tri_geo.w[k];
                elev_geo  += wk * static_cast<float>(elevation_m[vi]);
                slope_geo += wk * static_cast<float>(field.slope_permille[vi]);
                moist_geo += wk * static_cast<float>(field.moisture_u8[vi]);
                temp_geo  += wk * static_cast<float>(field.temperature_u8[vi]);
                sub_geo   += wk * static_cast<float>(field.sublimation_u8[vi]);
                volc_geo  += wk * static_cast<float>(field.volcanic_u8[vi]);
                gx_geo    += wk * cache[vi].gx;
                gy_geo    += wk * cache[vi].gy_img;
                lap_geo   += wk * cache[vi].lap;
            }

            const float ix = x_step * aspect_xy;
            const float iy = y_step;
            const float n_wx = fbm2d_01_fb(ix * 1.45f, iy * 1.45f, seed_wx, 2);
            const float n_wy = fbm2d_01_fb(ix * 1.45f, iy * 1.45f, seed_wy, 2);

            float mdx1 = 0.0f, mdy1 = 0.0f, mdx2 = 0.0f, mdy2 = 0.0f;
            const float n_detail = val_noise2d_grad_01_fb(ix * 5.2f, iy * 5.2f, seed_m1, mdx1, mdy1);
            const float n_fine   = val_noise2d_grad_01_fb(ix * 14.5f, iy * 14.5f, seed_m2, mdx2, mdy2);

            const float x_warp = x_step + warp_amp * (0.72f * n_wx + 0.28f * n_detail);
            const float y_warp = y_step + warp_amp * (0.72f * n_wy + 0.28f * n_fine);
            const HexTriSample01Fb tri_bio = sample_hex_triangle_01_fb(x_warp, y_warp, width, height);

            // Contrast-shaped barycentric blend keeps cell interiors rich while smoothing borders
            float bw[3]{};
            float bw_sum = 0.0f;
            for (int k = 0; k < 3; ++k) {
                const float wk = clamp01f_01_fb(tri_bio.w[k]);
                bw[k] = wk * wk * (3.0f - 2.0f * wk);
                bw_sum += bw[k];
            }
            if (bw_sum > 1.0e-6f) {
                const float inv_s = 1.0f / bw_sum;
                bw[0] *= inv_s; bw[1] *= inv_s; bw[2] *= inv_s;
            } else {
                bw[0] = tri_bio.w[0]; bw[1] = tri_bio.w[1]; bw[2] = tri_bio.w[2];
            }

            float base_rgb[3]{};
            float hi_rgb[3]{};
            float rough_val  = 180.0f;
            float land_alpha = (elev_geo >= sea_level) ? 1.0f : 0.0f;
            const float rel_elev = elev_geo - sea_level;

            auto blend_subset_colors = [&](bool use_filter, bool want_land, float elev_n,
                                           float out_base[3], float out_hi[3], float& out_rough,
                                           bool is_ocean_pass) noexcept {
                float w_sub[3]{0.0f, 0.0f, 0.0f};
                float w_sum = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    const size_t vi = tri_bio.idx[k];
                    const bool is_land_v = (elevation_m[vi] >= cfg.sea_level_m);
                    if (!use_filter || (is_land_v == want_land)) {
                        w_sub[k] = bw[k];
                        w_sum   += bw[k];
                    }
                }
                if (w_sum <= 1.0e-6f) {
                    w_sub[0] = bw[0]; w_sub[1] = bw[1]; w_sub[2] = bw[2];
                    w_sum = 1.0f;
                }
                const float inv_w = 1.0f / w_sum;
                float s_rgb[3]{0.0f, 0.0f, 0.0f};
                float m_rgb[3]{0.0f, 0.0f, 0.0f};
                out_hi[0] = out_hi[1] = out_hi[2] = 0.0f;
                float b_r = 0.0f;
                float min_r = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    const float wk = w_sub[k] * inv_w;
                    if (wk <= 0.0f) continue;
                    const uint8_t mid = static_cast<uint8_t>(biome_id_array[tri_bio.idx[k]] & CEL_TEX_BIOME_MASK_7BIT);
                    const CelTexBiomeColorEntryST& e = palette.entries[mid];
                    for (int c = 0; c < 3; ++c) {
                        s_rgb[c]  += wk * static_cast<float>(e.base_shadow_rgb[c]);
                        m_rgb[c]  += wk * static_cast<float>(e.midtone_rgb[c]);
                        out_hi[c] += wk * static_cast<float>(e.highlight_rgb[c]);
                    }
                    b_r   += wk * static_cast<float>(e.base_roughness_u8);
                    min_r += wk * static_cast<float>(e.min_roughness_u8);
                }
                for (int c = 0; c < 3; ++c) {
                    out_base[c] = lerpf_01_fb(s_rgb[c], m_rgb[c], elev_n);
                }
                if (is_ocean_pass) {
                    const float depth_r = static_cast<float>(cfg.ocean_roughness_u8) +
                                          clamp01f_01_fb(-rel_elev / relief_div) * 28.0f;
                    out_rough = std::min(b_r, depth_r);
                } else {
                    out_rough = lerpf_01_fb(b_r, min_r, elev_n * 0.5f);
                }
            };

            if (cfg.flag_enable_beer_lambert_ocean != 0U) {
                const float gentle_coast = clamp01f_01_fb(1.0f - slope_geo * 0.0022f);
                const float coast_elev   = rel_elev + n_wx * (95.0f * gentle_coast);
                const float grad_mag_px  = std::sqrt(gx_geo * gx_geo + gy_geo * gy_geo) * m_per_px;
                const float aa_m         = std::max(14.0f, grad_mag_px * 1.15f * (1.45f - 0.65f * coast_sharp));
                land_alpha = smoothstepf_01_fb(-aa_m, +aa_m, coast_elev);

                const float land_elev_n  = clamp01f_01_fb(0.5f + 0.5f * (std::max(0.0f, rel_elev) / relief_div));
                const float depth_atten  = std::exp(std::min(0.0f, rel_elev) / 1800.0f);
                const float ocean_elev_n = lerpf_01_fb(0.05f, 0.92f, depth_atten);

                if (land_alpha >= 0.999f) {
                    blend_subset_colors(true, true, land_elev_n, base_rgb, hi_rgb, rough_val, false);
                } else if (land_alpha <= 0.001f) {
                    blend_subset_colors(true, false, ocean_elev_n, base_rgb, hi_rgb, rough_val, true);
                } else {
                    float l_base[3]{}, l_hi[3]{}, l_rough = 180.0f;
                    float o_base[3]{}, o_hi[3]{}, o_rough = 58.0f;
                    blend_subset_colors(true, true, land_elev_n, l_base, l_hi, l_rough, false);
                    blend_subset_colors(true, false, ocean_elev_n, o_base, o_hi, o_rough, true);
                    for (int c = 0; c < 3; ++c) {
                        base_rgb[c] = lerpf_01_fb(o_base[c], l_base[c], land_alpha);
                        hi_rgb[c]   = lerpf_01_fb(o_hi[c],   l_hi[c],   land_alpha);
                    }
                    rough_val = lerpf_01_fb(o_rough, l_rough, land_alpha);
                }
            } else {
                const float elev_n = clamp01f_01_fb(0.5f + 0.5f * (rel_elev / relief_div));
                blend_subset_colors(false, true, elev_n, base_rgb, hi_rgb, rough_val, false);
            }

            // Phase 1 AO + organic micro-grain
            const float slope_norm = clamp01f_01_fb(slope_geo * 0.001f);
            const float ao_factor  = 1.0f - slope_norm * slope_dark;
            const float grain      = (0.6f * n_detail + 0.4f * n_fine) * grain_amp;
            float rgb[3]{
                base_rgb[0] * ao_factor + grain,
                base_rgb[1] * ao_factor + grain,
                base_rgb[2] * ao_factor + grain
            };

            // Phase 2 continuous Phong macro normal + analytical 4K micro-relief normal perturbation
            const float micro_mask = (cfg.flag_enable_beer_lambert_ocean != 0U)
                                         ? (0.12f + 0.88f * land_alpha)
                                         : 1.0f;
            const float micro_gain = micro_str * (0.28f + 0.72f * clamp01f_01_fb(slope_geo * 0.0018f)) * micro_mask;
            // Remember image Y runs opposite world +Y (gy_img = south minus north)
            const float micro_dx = (5.2f * 0.55f * mdx1 + 14.5f * 0.45f * mdx2) * aspect_xy * 0.045f * micro_gain;
            const float micro_dy = -(5.2f * 0.55f * mdy1 + 14.5f * 0.45f * mdy2) * 0.045f * micro_gain;

            float nx = -(gx_geo + micro_dx);
            float ny = -(gy_geo + micro_dy);
            float nz = 1.0f;
            const float inv_n = 1.0f / std::sqrt(nx * nx + ny * ny + nz * nz);
            nx *= inv_n;
            ny *= inv_n;
            nz *= inv_n;

            const float ndotl     = nx * lx + ny * ly + nz * lz;
            const float micro_curv = (0.5f * n_detail + 0.5f * n_fine) * 0.14f * micro_gain;
            const float rel_light  = ((ndotl - lz) + lap_geo * 0.25f + micro_curv) * shade_str;

            if (rel_light >= 0.0f) {
                const float t = clamp01f_01_fb(rel_light * 1.45f);
                for (int c = 0; c < 3; ++c) {
                    rgb[c] = lerpf_01_fb(rgb[c], hi_rgb[c], t);
                }
            } else {
                const float t = clamp01f_01_fb(-rel_light * 1.55f);
                for (int c = 0; c < 3; ++c) {
                    rgb[c] = lerpf_01_fb(rgb[c], static_cast<float>(cfg.shadow_tint_rgb[c]), t);
                }
            }

            // Phase 3a: Bioclimatic tint
            const float dry_land_w = (cfg.flag_enable_beer_lambert_ocean != 0U)
                                         ? land_alpha
                                         : smoothstepf_01_fb(-20.0f, 10.0f, rel_elev);
            if (cfg.flag_enable_bioclimatic_tint != 0U && dry_land_w > 0.01f) {
                const float m_norm    = moist_geo * (1.0f / 255.0f);
                const float t_norm    = temp_geo  * (1.0f / 255.0f);
                const float lush_gain = m_norm * 0.14f * dry_land_w;
                rgb[1] = lerpf_01_fb(rgb[1], rgb[1] + 18.0f, lush_gain);
                const float arid_gain = clamp01f_01_fb((t_norm - m_norm) * 0.22f) * dry_land_w;
                rgb[0] = lerpf_01_fb(rgb[0], rgb[0] + 16.0f, arid_gain);
            }

            // Phase 3b: Sublimation highlights
            if (cfg.sublimation_boost_permille > 0U) {
                const float sub_mod = sub_geo + n_detail * 8.0f;
                const float sub_min = static_cast<float>(cfg.sublimation_min_u8);
                if (sub_mod > sub_min) {
                    const float s_den = std::max(1.0f, 255.0f - sub_min);
                    const float sub_t = clamp01f_01_fb(((sub_mod - sub_min) / s_den) * sub_scale);
                    for (int c = 0; c < 3; ++c) {
                        rgb[c] = lerpf_01_fb(rgb[c], static_cast<float>(cfg.sublimation_tint_rgb[c]), sub_t);
                    }
                    rough_val = lerpf_01_fb(rough_val, std::min(rough_val, 112.0f), sub_t);
                }
            }

            // Phase 3c: Volcanic glow
            if (cfg.flag_enable_volcanic_glow != 0U && cfg.volcanic_glow_permille > 0U) {
                const float volc_mod = volc_geo + n_fine * 6.0f;
                const float volc_min = static_cast<float>(cfg.volcanic_glow_min_u8);
                if (volc_mod > volc_min) {
                    const float v_den   = std::max(1.0f, 255.0f - volc_min);
                    const float v_ratio = (volc_mod - volc_min) / v_den;
                    const float volc_t  = clamp01f_01_fb(v_ratio * v_ratio * volc_scale);
                    for (int c = 0; c < 3; ++c) {
                        rgb[c] = lerpf_01_fb(rgb[c], static_cast<float>(cfg.volcanic_glow_rgb[c]), volc_t);
                    }
                    rough_val = lerpf_01_fb(rough_val, 96.0f, volc_t * 0.5f);
                }
            }

            // Phase 3d: Smooth anti-aliased Bezier vector river curves + wet bank tint
            float riv_cov  = 0.0f;
            float bank_cov = 0.0f;
            eval_river_coverage_01_fb(
                x_step, y_step, width, height, tri_geo, elevation_m, cache, cfg,
                aspect_xy, aa_riv, riv_cov, bank_cov
            );
            if (bank_cov > 0.001f || riv_cov > 0.001f) {
                const float mouth_fade = (cfg.flag_enable_beer_lambert_ocean != 0U)
                                             ? clamp01f_01_fb(land_alpha * 1.15f)
                                             : smoothstepf_01_fb(-40.0f, 10.0f, rel_elev);
                const float bank_mix = bank_cov * mouth_fade * 0.28f;
                if (bank_mix > 0.001f) {
                    for (int c = 0; c < 3; ++c) {
                        rgb[c] *= (1.0f - bank_mix * 0.45f);
                    }
                    rough_val = lerpf_01_fb(rough_val, static_cast<float>(cfg.river_roughness_u8) + 28.0f, bank_mix);
                }
                const float water_mix = riv_cov * mouth_fade * riv_blend;
                if (water_mix > 0.001f) {
                    for (int c = 0; c < 3; ++c) {
                        rgb[c] = lerpf_01_fb(rgb[c], static_cast<float>(cfg.river_tint_rgb[c]), water_mix);
                    }
                    rough_val = lerpf_01_fb(rough_val, static_cast<float>(cfg.river_roughness_u8), water_mix);
                    if (riv_cov * mouth_fade >= 0.35f) {
                        ++out_river_pixels;
                    }
                }
            }

            // Phase 4: Bit 7 flare radiation overlay
            float flare_w = 0.0f;
            for (int k = 0; k < 3; ++k) {
                if ((biome_id_array[tri_bio.idx[k]] & BIOME_FLARE_RADIATION_MASK) != 0U) {
                    flare_w += bw[k];
                }
            }
            if (flare_w > 0.02f) {
                const float f_mix = flare_w * 0.42f;
                for (int c = 0; c < 3; ++c) {
                    rgb[c] = lerpf_01_fb(rgb[c], static_cast<float>(cfg.flare_tint_rgb[c]), f_mix);
                }
                rough_val = lerpf_01_fb(rough_val, static_cast<float>(cfg.flare_roughness_u8), flare_w * 0.50f);
                if (flare_w >= 0.35f) {
                    ++out_flare_pixels;
                }
            }

            const size_t out_px = (py * tex_w + px) * CEL_TEX_RGBA_STRIDE;
            rgba[out_px + 0U] = clamp_u8_01_fb(static_cast<double>(rgb[0]));
            rgba[out_px + 1U] = clamp_u8_01_fb(static_cast<double>(rgb[1]));
            rgba[out_px + 2U] = clamp_u8_01_fb(static_cast<double>(rgb[2]));
            rgba[out_px + 3U] = clamp_u8_01_fb(static_cast<double>(rough_val));
        }
    }
}

// ----------------------------------------------------------------------------
// 機能ブロック エントリーポイント: 01_FB_celestial_texture_compositor
// ----------------------------------------------------------------------------

inline CelTexDiagCode execute_celestial_texture_compositor_01_fb(
    uint16_t width,
    uint16_t height,
    const int16_t* raw_elevation_m,
    const uint8_t* biome_id_array,
    const uint8_t* river_edge_mask_array,
    const CelestialPhysicalFieldViewST& field,
    const CelTexConfigSheetST& cfg,
    const CelTexBiomePaletteST& palette,
    std::vector<uint8_t>& inout_rgba_buffer,
    const char* webp_output_path,
    CelTexCompositeReportST* out_report = nullptr
) {
    CelTexCompositeReportST report{};

    auto finish_with = [&](CelTexDiagCode code) noexcept -> CelTexDiagCode {
        report.diag_code = static_cast<uint8_t>(code);
        if (out_report != nullptr) {
            *out_report = report;
        }
        return code;
    };

    // 1. ポインタ・盤面寸法・バッファ検証
    if (raw_elevation_m == nullptr || biome_id_array == nullptr ||
        field.temperature_u8 == nullptr || field.moisture_u8 == nullptr ||
        field.volcanic_u8 == nullptr || field.sublimation_u8 == nullptr ||
        field.slope_permille == nullptr ||
        webp_output_path == nullptr || webp_output_path[0] == '\0') {
        return finish_with(FAIL_CEL_TEX_NULL_PTR);
    }

    const uint64_t scale_u64 = static_cast<uint64_t>(cfg.tex_subpixel_scale);
    const uint64_t tex_w_u64 = static_cast<uint64_t>(width) * scale_u64;
    const uint64_t tex_h_u64 = static_cast<uint64_t>(height) * scale_u64;
    if (width == 0U || height == 0U || scale_u64 == 0ULL ||
        tex_w_u64 > CEL_TEX_MAX_VP8L_DIM || tex_h_u64 > CEL_TEX_MAX_VP8L_DIM) {
        return finish_with(FAIL_CEL_TEX_INVALID_DIMENSIONS);
    }

    const uint16_t tex_w = static_cast<uint16_t>(tex_w_u64);
    const uint16_t tex_h = static_cast<uint16_t>(tex_h_u64);
    report.width  = tex_w;
    report.height = tex_h;

    const size_t total_cells = static_cast<size_t>(width) * static_cast<size_t>(height);
    const size_t total_pixels = static_cast<size_t>(tex_w_u64 * tex_h_u64);
    report.pixel_count = static_cast<uint32_t>(total_pixels);

    if (static_cast<size_t>(field.total_cells) < total_cells) {
        return finish_with(FAIL_CEL_TEX_SOA_SIZE_MISMATCH);
    }

    const size_t required_rgba_bytes = total_pixels * CEL_TEX_RGBA_STRIDE;
    if (inout_rgba_buffer.empty()) {
        inout_rgba_buffer.resize(required_rgba_bytes, 0U);
    } else if (inout_rgba_buffer.size() < required_rgba_bytes) {
        return finish_with(FAIL_CEL_TEX_BUFFER_SIZE_MISMATCH);
    }

    // 2. 重層彩色 (scale == 1: 従来1:1パイプライン / scale > 1: 4Kサブセル精密合成)
    if (cfg.tex_subpixel_scale == 1U) {
        run_phase1_underpainting_01_fb(
            width, height, raw_elevation_m, biome_id_array, field, cfg, palette, inout_rgba_buffer
        );
        run_phase2_relief_shading_01_fb(
            width, height, raw_elevation_m, biome_id_array, cfg, palette, inout_rgba_buffer
        );
        run_phase3_climate_volcanic_river_overlays_01_fb(
            width, height, raw_elevation_m, river_edge_mask_array, field, cfg,
            inout_rgba_buffer, report.river_pixel_count
        );
        run_phase4_radiation_and_normalize_01_fb(
            total_cells, biome_id_array, cfg, inout_rgba_buffer, report.flare_pixel_count
        );
    } else {
        run_subpixel_composite_01_fb(
            width, height, raw_elevation_m, biome_id_array, river_edge_mask_array,
            field, cfg, palette, inout_rgba_buffer, report.river_pixel_count, report.flare_pixel_count
        );
    }

    // 3. ロスレスWebPエンコードおよび出力
    std::vector<uint8_t> webp_bytes;
    if (!encode_rgba_to_lossless_webp_01_fb(tex_w, tex_h, inout_rgba_buffer, webp_bytes)) {
        return finish_with(FAIL_CEL_TEX_ENCODE_ERROR);
    }

    const CelTexDiagCode write_rc = write_webp_bytes_to_disk_01_fb(webp_output_path, webp_bytes);
    if (write_rc != PASS_CEL_TEX_SUCCESS) {
        return finish_with(write_rc);
    }

    report.webp_bytes_written = static_cast<uint64_t>(webp_bytes.size());
    return finish_with(PASS_CEL_TEX_SUCCESS);
}

#endif // B_SYSTEM_FB_01_FB_CELESTIAL_TEXTURE_COMPOSITOR_HPP
