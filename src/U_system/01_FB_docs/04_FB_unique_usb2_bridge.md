==============================================================================
U_system 機能ブロック仕様書: 04_FB_unique_usb2_bridge
==============================================================================
- 0項 基本情報および厳格な責務境界
  - 機能ブロック名: 04_FB_unique_usb2_bridge
  - 対応ヘッダー: src/U_system/FB/04_FB_unique_usb2_bridge.hpp
  - 配置階層: src/U_system/FB/
  - 単一責務:
    - F_system (01_FB_natural_border_extractor) および J_system (01_SYS_urban_substrate_runner 配下の FB1..FB3) を編集せず呼び出し、固有天体の固定ステートグラフから 'UST1' / 'USB2' バイナリおよび ID 指定アンカー・架橋・運河オーバーライドバイナリ ('UAO1') を出力する。
    - 計画首都の pole_u / pole_v 固定および海峡架橋・運河ポータルのフラグ・座標反映を行い、Strict Read-Back 往復完全一致検証を実行する。
  - 禁止事項:
    - F_system / J_system / ST00..09 側ファイルの改変
    - ランダム摂動によるステート・ポータル座標の変更

- 1項 入出力契約
  - 入力:
    - UniqueCelestialConfigST (export_usb2 == 1)
    - UniqueCelestialWorkspaceST (elev_m, biome_id, river_edges, compiled_sector_states, compiled_state_records, compiled_state_edges, anchors)
  - 出力:
    - 'UST1' バイナリ / 'USB2' バイナリ / 'UAO1' オーバーライドバイナリ / ポータル台帳 CSV / QA 定量メトリクス TXT ＆ 診断 PNG
==============================================================================
