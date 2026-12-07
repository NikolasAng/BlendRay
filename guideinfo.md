# BlendRay — Studio Overview & Feature Guide (`guideinfo.md`)

**BlendRay** is a real-time GPU **Signed Distance Field (SDF)** 3D modeling, sculpting, and path-tracing studio written in native C++20 and OpenGL 4.6 Compute Shaders. Instead of manually pushing polygons and vertices, you build 3D models by combining mathematical shapes ("strokes"), smooth boolean blends, procedural modifiers, vector profiles, and even volumetric 3D meshes — rendered live with physically based path tracing.

---

## What BlendRay Does

- **Non-Destructive SDF Sculpting & CSG Modeling:** Combine primitives with `Union`, `Subtract`, `Intersect`, and `Paint` operations using adjustable smooth-blending (`k`) and bevels (`Round`). Every stroke remains live and editable at any time.
- **Real-Time GPU Path Tracing:** Hardware-accelerated progressive path tracer (`pathtracer.comp`) supporting global illumination, soft sun shadows, physically based materials (roughness, metallic, glass transmission/IOR, subsurface scattering, clearcoat, sheen, emission), HDRI environment lighting, depth of field, and optional Intel Open Image Denoise (OIDN).
- **Dual Viewport Modes:** Switch instantly (`M`) between **Model Mode** (fast studio clay/shaded viewport for sculpting) and **Render Mode** (full progressive path-traced lighting).
- **570 Built-In Object Schematics:** Instant ready-to-edit grouped models across 10 categories (Furniture, Characters — including 20 articulated Hand poses & styles, Nature, Architecture, Vehicles, Tech & Electronics, Kitchen & Food, Tools & Weapons, Sci-Fi & Space, Decor & Sports).
- **AI Native SDF Generator & Self-Learning Pipeline:** Generate multi-stroke editable SDF groups directly from natural language prompts using a local offline composer or local GGUF LLM (`llama.cpp` Vulkan), and save your own creations straight into the training dataset.
- **Full Import & Export:** Save/load native `.bray` projects (with automatic crash recovery), import `.obj` / `.glb` / `.stl` meshes (as reference meshes or baked `64^3` volumetric **Mesh SDFs**), import `.svg` vectors and transparent `.png` images as extruded 3D solids, and export watertight 3D meshes (`.glb`, `.obj`, `.stl`) or high-resolution `.png` renders.

---

## Complete Feature Catalog

### 1. Primitives & Advanced SDF Shapes
| Shape | Description |
|---|---|
| **Sphere** | Euclidean sphere with adjustable L-norm **Power** (`0.5..8.0`, morphs smoothly from diamond to rounded superquadric). |
| **Box** | Rounded 3D box with independent X/Y/Z dimensions and corner bevel (`Round`). |
| **Torus** | Donut/ring with major radius and tube thickness. |
| **Cylinder / Capsule / Cone** | Parametric cylindrical forms with rounding, taper, and center bore (`Hole`). |
| **High-Quality Ellipsoid** | Exact Euclidean Newton-Raphson ellipsoid SDF — artifact-free even for razor-thin disks, blades, and wings. |
| **Hex Prism / Pyramid / Trapezoid** | Architectural & hard-surface solids with top width and vertex offset sliders. |
| **3D Curve / Spline** | 3–8 draggable 3D control points with independent per-point radii (quadratic Bezier or C1 Catmull-Rom spline) and optional **2D Lock**. |
| **Variable-Fillet Polygon / Polyline** | 3–8 vertex 2D extruded **Closed Polygon** or **Open Polyline** with **per-vertex independent fillet (corner rounding) radii** — mix sharp corners (`0.0`) and sweeping curves on the same shape. |
| **Helix SDF** | Exact finite-height 3D spiral/spring/coil with **Coil Radius**, **Half Height**, **Tube Radius**, and **Turns (`0.5..12`)**. |
| **Sweep SDF** | Sweeps a selectable 2D cross-section (**Circle**, **Rounded Box**, **Diamond**, **5-Point Star**, **Hollow Pipe**, **Flat Ribbon**) along an editable 3D spline with longitudinal **Sweep Twist**. |
| **Glyphs SDF** | 16 crisp built-in 3D extruded vector icons (Star, Heart, Lightning, Shield, Crown, Arrow, Gear, Crescent, Cross, Diamond, Leaf, Flame, Note, Hex Badge, Key, Sun). |
| **SVG SDF** | Imports `.svg` vector files (`<path>`, `<rect>`, `<circle>`, `<ellipse>`, `<polygon>`, `<polyline>`) and extrudes them into beveled 3D SDF solids. |
| **3D Text & Transparent PNG** | Extrudes custom text (6 selectable fonts) or transparent PNG silhouettes into beveled 3D SDF shapes. |
| **Volumetric Mesh SDF** | Bakes any `.obj`, `.glb`, or `.stl` 3D mesh into a `64^3` 3D signed distance volume (up to 4 slots) so real meshes can be **smooth-blended, subtracted, mirrored, shelled, arrayed, and trimmed** like native SDFs. |

### 2. CSG Operations & Modifiers
- **CSG Operations:** `Union`, `Subtract`, `Intersect`, `Paint` (paints material/color onto underlying surfaces without altering geometry).
- **Smooth Blend (`k`) & Bevel (`Round`):** Organic fillets between merged or subtracted shapes; draggable directly on the 3D viewport handles.
- **Domain Modifiers:**
  - **Mirror X / Y / Z** symmetry
  - **Shell** (hollow out any solid into a thin-walled shell)
  - **Hole** (cylindrical bore along local Y)
  - **Chamfer** (angled bevel edges)
  - **Twist, Bend, Taper** nonlinear deformations
  - **Arrays:** Linear (X) and Radial (Y) up to 12 copies with adjustable spacing
  - **SDF Trim (Slice Plane):** Per-shape planar slice along `+X / -X / +Y / -Y / +Z / -Z` with **Trim Offset** and optional **Trim Smooth** chamfer.

### 3. Scene Organization, Hierarchy & Workflow
- **Groups & Recursive Group Resize:** Nest strokes inside `SHAPE_GROUP` containers (up to 3 levels deep). Resize entire multi-stroke groups uniformly or per-axis using the **Scale (`E`)** gizmo or the **Group Resize** panel (with `0.5x`, `0.75x`, `1.25x`, `1.5x`, `2x` presets and `ScaleDist` position-only mode).
- **Linked Group Instancing (`SHAPE_INSTANCE`):** Create live linked instances of any Group with independent Position, Rotation, and Scale. Editing the source Group updates every instance automatically; unlink into a unique copy anytime.
- **Scene Editor Window:** Full hierarchical outliner with search/filter, GPU slot budget (`used / 512`), drag-and-drop reparenting, **Solo / Show All**, and per-row quick actions (Visibility, `+I` Instance, Focus, Delete).
- **Rename Anywhere:** Rename any Group, Shape/Stroke, or Imported Mesh by **double-clicking** in the Scene list, pressing **`F2`**, **right-clicking → Rename**, or typing in the **GIZMO** panel Name box.
- **Interactive History Timeline:** Docked at the bottom of the Scene column (plus **Popout** / **View → History Window**). Automatically records and labels up to 100 edits — click any step to jump straight to that state.

### 4. Materials, Procedural Shaders & Environment
- **Matter A (PBR):** Base Color, Roughness, Metallic, Clearcoat, Subsurface Scattering (SSS), Sheen, Glass Transmission & IOR, and Emissive color + power.
- **3D Procedural Materials:** Wood, Fabric, Stone, Metal, Painted, and Plastic with **Proc Scale** and **Edge Wear**.
- **Surface Graphics / Decals:** 10 built-in procedural patterns + 8 custom image upload slots with Planar, Triplanar Box, Cylinder, and Sphere projection.
- **Lighting & Studio:** Procedural sky + sun (azimuth, elevation, intensity, softness), custom `.hdr` HDRI environment maps with importance sampling, point & rim lights, 6 ground modes (Off, Checkerboard, Matte Studio, Reflective Floor, Shadow Catcher, Studio Cyclorama), Depth of Field, and Intel OIDN denoising.

---

## Keyboard Shortcuts Reference

| Shortcut | Action |
|---|---|
| `W` / `E` / `R` / `G` | Gizmo Mode: **Move** / **Scale** / **Rotate** / **Free Surface Move** |
| `Shift` + Drag Gizmo | Snap to Grid/Angle (or spawn live **Array Duplicates** if Count > 1) |
| `F` | Focus camera on selected shape/group |
| `F2` | Rename selected Group, Shape/Stroke, or Imported Mesh |
| `M` | Toggle **Model Mode** / **Render Mode** |
| `O` | Toggle **Orthographic** / **Perspective** camera |
| `Tab` | Show / Hide Studio Panels |
| `Ctrl+Z` / `Ctrl+Y` | **Undo** / **Redo** |
| `Ctrl+D` | Duplicate selected shape |
| `Delete` | Delete selected shape |
| `Ctrl+N` / `Ctrl+O` | New Project / Open `.bray` Project |
| `Ctrl+S` / `Ctrl+Shift+S` | Save / Save As `.bray` Project |
| `Right-Click` Viewport | Context menu (Add Shape, Schematics, Camera Views, Edit Selected) |

---

## Architecture & Key Paths

- **Executable:** [BlendRay.exe](file:///G:/RayField/native/build/BlendRay.exe)
- **GPU Path Tracer:** [pathtracer.comp](file:///G:/RayField/native/shaders/pathtracer.comp)
- **Core Scene & SDF Engine:** [scene.h](file:///G:/RayField/native/src/scene.h), [exporter.cpp](file:///G:/RayField/native/src/exporter.cpp), [textures.cpp](file:///G:/RayField/native/src/textures.cpp), [ui.cpp](file:///G:/RayField/native/src/ui.cpp)
- **Extended Schematics DB (570 total):** [schematics_db.jsonl](file:///G:/RayField/plugins/ai_worker/schematics_db.jsonl)
- **AI Self-Learning & Training:** `plugins/ai_worker/self_learn.py`, [train_blendray_sdf_kaggle.ipynb](file:///G:/RayField/plugins/ai_worker/train_blendray_sdf_kaggle.ipynb), [train_blendray_sdf_colab.ipynb](file:///G:/RayField/plugins/ai_worker/train_blendray_sdf_colab.ipynb)
