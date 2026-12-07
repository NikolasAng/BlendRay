#include "ui.h"
#include "exporter.h"
#include "project.h"
#include "schematics.h"
#include "mesh_asset.h"
#include "sdf_composer.h"
#include "imgui.h"
#include <cstdio>
#include <cstring>
#include <cctype>
#include <sstream>
#include <algorithm>
#include <filesystem>
#include <chrono>
#include <unordered_map>

static const char* SHAPE_NAMES[] = {
  "Sphere", "Box", "Torus", "Cylinder", "Capsule", "Image",
  "Cone", "Ellipsoid", "Hex Prism", "Pyramid", "Text", "Group", "Curve", "Trapezoid",
  "Polygon", "Instance", "Helix", "Sweep", "Mesh SDF"
};
static const char* TRIM_AXIS_NAMES[] = {"Off", "+X Cut", "-X Cut", "+Y Cut", "-Y Cut", "+Z Cut", "-Z Cut"};
static const char* SWEEP_PROFILE_NAMES[] = {"Circle", "Rounded Box", "Diamond", "5-Point Star", "Hollow Pipe", "Flat Ribbon"};
static const char* CSG_NAMES[] = {"Union", "Subtract", "Intersect", "Paint"};
static const char* CSG_SHORT[] = {"", "[sub]", "[int]", "[pnt]"};
static const char* GROUND_NAMES[] = {"Off", "Checkerboard", "Matte Studio", "Reflective Floor", "Shadow Catcher", "Studio Cyclorama"};
static const char* ARRAY_NAMES[] = {"None", "Linear (X)", "Radial (Y)"};
static const char* DECAL_NAMES[] = {"Planar", "Box (Triplanar)", "Cylinder Wrap", "Sphere Wrap"};

// Map ShapeType -> sprite sheet icon index (8x4 atlas)
static int shapeToIcon(int type) {
  switch (type) {
    case SHAPE_SPHERE:    return 0;
    case SHAPE_BOX:       return 1;
    case SHAPE_TORUS:     return 2;
    case SHAPE_CYLINDER:  return 3;
    case SHAPE_CAPSULE:   return 4;
    case SHAPE_CONE:      return 5;
    case SHAPE_TRAPEZOID: return 6;
    case SHAPE_CURVE:     return 7;
    case SHAPE_GROUP:     return 8;
    case SHAPE_IMAGE:     return 9;
    case SHAPE_TEXT:      return 9;
    case SHAPE_ELLIPSOID: return 0;
    case SHAPE_HEXPRISM:  return 3;
    case SHAPE_PYRAMID:   return 5;
    case SHAPE_POLYGON:   return 6;
    case SHAPE_INSTANCE:  return 8;
    case SHAPE_HELIX:     return 2;
    case SHAPE_SWEEP:     return 7;
    case SHAPE_MESH_SDF:  return 1;
    default:              return 1;
  }
}

static bool iconButton(const TextureBank& tex, const char* id, int iconIdx, float sz, bool active, const char* tip) {
  ImTextureID tid = (ImTextureID)(intptr_t)tex.iconTex();
  int col = iconIdx % 8;
  int row = iconIdx / 8;
  float pad = 0.004f;
  ImVec2 uv0(col / 8.0f + pad, row / 4.0f + pad);
  ImVec2 uv1((col + 1) / 8.0f - pad, (row + 1) / 4.0f - pad);

  ImVec4 bg = active ? ImVec4(0.90f, 0.60f, 0.29f, 0.34f) : ImVec4(0.13f, 0.15f, 0.20f, 1.0f);
  ImVec4 tint = active ? ImVec4(0.98f, 0.72f, 0.36f, 1.0f) : ImVec4(0.84f, 0.86f, 0.90f, 0.95f);

  if (active) ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.92f, 0.62f, 0.30f, 1.0f));
  bool clicked = false;
  if (tex.iconTex()) {
    clicked = ImGui::ImageButton(id, tid, ImVec2(sz, sz), uv0, uv1, bg, tint);
  } else {
    clicked = ImGui::Button(id, ImVec2(sz + 8, sz + 8));
  }
  if (active) ImGui::PopStyleColor();
  if (tip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
  return clicked;
}

static void drawMiniIcon(const TextureBank& tex, int iconIdx, float sz, ImVec4 tint) {
  if (!tex.iconTex()) return;
  int col = iconIdx % 8, row = iconIdx / 8;
  ImGui::Image((ImTextureID)(intptr_t)tex.iconTex(), ImVec2(sz, sz),
    ImVec2(col / 8.0f + 0.004f, row / 4.0f + 0.004f),
    ImVec2((col + 1) / 8.0f - 0.004f, (row + 1) / 4.0f - 0.004f), tint);
}

void applyRayFieldTheme(bool dark) {
  ImGuiStyle& s = ImGui::GetStyle();
  s.WindowRounding = 0.0f;
  s.FrameRounding = 4.0f;
  s.GrabRounding = 3.0f;
  s.PopupRounding = 6.0f;
  s.ScrollbarRounding = 4.0f;
  s.WindowBorderSize = 1.0f;
  s.FrameBorderSize = 1.0f;
  s.ItemSpacing = ImVec2(5, 4);
  s.FramePadding = ImVec2(6, 3);
  s.WindowPadding = ImVec2(7, 6);

  ImVec4* c = s.Colors;
  if (dark) {
    ImGui::StyleColorsDark();
    // 3-Tier Obsidian / Brushed Steel / Warm Amber Depth Hierarchy
    c[ImGuiCol_WindowBg]         = ImVec4(0.082f, 0.094f, 0.122f, 1.00f); // Tier 1: Panel Base (#151820)
    c[ImGuiCol_ChildBg]          = ImVec4(0.055f, 0.064f, 0.085f, 1.00f); // Tier 0: Deep Recessed Well (#0e1016)
    c[ImGuiCol_PopupBg]          = ImVec4(0.090f, 0.104f, 0.136f, 0.98f);
    c[ImGuiCol_Border]           = ImVec4(0.145f, 0.168f, 0.220f, 1.00f);
    c[ImGuiCol_Separator]        = ImVec4(0.145f, 0.168f, 0.220f, 0.85f);
    c[ImGuiCol_FrameBg]          = ImVec4(0.062f, 0.072f, 0.096f, 1.00f); // Recessed input
    c[ImGuiCol_FrameBgHovered]   = ImVec4(0.115f, 0.135f, 0.180f, 1.00f);
    c[ImGuiCol_FrameBgActive]    = ImVec4(0.155f, 0.182f, 0.240f, 1.00f);
    c[ImGuiCol_MenuBarBg]        = ImVec4(0.063f, 0.074f, 0.098f, 1.00f); // Matches Win32 Dark Caption (#101319)
    c[ImGuiCol_Button]           = ImVec4(0.115f, 0.132f, 0.175f, 1.00f); // Tier 2: Elevated Control
    c[ImGuiCol_ButtonHovered]    = ImVec4(0.175f, 0.200f, 0.262f, 1.00f);
    c[ImGuiCol_ButtonActive]     = ImVec4(0.90f, 0.60f, 0.29f, 0.95f);
    c[ImGuiCol_Header]           = ImVec4(0.115f, 0.134f, 0.178f, 0.95f);
    c[ImGuiCol_HeaderHovered]    = ImVec4(0.90f, 0.60f, 0.29f, 0.26f);
    c[ImGuiCol_HeaderActive]     = ImVec4(0.90f, 0.60f, 0.29f, 0.42f);
    c[ImGuiCol_SliderGrab]       = ImVec4(0.90f, 0.60f, 0.29f, 1.00f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.96f, 0.70f, 0.38f, 1.00f);
    c[ImGuiCol_CheckMark]        = ImVec4(0.94f, 0.66f, 0.33f, 1.00f);
    c[ImGuiCol_Text]             = ImVec4(0.91f, 0.92f, 0.95f, 1.00f);
    c[ImGuiCol_TextDisabled]     = ImVec4(0.50f, 0.55f, 0.64f, 1.00f);
  } else {
    ImGui::StyleColorsLight();
    c[ImGuiCol_SliderGrab]       = ImVec4(0.79f, 0.48f, 0.15f, 1.0f);
    c[ImGuiCol_CheckMark]        = ImVec4(0.79f, 0.48f, 0.15f, 1.0f);
  }
}

static bool rayPlaneHit(const Vec3& ro, const Vec3& rd, const Vec3& P, const Vec3& n, Vec3& out) {
  float den = vDot(rd, n);
  if (std::abs(den) < 1e-4f) return false;
  float t = vDot(P - ro, n) / den;
  if (t < 0.0f) return false;
  out = ro + rd * t;
  return true;
}

static bool axisParam(const Vec3& P0, const Vec3& u, const Vec3& ro, const Vec3& rd, float& outT) {
  Vec3 w = P0 - ro;
  float b = vDot(u, rd), d = vDot(u, w), e = vDot(rd, w);
  float den = 1.0f - b * b;
  if (den < 1e-4f) return false;
  outT = (b * e - d) / den;
  return true;
}

static void addNewShape(SceneState& state, int type, const Vec3* atPos = nullptr) {
  if ((int)state.ops.size() >= MAX_GPU_SHAPES) return;
  std::string nm = std::string(SHAPE_NAMES[type]) + " " + std::to_string(state.ops.size() + 1);
  Shape s = state.mk(nm, type);
  s.col = SceneState::hexCol(0x7aa2ff);
  if (type == SHAPE_CURVE) {
    s.col = SceneState::hexCol(0x90b83a);
    s.curveCount = 5;
    s.cp[0] = {-0.90f,  0.00f, 0.0f};
    s.cp[1] = {-0.45f,  0.48f, 0.0f};
    s.cp[2] = { 0.00f, -0.35f, 0.0f};
    s.cp[3] = { 0.45f,  0.48f, 0.0f};
    s.cp[4] = { 0.90f,  0.00f, 0.0f};
    for (int i = 0; i < 8; i++) s.cr[i] = 0.09f;
  }
  if (type == SHAPE_TRAPEZOID) { s.col = SceneState::hexCol(0xe59a4a); s.size = {0.5f, 0.5f, 0.25f}; s.trapTopWidth = 0.22f; }
  if (type == SHAPE_POLYGON) {
    s.col = SceneState::hexCol(0x52c4b8);
    s.size = {0.09f, 0.5f, 0.20f};
    s.rnd = 0.025f;
    s.curveCount = 5;
    s.polyOpen = false;
    s.cp[0] = {-0.55f,  0.50f, 0.0f};
    s.cp[1] = { 0.55f,  0.50f, 0.0f};
    s.cp[2] = { 0.60f, -0.15f, 0.0f};
    s.cp[3] = { 0.00f, -0.68f, 0.0f};
    s.cp[4] = {-0.60f, -0.15f, 0.0f};
    s.cr[0] = 0.16f; s.cr[1] = 0.04f; s.cr[2] = 0.18f; s.cr[3] = 0.06f; s.cr[4] = 0.18f;
    s.cr[5] = 0.10f; s.cr[6] = 0.10f; s.cr[7] = 0.10f;
  }
  if (type == SHAPE_HELIX) {
    s.col = SceneState::hexCol(0xd8a842);
    s.metallic = 0.85f; s.roughness = 0.24f;
    s.size = {0.42f, 0.72f, 0.085f};
    s.trapTopWidth = 3.5f; // turns
  }
  if (type == SHAPE_SWEEP) {
    s.col = SceneState::hexCol(0x6498e8);
    s.roughness = 0.32f; s.metallic = 0.25f;
    s.sweepProfile = 1; // Rounded Box
    s.curveCount = 4;
    s.cp[0] = {-0.85f, -0.30f,  0.00f};
    s.cp[1] = {-0.25f,  0.45f,  0.20f};
    s.cp[2] = { 0.30f, -0.35f, -0.15f};
    s.cp[3] = { 0.85f,  0.30f,  0.05f};
    for (int i = 0; i < 8; i++) s.cr[i] = 0.11f;
  }
  if (atPos) s.pos = *atPos;
  state.ops.push_back(s);
  state.selId = s.id;
  state.commitUndo();
  state.sceneDirty = state.renderDirty = true;
}

static void addGlyphShape(SceneState& state, TextureBank& texBank, int glyphIdx) {
  int slot = texBank.findFreeImgSlot(state.ops);
  if (slot < 0) { state.statusMsg = "Max 8 image/text/glyph/SVG SDF shapes at once."; return; }
  std::string err;
  if (!texBank.renderGlyphSdf(glyphIdx, slot, err)) { state.statusMsg = err; return; }
  int g = std::clamp(glyphIdx, 0, GLYPH_PRESET_COUNT - 1);
  Shape s = state.mk(std::string("Glyph: ") + GLYPH_NAMES[g], SHAPE_IMAGE);
  s.imgSlot = slot;
  s.useImgCol = false;
  s.size = {0.72f, 0.72f, 0.14f};
  s.rnd = 0.025f;
  s.col = SceneState::hexCol(0xf2b84b);
  s.roughness = 0.25f;
  s.metallic = 0.65f;
  state.ops.push_back(s);
  state.selId = s.id;
  state.commitUndo("Add Glyph SDF: " + std::string(GLYPH_NAMES[g]));
  state.sceneDirty = state.renderDirty = true;
  state.statusMsg = std::string("Added 3D Glyph SDF: ") + GLYPH_NAMES[g];
}

static void importSvgShape(SceneState& state, TextureBank& texBank) {
  int slot = texBank.findFreeImgSlot(state.ops);
  if (slot < 0) { state.statusMsg = "Max 8 image/text/glyph/SVG SDF shapes at once."; return; }
  std::string path = openLoadDialog("SVG Vector (*.svg)\0*.svg\0All Files (*.*)\0*.*\0");
  if (path.empty()) return;
  std::string err;
  if (!texBank.loadSvgSdf(path, slot, err)) { state.statusMsg = err; return; }
  size_t sl = path.find_last_of("\\/");
  std::string fn = (sl != std::string::npos) ? path.substr(sl + 1) : path;
  Shape s = state.mk("SVG: " + fn, SHAPE_IMAGE);
  s.imgSlot = slot;
  s.useImgCol = false;
  s.size = {0.82f, 0.82f, 0.14f};
  s.rnd = 0.02f;
  s.col = SceneState::hexCol(0x6cd4c4);
  s.roughness = 0.30f;
  state.ops.push_back(s);
  state.selId = s.id;
  state.commitUndo("Import SVG SDF: " + fn);
  state.sceneDirty = state.renderDirty = true;
  state.statusMsg = "Imported SVG SDF: " + fn;
}

static void importMeshSdfShape(SceneState& state, TextureBank& texBank, Shape* existing = nullptr) {
  int slot = existing ? existing->meshSdfSlot : texBank.findFreeMeshSdfSlot(state.ops);
  std::string path = openLoadDialog("3D Mesh (*.blend;*.obj;*.glb;*.gltf)\0*.blend;*.obj;*.glb;*.gltf\0All Files (*.*)\0*.*\0");
  if (path.empty()) return;
  std::string err;
  if (!texBank.bakeMeshSdf(path, slot, err)) { state.statusMsg = err; return; }
  size_t sl = path.find_last_of("\\/");
  std::string fn = (sl != std::string::npos) ? path.substr(sl + 1) : path;
  if (existing) {
    existing->meshSdfSlot = slot;
    existing->name = "MeshSDF: " + fn;
    state.commitUndo("Re-bake Mesh SDF: " + fn);
  } else {
    Shape s = state.mk("MeshSDF: " + fn, SHAPE_MESH_SDF);
    s.meshSdfSlot = slot;
    s.size = {0.85f, 0.85f, 0.85f};
    s.col = SceneState::hexCol(0xd4a078);
    s.roughness = 0.36f;
    state.ops.push_back(s);
    state.selId = s.id;
    state.commitUndo("Bake Mesh SDF: " + fn);
  }
  state.sceneDirty = state.renderDirty = true;
  state.statusMsg = "Baked 128^3 Mesh SDF: " + fn;
}

static void createGroupInstance(SceneState& state, int groupId) {
  if ((int)state.ops.size() >= MAX_GPU_SHAPES) return;
  const Shape* src = nullptr;
  for (const auto& s : state.ops) if (s.id == groupId && s.type == SHAPE_GROUP) { src = &s; break; }
  if (!src) return;
  Shape inst = state.mk(src->name + " Inst", SHAPE_INSTANCE);
  inst.instanceOf = src->id;
  inst.instanceScale = 1.0f;
  inst.pos = src->pos + Vec3{1.15f, 0.0f, 0.0f};
  inst.rot = src->rot;
  inst.op = src->op;
  inst.k = src->k;
  inst.col = SceneState::hexCol(0x48c8e8);
  state.ops.push_back(inst);
  state.selId = inst.id;
  state.selMeshId = -1;
  state.commitUndo("Create Instance of " + src->name);
  state.sceneDirty = state.renderDirty = true;
  state.statusMsg = "Created linked instance of \"" + src->name + "\".";
}

static void unlinkInstanceToGroup(SceneState& state, int instIdx) {
  if (instIdx < 0 || instIdx >= (int)state.ops.size()) return;
  Shape inst = state.ops[instIdx];
  if (inst.type != SHAPE_INSTANCE) return;
  std::vector<int> desc;
  collectGroupDescendants(state.ops, inst.instanceOf, desc);
  if ((int)state.ops.size() + (int)desc.size() >= MAX_GPU_SHAPES) return;
  Shape grp = state.mk(inst.name + " (Unique)", SHAPE_GROUP);
  grp.pos = inst.pos; grp.rot = inst.rot; grp.op = inst.op; grp.k = inst.k; grp.parentId = inst.parentId;
  std::unordered_map<int, int> idMap;
  idMap[inst.instanceOf] = grp.id;
  std::vector<Shape> clones;
  clones.push_back(grp);
  for (int di : desc) {
    Shape c = scaleLeafShapeUniform(state.ops[di], inst.instanceScale);
    int oldId = c.id;
    c.id = state.allocId();
    c.pos = state.ops[di].pos * inst.instanceScale;
    idMap[oldId] = c.id;
    clones.push_back(c);
  }
  for (size_t i = 1; i < clones.size(); i++) {
    auto it = idMap.find(clones[i].parentId);
    clones[i].parentId = (it != idMap.end()) ? it->second : grp.id;
  }
  state.ops.erase(state.ops.begin() + instIdx);
  for (auto& c : clones) state.ops.push_back(c);
  state.selId = grp.id;
  state.commitUndo("Unlink Instance -> " + grp.name);
  state.sceneDirty = state.renderDirty = true;
}

static void importPngShape(SceneState& state, TextureBank& texBank) {
  int slot = texBank.findFreeImgSlot(state.ops);
  if (slot < 0) { state.statusMsg = "Max 8 image shapes at once."; return; }
  std::string path = openLoadDialog("Images (*.png;*.jpg;*.jpeg;*.bmp)\0*.png;*.jpg;*.jpeg;*.bmp\0All Files (*.*)\0*.*\0");
  if (path.empty()) return;
  std::string err;
  if (!texBank.loadImageSdf(path, slot, err)) { state.statusMsg = err; return; }
  size_t sl = path.find_last_of("\\/");
  std::string nm = (sl != std::string::npos) ? path.substr(sl + 1) : path;
  size_t dt = nm.find_last_of('.');
  if (dt != std::string::npos) nm = nm.substr(0, dt);
  Shape s = state.mk(nm.empty() ? "Image" : nm, SHAPE_IMAGE);
  s.imgSlot = slot; s.useImgCol = true; s.size = {1.2f, 1.2f, 0.15f}; s.rnd = 0.02f; s.col = {1,1,1};
  state.ops.push_back(s);
  state.selId = s.id;
  state.commitUndo();
  state.sceneDirty = state.renderDirty = true;
  state.statusMsg = "Extruded PNG: " + nm;
}

static void addTextShape(SceneState& state, TextureBank& texBank, const Vec3* atPos = nullptr) {
  if ((int)state.ops.size() >= MAX_GPU_SHAPES) return;
  int slot = texBank.findFreeImgSlot(state.ops);
  if (slot < 0) { state.statusMsg = "Max 8 text/image shapes at once."; return; }
  std::string err;
  if (!texBank.renderTextSdf("BLENDRAY", 0, slot, err)) { state.statusMsg = err; return; }
  Shape s = state.mk("Text " + std::to_string(state.ops.size() + 1), SHAPE_TEXT);
  s.imgSlot = slot;
  s.textStr = "BLENDRAY";
  s.fontIdx = 0;
  s.useImgCol = false;
  s.size = {1.3f, 0.8f, 0.14f};
  s.rnd = 0.015f;
  s.col = SceneState::hexCol(0xe59a4a);
  s.roughness = 0.28f;
  s.metallic = 0.35f;
  if (atPos) s.pos = *atPos;
  state.ops.push_back(s);
  state.selId = s.id;
  state.commitUndo();
  state.sceneDirty = state.renderDirty = true;
  state.statusMsg = "Added 3D Text shape.";
}

static void applyDecalToSelected(SceneState& state, TextureBank& texBank, Shape* o) {
  if (!o || o->type == SHAPE_GROUP) return;
  int slot = texBank.findFreeDecSlot(state.ops, o->decSlot);
  if (slot < 0) { state.statusMsg = "Max 8 graphics at once."; return; }
  std::string path = openLoadDialog("Images (*.png;*.jpg;*.jpeg;*.bmp)\0*.png;*.jpg;*.jpeg;*.bmp\0All Files (*.*)\0*.*\0");
  if (path.empty()) return;
  std::string err;
  if (!texBank.loadDecal(path, slot, err)) { state.statusMsg = err; return; }
  o->decSlot = slot;
  state.commitUndo();
  state.sceneDirty = state.renderDirty = true;
  state.statusMsg = "Applied surface graphic.";
}

static void doExportMesh(SceneState& state, const TextureBank& texBank, int fmt) {
  const char* filter = fmt == 0 ? "Wavefront OBJ (*.obj)\0*.obj\0" : (fmt == 1 ? "Binary STL (*.stl)\0*.stl\0" : "glTF Binary (*.glb)\0*.glb\0");
  const char* ext = fmt == 0 ? "obj" : (fmt == 1 ? "stl" : "glb");
  const char* def = fmt == 0 ? "blendray_model.obj" : (fmt == 1 ? "blendray_model.stl" : "blendray_model.glb");
  std::string path = openSaveDialog(filter, ext, def);
  if (path.empty()) return;
  MeshData m = buildMeshMultiThreaded(state.ops, state.G.exportRes, &texBank);
  if (m.T.empty()) { state.statusMsg = "Export failed: empty mesh."; return; }
  bool ok = (fmt == 0) ? exportObjFile(m, path) : (fmt == 1 ? exportStlFile(m, path) : exportGlbFile(m, path));
  if (ok) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), "Exported (%d verts, %d tris)", m.nv, (int)(m.T.size() / 3));
    state.statusMsg = buf;
  } else {
    state.statusMsg = "Failed to write file.";
  }
}

bool performProjectSave(UiContext& ui, SceneState& state, const TextureBank& texBank, bool saveAs) {
  std::string path = ui.currentProjectPath;
  if (saveAs || path.empty()) {
    path = openSaveDialog("BlendRay Project (*.blendray)\0*.blendray\0JSON Files (*.json)\0*.json\0", "blendray", "untitled.blendray");
    if (path.empty()) return false;
  }
  std::string err;
  if (!saveProjectFile(path, state, texBank, err)) {
    state.statusMsg = "Save failed: " + err;
    return false;
  }
  ui.currentProjectPath = path;
  state.projectDirty = false;
  ui.autosaveDirty = false;
  ui.suppressDirtyMark = true;
  if (!ui.recentCfgPath.empty()) pushRecentFile(ui.recentCfgPath, path, ui.recentFiles);
  state.statusMsg = "Saved project: " + path;
  return true;
}

bool performProjectOpen(UiContext& ui, SceneState& state, TextureBank& texBank, const std::string& pathIn) {
  std::string path = pathIn;
  if (path.empty()) {
    path = openLoadDialog("BlendRay Project (*.blendray;*.json)\0*.blendray;*.json\0All Files (*.*)\0*.*\0");
    if (path.empty()) return false;
  }
  std::string err;
  if (!loadProjectFile(path, state, texBank, err)) {
    state.statusMsg = "Open failed: " + err;
    return false;
  }
  applyRayFieldTheme(state.G.darkTheme);
  ui.currentProjectPath = path;
  state.projectDirty = false;
  ui.autosaveDirty = false;
  ui.suppressDirtyMark = true;
  if (!ui.recentCfgPath.empty()) pushRecentFile(ui.recentCfgPath, path, ui.recentFiles);
  state.statusMsg = err.empty() ? ("Loaded project: " + path) : err;
  return true;
}

static void clearImportedMeshesWithGpu(SceneState& state, ComputeRenderer* renderer) {
  if (renderer) {
    for (auto& m : state.importedMeshes) renderer->releaseMeshGpu(m);
  }
  state.importedMeshes.clear();
  state.selMeshId = -1;
}

static bool importExternalMeshAction(SceneState& state, ComputeRenderer& renderer, const std::string& path, const char* customToast = nullptr) {
  if (path.empty()) return false;
  ImportedMesh m;
  std::string err;
  if (!loadImportedMesh(path, m, err, 2.0f)) {
    state.statusMsg = "Mesh import failed: " + err;
    return false;
  }
  m.id = state.allocId();
  std::string nm = m.name;
  state.importedMeshes.push_back(std::move(m));
  state.selMeshId = state.importedMeshes.back().id;
  state.selId = -1;
  state.projectDirty = true;
  renderer.resetAccum();
  state.renderDirty = true;
  state.statusMsg = customToast ? customToast : ("Imported mesh: " + nm);
  return true;
}

static void requestSceneTransition(UiContext& ui, SceneState& state, TextureBank& texBank, int action, const std::string& path = "", ComputeRenderer* renderer = nullptr) {
  if (state.projectDirty) {
    ui.pendingAction = action;
    ui.pendingOpenPath = path;
    ui.showUnsavedModal = true;
    return;
  }
  if (action == 1) {
    state.ops.clear(); state.selId = -1; state.nextUid = 1;
    clearImportedMeshesWithGpu(state, renderer);
    state.resetHistory("New Project");
    ui.currentProjectPath.clear();
    state.projectDirty = false; ui.autosaveDirty = false; ui.suppressDirtyMark = true;
    if (renderer) renderer->resetAccum();
    state.sceneDirty = state.renderDirty = true;
    state.statusMsg = "New empty project.";
  } else if (action == 2 || action == 4) {
    clearImportedMeshesWithGpu(state, renderer);
    performProjectOpen(ui, state, texBank, path);
    if (renderer) renderer->resetAccum();
  } else if (action >= 5 && action <= 9) {
    clearImportedMeshesWithGpu(state, renderer);
    if (action == 5) state.loadPresetTokamak();
    else if (action == 6) state.loadPresetBug();
    else if (action == 7) state.loadPresetCube();
    else if (action == 8) state.loadPresetGlass();
    else state.loadPresetArch();
    ui.currentProjectPath.clear();
    state.projectDirty = false; ui.autosaveDirty = false; ui.suppressDirtyMark = true;
    if (renderer) renderer->resetAccum();
  }
}

static void spawnArrayDupsIfNeeded(UiContext& ui, SceneState& state, Shape* src) {
  ui.dupIds.clear();
  if (!src || state.arrayDupCount <= 1) return;
  int extra = state.arrayDupCount - 1;
  int srcIdx = state.selectedIndex();
  if (srcIdx < 0) return;
  for (int i = 0; i < extra; i++) {
    if ((int)state.ops.size() >= MAX_GPU_SHAPES) break;
    Shape cp = *src;
    cp.id = state.allocId();
    cp.name = src->name + " #" + std::to_string(i + 2);
    state.ops.insert(state.ops.begin() + srcIdx + 1 + i, cp);
    ui.dupIds.push_back(cp.id);
  }
}

static void updateArrayDups(UiContext& ui, SceneState& state, const Shape* src) {
  if (ui.dupIds.empty() || !src) return;
  int n = (int)ui.dupIds.size();
  for (int i = 0; i < n; i++) {
    float frac = (float)(i + 1) / (float)(n + 1);
    for (auto& d : state.ops) {
      if (d.id == ui.dupIds[i]) {
        d.pos  = ui.dragStartPos  + (src->pos  - ui.dragStartPos)  * frac;
        d.size = ui.dragStartSize + (src->size - ui.dragStartSize) * frac;
        d.rot  = ui.dragStartRot  + (src->rot  - ui.dragStartRot)  * frac;
        break;
      }
    }
  }
}

static bool resetOnRightClick(float& val, float defVal, SceneState& state) {
  if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
    val = defVal;
    state.commitUndo();
    state.sceneDirty = state.renderDirty = true;
    return true;
  }
  return false;
}

// Custom textured RayField slider using assets/sliders_sheet.png (recessed groove + warm amber glow + steel/amber thumb + right-click reset)
static bool raySliderFloat(const TextureBank& tex, const char* label, float& val, float minV, float maxV, float defV, SceneState& state, const char* fmt = "%.2f") {
  if (!tex.sliderTex()) {
    bool c = ImGui::SliderFloat(label, &val, minV, maxV, fmt);
    if (resetOnRightClick(val, defV, state)) c = true;
    return c;
  }

  ImGui::PushID(label);
  float availW = ImGui::GetContentRegionAvail().x;
  float h = 24.0f;
  ImVec2 pos = ImGui::GetCursorScreenPos();

  // Label on top-left, value on top-right, textured slider track below
  ImGui::TextDisabled("%s", label);
  char valBuf[32];
  std::snprintf(valBuf, sizeof(valBuf), fmt, val);
  ImVec2 vs = ImGui::CalcTextSize(valBuf);
  ImGui::SameLine(availW - vs.x);
  ImGui::Text("%s", valBuf);

  ImVec2 trackPos = ImGui::GetCursorScreenPos();
  float trackW = std::max(40.0f, availW);
  float trackH = 18.0f;

  ImGui::InvisibleButton("##sl", ImVec2(trackW, trackH));
  bool active = ImGui::IsItemActive();
  bool hovered = ImGui::IsItemHovered();
  bool changed = false;

  if (active && ImGui::IsMouseDown(0)) {
    float t = clampf((ImGui::GetIO().MousePos.x - (trackPos.x + 8.0f)) / std::max(trackW - 16.0f, 1.0f));
    float nv = minV + t * (maxV - minV);
    if (std::abs(nv - val) > 1e-5f) { val = nv; changed = true; }
  }
  if (ImGui::IsItemDeactivatedAfterEdit()) state.commitUndo();
  if (resetOnRightClick(val, defV, state)) changed = true;

  float t = clampf((val - minV) / std::max(maxV - minV, 1e-5f));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImTextureID stid = (ImTextureID)(intptr_t)tex.sliderTex();

  // Row 0 (y = 0..64): Recessed steel track
  dl->AddImage(stid, ImVec2(trackPos.x, trackPos.y - 3.0f), ImVec2(trackPos.x + trackW, trackPos.y + trackH + 3.0f),
    ImVec2(12.0f / 512.0f, 0.0f), ImVec2(500.0f / 512.0f, 64.0f / 256.0f));

  // Row 1 (y = 64..128): Warm amber glowing fill bar (clipped to current value t)
  float fillW = (trackW - 12.0f) * t + 6.0f;
  if (t > 0.002f) {
    dl->AddImage(stid, ImVec2(trackPos.x, trackPos.y - 3.0f), ImVec2(trackPos.x + fillW, trackPos.y + trackH + 3.0f),
      ImVec2(12.0f / 512.0f, 64.0f / 256.0f), ImVec2((12.0f + 488.0f * t) / 512.0f, 128.0f / 256.0f));
  }

  // Row 2 (y = 128..192): Thumb knob (col 0 = idle steel, col 1 = hover, col 2 = active amber)
  int thumbCol = active ? 2 : (hovered ? 1 : 0);
  float kx = trackPos.x + 8.0f + t * (trackW - 16.0f);
  float ky = trackPos.y + trackH * 0.5f;
  float kr = 12.0f;
  dl->AddImage(stid, ImVec2(kx - kr, ky - kr), ImVec2(kx + kr, ky + kr),
    ImVec2((thumbCol * 64.0f) / 512.0f, 128.0f / 256.0f),
    ImVec2(((thumbCol + 1) * 64.0f) / 512.0f, 192.0f / 256.0f));

  ImGui::PopID();
  (void)pos; (void)h;
  return changed;
}

// Sleek full-width studio panel header strip with amber accent bar
static void panelHeader(const UiContext& ui, const char* title) {
  ImVec2 p = ImGui::GetCursorScreenPos();
  float w = ImGui::GetContentRegionAvail().x;
  float h = ImGui::GetFrameHeight() + 4.0f;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), IM_COL32(26, 30, 41, 255), 4.0f);
  dl->AddRectFilled(p, ImVec2(p.x + 3.0f, p.y + h), IM_COL32(232, 156, 74, 255), 2.0f);
  if (ui.fontBold) ImGui::PushFont(ui.fontBold);
  ImGui::SetCursorScreenPos(ImVec2(p.x + 10.0f, p.y + (h - ImGui::GetTextLineHeight()) * 0.5f));
  ImGui::TextColored(ImVec4(0.86f, 0.89f, 0.95f, 1.0f), "%s", title);
  if (ui.fontBold) ImGui::PopFont();
  ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h + 6.0f));
}

// Textured Toggle Switch using sliders_sheet.png Row 2 (cols 4-7)
static bool rayToggle(const TextureBank& tex, const char* label, bool& v) {
  if (!tex.sliderTex()) return ImGui::Checkbox(label, &v);
  ImGui::PushID(label);
  float availW = ImGui::GetContentRegionAvail().x;
  ImGui::AlignTextToFramePadding();
  ImGui::TextDisabled("%s", label);
  float swW = 42.0f, swH = 21.0f;
  ImGui::SameLine(std::max(10.0f, availW - swW));
  ImVec2 p = ImGui::GetCursorScreenPos();
  bool clicked = ImGui::InvisibleButton("##tg", ImVec2(swW, swH));
  if (clicked) v = !v;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  float u0 = v ? (384.0f / 512.0f) : (256.0f / 512.0f);
  float u1 = v ? 1.0f : (384.0f / 512.0f);
  dl->AddImage((ImTextureID)(intptr_t)tex.sliderTex(), p, ImVec2(p.x + swW, p.y + swH),
    ImVec2(u0, 128.0f / 256.0f), ImVec2(u1, 192.0f / 256.0f));
  ImGui::PopID();
  return clicked;
}

// Textured Amber Checkbox using sliders_sheet.png Row 3 (cols 0-1)
static bool rayCheckbox(const TextureBank& tex, const char* label, bool& v) {
  if (!tex.sliderTex()) return ImGui::Checkbox(label, &v);
  ImGui::PushID(label);
  ImVec2 p = ImGui::GetCursorScreenPos();
  float sz = 20.0f;
  bool clicked = ImGui::InvisibleButton("##cb", ImVec2(sz, sz));
  if (clicked) v = !v;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  float u0 = v ? (64.0f / 512.0f) : 0.0f;
  float u1 = v ? (128.0f / 512.0f) : (64.0f / 512.0f);
  dl->AddImage((ImTextureID)(intptr_t)tex.sliderTex(), p, ImVec2(p.x + sz, p.y + sz),
    ImVec2(u0, 192.0f / 256.0f), ImVec2(u1, 1.0f));
  ImGui::SameLine(0, 5);
  ImGui::AlignTextToFramePadding();
  ImGui::Text("%s", label);
  if (ImGui::IsItemClicked(0)) { v = !v; clicked = true; }
  ImGui::PopID();
  return clicked;
}

// Color-coded RGB X/Y/Z axis DragFloat row (Blender / Unreal / Maya style!)
static bool rayAxisVec3(const char* sectionLabel, Vec3& vec, float speed, float minV, float maxV, float defV, SceneState& state) {
  bool chg = false;
  ImGui::PushID(sectionLabel);
  ImGui::TextDisabled("%s", sectionLabel);
  static const char* AX_L[3] = {"X", "Y", "Z"};
  static const ImU32 AX_C[3] = {IM_COL32(215, 72, 72, 255), IM_COL32(66, 185, 102, 255), IM_COL32(72, 128, 232, 255)};
  float w = ImGui::GetContentRegionAvail().x;
  float fh = ImGui::GetFrameHeight();
  for (int a = 0; a < 3; a++) {
    ImGui::PushID(a);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + 20.0f, p.y + fh), AX_C[a], 4.0f, ImDrawFlags_RoundCornersLeft);
    ImVec2 ts = ImGui::CalcTextSize(AX_L[a]);
    dl->AddText(ImVec2(p.x + (20.0f - ts.x) * 0.5f, p.y + (fh - ts.y) * 0.5f), IM_COL32(255,255,255,255), AX_L[a]);
    ImGui::SetCursorScreenPos(ImVec2(p.x + 21.0f, p.y));
    ImGui::SetNextItemWidth(std::max(40.0f, w - 21.0f));
    chg |= ImGui::DragFloat("##v", &vec[a], speed, minV, maxV, "%.2f");
    if (resetOnRightClick(vec[a], defV, state)) chg = true;
    ImGui::PopID();
  }
  ImGui::PopID();
  return chg;
}

static void focusCameraOnShape(SceneState& state, const Shape* s) {
  if (!s) return;
  state.cam.target = s->pos;
  state.cam.dist = clampf(std::max({s->size.x, s->size.y, s->size.z, 0.35f}) * 4.2f, 1.8f, 12.0f);
  state.renderDirty = true;
}

static void beginInlineRename(UiContext& ui, int id, const std::string& curName, bool isMesh = false) {
  ui.renameTargetId = id;
  ui.renameTargetIsMesh = isMesh;
  ui.renameFocusPending = true;
  std::snprintf(ui.renameBuf, sizeof(ui.renameBuf), "%s", curName.c_str());
}

static void commitInlineRename(UiContext& ui, SceneState& state) {
  if (ui.renameTargetId < 0) return;
  std::string nextName = ui.renameBuf;
  while (!nextName.empty() && (nextName.front() == ' ' || nextName.front() == '\t')) nextName.erase(nextName.begin());
  while (!nextName.empty() && (nextName.back() == ' ' || nextName.back() == '\t')) nextName.pop_back();
  if (!nextName.empty()) {
    if (ui.renameTargetIsMesh) {
      for (auto& m : state.importedMeshes) {
        if (m.id == ui.renameTargetId && m.name != nextName) {
          m.name = nextName;
          state.projectDirty = true;
          state.statusMsg = "Renamed mesh to \"" + nextName + "\".";
          break;
        }
      }
    } else {
      for (auto& s : state.ops) {
        if (s.id == ui.renameTargetId && s.name != nextName) {
          std::string oldName = s.name;
          s.name = nextName;
          state.commitUndo("Rename \"" + oldName + "\" -> \"" + nextName + "\"");
          state.projectDirty = true;
          state.statusMsg = "Renamed \"" + oldName + "\" to \"" + nextName + "\".";
          break;
        }
      }
    }
  }
  ui.renameTargetId = -1;
  ui.renameTargetIsMesh = false;
  ui.renameFocusPending = false;
}

static void drawHistoryList(UiContext& ui, SceneState& state, float height) {
  if (state.history.empty()) state.resetHistory("Initial Scene");
  if (ImGui::SmallButton("Undo")) {
    if (state.undo()) { state.projectDirty = true; ui.autosaveDirty = true; }
  }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("Undo (Ctrl+Z)");
  ImGui::SameLine(0, 4);
  if (ImGui::SmallButton("Redo")) {
    if (state.redo()) { state.projectDirty = true; ui.autosaveDirty = true; }
  }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("Redo (Ctrl+Y)");
  ImGui::SameLine(0, 6);
  ImGui::TextDisabled("%d/%d", state.historyIdx + 1, (int)state.history.size());

  ImGui::BeginChild("##hist_list", ImVec2(0, height), true);
  for (int i = 0; i < (int)state.history.size(); i++) {
    bool isCur = (i == state.historyIdx);
    bool isFuture = (i > state.historyIdx);
    if (isCur) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.72f, 0.34f, 1.0f));
    else if (isFuture) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.58f, 0.64f, 0.75f));

    char hlbl[160];
    std::snprintf(hlbl, sizeof(hlbl), "%s%02d  %s##hist_%d", isCur ? "> " : "  ", i, state.history[i].label.c_str(), i);
    if (ImGui::Selectable(hlbl, isCur)) {
      if (state.jumpToHistory(i)) {
        state.projectDirty = true;
        ui.autosaveDirty = true;
      }
    }
    if (isCur || isFuture) ImGui::PopStyleColor();
  }
  ImGui::EndChild();
}

static void drawShapeContextItems(UiContext& ui, SceneState& state, TextureBank& texBank, int idx) {
  if (idx < 0 || idx >= (int)state.ops.size()) return;
  Shape* o = &state.ops[idx];
  state.selId = o->id;

  if (ImGui::MenuItem("Rename", "F2")) {
    beginInlineRename(ui, o->id, o->name, false);
    return;
  }
  if (o->type == SHAPE_GROUP) {
    if (ImGui::MenuItem("Create Linked Instance")) {
      createGroupInstance(state, o->id);
      return;
    }
  } else if (o->type == SHAPE_INSTANCE) {
    if (ImGui::MenuItem("Unlink (Make Unique Group)")) {
      unlinkInstanceToGroup(state, idx);
      return;
    }
  }
  ImGui::Separator();

  if (ImGui::BeginMenu("CSG Operation")) {
    for (int op = 0; op < 4; op++) {
      if (ImGui::MenuItem(CSG_NAMES[op], nullptr, o->op == op)) {
        o->op = op; state.commitUndo(); state.sceneDirty = state.renderDirty = true;
      }
    }
    ImGui::EndMenu();
  }
  if (ImGui::MenuItem("Duplicate", "Ctrl+D")) {
    Shape cp = *o; cp.id = state.allocId(); cp.name += " Copy"; cp.pos.x += 0.2f;
    state.ops.insert(state.ops.begin() + idx + 1, cp);
    state.selId = cp.id; state.commitUndo(); state.sceneDirty = state.renderDirty = true;
    return;
  }
  if (ImGui::MenuItem("Focus Camera", "F")) focusCameraOnShape(state, o);
  ImGui::Separator();

  if (ImGui::MenuItem("Copy Transform")) {
    state.clipboard = {true, o->pos, o->rot, o->size, o->rnd};
    state.statusMsg = "Copied transform.";
  }
  if (ImGui::MenuItem("Paste Transform", nullptr, false, state.clipboard.valid)) {
    o->pos = state.clipboard.pos; o->rot = state.clipboard.rot; o->size = state.clipboard.size; o->rnd = state.clipboard.rnd;
    state.commitUndo(); state.sceneDirty = state.renderDirty = true;
  }
  if (o->type != SHAPE_GROUP) {
    if (ImGui::MenuItem("Copy Material")) {
      state.matClipboard = {true, o->col, o->roughness, o->metallic, o->clearcoat, o->sss, o->transmission, o->ior, o->emission, o->emissiveCol};
      state.statusMsg = "Copied material.";
    }
    if (ImGui::MenuItem("Paste Material", nullptr, false, state.matClipboard.valid)) {
      const auto& m = state.matClipboard;
      o->col = m.col; o->roughness = m.roughness; o->metallic = m.metallic; o->clearcoat = m.clearcoat;
      o->sss = m.sss; o->transmission = m.transmission; o->ior = m.ior; o->emission = m.emission; o->emissiveCol = m.emissiveCol;
      state.commitUndo(); state.sceneDirty = state.renderDirty = true;
    }
    if (ImGui::MenuItem("Apply Graphic / Texture...")) applyDecalToSelected(state, texBank, o);
  }
  ImGui::Separator();

  if (ImGui::MenuItem("Toggle Mirror X", nullptr, o->mirror[0])) {
    o->mirror[0] = !o->mirror[0]; state.commitUndo(); state.sceneDirty = state.renderDirty = true;
  }
  if (ImGui::BeginMenu("Flip / Align")) {
    if (ImGui::MenuItem("Flip X")) { o->pos.x = -o->pos.x; o->rot.y = -o->rot.y; o->rot.z = -o->rot.z; state.commitUndo(); state.sceneDirty = state.renderDirty = true; }
    if (ImGui::MenuItem("Flip Y")) { o->pos.y = -o->pos.y; state.commitUndo(); state.sceneDirty = state.renderDirty = true; }
    if (ImGui::MenuItem("Flip Z")) { o->pos.z = -o->pos.z; state.commitUndo(); state.sceneDirty = state.renderDirty = true; }
    ImGui::Separator();
    if (ImGui::MenuItem("Align Rotation (90 deg)")) {
      o->rot.x = std::round(o->rot.x / 90.0f) * 90.0f;
      o->rot.y = std::round(o->rot.y / 90.0f) * 90.0f;
      o->rot.z = std::round(o->rot.z / 90.0f) * 90.0f;
      state.commitUndo(); state.sceneDirty = state.renderDirty = true;
    }
    if (ImGui::MenuItem("Zero Origin")) { o->pos = {0,0,0}; state.commitUndo(); state.sceneDirty = state.renderDirty = true; }
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu("Assign to Group")) {
    if (ImGui::MenuItem("None (Root)", nullptr, o->parentId < 0)) {
      o->parentId = -1; state.commitUndo(); state.sceneDirty = state.renderDirty = true;
    }
    for (auto& g : state.ops) {
      if (g.type == SHAPE_GROUP && g.id != o->id) {
        if (ImGui::MenuItem(g.name.c_str(), nullptr, o->parentId == g.id)) {
          o->parentId = g.id; state.commitUndo(); state.sceneDirty = state.renderDirty = true;
        }
      }
    }
    ImGui::EndMenu();
  }
  ImGui::Separator();

  if (ImGui::MenuItem("Move Up", nullptr, false, idx > 0)) {
    std::swap(state.ops[idx], state.ops[idx - 1]); state.commitUndo(); state.sceneDirty = state.renderDirty = true;
    return;
  }
  if (ImGui::MenuItem("Move Down", nullptr, false, idx + 1 < (int)state.ops.size())) {
    std::swap(state.ops[idx], state.ops[idx + 1]); state.commitUndo(); state.sceneDirty = state.renderDirty = true;
    return;
  }
  if (ImGui::MenuItem(o->vis ? "Hide" : "Show")) { o->vis = !o->vis; state.commitUndo(); state.sceneDirty = state.renderDirty = true; }
  if (ImGui::MenuItem(o->locked ? "Unlock" : "Lock")) { o->locked = !o->locked; }
  if (ImGui::MenuItem("Delete", "Del")) {
    state.ops.erase(state.ops.begin() + idx);
    state.selId = state.ops.empty() ? -1 : state.ops[std::min(idx, (int)state.ops.size() - 1)].id;
    state.commitUndo(); state.sceneDirty = state.renderDirty = true;
  }
}

static void runConsoleCommand(SceneState& state, const TextureBank& texBank, const std::string& cmdLine) {
  std::istringstream iss(cmdLine);
  std::string cmd;
  iss >> cmd;
  if (cmd == "clear") { state.ops.clear(); state.selId = -1; state.commitUndo(); state.sceneDirty = state.renderDirty = true; state.statusMsg = "Scene cleared."; }
  else if (cmd == "model") { state.G.modelMode = true; state.renderDirty = true; }
  else if (cmd == "render") { state.G.modelMode = false; state.renderDirty = true; }
  else if (cmd == "res") { float r = 0.75f; if (iss >> r) { state.G.renderScale = clampf(r, 0.25f, 1.0f); state.renderDirty = true; state.statusMsg = "Resolution updated."; } }
  else if (cmd == "bounces") { int b = 4; if (iss >> b) { state.G.bounces = std::clamp(b, 1, 8); state.renderDirty = true; } }
  else if (cmd == "preset") {
    std::string p; iss >> p;
    if (p == "tokamak") state.loadPresetTokamak();
    else if (p == "bug") state.loadPresetBug();
    else if (p == "cube") state.loadPresetCube();
    else if (p == "glass") state.loadPresetGlass();
    else if (p == "arch") state.loadPresetArch();
    else state.statusMsg = "Presets: tokamak | bug | cube | glass | arch";
  }
  else if (cmd == "export") {
    std::string fmt; iss >> fmt;
    if (fmt == "obj") doExportMesh(state, texBank, 0);
    else if (fmt == "stl") doExportMesh(state, texBank, 1);
    else doExportMesh(state, texBank, 2);
  }
  else state.statusMsg = "Commands: preset <tokamak|bug|cube|glass|arch>, res <0.25-1>, bounces <1-8>, model, render, clear, export <glb|obj|stl>";
}

static void drawGizmosAndViewCube(UiContext& ui, SceneState& state, int winW, int winH, float panelOffX, float vpRightX, float vpBottomY) {
  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  ImGuiIO& io = ImGui::GetIO();

  // ---- Wireframe 3D ViewCube (bottom-right of center viewport, DPI-scaled) ----
  {
    const float sc = 22.0f * ui.uiScale;
    const float cx = vpRightX - 52.0f * ui.uiScale, cy = vpBottomY - 52.0f * ui.uiScale;
    static const Vec3 VERTS[8] = {
      {-1,-1, 1},{ 1,-1, 1},{ 1, 1, 1},{-1, 1, 1},
      {-1,-1,-1},{ 1,-1,-1},{ 1, 1,-1},{-1, 1,-1}
    };
    struct Face { const char* lbl; int idx[4]; Vec3 n; float yaw, pitch; ImU32 col; };
    static const Face FACES[6] = {
      {"F", {0,1,2,3}, { 0, 0, 1}, 0.0f,         0.02f,  IM_COL32(44,54,74,210)},
      {"B", {5,4,7,6}, { 0, 0,-1}, 3.14159f,     0.02f,  IM_COL32(36,44,60,210)},
      {"R", {1,5,6,2}, { 1, 0, 0}, 1.570796f,    0.02f,  IM_COL32(62,44,48,210)},
      {"L", {4,0,3,7}, {-1, 0, 0},-1.570796f,    0.02f,  IM_COL32(52,38,42,210)},
      {"T", {3,2,6,7}, { 0, 1, 0}, 0.0f,         1.48f,  IM_COL32(40,60,50,210)},
      {"D", {4,5,1,0}, { 0,-1, 0}, 0.0f,        -1.48f,  IM_COL32(32,48,40,210)},
    };
    CamBasis C = getCameraBasis(state.cam);
    ImVec2 pv[8];
    for (int i = 0; i < 8; i++) pv[i] = ImVec2(cx + vDot(VERTS[i], C.rt) * sc, cy - vDot(VERTS[i], C.u) * sc);
    int order[6] = {0,1,2,3,4,5};
    float facing[6];
    for (int i = 0; i < 6; i++) facing[i] = -vDot(FACES[i].n, C.fw);
    std::sort(order, order + 6, [&](int a, int b) { return facing[a] < facing[b]; });

    for (int k = 0; k < 6; k++) {
      int fi = order[k];
      if (facing[fi] <= 0.02f) continue;
      const Face& f = FACES[fi];
      ImVec2 q[4] = {pv[f.idx[0]], pv[f.idx[1]], pv[f.idx[2]], pv[f.idx[3]]};
      ImVec2 mid((q[0].x+q[1].x+q[2].x+q[3].x)*0.25f, (q[0].y+q[1].y+q[2].y+q[3].y)*0.25f);
      bool hov = std::hypot(io.MousePos.x - mid.x, io.MousePos.y - mid.y) < 15.0f;
      dl->AddConvexPolyFilled(q, 4, hov ? IM_COL32(230,154,74,230) : f.col);
      dl->AddPolyline(q, 4, IM_COL32(130,145,170,255), ImDrawFlags_Closed, 1.3f);
      ImVec2 ts = ImGui::CalcTextSize(f.lbl);
      dl->AddText(ImVec2(mid.x - ts.x * 0.5f, mid.y - ts.y * 0.5f), IM_COL32(240,242,248,255), f.lbl);
      if (hov && ImGui::IsMouseClicked(0) && !io.WantCaptureMouse) {
        state.cam.yaw = f.yaw; state.cam.pitch = f.pitch; state.renderDirty = true;
      }
    }
    // RGB axis corner triad on ViewCube (like MagicaCSG!)
    ImVec2 orig = pv[4];
    dl->AddLine(orig, pv[5], IM_COL32(240, 82, 82, 255), 2.2f);
    dl->AddLine(orig, pv[7], IM_COL32(78, 210, 112, 255), 2.2f);
    dl->AddLine(orig, pv[0], IM_COL32(84, 142, 255, 255), 2.2f);
  }

  // ---- 3D Transform Gizmos + Curve Control Points ----
  Shape* o = state.selected();
  if (!state.G.showGizmos || !o || !o->vis || o->locked) return;

  Vec3 pPos{0.0f, 0.0f, 0.0f}, wp{0.0f, 0.0f, 0.0f};
  Mat3 pRot, R;
  computeParentWorldTransform(state.ops, *o, pPos, pRot);
  wp = pPos + m3MulVec(m3Transpose(pRot), o->pos);
  R = m3Mul(rotM(o->rot), pRot);

  float cx, cy;
  if (!projectPoint(wp, (float)winW, (float)winH, panelOffX, state.cam, state.G.fov, state.G.ortho, cx, cy)) return;

  static const ImU32 AX_COL[3] = {IM_COL32(255,95,95,255), IM_COL32(79,209,117,255), IM_COL32(90,148,255,255)};
  static const Vec3 W3[3] = {{1,0,0}, {0,1,0}, {0,0,1}};
  float L = state.cam.dist * 0.16f;
  Mat3 invR = m3Transpose(R);

  ImVec2 cpScr[8];
  bool cpVis[8] = {false,false,false,false,false,false,false,false};
  int cpCount = (o->type == SHAPE_CURVE || o->type == SHAPE_POLYGON || o->type == SHAPE_SWEEP) ? std::clamp(o->curveCount, 3, 8) : 0;
  if (cpCount > 0) {
    for (int i = 0; i < cpCount; i++) {
      Vec3 lp = o->cp[i]; if (o->curve2D) lp.z = 0.0f;
      Vec3 wcp = wp + m3MulVec(invR, lp);
      cpVis[i] = projectPoint(wcp, (float)winW, (float)winH, panelOffX, state.cam, state.G.fov, state.G.ortho, cpScr[i].x, cpScr[i].y);
    }
    for (int i = 0; i < cpCount - 1; i++)
      if (cpVis[i] && cpVis[i+1]) dl->AddLine(cpScr[i], cpScr[i+1], IM_COL32(240,162,74,195), 2.0f);
  }

  Vec3 axBasis[3] = {
    state.localSpace ? Vec3{invR.m[0], invR.m[1], invR.m[2]} : W3[0],
    state.localSpace ? Vec3{invR.m[3], invR.m[4], invR.m[5]} : W3[1],
    state.localSpace ? Vec3{invR.m[6], invR.m[7], invR.m[8]} : W3[2]
  };

  ImVec2 tips[3];
  bool tipVis[3] = {false, false, false};
  ImVec2 planePts[3][4];
  ImVec2 planeCenter[3];
  bool planeVis[3] = {false, false, false};
  std::vector<ImVec2> rings[3];
  const ImU32 HOV_COL = IM_COL32(255, 224, 102, 255);

  // Planar move handles (YZ=0, XZ=1, XY=2) in Move mode
  if (state.gizmoMode == 0) {
    float plA = L * 0.24f, plB = L * 0.50f;
    for (int pIdx = 0; pIdx < 3; pIdx++) {
      int uI = (pIdx + 1) % 3, vI = (pIdx + 2) % 3;
      Vec3 c0 = wp + axBasis[uI] * plA + axBasis[vI] * plA;
      Vec3 c1 = wp + axBasis[uI] * plB + axBasis[vI] * plA;
      Vec3 c2 = wp + axBasis[uI] * plB + axBasis[vI] * plB;
      Vec3 c3 = wp + axBasis[uI] * plA + axBasis[vI] * plB;
      bool ok = projectPoint(c0, (float)winW, (float)winH, panelOffX, state.cam, state.G.fov, state.G.ortho, planePts[pIdx][0].x, planePts[pIdx][0].y)
             && projectPoint(c1, (float)winW, (float)winH, panelOffX, state.cam, state.G.fov, state.G.ortho, planePts[pIdx][1].x, planePts[pIdx][1].y)
             && projectPoint(c2, (float)winW, (float)winH, panelOffX, state.cam, state.G.fov, state.G.ortho, planePts[pIdx][2].x, planePts[pIdx][2].y)
             && projectPoint(c3, (float)winW, (float)winH, panelOffX, state.cam, state.G.fov, state.G.ortho, planePts[pIdx][3].x, planePts[pIdx][3].y);
      planeVis[pIdx] = ok;
      if (ok) {
        planeCenter[pIdx] = ImVec2((planePts[pIdx][0].x + planePts[pIdx][2].x) * 0.5f, (planePts[pIdx][0].y + planePts[pIdx][2].y) * 0.5f);
        bool hov = (!io.WantCaptureMouse && std::hypot(io.MousePos.x - planeCenter[pIdx].x, io.MousePos.y - planeCenter[pIdx].y) < 12.0f)
                || (ui.gizmoDragging && ui.gizmoActiveKind == 7 && ui.gizmoAxis == pIdx);
        ImU32 fillC = (pIdx == 0) ? IM_COL32(255,95,95, hov ? 165 : 75)
                    : (pIdx == 1) ? IM_COL32(79,209,117, hov ? 165 : 75)
                                  : IM_COL32(90,148,255, hov ? 165 : 75);
        dl->AddConvexPolyFilled(planePts[pIdx], 4, fillC);
        dl->AddPolyline(planePts[pIdx], 4, hov ? HOV_COL : AX_COL[pIdx], ImDrawFlags_Closed, hov ? 2.2f : 1.3f);
      }
    }
  }

  for (int a = 0; a < 3; a++) {
    Vec3 targetPt = (state.gizmoMode == 0)
      ? (wp + axBasis[a] * L)
      : (wp + Vec3{invR.m[a*3], invR.m[a*3+1], invR.m[a*3+2]} * std::max(o->size[a], 0.2f));
    if (state.gizmoMode == 0 || state.gizmoMode == 1) {
      tipVis[a] = projectPoint(targetPt, (float)winW, (float)winH, panelOffX, state.cam, state.G.fov, state.G.ortho, tips[a].x, tips[a].y);
      if (tipVis[a]) {
        bool hov = (!io.WantCaptureMouse && std::hypot(io.MousePos.x - tips[a].x, io.MousePos.y - tips[a].y) < 14.0f)
                || (ui.gizmoDragging && (ui.gizmoActiveKind == 1 || ui.gizmoActiveKind == 3) && ui.gizmoAxis == a);
        ImU32 col = hov ? HOV_COL : AX_COL[a];
        dl->AddLine(ImVec2(cx, cy), tips[a], col, hov ? 4.0f : 3.0f);
        if (state.gizmoMode == 0) {
          // Crisp directional arrowhead
          float dx = tips[a].x - cx, dy = tips[a].y - cy;
          float dl2 = std::max(std::hypot(dx, dy), 1.0f);
          float ux = dx / dl2, uy = dy / dl2;
          ImVec2 tip(tips[a].x + ux * 6.0f, tips[a].y + uy * 6.0f);
          ImVec2 bl(tips[a].x - ux * 7.0f - uy * 5.5f, tips[a].y - uy * 7.0f + ux * 5.5f);
          ImVec2 br(tips[a].x - ux * 7.0f + uy * 5.5f, tips[a].y - uy * 7.0f - ux * 5.5f);
          dl->AddTriangleFilled(tip, bl, br, col);
        } else {
          float hs = hov ? 7.5f : 6.0f;
          dl->AddRectFilled(ImVec2(tips[a].x - hs, tips[a].y - hs), ImVec2(tips[a].x + hs, tips[a].y + hs), col, 2.0f);
        }
      }
    } else if (state.gizmoMode == 2) {
      Vec3 uAx = axBasis[(a + 1) % 3], vAx = axBasis[(a + 2) % 3];
      bool ok = true;
      for (int i = 0; i <= 48; i++) {
        float t = (i / 48.0f) * 6.2831853f;
        Vec3 pt = wp + uAx * (std::cos(t) * L * 0.9f) + vAx * (std::sin(t) * L * 0.9f);
        ImVec2 sp;
        if (!projectPoint(pt, (float)winW, (float)winH, panelOffX, state.cam, state.G.fov, state.G.ortho, sp.x, sp.y)) { ok = false; break; }
        rings[a].push_back(sp);
      }
      if (ok && rings[a].size() > 2) {
        bool hov = (ui.gizmoDragging && ui.gizmoActiveKind == 5 && ui.gizmoAxis == a);
        dl->AddPolyline(rings[a].data(), (int)rings[a].size(), hov ? HOV_COL : AX_COL[a], 0, hov ? 4.2f : 3.0f);
      }
    }
  }

  // Uniform Scale outer ring in Scale mode
  if (state.gizmoMode == 1) {
    float dRing = std::abs(std::hypot(io.MousePos.x - cx, io.MousePos.y - cy) - 28.0f);
    bool hovU = (!io.WantCaptureMouse && dRing < 8.0f) || (ui.gizmoDragging && ui.gizmoActiveKind == 8);
    dl->AddCircle(ImVec2(cx, cy), 28.0f, hovU ? HOV_COL : IM_COL32(235, 240, 250, 195), 36, hovU ? 3.2f : 2.0f);
  }

  if (state.gizmoMode == 3) {
    dl->AddCircle(ImVec2(cx, cy), 14.0f, IM_COL32(90,212,255,230), 0, 2.5f);
    dl->AddCircleFilled(ImVec2(cx, cy), 8.0f, IM_COL32(90,212,255,220));
  } else if (state.gizmoMode != 2) {
    dl->AddCircleFilled(ImVec2(cx, cy), 7.5f, IM_COL32(240,162,74,235));
    dl->AddCircle(ImVec2(cx, cy), 7.5f, IM_COL32(18,21,28,255), 0, 2.0f);
  }

  // Direct On-Canvas Parameter Handles: Round/Bevel ("R") & Smooth Blend ("K")
  ImVec2 rndHandle(cx + 42.0f, cy - 38.0f);
  ImVec2 kHandle(cx - 42.0f, cy - 38.0f);
  bool showParamHandles = (o->type != SHAPE_GROUP && state.gizmoMode != 3);
  if (showParamHandles) {
    auto drawDiamond = [&](ImVec2 p, const char* lbl, ImU32 fill, bool hov) {
      float r = hov ? 10.5f : 8.5f;
      ImVec2 q[4] = {{p.x, p.y - r}, {p.x + r, p.y}, {p.x, p.y + r}, {p.x - r, p.y}};
      dl->AddConvexPolyFilled(q, 4, hov ? HOV_COL : fill);
      dl->AddPolyline(q, 4, IM_COL32(16, 19, 26, 255), ImDrawFlags_Closed, 1.8f);
      ImVec2 ts = ImGui::CalcTextSize(lbl);
      dl->AddText(ImVec2(p.x - ts.x * 0.5f, p.y - ts.y * 0.5f), IM_COL32(14, 16, 22, 255), lbl);
    };
    bool hovR = (!io.WantCaptureMouse && std::hypot(io.MousePos.x - rndHandle.x, io.MousePos.y - rndHandle.y) < 12.0f)
             || (ui.gizmoDragging && ui.gizmoActiveKind == 9);
    bool hovK = (!io.WantCaptureMouse && std::hypot(io.MousePos.x - kHandle.x, io.MousePos.y - kHandle.y) < 12.0f)
             || (ui.gizmoDragging && ui.gizmoActiveKind == 10);
    drawDiamond(rndHandle, "R", IM_COL32(192, 132, 252, 240), hovR);
    drawDiamond(kHandle, "K", IM_COL32(245, 178, 72, 240), hovK);
    if (hovR && !ui.gizmoDragging) ImGui::SetTooltip("Drag left/right to adjust Round / Bevel (%.2f)", o->rnd);
    if (hovK && !ui.gizmoDragging) ImGui::SetTooltip("Drag left/right to adjust Smooth Blend k (%.2f)", o->k);
  }

  // Draw numbered curve control handles ON TOP of gizmo so every point is visible & easy to grab
  if (cpCount > 0) {
    for (int i = 0; i < cpCount; i++) {
      if (!cpVis[i]) continue;
      bool isEnd = (i == 0 || i == cpCount - 1);
      bool isDrag = (ui.gizmoDragging && ui.gizmoActiveKind == 4 && ui.gizmoAxis == i);
      float rad = isDrag ? 10.5f : 8.5f;
      ImU32 fill = isDrag ? IM_COL32(255, 225, 95, 255) : (isEnd ? IM_COL32(240, 162, 74, 255) : IM_COL32(82, 212, 255, 255));
      dl->AddCircleFilled(cpScr[i], rad, fill);
      dl->AddCircle(cpScr[i], rad, IM_COL32(16, 19, 26, 255), 0, 2.0f);
      char nb[8]; std::snprintf(nb, sizeof(nb), "%d", i + 1);
      ImVec2 ts = ImGui::CalcTextSize(nb);
      dl->AddText(ImVec2(cpScr[i].x - ts.x * 0.5f, cpScr[i].y - ts.y * 0.5f), IM_COL32(14, 16, 22, 255), nb);
    }
  }

  if (!ui.gizmoDragging && ImGui::IsMouseClicked(0) && !io.WantCaptureMouse) {
    Vec3 ro, rd;
    rayAtPixel(io.MousePos.x, io.MousePos.y, (float)winW, (float)winH, panelOffX, state.cam, state.G.fov, state.G.ortho, ro, rd);
    CamBasis C = getCameraBasis(state.cam);

    if (cpCount > 0) {
      for (int i = 0; i < cpCount; i++) {
        if (cpVis[i] && std::hypot(io.MousePos.x - cpScr[i].x, io.MousePos.y - cpScr[i].y) < 14.0f) {
          Vec3 cp = o->cp[i];
          if (o->curve2D) cp.z = 0.0f;
          Vec3 wcp = wp + m3MulVec(invR, cp);
          if (rayPlaneHit(ro, rd, wcp, C.fw, ui.dragPlaneHit0)) {
            ui.gizmoDragging = true; ui.gizmoActiveKind = 4; ui.gizmoAxis = i;
            ui.dragStartCp = cp; ui.dragWorldP0 = wcp; ui.dragR0 = R; ui.dragInvR0 = invR;
          }
          break;
        }
      }
    }
    if (!ui.gizmoDragging && showParamHandles && std::hypot(io.MousePos.x - rndHandle.x, io.MousePos.y - rndHandle.y) < 12.0f) {
      ui.gizmoDragging = true; ui.gizmoActiveKind = 9;
      ui.dragStartVal = o->rnd; ui.dragStartMouseX = io.MousePos.x; ui.dragStartMouseY = io.MousePos.y;
    }
    if (!ui.gizmoDragging && showParamHandles && std::hypot(io.MousePos.x - kHandle.x, io.MousePos.y - kHandle.y) < 12.0f) {
      ui.gizmoDragging = true; ui.gizmoActiveKind = 10;
      ui.dragStartVal = o->k; ui.dragStartMouseX = io.MousePos.x; ui.dragStartMouseY = io.MousePos.y;
    }
    if (!ui.gizmoDragging && state.gizmoMode == 0) {
      for (int pIdx = 0; pIdx < 3; pIdx++) {
        if (planeVis[pIdx] && std::hypot(io.MousePos.x - planeCenter[pIdx].x, io.MousePos.y - planeCenter[pIdx].y) < 12.0f) {
          if (rayPlaneHit(ro, rd, wp, axBasis[pIdx], ui.dragPlaneHit0)) {
            ui.gizmoDragging = true; ui.gizmoActiveKind = 7; ui.gizmoAxis = pIdx;
            ui.dragPlaneNormal = axBasis[pIdx];
            ui.dragStartPos = o->pos; ui.dragStartSize = o->size; ui.dragStartRot = o->rot; ui.dragWorldP0 = wp;
            if (io.KeyShift && state.arrayDupCount > 1) spawnArrayDupsIfNeeded(ui, state, o);
          }
          break;
        }
      }
    }
    if (!ui.gizmoDragging && state.gizmoMode == 1 && std::abs(std::hypot(io.MousePos.x - cx, io.MousePos.y - cy) - 28.0f) < 8.0f) {
      ui.gizmoDragging = true; ui.gizmoActiveKind = 8;
      ui.dragStartSize = o->size; ui.dragStartPos = o->pos; ui.dragStartRot = o->rot;
      ui.dragStartVal = o->instanceScale;
      ui.dragStartMouseX = io.MousePos.x; ui.dragStartMouseY = io.MousePos.y;
      if (o->type == SHAPE_GROUP) ui.dragGroupSnap = state.ops;
      if (io.KeyShift && state.arrayDupCount > 1) spawnArrayDupsIfNeeded(ui, state, o);
    }
    if (!ui.gizmoDragging && state.gizmoMode == 3 && std::hypot(io.MousePos.x - cx, io.MousePos.y - cy) < 18.0f) {
      ui.gizmoDragging = true; ui.gizmoActiveKind = 6;
      ui.dragStartPos = o->pos; ui.dragStartSize = o->size; ui.dragStartRot = o->rot;
      if (io.KeyShift && state.arrayDupCount > 1) spawnArrayDupsIfNeeded(ui, state, o);
    }
    if (!ui.gizmoDragging && (state.gizmoMode == 0 || state.gizmoMode == 1)) {
      for (int a = 0; a < 3; a++) {
        if (tipVis[a] && std::hypot(io.MousePos.x - tips[a].x, io.MousePos.y - tips[a].y) < 13.0f) {
          Vec3 ax = (state.gizmoMode == 0) ? axBasis[a] : Vec3{invR.m[a*3], invR.m[a*3+1], invR.m[a*3+2]};
          if (axisParam(wp, ax, ro, rd, ui.dragT0)) {
            ui.gizmoDragging = true; ui.gizmoActiveKind = (state.gizmoMode == 0) ? 1 : 3; ui.gizmoAxis = a;
            ui.dragAxisVec = ax; ui.dragStartPos = o->pos; ui.dragStartSize = o->size; ui.dragStartRot = o->rot;
            ui.dragWorldP0 = wp; ui.dragR0 = R;
            if (ui.gizmoActiveKind == 3 && o->type == SHAPE_GROUP) ui.dragGroupSnap = state.ops;
            if (io.KeyShift && state.arrayDupCount > 1) spawnArrayDupsIfNeeded(ui, state, o);
          }
          break;
        }
      }
    }
    if (!ui.gizmoDragging && state.gizmoMode == 2) {
      int bestA = -1; float bestD = 12.0f;
      for (int a = 0; a < 3; a++)
        for (const auto& pt : rings[a]) { float d = std::hypot(io.MousePos.x - pt.x, io.MousePos.y - pt.y); if (d < bestD) { bestD = d; bestA = a; } }
      if (bestA >= 0) {
        Vec3 h;
        if (rayPlaneHit(ro, rd, wp, axBasis[bestA], h)) {
          Vec3 uAx = axBasis[(bestA + 1) % 3], vAx = axBasis[(bestA + 2) % 3];
          Vec3 rel = h - wp;
          ui.gizmoDragging = true; ui.gizmoActiveKind = 5; ui.gizmoAxis = bestA; ui.dragAxisVec = axBasis[bestA];
          ui.dragAng0 = std::atan2(vDot(rel, vAx), vDot(rel, uAx));
          ui.dragStartPos = o->pos; ui.dragStartSize = o->size; ui.dragStartRot = o->rot;
          ui.dragR0 = R; ui.dragWorldP0 = wp;
          if (io.KeyShift && state.arrayDupCount > 1) spawnArrayDupsIfNeeded(ui, state, o);
        }
      }
    }
    if (!ui.gizmoDragging && state.gizmoMode == 0 && std::hypot(io.MousePos.x - cx, io.MousePos.y - cy) < 12.0f) {
      if (rayPlaneHit(ro, rd, wp, C.fw, ui.dragPlaneHit0)) {
        ui.gizmoDragging = true; ui.gizmoActiveKind = 2;
        ui.dragStartPos = o->pos; ui.dragStartSize = o->size; ui.dragStartRot = o->rot; ui.dragWorldP0 = wp;
        if (io.KeyShift && state.arrayDupCount > 1) spawnArrayDupsIfNeeded(ui, state, o);
      }
    }
  }

  if (ui.gizmoDragging) {
    o = state.selected();
    if (o && ImGui::IsMouseDown(0)) {
      Vec3 ro, rd;
      rayAtPixel(io.MousePos.x, io.MousePos.y, (float)winW, (float)winH, panelOffX, state.cam, state.G.fov, state.G.ortho, ro, rd);
      CamBasis C = getCameraBasis(state.cam);
      bool snap = io.KeyShift && ui.dupIds.empty();
      auto snapV = [&](float v) { return snap ? std::round(v / state.G.snapStep) * state.G.snapStep : v; };

      if (ui.gizmoActiveKind == 1) {
        float t1;
        if (axisParam(ui.dragWorldP0, ui.dragAxisVec, ro, rd, t1)) {
          Vec3 newWp = ui.dragWorldP0 + ui.dragAxisVec * (t1 - ui.dragT0);
          Vec3 np = worldPosToLocal(newWp, pPos, pRot);
          o->pos = {snapV(np.x), snapV(np.y), snapV(np.z)};
          updateArrayDups(ui, state, o); state.sceneDirty = state.renderDirty = true;
        }
      } else if (ui.gizmoActiveKind == 2) {
        Vec3 h;
        if (rayPlaneHit(ro, rd, ui.dragWorldP0, C.fw, h)) {
          Vec3 newWp = ui.dragWorldP0 + (h - ui.dragPlaneHit0);
          Vec3 np = worldPosToLocal(newWp, pPos, pRot);
          o->pos = {snapV(np.x), snapV(np.y), snapV(np.z)};
          updateArrayDups(ui, state, o); state.sceneDirty = state.renderDirty = true;
        }
      } else if (ui.gizmoActiveKind == 3) {
        float t1;
        if (axisParam(ui.dragWorldP0, ui.dragAxisVec, ro, rd, t1)) {
          if (o->type == SHAPE_GROUP && ui.dragGroupSnap.size() == state.ops.size()) {
            float fac = clampf(1.0f + (t1 - ui.dragT0), 0.10f, 5.0f);
            if (snap) fac = std::max(0.10f, std::round(fac / 0.1f) * 0.1f);
            Vec3 sv = {1.0f, 1.0f, 1.0f};
            sv[ui.gizmoAxis] = fac;
            applyGroupScaleFromSnapshot(state.ops, ui.dragGroupSnap, o->id, sv, state.scaleDistMode);
            static const char* AXN[3] = {"X", "Y", "Z"};
            char hb[64]; std::snprintf(hb, sizeof(hb), "Group Scale %s: %.2fx", AXN[ui.gizmoAxis], fac);
            ui.gizmoHudText = hb;
            state.sceneDirty = state.renderDirty = true;
          } else {
            if (state.scaleDistMode) o->pos = ui.dragStartPos * clampf(1.0f + (t1 - ui.dragT0), 0.1f, 4.0f);
            else o->size[ui.gizmoAxis] = clampf(snapV(ui.dragStartSize[ui.gizmoAxis] + (t1 - ui.dragT0)), 0.02f, 4.0f);
            updateArrayDups(ui, state, o); state.sceneDirty = state.renderDirty = true;
          }
        }
      } else if (ui.gizmoActiveKind == 4) {
        Vec3 h;
        if (rayPlaneHit(ro, rd, ui.dragWorldP0, C.fw, h)) {
          Vec3 ld = m3MulVec(ui.dragR0, h - ui.dragPlaneHit0);
          Vec3 np = ui.dragStartCp + ld;
          np = {snapV(np.x), snapV(np.y), (o->curve2D || o->type == SHAPE_POLYGON) ? 0.0f : snapV(np.z)};
          if (ui.gizmoAxis >= 0 && ui.gizmoAxis < 8) o->cp[ui.gizmoAxis] = np;
          state.sceneDirty = state.renderDirty = true;
        }
      } else if (ui.gizmoActiveKind == 5) {
        Vec3 h;
        if (rayPlaneHit(ro, rd, ui.dragWorldP0, ui.dragAxisVec, h)) {
          Vec3 uAx = axBasis[(ui.gizmoAxis + 1) % 3], vAx = axBasis[(ui.gizmoAxis + 2) % 3];
          Vec3 rel = h - ui.dragWorldP0;
          float da = std::atan2(vDot(rel, vAx), vDot(rel, uAx)) - ui.dragAng0;
          da = std::atan2(std::sin(da), std::cos(da));
          if (snap) { float radS = state.G.snapAngle * 3.14159265f / 180.0f; da = std::round(da / radS) * radS; }
          Mat3 newW2L = m3Mul(axRot(ui.gizmoAxis, da), ui.dragR0);
          o->rot = worldW2LToLocalEuler(newW2L, pRot);
          updateArrayDups(ui, state, o); state.sceneDirty = state.renderDirty = true;
        }
      } else if (ui.gizmoActiveKind == 6) {
        PickResult pk = pickRayCpu(state.ops, ro, rd, o->id, false);
        if (pk.hit) { o->pos = worldPosToLocal(pk.point, pPos, pRot); updateArrayDups(ui, state, o); state.sceneDirty = state.renderDirty = true; }
        else { Vec3 fh; if (rayPlaneHit(ro, rd, {0, -1.0f, 0}, {0, 1, 0}, fh)) { o->pos = worldPosToLocal(fh, pPos, pRot); updateArrayDups(ui, state, o); state.sceneDirty = state.renderDirty = true; } }
        char hb[64]; std::snprintf(hb, sizeof(hb), "Surface: %.2f, %.2f, %.2f", o->pos.x, o->pos.y, o->pos.z); ui.gizmoHudText = hb;
      } else if (ui.gizmoActiveKind == 7) {
        Vec3 h;
        if (rayPlaneHit(ro, rd, ui.dragWorldP0, ui.dragPlaneNormal, h)) {
          Vec3 newWp = ui.dragWorldP0 + (h - ui.dragPlaneHit0);
          Vec3 np = worldPosToLocal(newWp, pPos, pRot);
          o->pos = {snapV(np.x), snapV(np.y), snapV(np.z)};
          updateArrayDups(ui, state, o); state.sceneDirty = state.renderDirty = true;
          static const char* PL_N[3] = {"YZ", "XZ", "XY"};
          char hb[64]; std::snprintf(hb, sizeof(hb), "Plane %s: %.2f, %.2f, %.2f", PL_N[ui.gizmoAxis], o->pos.x, o->pos.y, o->pos.z);
          ui.gizmoHudText = hb;
        }
      } else if (ui.gizmoActiveKind == 8) {
        float fac = clampf(1.0f + (io.MousePos.x - ui.dragStartMouseX) * 0.008f, 0.10f, 5.0f);
        if (snap) fac = std::max(0.10f, std::round(fac / 0.1f) * 0.1f);
        if (o->type == SHAPE_GROUP && ui.dragGroupSnap.size() == state.ops.size()) {
          applyGroupScaleFromSnapshot(state.ops, ui.dragGroupSnap, o->id, {fac, fac, fac}, state.scaleDistMode);
          state.sceneDirty = state.renderDirty = true;
          char hb[64]; std::snprintf(hb, sizeof(hb), "Group Scale: %.2fx", fac); ui.gizmoHudText = hb;
        } else if (o->type == SHAPE_INSTANCE) {
          o->instanceScale = clampf(ui.dragStartVal * fac, 0.05f, 10.0f);
          state.sceneDirty = state.renderDirty = true;
          char hb[64]; std::snprintf(hb, sizeof(hb), "Instance Scale: %.2fx", o->instanceScale); ui.gizmoHudText = hb;
        } else {
          o->size = {clampf(ui.dragStartSize.x * fac, 0.02f, 4.0f),
                     clampf(ui.dragStartSize.y * fac, 0.02f, 4.0f),
                     clampf(ui.dragStartSize.z * fac, 0.02f, 4.0f)};
          updateArrayDups(ui, state, o); state.sceneDirty = state.renderDirty = true;
          char hb[64]; std::snprintf(hb, sizeof(hb), "Uniform Scale: %.2fx", fac); ui.gizmoHudText = hb;
        }
      } else if (ui.gizmoActiveKind == 9) {
        o->rnd = clampf(ui.dragStartVal + (io.MousePos.x - ui.dragStartMouseX) * 0.0025f, 0.0f, 0.5f);
        state.sceneDirty = state.renderDirty = true;
        char hb[64]; std::snprintf(hb, sizeof(hb), "Round / Bevel: %.3f", o->rnd); ui.gizmoHudText = hb;
      } else if (ui.gizmoActiveKind == 10) {
        o->k = clampf(ui.dragStartVal + (io.MousePos.x - ui.dragStartMouseX) * 0.003f, 0.0f, 0.8f);
        state.sceneDirty = state.renderDirty = true;
        char hb[64]; std::snprintf(hb, sizeof(hb), "Smooth Blend k: %.3f", o->k); ui.gizmoHudText = hb;
      }

      // Live numeric HUD badge next to cursor while dragging any gizmo
      if (ui.gizmoActiveKind == 1) {
        static const char* AXN[3] = {"X","Y","Z"};
        char hb[64]; std::snprintf(hb, sizeof(hb), "Move %s: %.2f", AXN[ui.gizmoAxis], o->pos[ui.gizmoAxis]); ui.gizmoHudText = hb;
      } else if (ui.gizmoActiveKind == 3 && o->type != SHAPE_GROUP) {
        static const char* AXN[3] = {"X","Y","Z"};
        char hb[64]; std::snprintf(hb, sizeof(hb), "Scale %s: %.2f", AXN[ui.gizmoAxis], o->size[ui.gizmoAxis]); ui.gizmoHudText = hb;
      } else if (ui.gizmoActiveKind == 5) {
        static const char* AXN[3] = {"X","Y","Z"};
        char hb[64]; std::snprintf(hb, sizeof(hb), "Rotate %s: %.1f deg", AXN[ui.gizmoAxis], o->rot[ui.gizmoAxis]); ui.gizmoHudText = hb;
      }
      if (!ui.gizmoHudText.empty()) {
        ImDrawList* fg = ImGui::GetForegroundDrawList();
        ImVec2 hp(io.MousePos.x + 16.0f, io.MousePos.y - 26.0f);
        ImVec2 ts = ImGui::CalcTextSize(ui.gizmoHudText.c_str());
        fg->AddRectFilled(ImVec2(hp.x - 6, hp.y - 4), ImVec2(hp.x + ts.x + 6, hp.y + ts.y + 4), IM_COL32(18, 22, 30, 235), 5.0f);
        fg->AddRect(ImVec2(hp.x - 6, hp.y - 4), ImVec2(hp.x + ts.x + 6, hp.y + ts.y + 4), IM_COL32(232, 156, 74, 220), 5.0f);
        fg->AddText(hp, IM_COL32(248, 210, 120, 255), ui.gizmoHudText.c_str());
      }
    } else {
      ui.gizmoDragging = false; ui.dupIds.clear(); ui.dragGroupSnap.clear(); ui.gizmoHudText.clear(); state.commitUndo();
    }
  }
}

void drawRayFieldUI(UiContext& ui, SceneState& state, ComputeRenderer& renderer, TextureBank& texBank, int winW, int winH, float panelOffX, float fps) {
  ImVec2 disp = ImGui::GetIO().DisplaySize;
  float topH = ImGui::GetFrameHeight() + 6.0f;
  float statusH = ImGui::GetFrameHeight() + 12.0f;

  // 4-Column MagicaCSG Docked Dimensions (dynamically resizable + DPI-resilient!)
  const float minSideW = 130.0f * ui.uiScale;
  const float maxTotalSide = std::max(0.0f, disp.x - 280.0f * ui.uiScale);
  float reqSide = ui.sceneW + ui.strokeW + ui.gizmoW + ui.matterW;
  float fitK = (ui.showInspector && reqSide > maxTotalSide && reqSide > 1.0f) ? (maxTotalSide / reqSide) : 1.0f;
  const float sceneW  = ui.showInspector ? std::max(minSideW * 0.85f, ui.sceneW  * fitK) : 0.0f;
  const float strokeW = ui.showInspector ? std::max(minSideW, ui.strokeW * fitK) : 0.0f;
  const float gizmoW  = ui.showInspector ? std::max(minSideW, ui.gizmoW  * fitK) : 0.0f;
  const float matterW = ui.showInspector ? std::max(minSideW, ui.matterW * fitK) : 0.0f;
  const float leftW   = sceneW + strokeW;
  const float rightW  = gizmoW + matterW;
  const float panelH  = disp.y - topH;
  const float vpX     = leftW;
  const float vpW     = std::max(120.0f, disp.x - leftW - rightW);

  // ---- Interactive Vertical Panel Splitters ----
  if (ui.showInspector) {
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* fg = ImGui::GetForegroundDrawList();
    float splitX[4] = { sceneW, leftW, disp.x - rightW, disp.x - matterW };
    bool anyHover = false;

    for (int s = 0; s < 4; s++) {
      bool hov = (io.MousePos.y >= topH && io.MousePos.y <= disp.y &&
                  std::abs(io.MousePos.x - splitX[s]) <= 4.5f);
      if (hov) anyHover = true;
      if (ui.activeSplitter < 0 && hov && ImGui::IsMouseClicked(0)) {
        ui.activeSplitter = s;
      }
      if (ui.activeSplitter == s || hov) {
        fg->AddLine(ImVec2(splitX[s], topH), ImVec2(splitX[s], disp.y),
          ui.activeSplitter == s ? IM_COL32(245, 175, 85, 255) : IM_COL32(229, 154, 74, 190), 2.5f);
      }
    }
    if (anyHover || ui.activeSplitter >= 0) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    }
    if (ui.activeSplitter >= 0) {
      if (ImGui::IsMouseDown(0)) {
        float mx = io.MousePos.x;
        float minVp = 240.0f;
        if (ui.activeSplitter == 0) {
          float maxS = std::max(130.0f, disp.x - rightW - minVp - ui.strokeW);
          ui.sceneW = clampf(mx, 130.0f, std::min(340.0f, maxS));
        } else if (ui.activeSplitter == 1) {
          float maxSt = std::max(165.0f, disp.x - rightW - minVp - ui.sceneW);
          ui.strokeW = clampf(mx - ui.sceneW, 165.0f, std::min(340.0f, maxSt));
        } else if (ui.activeSplitter == 2) {
          float maxG = std::max(165.0f, disp.x - leftW - minVp - ui.matterW);
          ui.gizmoW = clampf((disp.x - ui.matterW) - mx, 165.0f, std::min(340.0f, maxG));
        } else if (ui.activeSplitter == 3) {
          float maxM = std::max(165.0f, disp.x - leftW - minVp - ui.gizmoW);
          ui.matterW = clampf(disp.x - mx, 165.0f, std::min(360.0f, maxM));
        }
        state.renderDirty = true;
      } else {
        ui.activeSplitter = -1;
      }
    }
  }

  {
    std::string doneGlb, doneErr;
    bool wasSetup = false;
    if (ui.aiWorker.pollCompletion(doneGlb, doneErr, &wasSetup)) {
      if (!doneErr.empty()) {
        state.statusMsg = doneErr;
        ui.aiWorker.detectEnvironment(ui.exeDir);
      } else if (wasSetup) {
        ui.aiWorker.detectEnvironment(ui.exeDir);
        ui.aiDeviceIdx = ui.aiWorker.env().cudaAvailable ? 0 : 1;
        state.statusMsg = ui.aiWorker.env().depsReady
          ? "Local AI Worker installed and ready!"
          : ("Setup finished, check environment: " + ui.aiWorker.env().missingDepsNote);
      } else if (!doneGlb.empty()) {
        ui.aiWorker.detectEnvironment(ui.exeDir);
        importExternalMeshAction(state, renderer, doneGlb, "Imported AI 3D draft.");
      }
    }
  }

  {
    std::string doneJson, doneErr;
    bool wasSetup = false;
    if (ui.sdfAi.pollCompletion(doneJson, doneErr, &wasSetup)) {
      if (!doneErr.empty()) {
        state.statusMsg = doneErr;
      } else if (wasSetup) {
        ui.sdfAi.detectEnvironment(ui.exeDir, ui.sdfOllamaUrl);
        state.statusMsg = ui.sdfAi.env().ggufReady
          ? ("Small GGUF model ready: " + ui.sdfAi.env().ggufModelName)
          : ("Setup finished: " + ui.sdfAi.env().ggufNote);
      } else if (!doneJson.empty()) {
        std::string gName, impErr;
        int count = 0;
        if (importGeneratedSdfJson(doneJson, state, ui.sdfPendingReplace, gName, count, impErr)) {
          char toast[160];
          std::snprintf(toast, sizeof(toast), "Generated SDF: %s (%d strokes)", gName.c_str(), count);
          state.statusMsg = toast;
        } else {
          state.statusMsg = impErr;
        }
      }
      ui.sdfPendingReplace = false;
    }
  }

  if (ui.triggerNewProject) { ui.triggerNewProject = false; requestSceneTransition(ui, state, texBank, 1, "", &renderer); }
  if (ui.triggerOpenProject) { ui.triggerOpenProject = false; requestSceneTransition(ui, state, texBank, 2, "", &renderer); }
  if (ui.triggerSaveProject) { ui.triggerSaveProject = false; performProjectSave(ui, state, texBank, false); }
  if (ui.triggerSaveProjectAs) { ui.triggerSaveProjectAs = false; performProjectSave(ui, state, texBank, true); }

  // ---- Top Menu Bar ----
  if (ImGui::BeginMainMenuBar()) {
    topH = ImGui::GetWindowHeight();
    auto modeBtn = [&](const char* lbl, bool active, bool setModel) {
      if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.90f, 0.60f, 0.29f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.08f, 0.08f, 0.08f, 1.0f));
      }
      if (ImGui::SmallButton(lbl)) { state.G.modelMode = setModel; state.renderDirty = true; }
      if (active) ImGui::PopStyleColor(2);
    };
    modeBtn("Model", state.G.modelMode, true);
    ImGui::SameLine(0, 3);
    modeBtn("Render", !state.G.modelMode, false);
    ImGui::SameLine(0, 12);

    if (ImGui::BeginMenu("File")) {
      if (ImGui::MenuItem("New Project", "Ctrl+N")) requestSceneTransition(ui, state, texBank, 1, "", &renderer);
      if (ImGui::MenuItem("Open Project...", "Ctrl+O")) requestSceneTransition(ui, state, texBank, 2, "", &renderer);
      if (ImGui::MenuItem("Save Project", "Ctrl+S")) performProjectSave(ui, state, texBank, false);
      if (ImGui::MenuItem("Save Project As...", "Ctrl+Shift+S")) performProjectSave(ui, state, texBank, true);
      if (ImGui::BeginMenu("Recent Files", !ui.recentFiles.empty())) {
        for (const auto& rf : ui.recentFiles) {
          if (ImGui::MenuItem(rf.c_str())) requestSceneTransition(ui, state, texBank, 4, rf, &renderer);
        }
        ImGui::EndMenu();
      }
      ImGui::Separator();
      if (ImGui::BeginMenu("New Preset")) {
        if (ImGui::MenuItem("Tokamak Fusion Core")) requestSceneTransition(ui, state, texBank, 5, "", &renderer);
        if (ImGui::MenuItem("Sculpted Bug Character")) requestSceneTransition(ui, state, texBank, 6, "", &renderer);
        if (ImGui::MenuItem("CSG Cube")) requestSceneTransition(ui, state, texBank, 7, "", &renderer);
        if (ImGui::MenuItem("Studio Glass & Neon")) requestSceneTransition(ui, state, texBank, 8, "", &renderer);
        if (ImGui::MenuItem("Architectural Arch")) requestSceneTransition(ui, state, texBank, 9, "", &renderer);
        ImGui::EndMenu();
      }
      ImGui::Separator();
      if (ImGui::MenuItem("Add 3D Text Shape")) addTextShape(state, texBank);
      if (ImGui::MenuItem("Import Mesh (.blend, .glb, .obj)...")) {
        std::string p = openLoadDialog("3D Mesh (*.blend;*.glb;*.obj;*.gltf)\0*.blend;*.glb;*.obj;*.gltf\0All Files (*.*)\0*.*\0");
        if (!p.empty()) importExternalMeshAction(state, renderer, p);
      }
      if (ImGui::MenuItem("Import Transparent PNG (Extrude 3D)...")) importPngShape(state, texBank);
      if (ImGui::MenuItem("Apply Graphic / Texture to Selected...")) applyDecalToSelected(state, texBank, state.selected());
      ImGui::Separator();
      if (ImGui::MenuItem("Save Render PNG...")) {
        std::string p = openSaveDialog("PNG Image (*.png)\0*.png\0", "png", "blendray_render.png");
        if (!p.empty()) state.statusMsg = renderer.savePng(p, state.G.denoiser && !state.G.modelMode) ? ("Saved " + p) : "PNG save failed.";
      }
      if (ImGui::MenuItem("Export GLB...")) doExportMesh(state, texBank, 2);
      if (ImGui::MenuItem("Export OBJ...")) doExportMesh(state, texBank, 0);
      if (ImGui::MenuItem("Export STL...")) doExportMesh(state, texBank, 1);
      ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
      if (ImGui::MenuItem("Undo", "Ctrl+Z", false, state.canUndo())) { if (state.undo()) { state.projectDirty = true; ui.autosaveDirty = true; } }
      if (ImGui::MenuItem("Redo", "Ctrl+Y", false, state.canRedo())) { if (state.redo()) { state.projectDirty = true; ui.autosaveDirty = true; } }
      if (ImGui::MenuItem("Rename Selected", "F2", false, state.selected() != nullptr || state.selectedMesh() != nullptr)) {
        if (Shape* s = state.selected()) beginInlineRename(ui, s->id, s->name, false);
        else if (ImportedMesh* m = state.selectedMesh()) beginInlineRename(ui, m->id, m->name, true);
      }
      ImGui::Separator();
      if (ImGui::MenuItem("Add Group")) addNewShape(state, SHAPE_GROUP);
      char addSchemLbl[64];
      std::snprintf(addSchemLbl, sizeof(addSchemLbl), "Add Object Schematic (%d)###menu_add_schem", totalSchematicCount());
      if (ImGui::BeginMenu(addSchemLbl)) {
        int totSchem = totalSchematicCount();
        for (int c = 0; c < SCHEMATIC_CAT_COUNT; c++) {
          if (ImGui::BeginMenu(SCHEMATIC_CATEGORIES[c])) {
            for (int i = 0; i < totSchem; i++) {
              if (schematicCatIdx(i) == c) {
                char itemLbl[96];
                std::snprintf(itemLbl, sizeof(itemLbl), "%s##schem_menu_%d", schematicName(i), i);
                if (ImGui::MenuItem(itemLbl)) {
                  spawnSchematic(state, i);
                }
              }
            }
            ImGui::EndMenu();
          }
        }
        ImGui::EndMenu();
      }
      if (ImGui::MenuItem("Clear Scene")) { state.ops.clear(); state.selId = -1; state.commitUndo(); state.sceneDirty = state.renderDirty = true; }
      ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
      if (ImGui::MenuItem("Toggle Studio Panels", "Tab", ui.showInspector)) { ui.showInspector = !ui.showInspector; state.renderDirty = true; }
      if (ImGui::MenuItem("Scene Editor", nullptr, ui.showSceneEditor)) { ui.showSceneEditor = !ui.showSceneEditor; }
      if (ImGui::MenuItem("History Window", nullptr, ui.showHistoryWindow)) { ui.showHistoryWindow = !ui.showHistoryWindow; }
      if (ImGui::MenuItem("Toggle Ortho / Persp", "O", state.G.ortho)) { state.G.ortho = !state.G.ortho; state.renderDirty = true; }
      if (ImGui::MenuItem("Settings...")) ui.showSettings = true;
      if (ImGui::MenuItem("Switch Dark / Light Theme")) { state.G.darkTheme = !state.G.darkTheme; applyRayFieldTheme(state.G.darkTheme); }
      ImGui::EndMenu();
    }

    // Center brand title & Right quick icons (fully computed from ImGuiStyle + CalcTextSize; never clips at any DPI/resolution!)
    const ImGuiStyle& st = ImGui::GetStyle();
    float iconPx = std::round(15.0f * ui.uiScale);
    float logoPx = std::round(18.0f * ui.uiScale);
    float iconBtnW = texBank.iconTex() ? (iconPx + st.FramePadding.x * 2.0f) : (iconPx + 8.0f);
    float setBtnW = ImGui::CalcTextSize("Settings").x + st.FramePadding.x * 2.0f;
    float expBtnW = ImGui::CalcTextSize("Export").x + st.FramePadding.x * 2.0f;
    float rightGroupW = iconBtnW * 2.0f + 3.0f + 6.0f + setBtnW + 4.0f + expBtnW + st.WindowPadding.x + 6.0f;

    if (ui.fontBold) ImGui::PushFont(ui.fontBold);
    float brandTextW = ImGui::CalcTextSize("BLENDRAY").x;
    if (ui.fontBold) ImGui::PopFont();
    float brandTotalW = (texBank.logoTex() ? (logoPx + 6.0f) : 0.0f) + brandTextW;

    float leftEndX = ImGui::GetCursorPosX();
    float maxBrandStart = disp.x - rightGroupW - brandTotalW - 10.0f;
    float cx = std::min(std::max(leftEndX + 8.0f, (disp.x - brandTotalW) * 0.5f), maxBrandStart);
    if (cx > leftEndX) {
      ImGui::SetCursorPosX(cx);
      if (texBank.logoTex()) {
        ImGui::Image((ImTextureID)(intptr_t)texBank.logoTex(), ImVec2(logoPx, logoPx));
        ImGui::SameLine(0, 6);
      }
      if (ui.fontBold) ImGui::PushFont(ui.fontBold);
      ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.30f, 1.0f), "BLENDRAY");
      if (ui.fontBold) ImGui::PopFont();
      ui.lastBrandMaxX = ImGui::GetItemRectMax().x;
    } else {
      ui.lastBrandMaxX = leftEndX;
    }

    float rx = std::max(ImGui::GetCursorPosX() + 8.0f, disp.x - rightGroupW);
    ui.lastRightGroupMinX = rx;
    ImGui::SetCursorPosX(rx);
    if (iconButton(texBank, "##t_undo", 30, iconPx, false, "Undo (Ctrl+Z)")) { if (state.undo()) { state.projectDirty = true; ui.autosaveDirty = true; } }
    ImGui::SameLine(0, 3);
    if (iconButton(texBank, "##t_redo", 31, iconPx, false, "Redo (Ctrl+Y)")) { if (state.redo()) { state.projectDirty = true; ui.autosaveDirty = true; } }
    ImGui::SameLine(0, 6);
    if (ImGui::SmallButton("Settings")) ui.showSettings = true;
    ImGui::SameLine(0, 4);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.90f, 0.60f, 0.29f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.08f, 0.08f, 0.08f, 1.0f));
    if (ImGui::SmallButton("Export")) doExportMesh(state, texBank, 2);
    ui.lastExportMaxX = ImGui::GetItemRectMax().x;
    ImGui::PopStyleColor(2);
    ImGui::EndMainMenuBar();
  }

  ImGuiWindowFlags colFlags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar;

  if (ui.showInspector) {
    // =========================================================================
    // COLUMN 1 (LEFT): SCENE PANEL (Objects/Groups + Numbered Stroke Stack)
    // =========================================================================
    ImGui::SetNextWindowPos(ImVec2(0, topH), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(sceneW, panelH), ImGuiCond_Always);
    ImGui::Begin("##SceneCol", nullptr, colFlags);
    panelHeader(ui, "SCENE");

    // Groups section
    ImGui::TextDisabled("Objects / Groups");
    ImGui::SameLine(sceneW - 88.0f * ui.uiScale);
    if (ImGui::SmallButton("Editor")) ui.showSceneEditor = !ui.showSceneEditor;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open Scene Editor (Hierarchy, Instancing, Drag-Reparent)");
    ImGui::SameLine(0, 4);
    if (iconButton(texBank, "##addgrp", 8, 14, false, "New Group")) addNewShape(state, SHAPE_GROUP);
    ImGui::BeginChild("##grps", ImVec2(0, 82.0f * ui.uiScale), true);
    for (int i = 0; i < (int)state.ops.size(); i++) {
      if (state.ops[i].type != SHAPE_GROUP) continue;
      Shape& g = state.ops[i];
      bool isSel = (g.id == state.selId);
      ImGui::PushID(g.id);
      drawMiniIcon(texBank, 8, 14, ImVec4(0.92f, 0.65f, 0.32f, 1.0f));
      ImGui::SameLine(0, 4);
      if (!ui.renameTargetIsMesh && ui.renameTargetId == g.id) {
        ImGui::SetNextItemWidth(-1);
        if (ui.renameFocusPending) { ImGui::SetKeyboardFocusHere(); ui.renameFocusPending = false; }
        bool enter = ImGui::InputText("##ren_grp", ui.renameBuf, sizeof(ui.renameBuf),
                                      ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
          ui.renameTargetId = -1;
        } else if (enter || (!ImGui::IsItemActive() && ImGui::IsItemDeactivated())) {
          commitInlineRename(ui, state);
        }
      } else {
        if (ImGui::Selectable(g.name.c_str(), isSel, ImGuiSelectableFlags_AllowDoubleClick)) {
          state.selId = g.id; state.selMeshId = -1;
          if (ImGui::IsMouseDoubleClicked(0)) beginInlineRename(ui, g.id, g.name, false);
        }
        if (ImGui::BeginPopupContextItem("##grp_ctx")) {
          drawShapeContextItems(ui, state, texBank, i);
          ImGui::EndPopup();
          ImGui::PopID();
          break;
        }
      }
      ImGui::PopID();
    }
    ImGui::EndChild();

    // Strokes section (000, 001, ... with Eye + mini primitive icon + [sub]/[int]/[pnt])
    const float histReserveH = 175.0f * ui.uiScale;
    const float meshReserveH = state.importedMeshes.empty() ? 0.0f : 115.0f * ui.uiScale;
    ImGui::TextDisabled("Strokes (%d)", (int)state.ops.size());
    ImGui::BeginChild("##strokes", ImVec2(0, -(histReserveH + meshReserveH)), true);
    for (int i = 0; i < (int)state.ops.size(); i++) {
      Shape& s = state.ops[i];
      ImGui::PushID(s.id);
      if (s.parentId >= 0) ImGui::Indent(10.0f);
      if (iconButton(texBank, "##vis", 14, 13, s.vis, "Toggle Visibility")) {
        s.vis = !s.vis; state.commitUndo(); state.sceneDirty = state.renderDirty = true;
      }
      ImGui::SameLine(0, 4);
      drawMiniIcon(texBank, shapeToIcon(s.type), 14, ImVec4(s.col.x * 0.7f + 0.3f, s.col.y * 0.7f + 0.3f, s.col.z * 0.7f + 0.3f, 1.0f));
      ImGui::SameLine(0, 4);
      if (!ui.renameTargetIsMesh && ui.renameTargetId == s.id) {
        ImGui::SetNextItemWidth(-1);
        if (ui.renameFocusPending) { ImGui::SetKeyboardFocusHere(); ui.renameFocusPending = false; }
        bool enter = ImGui::InputText("##ren_stk", ui.renameBuf, sizeof(ui.renameBuf),
                                      ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
          ui.renameTargetId = -1;
        } else if (enter || (!ImGui::IsItemActive() && ImGui::IsItemDeactivated())) {
          commitInlineRename(ui, state);
        }
      } else {
        char lbl[96];
        const char* tag = (s.type == SHAPE_GROUP) ? "" : (s.type == SHAPE_INSTANCE ? "[INST]" : CSG_SHORT[s.op]);
        std::snprintf(lbl, sizeof(lbl), "%03d %s %s", i, s.name.c_str(), tag);
        if (ImGui::Selectable(lbl, s.id == state.selId, ImGuiSelectableFlags_AllowDoubleClick)) {
          state.selId = s.id; state.selMeshId = -1;
          if (ImGui::IsMouseDoubleClicked(0)) beginInlineRename(ui, s.id, s.name, false);
        }
        if (ImGui::BeginPopupContextItem("##row_ctx")) {
          drawShapeContextItems(ui, state, texBank, i);
          ImGui::EndPopup();
          if (s.parentId >= 0) ImGui::Unindent(10.0f);
          ImGui::PopID();
          break;
        }
      }
      if (s.parentId >= 0) ImGui::Unindent(10.0f);
      ImGui::PopID();
    }
    ImGui::EndChild();

    if (!state.importedMeshes.empty()) {
      ImGui::TextDisabled("Imported Meshes (%d)", (int)state.importedMeshes.size());
      ImGui::BeginChild("##imported_meshes", ImVec2(0, -histReserveH), true);
      int deleteIdx = -1;
      for (int i = 0; i < (int)state.importedMeshes.size(); i++) {
        ImportedMesh& m = state.importedMeshes[i];
        ImGui::PushID(m.id);
        if (iconButton(texBank, "##mvis", 14, 13, m.vis, "Toggle Visibility")) {
          m.vis = !m.vis;
          renderer.resetAccum();
          state.renderDirty = true;
          state.projectDirty = true;
        }
        ImGui::SameLine(0, 4);
        if (ImGui::SmallButton(m.referenceTint ? "Ref*" : "Ref")) {
          m.referenceTint = !m.referenceTint;
          renderer.resetAccum();
          state.renderDirty = true;
          state.projectDirty = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Reference Tint (translucent overlay)");
        ImGui::SameLine(0, 4);
        if (ImGui::SmallButton("X")) {
          deleteIdx = i;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Remove Imported Mesh");
        ImGui::SameLine(0, 4);
        if (ui.renameTargetIsMesh && ui.renameTargetId == m.id) {
          ImGui::SetNextItemWidth(-1);
          if (ui.renameFocusPending) { ImGui::SetKeyboardFocusHere(); ui.renameFocusPending = false; }
          bool enter = ImGui::InputText("##ren_mesh", ui.renameBuf, sizeof(ui.renameBuf),
                                        ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
          if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            ui.renameTargetId = -1;
          } else if (enter || (!ImGui::IsItemActive() && ImGui::IsItemDeactivated())) {
            commitInlineRename(ui, state);
          }
        } else {
          std::string mlbl = m.missingAsset ? (m.name + " [MISSING]") : m.name;
          if (m.missingAsset) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.35f, 0.35f, 1.0f));
          if (ImGui::Selectable(mlbl.c_str(), m.id == state.selMeshId, ImGuiSelectableFlags_AllowDoubleClick)) {
            state.selMeshId = m.id;
            state.selId = -1;
            if (ImGui::IsMouseDoubleClicked(0)) beginInlineRename(ui, m.id, m.name, true);
          }
          if (m.missingAsset) ImGui::PopStyleColor();
        }
        ImGui::PopID();
      }
      if (deleteIdx >= 0) {
        int delId = state.importedMeshes[deleteIdx].id;
        renderer.releaseMeshGpu(state.importedMeshes[deleteIdx]);
        state.importedMeshes.erase(state.importedMeshes.begin() + deleteIdx);
        if (state.selMeshId == delId) {
          state.selMeshId = state.importedMeshes.empty() ? -1 : state.importedMeshes.back().id;
        }
        renderer.resetAccum();
        state.renderDirty = true;
        state.projectDirty = true;
      }
      ImGui::EndChild();
    }

    // Docked History Panel at bottom of Scene column
    ImGui::Separator();
    ImGui::TextColored(ImVec4(0.92f, 0.68f, 0.34f, 1.0f), "History");
    ImGui::SameLine(sceneW - 58.0f);
    if (ImGui::SmallButton("Popout")) ui.showHistoryWindow = !ui.showHistoryWindow;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open / Close Floating History Window");
    drawHistoryList(ui, state, 0.0f);
    ImGui::End();

    // =========================================================================
    // COLUMN 2 (LEFT-2): STROKE PANEL (4x2 Primitives, 4 CSG, Mirror, Sliders)
    // =========================================================================
    ImGui::SetNextWindowPos(ImVec2(sceneW, topH), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(strokeW, panelH), ImGuiCond_Always);
    ImGui::Begin("##StrokeCol", nullptr, colFlags);
    panelHeader(ui, "STROKE");

    // 4x2 Primitive Icon Grid (click or drag & drop to 3D viewport!)
    static const int PRIM_GRID[8] = {
      SHAPE_SPHERE, SHAPE_BOX, SHAPE_TORUS, SHAPE_CYLINDER,
      SHAPE_CAPSULE, SHAPE_CONE, SHAPE_TRAPEZOID, SHAPE_CURVE
    };
    const float btnSz = 30.0f;
    for (int i = 0; i < 8; i++) {
      int t = PRIM_GRID[i];
      char id[24]; std::snprintf(id, sizeof(id), "##p%d", t);
      std::string tip = std::string("Add ") + SHAPE_NAMES[t] + " (or drag into scene)";
      bool active = (state.selected() && state.selected()->type == t);
      if (iconButton(texBank, id, shapeToIcon(t), btnSz, active, tip.c_str())) addNewShape(state, t);
      if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0, 4.0f)) ui.draggingStrokeType = t;
      if ((i % 4) != 3) ImGui::SameLine(0, 4);
    }
    if (iconButton(texBank, "##p_grp", 8, btnSz, false, "Add Group")) addNewShape(state, SHAPE_GROUP);
    ImGui::SameLine(0, 4);
    if (iconButton(texBank, "##p_img", 9, btnSz, false, "Import Transparent PNG (Extrude 3D)")) importPngShape(state, texBank);
    ImGui::SameLine(0, 4);
    {
      bool txtAct = (state.selected() && state.selected()->type == SHAPE_TEXT);
      if (txtAct) ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.92f, 0.62f, 0.30f, 1.0f));
      if (ui.fontBold) ImGui::PushFont(ui.fontBold);
      if (ImGui::Button("T##p_txt", ImVec2(btnSz + 8.0f, btnSz + 6.0f))) addTextShape(state, texBank);
      if (ui.fontBold) ImGui::PopFont();
      if (txtAct) ImGui::PopStyleColor();
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("Add 3D Text Shape (with selectable fonts)");
    }
    ImGui::SameLine(0, 4);
    {
      bool polyAct = (state.selected() && state.selected()->type == SHAPE_POLYGON);
      if (polyAct) ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.32f, 0.77f, 0.72f, 1.0f));
      if (ImGui::Button("Poly##p_poly", ImVec2(btnSz + 14.0f, btnSz + 6.0f))) addNewShape(state, SHAPE_POLYGON);
      if (polyAct) ImGui::PopStyleColor();
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("Add Variable-Fillet Polygon / Polyline (per-vertex rounding)");
    }

    // Advanced SDF Primitives & Importers: Helix, Sweep, Glyphs, SVG, Mesh SDF
    if (ImGui::SmallButton("Helix##p_hlx")) addNewShape(state, SHAPE_HELIX);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Add 3D Helix / Spring / Coil SDF");
    ImGui::SameLine(0, 3);
    if (ImGui::SmallButton("Sweep##p_swp")) addNewShape(state, SHAPE_SWEEP);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Add 3D Profile Sweep SDF (Box/Star/Pipe/Ribbon along spline)");
    ImGui::SameLine(0, 3);
    if (ImGui::SmallButton("Glyphs##p_glp")) ImGui::OpenPopup("##glyph_picker");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Add 3D Extruded Vector Glyph SDF (16 icons)");
    ImGui::SameLine(0, 3);
    if (ImGui::SmallButton("SVG##p_svg")) importSvgShape(state, texBank);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Import .svg Vector File -> 3D Extruded SVG SDF");
    if (ImGui::SmallButton("Mesh SDF (.blend/.obj/.glb)##p_msdf")) importMeshSdfShape(state, texBank);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Bake any 3D Mesh into a Volumetric 128^3 SDF (boolean & smooth-blend!)");

    if (ImGui::BeginPopup("##glyph_picker")) {
      ImGui::TextColored(ImVec4(0.95f, 0.72f, 0.36f, 1.0f), "Select 3D Glyph SDF");
      ImGui::Separator();
      for (int gi = 0; gi < GLYPH_PRESET_COUNT; gi++) {
        if (ImGui::Button(GLYPH_NAMES[gi], ImVec2(82.0f * ui.uiScale, 0))) {
          addGlyphShape(state, texBank, gi);
          ImGui::CloseCurrentPopup();
        }
        if ((gi % 4) != 3) ImGui::SameLine(0, 4);
      }
      ImGui::EndPopup();
    }

    int totSchem = totalSchematicCount();
    char schemHdr[64];
    std::snprintf(schemHdr, sizeof(schemHdr), "Object Schematics (%d)###obj_schematics", totSchem);
    if (ImGui::CollapsingHeader(schemHdr)) {
      static int schemCat = 0; // 0 = All, 1..10 = categories
      static char schemSearch[64] = "";
      int catCounts[SCHEMATIC_CAT_COUNT] = {};
      for (int i = 0; i < totSchem; i++) {
        int c = schematicCatIdx(i);
        if (c >= 0 && c < SCHEMATIC_CAT_COUNT) catCounts[c]++;
      }
      char catLabels[SCHEMATIC_CAT_COUNT + 1][48];
      const char* catPtrs[SCHEMATIC_CAT_COUNT + 1];
      std::snprintf(catLabels[0], sizeof(catLabels[0]), "All (%d)", totSchem);
      catPtrs[0] = catLabels[0];
      for (int c = 0; c < SCHEMATIC_CAT_COUNT; c++) {
        std::snprintf(catLabels[c + 1], sizeof(catLabels[c + 1]), "%s (%d)", SCHEMATIC_CATEGORIES[c], catCounts[c]);
        catPtrs[c + 1] = catLabels[c + 1];
      }
      ImGui::SetNextItemWidth(-1);
      ImGui::InputTextWithHint("##schem_flt", "Search objects...", schemSearch, sizeof(schemSearch));
      ImGui::SetNextItemWidth(-1);
      ImGui::Combo("##schem_cat", &schemCat, catPtrs, SCHEMATIC_CAT_COUNT + 1);

      auto matchesFilter = [&](int idx) -> bool {
        int cIdx = schematicCatIdx(idx);
        if (schemCat > 0 && cIdx != (schemCat - 1)) return false;
        if (schemSearch[0] == '\0') return true;
        std::string nm = schematicName(idx);
        std::string cat = SCHEMATIC_CATEGORIES[cIdx];
        std::string q = schemSearch;
        for (auto& ch : nm) ch = (char)std::tolower((unsigned char)ch);
        for (auto& ch : cat) ch = (char)std::tolower((unsigned char)ch);
        for (auto& ch : q) ch = (char)std::tolower((unsigned char)ch);
        return nm.find(q) != std::string::npos || cat.find(q) != std::string::npos;
      };

      ImGui::BeginChild("##schem_grid", ImVec2(0, 220), true);
      ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, 5.0f));
      ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.5f, 0.5f));
      float bw = (ImGui::GetContentRegionAvail().x - 5.0f) * 0.5f;
      float bh = ImGui::GetFrameHeight();
      int colIdx = 0;
      for (int i = 0; i < totSchem; i++) {
        if (!matchesFilter(i)) continue;
        const char* sNm = schematicName(i);
        char btnLbl[96];
        std::snprintf(btnLbl, sizeof(btnLbl), "%s##schem_b_%d", sNm, i);
        if (ImGui::Button(btnLbl, ImVec2(bw, bh))) {
          spawnSchematic(state, i);
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s (%s)", sNm, SCHEMATIC_CATEGORIES[schematicCatIdx(i)]);
        if ((colIdx % 2) == 0) ImGui::SameLine(0, 5.0f);
        colIdx++;
      }
      ImGui::PopStyleVar(2);
      if (colIdx == 0) ImGui::TextDisabled("No matching objects.");
      ImGui::EndChild();
    }

    ImGui::Spacing();
    // 4 CSG Operation Icons
    Shape* o = state.selected();
    for (int op = 0; op < 4; op++) {
      char id[24]; std::snprintf(id, sizeof(id), "##op%d", op);
      bool on = (o && o->op == op);
      if (iconButton(texBank, id, 10 + op, btnSz, on, CSG_NAMES[op]) && o) {
        o->op = op; state.commitUndo(); state.sceneDirty = state.renderDirty = true;
      }
      if (op < 3) ImGui::SameLine(0, 4);
    }

    ImGui::Separator();
    if (o) {
      bool chg = false;
      // Compact Mirror X Y Z matrix
      drawMiniIcon(texBank, 20, 16, ImVec4(0.8f,0.85f,0.9f,1));
      ImGui::SameLine(0, 6);
      chg |= ImGui::Checkbox("X##mx", &o->mirror[0]); ImGui::SameLine(0, 4);
      chg |= ImGui::Checkbox("Y##my", &o->mirror[1]); ImGui::SameLine(0, 4);
      chg |= ImGui::Checkbox("Z##mz", &o->mirror[2]);

      // Array repeat
      drawMiniIcon(texBank, 21, 16, ImVec4(0.8f,0.85f,0.9f,1));
      ImGui::SameLine(0, 6);
      ImGui::SetNextItemWidth(-1);
      chg |= ImGui::Combo("##arr", &o->arrayMode, ARRAY_NAMES, 3);
      if (o->arrayMode > 0) chg |= ImGui::SliderInt("Count", &o->arrayCount, 2, 12);
      if (o->arrayMode == 1) chg |= ImGui::SliderFloat("Space", &o->arraySpacing, 0.2f, 4.0f);

      ImGui::Separator();
      // Shape-specific MagicaCSG sliders
      if (o->type == SHAPE_SPHERE) chg |= ImGui::SliderFloat("Power", &o->spherePower, 0.5f, 8.0f);
      if (o->type == SHAPE_TRAPEZOID) {
        chg |= ImGui::SliderFloat("Top W", &o->trapTopWidth, 0.0f, 2.0f);
        chg |= ImGui::SliderFloat("Vertex", &o->trapTopOffset, -1.5f, 1.5f);
      }
      if (o->type == SHAPE_POLYGON) {
        o->curveCount = std::clamp(o->curveCount, 3, 8);
        ImGui::TextColored(ImVec4(0.38f, 0.85f, 0.80f, 1.0f), "Variable Fillet %s (%d pts)", o->polyOpen ? "Polyline" : "Polygon", o->curveCount);
        if (ImGui::Checkbox("Open Polyline", &o->polyOpen)) { state.commitUndo(); chg = true; }
        chg |= ImGui::SliderFloat("Depth (Z)", &o->size.z, 0.01f, 2.0f);
        if (o->polyOpen) chg |= ImGui::SliderFloat("Line Width", &o->size.x, 0.015f, 0.5f);
        if (ImGui::SmallButton("+ Vertex") && o->curveCount < 8) {
          int n = o->curveCount;
          o->cp[n] = (o->cp[n - 1] + o->cp[0]) * 0.5f;
          o->cp[n].z = 0.0f;
          o->cr[n] = o->cr[n - 1];
          o->curveCount++;
          state.commitUndo(); chg = true;
        }
        ImGui::SameLine(0, 4);
        if (ImGui::SmallButton("- Vertex") && o->curveCount > 3) {
          o->curveCount--;
          state.commitUndo(); chg = true;
        }
        ImGui::SameLine(0, 4);
        if (ImGui::SmallButton("All Sharp")) {
          for (int i = 0; i < 8; i++) o->cr[i] = 0.0f;
          state.commitUndo(); chg = true;
        }
        // Quick profile presets
        if (ImGui::SmallButton("Shield")) {
          o->polyOpen = false; o->curveCount = 5;
          o->cp[0] = {-0.55f, 0.50f, 0}; o->cp[1] = {0.55f, 0.50f, 0}; o->cp[2] = {0.60f, -0.15f, 0};
          o->cp[3] = {0.0f, -0.68f, 0};  o->cp[4] = {-0.60f, -0.15f, 0};
          o->cr[0] = 0.16f; o->cr[1] = 0.04f; o->cr[2] = 0.18f; o->cr[3] = 0.06f; o->cr[4] = 0.18f;
          state.commitUndo(); chg = true;
        }
        ImGui::SameLine(0, 3);
        if (ImGui::SmallButton("L-Bracket")) {
          o->polyOpen = false; o->curveCount = 6;
          o->cp[0] = {-0.6f, 0.6f, 0}; o->cp[1] = {-0.15f, 0.6f, 0}; o->cp[2] = {-0.15f, -0.15f, 0};
          o->cp[3] = {0.6f, -0.15f, 0}; o->cp[4] = {0.6f, -0.6f, 0}; o->cp[5] = {-0.6f, -0.6f, 0};
          o->cr[0] = 0.08f; o->cr[1] = 0.08f; o->cr[2] = 0.20f; o->cr[3] = 0.08f; o->cr[4] = 0.08f; o->cr[5] = 0.16f;
          state.commitUndo(); chg = true;
        }
        ImGui::SameLine(0, 3);
        if (ImGui::SmallButton("ZigZag")) {
          o->polyOpen = true; o->curveCount = 4; o->size.x = 0.08f;
          o->cp[0] = {-0.7f, -0.4f, 0}; o->cp[1] = {-0.2f, 0.45f, 0}; o->cp[2] = {0.25f, -0.35f, 0}; o->cp[3] = {0.75f, 0.45f, 0};
          o->cr[0] = 0.0f; o->cr[1] = 0.22f; o->cr[2] = 0.08f; o->cr[3] = 0.0f;
          state.commitUndo(); chg = true;
        }
        ImGui::TextDisabled("Per-Vertex Fillet Radii (drag pts in 3D):");
        for (int vi = 0; vi < o->curveCount; vi++) {
          char flbl[32];
          std::snprintf(flbl, sizeof(flbl), "V%d Fillet##pf%d", vi, vi);
          chg |= ImGui::SliderFloat(flbl, &o->cr[vi], 0.0f, 0.45f, "%.3f");
        }
      }
      if (o->type == SHAPE_INSTANCE) {
        ImGui::TextColored(ImVec4(0.35f, 0.82f, 0.95f, 1.0f), "Linked Group Instance");
        std::string tgtName = "(Missing Group)";
        for (const auto& g : state.ops) if (g.id == o->instanceOf && g.type == SHAPE_GROUP) { tgtName = g.name; break; }
        if (ImGui::BeginCombo("Source Group", tgtName.c_str())) {
          for (const auto& g : state.ops) {
            if (g.type != SHAPE_GROUP) continue;
            bool isTgt = (g.id == o->instanceOf);
            if (ImGui::Selectable(g.name.c_str(), isTgt)) {
              o->instanceOf = g.id;
              state.commitUndo("Retarget Instance -> " + g.name);
              chg = true;
            }
          }
          ImGui::EndCombo();
        }
        chg |= ImGui::SliderFloat("Scale", &o->instanceScale, 0.10f, 5.0f, "%.2fx");
        if (ImGui::Button("Select Source Group", ImVec2(-1, 0))) {
          for (const auto& g : state.ops) if (g.id == o->instanceOf) { state.selId = g.id; break; }
        }
        if (ImGui::Button("Unlink (Make Unique Copy)", ImVec2(-1, 0))) {
          unlinkInstanceToGroup(state, state.selectedIndex());
          chg = true;
        }
      }
      if (o->type == SHAPE_HELIX) {
        ImGui::TextColored(ImVec4(0.92f, 0.72f, 0.34f, 1.0f), "Helix / Coil SDF");
        chg |= ImGui::SliderFloat("Coil Radius", &o->size.x, 0.05f, 2.0f);
        chg |= ImGui::SliderFloat("Half Height", &o->size.y, 0.10f, 3.0f);
        chg |= ImGui::SliderFloat("Tube Radius", &o->size.z, 0.015f, 0.45f);
        chg |= ImGui::SliderFloat("Turns", &o->trapTopWidth, 0.5f, 12.0f, "%.1f");
      }
      if (o->type == SHAPE_SWEEP) {
        o->curveCount = std::clamp(o->curveCount, 3, 8);
        ImGui::TextColored(ImVec4(0.45f, 0.74f, 0.98f, 1.0f), "Profile Sweep SDF (%d pts)", o->curveCount);
        if (ImGui::Combo("Profile", &o->sweepProfile, SWEEP_PROFILE_NAMES, 6)) { state.commitUndo(); chg = true; }
        chg |= ImGui::SliderFloat("Sweep Twist", &o->twist, -4.0f, 4.0f);
        if (ImGui::SmallButton("+ Pt##swp") && o->curveCount < 8) {
          int n = o->curveCount;
          Vec3 dir = o->cp[n - 1] - o->cp[n - 2];
          float len = vLen(dir);
          dir = (len < 0.05f) ? Vec3{0.45f, 0, 0} : dir * (0.48f / len);
          o->cp[n] = o->cp[n - 1] + dir;
          o->cr[n] = o->cr[n - 1];
          o->curveCount++;
          state.commitUndo(); chg = true;
        }
        ImGui::SameLine(0, 4);
        if (ImGui::SmallButton("- Pt##swp") && o->curveCount > 3) {
          o->curveCount--; state.commitUndo(); chg = true;
        }
        for (int si = 0; si < o->curveCount; si++) {
          char rlbl[24]; std::snprintf(rlbl, sizeof(rlbl), "R%d##swpr%d", si, si);
          chg |= ImGui::SliderFloat(rlbl, &o->cr[si], 0.02f, 0.50f, "%.3f");
        }
      }
      if (o->type == SHAPE_MESH_SDF) {
        ImGui::TextColored(ImVec4(0.88f, 0.66f, 0.46f, 1.0f), "Volumetric Mesh SDF (128^3, Slot %d)", o->meshSdfSlot);
        if (ImGui::Button("Re-bake Mesh (.blend/.obj/.glb)...", ImVec2(-1, 0))) {
          importMeshSdfShape(state, texBank, o);
          chg = true;
        }
      }
      // SDF Trim (planar slice cut on any leaf shape)
      if (o->type != SHAPE_GROUP && o->type != SHAPE_INSTANCE) {
        if (ImGui::CollapsingHeader("SDF Trim (Slice Plane)")) {
          if (ImGui::Combo("Trim Axis", &o->trimAxis, TRIM_AXIS_NAMES, 7)) { state.commitUndo(); chg = true; }
          if (o->trimAxis > 0) {
            chg |= ImGui::SliderFloat("Trim Offset", &o->trimOffset, -2.0f, 2.0f, "%.3f");
            chg |= ImGui::SliderFloat("Trim Smooth", &o->trimSmooth, 0.0f, 0.35f, "%.3f");
          }
        }
      }
      if (o->type == SHAPE_CURVE) {
        o->curveCount = std::clamp(o->curveCount, 3, 8);
        ImGui::TextDisabled("Spline Points (%d / 8)", o->curveCount);
        if (ImGui::SmallButton("+ Add Point") && o->curveCount < 8) {
          int n = o->curveCount;
          Vec3 dir = o->cp[n - 1] - o->cp[n - 2];
          float len = vLen(dir);
          if (len < 0.05f) dir = {0.45f, 0.0f, 0.0f};
          else dir = dir * (0.48f / len);
          o->cp[n] = o->cp[n - 1] + dir;
          o->cr[n] = o->cr[n - 1];
          o->curveCount++;
          state.commitUndo(); chg = true;
        }
        ImGui::SameLine(0, 4);
        if (ImGui::SmallButton("- Remove") && o->curveCount > 3) {
          o->curveCount--;
          state.commitUndo(); chg = true;
        }
        ImGui::SameLine(0, 4);
        if (ImGui::SmallButton("Subdiv") && o->curveCount < 8) {
          int bestI = 0; float bestL = -1.0f;
          for (int i = 0; i < o->curveCount - 1; i++) {
            float l = vLen(o->cp[i + 1] - o->cp[i]);
            if (l > bestL) { bestL = l; bestI = i; }
          }
          for (int i = o->curveCount; i > bestI + 1; i--) {
            o->cp[i] = o->cp[i - 1]; o->cr[i] = o->cr[i - 1];
          }
          o->cp[bestI + 1] = (o->cp[bestI] + o->cp[bestI + 2]) * 0.5f;
          o->cr[bestI + 1] = (o->cr[bestI] + o->cr[bestI + 2]) * 0.5f;
          o->curveCount++;
          state.commitUndo(); chg = true;
        }
        chg |= ImGui::Checkbox("2D Lock", &o->curve2D);
        ImGui::SameLine(0, 6);
        if (ImGui::SmallButton("Uniform R")) {
          for (int i = 1; i < 8; i++) o->cr[i] = o->cr[0];
          state.commitUndo(); chg = true;
        }
        if (ImGui::SmallButton("Arc")) {
          o->curveCount = 3; o->cp[0] = {-0.7f, -0.2f, 0}; o->cp[1] = {0, 0.7f, 0}; o->cp[2] = {0.7f, -0.2f, 0};
          state.commitUndo(); chg = true;
        }
        ImGui::SameLine(0, 4);
        if (ImGui::SmallButton("S-Curve")) {
          o->curveCount = 4; o->cp[0] = {-0.8f, -0.35f, 0}; o->cp[1] = {-0.25f, 0.55f, 0}; o->cp[2] = {0.25f, -0.55f, 0}; o->cp[3] = {0.8f, 0.35f, 0};
          state.commitUndo(); chg = true;
        }
        ImGui::SameLine(0, 4);
        if (ImGui::SmallButton("Wave 5")) {
          o->curveCount = 5;
          o->cp[0] = {-0.90f, 0.0f, 0}; o->cp[1] = {-0.45f, 0.48f, 0}; o->cp[2] = {0.0f, -0.35f, 0}; o->cp[3] = {0.45f, 0.48f, 0}; o->cp[4] = {0.90f, 0.0f, 0};
          state.commitUndo(); chg = true;
        }
        ImGui::SameLine(0, 4);
        if (ImGui::SmallButton("Spiral 6")) {
          o->curveCount = 6;
          for (int i = 0; i < 6; i++) {
            float a = i * 1.15f;
            o->cp[i] = {std::cos(a) * 0.55f, -0.55f + i * 0.24f, std::sin(a) * 0.55f};
          }
          state.commitUndo(); chg = true;
        }
        for (int i = 0; i < o->curveCount; i++) {
          char rlbl[24]; std::snprintf(rlbl, sizeof(rlbl), "Point %d Radius", i + 1);
          chg |= raySliderFloat(texBank, rlbl, o->cr[i], 0.01f, 0.6f, 0.09f, state);
        }
      }
      if (o->type == SHAPE_IMAGE) chg |= ImGui::Checkbox("PNG Colors", &o->useImgCol);
      if (o->type == SHAPE_TEXT) {
        char txtBuf[128];
        std::strncpy(txtBuf, o->textStr.c_str(), sizeof(txtBuf) - 1);
        txtBuf[sizeof(txtBuf) - 1] = '\0';
        ImGui::TextDisabled("3D Text");
        ImGui::SetNextItemWidth(-1);
        bool textChanged = ImGui::InputText("##txt_str", txtBuf, sizeof(txtBuf));
        if (textChanged) o->textStr = txtBuf;
        ImGui::SetNextItemWidth(-1);
        bool fontChanged = ImGui::Combo("##txt_font", &o->fontIdx, FONT_NAMES, 6);
        if (textChanged || fontChanged) {
          if (o->imgSlot < 0) o->imgSlot = texBank.findFreeImgSlot(state.ops);
          if (o->imgSlot >= 0) {
            std::string err;
            if (!texBank.renderTextSdf(o->textStr, o->fontIdx, o->imgSlot, err)) state.statusMsg = err;
          }
          chg = true;
        }
      }

      // Core Stroke Modifiers (textured RayField sliders, right-click to reset!)
      chg |= raySliderFloat(texBank, "Blend", o->k, 0.0f, 0.8f, 0.0f, state);
      chg |= rayToggle(texBank, "Chamfer Bevel", o->chamfer);
      if (o->type != SHAPE_GROUP) {
        chg |= raySliderFloat(texBank, "Shell", o->shell, 0.0f, 0.35f, 0.0f, state);
        chg |= raySliderFloat(texBank, "Hole",  o->hole, 0.0f, 1.2f, 0.0f, state);
        chg |= raySliderFloat(texBank, "Round", o->rnd, 0.0f, 0.5f, 0.0f, state);
        chg |= raySliderFloat(texBank, "Cone",  o->taper, -0.9f, 0.9f, 0.0f, state);
        chg |= raySliderFloat(texBank, "Twist", o->twist, -3.0f, 3.0f, 0.0f, state);
        chg |= raySliderFloat(texBank, "Bend",  o->bend, -2.0f, 2.0f, 0.0f, state);
      }

      if (chg) state.sceneDirty = state.renderDirty = true;
      if (ImGui::IsItemDeactivatedAfterEdit()) state.commitUndo();

      ImGui::Separator();
      // Bottom Quick Action Icons: Copy, Paste, Duplicate, Delete
      if (iconButton(texBank, "##s_cp", 24, 24, false, "Copy Transform")) {
        state.clipboard = {true, o->pos, o->rot, o->size, o->rnd};
        state.statusMsg = "Copied transform.";
      }
      ImGui::SameLine(0, 6);
      if (iconButton(texBank, "##s_ps", 25, 24, false, "Paste Transform") && state.clipboard.valid) {
        o->pos = state.clipboard.pos; o->rot = state.clipboard.rot; o->size = state.clipboard.size; o->rnd = state.clipboard.rnd;
        state.commitUndo(); state.sceneDirty = state.renderDirty = true;
      }
      ImGui::SameLine(0, 6);
      if (iconButton(texBank, "##s_du", 26, 24, false, "Duplicate Stroke")) {
        int idx = state.selectedIndex();
        if (idx >= 0) {
          Shape cp = state.ops[idx]; cp.id = state.allocId(); cp.name += " Copy"; cp.pos.x += 0.2f;
          state.ops.insert(state.ops.begin() + idx + 1, cp); state.selId = cp.id;
          state.commitUndo(); state.sceneDirty = state.renderDirty = true;
        }
      }
      ImGui::SameLine(0, 6);
      if (iconButton(texBank, "##s_dl", 27, 24, false, "Delete Stroke (Del)")) {
        int idx = state.selectedIndex();
        if (idx >= 0) {
          state.ops.erase(state.ops.begin() + idx);
          state.selId = state.ops.empty() ? -1 : state.ops[std::min(idx, (int)state.ops.size()-1)].id;
          state.commitUndo(); state.sceneDirty = state.renderDirty = true;
        }
      }
    }

    ImGui::Separator();
    if (ImGui::CollapsingHeader("AI SDF Generator")) {
      const SdfOllamaEnv& senv = ui.sdfAi.env();
      const char* engNames[] = {
        "Instant Composer (Offline)",
        "Small Model (1.5B GGUF)",
        "Local Ollama"
      };
      ImGui::Combo("Engine##sdf_eng", &ui.sdfEngineIdx, engNames, 3);
      bool isInstant = (ui.sdfEngineIdx == 0);
      bool isGguf = (ui.sdfEngineIdx == 1);
      bool isOllama = (ui.sdfEngineIdx == 2);
      bool sScriptReady = senv.scriptFound && senv.pythonFound;

      if (!isInstant) {
        if (ImGui::SmallButton("Refresh##sdf_ref")) {
          ui.sdfAi.detectEnvironment(ui.exeDir, ui.sdfOllamaUrl);
          if (!ui.sdfAi.env().models.empty()) {
            ui.sdfModelIdx = 0;
            std::snprintf(ui.sdfModel, sizeof(ui.sdfModel), "%s", ui.sdfAi.env().models[0].c_str());
          }
        }
      }

      if (isInstant) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.40f, 0.85f, 0.45f, 1.0f));
        ImGui::TextWrapped("Ready (0 MB, <5 ms offline parametric SDF composer)");
        ImGui::PopStyleColor();
      } else if (isGguf) {
        if (senv.ggufReady) {
          ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.40f, 0.85f, 0.45f, 1.0f));
          ImGui::TextWrapped("%s", senv.ggufNote.c_str());
          ImGui::PopStyleColor();
        } else {
          ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.65f, 0.30f, 1.0f));
          ImGui::TextWrapped("%s", senv.ggufNote.empty() ? "Small 1.5B GGUF model not installed" : senv.ggufNote.c_str());
          ImGui::PopStyleColor();
          ImGui::TextWrapped("Standalone Qwen2.5-1.5B GGUF (~1.1 GB, no Ollama needed).");
          if (!ui.sdfAi.isRunning()) {
            if (!sScriptReady || !senv.llmSetupFound) ImGui::BeginDisabled();
            if (ImGui::Button("Install Small Model (~1.1 GB)##sdf_gguf_inst", ImVec2(-1, 0))) {
              ui.sdfAi.startLocalLlmSetup();
            }
            if (!sScriptReady || !senv.llmSetupFound) ImGui::EndDisabled();
          }
        }
      } else {
        if (senv.ollamaOnline) {
          ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.40f, 0.85f, 0.45f, 1.0f));
          ImGui::TextWrapped("%s", senv.statusNote.c_str());
          ImGui::PopStyleColor();
        } else {
          ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.65f, 0.30f, 1.0f));
          ImGui::TextWrapped("%s", senv.statusNote.empty() ? "Ollama Offline" : senv.statusNote.c_str());
          ImGui::PopStyleColor();
          ImGui::TextWrapped("Install Ollama (ollama.com), then run:\nollama pull qwen2.5:7b");
        }
        ImGui::InputText("URL##sdf_url", ui.sdfOllamaUrl, sizeof(ui.sdfOllamaUrl));
        if (!senv.models.empty()) {
          if (ui.sdfModelIdx >= (int)senv.models.size()) ui.sdfModelIdx = 0;
          const char* curNm = senv.models[ui.sdfModelIdx].c_str();
          if (ImGui::BeginCombo("Model##sdf_mod_cb", curNm)) {
            for (int mi = 0; mi < (int)senv.models.size(); mi++) {
              bool sel = (mi == ui.sdfModelIdx);
              if (ImGui::Selectable(senv.models[mi].c_str(), sel)) {
                ui.sdfModelIdx = mi;
                std::snprintf(ui.sdfModel, sizeof(ui.sdfModel), "%s", senv.models[mi].c_str());
              }
            }
            ImGui::EndCombo();
          }
        } else {
          ImGui::InputText("Model##sdf_mod_in", ui.sdfModel, sizeof(ui.sdfModel));
        }
      }

      ImGui::TextDisabled("Presets:");
      if (ImGui::SmallButton("Gothic Relic")) {
        std::snprintf(ui.sdfPrompt, sizeof(ui.sdfPrompt),
          "Dark obsidian gothic chalice relic with gold spikes and glowing amethyst glass orb");
      }
      ImGui::SameLine(0, 4);
      if (ImGui::SmallButton("Octopus Merchant")) {
        std::snprintf(ui.sdfPrompt, sizeof(ui.sdfPrompt),
          "Purple stylized octopus merchant with glowing cyan gems and leather vest");
      }
      if (ImGui::SmallButton("Sci-Fi Lamp")) {
        std::snprintf(ui.sdfPrompt, sizeof(ui.sdfPrompt),
          "Tall walnut wood and brushed metal desk lamp with glowing warm bulb");
      }
      ImGui::SameLine(0, 4);
      if (ImGui::SmallButton("Cute Robot")) {
        std::snprintf(ui.sdfPrompt, sizeof(ui.sdfPrompt),
          "Smooth white robot with glowing cyan visor and halo ring");
      }

      ImGui::InputTextMultiline("##sdf_prompt", ui.sdfPrompt, sizeof(ui.sdfPrompt), ImVec2(-1, 64.0f * ui.uiScale));

      if (isOllama) {
        if (ImGui::Button("Ref Image (Vision)...##sdf_img", ImVec2(-1, 0))) {
          std::string p = openLoadDialog("Images (*.png;*.jpg;*.jpeg;*.webp;*.bmp)\0*.png;*.jpg;*.jpeg;*.webp;*.bmp\0All Files (*.*)\0*.*\0");
          if (!p.empty()) std::snprintf(ui.sdfRefImg, sizeof(ui.sdfRefImg), "%s", p.c_str());
        }
        if (ui.sdfRefImg[0] != '\0') {
          std::string fn = std::filesystem::path(ui.sdfRefImg).filename().string();
          ImGui::TextDisabled("Img: %s", fn.c_str());
          ImGui::SameLine();
          if (ImGui::SmallButton("Clear##sdf_clr")) ui.sdfRefImg[0] = '\0';
        }
      }

      bool hasSel = (state.selected() != nullptr);
      if (!hasSel) ui.sdfRefineSel = false;
      if (!hasSel) ImGui::BeginDisabled();
      ImGui::Checkbox("Refine Selected Group##sdf_ref_sel", &ui.sdfRefineSel);
      if (!hasSel) ImGui::EndDisabled();

      if (ui.sdfAi.isRunning()) {
        ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.35f, 1.0f), "%s", ui.sdfAi.statusText().c_str());
        ImGui::Text("Elapsed: %.1fs", ui.sdfAi.elapsedSec());
        if (ImGui::Button("Cancel##sdf_cancel", ImVec2(-1, 0))) {
          ui.sdfAi.cancel();
        }
      } else {
        bool hasInput = (ui.sdfPrompt[0] != '\0') || (isOllama && ui.sdfRefImg[0] != '\0');
        bool canGen = hasInput && (
          isInstant ||
          (isGguf && sScriptReady && senv.ggufReady) ||
          (isOllama && sScriptReady && senv.ollamaOnline && ui.sdfModel[0] != '\0')
        );
        if (!canGen) ImGui::BeginDisabled();
        if (ImGui::Button("Generate Native SDF##sdf_run", ImVec2(-1, 0))) {
          if (isInstant) {
            std::string gName, cErr;
            int cnt = 0;
            if (composeSdfFromPrompt(ui.sdfPrompt, state, ui.sdfRefineSel && hasSel, gName, cnt, cErr)) {
              char toast[160];
              std::snprintf(toast, sizeof(toast), "%s SDF: %s (%d strokes)",
                (ui.sdfRefineSel && hasSel) ? "Refined" : "Composed", gName.c_str(), cnt);
              state.statusMsg = toast;
            } else {
              state.statusMsg = cErr;
            }
          } else {
            std::error_code ec;
            std::string baseDir = ui.exeDir.empty() ? "." : ui.exeDir;
            std::string outDir = baseDir + "/ai_drafts";
            std::filesystem::create_directories(outDir, ec);
            auto ts = std::chrono::duration_cast<std::chrono::seconds>(
              std::chrono::system_clock::now().time_since_epoch()).count();
            std::string outJson = outDir + "/sdf_" + std::to_string(ts) + ".json";
            std::string refinePath;
            if (ui.sdfRefineSel && hasSel) {
              std::string tmpRef = outDir + "/sdf_refine_" + std::to_string(ts) + ".json";
              std::string rErr;
              if (exportSelectedGroupToSdfJson(state, tmpRef, rErr)) refinePath = tmpRef;
            }
            ui.sdfPendingReplace = !refinePath.empty();
            ui.sdfAi.startGeneration(isGguf ? "gguf" : "ollama", ui.sdfOllamaUrl, ui.sdfModel,
                                     ui.sdfPrompt, isOllama ? ui.sdfRefImg : "", refinePath, outJson);
          }
        }
        if (!canGen) ImGui::EndDisabled();
      }

      if (!hasSel) ImGui::BeginDisabled();
      if (ImGui::Button("Save Group to Dataset##sdf_save_ds", ImVec2(-1, 0))) {
        std::string dsDir = !senv.scriptDir.empty() ? (senv.scriptDir + "/dataset") : "plugins/ai_worker/dataset";
        std::string dsFile = dsDir + "/user_schematics.jsonl";
        std::string savedName, dsErr;
        if (appendSelectedGroupToDatasetJsonl(state, ui.sdfPrompt, dsFile, savedName, dsErr)) {
          state.statusMsg = "Saved \"" + savedName + "\" to training dataset (user_schematics.jsonl).";
        } else {
          state.statusMsg = dsErr;
        }
      }
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("Append selected SHAPE_GROUP + prompt into plugins/ai_worker/dataset/user_schematics.jsonl");
      }
      if (!hasSel) ImGui::EndDisabled();

      std::string sdfErr = ui.sdfAi.lastError();
      if (!sdfErr.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.35f, 0.35f, 1.0f));
        ImGui::TextWrapped("%s", sdfErr.c_str());
        ImGui::PopStyleColor();
      }
    }

    ImGui::Separator();
    if (ImGui::CollapsingHeader("AI Image-to-3D (Beta)")) {
      const AiWorkerEnv& env = ui.aiWorker.env();
      const char* backendNames[] = {
        "Local: TripoSR",
        "Local: Hunyuan3D-2mini",
        "Cloud: Tripo3D API",
        "Cloud: fal.ai Hunyuan3D"
      };
      const char* backendIds[] = { "triposr", "hunyuan3d", "cloud_tripo", "cloud_fal" };
      ImGui::Combo("Backend##ai_be", &ui.aiBackendIdx, backendNames, 4);
      std::string curBackend = backendIds[std::clamp(ui.aiBackendIdx, 0, 3)];
      bool isCloud = (ui.aiBackendIdx == 2 || ui.aiBackendIdx == 3);
      bool isHunyuan = (ui.aiBackendIdx == 1);

      bool tripoReady = env.workerFound && !env.pythonExePath.empty() && env.depsReady;
      bool hyReady = env.workerFound && !env.pythonExePath.empty() && env.hunyuanReady;
      bool cloudReady = env.workerFound && !env.pythonExePath.empty();
      bool backendReady = isCloud ? cloudReady : (isHunyuan ? hyReady : tripoReady);

      if (ImGui::SmallButton("Refresh##ai_ref")) {
        ui.aiWorker.detectEnvironment(ui.exeDir);
        ui.aiDeviceIdx = ui.aiWorker.env().cudaAvailable ? 0 : 1;
      }

      if (isCloud) {
        if (cloudReady) {
          ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.40f, 0.85f, 0.45f, 1.0f));
          ImGui::TextWrapped("Cloud Ready (%s)", ui.aiBackendIdx == 2 ? "Tripo3D API" : "fal.ai");
          ImGui::PopStyleColor();
        } else {
          ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.65f, 0.30f, 1.0f));
          ImGui::TextWrapped("Python interpreter + plugins/ai_worker/worker.py required.");
          ImGui::PopStyleColor();
        }
        ImGui::InputText("API Key##ai_key", ui.aiApiKey, sizeof(ui.aiApiKey), ImGuiInputTextFlags_Password);
        ImGui::TextDisabled("Or set %s env var (never saved to .blendray)",
                            ui.aiBackendIdx == 2 ? "TRIPO_API_KEY" : "FAL_KEY");
      } else if (isHunyuan) {
        if (hyReady) {
          ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.40f, 0.85f, 0.45f, 1.0f));
          ImGui::TextWrapped("Hunyuan3D-2mini Ready (%s)", env.cudaAvailable ? "CUDA" : "CPU");
          ImGui::PopStyleColor();
        } else {
          ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.65f, 0.30f, 1.0f));
          ImGui::TextWrapped("Hunyuan3D Add-on Not Installed");
          ImGui::PopStyleColor();
          ImGui::TextWrapped("Higher-detail local 3D diffusion (~6-8 GB VRAM GPU recommended).");
          if (!ui.aiWorker.isRunning()) {
            if (!tripoReady || !env.hunyuanSetupFound) ImGui::BeginDisabled();
            if (ImGui::Button("Install Hunyuan3D Add-on##ai_hy_install", ImVec2(-1, 0))) {
              ui.aiWorker.startHunyuanSetup();
            }
            if (!tripoReady || !env.hunyuanSetupFound) ImGui::EndDisabled();
          }
        }
      } else {
        if (tripoReady) {
          ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.40f, 0.85f, 0.45f, 1.0f));
          ImGui::TextWrapped("Ready (%s, %s)",
            env.venvPythonFound ? ".venv" : "System Python",
            env.cudaAvailable ? "CUDA" : "CPU");
          ImGui::PopStyleColor();
        } else {
          ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.65f, 0.30f, 1.0f));
          ImGui::TextWrapped("Setup Required");
          ImGui::PopStyleColor();
          if (!env.missingDepsNote.empty()) {
            ImGui::TextWrapped("%s", env.missingDepsNote.c_str());
          }
          ImGui::TextWrapped("Installs once into plugins/ai_worker/.venv (auto-detected on future launches).");
          if (!ui.aiWorker.isRunning()) {
            if (!env.setupScriptFound) ImGui::BeginDisabled();
            if (ImGui::Button("Install AI Worker (One-Time)##ai_install", ImVec2(-1, 0))) {
              ui.aiWorker.startSetup(ui.aiDeviceIdx == 0);
            }
            if (!env.setupScriptFound) ImGui::EndDisabled();
          }
        }
        if (!env.weightsNote.empty()) {
          ImGui::TextWrapped("%s", env.weightsNote.c_str());
        }
      }

      if (ImGui::Button("Choose Image...##ai_pick", ImVec2(-1, 0))) {
        std::string p = openLoadDialog("Images (*.png;*.jpg;*.jpeg;*.webp;*.bmp)\0*.png;*.jpg;*.jpeg;*.webp;*.bmp\0All Files (*.*)\0*.*\0");
        if (!p.empty()) std::snprintf(ui.aiImgPath, sizeof(ui.aiImgPath), "%s", p.c_str());
      }
      if (ui.aiImgPath[0] != '\0') {
        std::string fn = std::filesystem::path(ui.aiImgPath).filename().string();
        ImGui::TextDisabled("Image: %s", fn.c_str());
      } else {
        ImGui::TextDisabled("No image selected.");
      }

      if (!isCloud) {
        if (!isHunyuan) {
          const char* qualItems[] = { "Fast (192)", "Balanced (256)", "High (320)" };
          ImGui::Combo("Quality##ai_q", &ui.aiQualityIdx, qualItems, 3);
          ImGui::SliderFloat("Smoothness##ai_sm", &ui.aiSmoothStrength, 0.0f, 1.0f, "%.2f");
          if (env.bakeReady) {
            ImGui::Checkbox("Bake UV Texture##ai_bake", &ui.aiBakeTex);
          } else {
            ui.aiBakeTex = false;
            ImGui::TextDisabled("UV Bake: install xatlas+moderngl (optional)");
          }
        }
        const char* devItems[] = { "CUDA (~6GB VRAM)", "CPU (Fallback)" };
        ImGui::Combo("Device##ai_dev", &ui.aiDeviceIdx, devItems, 2);
        ImGui::Checkbox("Remove Background##ai_rembg", &ui.aiRemoveBg);
      }

      if (ui.aiWorker.isRunning()) {
        ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.35f, 1.0f), "%s", ui.aiWorker.statusText().c_str());
        ImGui::Text("Elapsed: %.1fs", ui.aiWorker.elapsedSec());
        if (ImGui::Button("Cancel##ai_cancel", ImVec2(-1, 0))) {
          ui.aiWorker.cancel();
        }
      } else {
        bool hasKey = !isCloud || (ui.aiApiKey[0] != '\0') || ui.aiWorker.hasCloudEnvKey(curBackend);
        bool canRun = backendReady && hasKey && (ui.aiImgPath[0] != '\0');
        if (!canRun) ImGui::BeginDisabled();
        if (ImGui::Button("Generate 3D Draft##ai_run", ImVec2(-1, 0))) {
          std::error_code ec;
          std::string baseDir = ui.exeDir.empty() ? "." : ui.exeDir;
          std::string outDir = baseDir + "/ai_drafts";
          std::filesystem::create_directories(outDir, ec);
          auto ts = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
          std::string outGlb = outDir + "/draft_" + std::to_string(ts) + ".glb";
          const int resTable[3] = { 192, 256, 320 };
          AiGenOptions opts;
          opts.backend = curBackend;
          opts.useCuda = (ui.aiDeviceIdx == 0);
          opts.removeBg = ui.aiRemoveBg;
          opts.mcResolution = resTable[std::clamp(ui.aiQualityIdx, 0, 2)];
          opts.smoothStrength = ui.aiSmoothStrength;
          opts.smoothIters = (ui.aiSmoothStrength > 0.01f) ? 10 : 0;
          opts.bakeTexture = ui.aiBakeTex;
          opts.texResolution = 1024;
          opts.apiKey = ui.aiApiKey;
          ui.aiWorker.startGeneration(ui.aiImgPath, outGlb, opts);
        }
        if (!canRun) ImGui::EndDisabled();
      }

      std::string errTxt = ui.aiWorker.lastError();
      if (!errTxt.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.35f, 0.35f, 1.0f));
        ImGui::TextWrapped("%s", errTxt.c_str());
        ImGui::PopStyleColor();
      }
    }
    ImGui::End();

    // =========================================================================
    // COLUMN 3 (RIGHT-1): GIZMO PANEL (Tools, Size, Pos, Rot, Align, Flip, Snap)
    // =========================================================================
    ImGui::SetNextWindowPos(ImVec2(disp.x - rightW, topH), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(gizmoW, panelH), ImGuiCond_Always);
    ImGui::Begin("##GizmoCol", nullptr, colFlags);
    panelHeader(ui, "GIZMO");

    // 4 Transform Tool Icons
    if (iconButton(texBank, "##g_m", 16, 28, state.gizmoMode == 0, "Move (W)")) state.gizmoMode = 0; ImGui::SameLine(0, 4);
    if (iconButton(texBank, "##g_s", 17, 28, state.gizmoMode == 1, "Scale (E)")) state.gizmoMode = 1; ImGui::SameLine(0, 4);
    if (iconButton(texBank, "##g_r", 18, 28, state.gizmoMode == 2, "Rotate (R)")) state.gizmoMode = 2; ImGui::SameLine(0, 4);
    if (iconButton(texBank, "##g_f", 19, 28, state.gizmoMode == 3, "Free Surface Move (G)")) state.gizmoMode = 3;

    if (o) {
      bool chg = false;
      ImGui::Separator();
      {
        static int lastNameId = -1;
        static char gizmoNameBuf[96] = {};
        if (lastNameId != o->id || (!ImGui::IsAnyItemActive() && o->name != gizmoNameBuf)) {
          lastNameId = o->id;
          std::snprintf(gizmoNameBuf, sizeof(gizmoNameBuf), "%s", o->name.c_str());
        }
        ImGui::TextDisabled(o->type == SHAPE_GROUP ? "Group Name" : "Shape Name");
        ImGui::SetNextItemWidth(-1);
        bool enter = ImGui::InputText("##gizmo_name", gizmoNameBuf, sizeof(gizmoNameBuf),
                                      ImGuiInputTextFlags_EnterReturnsTrue);
        if (enter || ImGui::IsItemDeactivatedAfterEdit()) {
          std::string nn = gizmoNameBuf;
          while (!nn.empty() && (nn.front() == ' ' || nn.front() == '\t')) nn.erase(nn.begin());
          while (!nn.empty() && (nn.back() == ' ' || nn.back() == '\t')) nn.pop_back();
          if (!nn.empty() && nn != o->name) {
            std::string oldName = o->name;
            o->name = nn;
            state.commitUndo("Rename \"" + oldName + "\" -> \"" + nn + "\"");
            state.projectDirty = true;
          } else {
            std::snprintf(gizmoNameBuf, sizeof(gizmoNameBuf), "%s", o->name.c_str());
          }
        }
      }
      ImGui::Separator();
      if (o->type == SHAPE_GROUP) {
        if (ui.groupPanelScaleId != o->id) {
          ui.groupPanelScaleId = o->id;
          ui.groupScaleUi = 1.0f;
          ui.groupAxisScaleUi = {1.0f, 1.0f, 1.0f};
          if (!ui.gizmoDragging) ui.dragGroupSnap.clear();
        }
        std::vector<int> desc;
        collectGroupDescendants(state.ops, o->id, desc);
        int leafCount = 0;
        for (int idx : desc) if (state.ops[idx].type != SHAPE_GROUP) leafCount++;

        ImGui::TextColored(ImVec4(0.95f, 0.72f, 0.36f, 1.0f), "Group Resize (%d strokes)", leafCount);
        ImGui::PushItemWidth(-1);
        bool uEdit = ImGui::DragFloat("##grp_uscale", &ui.groupScaleUi, 0.01f, 0.10f, 5.0f, "Uniform: %.2fx");
        if (ImGui::IsItemActivated()) ui.dragGroupSnap = state.ops;
        if (uEdit) {
          if (ui.dragGroupSnap.size() != state.ops.size()) ui.dragGroupSnap = state.ops;
          float f = clampf(ui.groupScaleUi, 0.10f, 5.0f);
          applyGroupScaleFromSnapshot(state.ops, ui.dragGroupSnap, o->id, {f, f, f}, state.scaleDistMode);
          chg = true;
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) {
          ui.groupScaleUi = 1.0f;
          ui.dragGroupSnap.clear();
          state.commitUndo();
        }
        ImGui::PopItemWidth();

        // One-click uniform scale multipliers
        auto quickScaleBtn = [&](const char* lbl, float f) {
          if (ImGui::SmallButton(lbl)) {
            std::vector<Shape> snap = state.ops;
            applyGroupScaleFromSnapshot(state.ops, snap, o->id, {f, f, f}, state.scaleDistMode);
            state.commitUndo();
            chg = true;
          }
        };
        quickScaleBtn("0.5x##gs", 0.5f); ImGui::SameLine(0, 3);
        quickScaleBtn("0.75x##gs", 0.75f); ImGui::SameLine(0, 3);
        quickScaleBtn("1.25x##gs", 1.25f); ImGui::SameLine(0, 3);
        quickScaleBtn("1.5x##gs", 1.5f); ImGui::SameLine(0, 3);
        quickScaleBtn("2x##gs", 2.0f);

        // Per-axis group resize (X / Y / Z)
        ImGui::TextDisabled("Axis Scale (X / Y / Z)");
        float aw = (ImGui::GetContentRegionAvail().x - 8.0f) / 3.0f;
        static const char* AX_ID[3]  = {"##gsx", "##gsy", "##gsz"};
        static const char* AX_FMT[3] = {"X:%.2f", "Y:%.2f", "Z:%.2f"};
        static const ImU32 AX_COL[3] = {IM_COL32(220,85,85,255), IM_COL32(90,200,115,255), IM_COL32(95,155,235,255)};
        for (int a = 0; a < 3; a++) {
          if (a > 0) ImGui::SameLine(0, 4);
          ImGui::PushItemWidth(aw);
          ImGui::PushStyleColor(ImGuiCol_Text, AX_COL[a]);
          bool aEdit = ImGui::DragFloat(AX_ID[a], &ui.groupAxisScaleUi[a], 0.01f, 0.10f, 5.0f, AX_FMT[a]);
          ImGui::PopStyleColor();
          ImGui::PopItemWidth();
          if (ImGui::IsItemActivated()) ui.dragGroupSnap = state.ops;
          if (aEdit) {
            if (ui.dragGroupSnap.size() != state.ops.size()) ui.dragGroupSnap = state.ops;
            Vec3 sv = {clampf(ui.groupAxisScaleUi.x, 0.10f, 5.0f),
                       clampf(ui.groupAxisScaleUi.y, 0.10f, 5.0f),
                       clampf(ui.groupAxisScaleUi.z, 0.10f, 5.0f)};
            applyGroupScaleFromSnapshot(state.ops, ui.dragGroupSnap, o->id, sv, state.scaleDistMode);
            chg = true;
          }
          if (ImGui::IsItemDeactivatedAfterEdit()) {
            ui.groupAxisScaleUi = {1.0f, 1.0f, 1.0f};
            ui.dragGroupSnap.clear();
            state.commitUndo();
          }
        }
        ImGui::Separator();
      } else if (o->type == SHAPE_INSTANCE) {
        ImGui::TextColored(ImVec4(0.35f, 0.82f, 0.95f, 1.0f), "Linked Instance");
        chg |= raySliderFloat(texBank, "Inst Scale", o->instanceScale, 0.10f, 5.0f, 1.0f, state, "%.2fx");
      } else if (o->type != SHAPE_CURVE && o->type != SHAPE_POLYGON) {
        chg |= rayAxisVec3("Size", o->size, 0.01f, 0.02f, 4.0f, 0.5f, state);
      }
      chg |= rayAxisVec3("Position", o->pos, 0.01f, -8.0f, 8.0f, 0.0f, state);
      chg |= rayAxisVec3("Rotation", o->rot, 0.5f, -180.0f, 180.0f, 0.0f, state);

      ImGui::Separator();
      ImGui::TextDisabled("Align & Flip");
      if (iconButton(texBank, "##al_rot", 22, 24, false, "Align Rotation to Nearest 90 Axes")) {
        o->rot.x = std::round(o->rot.x / 90.0f) * 90.0f;
        o->rot.y = std::round(o->rot.y / 90.0f) * 90.0f;
        o->rot.z = std::round(o->rot.z / 90.0f) * 90.0f;
        state.commitUndo(); chg = true;
      }
      ImGui::SameLine(0, 4);
      if (iconButton(texBank, "##fl_x", 23, 24, false, "Flip Stroke Across X")) {
        o->pos.x = -o->pos.x; o->rot.y = -o->rot.y; o->rot.z = -o->rot.z;
        state.commitUndo(); chg = true;
      }
      ImGui::SameLine(0, 4);
      if (ImGui::SmallButton("Zero")) { o->pos = {0,0,0}; o->rot = {0,0,0}; state.commitUndo(); chg = true; }
      int curIdx = state.selectedIndex();
      if (curIdx > 0 && ImGui::Button("Align to Previous", ImVec2(-1, 0))) {
        o->pos = state.ops[curIdx - 1].pos; o->rot = state.ops[curIdx - 1].rot;
        state.commitUndo(); chg = true;
      }
      if (ImGui::SmallButton("Flip Y")) { o->pos.y = -o->pos.y; state.commitUndo(); chg = true; }
      ImGui::SameLine();
      if (ImGui::SmallButton("Flip Z")) { o->pos.z = -o->pos.z; state.commitUndo(); chg = true; }

      if (chg) state.sceneDirty = state.renderDirty = true;
      if (ImGui::IsItemDeactivatedAfterEdit()) state.commitUndo();
    } else if (ImportedMesh* m = state.selectedMesh()) {
      bool chg = false;
      ImGui::Separator();
      ImGui::TextColored(ImVec4(0.95f, 0.70f, 0.35f, 1.0f), "Mesh: %s", m->name.c_str());
      chg |= rayAxisVec3("Position", m->pos, 0.01f, -8.0f, 8.0f, 0.0f, state);
      chg |= rayAxisVec3("Rotation", m->rot, 0.5f, -180.0f, 180.0f, 0.0f, state);
      chg |= rayAxisVec3("Scale", m->scale, 0.01f, 0.05f, 10.0f, 1.0f, state);
      if (ImGui::Button("Reset Transform", ImVec2(-1, 0))) {
        m->pos = {0.0f, -1.0f, 0.0f};
        m->rot = {0.0f, 0.0f, 0.0f};
        m->scale = {1.0f, 1.0f, 1.0f};
        chg = true;
      }
      if (ImGui::Button("Smooth Mesh##mesh_smooth", ImVec2(-1, 0))) {
        smoothImportedMesh(*m, 12);
        state.statusMsg = "Smoothed mesh surface.";
        chg = true;
      }
      chg |= ImGui::Checkbox("Visible##mesh_vis", &m->vis);
      chg |= ImGui::Checkbox("Reference Tint##mesh_ref", &m->referenceTint);
      if (chg) {
        renderer.resetAccum();
        state.renderDirty = true;
        state.projectDirty = true;
      }
    }

    ImGui::Separator();
    ImGui::TextDisabled("Snap & Lock");
    raySliderFloat(texBank, "Grid Snap", state.G.snapStep, 0.05f, 1.0f, 0.25f, state);
    raySliderFloat(texBank, "Angle Snap", state.G.snapAngle, 5.0f, 45.0f, 15.0f, state, "%.0f deg");
    rayToggle(texBank, "Show Gizmos", state.G.showGizmos);
    ImGui::End();

    // =========================================================================
    // COLUMN 4 (RIGHT-2): MATTER PANEL (PBR Material, Graphic, Environment, Export)
    // =========================================================================
    ImGui::SetNextWindowPos(ImVec2(disp.x - matterW, topH), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(matterW, panelH), ImGuiCond_Always);
    ImGui::Begin("##MatterCol", nullptr, colFlags);
    panelHeader(ui, "MATTER");

    if (o && o->type != SHAPE_GROUP) {
      bool chg = false;
      if (ImGui::CollapsingHeader("Matter A (PBR)", ImGuiTreeNodeFlags_DefaultOpen)) {
        chg |= ImGui::ColorEdit3("Color", &o->col.x, ImGuiColorEditFlags_NoInputs);
        chg |= raySliderFloat(texBank, "Roughness", o->roughness, 0.02f, 1.0f, 0.45f, state);
        chg |= raySliderFloat(texBank, "Metallic",  o->metallic, 0.0f, 1.0f, 0.0f, state);
        chg |= raySliderFloat(texBank, "Clearcoat", o->clearcoat, 0.0f, 1.0f, 0.0f, state);
        chg |= raySliderFloat(texBank, "Sheen",     o->sheen, 0.0f, 1.0f, 0.0f, state);
        chg |= raySliderFloat(texBank, "Subsurface",o->sss, 0.0f, 1.0f, 0.0f, state);
        chg |= raySliderFloat(texBank, "Glass",     o->transmission, 0.0f, 1.0f, 0.0f, state);
        if (o->transmission > 0.01f) chg |= raySliderFloat(texBank, "IOR", o->ior, 1.0f, 2.5f, 1.5f, state);
        chg |= raySliderFloat(texBank, "Emission",  o->emission, 0.0f, 15.0f, 0.0f, state);
        if (o->emission > 0.01f) chg |= ImGui::ColorEdit3("EmitC", &o->emissiveCol.x, ImGuiColorEditFlags_NoInputs);
        chg |= raySliderFloat(texBank, "Edge Wear", o->edgeWear, 0.0f, 1.0f, 0.0f, state);

        static const char* PROC_NAMES[] = {"None", "Wood", "Fabric", "Stone", "Brushed Metal", "Painted", "Plastic"};
        if (ImGui::Combo("Proc Mat", &o->procMat, PROC_NAMES, 7)) { state.commitUndo(); chg = true; }
        if (o->procMat > 0) chg |= raySliderFloat(texBank, "Proc Scale", o->procScale, 0.2f, 6.0f, 1.0f, state);

        ImGui::TextDisabled("Material Presets");
        ImGui::PushID("mat_presets");
        float pbw = (ImGui::GetContentRegionAvail().x - 10.0f) / 3.0f;
        auto matPreset = [&](const char* lbl, int pm, Vec3 c, float rgh, float met, float coat, float shn) {
          if (ImGui::Button(lbl, ImVec2(pbw, 0.0f))) {
            o->procMat = pm; o->col = c; o->roughness = rgh; o->metallic = met;
            o->clearcoat = coat; o->sheen = shn; o->procScale = 1.0f;
            state.commitUndo(); chg = true;
          }
        };
        matPreset("Wood",    1, {0.54f, 0.34f, 0.19f}, 0.52f, 0.0f, 0.08f, 0.0f); ImGui::SameLine(0, 5);
        matPreset("Fabric",  2, {0.28f, 0.36f, 0.48f}, 0.85f, 0.0f, 0.0f,  0.55f); ImGui::SameLine(0, 5);
        matPreset("Stone",   3, {0.56f, 0.54f, 0.51f}, 0.78f, 0.0f, 0.0f,  0.0f);
        matPreset("Metal",   4, {0.78f, 0.79f, 0.82f}, 0.24f, 0.96f, 0.0f, 0.0f); ImGui::SameLine(0, 5);
        matPreset("Painted", 5, {0.72f, 0.22f, 0.16f}, 0.28f, 0.0f, 0.85f, 0.0f); ImGui::SameLine(0, 5);
        matPreset("Plastic", 6, {0.22f, 0.58f, 0.78f}, 0.32f, 0.0f, 0.15f, 0.0f);
        ImGui::PopID();
      }
      if (ImGui::CollapsingHeader("Surface Graphic", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::TextDisabled("Default Textures (10)");
        ImGui::PushID("def_tex");
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, 5.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.5f, 0.5f));
        float bw = (ImGui::GetContentRegionAvail().x - 5.0f) * 0.5f;
        float bh = ImGui::GetFrameHeight();
        for (int i = 0; i < BUILTIN_DEC_COUNT; i++) {
          bool active = (o->decSlot == i);
          if (active) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.90f, 0.60f, 0.29f, 0.90f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.08f, 0.08f, 0.08f, 1.0f));
          }
          if (ImGui::Button(BUILTIN_TEX_NAMES[i], ImVec2(bw, bh))) {
            if (active) {
              o->decSlot = -1;
            } else {
              bool wasNone = (o->decSlot < 0);
              o->decSlot = i;
              if (wasNone) o->decMode = 1; // Box Triplanar wraps cleanly on all 3D primitives
            }
            state.commitUndo();
            chg = true;
          }
          if (active) ImGui::PopStyleColor(2);
          if ((i % 2) == 0) ImGui::SameLine(0, 5.0f);
        }
        ImGui::PopStyleVar(2);
        ImGui::PopID();

        // High-Detail 1K PBR Texture Library (auto-loaded from textures/pbr_library/)
        const auto& hdLib = texBank.hdTextures();
        if (!hdLib.empty()) {
          ImGui::Spacing();
          ImGui::TextColored(ImVec4(0.95f, 0.72f, 0.36f, 1.0f), "HD PBR Textures (%d)", (int)hdLib.size());
          static int hdCatIdx = 0;
          static const char* HD_CATS[] = {"All", "Wood", "Metal", "Tiles", "Stone & Ground", "Fabric & Leather", "Misc"};
          ImGui::SetNextItemWidth(-1);
          ImGui::Combo("##hd_cat", &hdCatIdx, HD_CATS, 7);
          ImGui::BeginChild("##hd_tex_list", ImVec2(0, 145.0f * ui.uiScale), true);
          for (int hi = 0; hi < (int)hdLib.size(); hi++) {
            const auto& e = hdLib[hi];
            if (hdCatIdx > 0 && e.category != HD_CATS[hdCatIdx]) continue;
            bool isCur = (o->decSlot >= BUILTIN_DEC_COUNT && o->decSlot < TOTAL_DEC_SLOTS &&
                          texBank.decPath(o->decSlot - BUILTIN_DEC_COUNT) == e.fullPath);
            if (isCur) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.75f, 0.36f, 1.0f));
            char hlbl[96];
            std::snprintf(hlbl, sizeof(hlbl), "%s##hdtex_%d", e.name.c_str(), hi);
            if (ImGui::Selectable(hlbl, isCur)) {
              int slot = texBank.findOrAllocDecSlotForPath(state.ops, e.fullPath);
              std::string err;
              bool alreadyLoaded = (texBank.decPath(slot - BUILTIN_DEC_COUNT) == e.fullPath);
              if (alreadyLoaded || texBank.loadDecal(e.fullPath, slot, err)) {
                o->decSlot = slot;
                o->decMode = 1; // Box Triplanar
                o->decAlpha = 1.0f;
                o->roughness = e.roughness;
                o->metallic = e.metallic;
                o->col = {0.95f, 0.95f, 0.95f};
                state.commitUndo("Apply HD Texture: " + e.name);
                state.statusMsg = "Applied HD PBR texture: " + e.name;
                chg = true;
              } else {
                state.statusMsg = err;
              }
            }
            if (isCur) ImGui::PopStyleColor();
            if (ImGui::IsItemHovered()) {
              ImGui::SetTooltip("%s (%s)\nRoughness: %.2f | Metallic: %.2f", e.name.c_str(), e.category.c_str(), e.roughness, e.metallic);
            }
          }
          ImGui::EndChild();
        }

        ImGui::Spacing();
        if (ImGui::Button("+ Custom PNG / JPG...", ImVec2(-1, 0))) applyDecalToSelected(state, texBank, o);
        if (o->decSlot >= 0) {
          if (ImGui::Button("Clear Texture", ImVec2(-1, 0))) { o->decSlot = -1; state.commitUndo(); chg = true; }
          chg |= ImGui::Combo("Map", &o->decMode, DECAL_NAMES, 4);
          chg |= raySliderFloat(texBank, "Tile", o->decTile, 0.25f, 6.0f, 1.0f, state);
          chg |= raySliderFloat(texBank, "Alpha", o->decAlpha, 0.0f, 1.0f, 1.0f, state);
        }
      }
      if (chg) state.sceneDirty = state.renderDirty = true;
      if (ImGui::IsItemDeactivatedAfterEdit()) state.commitUndo();
    }

    if (ImGui::CollapsingHeader("Environment")) {
      Settings& G = state.G;
      bool r = false;
      r |= ImGui::SliderInt("Bounce", &G.bounces, 1, 8);
      r |= ImGui::SliderFloat("Sun Az", &G.az, 0.0f, 360.0f);
      r |= ImGui::SliderFloat("Sun El", &G.el, 2.0f, 89.0f);
      r |= ImGui::SliderFloat("Sun Pw", &G.sunI, 0.0f, 10.0f);
      r |= raySliderFloat(texBank, "Sun Soft", G.sunSoftness, 0.002f, 0.20f, 0.035f, state, "%.3f");
      r |= ImGui::SliderFloat("Sky", &G.sky, 0.0f, 2.5f);
      r |= ImGui::Combo("Floor", &G.groundMode, GROUND_NAMES, 6);
      if (G.groundMode == 5) r |= ImGui::ColorEdit3("Sweep", &G.backdropColor.x, ImGuiColorEditFlags_NoInputs);
      else if (G.groundMode > 1) r |= ImGui::ColorEdit3("FlrCol", &G.groundColor.x, ImGuiColorEditFlags_NoInputs);
      r |= rayToggle(texBank, "Point Light", G.ptLightOn);
      if (G.ptLightOn) {
        r |= raySliderFloat(texBank, "Light Power", G.ptLightIntensity, 0.0f, 25.0f, 6.0f, state);
        r |= rayAxisVec3("Light Pos", G.ptLightPos, 0.1f, -8.0f, 8.0f, 0.0f, state);
      }
      r |= rayToggle(texBank, "Rim Light", G.rimLightOn);
      if (G.rimLightOn) {
        r |= raySliderFloat(texBank, "Rim Power", G.rimLightIntensity, 0.0f, 25.0f, 4.0f, state);
        r |= ImGui::ColorEdit3("Rim Color", &G.rimLightColor.x, ImGuiColorEditFlags_NoInputs);
        r |= rayAxisVec3("Rim Pos", G.rimLightPos, 0.1f, -8.0f, 8.0f, 0.0f, state);
      }
      r |= rayToggle(texBank, "Use HDRI", G.useHdri);
      if (!texBank.indoorHdriPath().empty()) {
        if (ImGui::Button("Load Indoor Studio HDRI", ImVec2(-1, 0))) {
          std::string err;
          if (texBank.loadHdri(texBank.indoorHdriPath(), err)) {
            G.useHdri = true;
            state.statusMsg = "Loaded IndoorEnvironmentHDRI018.";
            r = true;
          } else {
            state.statusMsg = err;
          }
        }
      }
      if (G.useHdri) {
        r |= raySliderFloat(texBank, "HDRI Rot", G.hdriRot, 0.0f, 360.0f, 0.0f, state, "%.0f deg");
        if (ImGui::Button("Load .hdr...", ImVec2(105, 0))) {
          std::string hp = openLoadDialog("Radiance HDR (*.hdr)\0*.hdr\0All Files (*.*)\0*.*\0");
          if (!hp.empty()) {
            std::string err;
            if (texBank.loadHdri(hp, err)) { G.hdriPath = hp; state.projectDirty = true; r = true; state.statusMsg = "Loaded HDRI."; }
            else state.statusMsg = err;
          }
        }
        ImGui::SameLine();
        if (ImGui::Button("Studio HDRI", ImVec2(-1, 0))) {
          texBank.buildStudioHdri();
          G.hdriPath.clear();
          state.projectDirty = true; r = true;
          state.statusMsg = "Restored Studio HDRI.";
        }
      }
      r |= raySliderFloat(texBank, "Firefly Clamp", G.fireflyClamp, 1.0f, 50.0f, 10.0f, state);
      r |= raySliderFloat(texBank, "FOV", G.fov, 20.0f, 85.0f, 38.0f, state, "%.0f deg");
      r |= raySliderFloat(texBank, "DoF Aper", G.dofAperture, 0.0f, 0.25f, 0.0f, state);
      r |= raySliderFloat(texBank, "Focus Dist", G.dofFocus, 0.5f, 15.0f, 4.5f, state);
      r |= rayToggle(texBank, "Denoiser", G.denoiser);
      ImGui::SameLine();
      ImGui::TextDisabled(renderer.denoiserBackendName());
      static const char* TM_NAMES[] = {"ACES Filmic", "AgX", "Neutral"};
      r |= ImGui::Combo("Tone Map", &G.toneMapper, TM_NAMES, 3);
      r |= raySliderFloat(texBank, "Exposure", G.exposure, -4.0f, 4.0f, 0.0f, state, "%.2f EV");
      if (r) state.renderDirty = true;
    }

    if (ImGui::CollapsingHeader("Export")) {
      static const char* RES_LBL[] = {"Draft (64)", "Medium (128)", "Fine (192)"};
      static const int RES_VAL[] = {64, 128, 192};
      int rIdx = state.G.exportRes == 64 ? 0 : (state.G.exportRes == 192 ? 2 : 1);
      if (ImGui::Combo("Mesh", &rIdx, RES_LBL, 3)) state.G.exportRes = RES_VAL[rIdx];
      if (ImGui::Button("GLB", ImVec2(58, 0))) doExportMesh(state, texBank, 2); ImGui::SameLine();
      if (ImGui::Button("OBJ", ImVec2(58, 0))) doExportMesh(state, texBank, 0); ImGui::SameLine();
      if (ImGui::Button("STL", ImVec2(58, 0))) doExportMesh(state, texBank, 1);
      if (ImGui::Button("Save Render PNG", ImVec2(-1, 0))) {
        std::string p = openSaveDialog("PNG Image (*.png)\0*.png\0", "png", "blendray_render.png");
        if (!p.empty()) state.statusMsg = renderer.savePng(p, state.G.denoiser && !state.G.modelMode, state.G.exposure, state.G.toneMapper) ? ("Saved " + p) : "PNG save failed.";
      }
    }
    ImGui::End();
  }

  // =========================================================================
  // CENTER VIEWPORT OVERLAYS (Top-Left Res Stepper + Top-Right Space + Bottom Console)
  // =========================================================================
  ImGuiWindowFlags vpBarFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar;

  // Top-left glass viewport pill: Array Dup count + Decrease/Increase Resolution (⊖ ⊕) + PickRep
  ImGui::SetNextWindowPos(ImVec2(vpX + 10.0f, topH + 8.0f), ImGuiCond_Always);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 5.0f));
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.065f, 0.075f, 0.100f, 0.86f));
  ImGui::Begin("##vp_tl", nullptr, vpBarFlags);
  if (ImGui::SmallButton("-")) state.arrayDupCount = std::max(1, state.arrayDupCount - 1);
  ImGui::SameLine(0, 3);
  if (ImGui::SmallButton("+")) state.arrayDupCount = std::min(12, state.arrayDupCount + 1);
  ImGui::SameLine(0, 5);
  ImGui::Text("%d", state.arrayDupCount);
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("Array Duplicates count (Shift+Drag gizmo)");
  ImGui::SameLine(0, 8);
  if (iconButton(texBank, "##res_dn", 28, 17, false, "Decrease Resolution")) {
    state.G.renderScale = clampf(std::round((state.G.renderScale - 0.25f) * 4.0f) / 4.0f, 0.25f, 1.0f);
    state.renderDirty = true;
  }
  ImGui::SameLine(0, 3);
  if (iconButton(texBank, "##res_up", 29, 17, false, "Increase Resolution")) {
    state.G.renderScale = clampf(std::round((state.G.renderScale + 0.25f) * 4.0f) / 4.0f, 0.25f, 1.0f);
    state.renderDirty = true;
  }
  ImGui::SameLine(0, 5);
  ImGui::TextDisabled("%d%%", (int)std::round(state.G.renderScale * 100.0f));
  ImGui::SameLine(0, 8);
  rayCheckbox(texBank, "PickRep", state.pickReplaceOps);
  ImGui::End();

  // Top-right glass viewport pill: Local | Global | ScaleDist
  ImGui::SetNextWindowPos(ImVec2(vpX + vpW - 10.0f, topH + 8.0f), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
  ImGui::Begin("##vp_tr", nullptr, vpBarFlags);
  auto pill = [&](const char* lbl, bool on) {
    if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.90f, 0.60f, 0.29f, 0.45f));
    bool c = ImGui::SmallButton(lbl);
    if (on) ImGui::PopStyleColor();
    return c;
  };
  if (pill("Local", state.localSpace)) state.localSpace = true; ImGui::SameLine(0, 3);
  if (pill("Global", !state.localSpace)) state.localSpace = false; ImGui::SameLine(0, 6);
  if (pill("ScaleDist", state.scaleDistMode)) state.scaleDistMode = !state.scaleDistMode;
  ImGui::End();

  // Left-side On-Canvas Floating Gizmo & Shape Control Rail (always accessible on canvas!)
  ImGui::SetNextWindowPos(ImVec2(vpX + 10.0f, topH + 46.0f), ImGuiCond_Always);
  ImGui::Begin("##vp_gizmo_rail", nullptr, vpBarFlags);
  {
    const float rSz = 22.0f;
    // Transform Modes
    if (iconButton(texBank, "##cg_m", 16, rSz, state.gizmoMode == 0, "Move (W) - Drag arrows, planar squares, or center")) state.gizmoMode = 0;
    if (iconButton(texBank, "##cg_s", 17, rSz, state.gizmoMode == 1, "Scale (E) - Drag cubes or outer Uniform Scale ring")) state.gizmoMode = 1;
    if (iconButton(texBank, "##cg_r", 18, rSz, state.gizmoMode == 2, "Rotate (R) - Drag RGB rings")) state.gizmoMode = 2;
    if (iconButton(texBank, "##cg_f", 19, rSz, state.gizmoMode == 3, "Free Surface Move (G) - Slide across shapes")) state.gizmoMode = 3;

    Shape* sel = state.selected();
    if (sel) {
      ImGui::Separator();
      // Quick CSG Ops right on canvas
      for (int op = 0; op < 4; op++) {
        char id[24]; std::snprintf(id, sizeof(id), "##cg_op%d", op);
        if (iconButton(texBank, id, 10 + op, rSz, sel->op == op, CSG_NAMES[op])) {
          sel->op = op; state.commitUndo(); state.sceneDirty = state.renderDirty = true;
        }
      }
      ImGui::Separator();
      // Quick Shape Controls right on canvas
      if (iconButton(texBank, "##cg_mx", 20, rSz, sel->mirror[0], "Toggle Mirror X")) {
        sel->mirror[0] = !sel->mirror[0]; state.commitUndo(); state.sceneDirty = state.renderDirty = true;
      }
      if (iconButton(texBank, "##cg_al", 22, rSz, false, "Align Rotation to 90 deg")) {
        sel->rot.x = std::round(sel->rot.x / 90.0f) * 90.0f;
        sel->rot.y = std::round(sel->rot.y / 90.0f) * 90.0f;
        sel->rot.z = std::round(sel->rot.z / 90.0f) * 90.0f;
        state.commitUndo(); state.sceneDirty = state.renderDirty = true;
      }
      if (iconButton(texBank, "##cg_fl", 23, rSz, false, "Flip Across X")) {
        sel->pos.x = -sel->pos.x; sel->rot.y = -sel->rot.y; sel->rot.z = -sel->rot.z;
        state.commitUndo(); state.sceneDirty = state.renderDirty = true;
      }
      ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.0f, 4.0f));
      ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.5f, 0.5f));
      float railBtnW = rSz + 12.0f;
      if (ImGui::Button("Flr##cg_flr", ImVec2(railBtnW, 0.0f))) {
        float halfH = (sel->type == SHAPE_SPHERE) ? sel->size.x : sel->size.y;
        sel->pos.y = -1.0f + halfH;
        state.commitUndo(); state.sceneDirty = state.renderDirty = true;
        state.statusMsg = "Dropped to floor.";
      }
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("Drop Shape onto Floor (Y = -1.0)");
      if (ImGui::Button("Foc##cg_foc", ImVec2(railBtnW, 0.0f))) {
        focusCameraOnShape(state, sel);
      }
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("Focus Camera on Selected (F)");
      ImGui::PopStyleVar(2);
      if (iconButton(texBank, "##cg_du", 26, rSz, false, "Duplicate Selected (Ctrl+D)")) {
        int idx = state.selectedIndex();
        if (idx >= 0 && (int)state.ops.size() < MAX_GPU_SHAPES) {
          Shape cp = state.ops[idx]; cp.id = state.allocId(); cp.name += " Copy"; cp.pos.x += 0.25f;
          state.ops.insert(state.ops.begin() + idx + 1, cp); state.selId = cp.id;
          state.commitUndo(); state.sceneDirty = state.renderDirty = true;
        }
      }
      if (iconButton(texBank, "##cg_dl", 27, rSz, false, "Delete Selected (Del)")) {
        int idx = state.selectedIndex();
        if (idx >= 0) {
          state.ops.erase(state.ops.begin() + idx);
          state.selId = state.ops.empty() ? -1 : state.ops[std::min(idx, (int)state.ops.size() - 1)].id;
          state.commitUndo(); state.sceneDirty = state.renderDirty = true;
        }
      }
    }
  }
  ImGui::End();

  ImGui::PopStyleColor();
  ImGui::PopStyleVar(2);

  // Drag & Drop stroke from Stroke icon grid to 3D viewport
  if (ui.draggingStrokeType >= 0) {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::GetForegroundDrawList()->AddText(
      ImVec2(io.MousePos.x + 14, io.MousePos.y - 10),
      IM_COL32(245, 175, 85, 255),
      (std::string("Drop ") + SHAPE_NAMES[ui.draggingStrokeType]).c_str()
    );
    if (!ImGui::IsMouseDown(0)) {
      if (!io.WantCaptureMouse) {
        Vec3 ro, rd;
        rayAtPixel(io.MousePos.x, io.MousePos.y, (float)winW, (float)winH, panelOffX, state.cam, state.G.fov, state.G.ortho, ro, rd);
        PickResult pk = pickRayCpu(state.ops, ro, rd, -1, false);
        Vec3 dropPos = {0, 0, 0};
        if (pk.hit) dropPos = pk.point;
        else rayPlaneHit(ro, rd, {0, 0, 0}, {0, 1, 0}, dropPos);
        addNewShape(state, ui.draggingStrokeType, &dropPos);
        state.statusMsg = std::string("Dropped ") + SHAPE_NAMES[ui.draggingStrokeType];
      }
      ui.draggingStrokeType = -1;
    }
  }

  // ---- Bottom Console & Camera Bar (anchored cleanly inside center viewport) ----
  ImGui::SetNextWindowPos(ImVec2(vpX, disp.y - statusH), ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(vpW, statusH), ImGuiCond_Always);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 5.0f));
  ImGui::Begin("##consolebar", nullptr, colFlags | ImGuiWindowFlags_NoScrollbar);
  ImGui::SetNextItemWidth(std::min(240.0f, vpW * 0.32f));
  if (ui.fontMono) ImGui::PushFont(ui.fontMono);
  if (ImGui::InputTextWithHint("##con", "> console (preset tokamak, res 0.5)", ui.consoleBuf, sizeof(ui.consoleBuf), ImGuiInputTextFlags_EnterReturnsTrue)) {
    runConsoleCommand(state, texBank, ui.consoleBuf);
    ui.consoleBuf[0] = '\0';
  }
  if (ui.fontMono) ImGui::PopFont();
  ImGui::SameLine(0, 10);
  if (state.G.modelMode) ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.30f, 1.0f), "Model %.0f FPS", fps);
  else ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.30f, 1.0f), "%d/%d smp", renderer.frameCount(), state.G.maxSamples);
  ImGui::SameLine(0, 10);
  if (pill("Orth", state.G.ortho)) { state.G.ortho = true; state.renderDirty = true; }
  ImGui::SameLine(0, 3);
  if (pill("Pers", !state.G.ortho)) { state.G.ortho = false; state.renderDirty = true; }
  ImGui::SameLine(0, 10);
  ImGui::TextDisabled("%s", state.statusMsg.c_str());
  ImGui::End();
  ImGui::PopStyleVar();

  // ---- Unsaved Changes Confirmation Modal ----
  if (ui.showUnsavedModal) {
    ImGui::OpenPopup("Unsaved Changes##unsaved_modal");
    ui.showUnsavedModal = false;
  }
  if (ImGui::BeginPopupModal("Unsaved Changes##unsaved_modal", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::Text("Your project has unsaved changes. Save before continuing?");
    ImGui::Spacing();
    auto execPending = [&]() {
      int act = ui.pendingAction;
      std::string path = ui.pendingOpenPath;
      ui.pendingAction = 0;
      ui.pendingOpenPath.clear();
      if (act == 3) { ui.allowForceClose = true; return; }
      state.projectDirty = false;
      requestSceneTransition(ui, state, texBank, act, path, &renderer);
    };
    if (ImGui::Button("Save", ImVec2(100, 0))) {
      if (performProjectSave(ui, state, texBank, false)) {
        ImGui::CloseCurrentPopup();
        execPending();
      }
    }
    ImGui::SameLine();
    if (ImGui::Button("Don't Save", ImVec2(100, 0))) {
      ImGui::CloseCurrentPopup();
      execPending();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(90, 0))) {
      ui.pendingAction = 0;
      ui.pendingOpenPath.clear();
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }

  // ---- Crash / Autosave Recovery Prompt ----
  if (ui.showRecoveryPrompt) {
    ImGui::OpenPopup("Recover Autosave##recovery_modal");
    ui.showRecoveryPrompt = false;
  }
  if (ImGui::BeginPopupModal("Recover Autosave##recovery_modal", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::Text("An autosave recovery file was found from a previous session.");
    ImGui::TextDisabled("%s", ui.autosavePath.c_str());
    ImGui::Spacing();
    if (ImGui::Button("Recover Project", ImVec2(140, 0))) {
      std::string err;
      if (loadProjectFile(ui.autosavePath, state, texBank, err)) {
        applyRayFieldTheme(state.G.darkTheme);
        ui.currentProjectPath.clear();
        state.projectDirty = true;
        ui.autosaveDirty = false;
        ui.suppressDirtyMark = true;
        state.statusMsg = "Recovered autosave project.";
      } else {
        state.statusMsg = "Recovery failed: " + err;
      }
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Discard", ImVec2(100, 0))) {
      DeleteFileA(ui.autosavePath.c_str());
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }

  // ---- GPU Driver Reset Recovery Modal ----
  if (renderer.gpuResetOccurred()) {
    ImGui::SetNextWindowPos(ImVec2(disp.x * 0.5f, disp.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(420, 0), ImGuiCond_Always);
    if (ImGui::Begin("GPU Driver Reset##gpu_reset_dlg", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize)) {
      ImGui::TextColored(ImVec4(1.0f, 0.42f, 0.35f, 1.0f), "GPU driver reset, reduce quality settings or resolution");
      ImGui::TextWrapped("Rendering was halted after a graphics driver reset to prevent further instability. Lower Render Scale, Bounces, or Tile Budget, then restart the renderer.");
      ImGui::Spacing();
      if (ImGui::Button("Reduce Quality & Restart Renderer", ImVec2(-1, 0))) {
        state.G.renderScale = std::min(state.G.renderScale, 0.5f);
        state.G.tileBudgetMs = std::min(state.G.tileBudgetMs, 150.0f);
        state.G.bounces = std::min(state.G.bounces, 2);
        std::string rErr;
        if (renderer.restart(rErr)) {
          state.sceneDirty = state.renderDirty = true;
          state.statusMsg = "Renderer restarted cleanly.";
        } else {
          state.statusMsg = "Renderer restart failed: " + rErr;
        }
      }
      if (ImGui::Button("Restart Renderer (Keep Settings)", ImVec2(-1, 0))) {
        std::string rErr;
        if (renderer.restart(rErr)) {
          state.sceneDirty = state.renderDirty = true;
          state.statusMsg = "Renderer restarted.";
        } else {
          state.statusMsg = "Renderer restart failed: " + rErr;
        }
      }
    }
    ImGui::End();
  }

  // ---- Settings Modal ----
  if (ui.showSettings) {
    ImGui::SetNextWindowSize(ImVec2(440, 320), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("BlendRay Settings", &ui.showSettings)) {
      ImGui::SliderFloat("Render Scale", &state.G.renderScale, 0.25f, 1.0f);
      ImGui::SliderInt("Max Samples", &state.G.maxSamples, 32, 4096);
      ImGui::SliderFloat("Tile Budget (ms)", &state.G.tileBudgetMs, 50.0f, 500.0f, "%.0f ms");
      ImGui::Checkbox("Interactive Fast Preview", &state.G.interactivePreview);
      ImGui::Checkbox("Edge-Aware Denoiser", &state.G.denoiser);
      ImGui::Checkbox("Show Gizmos", &state.G.showGizmos);
      if (ImGui::Checkbox("Dark Theme", &state.G.darkTheme)) applyRayFieldTheme(state.G.darkTheme);
    }
    ImGui::End();
  }

  // ---- 3D Viewport Right-Click Context Menu ----
  if (ui.openViewportMenu) {
    ImGui::OpenPopup("##vp_ctx");
    ui.openViewportMenu = false;
  }
  if (ImGui::BeginPopup("##vp_ctx")) {
    if (ui.ctxHitShape && state.selected()) {
      ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.30f, 1.0f), "%s", state.selected()->name.c_str());
      ImGui::Separator();
      drawShapeContextItems(ui, state, texBank, state.selectedIndex());
    } else {
      ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.30f, 1.0f), "Viewport");
      ImGui::Separator();
      if (ImGui::BeginMenu("Add Shape Here")) {
        static const int ADD_T[] = {SHAPE_SPHERE, SHAPE_BOX, SHAPE_TORUS, SHAPE_CYLINDER, SHAPE_CAPSULE, SHAPE_CONE, SHAPE_TRAPEZOID, SHAPE_CURVE, SHAPE_POLYGON, SHAPE_HELIX, SHAPE_SWEEP, SHAPE_GROUP};
        for (int t : ADD_T) {
          if (ImGui::MenuItem(SHAPE_NAMES[t])) addNewShape(state, t, &ui.ctxDropPos);
        }
        ImGui::Separator();
        if (ImGui::MenuItem("3D Text")) addTextShape(state, texBank, &ui.ctxDropPos);
        if (ImGui::MenuItem("Import Transparent PNG...")) importPngShape(state, texBank);
        ImGui::EndMenu();
      }
      char ctxSchemLbl[64];
      std::snprintf(ctxSchemLbl, sizeof(ctxSchemLbl), "Add Schematic Here (%d)###ctx_add_schem", totalSchematicCount());
      if (ImGui::BeginMenu(ctxSchemLbl)) {
        int totSchem = totalSchematicCount();
        for (int c = 0; c < SCHEMATIC_CAT_COUNT; c++) {
          if (ImGui::BeginMenu(SCHEMATIC_CATEGORIES[c])) {
            for (int i = 0; i < totSchem; i++) {
              if (schematicCatIdx(i) == c) {
                char itemLbl[96];
                std::snprintf(itemLbl, sizeof(itemLbl), "%s##schem_ctx_%d", schematicName(i), i);
                if (ImGui::MenuItem(itemLbl)) {
                  Vec3 drop = {ui.ctxDropPos.x, 0.0f, ui.ctxDropPos.z};
                  spawnSchematic(state, i, drop);
                }
              }
            }
            ImGui::EndMenu();
          }
        }
        ImGui::EndMenu();
      }
      if (ImGui::BeginMenu("Camera View")) {
        if (ImGui::MenuItem("Front")) { state.cam.yaw = 0.0f; state.cam.pitch = 0.02f; state.renderDirty = true; }
        if (ImGui::MenuItem("Side"))  { state.cam.yaw = 1.570796f; state.cam.pitch = 0.02f; state.renderDirty = true; }
        if (ImGui::MenuItem("Top"))   { state.cam.yaw = 0.0f; state.cam.pitch = 1.48f; state.renderDirty = true; }
        if (ImGui::MenuItem("Reset Isometric")) { state.cam.yaw = 0.58f; state.cam.pitch = 0.34f; state.cam.dist = 5.2f; state.cam.target = {0,0,0}; state.renderDirty = true; }
        ImGui::Separator();
        if (ImGui::MenuItem("Toggle Ortho / Persp", "O", state.G.ortho)) { state.G.ortho = !state.G.ortho; state.renderDirty = true; }
        ImGui::EndMenu();
      }
      if (ImGui::MenuItem(state.G.modelMode ? "Switch to Render Mode" : "Switch to Model Mode", "M")) {
        state.G.modelMode = !state.G.modelMode; state.renderDirty = true;
      }
      if (ImGui::MenuItem("Unhide All Strokes")) {
        for (auto& s : state.ops) s.vis = true;
        state.commitUndo(); state.sceneDirty = state.renderDirty = true;
      }
    }
    ImGui::EndPopup();
  }

  // F2 keyboard shortcut to rename currently selected group, shape/stroke, or imported mesh
  if (!ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F2, false)) {
    if (Shape* s = state.selected()) beginInlineRename(ui, s->id, s->name, false);
    else if (ImportedMesh* m = state.selectedMesh()) beginInlineRename(ui, m->id, m->name, true);
  }

  // Optional Floating History Window (View -> History Window or Scene -> History -> Popout)
  if (ui.showHistoryWindow) {
    ImGui::SetNextWindowSize(ImVec2(280.0f * ui.uiScale, 360.0f * ui.uiScale), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("History##floating_hist", &ui.showHistoryWindow)) {
      ImGui::TextDisabled("Click any step to jump directly to that state.");
      drawHistoryList(ui, state, -1.0f);
    }
    ImGui::End();
  }

  // Interactive Scene Editor Window (Hierarchical Outliner, Search, Drag-Reparent, Instancing, Solo/Bulk)
  if (ui.showSceneEditor) {
    ImGui::SetNextWindowSize(ImVec2(420.0f * ui.uiScale, 520.0f * ui.uiScale), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Scene Editor##scene_ed", &ui.showSceneEditor)) {
      // Scene stats & GPU slot budget
      int nGrp = 0, nInst = 0, nLeaf = 0;
      for (const auto& s : state.ops) {
        if (s.type == SHAPE_GROUP) nGrp++;
        else if (s.type == SHAPE_INSTANCE) nInst++;
        else nLeaf++;
      }
      int flatSlots = (int)flattenScene(state.ops).size();
      ImGui::TextDisabled("Groups: %d  |  Instances: %d  |  Strokes: %d  |  GPU Slots: %d/%d",
                          nGrp, nInst, nLeaf, flatSlots, MAX_GPU_SHAPES);

      // Search filter
      ImGui::SetNextItemWidth(-64.0f * ui.uiScale);
      ImGui::InputTextWithHint("##se_filter", "Filter by name or type...", ui.sceneEditorFilter, sizeof(ui.sceneEditorFilter));
      ImGui::SameLine(0, 4);
      if (ImGui::SmallButton("Clear##se_clr")) ui.sceneEditorFilter[0] = '\0';

      // Quick toolbar
      if (ImGui::SmallButton("+ Group##se")) addNewShape(state, SHAPE_GROUP);
      ImGui::SameLine(0, 4);
      if (ImGui::SmallButton("+ Polygon##se")) addNewShape(state, SHAPE_POLYGON);
      ImGui::SameLine(0, 4);
      Shape* selObj = state.selected();
      bool canInst = (selObj && selObj->type == SHAPE_GROUP);
      if (!canInst) ImGui::BeginDisabled();
      if (ImGui::SmallButton("+ Instance##se") && canInst) createGroupInstance(state, selObj->id);
      if (!canInst) ImGui::EndDisabled();
      ImGui::SameLine(0, 4);
      if (ImGui::SmallButton("Show All##se")) {
        for (auto& s : state.ops) s.vis = true;
        state.commitUndo("Show All Strokes");
        state.sceneDirty = state.renderDirty = true;
      }
      ImGui::SameLine(0, 4);
      if (ImGui::SmallButton("Solo##se") && selObj) {
        std::vector<int> keep;
        if (selObj->type == SHAPE_GROUP) collectGroupDescendants(state.ops, selObj->id, keep);
        for (int i = 0; i < (int)state.ops.size(); i++) {
          bool k = (state.ops[i].id == selObj->id);
          for (int di : keep) if (di == i) k = true;
          state.ops[i].vis = k;
        }
        state.commitUndo("Solo " + selObj->name);
        state.sceneDirty = state.renderDirty = true;
      }

      // Drop target bar to unparent to root
      ImGui::Button("Drop Stroke Here -> Unparent to Root", ImVec2(-1, 0));
      if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("BRAY_SHAPE_ID")) {
          int movedId = *(const int*)pl->Data;
          for (auto& s : state.ops) {
            if (s.id == movedId && s.parentId >= 0) {
              s.parentId = -1;
              state.commitUndo("Unparent " + s.name);
              state.sceneDirty = state.renderDirty = true;
              break;
            }
          }
        }
        ImGui::EndDragDropTarget();
      }

      // Lowercase filter helper
      std::string flt = ui.sceneEditorFilter;
      for (char& c : flt) c = (char)std::tolower((unsigned char)c);
      auto matchesFilter = [&](const Shape& s) -> bool {
        if (flt.empty()) return true;
        std::string lo = s.name + " " + SHAPE_NAMES[std::clamp(s.type, 0, 18)];
        for (char& c : lo) c = (char)std::tolower((unsigned char)c);
        return lo.find(flt) != std::string::npos;
      };
      auto isDescendantOf = [&](int candidateChildId, int ancestorId) -> bool {
        int pid = candidateChildId;
        for (int d = 0; pid >= 0 && d < 16; d++) {
          if (pid == ancestorId) return true;
          const Shape* cur = nullptr;
          for (const auto& s : state.ops) if (s.id == pid) { cur = &s; break; }
          if (!cur) break;
          pid = cur->parentId;
        }
        return false;
      };

      // Hierarchical tree
      int pendingDeleteIdx = -1;
      int pendingInstGroupId = -1;
      ImGui::BeginChild("##se_tree", ImVec2(0, 0), true);

      auto drawNode = [&](auto& self, int idx, int depth) -> void {
        if (idx < 0 || idx >= (int)state.ops.size() || depth > 8) return;
        Shape& s = state.ops[idx];
        bool isGrp = (s.type == SHAPE_GROUP);
        bool isInst = (s.type == SHAPE_INSTANCE);
        bool visMatch = matchesFilter(s);
        if (!visMatch && isGrp) {
          std::vector<int> desc;
          collectGroupDescendants(state.ops, s.id, desc);
          for (int di : desc) if (matchesFilter(state.ops[di])) { visMatch = true; break; }
        }
        if (!visMatch) return;

        ImGui::PushID(s.id);
        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_AllowOverlap;
        if (!isGrp) flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
        if (s.id == state.selId) flags |= ImGuiTreeNodeFlags_Selected;
        if (isGrp && !flt.empty()) flags |= ImGuiTreeNodeFlags_DefaultOpen;

        std::string rowLbl = s.name;
        if (isInst) {
          std::string tn = "?";
          for (const auto& g : state.ops) if (g.id == s.instanceOf) { tn = g.name; break; }
          rowLbl += "  [INST -> " + tn + "]";
        } else if (!isGrp) {
          rowLbl += std::string("  (") + SHAPE_NAMES[std::clamp(s.type, 0, 18)] + ")";
          if (s.op != CSG_UNION) rowLbl += std::string(" ") + CSG_SHORT[s.op];
        }

        if (isGrp) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.72f, 0.36f, 1.0f));
        else if (isInst) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.38f, 0.85f, 0.96f, 1.0f));
        else if (!s.vis) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.50f, 0.52f, 0.58f, 0.7f));

        bool open = ImGui::TreeNodeEx("##tn", flags, "%s", rowLbl.c_str());
        if (isGrp || isInst || !s.vis) ImGui::PopStyleColor();

        if (ImGui::IsItemClicked(0)) {
          state.selId = s.id; state.selMeshId = -1;
          if (ImGui::IsMouseDoubleClicked(0)) beginInlineRename(ui, s.id, s.name, false);
        }
        if (ImGui::BeginPopupContextItem("##se_ctx")) {
          drawShapeContextItems(ui, state, texBank, idx);
          ImGui::EndPopup();
        }
        if (ImGui::BeginDragDropSource()) {
          int dragId = s.id;
          ImGui::SetDragDropPayload("BRAY_SHAPE_ID", &dragId, sizeof(int));
          ImGui::Text("Move %s", s.name.c_str());
          ImGui::EndDragDropSource();
        }
        if (isGrp && ImGui::BeginDragDropTarget()) {
          if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("BRAY_SHAPE_ID")) {
            int movedId = *(const int*)pl->Data;
            if (movedId != s.id && !isDescendantOf(s.id, movedId)) {
              for (auto& m : state.ops) {
                if (m.id == movedId) {
                  m.parentId = s.id;
                  state.commitUndo("Parent " + m.name + " -> " + s.name);
                  state.sceneDirty = state.renderDirty = true;
                  break;
                }
              }
            }
          }
          ImGui::EndDragDropTarget();
        }

        // Right-aligned quick action buttons
        float rxBtn = ImGui::GetWindowContentRegionMax().x - (isGrp ? 98.0f : 66.0f) * ui.uiScale;
        if (rxBtn > ImGui::GetCursorPosX()) ImGui::SameLine(rxBtn);
        else ImGui::SameLine();
        if (ImGui::SmallButton(s.vis ? "V" : "-")) {
          s.vis = !s.vis; state.commitUndo(); state.sceneDirty = state.renderDirty = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle Visibility");
        ImGui::SameLine(0, 2);
        if (isGrp) {
          if (ImGui::SmallButton("+I")) pendingInstGroupId = s.id;
          if (ImGui::IsItemHovered()) ImGui::SetTooltip("Create Linked Instance");
          ImGui::SameLine(0, 2);
        }
        if (ImGui::SmallButton("F")) focusCameraOnShape(state, &s);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Focus Camera");
        ImGui::SameLine(0, 2);
        if (ImGui::SmallButton("X")) pendingDeleteIdx = idx;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Delete");

        if (isGrp && open) {
          for (int ci = 0; ci < (int)state.ops.size(); ci++) {
            if (state.ops[ci].parentId == s.id) self(self, ci, depth + 1);
          }
          ImGui::TreePop();
        }
        ImGui::PopID();
      };

      for (int i = 0; i < (int)state.ops.size(); i++) {
        bool hasGroupParent = false;
        if (state.ops[i].parentId >= 0) {
          for (const auto& p : state.ops) {
            if (p.id == state.ops[i].parentId && p.type == SHAPE_GROUP) { hasGroupParent = true; break; }
          }
        }
        if (!hasGroupParent) drawNode(drawNode, i, 0);
      }

      if (pendingInstGroupId >= 0) createGroupInstance(state, pendingInstGroupId);
      if (pendingDeleteIdx >= 0 && pendingDeleteIdx < (int)state.ops.size()) {
        state.ops.erase(state.ops.begin() + pendingDeleteIdx);
        state.selId = state.ops.empty() ? -1 : state.ops[std::min(pendingDeleteIdx, (int)state.ops.size() - 1)].id;
        state.commitUndo();
        state.sceneDirty = state.renderDirty = true;
      }

      ImGui::EndChild();
    }
    ImGui::End();
  }

  drawGizmosAndViewCube(ui, state, winW, winH, panelOffX, vpX + vpW, disp.y - statusH);
}
