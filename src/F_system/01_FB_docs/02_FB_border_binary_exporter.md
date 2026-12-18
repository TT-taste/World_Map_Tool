==============================================================================
F_system 機能ブロック仕様書: 02_FB_border_binary_exporter
==============================================================================
- 0項 基本情報
  - 機能ブロック名: 02_FB_border_binary_exporter
  - 対応ヘッダー: src/F_system/FB/02_FB_border_binary_exporter.hpp
  - 配置階層: src/F_system/FB/

- 1項 責務と監査仕様
  - 入力パック配列 (W * H * 6 Bytes) の全セル 6 方向について、下位4bit (外周辺種別) が隣接対向辺 unpack_outer_edge_type_st06(v, opp_d) と 100% 一致することを書き出し前に自己監査する
  - 不一致が 1 件でも存在する場合は書き出しを行わず FAIL_BORDER_SYMMETRY_ERROR (5) を返却する

- 2項 ファイル出力と ReadOnly ロック仕様
  - 出力先: NaturalBorderConfigST / BorderRunnerPathsST 指定パス (既定 output/bin/planet_border_edges.bin)
  - 上書き保護規約: 既定出力ファイルが既存かつ Read-Only の場合のみ直前に書込権限を一時回復して上書きし、フラッシュ・クローズ検証後に flag_enable_readonly_lock != 0 に従って OS Read-Only 属性 (_S_IREAD / 0444) を付与する
  - 既存の B_system バイナリ (planet_biome_master.bin 等) の属性や内容は一切変更しない
==============================================================================
