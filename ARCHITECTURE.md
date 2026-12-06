# BlendRay Architecture (Phase 0 Audit)

> **Scope:** Full technical baseline of the BlendRay repository (`G:\RayField`) captured during Phase 0 prior to Phase 1. No application code or shader behavior was modified during this audit.

---

## 1. Repository Layout & Build System

- **Version Control:** `G:\RayField` is **not** currently a Git repository (no `.git` directory).
- **Active Native Application (`G:\RayField\native\`):** C++20 / OpenGL 4.6 desktop application (~5,960 LOC across 18 source, shader, and build files).
  - `native/CMakeLists.txt` (93 lines) — CMake 3.20+ / Ninja Release build configuration (`-O3 -DNDEBUG`).
  - `native/src/` (14 files):
    - Core / Platform: `main.cpp`, `gl_loader.h`, `math3d.h`
    - Scene & Library: `scene.h`, `schematics.h`, `schematics.cpp`, `textures.h`, `textures.cpp`
    - Renderer & Export: `renderer.h`, `renderer.cpp`, `exporter.h`, `exporter.cpp`
    - Studio UI & Gizmos: `ui.h`, `ui.cpp`
  - `native/shaders/` (3 files): `pathtracer.comp` (901 lines), `display.vert` (5 lines), `display.frag` (37 lines).
  - `native/assets/` (4 PNGs): `blendray_logo.png`, `buttons1.png` (8×4 icon atlas), `sliders_sheet.png` (custom slider/toggle/checkbox sheet), `icons_sheet.png` (legacy copy, currently unused; `main.cpp:98` loads `buttons1.png`).
- **Legacy Web Prototype (`G:\RayField\src\` & root):** Vite 6.2 + Vitest 3.0 WebGL2 SDF modeler (`package.json`, `vite.config.js`, `index.html`, `dist/`, `public/`, `tests/rayfield.test.js`, `SDF Modeler & Path Tracer (1).html`) + UI/showcase `.webp` mockups and `blendray_logo.png`. Kept untouched; not part of the native build.
- **Build Toolchain & Dependencies (`native/CMakeLists.txt`):**
  - Compiler: MinGW-w64 UCRT `g++` (`C++20`, `-static-libgcc -static-libstdc++ -static -lpthread`).
  - `FetchContent` dependencies:
    - **GLFW 3.4** (`GIT_SHALLOW TRUE`, docs/tests/examples/install disabled).
    - **Dear ImGui v1.91.8** (compiled into static `imgui_lib` with `imgui_impl_glfw.cpp` and `imgui_impl_opengl3.cpp`).
    - **stb** (`master`, unpinned — `stb_image.h` in `textures.cpp:8`, `stb_image_write.h` in `renderer.cpp:8`).
  - Win32 system link libraries: `opengl32`, `comdlg32`, `gdi32`, `user32`, `shell32`, `dwmapi`.
  - Discrete GPU preference: `main.cpp` exports `NvOptimusEnablement = 1` and `AmdPowerXpressRequestHighPerformance = 1`.
  - Post-build copy (`CMakeLists.txt:86-93`): copies `shaders/` and `assets/` into `$<TARGET_FILE_DIR:BlendRay>` on link.

---

## 2. SDF Evaluation Path (GPU Compute vs CPU Mirror)

BlendRay evaluates Signed Distance Fields in two places:
1. **GPU Compute Shader** (`native/shaders/pathtracer.comp`) — primary rendering, shadows, AO, normals, and progressive path tracing.
2. **CPU Mirror** (`native/src/exporter.cpp`) — viewport ray-picking (`pickRayCpu`) and multi-threaded Surface Nets mesh extraction (`buildMeshMultiThreaded`).

### Primitives (`ShapeType`, `scene.h:11-26`)
| ID | Enum | GPU (`pathtracer.comp`) | CPU (`exporter.cpp`) | Notes |
|---|---|---|---|---|
| 0 | `SHAPE_SPHERE` | Exact sphere or L-norm superellipsoid (`spherePower`, `* 0.72` bound) | Matches GPU | |
| 1 | `SHAPE_BOX` | Exact rounded box (`rnd`) | Matches GPU | |
| 2 | `SHAPE_TORUS` | Exact torus (`size.x` R, `size.y` r) | Matches GPU | |
| 3 | `SHAPE_CYLINDER` | Exact cylinder (`size.x` r, `size.y` h) | Matches GPU | `rnd` bevel currently ignored on GPU & CPU |
| 4 | `SHAPE_CAPSULE` | Exact vertical capsule | Matches GPU | |
| 5 | `SHAPE_IMAGE` | 2D EDT `uImg` extrusion along Z + `rnd` bevel | Plain box fallback (`exporter.cpp:279-282`) | CPU discards EDT float buffer |
| 6 | `SHAPE_CONE` | Exact IQ cone + `rnd` | Matches GPU | |
| 7 | `SHAPE_ELLIPSOID` | IQ gradient-normalized ellipsoid | Matches GPU | |
| 8 | `SHAPE_HEXPRISM` | Exact hex prism + `rnd` | Matches GPU | |
| 9 | `SHAPE_PYRAMID` | Exact IQ pyramid | Matches GPU | |
| 10 | `SHAPE_TEXT` | Win32 GDI rasterized → 2D EDT `uImg` extrusion | Plain box fallback | 6 Windows font faces |
| 11 | `SHAPE_GROUP` | Flattened to `OP_BEGIN_GROUP (98)` / `OP_END_GROUP (99)` | Matches GPU | `flattenScene` caps at `depth >= 3` |
| 12 | `SHAPE_CURVE` | 3 pts = analytical cubic-root quadratic Bezier `sdCurve`; 4–8 pts = C1 Catmull-Rom cubic Bezier spline (`sdSpline`/`sdCurve4`, 12-bracket + 4 Newton-Raphson + Lipschitz slope factor) | Matches curve math, omits slope Lipschitz denominator (`exporter.cpp:88, 140`) | 3–8 control points |
| 13 | `SHAPE_TRAPEZOID` | 2D convex 4-vertex CCW polygon extruded along Z + `rnd` | Matches GPU | `trapTopWidth`, `trapTopOffset` |

### CSG Operators, Group Stack & Modifiers
- **CSG Ops (`CsgOp`, `scene.h:28-33`):** `CSG_UNION (0)`, `CSG_SUBTRACT (1)`, `CSG_INTERSECT (2)` with polynomial smooth min/max (`k`) or GPU-only 45° chamfer (`chamfer`), plus `CSG_PAINT (3)` (material-only smoothstep blend over `max(k, 0.005)`, skipped in `mapDistNoGround`). `chamfer` is missing in CPU `combCpu` (`exporter.cpp:182-202`) and omitted when packing `OP_END_GROUP` (`scene.h:433-439`).
- **Group Stack:** Depth-4 stack (`stk[4]`) in `pathtracer.comp:449, 487` and `exporter.cpp:206`.
- **Domain Modifiers (`pathtracer.comp:351-445`, `exporter.cpp:214-287`):**
  1. World-space mirror (`mirror[0..2]` via `abs(pp)`).
  2. Radial array (`arrayMode == 2`, angular repetition around world Y).
  3. World-to-local rotation `q = R * (pp - worldPos)`.
  4. Linear array (`arrayMode == 1`, clamped repetition along local X, 2–12 instances).
  5. Taper (`q.xz /= sT`, `taperScale = min(sT, 1.0)`), Twist (around local Y), Bend (around local Z).
  6. Post-primitive `d *= taperScale`, `shell` (`abs(d) - shell`), cylindrical `hole` (`max(d, -(length(q0.xz) - hole))`).
- **Culling (`scene.h:362-383`, `pathtracer.comp:465-472, 502-511`):** Per-shape bounding sphere `estimateBoundR()` skips `CSG_UNION` and `CSG_PAINT` on GPU when outside `r + k + margin`. Returns `1e5f` (culling disabled) whenever `arrayMode > 0` or `twist`/`bend`/`taper` are non-zero; Subtract/Intersect/Groups are never culled, and no BVH or spatial acceleration structure exists.
- **2D EDT Pipeline (`textures.cpp:122-161, 377-498`):** Felzenszwalb-Huttenlocher separable 1D/2D Euclidean Distance Transform (`edt1`/`edt2`) at `TEX_NI = 256` uploaded to `GL_R16F` `uImg` (8 slots); `loadImageSdf` also dilates RGB 16 iterations (`dilateRgba`) into `uCol`.
- **Marching / Shading Tolerances:**
  - GPU `march()` (`pathtracer.comp:576-586`): 96 steps, hit `< 0.0008 * t + 0.0004`, step `max(d * 0.94, 0.001)`, `maxT = 55.0`. Flat ground (`groundMode 1..4`) uses exact `intersectFlatGround` (`t < 160.0`); Cyclorama (`groundMode == 5`) is raymarched.
  - GPU `calcNormal()`: 4-tap tetrahedron finite differences (`eps = 0.0005`).
  - GPU `calcAO()`: 4 taps (`h = 0.02 + 0.095*i`, decay `0.70`, clamp `[0.14, 1.0]`).
  - GPU `softShadow()` (Model mode): 24 steps, `t` from `0.02` to `12.0`, `kSoft = 10.0`.
  - GPU `shadowRay()` (Render mode): 36 steps, `t` from `0.015` to `22.0` (or `distL - 0.05` for point light).
  - CPU `pickRayCpu()`: 160 steps, `t < 45.0`, hit `< 0.0008 * t + 0.001`, step `max(d * 0.85, 0.002)`.

---

## 3. Renderer Architecture

- **Graphics API:** OpenGL 4.6 Core Profile loaded via custom minimal loader (`gl_loader.h` + `glfwGetProcAddress`).
- **Compute Pass (`pathtracer.comp`, `8×8×1` workgroups):**
  - Accumulation buffer: `m_accumTex` (`GL_RGBA32F`, image unit `0`).
  - Scene SSBO: `ShapeBuffer` (binding `1`), `MAX_GPU_SHAPES = 512`, `GpuShape` = **21 × `vec4` = 336 bytes** (`alignas(16)`, 172,032 bytes total, `GL_DYNAMIC_DRAW`).
  - Texture Arrays: `uImg` (unit 2, `R16F` 256×256×8), `uCol` (unit 3, `SRGB8_ALPHA8` 512×512×8), `uDec` (unit 4, `SRGB8_ALPHA8` 512×512×18: layers `0..9` procedural built-ins, `10..17` custom uploads).
  - **Model Mode (`uModelMode == 1`):** 1-sample deterministic studio PBR (3-point key/fill/rim lighting + 24-step `softShadow` + 4-tap `calcAO` + procedural 3-softbox `sampleStudioEnv` reflections + Blinn-Phong-like specular + clearcoat + single-refraction glass preview).
  - **Render Mode (`uModelMode == 0`):** Up to 8 bounces, thin-lens DoF, PCG PRNG, stochastic clearcoat, dielectric refraction (`glassBonus` up to 2 exit steps), heuristic specular/diffuse split with direct sun NEE, 1-tap thickness SSS, optional point light, Russian roulette (`b >= 3`). Sample 0 renders full-screen (`bounces = min(2, G.bounces)`); samples ≥ 1 use **2×2 checkerboard tiling** (`m_subTile = 0..3`) and running-mean accumulation clamped to `14.0`. Interactive preview caps resolution to `min(renderScale, 0.5)` and `maxS = 1`.
- **Display Pass (`display.vert` + `display.frag`):** Full-screen triangle sampling `m_accumTex`, optional 5×5 color-only bilateral denoiser (`uDenoise`), hardcoded ACES filmic tone map, and `pow(c, 1/2.2)` gamma.
- **PNG Save (`renderer.cpp:221-231`):** Reads the default window backbuffer via `glReadPixels`, flips vertically, and writes PNG via `stbi_write_png` (captures ImGui chrome unless hidden via `Tab`).

---

## 4. UI Framework & Interaction Model

- **Stack:** Dear ImGui v1.91.8 (`imgui_impl_glfw` + `imgui_impl_opengl3`) + GLFW 3.4 + Win32 DWM dark title bar (`main.cpp:52-60`) + Win32 native Open/Save file dialogs (`exporter.cpp:522-546`).
- **Fonts & Atlases:** Windows system TTFs (`segoeui.ttf`, `seguisb.ttf`, `consola.ttf` in `main.cpp:79-83`) scaled by `uiScale = clamp(xscale, 1.0, 2.2)` + `Style::ScaleAllSizes(uiScale)`; `buttons1.png`, `sliders_sheet.png`, `blendray_logo.png`.
- **4-Column Resizable Layout (`ui.cpp:975-1592`):**
  - Left: **SCENE** (`sceneW=200`, Groups + numbered Stroke stack) and **STROKE** (`strokeW=225`, primitives + drag-and-drop, 100-object searchable Schematics browser, CSG ops, modifiers).
  - Center: 3D Viewport with top-left/top-right glass pills, left floating Gizmo/CSG/Action rail, bottom interactive command console, bottom-right 3D ViewCube (`ui.cpp:559-602`), and direct 3D gizmos (10 drag kinds + numbered 8-pt spline handles + cursor HUD).
  - Right: **GIZMO** (`gizmoW=220`, RGB axis drag inputs, Align/Flip, Snap) and **MATTER** (`matterW=235`, PBR material, 10 built-in + custom decals, Environment, Mesh/PNG Export).
- **Shortcuts & Menus (`main.cpp:132-221`):** LMB orbit, RMB/MMB/Shift+LMB pan, wheel zoom, short LMB click pick, right-click viewport/row menus, `Ctrl+Z/Y`, `W/E/R/G`, `M`, `O`, `Tab`, `F`, `Delete` (`Ctrl+D` is advertised in menus but not bound in `main.cpp`).

---

## 5. Scene & Stroke Data Model

- **`Shape` (`scene.h:35-98`):** Flat struct containing transform, primitive parameters, CSG op & blend/chamfer, PBR material, domain modifiers, 8-point spline data (`cp[8]`, `cr[8]`), text string/font index, and image/decal slots.
- **`SceneState` (`scene.h:184-360`):** Holds `std::vector<Shape> ops`, `selId`, `Settings G`, `Camera cam`, `TransformClip`, `MaterialClip`, 50-deep full-vector `undoStack`/`redoStack`/`lastSnap`, dirty flags, and 5 presets (`Tokamak` default, `Bug`, `Cube`, `Glass`, `Arch`).
- **`flattenScene()` & `packGpuShapes()` (`scene.h:385-470`):** Flattens up to 3 levels of `SHAPE_GROUP` nesting, composing world transforms into `GpuShape` SSBO records.
- **Schematics Library (`schematics.h/.cpp`):** 100 grouped multi-part models across 10 categories instantiated via fluent `SB` helper.

---

## 6. Project File Format

- **Native C++ (`native/`):** **None exists.** No `.blendray`/`.json` scene save or open is implemented (only OBJ/STL/GLB mesh export in `exporter.cpp` and PNG screenshot in `renderer.cpp`).
- **Legacy Web Prototype (`src/state/persistence.js`):** Used a JSON v2 format (`{ version: 2, app, ops, G, cam, imgs, decs }`) with `localStorage` autosave.

---

## 7. Known Defects (Root Causes)

1. **Zigzag / Aliased Wood Grain & Non-Tileable Seams (`native/src/textures.cpp:43-47, 69-73`):** `fbm(u*4, v*14)` uses `2.02` lacunarity over 4 octaves and multiplies by `4.5 * pi` (~14.14 rad) inside `sin()`, folding phase rapidly across pixels into zigzag aliasing; `hash21`/`valueNoise` is non-periodic, creating UV wrap seams under `GL_REPEAT`.
2. **Clipped Top-Right `Export` Button & HiDPI Mismatch (`native/src/ui.cpp:1108-1122`, `native/src/main.cpp:75-86`):** `ui.cpp:1109` hardcodes `disp.x - 220.0f` in unscaled pixels while fonts and style paddings scale with `uiScale`, clipping `Export` past the right window edge at 2560×1440 HiDPI.

---

## 8. Baseline Measurements (Phase 0)

| Metric | Measured Baseline |
|---|---|
| **GPU / Display** | AMD Radeon RX 7600 (Desktop 3840×2160) |
| **Window Resolution** | *Pending capture* |
| **Default Render Scale** | 75% |
| **Baseline Scene** | Tokamak Fusion Core (7 strokes, default Ground/Studio) |
| **Model Mode FPS** | *Pending capture* |
| **Render Mode Performance** | *Pending capture* |
