================================================================================
World_Map_Tool Repository Guide: README_EN.md
================================================================================

Section 0 Project Overview and Purpose of Publication
- Project Identifier: World_Map_Tool Deterministic Load-Order 3D World Map Generation Architecture
- Purpose: This repository serves as a public architectural record and reference implementation separating load-order system orchestration, single-responsibility function block groups, and shared data structure contracts.
- Scope of Publication: Only source code and subsystem documents under src/ are included, totaling 192 files: 123 .hpp, 5 .cpp, and 64 .md files. External runtimes, Blender binaries, input datasets, mold GLB assets, helper Python scripts, generated outputs, and scratch directories are excluded.
- Future Direction: Whether this codebase evolves into a game development tool or a modding tool remains undecided. No open-source license or commercial licensing program is offered at this time.
- Japanese Edition: Refer to README.md.
- Style Rule: This document is written in plain text format without explanatory parentheses, focusing strictly on responsibility boundaries, data contracts, and load-order execution flow.

Section 1 Core Architecture Load-Order SYS and Function Block FB Separation
- ST Layer Shared Data Contracts: Located under src/ST/ with 12 files from 00 through 11. All files use PUB shared contracts with no PTE external-swap definitions. Structs in 00, 02, 03, 05, 06, 07, 08, 09, and 11 enforce descending natural alignment across 8-byte, 4-byte, 2-byte, and 1-byte fields, explicit reserved zero-padding members, and static_assert size checks, with offsetof assertions also present in 08. Three files contain exceptions: 01 asserts only CellInputST, 04 asserts only HexGridCoordST, and 10 asserts only its five POD structs while leaving non-owning UniqueCelestialWorkspaceST without a static_assert.
- FB Layer Function Blocks: Processing modules located under subsystem FB/ directories. Strict zero heap allocation, zero file IO, zero standard output, and zero 3D engine dependency are enforced across all 50 FB headers in A_system, where callers pre-allocate buffers and pass raw pointers through CelestialPhysicalFieldViewST. U_system FB01 through FB03 also use non-owning workspaces without heap allocation, though FB01 and FB03 perform file IO. Downstream FB modules in other subsystems use dynamic containers, file IO, or Blender script generation as required.
- SYS Layer Load-Order Orchestrators: Manage execution order and wire child FB modules. A_system, H_system, and U_system orchestrators are thin wiring headers without domain computation or IO. Orchestrators in B, C, D, E, F, G, I, J, and M also handle parameter derivation, input validation, buffer allocation, file IO, external Blender process invocation, round-trip verification, or report formatting. As driver exceptions, D_system/state_eval_main.cpp invokes 04_FB directly without a SYS wrapper, unique_planet_main.cpp calls U/FB/05_FB directly under optional flags, and main.cpp calls I/FB/01_FB directly when --substrate-only lacks existing UST1 data.
- Default Parameter Gateway L00: src/(FB_S01_L00)_celestial_io_input.hpp provides 10 initialization and default functions covering shared bridge ST/03 plus six subsystems: A, B, C, E, F, and G. Subsystems D, H, I, J, M, and U initialize configuration inside their own runners or drivers.
- Grid Layout and Topology Coupling: ST/04 defines a flat-top doubled-row stagger layout while retaining legacy odd-q naming in select identifiers and comments. Unit dimensions are 148000m wide by 125800m high with STEP_X 222000m, STEP_Y 62900m, and +111000m X offset on odd rows, yielding an aspect ratio of roughly 3.52126 : 1 at 360x360 resolution. Polar wrapping applies a 2-row mirror with 180-degree longitude shift. A_system never includes ST/04, but internally maintains the identical row-stagger 6-neighbor topology and +0.5 odd-row column offset inside (FB_S01_L00_P01)_celestial_history_filter.hpp.
- File-Boundary Decoupling: Subsystems exchange ST contracts and explicit binary, GLB, and WebP file boundaries to support standalone execution modes and non-destructive inspection.

Section 2 Subsystem Layout Under src/
- ST: 12 shared contract headers from 00_PUB_celestial_physics.hpp through 11_PUB_glb_mod_patcher.hpp.
- A_system: Runner (ASYS_S03_P01)_celestial_pipeline.hpp and 50 FB headers. Zero-heap, zero-IO, 3D-agnostic deterministic physics, hydrology DAG, 16 celestial classes, and exotic biome computation.
- B_system: Runner 01_SYS_output_runner.hpp and 18 FB headers. Exports 4 raw binaries: hex_grid_coords.bin, unclamped raw elevation planet_coords.bin, read-only planet_biome_master.bin, and 6-bit river mask planet_river_edges.bin, plus pure C++23 VP8L lossless WebP planet_texture.webp. Default tex_scale is 12, producing 7606x2160 px at 360x360, capped at the VP8L 14-bit limit of 16383 px.
- C_system: Runner 01_SYS_process_runner.hpp and 4 FB headers. Generates and runs Python scripts on app/blender/blender.exe, expanding data/model/hex_unit.glb via NumPy and welding with bmesh.ops.remove_doubles. Current code flags keep hex_block_10x10.glb unused. Applies raw Z displacement, single WebP PBR mapping, master GLB export, and preview plus closeup PNG rendering. No specific Blender version number is hardcoded in src/.
- D_system: Independent QA suite. 01_SYS_debug_cycle_runner.hpp orchestrates A, B, individual C FBs, 03_FB_3d_eval_render_passes, and optional E. 04_FB_state_eval_analyzer performs read-only quantitative archive auditing and comparison PNG rendering.
- E_system: Runner 01_SYS_lod_runner.hpp and 4 FB headers. Runs pre-Blender C++23 ocean skirt removal and F+G border-locked QEM edge collapse decimation via 04_FB_boundary_mesh_decimator by default, disableable with --no-decimate. Follows with nonlinear spatial and texture scaledown, LOD preview and closeup PNG rendering, GLB export, and binary audit. Draco compression defaults to OFF and toggles via --draco and --no-draco.
- F_system: Runner 01_SYS_border_runner.hpp and 2 FB headers. Reads B_system binaries in read-only mode, extracts 8 natural border types over 6-sector cells, audits bidirectional symmetry, and writes read-only planet_border_edges.bin.
- G_system: Runner 01_SYS_state_runner.hpp and 4 FB headers. Subdivides 6 sectors into states, builds adjacency graphs, self-audits, and outputs SST1 and GST1 binaries, color-coded PNGs, and transparent border overlay WebP textures.
- H_system: Runner 01_SYS_external_manifest_runner.hpp and 1 FB header. Reads optional data/planet_manifest.csv with fallback defaults to resolve decimal planet_id values and PlanetManifestST naming conventions.
- I_system: Runner 01_SYS_asset_packager_runner.hpp and 2 FB headers. Packs SST1 and GST1 into 16-bit RLE unified binary UST1, exports both Split _split.glb plus .bin and Packed Chunk 2 MAP\0 _packed.glb variants, and runs round-trip verification.
- J_system: Runner 01_SYS_urban_substrate_runner.hpp and 3 FB headers. Exports civilization-agnostic presentation specification USB2 containing Zlib plus Sub compressed 720x360x4ch environment fields, StateUrbanSpecST, StatePortalSpecST, diagnostic PNGs, and metrics.
- M_system: Runner 01_SYS_glb_mod_runner.hpp and 3 FB headers. Dependency-free C++23 GLB container and strict JSON tool performing non-regenerative inspection, extraction, editing, idempotent injection, and round-trip diagnostics across asset.extras, node extras, auxiliary images, and custom Chunk 2+ payloads.
- U_system: Runner 01_SYS_unique_celestial_runner.hpp and 5 FB headers. Handles real-world master RAW loading, Earth 17 strait and isthmus topology validation, differential terrain patches and anchor overrides, fixed state compilation, UST1 plus USB2 plus UAO1 bridging, and Blender bmesh vertex sculpting.

Section 3 Entry Points and Actual Pipeline Load Order
- src/main.cpp Procedural Production Driver:
  - Default Route: L00 -> A -> B -> C skipped with --no-glb -> F -> G -> E active by default when enable_glb and enable_lod, skipped with --no-lod or --no-glb -> H -> I when enable_glb or --package-glb -> J when enable_archive and UST1 confirmed -> archive. Both J and archive are skipped with --no-archive. Subsystems D, M, and U are not invoked.
  - --lod-only Standalone Mode: L00 -> E only.
  - --substrate-only Standalone Mode: in-memory A -> J when UST1 and border edges exist, otherwise A -> B -> F -> G -> H -> I/FB/01_FB -> J through scratch/j_solo_tmp_*.
- src/unique_planet_main.cpp Unique Celestial Driver:
  - Base Route: L00 -> U via 01_SYS running FB01 through FB03 and conditional FB04 -> B -> C.
  - Optional Flags: --sculpt-csv or --refine-surface calls U/FB/05_FB directly after C, and re-runs U/FB/04_FB when paired with --export-usb2. --export-lod executes E at the end when paired with --export-usb2 and --fixed-states. --preview-only exits after C. Subsystems A, D, F, G, H, I, J, and M are not invoked.
- src/mod_glb_main.cpp GLB Metadata Patching Driver: Executes M only, referencing M/FB/01_FB helpers on error reports.
- src/D_system/debug_cycle_main.cpp Independent Evaluation Cycle Tool: Calls D 01_SYS chaining L00 -> A -> B -> C FBs combined with D/03_FB in one Blender script -> optional E. Subsystems F through J, M, and U are not invoked.
- src/D_system/state_eval_main.cpp Quantitative State Audit Tool: Calls 04_FB_state_eval_analyzer directly without a SYS wrapper for read-only archive inspection.

Section 4 Excluded External Dependencies and Runtime Relative Paths
Directories and files outside src/ are not bundled in this repository. No source file under src/ directly references docs/ or tools/.
- app/blender/blender.exe: Local Blender executable invoked by C, D, E, and U subsystems.
- data/model/hex_unit.glb: Required single hexagon mold GLB used by C_system. data/model/hex_block_10x10.glb remains in struct defaults but is unused on the active path.
- data/planet_manifest.csv: Optional external CSV manifest read by H_system with built-in fallback.
- data/unique_planets/tools/refine_earth_surface_and_mesh.py: Optional helper script referenced by U_system under --refine-surface.
- output/: Runtime output tree including bin/, img/, glb/, package/, and production archive root World_Map_Tool_output/.
- scratch/: Temporary Python scripts, decimated intermediate GLBs, run.log, and j_solo_tmp_* workspaces.

Section 5 Support and Contribution Policy
- Strict No-Support Policy: Setup help, operational guarantees, consultations, bug fixes, feature requests, and technical support are not provided.
- Closed Public Channels: GitHub Issues, Discussions, and external pull requests are not accepted. Refer to CONTRIBUTING.md.
- As-Is Provision: All source code and documents are provided strictly as-is without warranty of any kind.

Section 6 Copyright and Terms
Copyright (C) 2026 TT-taste. All rights reserved.
- No open-source license or commercial license is attached to this repository.
- No permission is granted to copy, modify, redistribute, commercially exploit, or create derivative works from these files.
- This repository is published solely for viewing as an architectural record and engineering reference.
================================================================================
