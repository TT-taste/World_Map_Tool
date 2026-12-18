==============================================================================
U_system 機能ブロック仕様書: 02_FB_unique_geo_and_anchor_editor
==============================================================================
- 0項 基本情報
  - 機能ブロック名: 02_FB_unique_geo_and_anchor_editor
  - 対応ヘッダー: src/U_system/FB/02_FB_unique_geo_and_anchor_editor.hpp
  - 参照契約: src/ST/04_PUB_output_geometry.hpp, src/ST/10_PUB_unique_celestial.hpp

- 1項 決定論的地形差分パッチ適用
  1. ベースマスターを書き換えずに派生地形を生成するため、UniqueGeoPatchRecordST 配列を先頭から順列適用する。
  2. 対象領域指定として単一セル (SHAPE_CELL)、矩形領域 (SHAPE_BOX)、六角形盤面距離円 (SHAPE_HEX_DISK) をサポートし、東西境界は ST/04 規約に従い周期ラップする。
  3. 条件フィルタ (ALWAYS / LAND_ONLY / SEA_ONLY) に合致するセルのみへ標高置換 (ELEV_SET)・標高加算 (ELEV_ADD)・バイオーム置換 (BIOME_SET)・河川マスク書換 (RIVER_SET) を適用し、河川マスク更新時は ST/04 対向辺の双方向対称性を維持する。

- 2項 アンカー・特別構造物予約検証
  1. UniqueAnchorOverrideST 配列の各レコードについて、対象セル座標または正規化 UV から他方へ相互補完し、境界範囲を検証する。
  2. 計画首都 (CAPITAL_CITY)・海峡架橋 (STRAIT_BRIDGE)・運河閘門 (CANAL_LOCK)・巨大ダム (MEGA_DAM)・宇宙港 (SPACEPORT) 等の予約属性を正規化し、検証済みフラグを設定して後段レイヤへ引き渡す。
==============================================================================
