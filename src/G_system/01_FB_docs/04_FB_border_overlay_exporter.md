==============================================================================
G_system 機能ブロック仕様書: 04_FB_border_overlay_exporter
==============================================================================
- 0項 基本情報
  - 機能ブロック名: 04_FB_border_overlay_exporter
  - 対応ヘッダー: src/G_system/FB/04_FB_border_overlay_exporter.hpp
  - 参照契約: src/ST/04_PUB_output_geometry.hpp, src/ST/06_PUB_natural_borders.hpp, src/ST/07_PUB_state_partition.hpp, src/G_system/FB/02_FB_state_binary_exporter.hpp

- 1項 3D シェーダー向け UV 完全一致透過オーバーレイ設計
  1. 解像度・アフィン UV 写像 (B_system / C_system と 100% 同一式):
     - border_overlay_width / height が 0 の場合、HEX_GRID_STEP_X_M / HEX_GRID_STEP_Y_M と tex_subpixel_scale を用いて B_system と同一式で自動決定する (360x360x12 時 7606x2160)。
     - u = (x_step + 1/3) / (W + 1/6), v = (y_step + 1) / (H + 1) より pixel = (u * tex_w - 0.5, (1 - v) * tex_h - 0.5) へ写像する。
  2. 無向エッジ一意抽出 (二重描画ゼロ保証):
     - 内部外周辺は u < nbr_tbl[u*6+d] の片側のみで抽出し、前半・後半セクタが同スタイルなら 1 本の連続線分として統合出力する。東西シームおよび極点折り返し外周辺のみ各端セル側に 1 回ずつ出力する。
     - 内部スポーク 2 本が同スタイルのセル (大河・深谷の折れ曲がり等) は M[d0] -> C_u -> M[d1] の 4 分割二次ベジェ曲線として連続描画し、60° 急カーブでも滑らかに接続する。
  3. RGBA 4 チャンネルパック仕様:
     - R: ステート間国境マスク (通常州境 128 [~0.5] / 天然境界吸着国境 255 [1.0])
     - G: 天然障害境界マスク (大河・深谷 255 / 断崖・尾根 192)
     - B: 海岸線・領海・海区境界マスク (海岸線 255 / 領海外洋境界 160 / 沿岸領海州境 96)
     - A: 全有効境界線の統合アンチエイリアスアルファ (最大値合成、2重塗りムラなし)
  4. 純粋 C++23 ロスレス RGBA WebP 出力:
     - RFC 9649 VP8L (水平 1px ラン長 LZ77 dist_code=2 + Canonical Prefix Codes) により外部依存ゼロでロスレス RGBA WebP を出力し、Read-Only 属性を付与する。
==============================================================================
