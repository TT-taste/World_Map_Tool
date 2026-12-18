// Copyright (C) 2026 TT-taste. All rights reserved.

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "ST/11_PUB_glb_mod_patcher.hpp"
#include "M_system/01_SYS_glb_mod_runner.hpp"

namespace {

#ifdef _WIN32
std::string utf16_to_utf8(const std::wstring& ws) {
    if (ws.empty()) return std::string();
    const int needed = WideCharToMultiByte(
        CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), nullptr, 0, nullptr, nullptr
    );
    if (needed <= 0) return std::string();
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(
        CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), out.data(), needed, nullptr, nullptr
    );
    return out;
}

// 追加リンクライブラリ (-lshell32 等) 不要な Win32 コマンドラインパーサー
std::vector<std::string> get_utf8_args(int /*argc*/, char** /*argv*/) {
    std::vector<std::string> args;
    const wchar_t* cmd = GetCommandLineW();
    if (cmd == nullptr) return args;

    const wchar_t* p = cmd;
    while (*p != L'\0') {
        while (*p == L' ' || *p == L'\t') ++p;
        if (*p == L'\0') break;

        std::wstring cur;
        bool in_quotes = false;
        while (*p != L'\0') {
            if (!in_quotes && (*p == L' ' || *p == L'\t')) {
                break;
            }
            if (*p == L'\\') {
                size_t bs = 0U;
                while (*p == L'\\') {
                    ++bs;
                    ++p;
                }
                if (*p == L'"') {
                    cur.append(bs / 2U, L'\\');
                    if ((bs % 2U) == 0U) {
                        in_quotes = !in_quotes;
                        if (!in_quotes && p[1] == L'"') {
                            // MSVC "" rule inside quotes
                        }
                    } else {
                        cur.push_back(L'"');
                    }
                    ++p;
                } else {
                    cur.append(bs, L'\\');
                }
            } else if (*p == L'"') {
                if (in_quotes && p[1] == L'"') {
                    cur.push_back(L'"');
                    p += 2;
                } else {
                    in_quotes = !in_quotes;
                    ++p;
                }
            } else {
                cur.push_back(*p);
                ++p;
            }
        }
        args.push_back(utf16_to_utf8(cur));
    }
    return args;
}
#else
std::vector<std::string> get_utf8_args(int argc, char** argv) {
    std::vector<std::string> args;
    for (int i = 0; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }
    return args;
}
#endif

bool copy_cstr_checked(char* dst, size_t cap, const std::string& src) noexcept {
    if (src.size() >= cap) {
        return false;
    }
    std::memcpy(dst, src.data(), src.size());
    dst[src.size()] = '\0';
    return true;
}

void print_usage() {
    std::printf(
        "GLB_Mod_Tool.exe (M_system) - Non-3D GLB Metadata Extract / Inject / Inspect Tool\n"
        "\n"
        "Usage:\n"
        "  GLB_Mod_Tool.exe extract <input.glb> --out <bundle_dir> [--json-report <report.json>]\n"
        "  GLB_Mod_Tool.exe inject  <target_edited.glb> --bundle <bundle_dir> --out <output.glb>\n"
        "                           [--dry-run] [--merge-extras] [--no-roundtrip-verify]\n"
        "                           [--json-report <report.json>]\n"
        "  GLB_Mod_Tool.exe inspect <input.glb> [--json-report <report.json>]\n"
        "\n"
        "Exit Codes:\n"
        "  0 = PASS_GLB_MOD_SUCCESS\n"
        "  1 = FAIL_GLB_MOD_INVALID_ARGS\n"
        "  2 = FAIL_GLB_MOD_IO_ERROR\n"
        "  3 = FAIL_GLB_MOD_GLB_CORRUPT\n"
        "  4 = FAIL_GLB_MOD_JSON_SYNTAX\n"
        "  5 = FAIL_GLB_MOD_BUNDLE_MISSING\n"
        "  6 = FAIL_GLB_MOD_INJECT_ERROR\n"
        "  7 = FAIL_GLB_MOD_ROUNDTRIP_FAILED\n"
    );
}

void print_human_summary(const GlbModConfigST& cfg, const GlbModMetricsST& m, const GlbModReportST& r) {
    const GlbModDiagCode code = static_cast<GlbModDiagCode>(m.diag_code);
    std::printf("[M_SYS][%s] %s (exit=%u, %u ms)\n",
                r.command_name.c_str(),
                msys_diag_code_name_01_sys(code),
                static_cast<unsigned int>(m.diag_code),
                m.elapsed_ms);

    if (code != PASS_GLB_MOD_SUCCESS) {
        std::printf("  Error: %s\n", r.error_message.c_str());
    }

    if (cfg.command_kind == GLB_MOD_CMD_INSPECT && code == PASS_GLB_MOD_SUCCESS) {
        std::printf("  File Bytes : %llu | SHA256=%s\n",
                    static_cast<unsigned long long>(m.input_glb_bytes),
                    r.input_sha256.c_str());
        std::printf("  Asset      : glTF=%s | generator='%s' | alignment_ok=%u | draco=%u\n",
                    r.asset_version.c_str(),
                    r.asset_generator.c_str(),
                    static_cast<unsigned int>(m.alignment_ok),
                    static_cast<unsigned int>(m.draco_present));
        std::printf("  Mesh       : meshes=%u, prims=%u, nodes=%u, verts=%llu, indices=%llu, texcoord0=%u\n",
                    r.mesh_fingerprint.mesh_count,
                    r.mesh_fingerprint.primitive_count,
                    r.mesh_fingerprint.node_count,
                    static_cast<unsigned long long>(r.mesh_fingerprint.total_vertex_count),
                    static_cast<unsigned long long>(r.mesh_fingerprint.total_index_count),
                    static_cast<unsigned int>(r.mesh_fingerprint.has_texcoord_0));
        std::printf("  Chunks (%u):\n", static_cast<unsigned int>(r.chunks.size()));
        for (const auto& ch : r.chunks) {
            std::printf("    #%u type=%s (%s) bytes=%u aligned4=%u sha256=%s\n",
                        ch.summary.chunk_index,
                        ch.type_hex.c_str(),
                        ch.type_ascii.c_str(),
                        ch.summary.byte_length,
                        static_cast<unsigned int>(ch.summary.is_aligned_4b),
                        ch.sha256.c_str());
        }
        std::printf("  asset.extras keys (%u):", static_cast<unsigned int>(r.asset_extras_keys.size()));
        for (const auto& k : r.asset_extras_keys) std::printf(" %s", k.c_str());
        std::printf("\n");
        std::printf("  node.extras (%u):", static_cast<unsigned int>(r.node_extras_names.size()));
        for (const auto& n : r.node_extras_names) std::printf(" '%s'", n.c_str());
        std::printf("\n");
        std::printf("  Images (%u) / Textures (%u):\n",
                    m.input_images_count, m.input_textures_count);
        for (const auto& im : r.images) {
            std::printf("    #%u name='%s' mime='%s' bv=%d bytes=%u pbr=%d aux=%d sha256=%s\n",
                        im.image_index,
                        im.name.c_str(),
                        im.mime_type.c_str(),
                        im.buffer_view,
                        im.byte_length,
                        im.is_pbr_bound ? 1 : 0,
                        im.is_aux_candidate ? 1 : 0,
                        im.sha256.c_str());
        }
    } else if (cfg.command_kind == GLB_MOD_CMD_EXTRACT && code == PASS_GLB_MOD_SUCCESS) {
        std::printf("  Bundle Out : %s\n", cfg.bundle_dir_path);
        std::printf("  Extracted  : asset_extras=%u, node_extras=%u, aux_images=%u, custom_chunks=%u\n",
                    static_cast<unsigned int>(m.asset_extras_extracted),
                    m.node_extras_extracted,
                    m.aux_images_extracted,
                    m.custom_chunks_extracted);
    } else if (cfg.command_kind == GLB_MOD_CMD_INJECT && code == PASS_GLB_MOD_SUCCESS) {
        std::printf("  Output GLB : %s (%s)\n",
                    cfg.dry_run ? "(dry-run: skipped write)" : cfg.output_glb_path,
                    r.output_sha256.c_str());
        std::printf("  Bytes      : %llu -> %llu | Chunks: %u -> %u | Images: %u -> %u | Textures: %u -> %u\n",
                    static_cast<unsigned long long>(m.input_glb_bytes),
                    static_cast<unsigned long long>(m.output_glb_bytes),
                    m.input_chunk_count, m.output_chunk_count,
                    m.input_images_count, m.output_images_count,
                    m.input_textures_count, m.output_textures_count);
        std::printf("  Applied    : asset_extras=%u, node_extras=%u (missing=%u), aux(inj=%u,rep=%u), chunks(inj=%u,rep=%u), skipped(apply=false)=%u\n",
                    static_cast<unsigned int>(m.asset_extras_applied),
                    m.node_extras_applied,
                    m.node_extras_missing,
                    m.aux_images_injected,
                    m.aux_images_replaced,
                    m.custom_chunks_injected,
                    m.custom_chunks_replaced,
                    m.items_skipped_apply_false);
        std::printf("  Roundtrip  : verified=%u | geom_diff_warn=%u | warnings=%u\n",
                    static_cast<unsigned int>(m.roundtrip_verified),
                    static_cast<unsigned int>(m.geometry_diff_warning),
                    m.warning_count);
    }

    for (const auto& w : r.warnings) {
        std::printf("  [WARN] %s\n", w.c_str());
    }
}

int emit_arg_error(const GlbModConfigST& cfg, const std::string& cmd, const std::string& msg) {
    GlbModMetricsST m{};
    m.diag_code = static_cast<uint8_t>(FAIL_GLB_MOD_INVALID_ARGS);
    GlbModReportST r{};
    r.command_name  = cmd;
    r.error_message = msg;
    if (cfg.json_report_path[0] != '\0') {
        const GlbJsonValue rep = msys_build_json_report_01_sys(cfg, m, r);
        std::string dummy_err;
        msys_write_text_file_01_fb(cfg.json_report_path, msys_json_serialize_01_fb(rep, true), dummy_err);
    }
    std::fprintf(stderr, "[M_SYS][%s] FAIL_GLB_MOD_INVALID_ARGS: %s\n", cmd.c_str(), msg.c_str());
    return static_cast<int>(FAIL_GLB_MOD_INVALID_ARGS);
}

} // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    const std::vector<std::string> args = get_utf8_args(argc, argv);
    if (args.size() < 2U || args[1] == "--help" || args[1] == "-h" || args[1] == "help") {
        print_usage();
        return (args.size() >= 2U) ? 0 : static_cast<int>(FAIL_GLB_MOD_INVALID_ARGS);
    }

    GlbModConfigST cfg{};
    cfg.verify_roundtrip = 1U;

    const std::string& subcmd = args[1];
    if (subcmd == "extract") {
        cfg.command_kind = GLB_MOD_CMD_EXTRACT;
    } else if (subcmd == "inject") {
        cfg.command_kind = GLB_MOD_CMD_INJECT;
    } else if (subcmd == "inspect") {
        cfg.command_kind = GLB_MOD_CMD_INSPECT;
    } else {
        print_usage();
        return emit_arg_error(cfg, subcmd, "Unknown subcommand: " + subcmd);
    }

    std::string positional_in;
    std::string arg_out;
    std::string arg_bundle;
    std::string arg_report;

    for (size_t i = 2U; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (a == "--out" && i + 1U < args.size()) {
            arg_out = args[++i];
        } else if (a == "--bundle" && i + 1U < args.size()) {
            arg_bundle = args[++i];
        } else if (a == "--json-report" && i + 1U < args.size()) {
            arg_report = args[++i];
        } else if (a == "--dry-run") {
            cfg.dry_run = 1U;
        } else if (a == "--merge-extras") {
            cfg.merge_asset_extras = 1U;
        } else if (a == "--no-roundtrip-verify") {
            cfg.verify_roundtrip = 0U;
        } else if (a == "--help" || a == "-h") {
            print_usage();
            return 0;
        } else if (!a.empty() && a[0] == '-') {
            return emit_arg_error(cfg, subcmd, "Unknown or incomplete option: " + a);
        } else if (positional_in.empty()) {
            positional_in = a;
        } else {
            return emit_arg_error(cfg, subcmd, "Unexpected extra positional argument: " + a);
        }
    }

    if (!arg_report.empty() && !copy_cstr_checked(cfg.json_report_path, sizeof(cfg.json_report_path), arg_report)) {
        return emit_arg_error(cfg, subcmd, "--json-report path exceeds 255 bytes");
    }
    if (positional_in.empty()) {
        return emit_arg_error(cfg, subcmd, "Missing positional input GLB path");
    }
    if (!copy_cstr_checked(cfg.input_glb_path, sizeof(cfg.input_glb_path), positional_in)) {
        return emit_arg_error(cfg, subcmd, "Input GLB path exceeds 255 bytes");
    }

    if (cfg.command_kind == GLB_MOD_CMD_EXTRACT) {
        if (arg_out.empty()) {
            return emit_arg_error(cfg, subcmd, "extract requires --out <bundle_dir>");
        }
        if (!copy_cstr_checked(cfg.bundle_dir_path, sizeof(cfg.bundle_dir_path), arg_out)) {
            return emit_arg_error(cfg, subcmd, "--out path exceeds 255 bytes");
        }
    } else if (cfg.command_kind == GLB_MOD_CMD_INJECT) {
        if (arg_bundle.empty()) {
            return emit_arg_error(cfg, subcmd, "inject requires --bundle <bundle_dir>");
        }
        if (!copy_cstr_checked(cfg.bundle_dir_path, sizeof(cfg.bundle_dir_path), arg_bundle)) {
            return emit_arg_error(cfg, subcmd, "--bundle path exceeds 255 bytes");
        }
        if (cfg.dry_run == 0U && arg_out.empty()) {
            return emit_arg_error(cfg, subcmd, "inject requires --out <output.glb> unless --dry-run is set");
        }
        if (!arg_out.empty() && !copy_cstr_checked(cfg.output_glb_path, sizeof(cfg.output_glb_path), arg_out)) {
            return emit_arg_error(cfg, subcmd, "--out path exceeds 255 bytes");
        }
    }

    GlbModMetricsST metrics{};
    GlbModReportST  report{};
    const GlbModDiagCode rc = execute_glb_mod_runner_01_sys(cfg, metrics, report);
    print_human_summary(cfg, metrics, report);
    return static_cast<int>(rc);
}
