// Copyright (C) 2026 TT-taste. All rights reserved.

#include "ST/00_PUB_celestial_physics.hpp"
#include "ST/01_PUB_celestial_biome.hpp"
#include "ST/02_PUB_blender_pipeline.hpp"
#include "ST/03_PUB_pipe.hpp"
#include "ST/04_PUB_output_geometry.hpp"
#include "ST/05_PUB_lod_pipeline.hpp"
#include "ST/06_PUB_natural_borders.hpp"
#include "ST/07_PUB_state_partition.hpp"
#include "ST/08_PUB_planet_manifest.hpp"
#include "ST/09_PUB_urban_substrate.hpp"

// 各システム統括 SYS ヘッダー ＋ L00 入力パラメータ定義ヘッダーを参照
#include "(FB_S01_L00)_celestial_io_input.hpp"
#include "A_system/(ASYS_S03_P01)_celestial_pipeline.hpp"
#include "B_system/01_SYS_output_runner.hpp"
#include "C_system/01_SYS_process_runner.hpp"
#include "E_system/01_SYS_lod_runner.hpp"
#include "F_system/01_SYS_border_runner.hpp"
#include "G_system/01_SYS_state_runner.hpp"
#include "H_system/01_SYS_external_manifest_runner.hpp"
#include "I_system/01_SYS_asset_packager_runner.hpp"
#include "J_system/01_SYS_urban_substrate_runner.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

// =============================================================================
// 全16天体 メタデータカタログ (全体仕様書 ID 01〜126 準拠)
// =============================================================================
struct CelestialMetaInfoST {
    uint8_t     type_id;
    const char* dir_name;
    const char* name;
    const char* desc;
};

static constexpr CelestialMetaInfoST CELESTIAL_CATALOG[16] = {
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

static void print_usage(const char* prog_name) {
    std::printf("================================================================================\n");
    std::printf(" World_Map_Tool 統合パイプラインドライバ (A_system -> B_system -> C_system -> E_system)\n");
    std::printf("================================================================================\n");
    std::printf("使用方法:\n");
    std::printf("  %s [celestial_type] [seed] [exotic_flag] [width] [height] [tex_scale] [オプション...]\n\n", prog_name);
    std::printf("引数仕様:\n");
    std::printf("  celestial_type : 天体クラスID (1 〜 16) [デフォルト: 1 (Terran)]\n");
    std::printf("  seed           : 惑星生成シード値 (10進数 または 0x16進数) [デフォルト: 0xABCD1234]\n");
    std::printf("  exotic_flag    : 共通特異相有効化フラグ (0: 通常星系, 1: パルサー風 [ID 126]) [デフォルト: 0]\n");
    std::printf("  width          : グリッド幅 (0指定時は N = even(round(planet_scale * 360)) を自動適用)\n");
    std::printf("  height         : グリッド高さ (0指定時は N = even(round(planet_scale * 360)) を自動適用)\n");
    std::printf("  tex_scale      : 1セルあたりテクスチャ解像度倍率 (1〜64, 省略時は L00 標準値 12)\n");
    std::printf("  --scale F      : 天体半径比 planet_scale 明示上書き (省略時は L00 天体別標準値)\n\n");
    std::printf("軽量化LOD・アーカイブオプション (E_system 既定ON):\n");
    std::printf("  --lod             : C_system後にE_systemを実行し境界保護削減LOD GLBを生成 [既定: ON]\n");
    std::printf("  --no-lod          : E_system (LOD変換) をスキップし実寸出力のみで終了\n");
    std::printf("  --no-decimate     : E_system 実行時の境界保護ポリゴン削減を無効化\n");
    std::printf("  --no-glb          : C_system/E_system (Blender起動) をスキップし A->B->F->G のみ実行\n");
    std::printf("  --no-archive      : output/World_Map_Tool_output/<ID>_<Name>/ への本番アーカイブ格納をスキップ\n");
    std::printf("  --lod-only IN.glb : A/B/Cをスキップし既存実寸GLBからE_systemのみ実行\n");
    std::printf("  --lod-out OUT.glb : 軽量LOD GLB出力先 [既定: output/glb/planet_diorama_lod.glb]\n");
    std::printf("  --lod-tex PX      : 縮小後テクスチャ長辺上限 (16〜16383, 既定: 4096, 例: 1024/2048)\n");
    std::printf("  --lod-alpha A     : 非線形縮小カーブ指数 alpha (0 < A < 1, 既定: 0.50)\n");
    std::printf("  --lod-width U0    : 地球基準目標3D幅 U0 (エンジン単位, 既定: 200.0)\n");
    std::printf("  --lod-preview     : 縮小後モデルの俯瞰/クローズアップPNG出力を有効化 [既定: ON]\n");
    std::printf("  --no-lod-images   : E_system 実行時の縮小後検証PNG (俯瞰・クローズアップ) を省略\n");
    std::printf("  --draco           : E_system出力時のDracoメッシュ圧縮を有効化 [既定: OFF]\n");
    std::printf("  --no-draco        : E_system出力時のDracoメッシュ圧縮を無効化 [既定: ON]\n");
    std::printf("  --package-glb P   : I_system 2パターン出力の入力GLBパス明示指定 (--no-glb時用)\n");
    std::printf("  --package-out DIR : --no-archive 時の I_system 出力先 [既定: output/package]\n");
    std::printf("  --substrate-only  : 既存確定データから J_system ('USB1' ＆ QA診断) のみ実行\n");
    std::printf("  --substrate-out D : --substrate-only 時のアーカイブ対象フォルダ上書き\n\n");
    std::printf("天体カタログ (全16天体):\n");
    for (size_t i = 0; i < 16; ++i) {
        std::printf("  [%2u] %-18s : %s\n",
                    CELESTIAL_CATALOG[i].type_id,
                    CELESTIAL_CATALOG[i].name,
                    CELESTIAL_CATALOG[i].desc);
    }
    std::printf("================================================================================\n");
}

int main(int argc, char* argv[]) {
    std::error_code dir_ec;
    std::filesystem::create_directories("scratch", dir_ec);

    std::ofstream run_log("scratch/run.log", std::ios::out | std::ios::trunc);
    if (!run_log.is_open()) {
        std::fprintf(stderr, "エラー: scratch/run.log を開けませんでした。\n");
        return 99;
    }

    std::error_code cwd_ec;
    const std::filesystem::path cwd = std::filesystem::current_path(cwd_ec);
    run_log << "[main] start cwd=" << (cwd_ec ? std::string("(unknown)") : cwd.string())
            << " argc=" << argc;
    for (int i = 0; i < argc; ++i) {
        run_log << " argv[" << i << "]=" << (argv[i] != nullptr ? argv[i] : "(null)");
    }
    run_log << '\n';
    run_log.flush();

    // -------------------------------------------------------------------------
    // 1. パイプライン制御構造体 (CelestialPipelineBridgeST: 40 Bytes) の初期化
    // -------------------------------------------------------------------------
    CelestialPipelineBridgeST bridge{};
    init_pipeline_bridge_input_fb(bridge);

    std::vector<const char*> pos_args;
    pos_args.reserve(static_cast<size_t>(argc));
    bool        has_scale_override = false;
    float       scale_override_val = 1.0f;
    bool        enable_lod         = true;
    bool        enable_glb         = true;
    bool        enable_archive     = true;
    bool        lod_only           = false;
    bool        lod_images         = true;
    bool        lod_no_decimate    = false;
    int         lod_draco_override = -1;
    const char* lod_in_path        = nullptr;
    const char* lod_out_path       = nullptr;
    const char* package_glb_path   = nullptr;
    const char* package_out_dir    = nullptr;
    bool        substrate_only     = false;
    const char* substrate_out_dir  = nullptr;
    uint16_t    lod_max_tex        = 0U;
    float       lod_alpha          = 0.0f;
    float       lod_width          = 0.0f;
    for (int i = 1; i < argc; ++i) {
        const char* arg = argv[i];
        if (arg == nullptr) {
            continue;
        }
        if (std::strcmp(arg, "--help") == 0 || std::strcmp(arg, "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        }
        if (std::strcmp(arg, "--scale") == 0 || std::strcmp(arg, "--planet-scale") == 0) {
            if (i + 1 >= argc || argv[i + 1] == nullptr || argv[i + 1][0] == '\0') {
                std::fprintf(stderr, "エラー: %s オプションには正の実数値を指定してください。\n", arg);
                return 1;
            }
            char* endp = nullptr;
            const float v = std::strtof(argv[++i], &endp);
            if (!std::isfinite(v) || v <= 0.0f || endp == argv[i] || (endp != nullptr && *endp != '\0')) {
                std::fprintf(stderr, "エラー: %s の値が不正です。(入力値: %s)\n", arg, argv[i]);
                return 1;
            }
            has_scale_override = true;
            scale_override_val = v;
            continue;
        }
        if (std::strcmp(arg, "--lod") == 0) {
            enable_lod = true;
            continue;
        }
        if (std::strcmp(arg, "--no-lod") == 0) {
            enable_lod = false;
            continue;
        }
        if (std::strcmp(arg, "--no-glb") == 0) {
            enable_glb = false;
            continue;
        }
        if (std::strcmp(arg, "--no-archive") == 0) {
            enable_archive = false;
            continue;
        }
        if (std::strcmp(arg, "--lod-only") == 0) {
            if (i + 1 >= argc || argv[i + 1] == nullptr || argv[i + 1][0] == '\0') {
                std::fprintf(stderr, "エラー: --lod-only には入力実寸GLBパスを指定してください。\n");
                return 1;
            }
            enable_lod  = true;
            lod_only    = true;
            lod_in_path = argv[++i];
            continue;
        }
        if (std::strcmp(arg, "--lod-out") == 0) {
            if (i + 1 >= argc || argv[i + 1] == nullptr || argv[i + 1][0] == '\0') {
                std::fprintf(stderr, "エラー: --lod-out には出力LOD GLBパスを指定してください。\n");
                return 1;
            }
            lod_out_path = argv[++i];
            continue;
        }
        if (std::strcmp(arg, "--lod-tex") == 0) {
            if (i + 1 >= argc || argv[i + 1] == nullptr || argv[i + 1][0] == '\0') {
                std::fprintf(stderr, "エラー: --lod-tex には解像度(px)を指定してください。\n");
                return 1;
            }
            const int v = std::atoi(argv[++i]);
            if (v < 16 || v > 16383) {
                std::fprintf(stderr, "エラー: --lod-tex は 16 〜 16383 の範囲で指定してください。(入力値: %d)\n", v);
                return 1;
            }
            lod_max_tex = static_cast<uint16_t>(v);
            continue;
        }
        if (std::strcmp(arg, "--lod-alpha") == 0) {
            if (i + 1 >= argc || argv[i + 1] == nullptr || argv[i + 1][0] == '\0') {
                std::fprintf(stderr, "エラー: --lod-alpha には 0 < alpha < 1 を指定してください。\n");
                return 1;
            }
            char* endp = nullptr;
            const float v = std::strtof(argv[++i], &endp);
            if (!std::isfinite(v) || v <= 0.0f || v >= 1.0f || endp == argv[i] || (endp != nullptr && *endp != '\0')) {
                std::fprintf(stderr, "エラー: --lod-alpha の値が不正です。(入力値: %s)\n", argv[i]);
                return 1;
            }
            lod_alpha = v;
            continue;
        }
        if (std::strcmp(arg, "--lod-width") == 0) {
            if (i + 1 >= argc || argv[i + 1] == nullptr || argv[i + 1][0] == '\0') {
                std::fprintf(stderr, "エラー: --lod-width には正の目標幅U0を指定してください。\n");
                return 1;
            }
            char* endp = nullptr;
            const float v = std::strtof(argv[++i], &endp);
            if (!std::isfinite(v) || v <= 0.0f || endp == argv[i] || (endp != nullptr && *endp != '\0')) {
                std::fprintf(stderr, "エラー: --lod-width の値が不正です。(入力値: %s)\n", argv[i]);
                return 1;
            }
            lod_width = v;
            continue;
        }
        if (std::strcmp(arg, "--lod-preview") == 0) {
            lod_images = true;
            continue;
        }
        if (std::strcmp(arg, "--no-lod-images") == 0) {
            lod_images = false;
            continue;
        }
        if (std::strcmp(arg, "--no-decimate") == 0) {
            lod_no_decimate = true;
            continue;
        }
        if (std::strcmp(arg, "--draco") == 0) {
            lod_draco_override = 1;
            continue;
        }
        if (std::strcmp(arg, "--no-draco") == 0) {
            lod_draco_override = 0;
            continue;
        }
        if (std::strcmp(arg, "--package-glb") == 0) {
            if (i + 1 >= argc || argv[i + 1] == nullptr || argv[i + 1][0] == '\0') {
                std::fprintf(stderr, "エラー: --package-glb にはGLBファイルパスを指定してください。\n");
                return 1;
            }
            package_glb_path = argv[++i];
            continue;
        }
        if (std::strcmp(arg, "--package-out") == 0) {
            if (i + 1 >= argc || argv[i + 1] == nullptr || argv[i + 1][0] == '\0') {
                std::fprintf(stderr, "エラー: --package-out には出力先ディレクトリを指定してください。\n");
                return 1;
            }
            package_out_dir = argv[++i];
            continue;
        }
        if (std::strcmp(arg, "--substrate-only") == 0) {
            substrate_only = true;
            continue;
        }
        if (std::strcmp(arg, "--substrate-out") == 0) {
            if (i + 1 >= argc || argv[i + 1] == nullptr || argv[i + 1][0] == '\0') {
                std::fprintf(stderr, "エラー: --substrate-out にはアーカイブディレクトリを指定してください。\n");
                return 1;
            }
            substrate_out_dir = argv[++i];
            continue;
        }
        pos_args.push_back(arg);
    }

    if (pos_args.size() > 0U) {
        const int32_t type_arg = std::atoi(pos_args[0]);
        if (type_arg < 1 || type_arg > 16) {
            std::fprintf(stderr, "エラー: 天体クラスIDは 1 〜 16 の範囲で指定してください。(入力値: %d)\n", type_arg);
            print_usage(argv[0]);
            return 1;
        }
        bridge.celestial_type = static_cast<uint8_t>(type_arg);
    }
    bridge.planet_scale = has_scale_override
                              ? scale_override_val
                              : get_default_planet_scale_for_celestial_l00_fb(bridge.celestial_type);

    if (pos_args.size() > 1U) {
        bridge.planet_seed = static_cast<uint32_t>(std::strtoul(pos_args[1], nullptr, 0));
    }
    if (pos_args.size() > 2U) {
        bridge.flag_enable_exotic_singularity = (std::atoi(pos_args[2]) != 0) ? 1U : 0U;
    }
    if (pos_args.size() > 3U) {
        bridge.map_width = static_cast<uint16_t>(std::max(0, std::atoi(pos_args[3])));
    }
    if (pos_args.size() > 4U) {
        bridge.map_height = static_cast<uint16_t>(std::max(0, std::atoi(pos_args[4])));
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

    const auto& meta = CELESTIAL_CATALOG[bridge.celestial_type - 1U];

    auto run_lod_stage = [&](
        const char* default_in_glb,
        const char* border_edges_bin,
        const char* sector_states_bin,
        LodMetricsReportST& out_metrics,
        uint32_t& out_elapsed_ms,
        std::string& out_lod_glb_path,
        std::string& out_lod_webp_path,
        std::string& out_lod_metrics_path,
        std::string& out_lod_preview_path,
        std::string& out_lod_closeup_path
    ) -> int {
        LodPipelineConfigST lod_cfg{};
        LodRunnerPathsST    lod_paths{};
        init_e_system_lod_input_fb(bridge, lod_cfg, lod_paths);
        if (lod_max_tex > 0U) {
            lod_cfg.max_tex_dim_px = lod_max_tex;
        }
        if (lod_alpha > 0.0f) {
            lod_cfg.curve_alpha = lod_alpha;
        }
        if (lod_width > 0.0f) {
            lod_cfg.target_earth_width_u = lod_width;
        }
        lod_cfg.flag_export_preview_png = lod_images ? 1U : 0U;
        lod_cfg.flag_export_closeup_png = lod_images ? 1U : 0U;
        if (lod_no_decimate) {
            lod_cfg.flag_enable_decimate = 0U;
        }
        if (lod_draco_override >= 0) {
            lod_cfg.flag_enable_draco = (lod_draco_override != 0) ? 1U : 0U;
        }
        if (border_edges_bin != nullptr && border_edges_bin[0] != '\0') {
            lod_paths.decimate_paths.border_edges_bin_path = border_edges_bin;
        }
        if (sector_states_bin != nullptr && sector_states_bin[0] != '\0') {
            lod_paths.decimate_paths.sector_states_bin_path = sector_states_bin;
        }

        const char* active_in = (lod_in_path != nullptr && lod_in_path[0] != '\0') ? lod_in_path : default_in_glb;
        lod_paths.scaledown_paths.input_glb_path = active_in;

        std::string derived_webp_path;
        std::string derived_metrics_path;
        std::string derived_preview_path;
        std::string derived_closeup_path;
        if (lod_out_path != nullptr && lod_out_path[0] != '\0') {
            lod_paths.export_paths.output_lod_glb_path = lod_out_path;
            const std::filesystem::path out_p(lod_out_path);
            const std::filesystem::path dir_p  = out_p.parent_path();
            const std::string           stem_s = out_p.stem().string();
            derived_webp_path    = (dir_p.empty() ? std::filesystem::path(stem_s + "_texture.webp")
                                                  : (dir_p / (stem_s + "_texture.webp"))).string();
            derived_metrics_path = (dir_p.empty() ? std::filesystem::path(stem_s + "_metrics.txt")
                                                  : (dir_p / (stem_s + "_metrics.txt"))).string();
            derived_preview_path = (dir_p.empty() ? std::filesystem::path(stem_s + "_preview.png")
                                                  : (dir_p / (stem_s + "_preview.png"))).string();
            derived_closeup_path = (dir_p.empty() ? std::filesystem::path(stem_s + "_closeup.png")
                                                  : (dir_p / (stem_s + "_closeup.png"))).string();
            lod_paths.export_paths.output_scaled_webp_path = derived_webp_path.c_str();
            lod_paths.export_paths.output_metrics_txt_path = derived_metrics_path.c_str();
            lod_paths.render_cfg.output_preview_png_path   = derived_preview_path.c_str();
            lod_paths.render_cfg.output_closeup_png_path   = derived_closeup_path.c_str();
        }

        out_lod_glb_path     = lod_paths.export_paths.output_lod_glb_path;
        out_lod_webp_path    = (lod_paths.export_paths.output_scaled_webp_path != nullptr)
                                   ? lod_paths.export_paths.output_scaled_webp_path
                                   : "";
        out_lod_metrics_path = lod_paths.export_paths.output_metrics_txt_path;
        out_lod_preview_path = lod_paths.render_cfg.output_preview_png_path;
        out_lod_closeup_path = lod_paths.render_cfg.output_closeup_png_path;

        if (run_log.is_open()) {
            run_log << "[E_system] start input=" << active_in
                    << " out=" << lod_paths.export_paths.output_lod_glb_path << '\n';
            run_log.flush();
        }
        out_metrics = LodMetricsReportST{};
        const LodPipelineDiagCode status_e = execute_lod_runner_01_sys(lod_cfg, lod_paths, &out_metrics);
        out_elapsed_ms = lod_cfg.exec_elapsed_time_ms;
        if (run_log.is_open()) {
            run_log << "[E_system] end return=" << static_cast<unsigned>(status_e)
                    << " elapsed_ms=" << lod_cfg.exec_elapsed_time_ms << '\n';
            run_log.flush();
        }
        if (status_e != PASS_LOD_SUCCESS) {
            std::fprintf(stderr, "[Pipeline] E_system 異常終了 (Diag=%u, ExitCode=%u, Stage=%u)\n",
                         static_cast<unsigned>(status_e),
                         static_cast<unsigned>(lod_cfg.exit_code),
                         static_cast<unsigned>(lod_cfg.stage));
            return static_cast<int>(status_e) + 100;
        }
        std::printf(
            "[Pipeline] E_system 正常完了 (ScaleK: %.3e, BBox: %.1fx%.1fx%.1fu, Tex: %ux%u->%ux%u, Tris: %u->%u [Ocean:%u->%u], LockDisp: %.1e, GLB: %.2f->%.2f MB, Draco: %u, %u ms)\n",
            out_metrics.applied_scale_k,
            out_metrics.after_bbox_x, out_metrics.after_bbox_y, out_metrics.after_bbox_z,
            out_metrics.before_tex_w, out_metrics.before_tex_h,
            out_metrics.after_tex_w, out_metrics.after_tex_h,
            out_metrics.before_tris, out_metrics.after_tris,
            out_metrics.before_ocean_tris, out_metrics.after_ocean_tris,
            out_metrics.audit_max_locked_disp,
            static_cast<double>(out_metrics.before_glb_bytes) / (1024.0 * 1024.0),
            static_cast<double>(out_metrics.after_glb_bytes) / (1024.0 * 1024.0),
            static_cast<unsigned>(out_metrics.draco_verified),
            lod_cfg.exec_elapsed_time_ms
        );
        return 0;
    };

    if (lod_only) {
        std::printf("[Pipeline] E_system 単独モード起動: [%u] %s (Scale: %.2f, Input: %s)\n",
                    bridge.celestial_type, meta.name,
                    static_cast<double>(bridge.planet_scale), lod_in_path);
        LodMetricsReportST solo_metrics{};
        uint32_t           solo_ms = 0U;
        std::string        solo_glb;
        std::string        solo_webp;
        std::string        solo_txt;
        std::string        solo_prev;
        std::string        solo_close;
        const int lod_rc = run_lod_stage(lod_in_path, nullptr, nullptr, solo_metrics, solo_ms, solo_glb, solo_webp, solo_txt, solo_prev, solo_close);
        if (run_log.is_open()) {
            run_log << "[main] end return=" << lod_rc << '\n';
            run_log.flush();
        }
        return lod_rc;
    }

    if (substrate_only) {
        char folder_buf[96]{};
        if (bridge.flag_enable_exotic_singularity != 0U) {
            std::snprintf(folder_buf, sizeof(folder_buf), "%02u_%s_exotic",
                          static_cast<unsigned>(bridge.celestial_type), meta.dir_name);
        } else {
            std::snprintf(folder_buf, sizeof(folder_buf), "%02u_%s",
                          static_cast<unsigned>(bridge.celestial_type), meta.dir_name);
        }
        const std::filesystem::path target_arc =
            (substrate_out_dir != nullptr && substrate_out_dir[0] != '\0')
                ? std::filesystem::path(substrate_out_dir)
                : (std::filesystem::path("output/World_Map_Tool_output") / folder_buf);
        const std::filesystem::path game_dir = target_arc / "game";
        const std::filesystem::path qa_dir   = target_arc / "qa";

        std::error_code sub_ec;
        std::filesystem::create_directories(game_dir, sub_ec);
        std::filesystem::create_directories(qa_dir, sub_ec);

        // 既存の (ID*_P<NN>_S)_*.bin ('UST1') と qa/天体<NN>_planet_border_edges.bin を探索
        wchar_t pnum_w[16]{};
        std::swprintf(pnum_w, 16U, L"_P%02u_S)_", static_cast<unsigned>(bridge.celestial_type));
        wchar_t prefix_w_buf[16]{};
        std::swprintf(prefix_w_buf, 16U, L"\u5929\u4F53%02u_", static_cast<unsigned>(bridge.celestial_type));
        const std::wstring file_prefix_w(prefix_w_buf);

        std::filesystem::path ust_path;
        if (std::filesystem::exists(game_dir, sub_ec)) {
            for (const auto& entry : std::filesystem::directory_iterator(game_dir, sub_ec)) {
                if (!entry.is_regular_file(sub_ec)) continue;
                const std::wstring fn = entry.path().filename().wstring();
                if (fn.find(pnum_w) != std::wstring::npos && entry.path().extension() == L".bin") {
                    ust_path = entry.path();
                    break;
                }
            }
        }
        std::filesystem::path border_path = qa_dir / (file_prefix_w + L"planet_border_edges.bin");

        // もし非破壊で読める 'UST1' / border_edges が存在しない場合 (例: exotic=1 用分離アーカイブ) は
        // 既存アーカイブや output/bin を汚さず scratch/j_solo_tmp 配下で A->B->F->G->H->I('UST1') を構築する
        std::vector<int16_t>  solo_elev_buf;
        std::vector<uint8_t>  solo_biome_buf;
        bool                  have_in_mem_phys = false;

        UnifiedStateHeaderST ust_hdr{};
        const bool have_existing = !ust_path.empty() &&
                                   std::filesystem::exists(border_path, sub_ec) &&
                                   jsys_read_ust1_header_01_sys(ust_path, ust_hdr);

        if (have_existing) {
            bridge.map_width        = ust_hdr.grid_width;
            bridge.map_height       = ust_hdr.grid_height;
            bridge.total_cell_count = static_cast<uint32_t>(bridge.map_width) * static_cast<uint32_t>(bridge.map_height);
            bridge.planet_seed      = ust_hdr.planet_seed;
            bridge.flag_enable_exotic_singularity = ((ust_hdr.flags & UST_FLAG_EXOTIC) != 0U) ? 1U : 0U;
        }

        const size_t n_cells = static_cast<size_t>(bridge.total_cell_count);
        solo_elev_buf.assign(n_cells, 0);
        solo_biome_buf.assign(n_cells, 1U);

        // インメモリで A_system のみを再実行して生標高とバイオームを取得 (ファイル書き込みゼロ)
        {
            std::vector<float>    t_nx(n_cells, 0.0f), t_ny(n_cells, 0.0f), t_nz(n_cells, 0.0f);
            std::vector<int16_t>  t_lat(n_cells, 0), t_lon(n_cells, 0);
            std::vector<uint16_t> t_sub(n_cells, 0U);
            std::vector<float>    t_tk(n_cells, 288.0f), t_hum(n_cells, 0.5f), t_flow(n_cells, 0.0f);
            std::vector<float>    t_bed(n_cells, 0.0f), t_sed(n_cells, 0.0f), t_th(n_cells, 0.0f), t_rad(n_cells, 0.0f);
            std::vector<uint16_t> t_slp(n_cells, 0U), t_tid(n_cells, 0U);
            std::vector<int32_t>  t_aux(n_cells, 0), t_cst(n_cells, 1000000);
            std::vector<uint8_t>  t_tu8(n_cells, 128U), t_mu8(n_cells, 128U), t_vu8(n_cells, 0U), t_su8(n_cells, 0U), t_ru8(n_cells, 0U);
            std::vector<int32_t>  t_dsi(n_cells, -1);
            std::vector<uint8_t>  t_dsd(n_cells, 255U);
            std::vector<uint32_t> t_so(n_cells, 0U), t_sa(n_cells, 0U);
            std::vector<int16_t>  t_se(n_cells, 0);
            std::vector<float>    t_sf0(n_cells, 0.0f), t_sf1(n_cells, 0.0f), t_sf2(n_cells, 0.0f), t_sf3(n_cells, 0.0f);
            std::vector<uint8_t>  t_su0(n_cells, 0U), t_su1(n_cells, 0U), t_su2(n_cells, 0U), t_su3(n_cells, 0U);

            CelestialPhysicalFieldViewST sf{};
            sf.nx = t_nx.data(); sf.ny = t_ny.data(); sf.nz = t_nz.data();
            sf.lat_mrad = t_lat.data(); sf.lon_mrad = t_lon.data(); sf.substellar_mrad = t_sub.data();
            sf.temp_k = t_tk.data(); sf.humidity = t_hum.data(); sf.flow_accum = t_flow.data();
            sf.bedrock_m = t_bed.data(); sf.sediment_m = t_sed.data(); sf.thermal_flux = t_th.data(); sf.radiation_dose = t_rad.data();
            sf.elevation_m = solo_elev_buf.data(); sf.slope_permille = t_slp.data(); sf.tidal_stress_kpa = t_tid.data();
            sf.aux_metric_m = t_aux.data(); sf.coastal_dist_m = t_cst.data(); sf.biome_id = solo_biome_buf.data();
            sf.temperature_u8 = t_tu8.data(); sf.moisture_u8 = t_mu8.data(); sf.volcanic_u8 = t_vu8.data();
            sf.sublimation_u8 = t_su8.data(); sf.radiation_u8 = t_ru8.data();
            sf.downslope_index = t_dsi.data(); sf.downslope_dir = t_dsd.data();
            sf.scratch_order_u32 = t_so.data(); sf.scratch_aux_u32 = t_sa.data(); sf.scratch_elev_i16 = t_se.data();
            sf.scratch_f32_0 = t_sf0.data(); sf.scratch_f32_1 = t_sf1.data(); sf.scratch_f32_2 = t_sf2.data(); sf.scratch_f32_3 = t_sf3.data();
            sf.scratch_u8_0 = t_su0.data(); sf.scratch_u8_1 = t_su1.data(); sf.scratch_u8_2 = t_su2.data(); sf.scratch_u8_3 = t_su3.data();

            CelestialSimConfigST sim_cfg{};
            CelestialRuleSheetUnionST rule_sheets{};
            ExoticRuleSheetST exotic_rules{};
            init_celestial_sim_config_input_fb(bridge, sim_cfg);
            init_celestial_rule_sheet_input_fb(bridge.celestial_type, rule_sheets, exotic_rules);
            const CelestialSimDiagCode sa = execute_celestial_pipeline_s03_p01_fb(sim_cfg, rule_sheets, exotic_rules, sf);
            if (sa != CelestialSimDiagCode::OK) {
                std::fprintf(stderr, "[J_system-Solo] A_system 失敗 (%u)\n", static_cast<unsigned>(sa));
                return static_cast<int>(sa);
            }
            have_in_mem_phys = true;

            if (!have_existing) {
                const std::string tmp_dir = std::string("scratch/j_solo_tmp_") +
                                            std::to_string(bridge.celestial_type) + "_" +
                                            std::to_string(bridge.flag_enable_exotic_singularity);
                std::filesystem::create_directories(tmp_dir, sub_ec);
                const std::string p_hex  = tmp_dir + "/hex_grid_coords.bin";
                const std::string p_crd  = tmp_dir + "/planet_coords.bin";
                const std::string p_bio  = tmp_dir + "/planet_biome_master.bin";
                const std::string p_riv  = tmp_dir + "/planet_river_edges.bin";
                const std::string p_webp = tmp_dir + "/planet_texture.webp";
                const std::string p_map  = tmp_dir + "/planet_state_map.png";

                RawBinHexGeometryST hex_geom{};
                CelTexConfigSheetST tex_cfg{};
                CelestialIoOutputSheetST io_sheet{};
                init_b_system_output_input_fb(bridge.celestial_type, hex_geom, tex_cfg, io_sheet);
                tex_cfg.tex_subpixel_scale = 1U;
                io_sheet.hex_grid_coords_bin_path = p_hex.c_str();
                io_sheet.coords_bin_path          = p_crd.c_str();
                io_sheet.biome_master_bin_path    = p_bio.c_str();
                io_sheet.river_edges_bin_path     = p_riv.c_str();
                io_sheet.planet_texture_webp_path = p_webp.c_str();

                uint16_t tw = 0U, th = 0U;
                bsys_resolve_output_tex_dims_01_sys(bridge.map_width, bridge.map_height, bridge.celestial_type, tex_cfg.tex_subpixel_scale, tw, th);
                std::vector<uint8_t> rgba_tmp(static_cast<size_t>(tw) * static_cast<size_t>(th) * CEL_TEX_RGBA_STRIDE, 0U);
                std::vector<uint8_t> riv_tmp(n_cells, 0U);
                const CelTexBiomePaletteST pal = make_default_celestial_texture_palette_01_fb();
                BSystemOutputReportST out_rep{};
                const BSystemOutputDiagCode sb = execute_output_runner_01_sys(
                    bridge.map_width, bridge.map_height, bridge.celestial_type,
                    hex_geom, sf, tex_cfg, pal, riv_tmp, rgba_tmp, io_sheet, &out_rep
                );
                if (sb != PASS_BSYS_OUT_SUCCESS) {
                    std::fprintf(stderr, "[J_system-Solo] B_system 失敗 (%u)\n", static_cast<unsigned>(sb));
                    return static_cast<int>(sb);
                }

                NaturalBorderConfigST bcfg{};
                BorderRunnerPathsST bpaths{};
                NaturalBorderMetricsST bm{};
                init_f_system_border_input_fb(bridge, io_sheet, bcfg, bpaths);
                const std::string p_brd = border_path.string();
                bpaths.border_edges_bin_path = p_brd.c_str();
                const BorderPipelineDiagCode sf_rc = execute_border_runner_01_sys(bcfg, bpaths, bm);
                if (sf_rc != PASS_BORDER_SUCCESS) {
                    std::fprintf(stderr, "[J_system-Solo] F_system 失敗 (%u)\n", static_cast<unsigned>(sf_rc));
                    return static_cast<int>(sf_rc);
                }

                StatePartitionConfigST scfg{};
                StateRunnerPathsST spaths{};
                StatePartitionMetricsST sm{};
                init_g_system_state_input_fb(bridge, io_sheet, bcfg, bpaths, scfg, spaths, 12U);
                scfg.flag_export_border_overlay_webp = 0U;
                spaths.sector_states_bin_path = tmp_dir + "/sec.bin";
                spaths.state_graph_bin_path   = tmp_dir + "/grp.bin";
                spaths.state_map_png_path     = p_map;
                const StatePipelineDiagCode sg_rc = execute_state_runner_01_sys(scfg, spaths, sm);
                if (sg_rc != PASS_STATE_SUCCESS) {
                    std::fprintf(stderr, "[J_system-Solo] G_system 失敗 (%u)\n", static_cast<unsigned>(sg_rc));
                    return static_cast<int>(sg_rc) + 120;
                }

                ExternalManifestQueryST hq{};
                hq.default_celestial_id = bridge.celestial_type;
                hq.default_planet_seed  = bridge.planet_seed;
                hq.default_exotic_flag  = bridge.flag_enable_exotic_singularity;
                hq.default_state_count  = sm.total_states;
                hq.default_planet_name  = meta.dir_name;
                PlanetManifestST pm{};
                execute_external_manifest_runner_01_sys(hq, pm);
                hsys_refresh_manifest_state_count_01_sys(pm, sm.total_states);

                SectorStatesHeaderST sec_h{};
                StateGraphHeaderST grp_h{};
                std::vector<uint16_t> s_vec;
                std::vector<StateRecordST> rec_vec;
                std::vector<StateEdgeST> edg_vec;
                uint64_t raw_b = 0ULL;
                isys_load_g_system_pair_01_fb(spaths.sector_states_bin_path, spaths.state_graph_bin_path,
                                              sec_h, grp_h, s_vec, rec_vec, edg_vec, raw_b);
                UnifiedStateHeaderST uh{};
                std::vector<uint8_t> ubytes;
                isys_pack_unified_state_01_fb(pm, sec_h, grp_h, s_vec, rec_vec, edg_vec, ubytes, uh);
                ust_path = game_dir / pm.unified_state_bin_filename;
                isys_write_file_bytes_ro_01_fb(ust_path, ubytes.data(), ubytes.size(), true);
                jsys_read_ust1_header_01_sys(ust_path, ust_hdr);
                std::filesystem::copy_file(p_map, qa_dir / (file_prefix_w + L"planet_state_map.png"),
                                           std::filesystem::copy_options::overwrite_existing, sub_ec);
            }
        }

        char usb_name[URBAN_FILENAME_BUF_LEN]{};
        format_urban_substrate_filename_st09(ust_hdr.planet_id_dec, ust_hdr.celestial_type, meta.dir_name, usb_name);

        UrbanSubstrateConfigST j_cfg{};
        init_j_system_urban_config_01_sys(
            static_cast<uint8_t>(ust_hdr.celestial_type),
            ust_hdr.celestial_type,
            ust_hdr.grid_width,
            ust_hdr.grid_height,
            ust_hdr.planet_seed,
            ((ust_hdr.flags & UST_FLAG_EXOTIC) != 0U) ? 1U : 0U,
            j_cfg
        );
        UrbanSubstrateRunnerPathsST j_paths{};
        j_paths.ust_bin_path            = ust_path;
        j_paths.border_edges_bin_path   = border_path;
        j_paths.output_usb_bin_path     = game_dir / usb_name;
        j_paths.output_metrics_txt_path  = qa_dir / (file_prefix_w + L"urban_spec_metrics.txt");
        j_paths.output_spec_map_png_path = qa_dir / (file_prefix_w + L"urban_spec_map.png");
        if (have_in_mem_phys) {
            j_paths.in_memory_elev_m_ptr    = solo_elev_buf.data();
            j_paths.in_memory_biome_raw_ptr = solo_biome_buf.data();
            j_paths.in_memory_cell_count    = n_cells;
        }

        UrbanSubstrateMetricsST j_metrics{};
        const UrbanSubstrateDiagCode sj = execute_urban_substrate_runner_01_sys(j_cfg, j_paths, j_metrics);
        if (sj != PASS_URBAN_SUCCESS) {
            std::fprintf(stderr, "[Pipeline] J_system 異常終了 (Diag=%u, RT=%u)\n",
                         static_cast<unsigned>(sj), static_cast<unsigned>(j_metrics.roundtrip_ok));
            return static_cast<int>(sj) + 170;
        }
        std::printf("[J_system-Solo] [%02u] %-16s (Exotic:%u) | ID:%llu | USB2:%llu B (Field:%u B) | States:%u (L:%u S:%u) | Portals:%u | IncircleMean:%.5f | RT:%u RO:%u | %u ms\n",
                    static_cast<unsigned>(j_cfg.celestial_type),
                    meta.name,
                    static_cast<unsigned>(j_cfg.exotic_flag),
                    static_cast<unsigned long long>(j_metrics.planet_id_dec),
                    static_cast<unsigned long long>(j_metrics.usb_bin_bytes),
                    j_metrics.compressed_field_bytes,
                    j_metrics.state_count,
                    j_metrics.land_state_count,
                    j_metrics.sea_state_count,
                    j_metrics.portal_count,
                    static_cast<double>(j_metrics.mean_incircle_norm),
                    static_cast<unsigned>(j_metrics.roundtrip_ok),
                    static_cast<unsigned>(j_metrics.readonly_lock_ok),
                    j_metrics.elapsed_ms);
        return 0;
    }

    std::printf("[Pipeline] 起動: [%u] %s (Seed: 0x%08X, 特異相: %u, Scale: %.2f, 解像度: %ux%u = %u cells)\n",
                bridge.celestial_type, meta.name, bridge.planet_seed,
                bridge.flag_enable_exotic_singularity,
                static_cast<double>(bridge.planet_scale),
                bridge.map_width, bridge.map_height, bridge.total_cell_count);

    // -------------------------------------------------------------------------
    // 2. 全層共有 SoA 物理場バッファ ＆ B_system 作業配列の事前一括確保
    //    (A_system 内でのヒープ確保・std::vector 使用を完全に排除)
    // -------------------------------------------------------------------------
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

    std::vector<uint8_t>  river_edge_mask(total_cells, 0U);

    CelestialPhysicalFieldViewST field{};
    field.nx               = buf_nx.data();
    field.ny               = buf_ny.data();
    field.nz               = buf_nz.data();
    field.lat_mrad         = buf_lat_mrad.data();
    field.lon_mrad         = buf_lon_mrad.data();
    field.substellar_mrad  = buf_substellar_mrad.data();
    field.temp_k           = buf_temp_k.data();
    field.humidity         = buf_humidity.data();
    field.flow_accum       = buf_flow_accum.data();
    field.bedrock_m        = buf_bedrock_m.data();
    field.sediment_m       = buf_sediment_m.data();
    field.thermal_flux     = buf_thermal_flux.data();
    field.radiation_dose   = buf_radiation_dose.data();
    field.elevation_m      = buf_elevation_m.data();
    field.slope_permille   = buf_slope_permille.data();
    field.tidal_stress_kpa = buf_tidal_stress_kpa.data();
    field.aux_metric_m     = buf_aux_metric_m.data();
    field.coastal_dist_m   = buf_coastal_dist_m.data();
    field.biome_id         = buf_biome_id.data();
    field.temperature_u8   = buf_temperature_u8.data();
    field.moisture_u8      = buf_moisture_u8.data();
    field.volcanic_u8      = buf_volcanic_u8.data();
    field.sublimation_u8   = buf_sublimation_u8.data();
    field.radiation_u8     = buf_radiation_u8.data();
    field.downslope_index  = buf_downslope_index.data();
    field.downslope_dir    = buf_downslope_dir.data();
    field.scratch_order_u32= buf_scratch_order_u32.data();
    field.scratch_aux_u32  = buf_scratch_aux_u32.data();
    field.scratch_elev_i16 = buf_scratch_elev_i16.data();
    field.scratch_f32_0    = buf_scratch_f32_0.data();
    field.scratch_f32_1    = buf_scratch_f32_1.data();
    field.scratch_f32_2    = buf_scratch_f32_2.data();
    field.scratch_f32_3    = buf_scratch_f32_3.data();
    field.scratch_u8_0     = buf_scratch_u8_0.data();
    field.scratch_u8_1     = buf_scratch_u8_1.data();
    field.scratch_u8_2     = buf_scratch_u8_2.data();
    field.scratch_u8_3     = buf_scratch_u8_3.data();

    // -------------------------------------------------------------------------
    // 3. Step 1: L00 物理設定構築 -> A_system SYS (純粋物理シミュレーション計算)
    // -------------------------------------------------------------------------
    CelestialSimConfigST      sim_cfg{};
    CelestialRuleSheetUnionST rule_sheets{};
    ExoticRuleSheetST         exotic_rules{};
    init_celestial_sim_config_input_fb(bridge, sim_cfg);
    init_celestial_rule_sheet_input_fb(bridge.celestial_type, rule_sheets, exotic_rules);

    if (run_log.is_open()) {
        run_log << "[A_system] start\n";
        run_log.flush();
    }
    const CelestialSimDiagCode status_a = execute_celestial_pipeline_s03_p01_fb(
        sim_cfg,
        rule_sheets,
        exotic_rules,
        field
    );
    if (run_log.is_open()) {
        run_log << "[A_system] end return=" << static_cast<unsigned>(status_a) << '\n';
        run_log.flush();
    }
    if (status_a != CelestialSimDiagCode::OK) {
        std::fprintf(stderr, "[Pipeline] A_system 異常終了 (診断コード: %u)\n", static_cast<unsigned>(status_a));
        return static_cast<int>(status_a);
    }
    std::printf("[Pipeline] A_system 正常完了 (%ux%u, 総セル数: %u, 河川しきい値: %.2f)\n",
                field.width, field.height, field.total_cells, field.hydrology_flow_threshold);

    // -------------------------------------------------------------------------
    // 4. Step 2: B_system SYS (odd-q 河川エッジ変換 + RAWバイナリ4種 + WebP出力)
    // -------------------------------------------------------------------------
    if (run_log.is_open()) {
        run_log << "[B_system] start\n";
        run_log.flush();
    }
    RawBinHexGeometryST      hex_geom{};
    CelTexConfigSheetST      tex_cfg{};
    CelestialIoOutputSheetST io_sheet{};
    init_b_system_output_input_fb(bridge.celestial_type, hex_geom, tex_cfg, io_sheet);
    if (pos_args.size() > 5U) {
        const int32_t scale_arg = std::atoi(pos_args[5]);
        if (scale_arg < 1 || scale_arg > 64) {
            std::fprintf(stderr, "エラー: tex_scale は 1 〜 64 の範囲で指定してください。(入力値: %d)\n", scale_arg);
            return 2;
        }
        tex_cfg.tex_subpixel_scale = static_cast<uint16_t>(scale_arg);
    }
    uint16_t tex_w = 0U;
    uint16_t tex_h = 0U;
    if (!bsys_resolve_output_tex_dims_01_sys(
            bridge.map_width, bridge.map_height, bridge.celestial_type, tex_cfg.tex_subpixel_scale, tex_w, tex_h)) {
        const uint64_t tex_w_u64 =
            static_cast<uint64_t>(bridge.map_width) * static_cast<uint64_t>(tex_cfg.tex_subpixel_scale);
        const uint64_t tex_h_u64 =
            static_cast<uint64_t>(bridge.map_height) * static_cast<uint64_t>(tex_cfg.tex_subpixel_scale);
        std::fprintf(stderr, "[Pipeline] エラー: テクスチャ解像度 (%llux%llu) が VP8L 上限 (%u) を超過しています。\n",
                     static_cast<unsigned long long>(tex_w_u64),
                     static_cast<unsigned long long>(tex_h_u64),
                     static_cast<unsigned>(CEL_TEX_MAX_VP8L_DIM));
        return static_cast<int>(FAIL_BSYS_OUT_INVALID_DIMENSIONS);
    }
    std::vector<uint8_t> rgba_buffer(
        static_cast<size_t>(static_cast<uint64_t>(tex_w) * static_cast<uint64_t>(tex_h)) * CEL_TEX_RGBA_STRIDE, 0U
    );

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
    if (run_log.is_open()) {
        run_log << "[B_system] end return=" << static_cast<unsigned>(status_b) << '\n';
        run_log.flush();
    }
    if (status_b != PASS_BSYS_OUT_SUCCESS) {
        bridge.pipeline_status_code = static_cast<uint8_t>(status_b);
        std::fprintf(stderr, "[Pipeline] B_system 異常終了 (Runner=%u, RawBin=%u, TexComp=%u)\n",
                     static_cast<unsigned>(status_b),
                     static_cast<unsigned>(out_report.raw_bin_diag_code),
                     static_cast<unsigned>(out_report.tex_comp_diag_code));
        return static_cast<int>(status_b);
    }
    std::printf("[Pipeline] B_system 正常完了 (Tex: %ux%u [x%u], WebP: %llu bytes, RiverPx: %u, FlarePx: %u)\n",
                out_report.tex_comp_report.width,
                out_report.tex_comp_report.height,
                tex_cfg.tex_subpixel_scale,
                static_cast<unsigned long long>(out_report.tex_comp_report.webp_bytes_written),
                out_report.tex_comp_report.river_pixel_count,
                out_report.tex_comp_report.flare_pixel_count);

    // -------------------------------------------------------------------------
    // 5. Step 3: C_system SYS (Blender 3Dジオラマ構築・半透明海面・GLB出力)
    // -------------------------------------------------------------------------
    BlenderPipelineConfigST bld_cfg{};
    ProcessRunnerConfigST runner_cfg{};
    init_c_system_process_input_fb(
        bridge.celestial_type, runner_cfg, io_sheet, tex_cfg.tex_subpixel_scale,
        bridge.map_width, bridge.map_height
    );

    LodMetricsReportST lod_metrics{};
    uint32_t           lod_elapsed_ms = 0U;
    std::string        lod_glb_src_path;
    std::string        lod_webp_src_path;
    std::string        lod_metrics_src_path;
    std::string        lod_preview_src_path;
    std::string        lod_closeup_src_path;
    bool               ran_lod = false;

    if (enable_glb) {
        if (run_log.is_open()) {
            run_log << "[C_system] start\n";
            run_log.flush();
        }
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
        bld_cfg.flag_export_final_glb           = bridge.flag_export_final_glb;
        bld_cfg.flag_handshake_verified         = 0U;
        bld_cfg.pipeline_diag_code              = 0U;

        const BlenderPipelineDiagCode status_c = execute_process_runner_01_sys(bld_cfg, runner_cfg);

        bridge.exec_elapsed_time_ms = bld_cfg.exec_elapsed_time_ms;
        bridge.exit_code            = bld_cfg.exit_code;
        bridge.handshake_stage      = bld_cfg.handshake_stage;
        bridge.pipeline_status_code = static_cast<uint8_t>(status_c);

        if (run_log.is_open()) {
            run_log << "[C_system] end return=" << static_cast<unsigned>(status_c)
                    << " blender_exit=" << static_cast<unsigned>(bld_cfg.exit_code)
                    << " stage=" << static_cast<unsigned>(bld_cfg.handshake_stage) << '\n';
            run_log.flush();
        }

        if (status_c != PASS_BLD_PIPELINE_SUCCESS) {
            std::fprintf(stderr, "[Pipeline] C_system 異常終了 (Diag=%u, ExitCode=%u, Stage=%u)\n",
                         static_cast<unsigned>(status_c),
                         static_cast<unsigned>(bld_cfg.exit_code),
                         static_cast<unsigned>(bld_cfg.handshake_stage));
            return static_cast<int>(status_c);
        }

        std::printf("[Pipeline] 全工程正常完了 (Blender所要時間: %u ms, Stage: %u, Verified: %u)\n",
                    bridge.exec_elapsed_time_ms,
                    bridge.handshake_stage,
                    bld_cfg.flag_handshake_verified);
    } else {
        std::printf("[Pipeline] C_system / E_system スキップ (--no-glb)\n");
        if (run_log.is_open()) {
            run_log << "[C_system] skipped --no-glb\n";
            run_log.flush();
        }
    }

    // -------------------------------------------------------------------------
    // 6. Step 4: F_system SYS (6セクタ非六角形分割・全8種自然境界エッジバイナリ生成)
    // -------------------------------------------------------------------------
    if (run_log.is_open()) {
        run_log << "[F_system] start\n";
        run_log.flush();
    }
    NaturalBorderConfigST  border_cfg{};
    BorderRunnerPathsST    border_paths{};
    NaturalBorderMetricsST border_metrics{};
    init_f_system_border_input_fb(bridge, io_sheet, border_cfg, border_paths);
    const BorderPipelineDiagCode status_f = execute_border_runner_01_sys(border_cfg, border_paths, border_metrics);
    if (run_log.is_open()) {
        run_log << "[F_system] end return=" << static_cast<unsigned>(status_f)
                << " bytes=" << static_cast<unsigned long long>(border_metrics.bytes_written)
                << " regions=" << border_metrics.total_regions
                << " sym_err=" << border_metrics.symmetry_errors
                << " elapsed_ms=" << border_metrics.elapsed_ms << '\n';
        run_log.flush();
    }
    if (status_f != PASS_BORDER_SUCCESS) {
        std::fprintf(stderr, "[Pipeline] F_system 異常終了 (Diag=%u, SymErr=%u)\n",
                     static_cast<unsigned>(status_f),
                     border_metrics.symmetry_errors);
        return static_cast<int>(status_f);
    }
    std::printf("[Pipeline] F_system 正常完了 (EdgesBin: %llu bytes, Regions: %u [Land:%u, Ocean:%u], SplitCells: %u [2p:%u, 3p+:%u], RiverSpk: %u, ValleySpk: %u [Pruned:%u], Esc: %u, Ridge: %u, BN: %u, SymErr: %u, %u ms)\n",
                static_cast<unsigned long long>(border_metrics.bytes_written),
                border_metrics.total_regions,
                border_metrics.land_regions,
                border_metrics.ocean_regions,
                border_metrics.split_cells_total,
                border_metrics.split_cells_2piece,
                border_metrics.split_cells_3plus,
                border_metrics.count_major_river_spokes,
                border_metrics.count_deep_valley_spokes,
                border_metrics.count_valley_whiskers_pruned,
                border_metrics.count_escarpment_outer,
                border_metrics.count_ridge_outer,
                border_metrics.count_bottleneck_outer,
                border_metrics.symmetry_errors,
                border_metrics.elapsed_ms);

    // -------------------------------------------------------------------------
    // 7. Step 5: G_system SYS (プロシージャル・ステート分割・グラフバイナリ生成)
    // -------------------------------------------------------------------------
    if (run_log.is_open()) {
        run_log << "[G_system] start\n";
        run_log.flush();
    }
    StatePartitionConfigST  state_cfg{};
    StateRunnerPathsST      state_paths{};
    StatePartitionMetricsST state_metrics{};
    init_g_system_state_input_fb(
        bridge, io_sheet, border_cfg, border_paths, state_cfg, state_paths, tex_cfg.tex_subpixel_scale
    );
    char pid_hex_u8[9]{};
    format_planet_id_hex_st07(state_cfg.planet_id, pid_hex_u8);
    std::string pid_glb_out_path;

    const StatePipelineDiagCode status_g = execute_state_runner_01_sys(state_cfg, state_paths, state_metrics);
    if (run_log.is_open()) {
        run_log << "[G_system] end return=" << static_cast<unsigned>(status_g)
                << " planet_id=0x" << pid_hex_u8
                << " rt=" << static_cast<unsigned>(state_metrics.roundtrip_verified)
                << " sec_bytes=" << static_cast<unsigned long long>(state_metrics.sector_states_bytes_written)
                << " graph_bytes=" << static_cast<unsigned long long>(state_metrics.state_graph_bytes_written)
                << " map_png_bytes=" << static_cast<unsigned long long>(state_metrics.state_map_png_bytes_written)
                << " overlay_webp_bytes=" << static_cast<unsigned long long>(state_metrics.border_overlay_webp_bytes_written)
                << " states=" << state_metrics.total_states
                << " land=" << state_metrics.land_states
                << " sea=" << state_metrics.sea_states
                << " edges=" << state_metrics.total_graph_edges
                << " flat_split=" << state_metrics.non_spoke_split_cells
                << " mix_err=" << state_metrics.land_sea_mix_errors
                << " disconn=" << state_metrics.disconnected_states
                << " zero_intact=" << state_metrics.zero_intact_land_states
                << " elapsed_ms=" << state_metrics.elapsed_ms << '\n';
        run_log.flush();
    }
    if (status_g != PASS_STATE_SUCCESS) {
        std::fprintf(stderr, "[Pipeline] G_system 異常終了 (Diag=%u, MixErr=%u, Disconn=%u, FlatSplit=%u, ZeroIntact=%u)\n",
                     static_cast<unsigned>(status_g),
                     state_metrics.land_sea_mix_errors,
                     state_metrics.disconnected_states,
                     state_metrics.non_spoke_split_cells,
                     state_metrics.zero_intact_land_states);
        return static_cast<int>(status_g) + 120;
    }
    std::printf("[Pipeline] G_system 正常完了 (PlanetID: 0x%08X, States: %u [Land:%u (Isl:%u), Sea:%u (Coast:%u, Open:%u)], Edges: %u [L-L:%u, L-S:%u, S-S:%u], IntactLand: %u, SplitCells: %u [FlatErr:%u], Audit:%u [Mix:%u, Dis:%u, ZI:%u, RT:%u], SecBin:%llu B, GraphBin:%llu B, MapPng:%llu B, OverlayWebP:%ux%u [%llu B], %u ms)\n",
                state_metrics.planet_id,
                state_metrics.total_states,
                state_metrics.land_states,
                state_metrics.isolated_island_states,
                state_metrics.sea_states,
                state_metrics.coastal_sea_states,
                state_metrics.open_ocean_states,
                state_metrics.total_graph_edges,
                state_metrics.land_land_edges,
                state_metrics.land_sea_edges,
                state_metrics.sea_sea_edges,
                state_metrics.intact_land_hexes,
                state_metrics.split_cells_total,
                state_metrics.non_spoke_split_cells,
                static_cast<unsigned>(state_metrics.audit_passed),
                state_metrics.land_sea_mix_errors,
                state_metrics.disconnected_states,
                state_metrics.zero_intact_land_states,
                static_cast<unsigned>(state_metrics.roundtrip_verified),
                static_cast<unsigned long long>(state_metrics.sector_states_bytes_written),
                static_cast<unsigned long long>(state_metrics.state_graph_bytes_written),
                static_cast<unsigned long long>(state_metrics.state_map_png_bytes_written),
                state_metrics.border_overlay_width,
                state_metrics.border_overlay_height,
                static_cast<unsigned long long>(state_metrics.border_overlay_webp_bytes_written),
                state_metrics.elapsed_ms);

    // -------------------------------------------------------------------------
    // 7.5 Step 5.5: E_system SYS (F+G 境界保護 3D 削減・スケールダウン・ネイティブ GLB 出力)
    // -------------------------------------------------------------------------
    if (enable_glb && enable_lod && bridge.flag_export_final_glb != 0U) {
        ran_lod = true;
        const int lod_rc = run_lod_stage(
            runner_cfg.dio_cfg.final_glb_path,
            border_paths.border_edges_bin_path,
            state_paths.sector_states_bin_path.c_str(),
            lod_metrics,
            lod_elapsed_ms,
            lod_glb_src_path,
            lod_webp_src_path,
            lod_metrics_src_path,
            lod_preview_src_path,
            lod_closeup_src_path
        );
        if (lod_rc != 0) {
            return lod_rc;
        }
    }
    if (enable_glb) {
        const std::string src_glb = ran_lod ? lod_glb_src_path : std::string(runner_cfg.dio_cfg.final_glb_path);
        if (!src_glb.empty() && (!(!ran_lod && bridge.flag_export_final_glb == 0U))) {
            pid_glb_out_path = std::string("output/img/planet_") + pid_hex_u8 + "_diorama.glb";
            std::error_code cp_glb_ec;
            std::filesystem::create_directories("output/img", cp_glb_ec);
            std::filesystem::copy_file(src_glb, pid_glb_out_path, std::filesystem::copy_options::overwrite_existing, cp_glb_ec);
        }
    }

    // -------------------------------------------------------------------------
    // 8. Step 6: H_system SYS (外部マニフェスト参照・ファイル名規約確定)
    // -------------------------------------------------------------------------
    ExternalManifestQueryST h_query{};
    h_query.default_celestial_id = static_cast<uint16_t>(bridge.celestial_type);
    h_query.default_planet_seed  = bridge.planet_seed;
    h_query.default_exotic_flag  = bridge.flag_enable_exotic_singularity;
    h_query.default_state_count  = state_metrics.total_states;
    h_query.default_planet_name  = meta.dir_name;
    PlanetManifestST planet_manifest{};
    const ManifestPackDiagCode status_h = execute_external_manifest_runner_01_sys(h_query, planet_manifest);
    if (status_h != PASS_PACK_SUCCESS) {
        std::fprintf(stderr, "[Pipeline] H_system 異常終了 (Diag=%u)\n", static_cast<unsigned>(status_h));
        return static_cast<int>(status_h) + 140;
    }
    hsys_refresh_manifest_state_count_01_sys(planet_manifest, state_metrics.total_states);
    std::printf("[Pipeline] H_system 正常完了 (PlanetID_Dec: %llu, P%02u, Name: %s, External: %u, Split: %s, Packed: %s, StateBin: %s, BorderTex: %s)\n",
                static_cast<unsigned long long>(planet_manifest.planet_id_dec),
                static_cast<unsigned>(planet_manifest.celestial_num),
                planet_manifest.planet_name,
                static_cast<unsigned>(planet_manifest.loaded_from_external),
                planet_manifest.split_glb_filename,
                planet_manifest.packed_glb_filename,
                planet_manifest.unified_state_bin_filename,
                planet_manifest.border_texture_filename);

    std::string active_pkg_glb;
    if (package_glb_path != nullptr && package_glb_path[0] != '\0') {
        active_pkg_glb = package_glb_path;
    } else if (!pid_glb_out_path.empty()) {
        active_pkg_glb = pid_glb_out_path;
    }

    AssetPackagerMetricsST pack_metrics{};
    bool ran_packager = false;
    auto run_packager_into_dir = [&](const std::filesystem::path& game_out_dir) -> int {
        if (active_pkg_glb.empty()) {
            return 0;
        }
        AssetPackagerPathsST pack_paths{};
        pack_paths.input_glb_path                 = active_pkg_glb;
        pack_paths.input_sector_states_bin_path   = state_paths.sector_states_bin_path;
        pack_paths.input_state_graph_bin_path     = state_paths.state_graph_bin_path;
        pack_paths.input_border_overlay_webp_path = (state_cfg.flag_export_border_overlay_webp != 0U)
                                                        ? state_paths.border_overlay_webp_path
                                                        : std::string("");
        pack_paths.output_game_dir                = game_out_dir.string();
        pack_paths.enable_readonly_lock           = 1U;

        const ManifestPackDiagCode status_i = execute_asset_packager_runner_01_sys(
            planet_manifest, pack_paths, pack_metrics
        );
        if (run_log.is_open()) {
            run_log << "[I_system] end return=" << static_cast<unsigned>(status_i)
                    << " split_glb=" << static_cast<unsigned long long>(pack_metrics.split_glb_bytes)
                    << " ust_bin=" << static_cast<unsigned long long>(pack_metrics.unified_bin_bytes)
                    << " packed_glb=" << static_cast<unsigned long long>(pack_metrics.packed_glb_bytes)
                    << " rle=" << pack_metrics.rle_pair_count
                    << " rt=" << static_cast<unsigned>(pack_metrics.split_roundtrip_ok)
                    << "/" << static_cast<unsigned>(pack_metrics.packed_roundtrip_ok)
                    << "/" << static_cast<unsigned>(pack_metrics.cross_match_ok) << '\n';
            run_log.flush();
        }
        if (status_i != PASS_PACK_SUCCESS) {
            std::fprintf(stderr, "[Pipeline] I_system 異常終了 (Diag=%u, RT=%u/%u/%u)\n",
                         static_cast<unsigned>(status_i),
                         static_cast<unsigned>(pack_metrics.split_roundtrip_ok),
                         static_cast<unsigned>(pack_metrics.packed_roundtrip_ok),
                         static_cast<unsigned>(pack_metrics.cross_match_ok));
            return static_cast<int>(status_i) + 150;
        }
        ran_packager = true;
        const unsigned long long pat1_total =
            static_cast<unsigned long long>(pack_metrics.split_glb_bytes + pack_metrics.unified_bin_bytes);
        std::printf("[Pipeline] I_system 正常完了 (Pat1: %llu+%llu=%llu B, Pat2: %llu B, RawState: %llu B, RLE: %u pairs, BorderTex: %llu B, RT: %u/%u/%u, %u ms)\n",
                    static_cast<unsigned long long>(pack_metrics.split_glb_bytes),
                    static_cast<unsigned long long>(pack_metrics.unified_bin_bytes),
                    pat1_total,
                    static_cast<unsigned long long>(pack_metrics.packed_glb_bytes),
                    static_cast<unsigned long long>(pack_metrics.raw_state_bytes),
                    pack_metrics.rle_pair_count,
                    static_cast<unsigned long long>(pack_metrics.border_tex_bytes),
                    static_cast<unsigned>(pack_metrics.split_roundtrip_ok),
                    static_cast<unsigned>(pack_metrics.packed_roundtrip_ok),
                    static_cast<unsigned>(pack_metrics.cross_match_ok),
                    pack_metrics.elapsed_ms);
        return 0;
    };

    if (!enable_archive && !active_pkg_glb.empty()) {
        const std::filesystem::path solo_out =
            (package_out_dir != nullptr && package_out_dir[0] != '\0')
                ? std::filesystem::path(package_out_dir)
                : std::filesystem::path("output/package");
        const int rc_i = run_packager_into_dir(solo_out);
        if (rc_i != 0) return rc_i;
    }

    if (enable_archive) {
        char folder_buf[96]{};
        if (bridge.flag_enable_exotic_singularity != 0U) {
            std::snprintf(folder_buf, sizeof(folder_buf), "%02u_%s_exotic",
                          static_cast<unsigned>(bridge.celestial_type), meta.dir_name);
        } else {
            std::snprintf(folder_buf, sizeof(folder_buf), "%02u_%s",
                          static_cast<unsigned>(bridge.celestial_type), meta.dir_name);
        }
        const std::filesystem::path archive_dir =
            std::filesystem::path("output/World_Map_Tool_output") / folder_buf;

        std::error_code arc_ec;
        if (std::filesystem::exists(archive_dir, arc_ec)) {
            if (!std::filesystem::is_directory(archive_dir, arc_ec) || arc_ec) {
                std::fprintf(stderr, "[Pipeline] エラー: アーカイブ出力先がディレクトリではありません: %s\n",
                             archive_dir.string().c_str());
                return 90;
            }
            for (const auto& entry : std::filesystem::directory_iterator(archive_dir, arc_ec)) {
                if (arc_ec) {
                    std::fprintf(stderr, "[Pipeline] エラー: アーカイブ走査失敗: %s (%s)\n",
                                 archive_dir.string().c_str(), arc_ec.message().c_str());
                    return 91;
                }
                const std::string fname = entry.path().filename().string();
                if (fname.rfind(".tmp.", 0U) == 0U) {
                    continue;
                }
                std::error_code perm_ec;
                if (std::filesystem::is_directory(entry.path(), perm_ec)) {
                    for (const auto& sub : std::filesystem::recursive_directory_iterator(
                             entry.path(),
                             std::filesystem::directory_options::skip_permission_denied,
                             perm_ec)) {
                        std::filesystem::permissions(
                            sub.path(), std::filesystem::perms::owner_write,
                            std::filesystem::perm_options::add, perm_ec
                        );
                    }
                }
                std::filesystem::permissions(
                    entry.path(), std::filesystem::perms::owner_write,
                    std::filesystem::perm_options::add, perm_ec
                );
                std::filesystem::remove_all(entry.path(), arc_ec);
                if (arc_ec) {
                    std::fprintf(stderr, "[Pipeline] エラー: 旧アーカイブ削除失敗: %s (%s)\n",
                                 entry.path().string().c_str(), arc_ec.message().c_str());
                    return 92;
                }
            }
        }
        const std::filesystem::path game_dir = archive_dir / "game";
        const std::filesystem::path qa_dir   = archive_dir / "qa";
        if (arc_ec ||
            (!std::filesystem::create_directories(game_dir, arc_ec) && arc_ec) ||
            (!std::filesystem::create_directories(qa_dir, arc_ec) && arc_ec)) {
            std::fprintf(stderr, "[Pipeline] エラー: アーカイブフォルダ作成失敗: %s (%s)\n",
                         archive_dir.string().c_str(), arc_ec.message().c_str());
            return 93;
        }

        if (!active_pkg_glb.empty()) {
            const int rc_i = run_packager_into_dir(game_dir);
            if (rc_i != 0) return rc_i;
        }

        wchar_t prefix_w_buf[16]{};
        std::swprintf(prefix_w_buf, 16U, L"\u5929\u4F53%02u_", static_cast<unsigned>(bridge.celestial_type));
        const std::wstring file_prefix_w(prefix_w_buf);
        char prefix_u8[24]{};
        std::snprintf(prefix_u8, sizeof(prefix_u8), "天体%02u_", static_cast<unsigned>(bridge.celestial_type));

        UrbanSubstrateMetricsST urban_metrics{};
        bool ran_urban = false;
        char usb_fname[URBAN_FILENAME_BUF_LEN]{};
        if (ran_packager) {
            format_urban_substrate_filename_st09(
                planet_manifest.planet_id_dec, planet_manifest.celestial_num,
                planet_manifest.planet_name, usb_fname
            );
            UrbanSubstrateConfigST urban_cfg{};
            init_j_system_urban_config_01_sys(
                bridge.celestial_type,
                planet_manifest.celestial_num,
                bridge.map_width,
                bridge.map_height,
                bridge.planet_seed,
                bridge.flag_enable_exotic_singularity,
                urban_cfg
            );
            UrbanSubstrateRunnerPathsST urban_paths{};
            urban_paths.ust_bin_path            = game_dir / planet_manifest.unified_state_bin_filename;
            urban_paths.border_edges_bin_path   = border_paths.border_edges_bin_path;
            urban_paths.in_memory_elev_m_ptr    = buf_elevation_m.data();
            urban_paths.in_memory_biome_raw_ptr = buf_biome_id.data();
            urban_paths.in_memory_cell_count    = total_cells;
            urban_paths.output_usb_bin_path      = game_dir / usb_fname;
            urban_paths.output_metrics_txt_path  = qa_dir / (file_prefix_w + L"urban_spec_metrics.txt");
            urban_paths.output_spec_map_png_path = qa_dir / (file_prefix_w + L"urban_spec_map.png");

            const UrbanSubstrateDiagCode status_j = execute_urban_substrate_runner_01_sys(
                urban_cfg, urban_paths, urban_metrics
            );
            if (run_log.is_open()) {
                run_log << "[J_system] end return=" << static_cast<unsigned>(status_j)
                        << " usb_bytes=" << static_cast<unsigned long long>(urban_metrics.usb_bin_bytes)
                        << " field_bytes=" << urban_metrics.compressed_field_bytes
                        << " states=" << urban_metrics.state_count
                        << " portals=" << urban_metrics.portal_count
                        << " rt=" << static_cast<unsigned>(urban_metrics.roundtrip_ok)
                        << " elapsed_ms=" << urban_metrics.elapsed_ms << '\n';
                run_log.flush();
            }
            if (status_j != PASS_URBAN_SUCCESS) {
                std::fprintf(stderr, "[Pipeline] J_system 異常終了 (Diag=%u, RT=%u)\n",
                             static_cast<unsigned>(status_j),
                             static_cast<unsigned>(urban_metrics.roundtrip_ok));
                return static_cast<int>(status_j) + 170;
            }
            ran_urban = true;
            std::printf("[Pipeline] J_system 正常完了 (USB2: %llu B [Field:%u B], States: %u, Portals: %u, RT: %u, %u ms)\n",
                        static_cast<unsigned long long>(urban_metrics.usb_bin_bytes),
                        urban_metrics.compressed_field_bytes,
                        urban_metrics.state_count,
                        urban_metrics.portal_count,
                        static_cast<unsigned>(urban_metrics.roundtrip_ok),
                        urban_metrics.elapsed_ms);
        }

        std::wstring pid_whex(8U, L'0');
        for (size_t i = 0U; i < 8U; ++i) {
            pid_whex[i] = static_cast<wchar_t>(pid_hex_u8[i]);
        }
        const std::string  sec_arc_u8  = std::string("planet_") + pid_hex_u8 + "_sector_states.bin";
        const std::string  grp_arc_u8  = std::string("planet_") + pid_hex_u8 + "_state_graph.bin";
        const std::wstring sec_arc_w   = L"planet_" + pid_whex + L"_sector_states.bin";
        const std::wstring grp_arc_w   = L"planet_" + pid_whex + L"_state_graph.bin";

        const std::filesystem::path seed_info_dst = qa_dir / (file_prefix_w + L"seed_info.txt");
        {
            std::ofstream ofs(seed_info_dst, std::ios::out | std::ios::trunc);
            if (!ofs.is_open()) {
                std::fprintf(stderr, "[Pipeline] エラー: %sseed_info.txt 書き出し失敗\n", prefix_u8);
                return 94;
            }
            char hex_seed[16]{};
            std::snprintf(hex_seed, sizeof(hex_seed), "0x%08X", static_cast<unsigned>(bridge.planet_seed));
            ofs << "================================================================================\n";
            ofs << " World_Map_Tool 本番アーカイブ情報 (seed_info.txt)\n";
            ofs << "================================================================================\n";
            ofs << "Status            : PASS (exit_code=0)\n";
            ofs << "Celestial ID      : " << static_cast<unsigned>(bridge.celestial_type) << "\n";
            ofs << "Celestial Name    : " << meta.name << "\n";
            ofs << "Archive Folder    : " << folder_buf << "\n";
            ofs << "Description       : " << meta.desc << "\n";
            ofs << "Seed              : " << hex_seed << " (" << bridge.planet_seed << ")\n";
            ofs << "Planet ID (Hex)   : 0x" << pid_hex_u8 << "\n";
            ofs << "Planet ID (Dec)   : " << static_cast<unsigned long long>(planet_manifest.planet_id_dec) << "\n";
            ofs << "Exotic Singularity: " << static_cast<unsigned>(bridge.flag_enable_exotic_singularity) << "\n";
            ofs << "Grid Resolution   : " << bridge.map_width << " x " << bridge.map_height
                << " (" << bridge.total_cell_count << " cells, flat-top row-stagger 148x125.8km, 222x62.9km pitch)\n";
            ofs << "Texture Scale     : x" << tex_cfg.tex_subpixel_scale
                << " (" << out_report.tex_comp_report.width << " x " << out_report.tex_comp_report.height << ")\n";
            ofs << "Planet Scale      : " << bridge.planet_scale << "\n";
            ofs << "C_system Elapsed  : " << (enable_glb ? (std::to_string(bridge.exec_elapsed_time_ms) + " ms") : "SKIPPED") << "\n";
            ofs << "E_system (LOD)    : " << (ran_lod ? (std::to_string(lod_elapsed_ms) + " ms") : "SKIPPED") << "\n";
            ofs << "F_system (Borders): " << border_metrics.elapsed_ms << " ms (" << border_metrics.bytes_written << " bytes, Regions: " << border_metrics.total_regions << ", SymErr: " << border_metrics.symmetry_errors << ")\n";
            ofs << "G_system (States) : " << state_metrics.elapsed_ms << " ms (" << state_metrics.sector_states_bytes_written << "+" << state_metrics.state_graph_bytes_written
                << " bytes, PlanetID: 0x" << pid_hex_u8 << ", States: " << state_metrics.total_states << " [Land:" << state_metrics.land_states << ", Sea:" << state_metrics.sea_states
                << "], Edges: " << state_metrics.total_graph_edges << ", Overlay: " << state_metrics.border_overlay_width << "x" << state_metrics.border_overlay_height
                << " [" << state_metrics.border_overlay_webp_bytes_written << " B], Audit: PASS [FlatErr:" << state_metrics.non_spoke_split_cells
                << ", Mix:" << state_metrics.land_sea_mix_errors << ", Dis:" << state_metrics.disconnected_states << ", RT:" << static_cast<unsigned>(state_metrics.roundtrip_verified) << "])\n";
            ofs << "H_system (Manif)  : P" << (planet_manifest.celestial_num < 10U ? "0" : "") << planet_manifest.celestial_num
                << ", ID_Dec=" << static_cast<unsigned long long>(planet_manifest.planet_id_dec)
                << ", External=" << static_cast<unsigned>(planet_manifest.loaded_from_external) << "\n";
            if (ran_packager) {
                const unsigned long long p1_tot =
                    static_cast<unsigned long long>(pack_metrics.split_glb_bytes + pack_metrics.unified_bin_bytes);
                ofs << "I_system (Pack)   : " << pack_metrics.elapsed_ms << " ms (Pat1: "
                    << pack_metrics.split_glb_bytes << "+" << pack_metrics.unified_bin_bytes << "=" << p1_tot
                    << " B, Pat2: " << pack_metrics.packed_glb_bytes << " B, RawState: " << pack_metrics.raw_state_bytes
                    << " B, RLE: " << pack_metrics.rle_pair_count << " pairs, RT: "
                    << static_cast<unsigned>(pack_metrics.split_roundtrip_ok) << "/"
                    << static_cast<unsigned>(pack_metrics.packed_roundtrip_ok) << "/"
                    << static_cast<unsigned>(pack_metrics.cross_match_ok) << ")\n";
            }
            if (ran_urban) {
                ofs << "J_system (Urban)  : " << urban_metrics.elapsed_ms << " ms (USB2: "
                    << urban_metrics.usb_bin_bytes << " B [Field:" << urban_metrics.compressed_field_bytes
                    << " B], States:" << urban_metrics.state_count
                    << ", Portals:" << urban_metrics.portal_count
                    << ", IncircleMean:" << urban_metrics.mean_incircle_norm
                    << ", RT:" << static_cast<unsigned>(urban_metrics.roundtrip_ok) << ")\n";
            }
            ofs << "Archive Mode      : " << (ran_lod ? "Scaled-Down (E_system)" : "Real-Scale (C_system)") << "\n";
            if (ran_lod) {
                ofs << "LOD ScaleK        : " << lod_metrics.applied_scale_k << "\n";
                ofs << "LOD BBox (u)      : " << lod_metrics.after_bbox_x << " x "
                    << lod_metrics.after_bbox_y << " x " << lod_metrics.after_bbox_z << "\n";
                ofs << "LOD Texture       : " << lod_metrics.after_tex_w << " x " << lod_metrics.after_tex_h << "\n";
                ofs << "LOD Tris          : " << lod_metrics.before_tris << " -> " << lod_metrics.after_tris
                    << " (Ocean: " << lod_metrics.before_ocean_tris << " -> " << lod_metrics.after_ocean_tris << ")\n";
                ofs << "LOD Locked Audit  : Verts=" << lod_metrics.audit_locked_verts
                    << ", Edges=" << lod_metrics.audit_locked_edges
                    << ", MaxDisp=" << lod_metrics.audit_max_locked_disp
                    << ", NM=" << lod_metrics.audit_non_manifold_edges
                    << ", Dup=" << lod_metrics.audit_duplicate_faces << "\n";
                ofs << "LOD Draco         : " << static_cast<unsigned>(lod_metrics.draco_verified) << "\n";
                ofs << "LOD GLB Size      : " << lod_metrics.after_glb_bytes << " bytes (Raw: "
                    << lod_metrics.before_glb_bytes << " bytes)\n";
            }
            if (ran_packager) {
                ofs << "\n[Game Package (game/)]\n";
                ofs << "- game/" << planet_manifest.split_glb_filename << "\n";
                ofs << "- game/" << planet_manifest.unified_state_bin_filename << "\n";
                ofs << "- game/" << planet_manifest.packed_glb_filename << "\n";
                if (pack_metrics.border_tex_bytes > 0ULL) {
                    ofs << "- game/" << planet_manifest.border_texture_filename << "\n";
                }
                if (ran_urban) {
                    ofs << "- game/" << usb_fname << "\n";
                }
            }
            ofs << "\n[QA Artifacts (qa/)]\n";
            ofs << "- qa/" << prefix_u8 << "seed_info.txt\n";
            ofs << "- qa/" << prefix_u8 << "planet_texture.webp\n";
            ofs << "- qa/" << prefix_u8 << "planet_border_edges.bin\n";
            ofs << "- qa/" << prefix_u8 << sec_arc_u8 << "\n";
            ofs << "- qa/" << prefix_u8 << grp_arc_u8 << "\n";
            if (state_cfg.flag_export_state_map_png != 0U) {
                ofs << "- qa/" << prefix_u8 << "planet_state_map.png\n";
            }
            if (ran_urban) {
                ofs << "- qa/" << prefix_u8 << "urban_spec_metrics.txt\n";
                ofs << "- qa/" << prefix_u8 << "urban_spec_map.png\n";
            }
            if (ran_lod) {
                if (lod_images) {
                    ofs << "- qa/" << prefix_u8 << "planet_diorama_preview.png\n";
                    ofs << "- qa/" << prefix_u8 << "planet_diorama_closeup.png\n";
                }
                ofs << "- qa/" << prefix_u8 << "lod_metrics.txt\n";
            } else if (enable_glb) {
                if (bridge.flag_export_verification_images != 0U) {
                    ofs << "- qa/" << prefix_u8 << "planet_diorama_preview.png\n";
                    if (runner_cfg.dio_cfg.flag_enable_closeup_png != 0U) {
                        ofs << "- qa/" << prefix_u8 << "planet_diorama_closeup.png\n";
                    }
                }
            }
            ofs << "\n[Reproduction Command]\n";
            ofs << ".\\World_Map_Tool.exe " << static_cast<unsigned>(bridge.celestial_type)
                << " " << hex_seed << " " << static_cast<unsigned>(bridge.flag_enable_exotic_singularity)
                << " " << bridge.map_width << " " << bridge.map_height << " "
                << tex_cfg.tex_subpixel_scale << "\n";
            ofs << "================================================================================\n";
            ofs.flush();
            if (!ofs.good()) {
                std::fprintf(stderr, "[Pipeline] エラー: %sseed_info.txt 書き込み完了確認に失敗\n", prefix_u8);
                return 94;
            }
        }

        auto copy_required_artifact = [&](const char* src_cstr, const wchar_t* dst_wname, const char* dst_dbg) -> bool {
            if (src_cstr == nullptr || src_cstr[0] == '\0') {
                std::fprintf(stderr, "[Pipeline] エラー: コピー元パスが不正です (%s%s)\n", prefix_u8, dst_dbg);
                return false;
            }
            const std::filesystem::path src_p(src_cstr);
            const std::filesystem::path dst_p = qa_dir / (file_prefix_w + dst_wname);
            std::error_code cp_ec;
            if (!std::filesystem::exists(src_p, cp_ec) || cp_ec) {
                std::fprintf(stderr, "[Pipeline] エラー: 成果物不在: %s\n", src_p.string().c_str());
                return false;
            }
            if (!std::filesystem::copy_file(src_p, dst_p, std::filesystem::copy_options::overwrite_existing, cp_ec) || cp_ec) {
                std::fprintf(stderr, "[Pipeline] エラー: 成果物コピー失敗: %s -> %s%s (%s)\n",
                             src_p.string().c_str(), prefix_u8, dst_dbg, cp_ec.message().c_str());
                return false;
            }
            const uintmax_t fsz = std::filesystem::file_size(dst_p, cp_ec);
            if (cp_ec || fsz == 0U) {
                std::fprintf(stderr, "[Pipeline] エラー: コピー後ファイルサイズ検証失敗: %s%s\n", prefix_u8, dst_dbg);
                return false;
            }
            return true;
        };

        unsigned copied_count = 1U; // seed_info.txt
        if (!copy_required_artifact(border_paths.border_edges_bin_path, L"planet_border_edges.bin", "planet_border_edges.bin")) return 95;
        ++copied_count;
        if (!copy_required_artifact(state_paths.sector_states_bin_path.c_str(), sec_arc_w.c_str(), sec_arc_u8.c_str())) return 95;
        ++copied_count;
        if (!copy_required_artifact(state_paths.state_graph_bin_path.c_str(), grp_arc_w.c_str(), grp_arc_u8.c_str())) return 95;
        ++copied_count;
        if (state_cfg.flag_export_state_map_png != 0U) {
            if (!copy_required_artifact(state_paths.state_map_png_path.c_str(), L"planet_state_map.png", "planet_state_map.png")) return 95;
            ++copied_count;
        }
        if (ran_lod) {
            if (!copy_required_artifact(lod_webp_src_path.c_str(), L"planet_texture.webp", "planet_texture.webp")) return 95;
            ++copied_count;
            if (lod_images) {
                if (!copy_required_artifact(lod_preview_src_path.c_str(), L"planet_diorama_preview.png", "planet_diorama_preview.png")) return 95;
                ++copied_count;
                if (!copy_required_artifact(lod_closeup_src_path.c_str(), L"planet_diorama_closeup.png", "planet_diorama_closeup.png")) return 95;
                ++copied_count;
            }
            if (!copy_required_artifact(lod_metrics_src_path.c_str(), L"lod_metrics.txt", "lod_metrics.txt")) return 95;
            ++copied_count;
        } else if (enable_glb) {
            if (!copy_required_artifact(io_sheet.planet_texture_webp_path, L"planet_texture.webp", "planet_texture.webp")) return 95;
            ++copied_count;
            if (bridge.flag_export_verification_images != 0U) {
                if (!copy_required_artifact(runner_cfg.dio_cfg.verification_png_path, L"planet_diorama_preview.png", "planet_diorama_preview.png")) return 95;
                ++copied_count;
                if (runner_cfg.dio_cfg.flag_enable_closeup_png != 0U) {
                    if (!copy_required_artifact(runner_cfg.dio_cfg.closeup_png_path, L"planet_diorama_closeup.png", "planet_diorama_closeup.png")) return 95;
                    ++copied_count;
                }
            }
        } else {
            if (!copy_required_artifact(io_sheet.planet_texture_webp_path, L"planet_texture.webp", "planet_texture.webp")) return 95;
            ++copied_count;
        }

        std::printf("[Pipeline] 本番アーカイブ格納完了: %s (game/ + qa/, qa_files=%u)\n",
                    archive_dir.generic_string().c_str(), copied_count);
        if (run_log.is_open()) {
            run_log << "[Archive] dir=" << archive_dir.generic_string()
                    << " qa_files=" << copied_count << '\n';
            run_log.flush();
        }
    }

    if (run_log.is_open()) {
        run_log << "[main] end return=0\n";
        run_log.flush();
    }
    return 0;
}
