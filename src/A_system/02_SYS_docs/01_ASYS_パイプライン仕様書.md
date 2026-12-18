==============================================================================
システム統括パイプライン仕様書: (ASYS_S03_P01)_celestial_pipeline
==============================================================================
- 0項 基本情報および責務境界 (Separation of Concerns)
  - 仕様書名: ASYS_S03_P01_celestial_pipeline
  - 配置階層: src/A_system/
  - 提供公開関数: execute_celestial_pipeline_s03_p01_fb
  - 参照データ契約:
    - ST/00_PUB_celestial_physics.hpp (CelestialSimConfigST, CelestialPhysicalFieldViewST, CelestialHistoryPlanST)
    - ST/01_PUB_celestial_biome.hpp (全16天体＋特異相ルールシート, CelestialRuleSheetUnionST, BIOME_FLARE_RADIATION_MASK)
  - 責務 (In-Scope):
    - 天体物理境界設定(CelestialSimConfigST)と外部注入ルールシート群(CelestialRuleSheetUnionST / ExoticRuleSheetST)を受け取る
    - 物理場初期化および歴史フィルタ(L00-P01) -> 天体クラス別3幕シミュレーション(L01〜L16: P01 -> P02 -> P03) -> 歴史上書き・特異相修飾(L00-P02)を物理因果律順に直列配線する
    - 呼び出し元が事前確保した非所有SoA物理場ビュー(CelestialPhysicalFieldViewST)へ生標高・気候・勾配・水文DAG(flow_accum/downslope_index)・確定バイオームIDを充填する
  - 責務外事項 (Out-of-Scope):
    - ディスクI/O、ファイルパス保持、RAWバイナリやJSON・WebPの出力(B_systemの専権事項)
    - 六角形6bit河川エッジマスクへの変換(B_systemの専権事項)
    - 六角形金型配置、Blender 3Dメッシュ、描画用Z=0m平坦化クランプ(C_systemの専権事項)
    - 動的ヒープ確保(std::vector等)および天体パラメータのハードコーディング

- 1項 パイプライン直列実行シーケンス (純粋物理因果律配線)
  1. [Pre-flight & Init (L00-P01)]: 入力検証・球面物理場初期化
     - sim_cfg の格子寸法・総セル数・field ポインタ群の非NULL検証(不正時は FAIL_SYS_INVALID_GRID_SIZE / FAIL_SYS_NULL_FIELD_PTR 返却)
     - 呼び出し: init_celestial_physical_fields_l00_fb
     - odd-q奇数列千鳥の球面座標(nx, ny, nz, lat_mrad, lon_mrad, substellar_mrad)を算出し、全物理場配列を初期状態(volcanic_u8=0, sublimation_u8=0, radiation_u8=0)へ初期化
  2. [L00 History Filter]: 物理境界型 惑星史実行計画の導出
     - 呼び出し: evaluate_celestial_history_filter_s01_l00_p01_fb
     - CelestialSimConfigSTの恒星放射・惑星年齢・離心率・軸傾斜・初期活動度から恒星進化と内部冷却減衰を評価し、CelestialHistoryPlanSTを決定論的に生成
  3. [L01〜L16]: 天体クラス別 3幕物理シミュレーション直列駆動
     - sim_cfg.celestial_type に応じ、外部注入されたルールシート参照を用いて各天体の P01 -> P02 -> P03 を直列実行
     - 水文計算が必要な天体では L00 の solve_planetary_hydrology_dag_l00_fb (Planchon-Darboux凹地埋立＋流量累積) を呼び出し、flow_accum / downslope_index / downslope_dir を確定
     - 勾配計算は解像度一貫スケール則 (compute_planetary_slope_permille_l00_fb) を使用
  4. [L00-P02 History & Exotic Override]: 歴史時代介入 ＆ 特異放電・Bit 7放射線修飾
     - 呼び出し: apply_history_epoch_override_s01_l00_p02_fb
     - is_pristine_boring == 0 の天体に対して歴史地質痕跡を上書き適用
     - flag_enable_exotic_singularity != 0 時、radiation_u8場を算出しアーク放電峡谷(ID 126)置換および高放射線被曝帯への Bit 7 (0x80) 修飾を適用

- 2項 データ移動契約およびゼロ依存規約
  - ゼロヒープ契約: A_system配下の全ヘッダーで std::vector / new / malloc の使用を厳禁し、呼び出し元が事前確保した CelestialPhysicalFieldViewST 上の連続配列および scratch 配列のみを使用する。
  - 後工程非依存契約: 02_PUB_blender_pipeline.hpp / 03_PUB_pipe.hpp / 04_PUB_output_geometry.hpp を一切参照しない。
==============================================================================
