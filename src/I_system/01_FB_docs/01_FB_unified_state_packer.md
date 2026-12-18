==============================================================================
I_system 機能ブロック仕様書: 01_FB_unified_state_packer
==============================================================================
- 0項 基本情報
  - 機能ブロック名: 01_FB_unified_state_packer
  - 対応ヘッダー: src/I_system/FB/01_FB_unified_state_packer.hpp
  - 参照契約: src/ST/07_PUB_state_partition.hpp, src/ST/08_PUB_planet_manifest.hpp

- 1項 'UST1' 統合圧縮ステートバイナリフォーマット
  1. UnifiedStateHeaderST (32 Bytes / 8B -> 4B -> 2B -> 1B 降順自然アライメント):
     - magic='UST1' (0x31545355), version=1, codec=1 (16-bit RLE), planet_id_dec (10進数 u64),
       planet_seed, rle_pair_count, grid_width, grid_height, state_count M, edge_count E, celestial_type, flags
  2. ペイロード順:
     - StateRecordST[M] (M * 32B)
     - StateEdgeST[E]   (E * 16B)
     - UnifiedRleRunST[R] (R * 4B: run_len [1..65535], state_id [0..M-1])
  3. 圧縮・解凍保証:
     - 連続同値ラン長が 65535 を超える場合は複数ペアへ自動分割し、解凍時に全 W*H*6 セクタをビット完全一致で復元する。
==============================================================================
