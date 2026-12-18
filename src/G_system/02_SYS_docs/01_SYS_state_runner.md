==============================================================================
G_system ステート分割統合パイプライン統括システム仕様書: 01_SYS_state_runner
==============================================================================
- 0項 基本情報および厳格な責務境界
  - 仕様書名: 01_SYS_state_runner
  - 対応ヘッダー: src/G_system/01_SYS_state_runner.hpp
  - 配置階層: src/G_system/
  - システム責務:
    - A_system 〜 F_system とは完全に独立した純粋データ後段レイヤーとして動作し、B_system / F_system が出力した読み取り専用バイナリ (planet_biome_master.bin / planet_border_edges.bin) を改変せず ("rb") 入力としてロードする
    - 配下の4つの機能ブロック (01_FB_state_partitioner -> 02_FB_state_binary_exporter -> 03_FB_state_map_renderer -> 04_FB_border_overlay_exporter) を順序厳守で直列実行する
    - 段階的ステップアップ細分化＋バイパス方式 (Stage 0 -> Stage 1 -> Stage 2 -> Stage 3)、二重境界スナップ・諸島グループ化・対岸小島編入、4項目自己監査、planet_id 自己記述ヘッダ付き ReadOnly バイナリの往復検証、ステート色分け PNG および 3D シェーダー向け UV 完全一致オーバーレイ WebP 出力を統括する

- 1項 パ・ル・スに基づく統括設計思想
  - パ 純粋読み取り専用入力・段階的細分化パイプライン:
    - 目標総数での強制圧縮 (alpha 二分探索) を廃し、Stage 0 (自然骨格＋島嶼整理) -> Stage 1 -> Stage 2 -> Stage 3 で段階的に細分化し、bypass_target_states * 95% 到達時に後続ステージをバイパス後、二重境界スナップと残存ミミズ帯クリーンアップを実行する
  - ル 事前サイズ検証および厳格4項目自己監査＋書き出し後往復検証:
    - 入力バイナリの厳密バイト数確認後、海陸混在=0・非連結(諸島は指定海ホップ架橋内)=0・平地誤分割=0・完全六角形0セル陸州=0 を検証し、さらに書き出し済みファイルのヘッダ/全要素 Read-Back 整合を保証する
  - ス 構造体駆動の出力制御:
    - StatePartitionConfigST (384 Bytes) と StateRunnerPathsST を入力とし、StatePartitionMetricsST (184 Bytes) へ実測値を確定格納する

- 2項 入出力データ移動契約
  - 入力データ契約: StatePartitionConfigST (384 Bytes), StateRunnerPathsST, planet_biome_master.bin, planet_border_edges.bin
  - 出力データ契約: StatePartitionMetricsST (184 Bytes), planet_<planet_id>_sector_states.bin, planet_<planet_id>_state_graph.bin, planet_state_map.png, planet_border_overlay.webp
==============================================================================
