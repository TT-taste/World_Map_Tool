==============================================================================
F_system 自然境界線統合パイプライン統括システム仕様書: 01_SYS_border_runner
==============================================================================
- 0項 基本情報および厳格な責務境界
  - 仕様書名: 01_SYS_border_runner
  - 対応ヘッダー: src/F_system/01_SYS_border_runner.hpp
  - 配置階層: src/F_system/
  - システム責務:
    - A_system 〜 E_system とは完全に独立した純粋データ後段レイヤーとして動作し、B_system が出力した読み取り専用バイナリ群を改変せず ("rb") 入力としてロードする
    - 配下の2つの機能ブロック (01_FB_natural_border_extractor -> 02_FB_border_binary_exporter) を順序厳守で直列実行する
    - 1セル＝6凧形セクタ (S_0..S_5) に基づく全8種境界線 (1:海陸 〜 8:くびれ) の抽出・対称性監査・ニブルパックバイナリ (output/bin/planet_border_edges.bin) の確定出力を統括する
  - 責務外:
    - 物理シミュレーションおよびバイオーム・標高・河川バイナリの生成や書き換え (A_system / B_system の専権事項)
    - 3Dメッシュ生成、UV投影、ポリゴン削減、Draco圧縮 (C_system / E_system の専権事項)

- 1項 パ・ル・スに基づく統括設計思想
  - パ 純粋読み取り専用入力・6セクタ分割・対称性監査出力パイプライン:
    - 入力バイナリを 1 bit も改変せず、外周辺属性 (1,2,3,6,7,8) と中心線スポーク属性 (4,5) を独立レイヤとして構築し、最後に 1 バイトあたり上下 4bit へパックする
  - ル 事前契約検証および自己監査ループ:
    - 入力ファイルサイズと期待セル数 (W * H) の一致を事前検証し、出力直前に全セル 6 辺の外周辺双方向対称性エラー 0 を検証する
  - ス 構造体駆動の一気通貫出力:
    - NaturalBorderConfigST (144 Bytes) と BorderRunnerPathsST を入力とし、メトリクス構造体 NaturalBorderMetricsST (104 Bytes) へ抽出統計と処理時間を確定格納する

- 2項 入出力データ移動契約
  - 入力データ契約:
    - 自然境界制御構造体 (src/ST/06_PUB_natural_borders.hpp / NaturalBorderConfigST / 144 Bytes)
    - パス設定構造体 (BorderRunnerPathsST: biome_master_bin_path, coords_bin_path, river_edges_bin_path, border_edges_bin_path)
    - 入力バイナリ群: planet_biome_master.bin (1B/cell), planet_coords.bin (2B/cell), planet_river_edges.bin (1B/cell, 任意)
  - 出力データ契約:
    - 抽出メトリクス構造体 (NaturalBorderMetricsST / 104 Bytes)
    - 統合境界バイナリ: output/bin/planet_border_edges.bin (W * H * 6 Bytes, 360x360 で 777,600 Bytes, ReadOnlyロック付与)

- 3項 プロセス統括フェーズ実行シーケンス
  - フェーズ01 入力検証・純粋ロード (Read-Only Input Phase):
    - biome_master_bin_path および coords_bin_path の存在と厳密バイト数を確認し、"rb" で読み込む
    - flag_has_rivers != 0 かつ flag_enable_major_river != 0 の場合のみ river_edges_bin_path を読み込む
  - フェーズ02 境界抽出・6セクタ検証 (Extraction Phase):
    - execute_natural_border_extractor_f01_fb を実行し、全8種境界線抽出と深谷短ヒゲ枝剪定・対称性検証・6セクタ連結成分統計を確定する
  - フェーズ03 自己監査・バイナリ出力 (Export Phase):
    - execute_border_binary_exporter_f02_fb を実行し、外周辺対称性再検証後にチャンク書き出しおよび ReadOnly ロックを付与する
==============================================================================
