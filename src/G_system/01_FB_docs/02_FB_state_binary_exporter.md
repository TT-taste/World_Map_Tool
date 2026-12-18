==============================================================================
G_system 機能ブロック仕様書: 02_FB_state_binary_exporter
==============================================================================
- 0項 基本情報
  - 機能ブロック名: 02_FB_state_binary_exporter
  - 対応ヘッダー: src/G_system/FB/02_FB_state_binary_exporter.hpp
  - 参照契約: src/ST/06_PUB_natural_borders.hpp, src/ST/07_PUB_state_partition.hpp

- 1項 独立自己監査契約 (flag_strict_self_audit != 0 時)
  - 出力バイナリ書き出し前に、生成済み sector_states[6*N] と入力 biome_raw / packed_edges を突合して以下4項目の全数検査を実施する:
    1. 海陸混在チェック: 同一 state_id に陸セル・海セルが混在していないこと (land_sea_mix_errors == 0)。
    2. 連結性チェック: 通常ステートは 6*N セクタグラフ上で単一連結成分であること。STATE_DOMAIN_ARCHIPELAGO / STATE_DOMAIN_HAS_COASTAL_ISLET は指定海セル距離以内の海域架橋 0-1 BFS で全島嶼が1つの群として到達可能であること (disconnected_states == 0)。
    3. 平地誤分割チェック: 6 セクタが 2 以上に分かれたセルは必ず少なくとも1本の内部スポークを持つこと (non_spoke_split_cells == 0)。
    4. 完全六角形保証チェック: すべての陸ステートが少なくとも 1 個以上の非分割完全六角形セルを持つこと (zero_intact_land_states == 0)。

- 2項 自己記述バイナリ仕様・往復検証・ReadOnly ロック
  - planet_<planet_id>_sector_states.bin: SectorStatesHeaderST (32B, magic='SST1', version=2, planet_id, planet_seed, celestial_type, grid_width/height, sectors_per_cell=6, state_count, exotic_flag, flags) + uint16_t state_id[W * H * 6] (1,555,232 Bytes @ 360x360)
  - planet_<planet_id>_state_graph.bin  : StateGraphHeaderST (32B, magic='GST1', version=2, planet_id, planet_seed, celestial_type, grid_width/height, sectors_per_cell=6, state_count=M, edge_count=E, exotic_flag, flags) + StateRecordST[M] (32B*M, 各レコードに state_id 保持) + StateEdgeST[E] (16B*E)
  - 4096 バイトチャンクストリーム書き出し後、OS Read-Only 属性を付与し、gsys_verify_exported_binaries_roundtrip_02_fb により両バイナリを再読込して全ヘッダ項目・配列内容・state_id 整合性を往復検証する。
  - 単体ローダー (gsys_load_sector_states_bin_02_fb / gsys_load_state_graph_bin_02_fb) を提供し、ゲーム内部処理層が .glb 非依存で完結できるよう保証する。
==============================================================================
