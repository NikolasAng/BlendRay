# BlendRay — Step-by-Step Studio Tutorial (`tutorial.md`)

Welcome to **BlendRay**! This hands-on guide walks you through every tool and workflow — from navigating the viewport to sculpting with advanced SDF primitives, instancing groups, importing SVGs and 3D meshes, and exporting finished renders and 3D assets.

---

## 1. Interface & Viewport Navigation

BlendRay uses a 4-column studio layout (all dividers between columns can be dragged to resize; press `Tab` to toggle panels):

1. **SCENE (Far Left):** Lists **Objects / Groups**, the numbered **Strokes** stack (`000`, `001`, ...), **Imported Meshes**, and the live **History** timeline at the bottom.
2. **STROKE (Inner Left):** Add primitives, advanced SDF shapes, **Object Schematics (570)**, **AI SDF Generator**, CSG operations, and shape modifiers.
3. **3D VIEWPORT (Center):** Interactive path-traced canvas with 3D transform gizmos, bottom-right **ViewCube**, top-right **Local / Global / ScaleDist** pills, and bottom status/console bar.
4. **GIZMO & MATTER (Right Columns):** Precision numeric transforms, **Group Resize**, **Name** editor, PBR materials, procedural shaders, decals, and environment lighting.

### Camera Controls
- **Orbit:** Right-drag (or Middle-drag) in the viewport, or click faces on the bottom-right **ViewCube**.
- **Pan:** `Shift` + Middle-drag (or `Alt` + Right-drag).
- **Zoom:** Mouse scroll wheel.
- **Focus Selected:** Press `F` to frame the currently selected stroke or group.
- **Model vs Render Mode:** Press `M` to switch between fast sculpting (**Model Mode**) and full progressive path tracing (**Render Mode**). Press `O` for Orthographic / Perspective view.

---

## 2. Basic Sculpting: Primitives, Booleans & Smooth Blending

1. In the **STROKE** column, click any primitive icon (**Sphere**, **Box**, **Torus**, **Cylinder**, **Capsule**, **Cone**, **Trapezoid**, **Curve**) — or **drag and drop** an icon directly into the 3D viewport.
2. Use the 3D Gizmo to position your stroke:
   - **`W` (Move):** Drag RGB arrows, planar squares, or the center dot.
   - **`E` (Scale):** Drag axis cubes for X/Y/Z size, or drag the **outer ring** for uniform scaling.
   - **`R` (Rotate):** Drag RGB rings.
   - **`G` (Free Surface Move):** Slide the stroke directly across the surface of other shapes.
   - Hold **`Shift`** while dragging to snap to Grid/Angle (set in the **GIZMO** panel).
3. **CSG Operations:** Select a stroke and choose **Union**, **Subtract** (carves a hole), **Intersect** (keeps only overlap), or **Paint** (recolors the underlying surface without changing its shape).
4. **Smooth Blend (`k`) & Round/Bevel:** Drag the **Smooth Blend (`k`)** or **Round** slider in the **STROKE** column (or drag the two small orange/cyan parameter handles right next to the 3D gizmo!) to organically melt shapes together or bevel sharp edges.

> **Tip:** Order matters! Strokes are evaluated top-to-bottom in the **SCENE → Strokes** list. Right-click a stroke → **Move Up / Move Down** to change which shapes a Subtract or Paint stroke affects.

---

## 3. Advanced SDF Primitives & Importers

### Variable-Fillet Polygon / Polyline (`Poly`)
Create custom architectural profiles, shields, armor plates, brackets, or curved walls with **different rounding on every corner**:
1. Click **`Poly`** in the **STROKE** column (or right-click viewport → **Add Shape → Polygon**).
2. Drag the **3D vertex handles** directly in the viewport to reshape the 2D silhouette.
3. In the **STROKE** inspector:
   - Toggle **Open Polyline** to switch between a solid extruded polygon and an open ribbon/wall (adjust **Line Width**).
   - Adjust **Depth (Z)** and **Round** (Z-bevel).
   - Use **`+ Vertex` / `- Vertex`** (3–8 points) or try presets (**Shield**, **L-Bracket**, **ZigZag**).
   - Adjust each **`V0..Vn Fillet`** slider independently (`0.000` = razor-sharp corner, `0.25+` = sweeping circular arc).

### Helix SDF (`Helix`)
Build springs, coils, threads, and spirals:
1. Click **`Helix`** in the **STROKE** column.
2. Adjust **Coil Radius**, **Half Height**, **Tube Radius**, and **Turns** (`0.5` to `12.0`).

### Sweep SDF (`Sweep`)
Sweep a 2D cross-section along a 3D spline path (ideal for cables, frames, blades, pipes, and moldings):
1. Click **`Sweep`** in the **STROKE** column.
2. Drag the 3D control points in the viewport and add/remove points with **`+ Pt` / `- Pt`**.
3. Pick a **Profile** (`Circle`, `Rounded Box`, `Diamond`, `5-Point Star`, `Hollow Pipe`, `Flat Ribbon`), adjust **Sweep Twist**, and tune per-point radii `R0..Rn`.

### Glyphs SDF (`Glyphs`)
1. Click **`Glyphs`** in the **STROKE** column to open the 16-icon picker (**Star, Heart, Lightning, Shield, Crown, Arrow, Gear, Crescent, Cross, Diamond, Leaf, Flame, Note, Hex Badge, Key, Sun**).
2. Click any glyph to spawn it as a beveled 3D extruded SDF solid. Adjust **Size Z** for thickness and **Round** for smooth edge bevels.

### SVG SDF (`SVG`)
1. Click **`SVG`** in the **STROKE** column and select any `.svg` vector file.
2. BlendRay parses `<path>`, `<rect>`, `<circle>`, `<ellipse>`, `<polygon>`, and `<polyline>` elements, converts them to an exact 2D signed distance field, and extrudes a 3D solid you can bevel, twist, bend, or boolean-subtract into other shapes.

### 3D Text (`T`) & Transparent PNG Extrusion
- Click **`T`** to add 3D extruded text (edit the string and choose from 6 fonts in the **STROKE** panel).
- Click the **Image** icon to import any transparent `.png` silhouette as a 3D extruded relief.

### Volumetric Mesh SDF (`Mesh SDF (.obj/.glb/.stl)`)
Convert real polygon meshes into volumetric SDFs so you can **smooth-blend, hollow, mirror, twist, and boolean-carve them**:
1. Click **`Mesh SDF (.obj/.glb/.stl)`** in the **STROKE** column and choose a `.obj`, `.glb`, or `.stl` file.
2. BlendRay bakes the mesh into a `64x64x64` 3D signed distance volume (supports up to 4 simultaneous mesh slots).
3. Treat it just like a native SDF primitive: increase **Smooth Blend (`k`)** to melt it into a pedestal, add a **Subtract** sphere to carve cavities, or enable **Shell** / **Mirror** / **SDF Trim**.

---

## 4. Modifiers & SDF Trim

Select any leaf stroke and open the modifiers in the **STROKE** column:
- **Mirror X / Y / Z:** Instant symmetry across local axes (great for eyes, limbs, wings, and wheels).
- **Shell:** Hollows any solid into a thin-walled container or armor shell.
- **Hole:** Drills a clean cylindrical bore through the stroke's Y axis.
- **Twist / Bend / Taper:** Deforms any primitive (including Text, SVG, and Mesh SDFs).
- **Linear / Radial Array:** Repeats a stroke along X or around Y (up to 12 copies).
- **SDF Trim (Slice Plane):**
  1. Expand **SDF Trim (Slice Plane)** in the **STROKE** column.
  2. Choose a **Trim Axis** (`+X Cut`, `-X Cut`, `+Y Cut`, `-Y Cut`, `+Z Cut`, `-Z Cut`).
  3. Slide **Trim Offset** to move the cut plane cleanly through the shape, and optionally add **Trim Smooth** for a chamfered/beveled cut edge.

---

## 5. Groups, Group Resize, Instancing, Scene Editor, Rename & History

### Grouping & Recursive Group Resize
1. Click the **New Group** icon in the **SCENE** column (or spawn any Object Schematic, which automatically creates a Group).
2. Right-click any stroke → **Assign to Group** (or drag it onto a Group in the **Scene Editor**).
3. To **resize an entire multi-stroke grouped model** cleanly:
   - Select the Group and press **`E`** (Scale): drag the **outer ring** for uniform resize (`0.10x..5.00x`, hold `Shift` to snap to `0.1x`) or drag an **X / Y / Z cube** to stretch along one axis.
   - Or use the **Group Resize (`N` strokes)** section in the **GIZMO** panel: drag **Uniform**, click **`0.5x` / `0.75x` / `1.25x` / `1.5x` / `2x`**, or drag **Axis Scale (`X / Y / Z`)**.
   - Toggle **ScaleDist** (top-right viewport pill) to scale only the spacing between strokes without changing their individual sizes.

### Linked Group Instancing
1. Right-click any Group → **Create Linked Instance** (or click **`+I`** in the **Scene Editor**).
2. Move, rotate, and scale the Instance freely (`E` ring or **Inst Scale** slider).
3. Edit any stroke inside the original **Source Group** — every linked Instance updates live!
4. Need to customize one instance separately? Select it and click **Unlink (Make Unique Copy)**.

### Scene Editor Window
1. Click **`Editor`** in the **SCENE** column header (or **View → Scene Editor**).
2. Use the **Filter** bar to search by name or shape type, and monitor the **GPU Slots (`used / 512`)** counter.
3. **Drag and drop** any stroke onto a Group to parent it, or onto **`Drop Stroke Here -> Unparent to Root`** to move it to root level.
4. Use **Solo** to isolate the selected object/group, **Show All** to unhide everything, and row buttons **`V`** (visibility), **`+I`** (instance), **`F`** (focus), **`X`** (delete).

### Renaming Groups, Shapes, Strokes & Meshes
You can rename any item in 4 ways (every rename is recorded in History):
1. **Double-click** its name in the **SCENE** column or **Scene Editor** (`Enter` to save, `Esc` to cancel).
2. Select it and press **`F2`**.
3. **Right-click → Rename (`F2`)** (or **Edit → Rename Selected**).
4. Edit the **Group Name / Shape Name** text box at the top of the **GIZMO** panel.

### Interactive History Panel
- Every edit (Move, Resize, Group Resize, Rename, Material, Add/Delete, Reparent) is automatically logged at the bottom of the **SCENE** column under **History** (up to 100 steps).
- Click **Undo** / **Redo** (`Ctrl+Z` / `Ctrl+Y`), click **Popout** (or **View → History Window**) for a larger floating list, or **click any numbered step** in the list to jump directly to that point in time.

---

## 6. Materials, Procedural Shaders, Decals & Lighting

In the **MATTER** column (far right):
1. **Matter A (PBR):** Pick a **Base Color**, then tune **Roughness**, **Metallic**, **Clearcoat**, **SSS** (wax/skin translucency), **Sheen**, **Transmission + IOR** (glass/water/gems), and **Emission** (glowing cores/neon).
2. **Procedural Materials:** Pick **Proc Mat** (`Wood`, `Fabric`, `Stone`, `Metal`, `Painted`, `Plastic`), adjust **Proc Scale** and **Edge Wear**.
3. **Graphic / Decal:** Choose from 10 built-in patterns or click **Load Custom Texture** to project logos/artwork using Planar, Triplanar Box, Cylinder, or Sphere mapping.
4. **Environment & Studio:** Adjust Sun azimuth/elevation/intensity, Ground mode (try **Studio Cyclorama** or **Reflective Floor**), load a custom `.hdr` HDRI, enable **Depth of Field**, or toggle **OIDN Denoiser** in **Settings**.

---

## 7. Object Schematics (570) & AI Native SDF Generator

### Spawning Schematics
1. Expand **Object Schematics (570)** in the **STROKE** column (or right-click viewport → **Add Schematic**).
2. Filter by category (e.g., **Characters** includes 20 articulated **Hand** poses & styles like `Open Palm Hand`, `Peace Sign Hand`, `Cybernetic Robot Hand`, `Dragon Claw Hand`) or type in the search box.
3. Click any schematic to spawn it as an editable Group.

### AI SDF Generator
1. Expand **AI SDF Generator** in the **STROKE** column, type a description (e.g., *"Create a tall gothic chalice with dark metal spikes and glowing amethyst orb"*), and click **Generate**.
2. Toggle **Replace Selected Group** to iterate on an existing group.
3. Click **Save Group to Dataset** to append your own custom-sculpted grouped models to BlendRay's self-learning training dataset!

---

## 8. Saving & Exporting

- **Save Project (`Ctrl+S`):** Saves a complete `.bray` project file (all strokes, groups, instances, materials, decals, camera, and lighting). BlendRay also autosaves crash-recovery snapshots automatically.
- **Export 3D Mesh:** Click the orange **Export** button (top-right) or **File → Export GLB / OBJ / STL** to extract a watertight triangulated mesh for Blender, Unreal, Unity, or 3D printing.
- **Save Render PNG:** Use **File → Save Render PNG...** to save a clean path-traced image of the viewport.
