================================================================================
World_Map_Tool リポジトリ案内: README.md
================================================================================

0項 プロジェクト概要および公開目的
- プロジェクト識別名: World_Map_Tool 決定論的ロードオーダー型 3D世界地図生成アーキテクチャ
- 公開目的: 本リポジトリは、統括システム層によるロードオーダー配線と単一責務の機能ブロック群および共有データ構造体層を分離するアーキテクチャ設計と実装の公開記録およびリファレンスである。
- 公開範囲: 本リポジトリに格納されているのは src/ 配下のソースコードおよびサブシステム仕様書のみである。全192ファイルの内訳は .hpp 123件、.cpp 5件、.md 64件とする。外部実行バイナリ、Blender本体、外部入力データ、金型GLB、補助Pythonスクリプト、生成出力、および一時領域は同梱されない。
- 将来の位置づけ: ゲーム製作ツールまたはMOD製作ツールとしての活用方針は未定であり、本公開時点ではオープンソース利用許諾や商用ライセンス提供は行っていない。
- 英語版案内: README_EN.md を参照する。
- 記述規約: 本ドキュメントはプレーンテキスト形式で記述し、説明用および注釈用の丸括弧を排除し、責務境界、データ契約、およびロードオーダーに純化する。

1項 中核アーキテクチャ ロードオーダーSYSおよび機能ブロックFB分離
- ST層 共有データ構造体および契約定義: src/ST/ 配下に00から11までの12ファイルを配置する。すべて共通契約PUBであり外部境界用PTEは存在しない。00、02、03、05、06、07、08、09、11 の全構造体は8バイト、4バイト、2バイト、1バイトの降順自然アライメント、明示的予約メンバによるパディングゼロ、および static_assert によるサイズ検証を実施し、08には offsetof 検証も含む。例外として 01 は CellInputST のみ、04 は HexGridCoordST のみ、10 はPOD構造体5件のみ static_assert を持ち、各ファイルの残余構造体および非所有ワークスペース型には未設定である。
- FB層 機能ブロック群: 各システムの FB/ 配下などに配置される処理関数群とする。完全なゼロヒープ、ゼロファイルIO、ゼロ標準出力、3D非依存が全件で成立しているのは A_system の全50件のFBのみである。A_system 計算バッファは呼び出し元が事前確保し、CelestialPhysicalFieldViewST の生ポインタ群で受け渡す。U_system の FB01 から FB03 も非所有ワークスペースによるゼロヒープ構成だが FB01 および FB03 はファイルIOを持つ。その他の後段システムのFBは動的コンテナ、ファイルIO、またはBlenderスクリプト生成を伴う。
- SYS層 ロードオーダー型統括層: 各サブシステムの実行順を管理し配下のFBを呼び出す統括層とする。A_system、H_system、U_system の統括ヘッダーは独自計算やIOを持たない薄い配線に徹する。B、C、D、E、F、G、I、J、M の各統括層は責務に応じたパラメータ算定、入力検証、バッファ確保、ファイルIO、外部Blenderプロセス起動、往復検証、またはレポート整形も担う。なお D_system/state_eval_main.cpp は SYS を介さず 04_FB を直接呼び出し、unique_planet_main.cpp は任意フラグ時に U/FB/05_FB を直接呼び出し、main.cpp は --substrate-only 不在時に I/FB/01_FB を直接呼び出す。
- 既定パラメータ注入窓口 L00: src/(FB_S01_L00)_celestial_io_input.hpp は共通ブリッジ ST/03 および A、B、C、E、F、G の6システム向けの既定値初期化関数10個を提供する。D、H、I、J、M、U の初期化は各統括層または各ドライバ側で実装される。
- 格子規格とトポロジー整合: ST/04 の現行規格は平頂かつ行千鳥配置であり、一部識別子とコメントには互換名称 odd-q が残存する。単体寸法は幅 148000m、高さ 125800m、STEP_X は 222000m、STEP_Y は 62900m、奇数行は X へ +111000m シフトし、360x360 盤面の物理外接アスペクト比は約 3.52126 : 1 となる。南北極では2行跨ぎ鏡映と経度180度折り返しを行う。A_system は ST/04 をインクルードしないが、内部の (FB_S01_L00_P01)_celestial_history_filter.hpp に同一の行千鳥6近傍トポロジーと奇数行 +0.5 列オフセットを保持する。
- ファイル境界による疎結合: 各システム間を ST 構造体とバイナリ、GLB、WebP 等のファイル境界で分離し、単独モード実行や非破壊検査ツールによる検証を可能とする。

2項 サブシステム構成 src/ 配下
- ST: 00_PUB_celestial_physics.hpp から 11_PUB_glb_mod_patcher.hpp までの共有契約構造体12件。
- A_system: 統括 (ASYS_S03_P01)_celestial_pipeline.hpp とFB50件。ゼロヒープ、ゼロIO、3D非依存で全16天体クラスおよび特異相の物理場、水文DAG、バイオームIDを決定論計算する。
- B_system: 統括 01_SYS_output_runner.hpp とFB18件。6bit河川エッジマスクを含むRAWバイナリ4種である hex_grid_coords.bin、生標高を保持する planet_coords.bin、出力後読み取り専用化する planet_biome_master.bin、planet_river_edges.bin を出力し、純C++23 VP8LロスレスWebPの planet_texture.webp を合成する。既定 tex_scale は 12 であり 360x360 時に 7606x2160 px となり上限は VP8L 14bit 規格の 16383 px である。
- C_system: 統括 01_SYS_process_runner.hpp とFB4件。app/blender/blender.exe 向けPythonスクリプトを生成実行し、data/model/hex_unit.glb 金型を NumPy で一括展開して remove_doubles で溶接する。なお現行コードでは旧分岐フラグが固定されているため hex_block_10x10.glb は未使用である。生標高Z変位、単一WebP貼付、実寸GLBおよび俯瞰接写PNG出力を行う。コード内に特定Blenderバージョンの固定表記はない。
- D_system: 独立QAツール群。01_SYS_debug_cycle_runner.hpp は A、B、Cの個別FB、03_FB_3d_eval_render_passes、および任意で E を直列駆動する。04_FB_state_eval_analyzer は本番アーカイブを読み取り専用で定量解析し比較PNGを出力する。
- E_system: 統括 01_SYS_lod_runner.hpp とFB4件。Blender起動前のC++23処理として 04_FB_boundary_mesh_decimator による海面側面スカート除去および F と G の境界保護付き QEM Edge Collapse 削減を既定ONで実行し、--no-decimate で無効化できる。続けて非線形空間縮小とテクスチャ縮小、LOD後俯瞰接写PNG撮影、GLB出力とバイナリ監査を行う。Draco圧縮は既定OFFであり --draco および --no-draco で切り替える。
- F_system: 統括 01_SYS_border_runner.hpp とFB2件。B_system出力を読み取り専用で参照し、6セクタ構造で全8種の自然境界抽出および双方向対称性監査を行い、読み取り専用の planet_border_edges.bin を出力する。
- G_system: 統括 01_SYS_state_runner.hpp とFB4件。6セクタを段階細分化してステート分割、隣接グラフ構築、自己監査を行い、SST1 と GST1 バイナリ、色分けPNG、3D透過境界オーバーレイWebPを出力する。
- H_system: 統括 01_SYS_external_manifest_runner.hpp とFB1件。任意の data/planet_manifest.csv を参照し、不在時は既定フォールバックを用いて10進planet_idおよび配布命名規約 PlanetManifestST を確定する。
- I_system: 統括 01_SYS_asset_packager_runner.hpp とFB2件。SST1 と GST1 を16bit RLE統合バイナリ UST1 へ圧縮し、Split方式の _split.glb と .bin、および Packed方式の Chunk 2 MAP\0 埋込 _packed.glb を出力して往復一致検証を行う。
- J_system: 統括 01_SYS_urban_substrate_runner.hpp とFB3件。表示層向けに文明非依存の共通規格 USB2 を出力する。ZlibとSubフィルタで圧縮した720x360x4ch環境場、StateUrbanSpecST、StatePortalSpecST、診断PNG、およびメトリクスで構成される。
- M_system: 統括 01_SYS_glb_mod_runner.hpp とFB3件。外部ライブラリ非依存のC++23でGLBコンテナと厳密JSONを処理し、再生成を行わず asset.extras、ノードextras、補助画像、Chunk 2以降の独自チャンクを検査、抽出、編集、冪等移植、往復診断する。
- U_system: 統括 01_SYS_unique_celestial_runner.hpp とFB5件。実測マスターRAW読込、地球17海峡および地峡のトポロジー検証、差分地形パッチとアンカー適用、固定ステートコンパイル、UST1 と USB2 と UAO1 出力、およびBlender bmesh頂点彫刻を担う。

3項 実行エントリポイントおよび実際のロードオーダー
- src/main.cpp プロシージャル本番統合ドライバ:
  - 既定経路: L00 -> A -> B -> C --no-glbで省略 -> F -> G -> E enable_glbかつenable_lod時で既定ON、--no-lodまたは--no-glbで省略 -> H -> I enable_glbまたは--package-glb時 -> J enable_archiveかつUST1確定時 -> アーカイブ格納。--no-archive時はJおよびアーカイブ格納を省略。D、M、Uは未接続。
  - --lod-only 単独モード: L00 -> E のみ。
  - --substrate-only 単独モード: 既存UST1と境界データがある場合はインメモリ再計算の A -> J、不在時は一時領域 scratch/j_solo_tmp_* 経由で A -> B -> F -> G -> H -> I/FB/01_FB -> J。
- src/unique_planet_main.cpp 固有天体ドライバ:
  - 基本経路: L00 -> U 01_SYS経由のFB01からFB03および条件付きFB04 -> B -> C。
  - 任意フラグ: --sculpt-csv または --refine-surface 指定時は C 後に U/FB/05_FB を直接呼び出し、--export-usb2 併用時は U/FB/04_FB を再呼び出しする。--export-lod 指定時は --export-usb2 と --fixed-states 前提で末尾に E を実行する。--preview-only は C で終了。A、D、F、G、H、I、J、Mは未接続。
- src/mod_glb_main.cpp GLBメタデータ編集ドライバ: M のみ実行。エラー時レポート書出のみ M/FB/01_FB ヘルパーを直接参照。
- src/D_system/debug_cycle_main.cpp 独立評価サイクルツール: D 01_SYS経由で L00 -> A -> B -> Cの個別FBと D/03_FB を同一Blenderスクリプトへ連結 -> 任意フラグで E。FからJ、M、Uは未接続。
- src/D_system/state_eval_main.cpp ステート品質定量監査ツール: SYSを介さず 04_FB_state_eval_analyzer を直接呼び出し、既存アーカイブを読み取り専用で解析。

4項 未同梱の外部依存および実行時相対パス
本リポジトリには src/ 以外の以下ディレクトリおよびファイルは同梱されない。なお src/ 実コード内に docs/ や tools/ への直接参照は存在しない。
- app/blender/blender.exe: C、D、E、U 各システムが起動するローカルBlender実行ファイル。
- data/model/hex_unit.glb: C_system が必須参照する単一六角形金型GLB。data/model/hex_block_10x10.glb は構造体既定値に残存するが現行パスでは未使用。
- data/planet_manifest.csv: H_system が任意参照する外部CSVマニフェスト。不在時は既定フォールバックで動作する。
- data/unique_planets/tools/refine_earth_surface_and_mesh.py: U_system が --refine-surface 指定時に参照する補助スクリプト。
- output/: 実行時出力先の bin/、img/、glb/、package/、および本番アーカイブ親ディレクトリ World_Map_Tool_output/。
- scratch/: 一時Pythonスクリプト、削減中間GLB、run.log、および j_solo_tmp_* 作業領域。

5項 サポートおよびコントリビューション方針
- 完全ノーサポート原則: 導入支援、動作保証、個別相談、バグ修正、機能追加、技術解説は提供しない。
- 窓口非設置: GitHub Issues、Discussions、外部Pull Requestの受け付けは行わない。詳細は CONTRIBUTING.md を参照する。
- 現状有姿原則: 本リポジトリのコードおよび文書は現状有姿かつ完全無保証で提供される。

6項 著作権および利用条件
Copyright (C) 2026 TT-taste. All rights reserved.
- 本リポジトリにはオープンソースライセンスおよび商用ライセンスは付帯していない。
- 第三者への複製、改変、再配布、商用利用、および二次的利用の許諾は付与されない。
- アーキテクチャ設計および公開記録としての閲覧のみを想定している。
================================================================================
