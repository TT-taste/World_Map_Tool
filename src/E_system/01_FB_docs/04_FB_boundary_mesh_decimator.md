# 04_FB_boundary_mesh_decimator

## 役割
`E_system` の第 0 段階（空間・テクスチャ縮小および GLB 書き出しの前段）として、`C_system` が出力した実寸 GLB に対し以下を実行する：

1. **海面側面スカート削除**:
   `Planet_Ocean_Surface` から垂直側面スカート面・非平坦面を除去し、完全単層オープンシート化する。
2. **境界頂点・エッジの保護固定**:
   - マップ外周境界（`link_faces != 2`）
   - `F_system` 自然境界（`planet_border_edges.bin` の `outer_type != 0` / `spoke_type != 0`）
   - `G_system` ステート国境（`planet_<id>_sector_states.bin` で隣接セクタ間または楔形辺を跨いで `state_id` が異なる全エッジ・頂点）
   上記に属する全頂点・エッジを `v_locked = 1` として移動・縮約禁止にする。
3. **固定外領域の適応的 QEM 削減**:
   `Link Condition`（`|N(u) ∩ N(v)| == 2`）と 2D 平面符号付き面積・アスペクト比ガードの下で、数値正規化（`HEX_GRID_STEP_X_M` 除算）済み Garland-Heckbert 4×4 QEM Edge Collapse を実行し、平坦領域を最優先統合する。
4. **UV 再投影・上向き法線再計算・自己監査**:
   `C_system` (`03_FB_material_texture.hpp`) と同一の平面投影式で全頂点 UV を再計算し、`+Y` 上向きスムース法線（海面は厳密 `(0, 1, 0)`）を再構築した上で、`non_manifold_edges == 0`、`duplicate_faces == 0`、`audit_max_locked_disp == 0.0`、全保護エッジ残存を検証する。
