# Changelog

All notable changes to BlendRay are documented in this file.

## [Unreleased]
### Added
- Upgraded TripoSR surface smoothness and interactive mesh cleanup: added pre-Marching-Cubes 3D Gaussian density smoothing (`scipy.ndimage.gaussian_filter`), small floating-speck island removal, scaled Taubin smoothing + graph-neighbor color blending (`--smooth 0.0..1.0`, `plugins/ai_worker/worker.py`), a `Smoothness` slider in `AI Image-to-3D (Beta)`, and a seam-safe `smoothImportedMesh()` + `Smooth Mesh` button in `GIZMO` (`mesh_asset.h/.cpp`, `ai_worker_runner.h/.cpp`, `ui.h/.cpp`).
- Upgraded `AI Image-to-3D (Beta)` with **Level 1 TripoSR quality improvements** (small-sprite `LANCZOS` pre-upscaling, `trimesh.smoothing.filter_taubin` surface smoothing + re-sampled colors, optional `xatlas`+`moderngl` UV texture baking, `Fast (192)` / `Balanced (256)` / `High (320)` quality presets, front-facing `+Z` alignment, and softer linear-albedo shading in `shaders/mesh.frag`) AND **Level 2 selectable backends** (`Local: TripoSR`, `Local: Hunyuan3D-2mini` via `setup_hunyuan.ps1`, `Cloud: Tripo3D API`, `Cloud: fal.ai Hunyuan3D`) with scoped child-env API key passing (`RAYFIELD_AI_API_KEY` / `TRIPO_API_KEY` / `FAL_KEY`).
- Added external mesh import (`File -> Import Mesh (.glb, .obj)...`) with a self-contained glTF 2.0 / GLB & OBJ/MTL parser (`mesh_asset.h/.cpp`), automatic geometry normalization (horizontally centered on `y_min = 0`, max bounding extent scaled to `2.0` units), smooth area-weighted normal generation when absent, per-vertex `COLOR_0` + base-color texture shading via a separate OpenGL rasterized overlay pass (`shaders/mesh.vert`, `shaders/mesh.frag`, `renderer.h/.cpp`) leaving `MODEL_ONLY` compute dispatches untouched, `SCENE` visibility/`Ref`/`Delete` controls, `GIZMO` TRS editing (`ui.cpp`), `.blendray` serialization (`imported_meshes` compatible with `PROJECT_SCHEMA_VERSION = 2` with non-blocking missing-asset warning, `project.cpp`), and `--test-mesh-import` verification (`bench.h/.cpp`, `main.cpp`).
- Added optional isolated local TripoSR Image-to-3D worker in `plugins/ai_worker/` (`worker.py`, `setup_venv.ps1`, `requirements.txt`, `README.md`, `THIRD_PARTY_NOTICES.txt`) and asynchronous background runner + `AI Image-to-3D (Beta)` UI panel (`ai_worker_runner.h/.cpp`, `ui.h/.cpp`, `main.cpp`) with one-click in-app `.venv` setup (`Install AI Worker (One-Time)`), Win32 Job Object cancellation, GPU vendor-aware CUDA/CPU default, `.venv`/CUDA/weights auto-detection, elapsed progress, stderr error reporting, and auto-import.
- Added primary-hit Albedo (`uAlbedoOut`) and World Normal (`uNormalOut`) AOV buffers (`pathtracer.comp`), dynamic Intel Open Image Denoise loader (`oidn_denoiser.h/.cpp` for `OpenImageDenoise.dll` with seamless AOV-guided edge-stopping joint bilateral fallback), AgX / ACES / Neutral tone mapping, and Exposure EV control (`display.frag`, `renderer.h/.cpp`, `ui.cpp`, `bench.cpp`).
- Added equirectangular `.hdr` & built-in studio HDRI environment maps with 2D marginal/conditional CDF (`lum * sin(theta)`) importance sampling + MIS NEE (`textures.h/.cpp`, `renderer.h/.cpp`, `pathtracer.comp`, `ui.cpp`, `project.cpp`).
- Replaced naive dielectric/diffuse bounces with Heitz GGX VNDF BRDF + Charlie fabric sheen + clearcoat GGX + Multiple Importance Sampling (`powerHeuristic`), soft sun cone NEE+MIS, multi-light NEE (Point Light + Rim/Fill Light), R2 quasi-random low-discrepancy sampling + tent pixel filter, and luminance-preserving firefly clamping (`pathtracer.comp`, `renderer.h/.cpp`, `ui.cpp`).
- Replaced built-in Wood texture with smooth tileable periodic-noise wood grain (rings + organic warp + fine longitudinal pores) and added 6-level trilinear mipmaps on `uCol` and `uDec` (`textures.cpp`, `pathtracer.comp`), footprint-filtered 3D procedural materials (`Wood`, `Fabric`, `Stone`, `Brushed Metal`, `Painted`, `Plastic`), curvature-based `Edge Wear` mask, `Sheen` control, and 6 one-click material presets in `MATTER` (`ui.cpp`).
- Extended `Shape`, `GpuShape` (352 bytes), and `Settings` for Phase 1 procedural materials (`procMat`, `procScale`, `edgeWear`, `sheen`), tone mapping/exposure/firefly clamp, HDRI environment, and rim light (`scene.h`, `pathtracer.comp`), plus `glGenerateMipmap` & texture unit constants (`gl_loader.h`); bumped `.blendray` to `PROJECT_SCHEMA_VERSION = 2` with v1 backwards migration (`project.h`, `project.cpp`).
- Bench-only ablation flags (`--bounces`, `--no-shadows`, `--half-march`, `--no-textures`, `--denoise`) and display-pass timing (`display_ms`) in `pathtracer.comp`, `renderer.h/.cpp`, and `bench.cpp`, plus Condition 5 performance cost breakdown in `bench/cost_breakdown.json`.

### Changed
- Cached all compute and display shader `glGetUniformLocation` handles once at `ComputeRenderer::init()` instead of querying every dispatch (`renderer.h`, `renderer.cpp`).

### Fixed
- Fixed TripoSR `PyMCubes`/`skimage` marching-cubes axis swap (`verts[:, [2, 1, 0]]`), applied `to_gradio_3d_orientation()` for upright Y-up `.glb` exports, skipped redundant `rembg` sessions on transparent RGBA sprites (`plugins/ai_worker/worker.py`), and fixed sRGB double-gamma lighting washout in `shaders/mesh.frag` (`srgbToLinear`).
- Fixed TripoSR `state_dict` load failure under `transformers 5.x` by remapping legacy `image_tokenizer.model.encoder.layer.*` ViT keys to `image_tokenizer.model.layers.*` (`_remap_vit_state_dict`, `_load_tsr_model` in `plugins/ai_worker/worker.py`), capped `AiWorkerRunner` error strings to 280 chars (`ai_worker_runner.cpp`), and refreshed environment/weights status immediately upon job completion (`ui.cpp`).
- Fixed `AI Image-to-3D (Beta)` false-positive `Worker Ready (System Python)` status by running a hidden `worker.py --check` dependency and CUDA probe in `AiWorkerRunner::detectEnvironment()`, defaulting device selection to `CPU` when CUDA is unavailable, wrapping the status badge onto its own line, adding a `PyMCubes`/`skimage` marching-cubes shim (`_ensure_torchmcubes`), removing invalid `git+...TripoSR.git`/`torchmcubes` pip entries, and adding `plugins/ai_worker/setup_venv.ps1` (`worker.py`, `requirements.txt`, `README.md`, `ai_worker_runner.h/.cpp`, `main.cpp`, `ui.cpp`).
- Fixed Dear ImGui duplicate ID conflict between `"Wood"` in `Material Presets` and `"Wood"` in `Default Textures` using scoped `PushID`/`PopID` (`ui.cpp`).
- Fixed gizmo transforms on shapes inside nested and rotated `SHAPE_GROUP` hierarchies by composing full parent world transform chains (`computeParentWorldTransform`, `computeShapeWorldTransform`, `worldPosToLocal`, `worldW2LToLocalEuler` in `scene.h`, `ui.cpp`), matching `flattenScene()`; added `--test-group-gizmo` verification (`bench.h`, `bench.cpp`, `main.cpp`).
- Fixed top-bar `Export` button clipping and applied HiDPI UI/font/panel scaling via `glfwGetWindowContentScale` and `CalcTextSize` layout sizing (`main.cpp`, `ui.h`, `ui.cpp`); added `--test-ui-dpi` verification across `1080p`/`1440p` and `100%–200%` DPI (`bench.h`, `bench.cpp`).
- Eliminated Model-mode horizontal black stripes by keeping interactive Model mode un-tiled (`uTileGrid = 1`) with automatic resolution-scale fallback (`100% -> 50% -> 25%`) when slow, and presenting only completed full-frame renders (`m_presentTex`) across Model and Render sample 0 (`renderer.h`, `renderer.cpp`); added `--max-model-ms` and `--scale` flags to `--bench` (`bench.cpp`).
- Wired `Ctrl+D` keyboard shortcut in `main.cpp` to duplicate the selected stroke.
- Added `Round` (`rnd`) bevel radius support to `SHAPE_CYLINDER` on both GPU (`pathtracer.comp`) and CPU (`exporter.cpp`).
- Removed artificial `min(2, bounces)` cap on stationary sample 0 in Render mode (`renderer.cpp`).
- Eliminated 32-bit PCG seed overflow at high sample counts via 3-way hash mixing (`pathtracer.comp`).
- Replaced approximate `pow(2.2)` / `pow(1/2.2)` sRGB conversions with exact IEC 61966-2-1 transfer functions (`math3d.h`, `display.frag`).
- `ComputeRenderer::savePng` now exports the accumulated render texture (`m_accumTex`) through the offscreen display FBO instead of capturing the window backbuffer with UI chrome.

### Added
- Driver-reset safety: in-process `--watchdog` thread (default `120 s`) in `--bench`, `GLFW_LOSE_CONTEXT_ON_RESET` context creation with fallback, `glGetGraphicsResetStatus` check after dispatches, and in-app GPU reset recovery modal (`Restart Renderer`).
### Added
- Versioned `.blendray` project save/load (`project.h/.cpp`, `schema_version: 1` with migration hook) preserving all strokes, groups, materials, environment, camera, settings, and embedded/relative image & text sources (rebuilding EDT textures on load).
- Atomic project writes (temp file + `MoveFileExA`), 60-second autosave recovery (`autosave_recovery.blendray`), unsaved-changes confirmation dialog, dirty `*` window title marker, recent files menu, `Ctrl+N`/`Ctrl+O`/`Ctrl+S`/`Ctrl+Shift+S`, and `--test-project` round-trip test.
- Headless `--bench` CLI harness (`--no-tile`, `--budget`, `--out`, `--ref`, `--tol`, `--json`) with offscreen FBO rendering, GPU `GL_TIME_ELAPSED` timer queries, deterministic 300-stroke stress scene (`stress300`), and PNG MAD regression comparison.
- Time-budgeted adaptive tiling (`250 ms` default, `500 ms` hard max, conservative `8x8` initial grid with hysteresis) applied to both Render mode (including sample 0) and Model mode with `glFinish()` per tile.

## [0.1.0-phase0] - 2026-12-06
### Added
- Native C++20 + OpenGL 4.6 compute shader SDF modeler and progressive path tracer (`G:\RayField\native`).
- 14 SDF primitive types (including 8-point Catmull-Rom spline curves and GDI-rasterized 2D EDT 3D text extrusion).
- Smooth/chamfer CSG booleans, paint mode, nested groups, and 8 domain modifiers.
- 4-column docked resizable Dear ImGui studio UI with direct 3D canvas gizmos, ViewCube, and 100-object schematics library.
- Multi-threaded Surface Nets mesh export to OBJ, STL, and glTF 2.0 (`.glb`).
- Phase 0 technical audit documented in `ARCHITECTURE.md`.
