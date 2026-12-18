==============================================================================
F_system 機能ブロック仕様書: 01_FB_natural_border_extractor
==============================================================================
- 0項 基本情報
  - 機能ブロック名: 01_FB_natural_border_extractor
  - 対応ヘッダー: src/F_system/FB/01_FB_natural_border_extractor.hpp
  - 配置階層: src/F_system/FB/

- 1項 幾何モデルと優先順位仕様
  - 位相モデル:
    - ST/04_PUB_output_geometry.hpp (hex_oddq_neighbor_index_st04) に完全準拠した平頂 odd-q (doubled-row) 6近傍＋東西円環＋南北極点折り返し位相を構築する
    - 極点折り返し行 (r = 0, H - 1) を含め、相手側セルからの逆方向探索により opp_tbl[u, d] を確定し、全辺で 100% 双方向対称性を保証する
  - 6凧形セクタ (S_0..S_5) モデル:
    - 1セルを「中心頂点 C -> 辺中点 M_d」の内部スポーク6本と外周辺6本で構成される 6 つの凧形セクタ (合計 W * H * 6 = 777,600 セクタ) として扱う
  - 統合優先順位 (小さい非ゼロ値が優先):
    - 1 = LAND_SEA (外周辺) > 2 = BIOME (外周辺) > 3 = RADIATION Bit7 (外周辺)
      > 4 = MAJOR_RIVER (内部スポーク) > 5 = DEEP_VALLEY (内部スポーク)
      > 6 = ESCARPMENT (外周辺) > 7 = RIDGE (外周辺) > 8 = BOTTLENECK (外周辺)

- 2項 各境界種別の抽出規則
  - 1..3 (海陸・バイオーム・放射線): 下位7bitと Bit7 (0x80) および ocean_biome_mask を照合して外周辺へ割り当てる
  - 4 (大河中心線): 河川マスクから各流域の河口/最下点をシンクとする最短経路DAGを再構成し、flow_accum >= major_river_min_accum または Strahler >= major_river_min_strahler の本流スポークを河口まで内部スポークへ設定する
  - 5 (深谷中心線):
    - valley_exclude_mask を除く面バイオームで落差 >= valley_min_drop_m かつ凹地 (opp_wall >= valley_opp_wall_min_m または tpi1/tpi2 閾値以下) のセルを抽出する
    - 同種バイオーム連結成分のうち valley_min_cluster_cells 未満の孤立ピットを除外する
    - Kruskal 最小全域森 (MSF) により 1 セル幅の一本線（二重線ゼロ）を構築し、バイオーム境界・大河非接点の長さ 1..valley_whisker_max_len 以下の行き止まり短ヒゲ枝を反復剪定した後、端点を近傍境界/大河へアンカー接続する
  - 6 (片落ち断崖): 非谷底・前後平坦率 <= escarpment_back_slope_ratio・肩/足元 TPI1 条件を満たす急崖を外周辺へ設定する
  - 7 (分水嶺尾根): sink_biome_mask からの Priority-Flood D6 流域分割のうち、ridge_biome_mask 内で両側大流域 (>= ridge_min_basin_cells) を隔て、opp_drop/tpi1/最低標高を満たす辺を外周辺へ設定する
  - 8 (くびれ): bottleneck_biome_mask の連結成分内で反復 Tarjan 関節点 (幅1) および 8近傍環ピンチ判定 (幅2) の狭隘部を検出し、切断両側 >= bottleneck_min_half_cells を満たす箇所を切断する

- 3項 出力パック形式
  - out_packed_edges[u * 6 + d] = (outer_type[d] & 0x0F) | ((spoke_type[d] & 0x0F) << 4)
==============================================================================
