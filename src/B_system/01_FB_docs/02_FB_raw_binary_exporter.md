==============================================================================
B_system RAWバイナリ出力機能ブロック仕様書: 02_FB_raw_binary_exporter
==============================================================================
- 0項 基本情報および厳格な責務境界
  - 仕様書名: 02_FB_raw_binary_exporter
  - 対応ヘッダー: src/B_system/FB/02_FB_raw_binary_exporter.hpp
  - 配置階層: src/B_system/FB/
  - 参照データ契約: ST/00_PUB_celestial_physics.hpp, ST/04_PUB_output_geometry.hpp
  - システム責務:
    - 惑星規模パラメータ (`W = H = compute_planet_grid_dim_st04(planet_scale)`, 偶数・下限64・上限クランプなし) に基づき、北上向き座標系 (`row=0` が北極=`+Y`最大、`row=H-1` が南極=`Y=0`) で平頂・行千鳥の六角形中心XY平面座標バイナリ (`hex_grid_coords.bin`) を生成・出力する (`ST/04_PUB_output_geometry.hpp` へ委譲)
    - A_system が算出した生標高配列および確定バイオームID配列を海面0mクランプなしで100%無加工RAWバイナリ出力する
    - A_system の水文DAG結果 (`flow_accum`, `downslope_index`, `hydrology_flow_threshold`, `hydrology_base_level_m`) を読み取り専用で受領し、`ST/04` の平頂・行千鳥6近傍対称定義に基づき両側エッジへ対称ビット設定した6bit河川エッジマスク (`planet_river_edges.bin`) を変換・出力する
    - バイオームマスターファイル(planet_biome_master.bin)へOSレベルの書き込み禁止(Read-Only)属性を付与する
  - 責務外:
    - 天体物理・気候・水理DAG計算(A_systemの専権事項)
    - WebPテクスチャの重層彩色・エンコード(01_FB_celestial_texture_compositorの専権事項)
    - 3Dメッシュ構築、半透明海面プレーン、GLB出力(C_systemの専権事項)

- 1項 出力ファイル契約 (RAWバイナリ4種 / Row-Major: index = row * W + col)
  - ファイル1: 六角形平面座標バイナリ (output/bin/hex_grid_coords.bin / int32_t[2], 8B/セル)
    - pos_x = col * 222000 + ((row & 1) ? 111000 : 0), pos_y = (H - 1 - row) * 62900
  - ファイル2: 頂点生標高バイナリ (output/bin/planet_coords.bin / int16_t, 2B/セル, 海底負値保持)
  - ファイル3: バイオームマスターバイナリ (output/bin/planet_biome_master.bin / uint8_t, 1B/セル, Read-Onlyロック)
  - ファイル4: 六角形河川エッジマスクバイナリ (output/bin/planet_river_edges.bin / uint8_t, 1B/セル, 平頂行千鳥対称bit0..5)
    - 共有エッジ対称率100%契約: 上流セルuの方向dにビットを立てる際、必ず下流隣接セルvの反対方向opp_dにも対称ビットを立てる
==============================================================================
