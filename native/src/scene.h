#pragma once
#include "math3d.h"
#include <string>
#include <vector>
#include <cstdint>

constexpr int MAX_GPU_SHAPES = 512;
constexpr int OP_BEGIN_GROUP = 98;
constexpr int OP_END_GROUP   = 99;

enum ShapeType : int {
  SHAPE_SPHERE    = 0,
  SHAPE_BOX       = 1,
  SHAPE_TORUS     = 2,
  SHAPE_CYLINDER  = 3,
  SHAPE_CAPSULE   = 4,
  SHAPE_IMAGE     = 5,
  SHAPE_CONE      = 6,
  SHAPE_ELLIPSOID = 7,
  SHAPE_HEXPRISM  = 8,
  SHAPE_PYRAMID   = 9,
  SHAPE_TEXT      = 10,
  SHAPE_GROUP     = 11,
  SHAPE_CURVE     = 12,
  SHAPE_TRAPEZOID = 13,
  SHAPE_POLYGON   = 14, // Variable-fillet 2D extruded Polygon or open Polyline
  SHAPE_INSTANCE  = 15, // Linked Instance of a SHAPE_GROUP
  SHAPE_HELIX     = 16, // 3D Spiral / Coil / Spring Helix SDF
  SHAPE_SWEEP     = 17, // 2D Cross-Section Swept along 3D Spline Path
  SHAPE_MESH_SDF  = 18, // 3D Voxel Signed Distance Field baked from OBJ/GLB/STL
};

enum CsgOp : int {
  CSG_UNION     = 0,
  CSG_SUBTRACT  = 1,
  CSG_INTERSECT = 2,
  CSG_PAINT     = 3,
};

struct Shape {
  int id = 0;
  std::string name = "Shape";
  int type = SHAPE_SPHERE;
  int op = CSG_UNION;
  int parentId = -1;
  bool vis = true;
  bool locked = false;

  Vec3 pos = {0, 0, 0};
  Vec3 size = {0.5f, 0.5f, 0.5f};
  Vec3 rot = {0, 0, 0};
  float rnd = 0.0f;
  float k = 0.0f;

  // PBR Material (sRGB 0..1)
  Vec3 col = {0.8f, 0.8f, 0.8f};
  float roughness = 0.45f;
  float metallic = 0.0f;
  float emission = 0.0f;
  Vec3 emissiveCol = {1.0f, 0.67f, 0.27f};
  float transmission = 0.0f;
  float ior = 1.5f;
  float sss = 0.0f;
  float clearcoat = 0.0f;

  // Domain Modifiers
  bool mirror[3] = {false, false, false};
  float shell = 0.0f;
  float hole = 0.0f;
  bool chamfer = false;
  float twist = 0.0f;
  float bend = 0.0f;
  float taper = 0.0f;
  int arrayMode = 0; // 0: None, 1: Linear, 2: Radial
  int arrayCount = 3;
  float arraySpacing = 1.0f;

  // Curve / Variable-Fillet Polygon control points & per-vertex radii/fillets (3..8 points)
  int curveCount = 3;
  bool curve2D = false;
  bool polyOpen = false; // for SHAPE_POLYGON: false = closed polygon, true = open polyline
  Vec3 cp[8] = {
    {-0.75f,  0.00f, 0.0f}, {-0.25f,  0.55f, 0.0f}, { 0.25f, -0.35f, 0.0f}, { 0.75f,  0.25f, 0.0f},
    { 1.15f, -0.15f, 0.0f}, { 1.50f,  0.35f, 0.0f}, { 1.85f, -0.10f, 0.0f}, { 2.20f,  0.20f, 0.0f}
  };
  float cr[8] = {0.10f, 0.12f, 0.10f, 0.09f, 0.09f, 0.09f, 0.09f, 0.09f};

  // Linked Group Instance parameters (for SHAPE_INSTANCE)
  int instanceOf = -1;
  float instanceScale = 1.0f;

  // SDF Trim (per-shape planar slice cut: 0=Off, 1=+X, 2=-X, 3=+Y, 4=-Y, 5=+Z, 6=-Z)
  int trimAxis = 0;
  float trimOffset = 0.0f;
  float trimSmooth = 0.0f;

  // Sweep SDF cross-section profile (0=Circle, 1=Rounded Box, 2=Diamond, 3=Star, 4=Hollow Pipe, 5=Ribbon)
  int sweepProfile = 1;
  // Mesh SDF 3D voxel slot (0..3)
  int meshSdfSlot = 0;

  // L-norm Sphere Power (2.0 = Euclidean sphere) & Trapezoid Top Width / Vertex Offset
  float spherePower = 2.0f;
  float trapTopWidth = 0.0f;  // 0.0 = Triangle, >0 = Trapezoid
  float trapTopOffset = 0.0f; // horizontal shift of top edge/vertex

  // 3D Text Extrusion
  std::string textStr = "BLENDRAY";
  int fontIdx = 0;

  // Transparent PNG Extrusion & Surface Decal / Texture
  int imgSlot = 0;
  bool useImgCol = true;
  int decSlot = -1; // -1 = none, 0..9 = built-in presets, 10..17 = custom uploads
  int decMode = 1;  // 0: Planar, 1: Box, 2: Cylinder, 3: Sphere
  float decTile = 1.0f;
  float decAlpha = 1.0f;

  // Phase 1: 3D Procedural Material & Edge Wear
  int procMat = 0;      // 0: None, 1: Wood, 2: Fabric, 3: Stone, 4: Metal, 5: Painted, 6: Plastic
  float procScale = 1.0f;
  float edgeWear = 0.0f;
  float sheen = 0.0f;
};

// std430-aligned GPU struct (22 x vec4 = 352 bytes)
struct alignas(16) GpuShape {
  float posType[4];     // xyz = pos, w = type
  float sizeRnd[4];     // xyz = size, w = rnd
  float albK[4];        // rgb = linear albedo, w = smooth blend k
  float opPad[4];       // x = op, y = boundR, z = origIdx, w = imgSlot + (useImgCol?16:0)
  float matA[4];        // x = rough, y = metal, z = trans, w = ior
  float emiSss[4];      // rgb = linear emissive * power, w = sss
  float modA[4];        // x = mirrorMask, y = shell, z = twist, w = bend
  float modB[4];        // x = taper, y = arrayMode, z = arrayCount, w = arraySpacing
  float r0Coat[4];      // xyz = R col 0, w = clearcoat
  float r1Pad[4];       // xyz = R col 1, w = spherePower
  float r2Pad[4];       // xyz = R col 2, w = trapTopWidth
  float cp0R[4];        // xyz = cp[0], w = cr[0]
  float cp1R[4];        // xyz = cp[1], w = cr[1]
  float cp2R[4];        // xyz = cp[2], w = cr[2]
  float decParams[4];   // x = decSlot+1 (0=none), y = decMode, z = decTile, w = decAlpha
  float cp3R[4];        // xyz = cp[3], w = cr[3]
  float extraA[4];      // x = curveCount (3..8), y = trapTopOffset, z = hole, w = chamfer
  float cp4R[4];        // xyz = cp[4], w = cr[4]
  float cp5R[4];        // xyz = cp[5], w = cr[5]
  float cp6R[4];        // xyz = cp[6], w = cr[6]
  float cp7R[4];        // xyz = cp[7], w = cr[7]
  float procParams[4];  // x = procMat, y = procScale, z = edgeWear, w = sheen
  float trimParams[4];  // x = trimAxis (0..6), y = trimOffset, z = trimSmooth, w = sweepProfile / meshSdfSlot
};

struct Settings {
  bool modelMode = true;  // true = Model (Fast 60+ FPS Shaded), false = Render (Tiled Path Tracer)
  bool ortho = false;
  int bounces = 4;
  int maxSamples = 512;
  float az = 35.0f;
  float el = 48.0f;
  float sunI = 3.4f;
  Vec3 sunColor = {1.0f, 0.96f, 0.88f};
  float sky = 0.95f;
  int groundMode = 5;
  Vec3 groundColor = {0.28f, 0.30f, 0.34f};
  Vec3 backdropColor = {0.79f, 0.58f, 0.30f};
  float renderScale = 0.75f;
  bool interactivePreview = true;
  bool denoiser = false;
  float fov = 38.0f;
  float dofAperture = 0.0f;
  float dofFocus = 4.5f;
  bool ptLightOn = false;
  Vec3 ptLightPos = {-2.2f, 2.2f, 2.0f};
  Vec3 ptLightColor = {1.0f, 0.67f, 0.33f};
  float ptLightIntensity = 6.0f;
  float snapStep = 0.25f;
  float snapAngle = 15.0f;
  int exportRes = 128;
  bool showGizmos = true;
  bool darkTheme = true;
  float tileBudgetMs = 250.0f; // Configurable adaptive dispatch budget (hard max 500 ms)

  // Phase 1: Tone Mapping, Exposure, Firefly Clamp, Sun Softness, HDRI & Rim Light
  float exposure = 0.0f;
  int toneMapper = 0;          // 0: ACES, 1: AgX, 2: Neutral
  float fireflyClamp = 10.0f;
  float sunSoftness = 0.035f;
  bool useHdri = true;
  float hdriRot = 0.0f;
  std::string hdriPath;
  bool rimLightOn = false;
  Vec3 rimLightPos = {2.4f, 1.8f, -2.0f};
  Vec3 rimLightColor = {0.72f, 0.85f, 1.0f};
  float rimLightIntensity = 4.0f;
};

struct FlatEntry {
  int kind = 0; // 0: shape, 1: begin, 2: end
  int origIndex = -1;
  Vec3 worldPos;
  Mat3 R;
  Shape shape;
};

struct TransformClip {
  bool valid = false;
  Vec3 pos = {0,0,0};
  Vec3 rot = {0,0,0};
  Vec3 size = {0.5f,0.5f,0.5f};
  float rnd = 0.0f;
};

struct ImportedMesh {
  int id = 0;
  std::string name = "Mesh";
  std::string sourcePath;
  std::string texturePath;
  bool vis = true;
  bool referenceTint = false;
  bool missingAsset = false;

  Vec3 pos = {0.0f, -1.0f, 0.0f};
  Vec3 rot = {0.0f, 0.0f, 0.0f};
  Vec3 scale = {1.0f, 1.0f, 1.0f};

  std::vector<float> positions; // 3 * vertexCount
  std::vector<float> normals;   // 3 * vertexCount
  std::vector<float> uvs;       // 2 * vertexCount
  std::vector<float> colors;    // 4 * vertexCount (linear/sRGB vertex RGBA, default 1,1,1,1)
  std::vector<uint32_t> indices;

  Vec3 aabbMin = {0, 0, 0};
  Vec3 aabbMax = {0, 0, 0};

  int texW = 0, texH = 0;
  std::vector<uint8_t> texRgba;

  unsigned int vao = 0;
  unsigned int vbo = 0;
  unsigned int ebo = 0;
  unsigned int glTex = 0;
  bool gpuDirty = true;
};

struct MaterialClip {
  bool valid = false;
  Vec3 col = {0.8f,0.8f,0.8f};
  float roughness = 0.45f;
  float metallic = 0.0f;
  float clearcoat = 0.0f;
  float sss = 0.0f;
  float transmission = 0.0f;
  float ior = 1.5f;
  float emission = 0.0f;
  Vec3 emissiveCol = {1.0f,0.67f,0.27f};
};

struct HistoryEntry {
  std::string label;
  std::vector<Shape> ops;
  int selId = -1;
};

inline bool sameVec3(const Vec3& a, const Vec3& b, float eps = 1e-5f) {
  return std::abs(a.x - b.x) <= eps && std::abs(a.y - b.y) <= eps && std::abs(a.z - b.z) <= eps;
}

inline bool shapeEquals(const Shape& a, const Shape& b) {
  if (a.id != b.id || a.name != b.name || a.type != b.type || a.op != b.op ||
      a.parentId != b.parentId || a.vis != b.vis || a.locked != b.locked) return false;
  if (!sameVec3(a.pos, b.pos) || !sameVec3(a.size, b.size) || !sameVec3(a.rot, b.rot)) return false;
  if (std::abs(a.rnd - b.rnd) > 1e-5f || std::abs(a.k - b.k) > 1e-5f) return false;
  if (!sameVec3(a.col, b.col) || !sameVec3(a.emissiveCol, b.emissiveCol)) return false;
  if (std::abs(a.roughness - b.roughness) > 1e-5f || std::abs(a.metallic - b.metallic) > 1e-5f ||
      std::abs(a.emission - b.emission) > 1e-5f || std::abs(a.transmission - b.transmission) > 1e-5f ||
      std::abs(a.ior - b.ior) > 1e-5f || std::abs(a.sss - b.sss) > 1e-5f ||
      std::abs(a.clearcoat - b.clearcoat) > 1e-5f) return false;
  if (a.mirror[0] != b.mirror[0] || a.mirror[1] != b.mirror[1] || a.mirror[2] != b.mirror[2]) return false;
  if (std::abs(a.shell - b.shell) > 1e-5f || std::abs(a.hole - b.hole) > 1e-5f || a.chamfer != b.chamfer ||
      std::abs(a.twist - b.twist) > 1e-5f || std::abs(a.bend - b.bend) > 1e-5f || std::abs(a.taper - b.taper) > 1e-5f) return false;
  if (a.arrayMode != b.arrayMode || a.arrayCount != b.arrayCount || std::abs(a.arraySpacing - b.arraySpacing) > 1e-5f) return false;
  if (a.curveCount != b.curveCount || a.curve2D != b.curve2D || a.polyOpen != b.polyOpen) return false;
  if (a.instanceOf != b.instanceOf || std::abs(a.instanceScale - b.instanceScale) > 1e-5f) return false;
  if (a.trimAxis != b.trimAxis || std::abs(a.trimOffset - b.trimOffset) > 1e-5f ||
      std::abs(a.trimSmooth - b.trimSmooth) > 1e-5f || a.sweepProfile != b.sweepProfile ||
      a.meshSdfSlot != b.meshSdfSlot) return false;
  for (int i = 0; i < 8; i++) {
    if (!sameVec3(a.cp[i], b.cp[i]) || std::abs(a.cr[i] - b.cr[i]) > 1e-5f) return false;
  }
  if (std::abs(a.spherePower - b.spherePower) > 1e-5f ||
      std::abs(a.trapTopWidth - b.trapTopWidth) > 1e-5f ||
      std::abs(a.trapTopOffset - b.trapTopOffset) > 1e-5f) return false;
  if (a.textStr != b.textStr || a.fontIdx != b.fontIdx || a.imgSlot != b.imgSlot || a.useImgCol != b.useImgCol ||
      a.decSlot != b.decSlot || a.decMode != b.decMode || std::abs(a.decTile - b.decTile) > 1e-5f ||
      std::abs(a.decAlpha - b.decAlpha) > 1e-5f) return false;
  if (a.procMat != b.procMat || std::abs(a.procScale - b.procScale) > 1e-5f ||
      std::abs(a.edgeWear - b.edgeWear) > 1e-5f || std::abs(a.sheen - b.sheen) > 1e-5f) return false;
  return true;
}

inline bool opsEqual(const std::vector<Shape>& a, const std::vector<Shape>& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); i++) if (!shapeEquals(a[i], b[i])) return false;
  return true;
}

inline std::string describeSceneDiff(const std::vector<Shape>& prev, const std::vector<Shape>& next) {
  if (next.empty() && !prev.empty()) return "Clear Scene";
  auto findById = [](const std::vector<Shape>& v, int id) -> const Shape* {
    for (const auto& s : v) if (s.id == id) return &s;
    return nullptr;
  };
  std::vector<const Shape*> added, removed;
  for (const auto& s : next) if (!findById(prev, s.id)) added.push_back(&s);
  for (const auto& s : prev) if (!findById(next, s.id)) removed.push_back(&s);

  if (!added.empty() && removed.empty()) {
    if (added.size() == 1) return "Add " + added[0]->name;
    for (const Shape* a : added) {
      if (a->type == SHAPE_GROUP) {
        return "Add " + a->name + " (+" + std::to_string((int)added.size() - 1) + ")";
      }
    }
    return "Add " + std::to_string((int)added.size()) + " strokes";
  }
  if (!removed.empty() && added.empty()) {
    if (removed.size() == 1) return "Delete " + removed[0]->name;
    return "Delete " + std::to_string((int)removed.size()) + " strokes";
  }
  if (!added.empty() && !removed.empty()) {
    return "Replace " + std::to_string((int)removed.size()) + " -> " + std::to_string((int)added.size());
  }

  // Same IDs: check if order changed
  bool reordered = false;
  for (size_t i = 0; i < next.size(); i++) {
    if (next[i].id != prev[i].id) { reordered = true; break; }
  }
  int changedCount = 0;
  const Shape* prevOne = nullptr;
  const Shape* nextOne = nullptr;
  int resizedCount = 0;
  for (const auto& ns : next) {
    const Shape* ps = findById(prev, ns.id);
    if (ps && !shapeEquals(*ps, ns)) {
      changedCount++;
      prevOne = ps;
      nextOne = &ns;
      if (!sameVec3(ps->size, ns.size) || !sameVec3(ps->pos, ns.pos)) resizedCount++;
    }
  }
  if (changedCount == 0 && reordered) return "Reorder Strokes";
  if (changedCount > 1) {
    if (resizedCount == changedCount) return "Resize Group (" + std::to_string(changedCount) + " strokes)";
    return "Edit " + std::to_string(changedCount) + " strokes";
  }
  if (changedCount == 1 && prevOne && nextOne) {
    const std::string& nm = nextOne->name;
    if (prevOne->name != nextOne->name) return "Rename \"" + prevOne->name + "\" -> \"" + nm + "\"";
    if (prevOne->vis != nextOne->vis) return std::string(nextOne->vis ? "Show " : "Hide ") + nm;
    if (prevOne->parentId != nextOne->parentId) return "Reparent " + nm;
    if (prevOne->op != nextOne->op) return "CSG Op " + nm;
    if (!sameVec3(prevOne->pos, nextOne->pos) && sameVec3(prevOne->size, nextOne->size) && sameVec3(prevOne->rot, nextOne->rot))
      return "Move " + nm;
    if (!sameVec3(prevOne->size, nextOne->size)) return "Resize " + nm;
    if (!sameVec3(prevOne->rot, nextOne->rot)) return "Rotate " + nm;
    bool curveChg = (prevOne->curveCount != nextOne->curveCount || prevOne->curve2D != nextOne->curve2D);
    for (int i = 0; i < 8 && !curveChg; i++)
      if (!sameVec3(prevOne->cp[i], nextOne->cp[i]) || std::abs(prevOne->cr[i] - nextOne->cr[i]) > 1e-5f) curveChg = true;
    if (curveChg) return "Edit Curve " + nm;
    if (!sameVec3(prevOne->col, nextOne->col) ||
        std::abs(prevOne->roughness - nextOne->roughness) > 1e-5f ||
        std::abs(prevOne->metallic - nextOne->metallic) > 1e-5f ||
        std::abs(prevOne->emission - nextOne->emission) > 1e-5f ||
        std::abs(prevOne->transmission - nextOne->transmission) > 1e-5f ||
        std::abs(prevOne->sss - nextOne->sss) > 1e-5f ||
        std::abs(prevOne->clearcoat - nextOne->clearcoat) > 1e-5f ||
        prevOne->procMat != nextOne->procMat || prevOne->decSlot != nextOne->decSlot)
      return "Material " + nm;
    return "Modify " + nm;
  }
  return "Edit Scene";
}

struct SceneState {
  std::vector<Shape> ops;
  int selId = -1;
  int nextUid = 1;
  std::vector<ImportedMesh> importedMeshes;
  int selMeshId = -1;
  Settings G;
  Camera cam;
  int gizmoMode = 0;         // 0: Move, 1: Scale, 2: Rotate, 3: Free Surface Move
  bool localSpace = false;   // false: Global, true: Local (Stroke-level transform)
  bool scaleDistMode = false;// true: Scale transforms positions only (around pivot)
  bool pickReplaceOps = true;// enable/disable selecting Subtract/Paint/Intersect strokes
  int arrayDupCount = 1;     // [Number] on top bar for Shift+Gizmo array duplicates
  TransformClip clipboard;
  MaterialClip matClipboard;

  // History timeline (current state is history[historyIdx])
  std::vector<HistoryEntry> history;
  int historyIdx = -1;
  std::vector<Shape> lastSnap;

  bool sceneDirty = true;
  bool renderDirty = true;
  bool projectDirty = false;
  std::string statusMsg = "Ready";

  int allocId() { return nextUid++; }

  Shape* selected() {
    for (auto& s : ops) if (s.id == selId) return &s;
    return nullptr;
  }

  ImportedMesh* selectedMesh() {
    for (auto& m : importedMeshes) if (m.id == selMeshId) return &m;
    return nullptr;
  }

  int selectedIndex() const {
    for (int i = 0; i < (int)ops.size(); i++) if (ops[i].id == selId) return i;
    return -1;
  }

  bool canUndo() const { return historyIdx > 0; }
  bool canRedo() const { return historyIdx >= 0 && historyIdx + 1 < (int)history.size(); }

  void resetHistory(const std::string& initLabel = "Initial Scene") {
    history.clear();
    history.push_back({initLabel, ops, selId});
    historyIdx = 0;
    lastSnap = ops;
  }

  void commitUndo(const std::string& customLabel = "") {
    if (history.empty()) {
      history.push_back({"Initial Scene", lastSnap, selId});
      historyIdx = 0;
    }
    if (opsEqual(lastSnap, ops)) return;
    std::string lbl = customLabel.empty() ? describeSceneDiff(lastSnap, ops) : customLabel;
    if (historyIdx + 1 < (int)history.size()) {
      history.erase(history.begin() + historyIdx + 1, history.end());
    }
    history.push_back({lbl, ops, selId});
    constexpr size_t MAX_HIST = 100;
    if (history.size() > MAX_HIST) {
      history.erase(history.begin());
    }
    historyIdx = (int)history.size() - 1;
    lastSnap = ops;
  }

  bool jumpToHistory(int targetIdx) {
    if (targetIdx < 0 || targetIdx >= (int)history.size() || targetIdx == historyIdx) return false;
    historyIdx = targetIdx;
    ops = history[historyIdx].ops;
    selId = history[historyIdx].selId;
    lastSnap = ops;
    if (!selected() && !ops.empty()) selId = ops[0].id;
    sceneDirty = renderDirty = true;
    statusMsg = "History: " + history[historyIdx].label;
    return true;
  }

  bool undo() {
    return canUndo() ? jumpToHistory(historyIdx - 1) : false;
  }

  bool redo() {
    return canRedo() ? jumpToHistory(historyIdx + 1) : false;
  }

  static Vec3 hexCol(uint32_t hex) {
    return {((hex >> 16) & 255) / 255.0f, ((hex >> 8) & 255) / 255.0f, (hex & 255) / 255.0f};
  }

  Shape mk(const std::string& name, int type) {
    Shape s;
    s.id = allocId();
    s.name = name;
    s.type = type;
    return s;
  }

  void loadPresetBug() {
    ops.clear();
    auto add = [&](Shape s) { ops.push_back(s); };
    { auto s = mk("Body Lower", SHAPE_ELLIPSOID); s.pos={0,-0.25f,0}; s.size={0.62f,0.44f,0.58f}; s.col=hexCol(0x7da12f); s.roughness=0.34f; s.sss=0.55f; s.clearcoat=0.35f; add(s); }
    { auto s = mk("Body Mid", SHAPE_ELLIPSOID); s.pos={0,0.14f,0}; s.size={0.56f,0.34f,0.52f}; s.k=0.14f; s.col=hexCol(0x90b83a); s.roughness=0.34f; s.sss=0.55f; s.clearcoat=0.35f; add(s); }
    { auto s = mk("Head", SHAPE_ELLIPSOID); s.pos={0,0.62f,0.04f}; s.size={0.54f,0.48f,0.50f}; s.k=0.18f; s.col=hexCol(0xa4ca44); s.roughness=0.32f; s.sss=0.60f; s.clearcoat=0.35f; add(s); }
    { auto s = mk("Belly Paint", SHAPE_SPHERE); s.op=CSG_PAINT; s.pos={0,-0.32f,0.35f}; s.size={0.36f,0.36f,0.36f}; s.k=0.35f; s.col=hexCol(0xc7df6b); s.roughness=0.30f; s.sss=0.65f; add(s); }
    { auto s = mk("Snout", SHAPE_CYLINDER); s.pos={0,0.32f,0.52f}; s.rot={98,0,0}; s.size={0.16f,0.16f,0.5f}; s.taper=-0.45f; s.k=0.08f; s.col=hexCol(0x84a832); s.roughness=0.34f; s.sss=0.5f; s.clearcoat=0.3f; add(s); }
    { auto s = mk("Mouth Hole", SHAPE_SPHERE); s.op=CSG_SUBTRACT; s.pos={0,0.28f,0.66f}; s.size={0.14f,0.14f,0.14f}; s.k=0.04f; s.col=hexCol(0x2d3a12); s.roughness=0.6f; add(s); }
    { auto s = mk("Drool Drop", SHAPE_CURVE); s.pos={0,0.08f,0.62f}; s.cp[0]={0,0.16f,0}; s.cp[1]={0,0.02f,0.02f}; s.cp[2]={0,-0.14f,0}; s.cr[0]=0.02f; s.cr[1]=0.035f; s.cr[2]=0.055f; s.col=hexCol(0xe8f7ff); s.roughness=0.04f; s.transmission=0.9f; s.ior=1.38f; s.clearcoat=1.0f; add(s); }
    { auto s = mk("Eyes Base", SHAPE_SPHERE); s.pos={0.27f,0.66f,0.40f}; s.size={0.27f,0.27f,0.27f}; s.col=hexCol(0xff8a3d); s.roughness=0.12f; s.clearcoat=0.95f; s.sss=0.35f; s.mirror[0]=true; add(s); }
    { auto s = mk("Eye Glow Paint", SHAPE_SPHERE); s.op=CSG_PAINT; s.pos={0.27f,0.72f,0.56f}; s.size={0.16f,0.16f,0.16f}; s.k=0.18f; s.col=hexCol(0xffe28a); s.roughness=0.1f; s.clearcoat=1.0f; s.mirror[0]=true; add(s); }
    { auto s = mk("Pupil Paint", SHAPE_SPHERE); s.op=CSG_PAINT; s.pos={0.24f,0.68f,0.66f}; s.size={0.075f,0.075f,0.075f}; s.k=0.02f; s.col=hexCol(0x141318); s.roughness=0.04f; s.clearcoat=1.0f; s.mirror[0]=true; add(s); }
    { auto s = mk("Antennae", SHAPE_CURVE); s.pos={0.16f,1.04f,0.06f}; s.cp[0]={0,0,0}; s.cp[1]={0.08f,0.34f,0.06f}; s.cp[2]={0.30f,0.28f,0.14f}; s.cr[0]=0.048f; s.cr[1]=0.035f; s.cr[2]=0.068f; s.k=0.06f; s.col=hexCol(0xa4ca44); s.roughness=0.3f; s.sss=0.6f; s.clearcoat=0.35f; s.mirror[0]=true; add(s); }
    { auto s = mk("Upper Arms", SHAPE_CURVE); s.pos={0.44f,0.18f,0.14f}; s.cp[0]={0,0,0}; s.cp[1]={0.22f,-0.18f,0.16f}; s.cp[2]={0.38f,0.04f,0.28f}; s.cr[0]=0.05f; s.cr[1]=0.04f; s.cr[2]=0.055f; s.k=0.05f; s.col=hexCol(0x7da12f); s.roughness=0.35f; s.sss=0.5f; s.mirror[0]=true; add(s); }
    { auto s = mk("Lower Arms", SHAPE_CURVE); s.pos={0.46f,-0.12f,0.12f}; s.cp[0]={0,0,0}; s.cp[1]={0.20f,-0.16f,0.14f}; s.cp[2]={0.36f,0.02f,0.24f}; s.cr[0]=0.05f; s.cr[1]=0.04f; s.cr[2]=0.055f; s.k=0.05f; s.col=hexCol(0x75992a); s.roughness=0.35f; s.sss=0.5f; s.mirror[0]=true; add(s); }
    { auto s = mk("Legs", SHAPE_CURVE); s.pos={0.22f,-0.60f,0.0f}; s.cp[0]={0,0,0}; s.cp[1]={0.08f,-0.22f,-0.04f}; s.cp[2]={0.14f,-0.36f,0.12f}; s.cr[0]=0.055f; s.cr[1]=0.042f; s.cr[2]=0.05f; s.k=0.05f; s.col=hexCol(0x698b24); s.roughness=0.38f; s.sss=0.4f; s.mirror[0]=true; add(s); }
    { auto s = mk("Wings", SHAPE_ELLIPSOID); s.pos={0.58f,0.52f,-0.44f}; s.rot={-18,-28,-32}; s.size={0.44f,0.18f,0.04f}; s.col=hexCol(0xeef5ff); s.roughness=0.12f; s.transmission=0.78f; s.ior=1.32f; s.clearcoat=0.9f; s.mirror[0]=true; add(s); }

    G.groundMode = 5;
    G.backdropColor = hexCol(0xc9934c);
    G.sunI = 3.4f; G.az = 35.0f; G.el = 48.0f; G.sky = 0.95f;
    cam = {0.38f, 0.14f, 4.5f, {0.0f, 0.15f, 0.0f}};
    selId = ops[0].id;
    resetHistory("Preset: Bug");
    sceneDirty = renderDirty = true;
  }

  void loadPresetCube() {
    ops.clear();
    auto add = [&](Shape s) { ops.push_back(s); };
    { auto s = mk("Cube", SHAPE_BOX); s.size={0.8f,0.8f,0.8f}; s.rnd=0.06f; s.col=hexCol(0xd8704a); s.roughness=0.35f; add(s); }
    { auto s = mk("Sphere Trim", SHAPE_SPHERE); s.op=CSG_INTERSECT; s.size={1.05f,0.5f,0.5f}; s.k=0.1f; s.col=hexCol(0xd8704a); s.roughness=0.35f; add(s); }
    { auto s = mk("Hole X", SHAPE_CYLINDER); s.op=CSG_SUBTRACT; s.size={0.35f,1.2f,0.5f}; s.rot={0,0,90}; s.k=0.05f; s.col=hexCol(0x2b303a); add(s); }
    { auto s = mk("Hole Y", SHAPE_CYLINDER); s.op=CSG_SUBTRACT; s.size={0.35f,1.2f,0.5f}; s.k=0.05f; s.col=hexCol(0x2b303a); add(s); }
    { auto s = mk("Gold Ring", SHAPE_TORUS); s.size={1.3f,0.075f,0.5f}; s.col=hexCol(0xe8b954); s.roughness=0.18f; s.metallic=0.92f; add(s); }
    G.groundMode = 1;
    cam = {0.78f, 0.34f, 5.2f, {0,0,0}};
    selId = ops[0].id;
    resetHistory("Preset: Cube");
    sceneDirty = renderDirty = true;
  }

  void loadPresetGlass() {
    ops.clear();
    auto add = [&](Shape s) { ops.push_back(s); };
    { auto s = mk("Pedestal", SHAPE_CYLINDER); s.pos={0,-0.75f,0}; s.size={1.4f,0.25f,0.5f}; s.col=hexCol(0x2a2e38); s.roughness=0.25f; s.metallic=0.2f; add(s); }
    { auto s = mk("Glass Orb", SHAPE_SPHERE); s.pos={0,0.15f,0}; s.size={0.65f,0.5f,0.5f}; s.col=hexCol(0xdff4ff); s.roughness=0.04f; s.transmission=0.92f; s.ior=1.48f; add(s); }
    { auto s = mk("Core Glow", SHAPE_SPHERE); s.pos={0,0.15f,0}; s.size={0.22f,0.5f,0.5f}; s.col=hexCol(0xffaa44); s.emission=6.0f; s.emissiveCol=hexCol(0xff9933); add(s); }
    { auto s = mk("Orbiting Pillars", SHAPE_HEXPRISM); s.pos={1.1f,-0.1f,0}; s.size={0.14f,0.45f,0.5f}; s.rnd=0.02f; s.col=hexCol(0xc8d2de); s.roughness=0.2f; s.metallic=0.85f; s.arrayMode=2; s.arrayCount=6; add(s); }
    G.groundMode = 3;
    cam = {0.65f, 0.30f, 5.0f, {0,-0.1f,0}};
    selId = ops[0].id;
    resetHistory("Preset: Glass");
    sceneDirty = renderDirty = true;
  }

  void loadPresetArch() {
    ops.clear();
    auto add = [&](Shape s) { ops.push_back(s); };
    auto grp = mk("Archway Group", SHAPE_GROUP);
    int gId = grp.id;
    add(grp);
    { auto s = mk("Base Wall", SHAPE_BOX); s.parentId=gId; s.pos={0,-0.1f,0}; s.size={1.2f,0.9f,0.35f}; s.rnd=0.03f; s.col=hexCol(0xdfd6c7); s.roughness=0.65f; add(s); }
    { auto s = mk("Arch Cutout", SHAPE_CAPSULE); s.parentId=gId; s.op=CSG_SUBTRACT; s.pos={0,-0.45f,0}; s.size={0.48f,0.38f,0.5f}; s.k=0.04f; s.col=hexCol(0x3a3f4a); add(s); }
    { auto s = mk("Gold Trim", SHAPE_TORUS); s.parentId=gId; s.pos={0,-0.05f,0.32f}; s.rot={90,0,0}; s.size={0.54f,0.05f,0.5f}; s.col=hexCol(0xe5a94c); s.roughness=0.22f; s.metallic=0.88f; add(s); }
    { auto s = mk("Twin Columns", SHAPE_CYLINDER); s.pos={1.35f,-0.05f,0.1f}; s.size={0.18f,0.95f,0.5f}; s.col=hexCol(0xe6dfd3); s.roughness=0.5f; s.mirror[0]=true; add(s); }
    { auto s = mk("Capitals", SHAPE_PYRAMID); s.pos={1.35f,0.9f,0.1f}; s.size={0.28f,0.35f,0.5f}; s.col=hexCol(0xe5a94c); s.roughness=0.25f; s.metallic=0.85f; s.mirror[0]=true; add(s); }
    { auto s = mk("Dome", SHAPE_SPHERE); s.pos={0,0.85f,0}; s.size={0.65f,0.5f,0.5f}; s.col=hexCol(0x3c527a); s.roughness=0.3f; s.metallic=0.35f; add(s); }
    G.groundMode = 1;
    cam = {0.48f, 0.24f, 5.8f, {0,0.1f,0}};
    selId = ops[0].id;
    resetHistory("Preset: Arch");
    sceneDirty = renderDirty = true;
  }

  void loadPresetTokamak() {
    ops.clear();
    auto add = [&](Shape s) { ops.push_back(s); };
    // Central solenoid column with chamfered cap
    { auto s = mk("Central Core", SHAPE_CYLINDER); s.pos={0,0,0}; s.size={0.28f,0.92f,0.5f}; s.hole=0.12f; s.col=hexCol(0x6c7c8e); s.roughness=0.35f; s.metallic=0.65f; add(s); }
    { auto s = mk("Top Cap", SHAPE_HEXPRISM); s.pos={0,0.92f,0}; s.size={0.44f,0.14f,0.5f}; s.taper=-0.4f; s.k=0.06f; s.chamfer=true; s.col=hexCol(0x7d98a1); s.roughness=0.3f; s.metallic=0.7f; s.mirror[1]=true; add(s); }
    // Glowing plasma torus
    { auto s = mk("Plasma Core", SHAPE_TORUS); s.pos={0,0,0}; s.size={0.78f,0.28f,0.5f}; s.col=hexCol(0xd472c8); s.roughness=0.25f; s.emission=1.8f; s.emissiveCol=hexCol(0xc964d8); s.sss=0.5f; add(s); }
    // Vacuum chamber cutaway (half-open)
    { auto s = mk("Chamber Shell", SHAPE_TORUS); s.pos={0,0,0}; s.size={0.78f,0.44f,0.5f}; s.shell=0.06f; s.col=hexCol(0x7a8999); s.roughness=0.32f; s.metallic=0.75f; add(s); }
    { auto s = mk("Cutaway Box", SHAPE_BOX); s.op=CSG_SUBTRACT; s.pos={0.0f,0.0f,0.9f}; s.size={0.95f,0.8f,0.85f}; s.col=hexCol(0x4b5663); add(s); }
    // Radial Toroidal Field Coils (copper D-rings)
    { auto s = mk("TF Coils", SHAPE_BOX); s.pos={0.82f,0,0}; s.size={0.56f,0.95f,0.09f}; s.rnd=0.03f; s.col=hexCol(0xa36c63); s.roughness=0.38f; s.metallic=0.55f; s.arrayMode=2; s.arrayCount=6; add(s); }
    { auto s = mk("TF Cutout", SHAPE_BOX); s.op=CSG_SUBTRACT; s.pos={0.82f,0,0}; s.size={0.38f,0.74f,0.18f}; s.rnd=0.02f; s.col=hexCol(0x6e4741); s.arrayMode=2; s.arrayCount=6; add(s); }
    // Poloidal outer rings
    { auto s = mk("PF Rings", SHAPE_TORUS); s.pos={0,0.42f,0}; s.size={1.48f,0.10f,0.5f}; s.col=hexCol(0x5c6b7a); s.roughness=0.36f; s.metallic=0.6f; s.mirror[1]=true; add(s); }

    G.groundMode = 2;
    G.groundColor = hexCol(0x1f232b);
    cam = {0.58f, 0.36f, 5.4f, {0, 0.0f, 0}};
    selId = ops[0].id;
    resetHistory("Preset: Tokamak");
    sceneDirty = renderDirty = true;
  }
};

inline float estimateBoundR(const Shape& o) {
  if (o.arrayMode > 0 || std::abs(o.twist) > 0.001f || std::abs(o.bend) > 0.001f || std::abs(o.taper) > 0.001f)
    return 1e5f;
  float r = vLen(o.size);
  if (o.type == SHAPE_SPHERE) r = o.size.x;
  else if (o.type == SHAPE_TORUS) r = o.size.x + o.size.y;
  else if (o.type == SHAPE_CAPSULE) r = o.size.x + o.size.y;
  else if (o.type == SHAPE_CYLINDER || o.type == SHAPE_CONE || o.type == SHAPE_HEXPRISM || o.type == SHAPE_PYRAMID)
    r = std::hypot(o.size.x, o.size.y);
  else if (o.type == SHAPE_CURVE || o.type == SHAPE_SWEEP) {
    int n = std::clamp(o.curveCount, 3, 8);
    r = 0.0f;
    for (int i = 0; i < n; i++) r = std::max(r, vLen(o.cp[i]) + o.cr[i] * 1.4f);
    if (n >= 4) r = r * 1.25f + 0.25f;
  }
  else if (o.type == SHAPE_HELIX) {
    r = std::hypot(o.size.x + o.size.z, o.size.y + o.size.z);
  }
  else if (o.type == SHAPE_MESH_SDF) {
    r = vLen(o.size) * 1.15f;
  }
  else if (o.type == SHAPE_POLYGON) {
    int n = std::clamp(o.curveCount, 3, 8);
    float maxXY = 0.0f;
    for (int i = 0; i < n; i++) maxXY = std::max(maxXY, std::hypot(o.cp[i].x, o.cp[i].y));
    float extra = o.polyOpen ? std::max(0.02f, o.size.x) : 0.0f;
    r = std::hypot(maxXY + extra, o.size.z);
  }
  else if (o.type == SHAPE_TRAPEZOID) {
    float maxW = std::max(o.size.x, o.trapTopWidth + std::abs(o.trapTopOffset));
    r = std::hypot(maxW, o.size.y, o.size.z);
  }
  if (o.type == SHAPE_SPHERE && std::abs(o.spherePower - 2.0f) > 0.05f) r = o.size.x * 1.8f;
  return r + o.shell + o.rnd + 0.12f;
}

inline void computeParentWorldTransform(const std::vector<Shape>& ops, const Shape& node, Vec3& outPPos, Mat3& outPRot) {
  outPPos = {0.0f, 0.0f, 0.0f};
  outPRot = Mat3{};
  std::vector<const Shape*> chain;
  int pid = node.parentId;
  for (int depth = 0; pid >= 0 && depth < 16; depth++) {
    const Shape* par = nullptr;
    for (const auto& s : ops) {
      if (s.id == pid) { par = &s; break; }
    }
    if (!par || par->type != SHAPE_GROUP) break;
    bool cycle = (par->id == node.id);
    for (const Shape* c : chain) if (c->id == par->id) { cycle = true; break; }
    if (cycle) break;
    chain.push_back(par);
    pid = par->parentId;
  }
  for (int i = (int)chain.size() - 1; i >= 0; i--) {
    const Shape* par = chain[i];
    outPPos = outPPos + m3MulVec(m3Transpose(outPRot), par->pos);
    outPRot = m3Mul(rotM(par->rot), outPRot);
  }
}

inline void computeShapeWorldTransform(const std::vector<Shape>& ops, const Shape& node, Vec3& outWPos, Mat3& outW2L) {
  Vec3 pPos;
  Mat3 pRot;
  computeParentWorldTransform(ops, node, pPos, pRot);
  outWPos = pPos + m3MulVec(m3Transpose(pRot), node.pos);
  outW2L  = m3Mul(rotM(node.rot), pRot);
}

inline Vec3 worldPosToLocal(Vec3 worldPos, Vec3 pPos, const Mat3& pRot) {
  return m3MulVec(pRot, worldPos - pPos);
}

inline Vec3 worldW2LToLocalEuler(const Mat3& worldW2L, const Mat3& pRot) {
  return matToEuler(m3Mul(worldW2L, m3Transpose(pRot)));
}

inline void collectGroupDescendants(const std::vector<Shape>& ops, int groupId,
                                    std::vector<int>& outIndices, int depth = 0) {
  if (depth >= 16) return;
  for (int i = 0; i < (int)ops.size(); i++) {
    if (ops[i].parentId == groupId) {
      bool seen = false;
      for (int idx : outIndices) if (idx == i) { seen = true; break; }
      if (seen) continue;
      outIndices.push_back(i);
      if (ops[i].type == SHAPE_GROUP) {
        collectGroupDescendants(ops, ops[i].id, outIndices, depth + 1);
      }
    }
  }
}

// Resizes a SHAPE_GROUP and all of its descendant strokes/sub-groups around the group's local origin,
// computing deterministically from a pre-drag snapshot `snapOps` to prevent cumulative drift.
inline void applyGroupScaleFromSnapshot(std::vector<Shape>& ops,
                                        const std::vector<Shape>& snapOps,
                                        int groupId,
                                        Vec3 scaleVec,
                                        bool distOnly) {
  if (ops.size() != snapOps.size()) return;
  float fx = clampf(scaleVec.x, 0.05f, 10.0f);
  float fy = clampf(scaleVec.y, 0.05f, 10.0f);
  float fz = clampf(scaleVec.z, 0.05f, 10.0f);
  float avgF = std::cbrt(fx * fy * fz);

  // Scale group's own smooth-blend k when not in distance-only mode
  for (int i = 0; i < (int)ops.size(); i++) {
    if (ops[i].id == groupId && ops[i].type == SHAPE_GROUP) {
      if (!distOnly) ops[i].k = clampf(snapOps[i].k * avgF, 0.0f, 1.6f);
      break;
    }
  }

  // Helper: rotation from `groupId` local frame to `node`'s parent local frame
  auto parentRelRot = [&](const Shape& node) -> Mat3 {
    std::vector<const Shape*> chain;
    int pid = node.parentId;
    for (int depth = 0; pid >= 0 && pid != groupId && depth < 16; depth++) {
      const Shape* par = nullptr;
      for (const auto& s : snapOps) if (s.id == pid) { par = &s; break; }
      if (!par || par->type != SHAPE_GROUP) break;
      chain.push_back(par);
      pid = par->parentId;
    }
    Mat3 r;
    for (int i = (int)chain.size() - 1; i >= 0; i--) {
      r = m3Mul(rotM(chain[i]->rot), r);
    }
    return r;
  };

  std::vector<int> desc;
  collectGroupDescendants(snapOps, groupId, desc);
  for (int idx : desc) {
    const Shape& src = snapOps[idx];
    Shape& dst = ops[idx];
    if (dst.id != src.id) continue;

    Mat3 pRelR = parentRelRot(src);
    // Scale position in group-local frame, then map back to parent-local frame
    Vec3 pGrp = m3MulVec(m3Transpose(pRelR), src.pos);
    pGrp = {pGrp.x * fx, pGrp.y * fy, pGrp.z * fz};
    dst.pos = m3MulVec(pRelR, pGrp);

    if (distOnly) continue;

    Mat3 sRelR = m3Mul(rotM(src.rot), pRelR);
    auto axisScale = [&](int row) -> float {
      float ax = sRelR.m[row * 3 + 0] * fx;
      float ay = sRelR.m[row * 3 + 1] * fy;
      float az = sRelR.m[row * 3 + 2] * fz;
      return std::sqrt(ax * ax + ay * ay + az * az);
    };
    float lsx = axisScale(0);
    float lsy = axisScale(1);
    float lsz = axisScale(2);
    float u = std::cbrt(lsx * lsy * lsz);

    if (src.type == SHAPE_GROUP) {
      dst.k = clampf(src.k * u, 0.0f, 1.6f);
      continue;
    }

    if (src.type == SHAPE_SPHERE) {
      dst.size = {clampf(src.size.x * u, 0.01f, 16.0f),
                  clampf(src.size.y * u, 0.01f, 16.0f),
                  clampf(src.size.z * u, 0.01f, 16.0f)};
    } else if (src.type == SHAPE_CYLINDER || src.type == SHAPE_CONE ||
               src.type == SHAPE_CAPSULE || src.type == SHAPE_HEXPRISM ||
               src.type == SHAPE_PYRAMID) {
      float rSc = std::sqrt(lsx * lsz);
      dst.size = {clampf(src.size.x * rSc, 0.01f, 16.0f),
                  clampf(src.size.y * lsy, 0.01f, 16.0f),
                  clampf(src.size.z * lsz, 0.01f, 16.0f)};
    } else if (src.type == SHAPE_TORUS) {
      float rSc = std::sqrt(lsx * lsz);
      dst.size = {clampf(src.size.x * rSc, 0.01f, 16.0f),
                  clampf(src.size.y * u,   0.01f, 16.0f),
                  clampf(src.size.z * lsz, 0.01f, 16.0f)};
    } else if (src.type == SHAPE_CURVE || src.type == SHAPE_POLYGON || src.type == SHAPE_SWEEP) {
      Mat3 invSRelR = m3Transpose(sRelR);
      for (int k = 0; k < 8; k++) {
        Vec3 cpGrp = m3MulVec(invSRelR, src.cp[k]);
        cpGrp = {cpGrp.x * fx, cpGrp.y * fy, cpGrp.z * fz};
        dst.cp[k] = m3MulVec(sRelR, cpGrp);
        if (dst.curve2D || src.type == SHAPE_POLYGON) dst.cp[k].z = 0.0f;
        float minCr = (src.type == SHAPE_POLYGON) ? 0.0f : 0.005f;
        dst.cr[k] = clampf(src.cr[k] * u, minCr, 4.0f);
      }
      dst.size = {clampf(src.size.x * lsx, 0.01f, 16.0f),
                  clampf(src.size.y * lsy, 0.01f, 16.0f),
                  clampf(src.size.z * lsz, 0.01f, 16.0f)};
    } else if (src.type == SHAPE_INSTANCE) {
      dst.instanceScale = clampf(src.instanceScale * u, 0.05f, 10.0f);
      dst.k = clampf(src.k * u, 0.0f, 1.6f);
    } else {
      // SHAPE_BOX, SHAPE_ELLIPSOID, SHAPE_IMAGE, SHAPE_TEXT, SHAPE_TRAPEZOID
      dst.size = {clampf(src.size.x * lsx, 0.01f, 16.0f),
                  clampf(src.size.y * lsy, 0.01f, 16.0f),
                  clampf(src.size.z * lsz, 0.01f, 16.0f)};
      if (src.type == SHAPE_TRAPEZOID) {
        dst.trapTopWidth  = std::max(0.0f, src.trapTopWidth * lsx);
        dst.trapTopOffset = src.trapTopOffset * lsx;
      }
    }

    dst.rnd = clampf(src.rnd * u, 0.0f, 2.0f);
    dst.k = clampf(src.k * u, 0.0f, 1.6f);
    dst.shell = clampf(src.shell * u, 0.0f, 2.0f);
    dst.hole = clampf(src.hole * u, 0.0f, 8.0f);
    dst.arraySpacing = clampf(src.arraySpacing * u, 0.01f, 20.0f);
    if (std::abs(src.twist) > 1e-5f) dst.twist = src.twist / std::max(0.05f, lsy);
    if (std::abs(src.bend)  > 1e-5f) dst.bend  = src.bend  / std::max(0.05f, u);
  }
}

inline Shape scaleLeafShapeUniform(const Shape& src, float sc) {
  if (std::abs(sc - 1.0f) < 1e-5f) return src;
  Shape dst = src;
  dst.size = {clampf(src.size.x * sc, 0.01f, 16.0f),
              clampf(src.size.y * sc, 0.01f, 16.0f),
              clampf(src.size.z * sc, 0.01f, 16.0f)};
  dst.rnd = clampf(src.rnd * sc, 0.0f, 2.0f);
  dst.k = clampf(src.k * sc, 0.0f, 1.6f);
  dst.shell = clampf(src.shell * sc, 0.0f, 2.0f);
  dst.hole = clampf(src.hole * sc, 0.0f, 8.0f);
  dst.arraySpacing = clampf(src.arraySpacing * sc, 0.01f, 20.0f);
  dst.trapTopWidth = std::max(0.0f, src.trapTopWidth * sc);
  dst.trapTopOffset = src.trapTopOffset * sc;
  if (std::abs(src.twist) > 1e-5f) dst.twist = src.twist / std::max(0.05f, sc);
  if (std::abs(src.bend)  > 1e-5f) dst.bend  = src.bend  / std::max(0.05f, sc);
  if (src.type == SHAPE_CURVE || src.type == SHAPE_POLYGON || src.type == SHAPE_SWEEP) {
    float minCr = (src.type == SHAPE_POLYGON) ? 0.0f : 0.005f;
    for (int k = 0; k < 8; k++) {
      dst.cp[k] = src.cp[k] * sc;
      dst.cr[k] = clampf(src.cr[k] * sc, minCr, 4.0f);
    }
  }
  return dst;
}

inline std::vector<FlatEntry> flattenScene(const std::vector<Shape>& ops) {
  std::vector<FlatEntry> out;
  auto findById = [&](int id) -> const Shape* {
    for (auto& s : ops) if (s.id == id) return &s;
    return nullptr;
  };
  auto visit = [&](auto& self, const Shape& node, int origIdx, Vec3 pPos, Mat3 pRot, float pScale, int depth, int pickOverride) -> void {
    if (!node.vis || (int)out.size() >= MAX_GPU_SHAPES) return;
    Mat3 locR = rotM(node.rot);
    Mat3 invPR = m3Transpose(pRot);
    Vec3 wPos = pPos + m3MulVec(invPR, node.pos * pScale);
    Mat3 w2lR = m3Mul(locR, pRot);
    int effIdx = (pickOverride >= 0) ? pickOverride : origIdx;

    if (node.type == SHAPE_GROUP) {
      if (depth >= 3 || (int)out.size() + 2 > MAX_GPU_SHAPES) return;
      bool hasKid = false;
      for (auto& c : ops) if (c.parentId == node.id && c.vis) { hasKid = true; break; }
      if (!hasKid) return;
      Shape grpCopy = node;
      grpCopy.k = clampf(node.k * pScale, 0.0f, 1.6f);
      out.push_back({1, effIdx, wPos, w2lR, grpCopy});
      for (int i = 0; i < (int)ops.size(); i++) {
        if (ops[i].parentId == node.id) self(self, ops[i], i, wPos, w2lR, pScale, depth + 1, pickOverride);
      }
      if ((int)out.size() < MAX_GPU_SHAPES) out.push_back({2, effIdx, wPos, w2lR, grpCopy});
      return;
    }

    if (node.type == SHAPE_INSTANCE) {
      if (depth >= 3 || (int)out.size() + 2 > MAX_GPU_SHAPES) return;
      const Shape* tgt = findById(node.instanceOf);
      if (!tgt || tgt->type != SHAPE_GROUP) return;
      bool hasKid = false;
      for (auto& c : ops) if (c.parentId == tgt->id && c.vis) { hasKid = true; break; }
      if (!hasKid) return;
      float instScale = pScale * clampf(node.instanceScale, 0.05f, 10.0f);
      Shape instCopy = node;
      instCopy.k = clampf(node.k * instScale, 0.0f, 1.6f);
      out.push_back({1, effIdx, wPos, w2lR, instCopy});
      for (int i = 0; i < (int)ops.size(); i++) {
        if (ops[i].parentId == tgt->id) self(self, ops[i], i, wPos, w2lR, instScale, depth + 1, effIdx);
      }
      if ((int)out.size() < MAX_GPU_SHAPES) out.push_back({2, effIdx, wPos, w2lR, instCopy});
      return;
    }

    out.push_back({0, effIdx, wPos, w2lR, scaleLeafShapeUniform(node, pScale)});
  };

  Mat3 idM;
  for (int i = 0; i < (int)ops.size(); i++) {
    const Shape* par = ops[i].parentId >= 0 ? findById(ops[i].parentId) : nullptr;
    if (!par || par->type != SHAPE_GROUP) {
      visit(visit, ops[i], i, {0,0,0}, idM, 1.0f, 0, -1);
    }
  }
  return out;
}

inline std::vector<GpuShape> packGpuShapes(const std::vector<FlatEntry>& flat) {
  std::vector<GpuShape> out;
  out.reserve(flat.size());
  for (const auto& e : flat) {
    GpuShape g{};
    if (e.kind == 1) {
      g.posType[3] = (float)OP_BEGIN_GROUP;
      out.push_back(g);
      continue;
    }
    if (e.kind == 2) {
      g.posType[3] = (float)OP_END_GROUP;
      g.albK[3] = e.shape.k;
      g.opPad[0] = (float)e.shape.op;
      out.push_back(g);
      continue;
    }
    const Shape& o = e.shape;
    Vec3 alb = srgbToLinear(o.col);
    Vec3 emi = srgbToLinear(o.emissiveCol) * o.emission;
    int mMask = (o.mirror[0] ? 1 : 0) + (o.mirror[1] ? 2 : 0) + (o.mirror[2] ? 4 : 0);

    g.posType[0] = e.worldPos.x; g.posType[1] = e.worldPos.y; g.posType[2] = e.worldPos.z; g.posType[3] = (float)o.type;
    g.sizeRnd[0] = o.size.x; g.sizeRnd[1] = o.size.y; g.sizeRnd[2] = o.size.z; g.sizeRnd[3] = o.rnd;
    g.albK[0] = alb.x; g.albK[1] = alb.y; g.albK[2] = alb.z; g.albK[3] = o.k;
    g.opPad[0] = (float)o.op; g.opPad[1] = estimateBoundR(o); g.opPad[2] = (float)e.origIndex;
    g.opPad[3] = (float)(o.imgSlot + (o.type == SHAPE_IMAGE && o.useImgCol ? 16 : 0));
    g.matA[0] = clampf(o.roughness, 0.02f, 1.0f); g.matA[1] = clampf(o.metallic); g.matA[2] = clampf(o.transmission); g.matA[3] = clampf(o.ior, 1.0f, 2.5f);
    g.emiSss[0] = emi.x; g.emiSss[1] = emi.y; g.emiSss[2] = emi.z; g.emiSss[3] = clampf(o.sss);
    g.modA[0] = (float)mMask; g.modA[1] = o.shell; g.modA[2] = o.twist; g.modA[3] = o.bend;
    g.modB[0] = clampf(o.taper, -0.9f, 0.9f); g.modB[1] = (float)o.arrayMode; g.modB[2] = (float)std::max(1, std::min(12, o.arrayCount)); g.modB[3] = o.arraySpacing;
    g.r0Coat[0] = e.R.m[0]; g.r0Coat[1] = e.R.m[1]; g.r0Coat[2] = e.R.m[2]; g.r0Coat[3] = clampf(o.clearcoat);
    g.r1Pad[0]  = e.R.m[3]; g.r1Pad[1]  = e.R.m[4]; g.r1Pad[2]  = e.R.m[5]; g.r1Pad[3]  = clampf(o.spherePower, 0.5f, 8.0f);
    g.r2Pad[0]  = e.R.m[6]; g.r2Pad[1]  = e.R.m[7]; g.r2Pad[2]  = e.R.m[8]; g.r2Pad[3]  = std::max(0.0f, o.trapTopWidth);
    auto packCp = [&](float dst[4], int i) {
      dst[0] = o.cp[i].x; dst[1] = o.cp[i].y; dst[2] = (o.curve2D || o.type == SHAPE_POLYGON) ? 0.0f : o.cp[i].z;
      dst[3] = (o.type == SHAPE_POLYGON) ? std::max(0.0f, o.cr[i]) : std::max(0.01f, o.cr[i]);
    };
    packCp(g.cp0R, 0); packCp(g.cp1R, 1); packCp(g.cp2R, 2); packCp(g.cp3R, 3);
    packCp(g.cp4R, 4); packCp(g.cp5R, 5); packCp(g.cp6R, 6); packCp(g.cp7R, 7);
    g.decParams[0] = (o.decSlot >= 0) ? (float)(o.decSlot + 1) : 0.0f;
    g.decParams[1] = (float)o.decMode;
    g.decParams[2] = o.decTile;
    g.decParams[3] = o.decAlpha;
    g.extraA[0] = (float)std::clamp(o.curveCount, 3, 8) + ((o.type == SHAPE_POLYGON && o.polyOpen) ? 16.0f : 0.0f);
    g.extraA[1] = o.trapTopOffset;
    g.extraA[2] = std::max(0.0f, o.hole);
    g.extraA[3] = o.chamfer ? 1.0f : 0.0f;
    g.procParams[0] = (float)o.procMat;
    g.procParams[1] = clampf(o.procScale, 0.05f, 20.0f);
    g.procParams[2] = clampf(o.edgeWear);
    g.procParams[3] = clampf(o.sheen);
    g.trimParams[0] = (float)std::clamp(o.trimAxis, 0, 6);
    g.trimParams[1] = o.trimOffset;
    g.trimParams[2] = clampf(o.trimSmooth, 0.0f, 0.5f);
    g.trimParams[3] = (o.type == SHAPE_MESH_SDF) ? (float)std::clamp(o.meshSdfSlot, 0, 3) : (float)std::clamp(o.sweepProfile, 0, 5);
    out.push_back(g);
  }
  return out;
}
