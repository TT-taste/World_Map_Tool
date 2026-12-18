==============================================================================
H_system 機能ブロック仕様書: 01_FB_data_manifest_loader
==============================================================================
- 0項 基本情報
  - 機能ブロック名: 01_FB_data_manifest_loader
  - 対応ヘッダー: src/H_system/FB/01_FB_data_manifest_loader.hpp
  - 参照契約: src/ST/07_PUB_state_partition.hpp, src/ST/08_PUB_planet_manifest.hpp

- 1項 外部参照およびフォールバック仕様
  1. data/planet_manifest.csv が存在する場合:
     - 6列 (planet_id_dec,celestial_num,celestial_type,planet_name,planet_seed,exotic_flag) を走査し、実行対象の celestial_type および exotic_flag に一致する行を PlanetManifestST へ格納して loaded_from_external = 1 を設定する。
  2. 外部ファイル不在または該当行なしの場合:
     - compute_planet_id_st07 から算出した 10 進数 planet_id_dec、実行天体番号・標準天体名へフォールバックし、loaded_from_external = 0 を設定する。
  3. 確定値から format_planet_manifest_filenames_st08 を用いて _split.glb / _packed.glb / _S)...bin / _T)...webp の 4 ファイル名を確定する。
==============================================================================
