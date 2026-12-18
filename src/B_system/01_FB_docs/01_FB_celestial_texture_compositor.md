==============================================================================
B_system テクスチャ重層彩色機能ブロック仕様書: 01_FB_celestial_texture_compositor
==============================================================================
- 0項 基本情報および厳格な責務境界
  - 仕様書名: 01_FB_celestial_texture_compositor
  - 対応ヘッダー: src/B_system/FB/01_FB_celestial_texture_compositor.hpp
  - 配置階層: src/B_system/FB/
  - 参照データ契約: ST/00_PUB_celestial_physics.hpp, ST/01_PUB_celestial_biome.hpp (A_systemヘッダーへの直接依存禁止)
  - システム責務:
    - A_systemが計算し ST/00 の CelestialPhysicalFieldViewST 経由で渡された確定物理場データ群を受け取る
    - 全128スロット(ID 00〜127: 全16天体 ID 01〜125 ＋ 特異相 ID 126 ＋ 予約枠)に対応した3層カラー＆PBR粗さパレットを参照する
    - 天体別設定構造体(CelTexConfigSheetST)の制御フラグ(気候ティント・溶岩グロウ・Beer-Lambert水深透過)およびサブピクセル倍率パラメータ(tex_subpixel_scale, 標準12で4K相当4320x4320)に基づき古典絵画的重層彩色合成を単一メモリバッファ上で実行する
    - 生成した単一RGBA画像を外部ライブラリ非依存のロスレスWebP(VP8L / SubtractGreen + Predictor変換)形式で出力する
  - 責務外:
    - 幾何座標・生標高・バイオームマスター・河川エッジマスクのRAWバイナリ出力(02_FB_raw_binary_exporterの専権事項)
    - プレート運動や気候循環・水理DAG計算(A_systemの専権事項)
    - 3Dメッシュ構築、半透明海面プレーン、頂点Z変位、GLB出力(C_systemの専権事項)

- 1項 4フェーズ重層彩色シーケンス
  - フェーズ01 地殻・基盤＆Beer-Lambert水深透過展開:
    - 全128スロットパレットからバイオーム(下位7bit)固有の3層色(Shadow/Midtone/Highlight)と粗さ度を展開する
    - 開液面天体(flag_enable_beer_lambert_ocean != 0)の負標高水域では水深に応じた光学減衰透過グラデーションを適用する
    - 勾配場(slope_permille)が高値の急崖部では下地暗岩トーンへブレンドして岩肌を露出させる
  - フェーズ02 方向性レリーフ陰影＆ラプラシアン曲率AO:
    - 東西円環ラップ・南北端クランプを考慮した隣接標高差分から法線陰影および曲率による尾根ハイライト・谷遮蔽影を加算する
  - フェーズ03 気候・昇華・火山・河川湿潤オーバーレイ:
    - flag_enable_bioclimatic_tint 有効時のみ湿度・気温に応じた植生/乾燥ティントを適用する
    - sublimation_u8 > 0 の領域のみ昇華・凍結ハイライトを適用する(初期値0により未対象天体の白濁を防止)
    - flag_enable_volcanic_glow 有効かつ volcanic_u8 >= volcanic_glow_min_u8 の真の火山領域のみ熱放射グロウを適用する
    - river_edge_mask != 0 の陸地流路および高流量域へ河川湿潤色・低粗さ度を適用する
  - フェーズ04 Bit 7 放射線励起＆WebP出力:
    - biome_id の Bit 7 (BIOME_FLARE_RADIATION_MASK: 0x80) が有効なセルへ放射線励起発光を重畳し、RGBAロスレスWebP (output/img/planet_texture.webp) を出力する
==============================================================================
