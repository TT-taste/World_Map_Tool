==============================================================================
U_system 固有天体マスターパイプライン統括仕様書: 01_SYS_unique_celestial_runner
==============================================================================
- 0項 基本情報および厳格な責務境界
  - 仕様書名: 01_SYS_unique_celestial_runner
  - 対応ヘッダー: src/U_system/01_SYS_unique_celestial_runner.hpp
  - 配置階層: src/U_system/
  - システム責務:
    - パブリックドメインの実測地形・画像から 1対1 生成された RAW マスターバイナリを入力とし、配下の機能ブロック (01_FB_unique_master_loader -> 02_FB_unique_geo_and_anchor_editor -> 03_FB_unique_fixed_state_compiler -> 任意で 04_FB_unique_usb2_bridge) を順序厳守で直列実行する。
    - 独自の計算ロジックや直接ファイル I/O を持たず、FB 間のワークスペース受け渡しと処理時間計測・診断コード確定のみを担う薄い統括層とする。
  - 責務外:
    - ランダム地形生成やプロシージャルな境界改変 (A_system / G_system の領域)
    - WebP テクスチャ合成および Blender 3D ジオラマ構築 (B_system / C_system の専権事項)
    - 既存 ST/00..09 および A..J システムへのコード干渉

- 1項 パ・ル・スに基づく統括設計思想
  - パ 直列配線とゼロヒープ契約:
    - 呼出元が確保した UniqueCelestialWorkspaceST バッファのみを FB1 -> FB2 -> FB3 へ順に引き渡し、U_system 内部でのヒープ確保を排除する。
  - ル トポロジー整合と厳格監査:
    - 入力サイズ不一致・地球海峡閉塞 (verify_chokepoints 有効時)・固定ステートの海陸混在および分断を各 FB で検出し、異常時は即時診断コードを返す。
  - ス 構造体集中制御:
    - 全制御パラメータを UniqueCelestialConfigST (552 Bytes) へ集約し、結果を UniqueCelestialMetricsST (112 Bytes) へ確定格納する。
==============================================================================
