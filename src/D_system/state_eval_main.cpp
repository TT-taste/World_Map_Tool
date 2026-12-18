// Copyright (C) 2026 TT-taste. All rights reserved.

#include "04_FB_state_eval_analyzer.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <set>
#include <sstream>
#include <string>
#include <vector>

static void print_state_eval_usage(const char* prog) {
    std::printf("================================================================================\n");
    std::printf(" State_Eval_Tool : D_system G_system/F_system ステート定量評価＆画像監査ツール\n");
    std::printf("================================================================================\n");
    std::printf("使用方法: %s [オプション]\n\n", prog);
    std::printf("オプション:\n");
    std::printf("  --archive-root PATH    : 入力アーカイブ親フォルダ [既定: output/World_Map_Tool_output]\n");
    std::printf("  --out-dir PATH         : 評価出力先フォルダ [既定: output/World_Map_Tool_output/state_eval]\n");
    std::printf("  --img-celestials LIST  : 画像出力する天体IDカンマ区切り [既定: 1,2,4,7,10,13]\n");
    std::printf("  --all-images           : 全16天体の診断PNGを出力する\n");
    std::printf("  -h, --help             : このヘルプを表示\n");
}

static bool parse_id_list(const char* arg, std::set<uint16_t>& out_ids) {
    if (arg == nullptr || arg[0] == '\0') return false;
    out_ids.clear();
    std::stringstream ss(arg);
    std::string tok;
    while (std::getline(ss, tok, ',')) {
        if (tok.empty()) continue;
        char* endp = nullptr;
        const long v = std::strtol(tok.c_str(), &endp, 10);
        if (endp == tok.c_str() || *endp != '\0' || v < 1L || v > 16L) {
            return false;
        }
        out_ids.insert(static_cast<uint16_t>(v));
    }
    return !out_ids.empty();
}

int main(int argc, char* argv[]) {
    std::filesystem::path archive_root = "output/World_Map_Tool_output";
    std::filesystem::path out_dir      = "output/World_Map_Tool_output/state_eval";
    std::set<uint16_t> img_ids = {1U, 2U, 4U, 7U, 10U, 13U};
    bool all_images = false;

    for (int i = 1; i < argc; ++i) {
        const char* arg = argv[i];
        if (arg == nullptr) continue;
        if (std::strcmp(arg, "-h") == 0 || std::strcmp(arg, "--help") == 0) {
            print_state_eval_usage(argv[0]);
            return 0;
        }
        if (std::strcmp(arg, "--all-images") == 0) {
            all_images = true;
            continue;
        }
        if (std::strcmp(arg, "--archive-root") == 0) {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "エラー: --archive-root にパスを指定してください。\n");
                return 1;
            }
            archive_root = argv[++i];
            continue;
        }
        if (std::strcmp(arg, "--out-dir") == 0) {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "エラー: --out-dir にパスを指定してください。\n");
                return 1;
            }
            out_dir = argv[++i];
            continue;
        }
        if (std::strcmp(arg, "--img-celestials") == 0) {
            if (i + 1 >= argc || !parse_id_list(argv[++i], img_ids)) {
                std::fprintf(stderr, "エラー: --img-celestials は 1..16 のカンマ区切りで指定してください。\n");
                return 1;
            }
            continue;
        }
        std::fprintf(stderr, "エラー: 未知のオプション: %s\n", arg);
        return 1;
    }

    if (all_images) {
        for (uint16_t k = 1U; k <= 16U; ++k) img_ids.insert(k);
    }

    const StateEvalThresholdsST th{};
    std::vector<PlanetStateEvalSummaryST> summaries;
    summaries.reserve(16U);

    uint32_t img_count = 0U;
    for (uint8_t tid = 1U; tid <= 16U; ++tid) {
        const EvalCelestialMetaST* meta = dsys_find_eval_celestial_04_fb(tid);
        if (meta == nullptr) continue;

        char folder_buf[64]{};
        std::snprintf(folder_buf, sizeof(folder_buf), "%02u_%s", static_cast<unsigned>(tid), meta->dir_name);
        const std::filesystem::path planet_dir = archive_root / folder_buf;
        if (!std::filesystem::exists(planet_dir)) {
            std::fprintf(stderr, "警告: フォルダ不在スキップ: %s\n", planet_dir.string().c_str());
            continue;
        }

        PlanetLoadedArchiveEvalST arch;
        std::string err;
        if (!dsys_load_archive_planet_04_fb(planet_dir, arch, err)) {
            std::fprintf(stderr, "エラー: %s ロード失敗 (%s)\n", folder_buf, err.c_str());
            return 2;
        }

        const PlanetStateEvalSummaryST sum = dsys_analyze_planet_states_04_fb(arch, th);
        summaries.push_back(sum);

        std::printf("[EVAL] %-20s | PID:0x%08X | St=%4u (L=%4u/S=%3u) | RecMis=%u Dis=%u | Eq/PolSph=%.2fx | Slnd=%2u HiAsp=%3u ClfLk=%u | Sandw=%u\n",
                    sum.folder_label.c_str(),
                    sum.planet_id,
                    sum.total_states,
                    sum.land_states,
                    sum.sea_states,
                    sum.record_mismatch_count,
                    sum.disconnected_non_arch_count,
                    sum.eq_to_pol_sph_ratio,
                    sum.slender_land_count,
                    sum.high_aspect_count,
                    sum.cliff_locked_land_states,
                    sum.sandwiched_cells);

        if (img_ids.find(sum.celestial_type) != img_ids.end()) {
            const std::filesystem::path img_dir = out_dir / "images" / folder_buf;
            if (!dsys_render_state_eval_images_04_fb(arch, sum, img_dir, th)) {
                std::fprintf(stderr, "エラー: %s の診断PNG出力に失敗しました。\n", folder_buf);
                return 3;
            }
            img_count += 4U;
            std::printf("  -> PNG 4枚出力完了: %s\n", img_dir.string().c_str());
        }
    }

    if (summaries.empty()) {
        std::fprintf(stderr, "エラー: 評価対象の天体アーカイブが 1 件も見つかりませんでした。\n");
        return 4;
    }

    if (!dsys_write_eval_reports_04_fb(summaries, out_dir)) {
        std::fprintf(stderr, "エラー: レポート／CSV 出力に失敗しました。\n");
        return 5;
    }

    std::printf("--------------------------------------------------------------------------------\n");
    std::printf("評価完了: %zu 天体解析 / 診断PNG %u 枚 / レポート: %s\n",
                summaries.size(), img_count, (out_dir / "state_eval_report.txt").string().c_str());
    return 0;
}
