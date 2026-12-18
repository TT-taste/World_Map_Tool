==============================================================================
M_system 機能ブロック仕様書: 02_FB_glb_meta_extractor
==============================================================================
- 0項 基本情報
  - 機能ブロック名: 02_FB_glb_meta_extractor
  - 対応ヘッダー: src/M_system/FB/02_FB_glb_meta_extractor.hpp
  - 参照契約: src/ST/11_PUB_glb_mod_patcher.hpp, src/M_system/FB/01_FB_glb_container_io.hpp

- 1項 責務および入出力仕様
  1. inspect 処理:
     - 対象 GLB のヘッダ、全チャンク種別・サイズ・4 バイト整列整合性・SHA-256、asset.extras キー一覧、ノード extras、images/textures 一覧、および Draco 拡張有無を診断し GlbModReportST へ記録する。
  2. extract 処理:
     - バンドル出力先へ manifest.json を生成し、apply:true フラグ・バイト長・ハッシュ・元チャンク種別/順序・メッシュ指紋を記録する。
     - asset.extras が存在する場合は chunk0_extras.json へ整形出力する。
     - nodes 配列に extras を持つノードが存在する場合のみ node_extras.json へ出力する。
     - マテリアル PBR に直接紐付かない画像、または Tex_State_ID_Map を含む補助画像を aux_images フォルダへ無加工ロスレス抽出する。
     - Chunk 2 以降の全独自チャンクを chunks/chunk_<NN>_<TAG>.bin として生バイナリ抽出する。
==============================================================================
