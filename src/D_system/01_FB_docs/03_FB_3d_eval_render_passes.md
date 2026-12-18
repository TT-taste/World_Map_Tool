==============================================================================
D_system 機能ブロック仕様書: 03_FB_3d_eval_render_passes
==============================================================================
- 0項 基本情報
  - 機能ブロック名: 03_FB_3d_eval_render_passes
  - 対応ヘッダー: src/D_system/03_FB_3d_eval_render_passes.hpp
  - 配置階層: src/D_system/
  - 参照契約: src/ST/02_PUB_blender_pipeline.hpp, src/ST/04_PUB_output_geometry.hpp, src/C_system/FB/03_FB_material_texture.hpp

- 1項 責務および設定構造体
  - 公開関数: append_3d_eval_passes_script_d03_fb(out_py_script, cfg, eval_cfg)
  - 設定構造体 Eval3DRenderConfigST:
    - 入力パス: biome_bin_path, river_bin_path, coords_bin_path, final_glb_path (任意)
    - 出力パス: eval_dir_path (既定: latest_eval/eval), metrics_txt_path (既定: latest_eval/eval_3d_metrics.txt)
    - 幾何・カメラ定数: z_scale_multiplier (既定 35.0), ocean_level_m (0.0), col_step_x_m / row_step_y_m / odd_row_offset_x_m (ST/04 定数連携), overview/closeup カメラ角・解像度 (ortho_res_px=1600, closeup_res=1920x1080), flag_enable_closeup

- 2項 実 3D モデル評価出力仕様
  - 定量評価レポート (eval_3d_metrics.txt):
    - C_system が構築した実体 3D メッシュ (Planet_Terrain_Diorama) および海面 (Planet_Ocean_Surface) の頂点 Z・真法線・傾斜角分布・海岸/水文指標を算出し書き出す。
  - 常時出力 8 種 PNG (run_eval 有効時、eval/ 配下):
    1. eval_3d_heightmap_ortho.png (実 3D Z 段彩 + 等高線正射影)
    2. eval_3d_biome_ortho.png (バイオーム ID 高コントラスト色分け正射影)
    3. eval_3d_slope_ortho.png (真法線傾斜角ヒートマップ正射影)
    4. eval_3d_hydrology_ortho.png (河川エッジ・デルタ・断崖可視化正射影)
    5. eval_3d_clay_overview.png (無彩色クレイ陰影俯瞰)
    6. eval_3d_shaded_ortho.png (実シェーディング正射影)
    7. eval_3d_surface_zoom.png (地表注目クローズアップ)
    8. eval_3d_islands_overview.png (島嶼域俯瞰)
  - クローズアップ有効時追加出力 10 種 PNG (flag_enable_closeup != 0):
    - eval_3d_heightmap_closeup.png, eval_3d_biome_closeup.png, eval_3d_slope_closeup.png, eval_3d_hydrology_closeup.png, eval_3d_clay_closeup.png, eval_3d_hoi4_tactical_view.png, eval_3d_sun_nw.png, eval_3d_sun_se.png, eval_3d_coast_mountain_low.png, eval_3d_polar_edge_check.png
==============================================================================
