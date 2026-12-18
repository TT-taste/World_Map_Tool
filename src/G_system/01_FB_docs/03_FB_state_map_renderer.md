==============================================================================
G_system 機能ブロック仕様書: 03_FB_state_map_renderer
==============================================================================
- 0項 基本情報
  - 機能ブロック名: 03_FB_state_map_renderer
  - 対応ヘッダー: src/G_system/FB/03_FB_state_map_renderer.hpp
  - 参照契約: src/ST/06_PUB_natural_borders.hpp, src/ST/07_PUB_state_partition.hpp, src/G_system/FB/02_FB_state_binary_exporter.hpp

- 1項 アルゴリズム処理手順
  1. Welsh-Powell グラフ彩色 (gsys_build_state_colors_03_fb):
     - StateEdgeST の隣接情報からステートを次数降順で走査し、領域グループ別 (陸・極氷・領海・外洋) のパレットから隣接ステートと色衝突しない色相を割り当てる（10_Lava・12_Carbon は外洋・領海ともに溶岩／タール固有パレットを適用）。
  2. 6凧形セクタ厳密投射ラスタライザ (gsys_render_state_map_rgb_03_fb):
     - 平頂 odd-q 等方グリッド座標へ東西ラップ補正付きで写像し、画素ごとに 6 セクタ単位のステート色および 2 層境界線 (太線: ステート国境[海陸/大河赤/深谷紫/断崖尾根橙/通常黒/海域水色]、細線: 内部河川青/内部深谷紫/内部バイオーム灰) を描画する。
  3. 純粋 C++23 Fixed-Huffman PNG エンコーダ (gsys_encode_png_rgb_03_fb):
     - 外部ライブラリに依存せず、IHDR + IDAT (zlib + RFC 1951 BTYPE=01 圧縮 + Adler-32) + IEND + IEEE CRC32 を構築し、output/img/planet_state_map.png へ出力後に Read-Only 属性を付与する。
==============================================================================
