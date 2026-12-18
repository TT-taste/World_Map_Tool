==============================================================================
D_system 独立デバッグ＆アーカイブ検証統括システム仕様書: 01_SYS_debug_cycle_runner
==============================================================================
- 0項 基本情報および厳格な責務境界
  - 仕様書名: 01_SYS_debug_cycle_runner
  - 対応ヘッダー: src/D_system/01_SYS_debug_cycle_runner.hpp
  - 駆動エントリーポイント: src/D_system/debug_cycle_main.cpp (Debug_Cycle_Tool.exe), src/D_system/state_eval_main.cpp (State_Eval_Tool.exe)
  - 配置階層: src/D_system/
  - システム責務:
    - 本番システム (ST/00〜08, A_system 〜 I_system, main.cpp) および本番アーカイブを一切改変せず、読み取り専用クライアントとして再利用・非破壊評価を実行する
    - サイクルごとの連番フォルダ乱立を廃し、単一固定フォルダ (既定: output/World_Map_Tool_output/latest_eval) へクリーン上書き出力する
    - 天体ID = 0 指定時の全16天体 (ID 1..16) 連続デバッグサイクル、およびバイパス制御 (--no-glb / --no-closeup / --only-physics / --no-eval / --lod) を統括する
    - C_system 実行時に 03_FB_3d_eval_render_passes を注入結合し、実 3D メッシュ定量レポート (eval_3d_metrics.txt) と 3D 多角診断画像群 (eval/eval_3d_*.png) の生成完了を検証する
    - State_Eval_Tool 経由で 04_FB_state_eval_analyzer を起動し、確定アーカイブ群の 7 軸定量監査と診断 PNG 出力を担う
  - 責務外:
    - 本番パイプラインソースコード・Read-Only ロック資産・本番アーカイブ成果物の上書き変更
    - F_system 自然境界抽出および G_system ステート分割アルゴリズム自体の実装 (各システムの専権事項)

- 1項 パ・ル・スに基づく統括設計思想
  - パ 読み取り専用クライアント＋固定上書きパターン:
    - A_system / B_system / C_system / E_system / L00 の公開関数と契約構造体のみを呼び出し、一時フォルダ latest_eval/ 内でクリーン再構築・検証を完結させる
  - ル バッチサイクル監視・成果物存在確認ループ:
    - 要求パラメータ (DebugCycleRequestST) に基づき Blender サブプロセス完了後の必須成果物 (PNG/GLB/eval_3d_metrics.txt/eval_3d_*.png) の非ゼロ生成を確認し、FAIL/PASS サマリーを DebugCycleRunResultST へ記録する
  - ス 独立検証バイパスによるステップアップ検証:
    - --only-physics (A+B のみ) -> --no-glb (3D 評価画像のみ) -> 通常 3D 出力 -> --lod (E_system 軽量化連携) と検証負荷を段階選択できる

- 2項 入出力データ移動契約
  - 入力データ契約:
    - DebugCycleRequestST (archive_base_dir, output_dir_override, temp_script_path, seed, map_width/height, tex_scale, planet_scale, lod_*, DebugBypassFlagsST)
    - L00 初期化済み CelestialPipelineBridgeST, CelestialSimConfigST, CelestialRuleSheetUnionST, ProcessRunnerConfigST, LodPipelineConfigST
    - 3D 評価設定 Eval3DRenderConfigST (03_FB_3d_eval_render_passes)
  - 出力データ契約:
    - 実行結果構造体 DebugCycleRunResultST (各システム経過時間 ms, webp_bytes, river_px, flare_px, resolved_*, lod_metrics, exit_code)
    - 単一固定フォルダ出力: latest_eval/ (全16天体時は {NN}_{Name}/) 配下の seed_info.txt, eval_3d_metrics.txt, eval/eval_3d_*.png, 各種 WebP / RAW バイナリ / GLB

- 3項 Debug_Cycle_Tool CLI 仕様 (debug_cycle_main.cpp)
  - コマンド形式: Debug_Cycle_Tool.exe [天体ID] [シード値] [特異相] [W] [H] [tex_scale] [オプション...]
  - 主なオプション:
    - 天体ID 0: 全16天体 (ID 1..16) 連続サイクル / 1..16: 単一天体検証
    - --no-glb, --no-closeup, --no-eval, --only-physics
    - --scale F, --lod, --lod-tex PX, --lod-alpha A, --lod-width U0, --lod-preview, --no-draco, --out-dir PATH
==============================================================================
