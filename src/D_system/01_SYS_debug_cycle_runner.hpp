// Copyright (C) 2026 TT-taste. All rights reserved.

#ifndef D_SYSTEM_01_SYS_DEBUG_CYCLE_RUNNER_HPP
#define D_SYSTEM_01_SYS_DEBUG_CYCLE_RUNNER_HPP

// ============================================================================
// D_system デバッグ・サイクル検証統括システムヘッダー: 01_SYS_debug_cycle_runner
// 責務:
//   - 既存システム (ST / A_system / B_system / C_system / L00 / main.cpp) を
//     一切改変せず、読み取り専用クライアントとして再利用・直列駆動する
//   - サイクルごとのフォルダ乱立を廃止し、単一固定フォルダ (既定: latest_eval/) へ
//     クリーン上書き出力する
//   - デバッグ用バイパス (--no-glb / --no-closeup / --only-physics / --no-eval) 制御
//   - 実3Dモデルに基づく定量指標レポート (eval_3d_metrics.txt) 及び
//     多角3D診断画像群 (eval/eval_3d_*.png) の自動生成
//   - 天体ID = 0 指定時の全16天体 (ID 1..16) 連続サイクル実行と進捗・結果サマリー出力
// ============================================================================

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include "../ST/00_PUB_celestial_physics.hpp"
#include "../ST/01_PUB_celestial_biome.hpp"
#include "../ST/02_PUB_blender_pipeline.hpp"
#include "../ST/03_PUB_pipe.hpp"
#include "../ST/04_PUB_output_geometry.hpp"
#include "../ST/05_PUB_lod_pipeline.hpp"
#include "../(FB_S01_L00)_celestial_io_input.hpp"
#include "../A_system/(ASYS_S03_P01)_celestial_pipeline.hpp"
#include "../B_system/01_SYS_output_runner.hpp"
#include "../C_system/01_SYS_process_runner.hpp"
#include "../E_system/01_SYS_lod_runner.hpp"
#include "03_FB_3d_eval_render_passes.hpp"

// ----------------------------------------------------------------------------
// 1. 全16天体 メタデータカタログ (アーカイブフォルダ命名兼用)
// ----------------------------------------------------------------------------

struct DebugCelestialCatalogEntryST {
    uint8_t     type_id;
    const char* dir_name;
    const char* display_name;
    const char* desc;
};

inline constexpr DebugCelestialCatalogEntryST D_SYS_CELESTIAL_CATALOG[16] = {
    {  1, "Terran",           "Terran",           "温暖生命圏 (地球型 [ID 01-13]: 海洋3相, 森林, 砂漠, 造山帯高山, 極地氷床/海氷)" },
    {  2, "Hycean",           "Hycean",           "全球海洋圏 (ハイセアン型 [ID 14-20]: 虚無超深海, 海山プラトー, カルデラ礁湖, Ice VII露頭)" },
    {  3, "Europa",           "Europa",           "潮汐破砕・内部海氷殻圏 (エウロパ型 [ID 21-27]: リネア亀裂, 露出内部海, 蒸気プルーム, カオス氷原)" },
    {  4, "Titan",            "Titan",            "炭化水素流体圏 (タイタン型 [ID 28-34]: 液体メタン海, 樹状河川網, 迷路カルスト, ソリン砂丘)" },
    {  5, "Pluto",            "Pluto",            "極低温揮発性氷圏 (冥王星型 [ID 35-41]: 窒素氷対流平原, ペニテンテス尖塔, クトゥルフ暗色台地)" },
    {  6, "Rogue",            "Rogue",            "星間孤立・暗黒地熱圏 (自由浮遊惑星型 [ID 42-48]: 暗黒深海, 発光バイオリーフ, 巨大菌糸マウンド)" },
    {  7, "Martian",          "Martian",          "寒冷乾燥・酸化鉄圏 (火星型 [ID 49-56]: 酸化鉄砂丘, マリネリス地溝, 枯渇水路, H2O/CO2極冠)" },
    {  8, "Mercurian",        "Mercurian",        "不毛岩石・無大気衝突圏 (月・水星型 [ID 57-63]: レゴリス平原, 光条環山, スラスト断崖, 昇華ホロウ)" },
    {  9, "Super-Mercurian",  "Super-Mercurian",  "超高密度・露出金属核圏 (スーパー・マーキュリー型 [ID 64-70]: 純鉄ニッケル基盤, 金属メガクリフ)" },
    { 10, "Lava",             "Lava",             "超高温溶融マグマ圏 (溶岩惑星型 [ID 71-77]: 珪酸塩マグマ海, 溶岩岸, 黒曜石平原, 溶岩瀑布)" },
    { 11, "Venusian",         "Venusian",         "暴走温室・超高圧酸性圏 (金星型 [ID 78-84]: テセラ高地, コロナ環, パンケーキドーム, 重金属蒸着峰)" },
    { 12, "Carbon",           "Carbon",           "炭素過剰・還元鉱物圏 (炭素惑星型 [ID 85-91]: グラファイト平原, 炭化ケイ素鋭峰, ピッチタール海)" },
    { 13, "Jovian",           "Jovian",           "巨大ガス惑星圏 (木星型 [ID 94-101]: アンモニア白雲ゾーン, 褐色ベルト, 大赤斑, 極域多重サイクロン)" },
    { 14, "Ultra-Hot_Jovian", "Ultra-Hot Jovian", "超高温木星圏 (超高温木星型 [ID 102-109]: 熱解離水素雲海, TiO逆転層, 液体鉄降雨, ロッシュ散逸)" },
    { 15, "Uranian",          "Uranian",          "巨大氷惑星圏 (海王星・天王星型 [ID 110-117]: メタン煙霧ベール, 大暗斑, 逆行ジェット, ダイヤ降雨)" },
    { 16, "Chthonian",        "Chthonian",        "大気散逸・蒸発コア圏 (クトニア型 [ID 118-125]: 超臨界流体界面, 露出金属核, 熱氷尾根, 反恒星ノズル)" }
};

inline const DebugCelestialCatalogEntryST* dsys_find_celestial_meta(uint8_t type_id) noexcept {
    if (type_id < 1U || type_id > 16U) {
        return nullptr;
    }
    return &D_SYS_CELESTIAL_CATALOG[type_id - 1U];
}

// ----------------------------------------------------------------------------
// 2. デバッグ要求・バイパス設定・実行結果構造体
// ----------------------------------------------------------------------------

struct DebugBypassFlagsST {
    bool no_glb       = false; // --no-glb: GLB エクスポートのみスキップ
    bool no_closeup   = false; // --no-closeup: クローズアップレンダリングをスキップ
    bool only_physics = false; // --only-physics: C_system (Blender) 自体をスキップ
    bool no_eval      = false; // --no-eval: 3D評価情報画像＆定量指標生成をスキップ
};

struct DebugCycleRequestST {
    const char*        archive_base_dir    = "output/World_Map_Tool_output/latest_eval";
    const char*        output_dir_override = nullptr; // --out-dir またはバッチサブフォルダ指定
    const char*        temp_script_path    = "scratch/debug_build_terrain.py";
    uint32_t           seed                = 0U;
    uint16_t           map_width           = 0U;   // 0指定時は L00/scale 既定解像度
    uint16_t           map_height          = 0U;
    uint16_t           tex_scale           = 0U;   // 0指定時は L00 標準値 (12)
    uint16_t           lod_max_tex         = 0U;   // 0指定時は L00 規定値 (2048px)
    float              planet_scale        = 0.0f; // >0 で planet_scale 明示上書き
    float              lod_alpha           = 0.0f; // >0 で E_system 累乗則指数 alpha 上書き
    float              lod_width           = 0.0f; // >0 で E_system 目標地球幅 U0 上書き
    uint8_t            celestial_type      = 1U;   // 1..16 (バッチ駆動は別関数で実施)
    uint8_t            exotic_flag         = 0U;   // 0 or 1
    bool               has_seed_override   = false;
    bool               run_lod             = false; // --lod: C_system後に E_system 軽量LOD実行
    bool               lod_preview         = false; // --lod-preview: LOD後プレビューPNG出力
    bool               no_draco            = false; // --no-draco: Draco圧縮無効化
    DebugBypassFlagsST bypass{};
};

struct DebugCycleRunResultST {
    std::string archive_dir_path;
    std::string seed_info_path;
    std::string status_label;
    uint64_t    a_elapsed_ms       = 0ULL;
    uint64_t    b_elapsed_ms       = 0ULL;
    uint64_t    c_elapsed_ms       = 0ULL;
    uint64_t    e_elapsed_ms       = 0ULL;
    uint64_t    total_elapsed_ms   = 0ULL;
    uint64_t    webp_bytes         = 0ULL;
    uint32_t    river_px           = 0U;
    uint32_t    flare_px           = 0U;
    uint32_t    resolved_seed      = 0U;
    uint16_t    resolved_w         = 0U;
    uint16_t    resolved_h         = 0U;
    uint16_t    resolved_tex_scale = 0U;
    uint16_t    resolved_tex_w     = 0U;
    uint16_t    resolved_tex_h     = 0U;
    uint8_t     celestial_type     = 0U;
    uint8_t     exotic_flag        = 0U;
    int         exit_code          = 0;
    LodMetricsReportST lod_metrics{};
    bool               ran_lod     = false;
};

// ----------------------------------------------------------------------------
// 3. 内部ユーティリティ (パス正規化・アーカイブ命名・シード情報保存)
// ----------------------------------------------------------------------------

inline std::string dsys_to_forward_slashes(std::string s) {
    std::replace(s.begin(), s.end(), '\\', '/');
    return s;
}

inline uint64_t dsys_elapsed_ms_since(const std::chrono::steady_clock::time_point& t0) noexcept {
    const auto dt = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0
    ).count();
    return (dt > 0) ? static_cast<uint64_t>(dt) : 0ULL;
}

inline std::string dsys_format_batch_celestial_folder_name(
    uint8_t type_id,
    const char* dir_name
) {
    char buf[96]{};
    std::snprintf(
        buf,
        sizeof(buf),
        "%02u_%s",
        static_cast<unsigned>(type_id),
        (dir_name != nullptr) ? dir_name : "Unknown"
    );
    return std::string(buf);
}

inline bool dsys_prepare_clean_output_dir(
    const char* target_dir,
    bool create_eval_dir,
    std::string& out_clean_dir,
    std::error_code& out_ec
) {
    out_ec.clear();
    if (target_dir == nullptr || target_dir[0] == '\0') {
        return false;
    }

    const std::filesystem::path target_p(target_dir);
    if (std::filesystem::exists(target_p, out_ec)) {
        std::error_code perm_ec;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(
                 target_p,
                 std::filesystem::directory_options::skip_permission_denied,
                 perm_ec)) {
            std::filesystem::permissions(
                entry.path(),
                std::filesystem::perms::owner_write,
                std::filesystem::perm_options::add,
                perm_ec
            );
        }
        std::filesystem::permissions(
            target_p,
            std::filesystem::perms::owner_write,
            std::filesystem::perm_options::add,
            perm_ec
        );
        if (std::filesystem::is_directory(target_p, out_ec)) {
            for (const auto& child : std::filesystem::directory_iterator(target_p, out_ec)) {
                if (out_ec) {
                    return false;
                }
                std::filesystem::remove_all(child.path(), out_ec);
                if (out_ec) {
                    return false;
                }
            }
        } else {
            std::filesystem::remove_all(target_p, out_ec);
        }
        if (out_ec) {
            return false;
        }
    }
    if (out_ec) {
        return false;
    }

    if (!std::filesystem::create_directories(target_p, out_ec) && out_ec) {
        return false;
    }
    if (!std::filesystem::create_directories(target_p / "bin", out_ec) && out_ec) {
        return false;
    }
    if (create_eval_dir) {
        if (!std::filesystem::create_directories(target_p / "eval", out_ec) && out_ec) {
            return false;
        }
    }

    out_clean_dir = dsys_to_forward_slashes(target_p.lexically_normal().string());
    while (!out_clean_dir.empty() && out_clean_dir.back() == '/') {
        out_clean_dir.pop_back();
    }
    return !out_clean_dir.empty();
}

inline bool dsys_write_seed_info_file(
    const DebugCycleRequestST& req,
    const CelestialPipelineBridgeST& bridge,
    const DebugCelestialCatalogEntryST& meta,
    const DebugCycleRunResultST& res,
    bool ran_c_system
) {
    if (res.seed_info_path.empty()) {
        return false;
    }

    std::ofstream ofs(res.seed_info_path, std::ios::out | std::ios::trunc);
    if (!ofs.is_open()) {
        return false;
    }

    char hex_seed[16]{};
    std::snprintf(hex_seed, sizeof(hex_seed), "0x%08X", static_cast<unsigned>(res.resolved_seed));

    const uint32_t tex_w = (res.resolved_tex_w > 0U)
                               ? static_cast<uint32_t>(res.resolved_tex_w)
                               : static_cast<uint32_t>(res.resolved_w) * static_cast<uint32_t>(res.resolved_tex_scale);
    const uint32_t tex_h = (res.resolved_tex_h > 0U)
                               ? static_cast<uint32_t>(res.resolved_tex_h)
                               : static_cast<uint32_t>(res.resolved_h) * static_cast<uint32_t>(res.resolved_tex_scale);
    const bool ran_eval = ran_c_system && !req.bypass.no_eval;

    ofs << "================================================================================\n";
    ofs << " World_Map_Tool デバッグ検証アーカイブ情報 (seed_info.txt)\n";
    ofs << "================================================================================\n";
    ofs << "Status            : " << res.status_label << " (exit_code=" << res.exit_code << ")\n";
    ofs << "Celestial ID      : " << static_cast<unsigned>(res.celestial_type) << "\n";
    ofs << "Celestial Name    : " << meta.display_name << "\n";
    ofs << "Description       : " << meta.desc << "\n";
    ofs << "Seed              : " << hex_seed << " (" << res.resolved_seed << ")\n";
    ofs << "Exotic Singularity: " << static_cast<unsigned>(res.exotic_flag) << "\n";
    ofs << "Grid Resolution   : " << res.resolved_w << " x " << res.resolved_h
        << " (" << bridge.total_cell_count << " cells, flat-top row-stagger 148x125.8km, 222x62.9km pitch)\n";
    ofs << "Texture Scale     : x" << res.resolved_tex_scale
        << " (" << tex_w << " x " << tex_h << ")\n";
    ofs << "Planet Scale      : " << bridge.planet_scale << "\n";
    ofs << "\n[Bypass Options]\n";
    ofs << "--no-glb          : " << (req.bypass.no_glb ? "ON (GLB skipped)" : "OFF") << "\n";
    ofs << "--no-closeup      : " << (req.bypass.no_closeup ? "ON (closeup PNG skipped)" : "OFF") << "\n";
    ofs << "--only-physics    : " << (req.bypass.only_physics ? "ON (C_system Blender skipped)" : "OFF") << "\n";
    ofs << "--no-eval         : " << (req.bypass.no_eval ? "ON (3D eval passes skipped)" : "OFF") << "\n";
    ofs << "--out-dir         : " << res.archive_dir_path << " (single-dir overwrite)\n";
    ofs << "\n[Elapsed Time (ms)]\n";
    ofs << "Total             : " << res.total_elapsed_ms << " ms\n";
    ofs << "A_system (Physics): " << res.a_elapsed_ms << " ms\n";
    ofs << "B_system (Out/Tex): " << res.b_elapsed_ms << " ms (WebP=" << res.webp_bytes
        << " bytes, RiverPx=" << res.river_px << ", FlarePx=" << res.flare_px << ")\n";
    ofs << "C_system+Eval     : " << (ran_c_system ? std::to_string(res.c_elapsed_ms) + " ms" : "SKIPPED") << "\n";
    ofs << "E_system (LOD)    : " << (res.ran_lod ? std::to_string(res.e_elapsed_ms) + " ms" : "SKIPPED") << "\n";
    ofs << "\n[Output Directory & Artifacts]\n";
    ofs << "Output Dir        : " << res.archive_dir_path << "\n";
    ofs << "- bin/hex_grid_coords.bin\n";
    ofs << "- bin/planet_coords.bin\n";
    ofs << "- bin/planet_biome_master.bin\n";
    ofs << "- bin/planet_river_edges.bin\n";
    ofs << "- planet_texture.webp\n";
    if (ran_c_system) {
        ofs << "- planet_diorama_preview.png\n";
        if (!req.bypass.no_closeup) {
            ofs << "- planet_diorama_closeup.png\n";
        }
        if (!req.bypass.no_glb) {
            ofs << "- planet_diorama.glb\n";
        }
        if (res.ran_lod) {
            ofs << "- planet_diorama_lod.glb\n";
            ofs << "- planet_texture_lod.webp\n";
            ofs << "- lod_metrics.txt\n";
            if (req.lod_preview) {
                ofs << "- planet_diorama_lod_preview.png\n";
                if (!req.bypass.no_closeup) {
                    ofs << "- planet_diorama_lod_closeup.png\n";
                }
            }
        }
        if (ran_eval) {
            ofs << "- eval_3d_metrics.txt\n";
            ofs << "- eval/eval_3d_heightmap_ortho.png\n";
            ofs << "- eval/eval_3d_biome_ortho.png\n";
            ofs << "- eval/eval_3d_slope_ortho.png\n";
            ofs << "- eval/eval_3d_hydrology_ortho.png\n";
            ofs << "- eval/eval_3d_clay_overview.png\n";
            ofs << "- eval/eval_3d_shaded_ortho.png\n";
            ofs << "- eval/eval_3d_surface_zoom.png\n";
            ofs << "- eval/eval_3d_islands_overview.png\n";
            if (!req.bypass.no_closeup) {
                ofs << "- eval/eval_3d_heightmap_closeup.png\n";
                ofs << "- eval/eval_3d_biome_closeup.png\n";
                ofs << "- eval/eval_3d_slope_closeup.png\n";
                ofs << "- eval/eval_3d_hydrology_closeup.png\n";
                ofs << "- eval/eval_3d_clay_closeup.png\n";
                ofs << "- eval/eval_3d_hoi4_tactical_view.png\n";
                ofs << "- eval/eval_3d_sun_nw.png\n";
                ofs << "- eval/eval_3d_sun_se.png\n";
                ofs << "- eval/eval_3d_coast_mountain_low.png\n";
                ofs << "- eval/eval_3d_polar_edge_check.png\n";
            }
        }
    }
    ofs << "\n[Reproduction Commands]\n";
    ofs << "Debug_Cycle_Tool  : .\\Debug_Cycle_Tool.exe "
        << static_cast<unsigned>(res.celestial_type) << " "
        << hex_seed << " "
        << static_cast<unsigned>(res.exotic_flag) << " "
        << res.resolved_w << " "
        << res.resolved_h << " "
        << res.resolved_tex_scale;
    if (req.bypass.no_glb)       ofs << " --no-glb";
    if (req.bypass.no_closeup)   ofs << " --no-closeup";
    if (req.bypass.only_physics) ofs << " --only-physics";
    if (req.bypass.no_eval)      ofs << " --no-eval";
    ofs << "\n";
    ofs << "World_Map_Tool    : .\\World_Map_Tool.exe "
        << static_cast<unsigned>(res.celestial_type) << " "
        << hex_seed << " "
        << static_cast<unsigned>(res.exotic_flag) << " "
        << res.resolved_w << " "
        << res.resolved_h << " "
        << res.resolved_tex_scale << "\n";
    ofs << "================================================================================\n";
    ofs.flush();
    return ofs.good();
}

// ----------------------------------------------------------------------------
// Blender (本番 C_system 01_FB..04_FB) + 実3Dモデル評価スイート 一括プロセス実行ヘルパー
// ----------------------------------------------------------------------------

inline BlenderPipelineDiagCode dsys_execute_blender_with_3d_eval(
    BlenderPipelineConfigST& cfg,
    const ProcessRunnerConfigST& runner_cfg,
    const Eval3DRenderConfigST& eval_cfg,
    bool run_eval
) {
    cfg.flag_handshake_verified = 0U;
    cfg.handshake_stage         = static_cast<uint8_t>(BLD_STAGE_NONE);
    cfg.exit_code               = 0U;
    cfg.exec_elapsed_time_ms    = 0U;

    auto fail_with = [&](BlenderPipelineDiagCode code, uint16_t exit_code_override = 0U) noexcept -> BlenderPipelineDiagCode {
        if (exit_code_override != 0U) {
            cfg.exit_code = exit_code_override;
        }
        cfg.pipeline_diag_code = static_cast<uint8_t>(code);
        return code;
    };

    if (!c_sys_has_nonempty_file_01_sys(runner_cfg.blender_bin_path)) {
        return fail_with(FAIL_BLD_BINARY_NOT_FOUND, C_SYS_EXIT_CODE_BIN_MISSING);
    }
    if (cfg.map_width == 0U || cfg.map_height == 0U ||
        !c_sys_is_valid_c_path_01_sys(runner_cfg.temp_script_path)) {
        return fail_with(FAIL_BLD_TERRAIN_SCRIPT_GEN_ERROR);
    }
    if (!c_sys_has_nonempty_file_01_sys(runner_cfg.mesh_paths.hex_grid_coords_bin_path) ||
        !c_sys_has_nonempty_file_01_sys(runner_cfg.disp_cfg.coords_bin_path) ||
        !c_sys_has_nonempty_file_01_sys(runner_cfg.mat_cfg.webp_texture_path)) {
        return fail_with(FAIL_BLD_INPUT_ASSET_MISSING, C_SYS_EXIT_CODE_ASSET_MISSING);
    }
    if (run_eval &&
        (!c_sys_has_nonempty_file_01_sys(eval_cfg.biome_bin_path) ||
         !c_sys_has_nonempty_file_01_sys(eval_cfg.coords_bin_path))) {
        return fail_with(FAIL_BLD_INPUT_ASSET_MISSING, C_SYS_EXIT_CODE_ASSET_MISSING);
    }
    if (!c_sys_has_nonempty_file_01_sys(runner_cfg.mesh_paths.hex_unit_glb_path)) {
        return fail_with(FAIL_BLD_BINARY_NOT_FOUND, C_SYS_EXIT_CODE_BIN_MISSING);
    }

    cfg.handshake_stage = static_cast<uint8_t>(BLD_STAGE_ASSETS_VALIDATED);

    std::string py_script;
    py_script.reserve(49152U);
    py_script += "# ============================================================================\n";
    py_script += "# [D_SYS][01_SYS] Production C_system + Real 3D Model Evaluation Script\n";
    py_script += "# ============================================================================\n";
    py_script += "import sys\n";
    py_script += "import bpy\n";
    py_script += "try:\n";
    py_script += "    bpy.context.preferences.view.show_splash = False\n";
    py_script += "except Exception:\n";
    py_script += "    pass\n\n";

    BlenderPipelineDiagCode rc = append_mesh_builder_script_01_fb(
        py_script, cfg, runner_cfg.mesh_paths, runner_cfg.mesh_geom
    );
    if (rc != PASS_BLD_PIPELINE_SUCCESS) return fail_with(rc);

    py_script.push_back('\n');
    rc = append_elevation_displace_script_02_fb(py_script, cfg, runner_cfg.disp_cfg);
    if (rc != PASS_BLD_PIPELINE_SUCCESS) return fail_with(rc);

    py_script.push_back('\n');
    rc = append_material_texture_script_03_fb(py_script, cfg, runner_cfg.mat_cfg);
    if (rc != PASS_BLD_PIPELINE_SUCCESS) return fail_with(rc);

    py_script.push_back('\n');
    DioramaExportConfigST synced_dio_cfg = runner_cfg.dio_cfg;
    synced_dio_cfg.ocean_z_scale_multiplier = runner_cfg.disp_cfg.z_scale_multiplier;
    rc = append_diorama_export_script_04_fb(py_script, cfg, synced_dio_cfg);
    if (rc != PASS_BLD_PIPELINE_SUCCESS) return fail_with(rc);

    if (run_eval) {
        py_script.push_back('\n');
        rc = append_3d_eval_passes_script_d03_fb(py_script, cfg, eval_cfg);
        if (rc != PASS_BLD_PIPELINE_SUCCESS) return fail_with(rc);
    }

    if (cfg.flag_keep_blender_open == 0U) {
        py_script += "\n# [D_SYS][01_SYS] Headless clean shutdown\n";
        py_script += "bpy.ops.wm.quit_blender()\n";
        py_script += "sys.exit(0)\n";
    }

    if (!c_sys_write_script_file_01_sys(runner_cfg.temp_script_path, py_script)) {
        return fail_with(FAIL_BLD_TERRAIN_SCRIPT_GEN_ERROR);
    }

    cfg.handshake_stage = static_cast<uint8_t>(BLD_STAGE_SCRIPT_EMITTED);

    const std::string abs_bin    = c_sys_normalize_exec_path_01_sys(runner_cfg.blender_bin_path);
    const std::string abs_script = c_sys_normalize_exec_path_01_sys(runner_cfg.temp_script_path);
    const char*       mode_arg   = (cfg.flag_keep_blender_open == 0U) ? " -b" : "";

#ifdef _WIN32
    const std::string cmd =
        "\"\"" + abs_bin + "\"" + mode_arg + " --python-exit-code 1 --python \"" + abs_script + "\"\"";
#else
    const std::string cmd =
        "\"" + abs_bin + "\"" + mode_arg + " --python-exit-code 1 --python \"" + abs_script + "\"";
#endif

    const auto t_start = std::chrono::steady_clock::now();
    const int  raw_ret = std::system(cmd.c_str());
    const auto t_end   = std::chrono::steady_clock::now();

    const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(t_end - t_start).count();
    if (elapsed_ms <= 0) {
        cfg.exec_elapsed_time_ms = 0U;
    } else if (elapsed_ms >= static_cast<decltype(elapsed_ms)>(std::numeric_limits<uint32_t>::max())) {
        cfg.exec_elapsed_time_ms = std::numeric_limits<uint32_t>::max();
    } else {
        cfg.exec_elapsed_time_ms = static_cast<uint32_t>(elapsed_ms);
    }

    cfg.exit_code       = static_cast<uint16_t>(raw_ret);
    cfg.handshake_stage = static_cast<uint8_t>(BLD_STAGE_PROCESS_FINISHED);

    if (raw_ret != 0) {
        return fail_with(FAIL_BLD_PROCESS_CRASH);
    }
    if (cfg.flag_keep_blender_open == 0U &&
        cfg.timeout_limit_ms > 0U &&
        cfg.exec_elapsed_time_ms > cfg.timeout_limit_ms) {
        return fail_with(FAIL_BLD_TIMEOUT_EXCEEDED);
    }

    if (cfg.flag_export_verification_images != 0U) {
        if (!c_sys_has_nonempty_file_01_sys(runner_cfg.dio_cfg.verification_png_path)) {
            return fail_with(FAIL_BLD_OUTPUT_VERIFY_ERROR);
        }
    }
    if (cfg.flag_export_final_glb != 0U) {
        if (!c_sys_has_nonempty_file_01_sys(runner_cfg.dio_cfg.final_glb_path)) {
            return fail_with(FAIL_BLD_OUTPUT_VERIFY_ERROR);
        }
    }

    if (run_eval) {
        const std::string eval_dir_str(eval_cfg.eval_dir_path);
        if (!c_sys_has_nonempty_file_01_sys(eval_cfg.metrics_txt_path) ||
            !c_sys_has_nonempty_file_01_sys((eval_dir_str + "/eval_3d_heightmap_ortho.png").c_str()) ||
            !c_sys_has_nonempty_file_01_sys((eval_dir_str + "/eval_3d_biome_ortho.png").c_str()) ||
            !c_sys_has_nonempty_file_01_sys((eval_dir_str + "/eval_3d_slope_ortho.png").c_str()) ||
            !c_sys_has_nonempty_file_01_sys((eval_dir_str + "/eval_3d_hydrology_ortho.png").c_str()) ||
            !c_sys_has_nonempty_file_01_sys((eval_dir_str + "/eval_3d_clay_overview.png").c_str()) ||
            !c_sys_has_nonempty_file_01_sys((eval_dir_str + "/eval_3d_shaded_ortho.png").c_str()) ||
            !c_sys_has_nonempty_file_01_sys((eval_dir_str + "/eval_3d_surface_zoom.png").c_str()) ||
            !c_sys_has_nonempty_file_01_sys((eval_dir_str + "/eval_3d_islands_overview.png").c_str())) {
            return fail_with(FAIL_BLD_OUTPUT_VERIFY_ERROR);
        }
        if (eval_cfg.flag_enable_closeup != 0U) {
            if (!c_sys_has_nonempty_file_01_sys((eval_dir_str + "/eval_3d_heightmap_closeup.png").c_str()) ||
                !c_sys_has_nonempty_file_01_sys((eval_dir_str + "/eval_3d_biome_closeup.png").c_str()) ||
                !c_sys_has_nonempty_file_01_sys((eval_dir_str + "/eval_3d_slope_closeup.png").c_str()) ||
                !c_sys_has_nonempty_file_01_sys((eval_dir_str + "/eval_3d_hydrology_closeup.png").c_str()) ||
                !c_sys_has_nonempty_file_01_sys((eval_dir_str + "/eval_3d_clay_closeup.png").c_str()) ||
                !c_sys_has_nonempty_file_01_sys((eval_dir_str + "/eval_3d_hoi4_tactical_view.png").c_str()) ||
                !c_sys_has_nonempty_file_01_sys((eval_dir_str + "/eval_3d_sun_nw.png").c_str()) ||
                !c_sys_has_nonempty_file_01_sys((eval_dir_str + "/eval_3d_sun_se.png").c_str()) ||
                !c_sys_has_nonempty_file_01_sys((eval_dir_str + "/eval_3d_coast_mountain_low.png").c_str()) ||
                !c_sys_has_nonempty_file_01_sys((eval_dir_str + "/eval_3d_polar_edge_check.png").c_str())) {
                return fail_with(FAIL_BLD_OUTPUT_VERIFY_ERROR);
            }
        }
    }

    cfg.flag_handshake_verified = 1U;
    cfg.handshake_stage         = static_cast<uint8_t>(BLD_STAGE_OUTPUT_VERIFIED);
    cfg.pipeline_diag_code      = static_cast<uint8_t>(PASS_BLD_PIPELINE_SUCCESS);
    return PASS_BLD_PIPELINE_SUCCESS;
}

// ----------------------------------------------------------------------------
// 4. 単一天体 デバッグサイクル実行 (直接パス差し替え + バイパス制御)
// ----------------------------------------------------------------------------

inline int run_single_debug_cycle_01_sys(
    const DebugCycleRequestST& req,
    DebugCycleRunResultST& out_res
) {
    const auto t_total_start = std::chrono::steady_clock::now();
    out_res = DebugCycleRunResultST{};
    out_res.celestial_type = req.celestial_type;
    out_res.exotic_flag    = (req.exotic_flag != 0U) ? 1U : 0U;

    const DebugCelestialCatalogEntryST* meta = dsys_find_celestial_meta(req.celestial_type);
    if (meta == nullptr) {
        std::fprintf(stderr, "[DebugCycle] エラー: 天体IDは 1 〜 16 の範囲で指定してください。(入力値: %u)\n",
                     static_cast<unsigned>(req.celestial_type));
        out_res.status_label = "INVALID_CELESTIAL_TYPE";
        out_res.exit_code    = 1;
        return 1;
    }

    // 1. ブリッジ初期化 ＋ CLI 引数上書き
    CelestialPipelineBridgeST bridge{};
    init_pipeline_bridge_input_fb(bridge);
    bridge.celestial_type                 = req.celestial_type;
    bridge.planet_scale                   = (req.planet_scale > 0.0f)
                                                ? req.planet_scale
                                                : get_default_planet_scale_for_celestial_l00_fb(bridge.celestial_type);
    bridge.flag_enable_exotic_singularity = out_res.exotic_flag;
    if (req.has_seed_override) {
        bridge.planet_seed = req.seed;
    }
    if (req.map_width > 0U) {
        bridge.map_width = req.map_width;
    }
    if (req.map_height > 0U) {
        bridge.map_height = req.map_height;
    }
    if (bridge.map_width == 0U || bridge.map_height == 0U) {
        const uint16_t scaled_n = compute_planet_grid_dim_st04(bridge.planet_scale);
        if (bridge.map_width == 0U)  bridge.map_width  = scaled_n;
        if (bridge.map_height == 0U) bridge.map_height = scaled_n;
    }
    bridge.total_cell_count =
        static_cast<uint32_t>(bridge.map_width) * static_cast<uint32_t>(bridge.map_height);
    if (bridge.total_cell_count > 200000U) {
        bridge.timeout_limit_ms = 900000U;
    }

    out_res.resolved_seed = bridge.planet_seed;
    out_res.resolved_w    = bridge.map_width;
    out_res.resolved_h    = bridge.map_height;

    // 2. B_system 入力構造体からテクスチャ倍率を取得・検証 (odd-q テクセル解像度を算出)
    RawBinHexGeometryST      hex_geom{};
    CelTexConfigSheetST      tex_cfg{};
    CelestialIoOutputSheetST io_sheet{};
    init_b_system_output_input_fb(bridge.celestial_type, hex_geom, tex_cfg, io_sheet);
    tex_cfg.tex_subpixel_scale = (req.tex_scale > 0U) ? req.tex_scale : 12U;

    uint16_t tex_w = 0U;
    uint16_t tex_h = 0U;
    if (!bsys_resolve_output_tex_dims_01_sys(
            bridge.map_width, bridge.map_height, bridge.celestial_type, tex_cfg.tex_subpixel_scale, tex_w, tex_h)) {
        const uint64_t raw_tw =
            static_cast<uint64_t>(bridge.map_width) * static_cast<uint64_t>(tex_cfg.tex_subpixel_scale);
        std::fprintf(stderr, "[DebugCycle] エラー: テクスチャ幅 (%llu px) が VP8L 上限 (%u) 範囲外です。\n",
                     static_cast<unsigned long long>(raw_tw),
                     static_cast<unsigned>(CEL_TEX_MAX_VP8L_DIM));
        out_res.status_label = "INVALID_TEXTURE_DIMENSIONS";
        out_res.exit_code    = static_cast<int>(FAIL_BSYS_OUT_INVALID_DIMENSIONS);
        return out_res.exit_code;
    }
    out_res.resolved_tex_scale = tex_cfg.tex_subpixel_scale;
    out_res.resolved_tex_w = tex_w;
    out_res.resolved_tex_h = tex_h;

    const uint64_t tex_w_u64 = static_cast<uint64_t>(tex_w);
    const uint64_t tex_h_u64 = static_cast<uint64_t>(tex_h);

    // 3. 単一固定フォルダのクリーン準備 (毎回上書き、連番フォルダ非作成)
    const char* target_dir =
        (req.output_dir_override != nullptr && req.output_dir_override[0] != '\0')
            ? req.output_dir_override
            : req.archive_base_dir;
    const bool wants_eval = (!req.bypass.only_physics && !req.bypass.no_eval);
    std::error_code dir_ec;
    if (!dsys_prepare_clean_output_dir(target_dir, wants_eval, out_res.archive_dir_path, dir_ec)) {
        std::fprintf(stderr, "[DebugCycle] エラー: 出力フォルダのクリーン準備に失敗しました (%s: %s)\n",
                     (target_dir != nullptr ? target_dir : "(null)"),
                     dir_ec ? dir_ec.message().c_str() : "invalid path");
        out_res.status_label = "OUTPUT_DIR_PREP_FAILED";
        out_res.exit_code    = 98;
        return 98;
    }
    out_res.seed_info_path = out_res.archive_dir_path + "/seed_info.txt";

    // B_system / C_system / D_system の入力構造体へ直接渡す永続パス群 (スコープ末尾まで生存)
    const std::string path_hex_bin   = out_res.archive_dir_path + "/bin/hex_grid_coords.bin";
    const std::string path_elev_bin  = out_res.archive_dir_path + "/bin/planet_coords.bin";
    const std::string path_biome_bin = out_res.archive_dir_path + "/bin/planet_biome_master.bin";
    const std::string path_river_bin = out_res.archive_dir_path + "/bin/planet_river_edges.bin";
    const std::string path_webp      = out_res.archive_dir_path + "/planet_texture.webp";
    const std::string path_preview     = out_res.archive_dir_path + "/planet_diorama_preview.png";
    const std::string path_closeup     = out_res.archive_dir_path + "/planet_diorama_closeup.png";
    const std::string path_glb         = out_res.archive_dir_path + "/planet_diorama.glb";
    const std::string path_lod_glb     = out_res.archive_dir_path + "/planet_diorama_lod.glb";
    const std::string path_lod_preview = out_res.archive_dir_path + "/planet_diorama_lod_preview.png";
    const std::string path_lod_metrics = out_res.archive_dir_path + "/lod_metrics.txt";
    const std::string path_eval_dir    = out_res.archive_dir_path + "/eval";
    const std::string path_metrics     = out_res.archive_dir_path + "/eval_3d_metrics.txt";

    io_sheet.hex_grid_coords_bin_path = path_hex_bin.c_str();
    io_sheet.coords_bin_path          = path_elev_bin.c_str();
    io_sheet.biome_master_bin_path    = path_biome_bin.c_str();
    io_sheet.river_edges_bin_path     = path_river_bin.c_str();
    io_sheet.planet_texture_webp_path = path_webp.c_str();

    // 4. 全層共有 SoA 物理場バッファ確保
    const size_t total_cells = static_cast<size_t>(bridge.total_cell_count);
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

    std::vector<uint8_t> river_edge_mask(total_cells, 0U);
    std::vector<uint8_t> rgba_buffer(
        static_cast<size_t>(tex_w_u64 * tex_h_u64) * CEL_TEX_RGBA_STRIDE, 0U
    );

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

    // 5. A_system 実行
    CelestialSimConfigST      sim_cfg{};
    CelestialRuleSheetUnionST rule_sheets{};
    ExoticRuleSheetST         exotic_rules{};
    init_celestial_sim_config_input_fb(bridge, sim_cfg);
    init_celestial_rule_sheet_input_fb(bridge.celestial_type, rule_sheets, exotic_rules);

    const auto t_a_start = std::chrono::steady_clock::now();
    const CelestialSimDiagCode status_a = execute_celestial_pipeline_s03_p01_fb(
        sim_cfg, rule_sheets, exotic_rules, field
    );
    out_res.a_elapsed_ms = dsys_elapsed_ms_since(t_a_start);
    if (status_a != CelestialSimDiagCode::OK) {
        out_res.status_label     = "A_SYSTEM_FAILED";
        out_res.exit_code        = static_cast<int>(status_a);
        out_res.total_elapsed_ms = dsys_elapsed_ms_since(t_total_start);
        (void)dsys_write_seed_info_file(req, bridge, *meta, out_res, false);
        return out_res.exit_code;
    }

    // 6. 本番 B_system SYS 実行 (アーカイブ直結パスへ書き出し)
    const CelTexBiomePaletteST tex_palette =
        (bridge.celestial_type == 1U) ? make_terran_albedo_palette_04_fb()
      : (bridge.celestial_type == 2U) ? make_hycean_albedo_palette_05_fb()
      : (bridge.celestial_type == 3U) ? make_europa_albedo_palette_06_fb()
      : (bridge.celestial_type == 4U) ? make_titan_albedo_palette_07_fb()
      : (bridge.celestial_type == 5U) ? make_pluto_albedo_palette_08_fb()
      : (bridge.celestial_type == 6U) ? make_rogue_albedo_palette_09_fb()
      : (bridge.celestial_type == 7U) ? make_martian_albedo_palette_10_fb()
      : (bridge.celestial_type == 8U) ? make_mercurian_albedo_palette_11_fb()
      : (bridge.celestial_type == 9U) ? make_super_mercurian_albedo_palette_12_fb()
      : (bridge.celestial_type == 10U)? make_lava_albedo_palette_13_fb()
      : (bridge.celestial_type == 11U)? make_venusian_albedo_palette_14_fb()
      : (bridge.celestial_type == 12U)? make_carbon_albedo_palette_15_fb()
      : (bridge.celestial_type == 13U)? make_jovian_albedo_palette_16_fb()
      : (bridge.celestial_type == 14U)? make_ultra_hot_jovian_albedo_palette_17_fb()
      : (bridge.celestial_type == 15U)? make_uranian_albedo_palette_18_fb()
      : (bridge.celestial_type == 16U)? make_chthonian_albedo_palette_19_fb()
                                      : make_default_celestial_texture_palette_01_fb();
    BSystemOutputReportST out_report{};
    const auto t_b_start = std::chrono::steady_clock::now();
    const BSystemOutputDiagCode status_b = execute_output_runner_01_sys(
        bridge.map_width,
        bridge.map_height,
        bridge.celestial_type,
        hex_geom,
        field,
        tex_cfg,
        tex_palette,
        river_edge_mask,
        rgba_buffer,
        io_sheet,
        &out_report
    );
    out_res.b_elapsed_ms = dsys_elapsed_ms_since(t_b_start);
    out_res.webp_bytes   = out_report.tex_comp_report.webp_bytes_written;
    out_res.river_px     = out_report.tex_comp_report.river_pixel_count;
    out_res.flare_px     = out_report.tex_comp_report.flare_pixel_count;

    if (status_b != PASS_BSYS_OUT_SUCCESS) {
        out_res.status_label     = "B_SYSTEM_FAILED";
        out_res.exit_code        = static_cast<int>(status_b);
        out_res.total_elapsed_ms = dsys_elapsed_ms_since(t_total_start);
        (void)dsys_write_seed_info_file(req, bridge, *meta, out_res, false);
        return out_res.exit_code;
    }

    // 7. C_system 実行 (--only-physics 時はスキップ、それ以外は出力先を直接差し替え)
    bool ran_c_system = false;
    if (!req.bypass.only_physics) {
        ran_c_system = true;
        BlenderPipelineConfigST bld_cfg{};
        bld_cfg.timeout_limit_ms                = bridge.timeout_limit_ms;
        bld_cfg.exec_elapsed_time_ms            = 0U;
        bld_cfg.planet_seed                     = bridge.planet_seed;
        bld_cfg.map_width                       = bridge.map_width;
        bld_cfg.map_height                      = bridge.map_height;
        bld_cfg.merge_distance_mm               = bridge.merge_distance_mm;
        bld_cfg.block_batch_size                = bridge.block_batch_size;
        bld_cfg.exit_code                       = 0U;
        bld_cfg.reserved_u16                    = 0U;
        bld_cfg.celestial_type                  = bridge.celestial_type;
        bld_cfg.handshake_stage                 = bridge.handshake_stage;
        bld_cfg.flag_use_hex_block_mold         = bridge.flag_use_hex_block_mold;
        bld_cfg.flag_keep_blender_open          = bridge.flag_keep_blender_open;
        bld_cfg.flag_export_verification_images = bridge.flag_export_verification_images;
        bld_cfg.flag_export_final_glb           = req.bypass.no_glb ? 0U : bridge.flag_export_final_glb;
        bld_cfg.flag_handshake_verified         = 0U;
        bld_cfg.pipeline_diag_code              = 0U;

        ProcessRunnerConfigST runner_cfg{};
        init_c_system_process_input_fb(
            bridge.celestial_type, runner_cfg, io_sheet, tex_cfg.tex_subpixel_scale,
            bridge.map_width, bridge.map_height
        );
        if (req.temp_script_path != nullptr && req.temp_script_path[0] != '\0') {
            runner_cfg.temp_script_path = req.temp_script_path;
        }
        runner_cfg.dio_cfg.verification_png_path = path_preview.c_str();
        runner_cfg.dio_cfg.closeup_png_path      = path_closeup.c_str();
        runner_cfg.dio_cfg.final_glb_path        = path_glb.c_str();
        if (req.bypass.no_closeup) {
            runner_cfg.dio_cfg.flag_enable_closeup_png = 0U;
        }

        const auto t_c_start = std::chrono::steady_clock::now();
        Eval3DRenderConfigST eval_cfg = make_default_eval_3d_render_config_d03_fb();
        eval_cfg.eval_dir_path            = path_eval_dir.c_str();
        eval_cfg.metrics_txt_path         = path_metrics.c_str();
        eval_cfg.biome_bin_path           = path_biome_bin.c_str();
        eval_cfg.river_bin_path           = path_river_bin.c_str();
        eval_cfg.coords_bin_path          = path_elev_bin.c_str();
        eval_cfg.final_glb_path           = (bld_cfg.flag_export_final_glb != 0U) ? runner_cfg.dio_cfg.final_glb_path : nullptr;
        eval_cfg.z_scale_multiplier       = runner_cfg.disp_cfg.z_scale_multiplier;
        eval_cfg.ocean_level_m            = runner_cfg.dio_cfg.ocean_level_m;
        eval_cfg.col_step_x_m             = runner_cfg.mesh_geom.col_step_x_m;
        eval_cfg.row_step_y_m             = runner_cfg.mesh_geom.row_step_y_m;
        eval_cfg.odd_col_offset_y_m       = runner_cfg.mesh_geom.odd_col_offset_y_m;
        eval_cfg.odd_row_offset_x_m       = runner_cfg.mesh_geom.odd_row_offset_x_m;
        eval_cfg.flag_oddr_layout         = runner_cfg.mesh_geom.flag_oddr_layout;
        eval_cfg.overview_lens_mm         = runner_cfg.dio_cfg.cam_lens_mm;
        eval_cfg.overview_elevation_deg   = runner_cfg.dio_cfg.cam_elevation_deg;
        eval_cfg.overview_azimuth_deg     = runner_cfg.dio_cfg.cam_azimuth_deg;
        eval_cfg.overview_distance_factor = runner_cfg.dio_cfg.cam_distance_factor;
        eval_cfg.closeup_lens_mm          = runner_cfg.dio_cfg.closeup_cam_lens_mm;
        eval_cfg.closeup_elevation_deg    = runner_cfg.dio_cfg.closeup_cam_elevation_deg;
        eval_cfg.closeup_azimuth_deg      = runner_cfg.dio_cfg.closeup_cam_azimuth_deg;
        eval_cfg.closeup_dist_scale       = runner_cfg.dio_cfg.closeup_dist_scale;
        eval_cfg.key_sun_energy           = runner_cfg.dio_cfg.key_sun_energy;
        eval_cfg.fill_sun_energy          = runner_cfg.dio_cfg.fill_sun_energy;
        eval_cfg.flag_enable_closeup      = runner_cfg.dio_cfg.flag_enable_closeup_png;
        eval_cfg.celestial_type           = bridge.celestial_type;

        const BlenderPipelineDiagCode status_c = dsys_execute_blender_with_3d_eval(
            bld_cfg, runner_cfg, eval_cfg, !req.bypass.no_eval
        );
        out_res.c_elapsed_ms = (bld_cfg.exec_elapsed_time_ms > 0U)
                                   ? static_cast<uint64_t>(bld_cfg.exec_elapsed_time_ms)
                                   : dsys_elapsed_ms_since(t_c_start);
        if (status_c != PASS_BLD_PIPELINE_SUCCESS) {
            out_res.status_label     = "C_SYSTEM_FAILED";
            out_res.exit_code        = static_cast<int>(status_c);
            out_res.total_elapsed_ms = dsys_elapsed_ms_since(t_total_start);
            (void)dsys_write_seed_info_file(req, bridge, *meta, out_res, ran_c_system);
            return out_res.exit_code;
        }

        // 8. E_system 実行 (--lod かつ GLB 出力あり時)
        if (req.run_lod && !req.bypass.no_glb) {
            out_res.ran_lod = true;
            LodPipelineConfigST lod_cfg{};
            LodRunnerPathsST    lod_paths{};
            init_e_system_lod_input_fb(bridge, lod_cfg, lod_paths);
            if (req.lod_max_tex > 0U) {
                lod_cfg.max_tex_dim_px = req.lod_max_tex;
            }
            if (req.lod_alpha > 0.0f) {
                lod_cfg.curve_alpha = req.lod_alpha;
            }
            if (req.lod_width > 0.0f) {
                lod_cfg.target_earth_width_u = req.lod_width;
            }
            lod_cfg.flag_export_preview_png = req.lod_preview ? 1U : 0U;
            lod_cfg.flag_export_closeup_png = (req.lod_preview && !req.bypass.no_closeup) ? 1U : 0U;
            if (req.no_draco) {
                lod_cfg.flag_enable_draco = 0U;
            }
            const std::string path_lod_closeup = out_res.archive_dir_path + "/planet_diorama_lod_closeup.png";
            const std::string path_lod_webp    = out_res.archive_dir_path + "/planet_texture_lod.webp";
            lod_paths.scaledown_paths.input_glb_path       = path_glb.c_str();
            lod_paths.render_cfg.output_preview_png_path   = path_lod_preview.c_str();
            lod_paths.render_cfg.output_closeup_png_path   = path_lod_closeup.c_str();
            lod_paths.export_paths.output_lod_glb_path     = path_lod_glb.c_str();
            lod_paths.export_paths.output_scaled_webp_path = path_lod_webp.c_str();
            lod_paths.export_paths.output_metrics_txt_path = path_lod_metrics.c_str();

            const auto t_e_start = std::chrono::steady_clock::now();
            const LodPipelineDiagCode status_e = execute_lod_runner_01_sys(
                lod_cfg, lod_paths, &out_res.lod_metrics
            );
            out_res.e_elapsed_ms = (lod_cfg.exec_elapsed_time_ms > 0U)
                                       ? static_cast<uint64_t>(lod_cfg.exec_elapsed_time_ms)
                                       : dsys_elapsed_ms_since(t_e_start);
            if (status_e != PASS_LOD_SUCCESS) {
                out_res.status_label     = "E_SYSTEM_FAILED";
                out_res.exit_code        = static_cast<int>(status_e) + 100;
                out_res.total_elapsed_ms = dsys_elapsed_ms_since(t_total_start);
                (void)dsys_write_seed_info_file(req, bridge, *meta, out_res, ran_c_system);
                return out_res.exit_code;
            }
        }
    }

    out_res.status_label     = "PASS";
    out_res.exit_code        = 0;
    out_res.total_elapsed_ms = dsys_elapsed_ms_since(t_total_start);
    (void)dsys_write_seed_info_file(req, bridge, *meta, out_res, ran_c_system);
    return 0;
}

// ----------------------------------------------------------------------------
// 5. 単発 / 全16天体 デバッグサイクル バッチオーケストレータ
// ----------------------------------------------------------------------------

inline int run_debug_cycle_batch_01_sys(
    uint8_t celestial_arg,
    const DebugCycleRequestST& base_req,
    std::vector<DebugCycleRunResultST>& out_results
) {
    out_results.clear();
    const uint8_t start_id = (celestial_arg == 0U) ? 1U : celestial_arg;
    const uint8_t end_id   = (celestial_arg == 0U) ? 16U : celestial_arg;
    const unsigned total_jobs = static_cast<unsigned>(end_id - start_id + 1U);

    if (celestial_arg > 16U) {
        std::fprintf(stderr, "[DebugCycle] エラー: 天体IDは 0 (全16天体) または 1 〜 16 を指定してください。\n");
        return 1;
    }

    const std::string tex_scale_label =
        (base_req.tex_scale > 0U) ? ("x" + std::to_string(base_req.tex_scale)) : std::string("x12(L00規定値)");
    std::string effective_root =
        (base_req.output_dir_override != nullptr && base_req.output_dir_override[0] != '\0')
            ? std::string(base_req.output_dir_override)
            : std::string(base_req.archive_base_dir != nullptr ? base_req.archive_base_dir : "output/World_Map_Tool_output/latest_eval");
    while (effective_root.size() > 1U && (effective_root.back() == '/' || effective_root.back() == '\\')) {
        effective_root.pop_back();
    }

    std::printf(
        "[DebugCycle] 開始: %s (Seed: %s, Exotic: %u, Grid: %ux%u, TexScale: %s, OutDir: %s, Bypass=[no-glb:%u, no-closeup:%u, only-physics:%u, no-eval:%u])\n",
        (celestial_arg == 0U ? "全16天体サイクル (ID 01..16)" : "単一天体検証 (単一フォルダ上書き)"),
        (base_req.has_seed_override ? "CLI指定" : "L00規定値"),
        static_cast<unsigned>(base_req.exotic_flag),
        static_cast<unsigned>(base_req.map_width),
        static_cast<unsigned>(base_req.map_height),
        tex_scale_label.c_str(),
        effective_root.c_str(),
        base_req.bypass.no_glb ? 1U : 0U,
        base_req.bypass.no_closeup ? 1U : 0U,
        base_req.bypass.only_physics ? 1U : 0U,
        base_req.bypass.no_eval ? 1U : 0U
    );

    const auto t_batch_start = std::chrono::steady_clock::now();
    unsigned pass_count = 0U;
    unsigned fail_count = 0U;

    for (uint8_t cid = start_id; cid <= end_id; ++cid) {
        const unsigned job_idx = static_cast<unsigned>(cid - start_id + 1U);
        const DebugCelestialCatalogEntryST* meta = dsys_find_celestial_meta(cid);
        std::printf("\n[DebugCycle][%2u/%2u] 天体 [%02u] %s 実行開始...\n",
                    job_idx, total_jobs, static_cast<unsigned>(cid),
                    (meta != nullptr ? meta->display_name : "Unknown"));

        DebugCycleRequestST item_req = base_req;
        item_req.celestial_type = cid;
        std::string batch_sub_dir;
        if (celestial_arg == 0U) {
            batch_sub_dir = effective_root + "/" +
                            dsys_format_batch_celestial_folder_name(cid, meta != nullptr ? meta->dir_name : "Unknown");
            item_req.output_dir_override = batch_sub_dir.c_str();
        } else {
            item_req.output_dir_override = effective_root.c_str();
        }

        DebugCycleRunResultST item_res{};
        const int rc = run_single_debug_cycle_01_sys(item_req, item_res);
        out_results.push_back(item_res);

        if (rc == 0) {
            ++pass_count;
            std::printf("[DebugCycle][%2u/%2u] PASS -> %s (Total: %llu ms, A:%llu B:%llu C:%llu, WebP: %llu bytes)\n",
                        job_idx, total_jobs,
                        item_res.archive_dir_path.c_str(),
                        static_cast<unsigned long long>(item_res.total_elapsed_ms),
                        static_cast<unsigned long long>(item_res.a_elapsed_ms),
                        static_cast<unsigned long long>(item_res.b_elapsed_ms),
                        static_cast<unsigned long long>(item_res.c_elapsed_ms),
                        static_cast<unsigned long long>(item_res.webp_bytes));
            if (item_res.ran_lod) {
                std::printf("                   LOD (%llu ms): BBox %.1fx%.1fx%.1fu, Tex %ux%u->%ux%u, Tris %u->%u, GLB %.2f->%.2f MB\n",
                            static_cast<unsigned long long>(item_res.e_elapsed_ms),
                            item_res.lod_metrics.after_bbox_x,
                            item_res.lod_metrics.after_bbox_y,
                            item_res.lod_metrics.after_bbox_z,
                            item_res.lod_metrics.before_tex_w,
                            item_res.lod_metrics.before_tex_h,
                            item_res.lod_metrics.after_tex_w,
                            item_res.lod_metrics.after_tex_h,
                            item_res.lod_metrics.before_tris,
                            item_res.lod_metrics.after_tris,
                            static_cast<double>(item_res.lod_metrics.before_glb_bytes) / (1024.0 * 1024.0),
                            static_cast<double>(item_res.lod_metrics.after_glb_bytes) / (1024.0 * 1024.0));
            }
        } else {
            ++fail_count;
            std::fprintf(stderr, "[DebugCycle][%2u/%2u] FAIL (%s, rc=%d) -> %s\n",
                         job_idx, total_jobs,
                         item_res.status_label.c_str(), rc,
                         item_res.archive_dir_path.c_str());
        }
    }

    const uint64_t batch_ms = dsys_elapsed_ms_since(t_batch_start);
    std::printf("\n================================================================================\n");
    std::printf(" Debug_Cycle_Tool サマリー (PASS: %u / %u, FAIL: %u, 合計所要時間: %llu ms)\n",
                pass_count, total_jobs, fail_count, static_cast<unsigned long long>(batch_ms));
    for (const DebugCycleRunResultST& r : out_results) {
        std::printf("  [%02u] %-6s (%5llums) : %s\n",
                    static_cast<unsigned>(r.celestial_type),
                    r.status_label.c_str(),
                    static_cast<unsigned long long>(r.total_elapsed_ms),
                    r.archive_dir_path.c_str());
    }
    std::printf("================================================================================\n");

    return (fail_count == 0U) ? 0 : 1;
}

#endif // D_SYSTEM_01_SYS_DEBUG_CYCLE_RUNNER_HPP
