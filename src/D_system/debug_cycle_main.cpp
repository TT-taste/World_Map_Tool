// Copyright (C) 2026 TT-taste. All rights reserved.

#include "01_SYS_debug_cycle_runner.hpp"

#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

static void print_debug_cycle_usage(const char* prog_name) {
    std::printf("================================================================================\n");
    std::printf(" Debug_Cycle_Tool : D_system 独立デバッグ＆アーカイブ検証ドライバ\n");
    std::printf("================================================================================\n");
    std::printf("使用方法:\n");
    std::printf("  %s [天体ID] [シード値] [特異相] [W] [H] [tex_scale] [バイパスオプション...]\n\n", prog_name);
    std::printf("実行例:\n");
    std::printf("  単発画像高速検証 : %s 1 0xABCD1234 0 64 64 4 --no-glb\n", prog_name);
    std::printf("  全16天体サイクル : %s 0 0xABCD1234 0 64 64 4 --no-glb\n", prog_name);
    std::printf("  物理＆テクスチャ : %s 0 0xABCD1234 0 128 128 4 --only-physics\n\n", prog_name);
    std::printf("位置引数:\n");
    std::printf("  天体ID    : 0 = 全16天体連続サイクル (1..16), 1..16 = 単一天体 [既定: 1]\n");
    std::printf("  シード値  : 10進数 または 0x16進数 [既定: L00 (0xABCD1234)]\n");
    std::printf("  特異相    : 0 = 通常, 1 = パルサー風 [ID 126] [既定: 0]\n");
    std::printf("  W, H      : グリッド幅・高さ (0 = planet_scale * 360) [既定: 0]\n");
    std::printf("  tex_scale : サブピクセル倍率 (0 = L00標準 12, 指定時 1..64) [既定: 0]\n\n");
    std::printf("バイパス・出力オプション:\n");
    std::printf("  --no-glb       : GLBエクスポートのみスキップ (PNG/WebP/RAW/3D評価出力)\n");
    std::printf("  --no-closeup   : クローズアップ撮影をスキップ (全体俯瞰・正射影のみ)\n");
    std::printf("  --no-eval      : 実3Dモデル評価画像群 (eval/) ＆ 定量指標生成をスキップ\n");
    std::printf("  --only-physics : C_system (Blender起動) をスキップ (A+B物理・WebP・RAWのみ検証)\n");
    std::printf("  --scale F      : 天体半径比 planet_scale 明示上書き (省略時は L00 天体別標準値)\n");
    std::printf("  --lod          : C_system後にE_systemを実行し軽量LOD GLB/メトリクスを出力\n");
    std::printf("  --lod-tex PX   : LOD縮小後テクスチャ長辺上限 (16..16383, 既定: 2048)\n");
    std::printf("  --lod-alpha A  : LOD非線形カーブ指数 alpha (0 < A < 1, 既定: 0.50)\n");
    std::printf("  --lod-width U0 : LOD地球基準目標3D幅 U0 (既定: 200.0)\n");
    std::printf("  --lod-preview  : LOD後比較プレビューPNG (planet_diorama_lod_preview.png) 出力\n");
    std::printf("  --no-draco     : LOD GLB出力時のDraco圧縮を無効化\n");
    std::printf("  --out-dir PATH : 出力先フォルダ明示指定 [既定: output/World_Map_Tool_output/latest_eval]\n");
    std::printf("  -h, --help     : このヘルプを表示\n\n");
    std::printf("出力先 (単一固定フォルダ上書き方式・連番フォルダ非生成):\n");
    std::printf("  単一天体 : output/World_Map_Tool_output/latest_eval/\n");
    std::printf("  全16天体 : output/World_Map_Tool_output/latest_eval/{ID}_{Name}/\n");
    std::printf("  (常に最終サイクルの成果物・seed_info.txt・eval_3d_metrics.txt・eval/*.png のみ保持)\n\n");
    std::printf("天体カタログ (1 〜 16):\n");
    for (size_t i = 0U; i < 16U; ++i) {
        std::printf("  [%2u] %-17s : %s\n",
                    D_SYS_CELESTIAL_CATALOG[i].type_id,
                    D_SYS_CELESTIAL_CATALOG[i].display_name,
                    D_SYS_CELESTIAL_CATALOG[i].desc);
    }
    std::printf("================================================================================\n");
}

static bool dsys_parse_u64_strict(const char* str, uint64_t& out_val) noexcept {
    if (str == nullptr || str[0] == '\0' || str[0] == '-') {
        return false;
    }
    errno = 0;
    char* endp = nullptr;
    const unsigned long long v = std::strtoull(str, &endp, 0);
    if (errno == ERANGE || endp == str || (endp != nullptr && *endp != '\0')) {
        return false;
    }
    out_val = static_cast<uint64_t>(v);
    return true;
}

int main(int argc, char* argv[]) {
    DebugCycleRequestST req{};
    uint8_t celestial_arg = 1U;
    std::vector<const char*> pos_args;
    pos_args.reserve(static_cast<size_t>(argc));

    for (int i = 1; i < argc; ++i) {
        const char* arg = argv[i];
        if (arg == nullptr) {
            continue;
        }
        if (std::strcmp(arg, "-h") == 0 || std::strcmp(arg, "--help") == 0) {
            print_debug_cycle_usage(argv[0]);
            return 0;
        }
        if (std::strcmp(arg, "--no-glb") == 0) {
            req.bypass.no_glb = true;
            continue;
        }
        if (std::strcmp(arg, "--no-closeup") == 0) {
            req.bypass.no_closeup = true;
            continue;
        }
        if (std::strcmp(arg, "--only-physics") == 0) {
            req.bypass.only_physics = true;
            continue;
        }
        if (std::strcmp(arg, "--no-eval") == 0) {
            req.bypass.no_eval = true;
            continue;
        }
        if (std::strcmp(arg, "--lod") == 0) {
            req.run_lod = true;
            continue;
        }
        if (std::strcmp(arg, "--lod-preview") == 0) {
            req.run_lod     = true;
            req.lod_preview = true;
            continue;
        }
        if (std::strcmp(arg, "--no-draco") == 0) {
            req.no_draco = true;
            continue;
        }
        if (std::strcmp(arg, "--lod-tex") == 0) {
            if (i + 1 >= argc || argv[i + 1] == nullptr || argv[i + 1][0] == '\0') {
                std::fprintf(stderr, "エラー: --lod-tex オプションには解像度(px)を指定してください。\n");
                return 1;
            }
            uint64_t v = 0ULL;
            if (!dsys_parse_u64_strict(argv[++i], v) || v < 16ULL || v > 16383ULL) {
                std::fprintf(stderr, "エラー: --lod-tex は 16 〜 16383 の整数で指定してください。(入力値: %s)\n", argv[i]);
                return 1;
            }
            req.lod_max_tex = static_cast<uint16_t>(v);
            continue;
        }
        if (std::strcmp(arg, "--lod-alpha") == 0) {
            if (i + 1 >= argc || argv[i + 1] == nullptr || argv[i + 1][0] == '\0') {
                std::fprintf(stderr, "エラー: --lod-alpha オプションには 0 < alpha < 1 の実数を指定してください。\n");
                return 1;
            }
            char* endp = nullptr;
            const float v = std::strtof(argv[++i], &endp);
            if (!std::isfinite(v) || v <= 0.0f || v >= 1.0f || endp == argv[i] || (endp != nullptr && *endp != '\0')) {
                std::fprintf(stderr, "エラー: --lod-alpha の値が不正です。(入力値: %s)\n", argv[i]);
                return 1;
            }
            req.lod_alpha = v;
            continue;
        }
        if (std::strcmp(arg, "--lod-width") == 0) {
            if (i + 1 >= argc || argv[i + 1] == nullptr || argv[i + 1][0] == '\0') {
                std::fprintf(stderr, "エラー: --lod-width オプションには正の実数値を指定してください。\n");
                return 1;
            }
            char* endp = nullptr;
            const float v = std::strtof(argv[++i], &endp);
            if (!std::isfinite(v) || v <= 0.0f || endp == argv[i] || (endp != nullptr && *endp != '\0')) {
                std::fprintf(stderr, "エラー: --lod-width の値が不正です。(入力値: %s)\n", argv[i]);
                return 1;
            }
            req.lod_width = v;
            continue;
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
            req.planet_scale = v;
            continue;
        }
        if (std::strcmp(arg, "--out-dir") == 0) {
            if (i + 1 >= argc || argv[i + 1] == nullptr || argv[i + 1][0] == '\0') {
                std::fprintf(stderr, "エラー: --out-dir オプションには出力先パスを指定してください。\n");
                return 1;
            }
            req.output_dir_override = argv[++i];
            continue;
        }
        if (arg[0] == '-') {
            std::fprintf(stderr, "エラー: 不明なオプション '%s' です。\n", arg);
            print_debug_cycle_usage(argv[0]);
            return 1;
        }
        pos_args.push_back(arg);
    }

    if (pos_args.size() > 6U) {
        std::fprintf(stderr, "エラー: 位置引数が多すぎます (%zu 個)。最大 6 個です。\n", pos_args.size());
        print_debug_cycle_usage(argv[0]);
        return 1;
    }

    if (pos_args.size() > 0U) {
        uint64_t v = 0ULL;
        if (!dsys_parse_u64_strict(pos_args[0], v) || v > 16ULL) {
            std::fprintf(stderr, "エラー: 天体IDは 0 (全16天体) または 1 〜 16 で指定してください。(入力値: %s)\n", pos_args[0]);
            return 1;
        }
        celestial_arg = static_cast<uint8_t>(v);
    }
    if (pos_args.size() > 1U) {
        uint64_t v = 0ULL;
        if (!dsys_parse_u64_strict(pos_args[1], v) || v > 0xFFFFFFFFULL) {
            std::fprintf(stderr, "エラー: シード値は 32bit 符号なし整数 (10進/0x16進) で指定してください。(入力値: %s)\n", pos_args[1]);
            return 1;
        }
        req.seed              = static_cast<uint32_t>(v);
        req.has_seed_override = true;
    }
    if (pos_args.size() > 2U) {
        uint64_t v = 0ULL;
        if (!dsys_parse_u64_strict(pos_args[2], v) || v > 1ULL) {
            std::fprintf(stderr, "エラー: 特異相フラグは 0 または 1 で指定してください。(入力値: %s)\n", pos_args[2]);
            return 1;
        }
        req.exotic_flag = static_cast<uint8_t>(v);
    }
    if (pos_args.size() > 3U) {
        uint64_t v = 0ULL;
        if (!dsys_parse_u64_strict(pos_args[3], v) || v > 16384ULL) {
            std::fprintf(stderr, "エラー: グリッド幅 W は 0 〜 16384 で指定してください。(入力値: %s)\n", pos_args[3]);
            return 1;
        }
        req.map_width = static_cast<uint16_t>(v);
    }
    if (pos_args.size() > 4U) {
        uint64_t v = 0ULL;
        if (!dsys_parse_u64_strict(pos_args[4], v) || v > 16384ULL) {
            std::fprintf(stderr, "エラー: グリッド高さ H は 0 〜 16384 で指定してください。(入力値: %s)\n", pos_args[4]);
            return 1;
        }
        req.map_height = static_cast<uint16_t>(v);
    }
    if (pos_args.size() > 5U) {
        uint64_t v = 0ULL;
        if (!dsys_parse_u64_strict(pos_args[5], v) || v > 64ULL) {
            std::fprintf(stderr, "エラー: tex_scale は 0 (L00標準) または 1 〜 64 で指定してください。(入力値: %s)\n", pos_args[5]);
            return 1;
        }
        req.tex_scale = static_cast<uint16_t>(v);
    }

    std::vector<DebugCycleRunResultST> results;
    return run_debug_cycle_batch_01_sys(celestial_arg, req, results);
}
