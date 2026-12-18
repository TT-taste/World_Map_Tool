==============================================================================
J_system 機能ブロック仕様書: 01_FB_env_potential_field
==============================================================================
- 0項 基本情報
  - 機能ブロック名: 01_FB_env_potential_field
  - 対応ヘッダー: src/J_system/FB/01_FB_env_potential_field.hpp
  - 参照契約: src/ST/04_PUB_output_geometry.hpp, src/ST/06_PUB_natural_borders.hpp, src/ST/07_PUB_state_partition.hpp, src/ST/08_PUB_planet_manifest.hpp, src/ST/09_PUB_urban_substrate.hpp

- 1項 連続 4 チャンネル環境ポテンシャル場 (720 x 360)
  1. glTF / C_system / B_system と 100% 同一の平頂 odd-q 逆投影写像を用いて全 720x360 ピクセルをサンプリングし、同ドメイン内逆距離加重＋軽量平滑化により連続標高場 elev_f を構築する。
  2. Felzenszwalb-Huttenlocher 法による周期 X 境界・最近傍点追跡付き 2D ユークリッド距離変換 (実ワールド異方性スケール補正) により以下 4 チャンネルを抽出する:
     - Ch0 (R_hard): 海洋・海岸(1)・大河(4)・深谷(5)・断崖(6)・州境からの距離変換 (0..255)。併せて 02_FB 向けに海域内接距離場 r_sea_interior_px も算出する。
     - Ch1 (C_grade): 中心差分勾配＋相対標高＋岩盤硬度(過酷/氷床/鉱脈)＋崖/尾根近接加算による丘・山切り開きコスト (1.0..25.0 -> 0..255)。
     - Ch2 (Hydro_Guide): 上位 4bit = 海岸・大河近接度、下位 4bit = 優先軸角度 (海岸に平行な接線 / 河川に垂直な架橋軸)。個別の coast_tangent_rad / river_perp_rad も保持する。
     - Ch3 (Resource_Potential): 上位 4bit = 生命肥沃度 (居住適地・沿岸帯、Bit7 放射線で減衰)、下位 4bit = 鉱物・地熱ポテンシャル (鉱脈・高勾配・峡谷・放射線帯で上昇)。
  3. 4 チャンネルを行単位水平 Sub 差分フィルタ＋純粋 C++23 RFC 1950 Zlib/Deflate (LZ77 32KB ハッシュチェーン + Package-Merge 制限付き Dynamic Huffman) により無劣化圧縮 (~150〜250 KB) し、'USB2' ペイロードを構築する。
==============================================================================
