==============================================================================
D_system 機能ブロック仕様書: 04_FB_state_eval_analyzer
==============================================================================
- 0項 基本情報
  - 機能ブロック名: 04_FB_state_eval_analyzer
  - 対応ヘッダー: src/D_system/04_FB_state_eval_analyzer.hpp
  - 駆動エントリーポイント: src/D_system/state_eval_main.cpp (State_Eval_Tool.exe)
  - 配置階層: src/D_system/
  - 参照契約: src/ST/04_PUB_output_geometry.hpp, src/ST/06_PUB_natural_borders.hpp, src/ST/07_PUB_state_partition.hpp, F_system/01_FB, G_system/03_FB

- 1項 非破壊定量解析 (7 評価軸)
  - dsys_load_archive_planet_04_fb:
    - 本番アーカイブフォルダ配下 (qa/ 等) の Read-Only 確定バイナリ (*_sector_states.bin 'SST1', *_state_graph.bin 'GST1', *planet_border_edges.bin) を改変せず読み込み、odd-q 対称近傍テーブル・単位球座標を構築する。
  - dsys_analyze_planet_states_04_fb (StateEvalThresholdsST で閾値制御 -> PlanetStateEvalSummaryST 出力):
    - 軸1 (契約・内部整合性): ヘッダ/レコード不一致数, 代表セル無効数, 非完全六角形代表セル数, 非連結通常ステート数, 対岸編入島数
    - 軸2 (面積分布・球面実面積歪み): 陸・領海・外洋の min/p10/med/p90/max/avg/cv, 赤道 vs 極地の赤道等価球面面積中央値比 (eq_to_pol_sph_ratio), 過小/過大外れ値カウント
    - 軸3 (形状品質): 内部コア率平均, コンパクトネス平均/p10, アスペクト比平均/p90/max, 細長ミミズ帯・低コンパクト・高アスペクトステート検出
    - 軸4 (境界・極点監査): 境界種別 0..8 接触集計, 自然境界スナップ率, 河川/深谷スポーク活用率, 平行並走サンドイッチ帯セル数 (sandwiched_cells), 極行越境/分割セル監査
    - 軸5 (HoI4 戦略グラフ＆プレイアビリティ): 平均/最大隣接次数, 断崖封鎖陸ステート数, 通行可能連結成分数, 孤立島・諸島指標, 完全六角形都市候補分布 (intact_min/p10/med/max)
    - 軸6 (自動警告フラグ): 極地歪み・細長率・高アスペクト率・低都市候補率の警告生成
    - 軸7 (個別ステート統計保持): per_state (StateShapeMetricsEvalST) および worst_shape_top5 抽出

- 2項 診断レポート・CSV・4 種比較 PNG 出力
  - dsys_write_eval_reports_04_fb: state_eval_summary.csv および state_eval_report.txt を出力する。
  - dsys_render_state_eval_images_04_fb (指定天体または --all-images 対象):
    1. eval_state_quality_heatmap.png (1800x525: 正常緑/断崖封鎖赤/細長マゼンタ/高アスペクト赤橙/極小シアン/過大黄/諸島淡緑)
    2. eval_strategic_graph.png (1800x525: HoI4 隣接エッジ種別色分けグラフ)
    3. eval_spherical_area_distortion.png (1800x525: 赤道等価球面面積グラデーション)
    4. eval_border_audit_zoom.png (1200x900 = 600x450 2x2 タイルの自動クロップ拡大監査)

- 3項 State_Eval_Tool CLI オプション (state_eval_main.cpp)
  - --archive-root PATH (既定: output/World_Map_Tool_output)
  - --out-dir PATH (既定: output/World_Map_Tool_output/state_eval)
  - --img-celestials LIST (既定: 1,2,4,7,10,13)
  - --all-images, -h / --help
==============================================================================
