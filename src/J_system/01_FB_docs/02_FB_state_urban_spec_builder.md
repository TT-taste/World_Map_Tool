==============================================================================
J_system 機能ブロック仕様書: 02_FB_state_urban_spec_builder
==============================================================================
- 0項 基本情報
  - 機能ブロック名: 02_FB_state_urban_spec_builder
  - 対応ヘッダー: src/J_system/FB/02_FB_state_urban_spec_builder.hpp
  - 参照契約: src/ST/04_PUB_output_geometry.hpp, src/ST/06_PUB_natural_borders.hpp, src/ST/07_PUB_state_partition.hpp, src/ST/09_PUB_urban_substrate.hpp

- 1項 ステート単位都市配置共通規格の抽出仕様
  1. StateUrbanSpecST (64 Bytes × state_count):
     - 環境場 (720x360) 上でステート別ピクセルを集計し、周期 X 円環基準経度に基づくアンラップ UV バウンディングボックス (u_min..u_max, v_min..v_max) および日付変更線跨ぎフラグを算出する。
     - 陸ステートは r_hard_px、海ステートは r_sea_interior_px を最大化する最大内接円中心 (pole_u, pole_v) と正規化半径 incircle_radius_norm (r_px / FH) を決定する。
     - 実ワールド比スケーリング付き 2D PCA 共分散行列の固有値から扁平度 elongation と主成分軸角 major_axis_angle を算出する。
     - 平坦地率 flat_area_ratio、平均整地コスト mean_grade_cost、平均資源適性 mean_resource_score、基準標高 base_elevation_m、代表沿岸接線角 coast_tangent_angle・河川垂直角 river_perp_angle、形状クラス shape_class (COMPACT / ELONGATED / COASTAL_STRIP / ISLAND_ARCHIPELAGO / SEA_BASIN) を格納する。
  2. StatePortalSpecST (24 Bytes × portal_count):
     - G_system の StateEdgeST と 1:1 対応し、全無向セクタ境界半辺 (内部スポークおよび外周辺半辺、sa < sb 一意走査) の中点と state_a -> state_b 法線を収集する。
     - 境界サンプル列のアンラップ重心への距離＋正規化整地コストを最小化する実境界上の代表ゲート座標 (gate_u, gate_v) と統合外向き法線角 gate_normal_angle、接続種別 portal_kind (0:LAND_ROAD, 1:RIVER_CROSSING, 2:COASTAL_PORT, 3:CLIFF_BLOCKED)、G_system primary_edge_type 原値 (border_type) を格納する。
==============================================================================
