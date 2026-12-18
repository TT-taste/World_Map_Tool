==============================================================================
M_system 統括仕様書: 01_SYS_glb_mod_runner
==============================================================================
- 0項 基本情報および厳格な責務境界
  - 仕様書名: 01_SYS_glb_mod_runner
  - 対応ヘッダー: src/M_system/01_SYS_glb_mod_runner.hpp
  - 配置階層: src/M_system/
  - システム責務:
    - 指定コマンド種別 (extract / inject / inspect) に応じて 02_FB_glb_meta_extractor または 03_FB_glb_meta_injector を直列呼び出しし、処理時間計測・機械可読 JSON レポート生成・分類済み診断コード確定を担う薄いオーケストレーター。
  - 責務外:
    - 3D ジオメトリ構築・メッシュ最適化・テクスチャ合成 (B_system / C_system / E_system / U_system の領域)
    - 既存 ST/00..10 および A..J / U システムの改変

- 1項 終了コード分類契約
  - 0: PASS_GLB_MOD_SUCCESS (正常終了・往復検証合格)
  - 1: FAIL_GLB_MOD_INVALID_ARGS (CLI 引数・設定不正)
  - 2: FAIL_GLB_MOD_IO_ERROR (ファイル入出力失敗)
  - 3: FAIL_GLB_MOD_GLB_CORRUPT (GLB ヘッダ/チャンク破損または整列違反)
  - 4: FAIL_GLB_MOD_JSON_SYNTAX (Chunk 0 またはバンドル JSON 構文不正)
  - 5: FAIL_GLB_MOD_BUNDLE_MISSING (バンドルまたは参照ファイル欠落)
  - 6: FAIL_GLB_MOD_INJECT_ERROR (移植データ構成不正)
  - 7: FAIL_GLB_MOD_ROUNDTRIP_FAILED (移植後ディスク読み戻し往復検証失敗)
==============================================================================
