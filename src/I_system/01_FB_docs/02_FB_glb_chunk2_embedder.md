==============================================================================
I_system 機能ブロック仕様書: 02_FB_glb_chunk2_embedder
==============================================================================
- 0項 基本情報
  - 機能ブロック名: 02_FB_glb_chunk2_embedder
  - 対応ヘッダー: src/I_system/FB/02_FB_glb_chunk2_embedder.hpp
  - 参照契約: src/ST/08_PUB_planet_manifest.hpp

- 1項 glTF 2.0 Chunk 2 ('MAP\0') 埋め込み仕様
  1. 純粋 GLB 検証 (isys_validate_and_strip_base_glb_02_fb):
     - 先頭 12B (magic='glTF', version=2, total_length) および Chunk 0 ('JSON'), Chunk 1 ('BIN\0') の
       4 バイト境界整列を検証し、既存の 'MAP\0' チャンクを除去した純粋 GLB (_split.glb) を構築する。
  2. Chunk 2 埋め込み (isys_embed_glb_chunk2_map_02_fb):
     - ChunkType = 0x0050414D ('MAP\0') の 8B チャンクヘッダを付加し、'UST1' ペイロードを
       4 バイト境界までゼロパディングして GLB 末尾へ連結、GLB 先頭 length を更新する (_packed.glb)。
  3. 抽出監査 (isys_extract_glb_chunk2_map_02_fb):
     - _packed.glb をチャンク走査して純粋プレフィックス (Chunk 0+1) と Chunk 2 ペイロードを厳密分離する。
==============================================================================
