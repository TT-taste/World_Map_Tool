==============================================================================
J_system 機能ブロック仕様書: 03_FB_urban_substrate_exporter
==============================================================================
- 0項 基本情報
  - 機能ブロック名: 03_FB_urban_substrate_exporter
  - 対応ヘッダー: src/J_system/FB/03_FB_urban_substrate_exporter.hpp
  - 参照契約: src/ST/09_PUB_urban_substrate.hpp

- 1項 'USB2' 出力・往復監査・QA 可視化仕様
  1. game/(ID<10進数ID>_P<2桁番号>_U)_<惑星名>.bin ('USB2'):
     - UrbanCommonHeaderST (48B) + StateUrbanSpecST[M] (64B/state) + StatePortalSpecST[E] (24B/portal) + Zlib/Deflate+Sub 圧縮済み 4ch 環境場 (720x360x4) をチャンク出力し、OS Read-Only 属性を付与する。
     - 書き出し後にスタンドアロンローダー jsys_load_urban_common_bin_03_fb で読み戻し、ヘッダ・StateUrbanSpecST・StatePortalSpecST・4ch 環境場展開結果の 100% ビット一致を検証する。
  2. qa/天体<NN>_urban_spec_metrics.txt:
     - 'USB2' サイズ・レイアウト内訳、Zlib 圧縮効率、ステート形状クラス統計、最大内接円半径統計 (mean/median/max)、平坦率、ポータル種別別件数・フォールバック件数を出力する。
  3. qa/天体<NN>_urban_spec_map.png (1440 x 900):
     - 上段 (1440x720): ステート国境・自然境界上に全ステートの最大内接円・2D PCA 主軸・境界ゲート種別色分けを描画。
     - 下段 (1440x180): Ch0 R_hard / Ch1 C_grade / Ch2 Hydro_Guide / Ch3 Resource_Potential の 4 チャンネルを一覧表示。
==============================================================================
