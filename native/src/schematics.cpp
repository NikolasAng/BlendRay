#include "schematics.h"
#include "sdf_ai_runner.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <vector>

namespace fs = std::filesystem;

const char* SCHEMATIC_CATEGORIES[SCHEMATIC_CAT_COUNT] = {
  "Furniture",
  "Characters",
  "Nature",
  "Architecture",
  "Vehicles",
  "Tech & Electronics",
  "Kitchen & Food",
  "Tools & Weapons",
  "Sci-Fi & Space",
  "Decor & Sports"
};

const SchematicDef SCHEMATICS[SCHEMATIC_COUNT] = {
  // 0..9: Furniture
  {"Chair", 0}, {"Dining Table", 0}, {"Sofa", 0}, {"Desk Lamp", 0}, {"Bed", 0},
  {"Bookshelf", 0}, {"Office Desk", 0}, {"Bar Stool", 0}, {"Wardrobe", 0}, {"Coffee Table", 0},
  // 10..19: Characters & Creatures
  {"Human Body", 1}, {"Robot", 1}, {"Snowman", 1}, {"Teddy Bear", 1}, {"Cat", 1},
  {"Dog", 1}, {"Bird", 1}, {"Fish", 1}, {"Ghost", 1}, {"Alien", 1},
  // 20..29: Nature & Plants
  {"Oak Tree", 2}, {"Pine Tree", 2}, {"Palm Tree", 2}, {"Cactus", 2}, {"Mushroom", 2},
  {"Flower", 2}, {"Potted Plant", 2}, {"Boulder", 2}, {"Mountain", 2}, {"Campfire", 2},
  // 30..39: Architecture
  {"House", 3}, {"Skyscraper", 3}, {"Castle Tower", 3}, {"Lighthouse", 3}, {"Greek Column", 3},
  {"Stone Arch", 3}, {"Bridge", 3}, {"Gazebo", 3}, {"Windmill", 3}, {"Pyramid Temple", 3},
  // 40..49: Vehicles
  {"Sports Car", 4}, {"Pickup Truck", 4}, {"Bus", 4}, {"Airplane", 4}, {"Helicopter", 4},
  {"Sailboat", 4}, {"Submarine", 4}, {"Rocket", 4}, {"UFO Saucer", 4}, {"Train Engine", 4},
  // 50..59: Tech & Electronics
  {"Laptop", 5}, {"Smartphone", 5}, {"Monitor", 5}, {"Camera", 5}, {"Headphones", 5},
  {"Speaker", 5}, {"Game Controller", 5}, {"Smartwatch", 5}, {"Drone", 5}, {"Retro TV", 5},
  // 60..69: Kitchen & Food
  {"Coffee Mug", 6}, {"Wine Glass", 6}, {"Teapot", 6}, {"Frying Pan", 6}, {"Cooking Pot", 6},
  {"Bottle", 6}, {"Apple", 6}, {"Donut", 6}, {"Birthday Cake", 6}, {"Burger", 6},
  // 70..79: Tools & Weapons
  {"Hammer", 7}, {"Wrench", 7}, {"Screwdriver", 7}, {"Axe", 7}, {"Sword", 7},
  {"Shield", 7}, {"Flashlight", 7}, {"Key", 7}, {"Gear", 7}, {"Anvil", 7},
  // 80..89: Sci-Fi & Space
  {"Space Station", 8}, {"Satellite", 8}, {"Sci-Fi Crate", 8}, {"Energy Crystal", 8}, {"Portal Ring", 8},
  {"Laser Turret", 8}, {"Hover Bike", 8}, {"Cryo Pod", 8}, {"Mech Core", 8}, {"Ringed Planet", 8},
  // 90..99: Decor & Sports
  {"Trophy", 9}, {"Crown", 9}, {"Chess Pawn", 9}, {"Chess King", 9}, {"Dumbbell", 9},
  {"Guitar", 9}, {"Hourglass", 9}, {"Treasure Chest", 9}, {"Streetlight", 9}, {"Traffic Cone", 9}
};

namespace {

// Compact fluent builder for clean, explicit-part grouped schematics
struct SB {
  SceneState& st;
  int gid;

  static Vec3 hx(uint32_t c) { return SceneState::hexCol(c); }

  Shape& push(const char* nm, int type, Vec3 pos, Vec3 sz, uint32_t col,
              float rough = 0.45f, float met = 0.0f, float rnd = 0.0f,
              Vec3 rot = {0,0,0}, float k = 0.0f, int op = CSG_UNION) {
    Shape s = st.mk(nm, type);
    s.parentId = gid;
    s.pos = pos; s.size = sz; s.rot = rot; s.rnd = rnd; s.k = k; s.op = op;
    s.col = hx(col); s.roughness = rough; s.metallic = met;
    st.ops.push_back(s);
    return st.ops.back();
  }

  Shape& box(const char* n, Vec3 p, Vec3 s, uint32_t c, float rg=0.5f, float m=0, float rn=0.02f, Vec3 rt={0,0,0}, float k=0, int op=CSG_UNION) {
    return push(n, SHAPE_BOX, p, s, c, rg, m, rn, rt, k, op);
  }
  Shape& sph(const char* n, Vec3 p, float r, uint32_t c, float rg=0.45f, float m=0, float k=0, int op=CSG_UNION) {
    return push(n, SHAPE_SPHERE, p, {r,r,r}, c, rg, m, 0, {0,0,0}, k, op);
  }
  Shape& ell(const char* n, Vec3 p, Vec3 s, uint32_t c, float rg=0.45f, float m=0, Vec3 rt={0,0,0}, float k=0, int op=CSG_UNION) {
    return push(n, SHAPE_ELLIPSOID, p, s, c, rg, m, 0, rt, k, op);
  }
  Shape& cyl(const char* n, Vec3 p, float r, float h, uint32_t c, float rg=0.45f, float m=0, Vec3 rt={0,0,0}, float tap=0, float k=0, int op=CSG_UNION) {
    Shape& s = push(n, SHAPE_CYLINDER, p, {r,h,r}, c, rg, m, 0, rt, k, op);
    s.taper = tap;
    return s;
  }
  Shape& cap(const char* n, Vec3 p, float r, float h, uint32_t c, float rg=0.45f, float m=0, Vec3 rt={0,0,0}, float k=0, int op=CSG_UNION) {
    return push(n, SHAPE_CAPSULE, p, {r,h,r}, c, rg, m, 0, rt, k, op);
  }
  Shape& cone(const char* n, Vec3 p, float r, float h, uint32_t c, float rg=0.5f, float m=0, float rn=0.02f, Vec3 rt={0,0,0}, float k=0, int op=CSG_UNION) {
    return push(n, SHAPE_CONE, p, {r,h,r}, c, rg, m, rn, rt, k, op);
  }
  Shape& tor(const char* n, Vec3 p, float R, float r, uint32_t c, float rg=0.35f, float m=0, Vec3 rt={0,0,0}, float k=0, int op=CSG_UNION) {
    return push(n, SHAPE_TORUS, p, {R,r,r}, c, rg, m, 0, rt, k, op);
  }
  Shape& hex(const char* n, Vec3 p, float r, float h, uint32_t c, float rg=0.4f, float m=0, float rn=0.01f, Vec3 rt={0,0,0}, float k=0, int op=CSG_UNION) {
    return push(n, SHAPE_HEXPRISM, p, {r,h,r}, c, rg, m, rn, rt, k, op);
  }
  Shape& pyr(const char* n, Vec3 p, float b, float h, uint32_t c, float rg=0.6f, float m=0, Vec3 rt={0,0,0}, float k=0) {
    return push(n, SHAPE_PYRAMID, p, {b,h,b}, c, rg, m, 0, rt, k, CSG_UNION);
  }
  Shape& trap(const char* n, Vec3 p, Vec3 s, float topW, uint32_t c, float rg=0.55f, float m=0, float rn=0.02f, Vec3 rt={0,0,0}) {
    Shape& o = push(n, SHAPE_TRAPEZOID, p, s, c, rg, m, rn, rt, 0, CSG_UNION);
    o.trapTopWidth = topW;
    return o;
  }

  // Mirror last-added shape explicitly across X (so group can move/rotate freely!)
  void pairX() {
    Shape c = st.ops.back();
    st.ops.back().name += " R";
    c.id = st.allocId();
    c.name += " L";
    c.pos.x = -c.pos.x;
    c.rot.y = -c.rot.y;
    c.rot.z = -c.rot.z;
    st.ops.push_back(c);
  }

  // Mirror last-added shape explicitly across Z
  void pairZ() {
    Shape c = st.ops.back();
    st.ops.back().name += " F";
    c.id = st.allocId();
    c.name += " B";
    c.pos.z = -c.pos.z;
    c.rot.x = -c.rot.x;
    c.rot.y = -c.rot.y;
    st.ops.push_back(c);
  }

  // Duplicate last-added shape across all 4 XZ quadrants
  void quadXZ() {
    Shape base = st.ops.back();
    st.ops.pop_back();
    const float sx[4] = {1,-1,1,-1}, sz[4] = {1,1,-1,-1};
    const char* tg[4] = {" FR"," FL"," BR"," BL"};
    for (int k = 0; k < 4; k++) {
      Shape c = base;
      if (k > 0) c.id = st.allocId();
      c.name = base.name + tg[k];
      c.pos = {base.pos.x * sx[k], base.pos.y, base.pos.z * sz[k]};
      st.ops.push_back(c);
    }
  }

  // Style helpers on the most recently pushed shape
  void emit(float power, uint32_t ecol) {
    auto& s = st.ops.back(); s.emission = power; s.emissiveCol = hx(ecol);
  }
  void glass(float tr = 0.88f, float ior = 1.48f) {
    auto& s = st.ops.back(); s.transmission = tr; s.ior = ior; s.roughness = 0.04f; s.clearcoat = 1.0f;
  }
  void tex(int slot, float alpha = 0.55f, float tile = 1.0f, int mode = 1) {
    auto& s = st.ops.back(); s.decSlot = slot; s.decAlpha = alpha; s.decTile = tile; s.decMode = mode;
  }
  void sss(float v = 0.45f) { st.ops.back().sss = v; }
  void coat(float v = 0.85f) { st.ops.back().clearcoat = v; }
};

static std::vector<ExternalSchematic> gExternalSchematics;

bool findJsonFieldPos(const std::string& line, const std::string& key, size_t& valStart) {
  std::string pat = "\"" + key + "\"";
  size_t pos = 0;
  bool inStr = false;
  int depth = 0;
  while (pos < line.size()) {
    char c = line[pos];
    if (inStr) {
      if (c == '\\' && pos + 1 < line.size()) { pos += 2; continue; }
      if (c == '"') inStr = false;
      pos++;
      continue;
    }
    if (depth == 1 && pos + pat.size() <= line.size() && line.compare(pos, pat.size(), pat) == 0) {
      size_t q = pos + pat.size();
      while (q < line.size() && std::isspace((unsigned char)line[q])) q++;
      if (q < line.size() && line[q] == ':') {
        q++;
        while (q < line.size() && std::isspace((unsigned char)line[q])) q++;
        valStart = q;
        return true;
      }
    }
    if (c == '"') { inStr = true; pos++; continue; }
    if (c == '{') depth++;
    else if (c == '}') depth--;
    pos++;
  }
  return false;
}

bool extractJsonStringField(const std::string& line, const std::string& key, std::string& out) {
  size_t p = 0;
  if (!findJsonFieldPos(line, key, p) || p >= line.size() || line[p] != '"') return false;
  p++;
  out.clear();
  while (p < line.size()) {
    char c = line[p++];
    if (c == '"') return true;
    if (c == '\\' && p < line.size()) {
      char e = line[p++];
      switch (e) {
        case '"': out.push_back('"'); break;
        case '\\': out.push_back('\\'); break;
        case '/': out.push_back('/'); break;
        case 'n': out.push_back('\n'); break;
        case 'r': out.push_back('\r'); break;
        case 't': out.push_back('\t'); break;
        default: out.push_back(e); break;
      }
    } else {
      out.push_back(c);
    }
  }
  return false;
}

bool extractJsonIntField(const std::string& line, const std::string& key, int& out) {
  size_t p = 0;
  if (!findJsonFieldPos(line, key, p) || p >= line.size()) return false;
  char* endPtr = nullptr;
  long v = std::strtol(line.data() + p, &endPtr, 10);
  if (endPtr == line.data() + p) return false;
  out = (int)v;
  return true;
}

bool extractJsonObjField(const std::string& line, const std::string& key, std::string& out) {
  size_t p = 0;
  if (!findJsonFieldPos(line, key, p) || p >= line.size() || line[p] != '{') return false;
  size_t start = p;
  int depth = 0;
  bool inStr = false;
  while (p < line.size()) {
    char c = line[p];
    if (inStr) {
      if (c == '\\' && p + 1 < line.size()) { p += 2; continue; }
      if (c == '"') inStr = false;
    } else {
      if (c == '"') inStr = true;
      else if (c == '{') depth++;
      else if (c == '}') {
        depth--;
        if (depth == 0) {
          out = line.substr(start, p - start + 1);
          return true;
        }
      }
    }
    p++;
  }
  return false;
}

} // namespace

int loadExternalSchematicsDb(const std::string& exeDir) {
  gExternalSchematics.clear();
  std::vector<fs::path> candidates = {
    fs::path(exeDir) / ".." / ".." / "plugins" / "ai_worker" / "schematics_db.jsonl",
    fs::path(exeDir) / ".." / "plugins" / "ai_worker" / "schematics_db.jsonl",
    fs::path(exeDir) / "plugins" / "ai_worker" / "schematics_db.jsonl",
    fs::path("plugins") / "ai_worker" / "schematics_db.jsonl",
  };
  fs::path found;
  std::error_code ec;
  for (const auto& c : candidates) {
    if (fs::exists(c, ec) && fs::is_regular_file(c, ec)) {
      found = c;
      break;
    }
  }
  if (found.empty()) return 0;

  std::ifstream ifs(found);
  if (!ifs) return 0;

  std::string line;
  while (std::getline(ifs, line)) {
    if (line.empty()) continue;
    ExternalSchematic ex;
    if (!extractJsonStringField(line, "name", ex.name) || ex.name.empty()) continue;
    if (!extractJsonIntField(line, "catIdx", ex.catIdx)) ex.catIdx = 0;
    ex.catIdx = std::clamp(ex.catIdx, 0, SCHEMATIC_CAT_COUNT - 1);
    extractJsonStringField(line, "prompt", ex.prompt);
    if (!extractJsonObjField(line, "output", ex.outputJson) || ex.outputJson.empty()) continue;
    gExternalSchematics.push_back(std::move(ex));
  }
  return (int)gExternalSchematics.size();
}

int totalSchematicCount() {
  return SCHEMATIC_COUNT + (int)gExternalSchematics.size();
}

const char* schematicName(int idx) {
  if (idx >= 0 && idx < SCHEMATIC_COUNT) return SCHEMATICS[idx].name;
  int ei = idx - SCHEMATIC_COUNT;
  if (ei >= 0 && ei < (int)gExternalSchematics.size()) return gExternalSchematics[ei].name.c_str();
  return "";
}

int schematicCatIdx(int idx) {
  if (idx >= 0 && idx < SCHEMATIC_COUNT) return SCHEMATICS[idx].catIdx;
  int ei = idx - SCHEMATIC_COUNT;
  if (ei >= 0 && ei < (int)gExternalSchematics.size()) return gExternalSchematics[ei].catIdx;
  return 0;
}

const ExternalSchematic* getExternalSchematic(int idx) {
  int ei = idx - SCHEMATIC_COUNT;
  if (ei >= 0 && ei < (int)gExternalSchematics.size()) return &gExternalSchematics[ei];
  return nullptr;
}

void spawnSchematic(SceneState& state, int idx, Vec3 origin) {
  int total = totalSchematicCount();
  if (idx < 0 || idx >= total) return;
  if (idx >= SCHEMATIC_COUNT) {
    const ExternalSchematic* ext = getExternalSchematic(idx);
    if (!ext) return;
    std::string gName, err;
    int cnt = 0;
    if (importGeneratedSdfJsonString(ext->outputJson, state, false, gName, cnt, err, origin)) {
      state.statusMsg = "Added schematic: " + ext->name;
    } else if (!err.empty()) {
      state.statusMsg = "Schematic error: " + err;
    }
    return;
  }
  if ((int)state.ops.size() + 48 >= MAX_GPU_SHAPES) {
    state.statusMsg = "Scene shape limit reached (512).";
    return;
  }

  Shape grp = state.mk(SCHEMATICS[idx].name, SHAPE_GROUP);
  grp.pos = origin;
  state.ops.push_back(grp);
  int gid = grp.id;
  SB b{state, gid};

  switch (idx) {
  // ===========================================================================
  // 0..9: FURNITURE
  // ===========================================================================
  case 0: // Chair (Designer Mid-Century Lounge Chair)
    b.box("Wood Shell Seat", {0,-0.14f,0.02f}, {0.46f,0.045f,0.44f}, 0x7c4a26, 0.36f, 0, 0.04f, {4,0,0}); b.coat(0.4f); b.tex(3, 0.65f);
    b.box("Seat Cushion", {0,-0.04f,0.04f}, {0.42f,0.065f,0.40f}, 0x2f3b4c, 0.72f, 0, 0.055f, {4,0,0});
    b.sph("Seat Tuft", {0.16f,0.03f,0.06f}, 0.032f, 0x1c2430, 0.5f, 0, 0.02f, CSG_SUBTRACT); b.pairX();
    b.box("Back Shell", {0,0.44f,-0.40f}, {0.46f,0.34f,0.04f}, 0x7c4a26, 0.36f, 0, 0.04f, {-12,0,0}); b.coat(0.4f); b.tex(3, 0.65f);
    b.box("Back Cushion", {0,0.44f,-0.34f}, {0.41f,0.29f,0.055f}, 0x2f3b4c, 0.72f, 0, 0.05f, {-12,0,0});
    b.sph("Back Tuft", {0.15f,0.46f,-0.28f}, 0.032f, 0x1c2430, 0.5f, 0, 0.02f, CSG_SUBTRACT); b.pairX();
    b.cyl("Front Leg", {0.36f,-0.56f,0.34f}, 0.036f, 0.42f, 0x6b3e1f, 0.42f, 0, {6,0,-6}, -0.22f); b.tex(3, 0.5f); b.pairX();
    b.cyl("Rear Leg", {0.36f,-0.56f,-0.34f}, 0.036f, 0.42f, 0x6b3e1f, 0.42f, 0, {-8,0,-6}, -0.22f); b.tex(3, 0.5f); b.pairX();
    b.cyl("Brass Ferrule", {0.39f,-0.93f,0.38f}, 0.030f, 0.055f, 0xd9ab4c, 0.18f, 0.94f); b.quadXZ();
    b.cyl("Stretcher", {0,-0.46f,0}, 0.024f, 0.34f, 0x6b3e1f, 0.45f, 0, {0,0,90});
    b.box("Side Frame", {0.45f,0.16f,-0.04f}, {0.038f,0.032f,0.38f}, 0x7c4a26, 0.38f, 0, 0.025f); b.coat(0.4f); b.pairX();
    b.cyl("Arm Post", {0.45f,0.02f,0.28f}, 0.028f, 0.14f, 0x6b3e1f, 0.42f); b.pairX();
    b.box("Arm Pad", {0.45f,0.21f,-0.02f}, {0.045f,0.025f,0.28f}, 0x2f3b4c, 0.72f, 0, 0.02f); b.pairX();
    break;

  case 1: // Dining Table
    b.box("Tabletop", {0,0.05f,0}, {1.05f,0.055f,0.62f}, 0xc48a54, 0.36f, 0, 0.03f); b.coat(0.35f); b.tex(3, 0.6f, 1.5f);
    b.box("Apron", {0,-0.04f,0}, {0.92f,0.06f,0.50f}, 0x7a4b2a, 0.52f, 0, 0.01f);
    b.cyl("Leg", {0.86f,-0.48f,0.46f}, 0.048f, 0.48f, 0x7a4b2a, 0.46f, 0, {0,0,0}, -0.22f); b.tex(3, 0.45f); b.quadXZ();
    b.cyl("Brass Foot", {0.86f,-0.92f,0.46f}, 0.042f, 0.05f, 0xd4a857, 0.22f, 0.9f); b.quadXZ();
    break;

  case 2: // Sofa
    b.box("Base", {0,-0.48f,0}, {1.22f,0.16f,0.52f}, 0x3b4859, 0.85f, 0, 0.05f);
    b.box("Cushion", {0.42f,-0.26f,0.06f}, {0.38f,0.12f,0.44f}, 0x4d6078, 0.88f, 0, 0.07f, {0,0,0}, 0.03f); b.pairX();
    b.box("Mid Cushion", {0,-0.26f,0.06f}, {0.34f,0.12f,0.44f}, 0x4d6078, 0.88f, 0, 0.07f, {0,0,0}, 0.03f);
    b.box("Backrest", {0,0.10f,-0.38f}, {1.14f,0.34f,0.15f}, 0x45566b, 0.88f, 0, 0.09f, {-10,0,0}, 0.05f);
    b.box("Armrest", {1.16f,-0.08f,0.02f}, {0.14f,0.30f,0.50f}, 0x3b4859, 0.86f, 0, 0.08f, {0,0,0}, 0.04f); b.pairX();
    b.box("Pillow", {0.86f,0.04f,-0.14f}, {0.18f,0.18f,0.07f}, 0xd98943, 0.85f, 0, 0.05f, {-16,-22,12});
    b.cyl("Foot", {1.08f,-0.74f,0.40f}, 0.045f, 0.12f, 0x6e4324, 0.45f, 0, {0,0,0}, -0.25f); b.quadXZ();
    break;

  case 3: // Desk Lamp
    b.cyl("Base", {0,-0.88f,0}, 0.32f, 0.06f, 0x282d36, 0.25f, 0.85f); b.tex(2, 0.35f);
    {
      auto& c = b.push("Neck", SHAPE_CURVE, {0,-0.82f,0}, {0.5f,0.5f,0.5f}, 0xd6a656, 0.20f, 0.92f);
      c.curveCount = 4; c.cp[0]={0,0,0}; c.cp[1]={-0.24f,0.52f,0}; c.cp[2]={-0.10f,1.18f,0}; c.cp[3]={0.30f,1.14f,0};
      for(int i=0;i<4;i++) c.cr[i]=0.036f;
    }
    b.cone("Shade", {0.38f,0.18f,0}, 0.34f, 0.28f, 0x263240, 0.28f, 0.65f, 0.03f, {0,0,-28});
    b.cone("Shade Cut", {0.41f,0.13f,0}, 0.30f, 0.25f, 0xf5e8cf, 0.4f, 0, 0.01f, {0,0,-28}, 0, CSG_SUBTRACT);
    b.sph("Bulb", {0.39f,0.16f,0}, 0.11f, 0xfff1cc, 0.2f); b.emit(9.0f, 0xffc970);
    break;

  case 4: // Bed
    b.box("Frame", {0,-0.68f,0}, {0.96f,0.16f,1.25f}, 0x6b4428, 0.48f, 0, 0.03f); b.tex(3, 0.55f);
    b.box("Headboard", {0,-0.18f,-1.20f}, {0.98f,0.52f,0.07f}, 0x5c381f, 0.46f, 0, 0.04f); b.tex(3, 0.55f);
    b.box("Mattress", {0,-0.44f,0.03f}, {0.90f,0.14f,1.16f}, 0xeae6df, 0.88f, 0, 0.06f);
    b.box("Duvet", {0,-0.34f,0.30f}, {0.92f,0.12f,0.82f}, 0x3b5c7d, 0.86f, 0, 0.08f);
    b.box("Pillow", {0.38f,-0.25f,-0.88f}, {0.34f,0.09f,0.20f}, 0xf4f1eb, 0.90f, 0, 0.07f); b.pairX();
    b.cyl("Leg", {0.86f,-0.88f,1.14f}, 0.045f, 0.12f, 0x4a2c18, 0.5f); b.quadXZ();
    break;

  case 5: // Bookshelf
    b.box("Back", {0,0.0f,-0.24f}, {0.72f,0.98f,0.03f}, 0x6b4428, 0.52f, 0, 0.01f); b.tex(3, 0.5f);
    b.box("Side", {0.70f,0.0f,0}, {0.04f,0.98f,0.26f}, 0x7d502e, 0.48f, 0, 0.015f); b.tex(3, 0.5f); b.pairX();
    for (int i = 0; i < 5; i++) {
      b.box("Shelf", {0,-0.92f + i*0.46f,0}, {0.70f,0.035f,0.26f}, 0x8c5a34, 0.46f, 0, 0.01f);
    }
    b.box("Book A", {-0.45f,-0.24f,0}, {0.06f,0.18f,0.18f}, 0xb53c3c, 0.65f, 0, 0.01f);
    b.box("Book B", {-0.31f,-0.22f,0}, {0.06f,0.20f,0.18f}, 0x3c6eb5, 0.65f, 0, 0.01f);
    b.box("Book C", {0.36f,0.22f,0}, {0.07f,0.19f,0.18f}, 0x3c9157, 0.65f, 0, 0.01f, {0,0,12});
    break;

  case 6: // Office Desk
    b.box("Desktop", {0,0.02f,0}, {1.15f,0.045f,0.58f}, 0xd6b084, 0.38f, 0, 0.02f); b.tex(3, 0.5f, 1.5f);
    b.box("Drawer Unit", {0.82f,-0.46f,0}, {0.26f,0.44f,0.50f}, 0x2c323d, 0.45f, 0.2f, 0.02f);
    b.box("Handle", {0.82f,-0.24f,0.52f}, {0.10f,0.015f,0.02f}, 0xd4a857, 0.25f, 0.9f, 0.005f);
    b.box("Handle 2", {0.82f,-0.52f,0.52f}, {0.10f,0.015f,0.02f}, 0xd4a857, 0.25f, 0.9f, 0.005f);
    b.box("Metal Leg", {-1.04f,-0.48f,0.46f}, {0.035f,0.48f,0.035f}, 0x22262e, 0.30f, 0.85f, 0.01f); b.pairZ();
    b.box("Crossbar", {-1.04f,-0.88f,0}, {0.03f,0.03f,0.46f}, 0x22262e, 0.30f, 0.85f, 0.01f);
    break;

  case 7: // Bar Stool
    b.cyl("Seat", {0,0.18f,0}, 0.28f, 0.06f, 0x9c4836, 0.55f, 0, {0,0,0}); b.coat(0.25f);
    b.cyl("Stem", {0,-0.36f,0}, 0.045f, 0.52f, 0xc8d0da, 0.18f, 0.95f);
    b.tor("Footrest", {0,-0.52f,0}, 0.22f, 0.022f, 0xc8d0da, 0.18f, 0.95f);
    b.cyl("Base", {0,-0.92f,0}, 0.28f, 0.04f, 0x2a2e36, 0.25f, 0.85f, {0,0,0}, -0.35f);
    break;

  case 8: // Wardrobe
    b.box("Cabinet", {0,-0.02f,0}, {0.68f,0.92f,0.38f}, 0x7c5030, 0.48f, 0, 0.02f); b.tex(3, 0.55f);
    b.box("Crown", {0,0.92f,0.02f}, {0.74f,0.06f,0.42f}, 0x5c3920, 0.45f, 0, 0.02f);
    b.box("Door Seam", {0,-0.02f,0.38f}, {0.012f,0.86f,0.02f}, 0x2e1c10, 0.7f, 0, 0, {0,0,0}, 0, CSG_SUBTRACT);
    b.cap("Door Handle", {0.07f,0.02f,0.41f}, 0.018f, 0.12f, 0xd9ae5b, 0.22f, 0.92f); b.pairX();
    b.box("Base Plinth", {0,-0.94f,0}, {0.64f,0.06f,0.35f}, 0x4a2e1a, 0.55f, 0, 0.01f);
    break;

  case 9: // Coffee Table
    b.box("Glass Top", {0,-0.38f,0}, {0.92f,0.03f,0.52f}, 0xdcf4ff, 0.04f, 0, 0.015f); b.glass(0.86f, 1.5f);
    b.box("Lower Shelf", {0,-0.74f,0}, {0.82f,0.035f,0.44f}, 0x8f5d36, 0.44f, 0, 0.02f); b.tex(3, 0.55f);
    b.cyl("Leg", {0.80f,-0.68f,0.42f}, 0.035f, 0.30f, 0x262a33, 0.25f, 0.85f); b.quadXZ();
    break;

  // ===========================================================================
  // 10..19: CHARACTERS & CREATURES
  // ===========================================================================
  case 10: // Human Body (Sculpted Anatomical Studio Figure)
    b.ell("Cranium", {0,0.90f,-0.01f}, {0.135f,0.165f,0.155f}, 0xdca88a, 0.38f); b.sss(0.45f);
    b.ell("Jawline", {0,0.79f,0.03f}, {0.095f,0.085f,0.11f}, 0xdca88a, 0.38f, 0, {0,0,0}, 0.05f); b.sss(0.45f);
    b.ell("Nose", {0,0.86f,0.155f}, {0.022f,0.038f,0.028f}, 0xdca88a, 0.38f, 0, {-14,0,0}, 0.018f); b.sss(0.5f);
    b.ell("Hair Cap", {0,0.96f,-0.03f}, {0.142f,0.125f,0.155f}, 0x2b221e, 0.58f, 0, {-8,0,0}, 0.02f);
    b.ell("Ear", {0.135f,0.87f,0.0f}, {0.022f,0.042f,0.030f}, 0xdca88a, 0.40f, 0, {0,0,-8}, 0.015f); b.sss(0.5f); b.pairX();
    b.cyl("Neck", {0,0.68f,-0.01f}, 0.062f, 0.095f, 0xdca88a, 0.40f, 0, {0,0,0}, 0, 0.045f); b.sss(0.4f);
    b.ell("Trapezius", {0,0.58f,-0.02f}, {0.22f,0.09f,0.12f}, 0x3b4d66, 0.62f, 0, {0,0,0}, 0.06f);
    b.ell("Chest", {0,0.42f,0.02f}, {0.26f,0.22f,0.165f}, 0x3b4d66, 0.62f, 0, {0,0,0}, 0.06f);
    b.ell("Mid Torso", {0,0.18f,0.0f}, {0.20f,0.19f,0.14f}, 0x3b4d66, 0.62f, 0, {0,0,0}, 0.07f);
    b.box("Belt", {0,0.02f,0.0f}, {0.21f,0.035f,0.145f}, 0x221c18, 0.35f, 0.1f, 0.02f);
    b.box("Belt Buckle", {0,0.02f,0.15f}, {0.048f,0.038f,0.018f}, 0xd4a448, 0.20f, 0.92f, 0.008f);
    b.ell("Pelvis", {0,-0.07f,0}, {0.22f,0.14f,0.155f}, 0x252d3a, 0.68f, 0, {0,0,0}, 0.06f);
    b.ell("Deltoid", {0.28f,0.51f,0}, {0.095f,0.105f,0.095f}, 0x3b4d66, 0.62f, 0, {0,0,-12}, 0.055f); b.pairX();
    b.cap("Upper Arm", {0.34f,0.32f,0}, 0.064f, 0.15f, 0xdca88a, 0.40f, 0, {0,0,11}, 0.045f); b.sss(0.35f); b.pairX();
    b.sph("Elbow", {0.37f,0.17f,0.01f}, 0.058f, 0xdca88a, 0.40f, 0, 0.035f); b.pairX();
    b.cap("Forearm", {0.40f,0.01f,0.04f}, 0.052f, 0.14f, 0xdca88a, 0.40f, 0, {-10,0,6}, 0.035f); b.sss(0.35f); b.pairX();
    b.ell("Hand", {0.42f,-0.17f,0.06f}, {0.042f,0.082f,0.030f}, 0xdca88a, 0.40f, 0, {-8,0,0}, 0.025f); b.pairX();
    b.cap("Thigh", {0.13f,-0.32f,0.01f}, 0.098f, 0.19f, 0x252d3a, 0.68f, 0, {0,0,-3}, 0.055f); b.pairX();
    b.sph("Knee", {0.14f,-0.51f,0.02f}, 0.078f, 0x252d3a, 0.68f, 0, 0.04f); b.pairX();
    b.cap("Calf", {0.14f,-0.71f,-0.01f}, 0.070f, 0.18f, 0x252d3a, 0.68f, 0, {0,0,0}, 0.04f); b.pairX();
    b.box("Shoe Upper", {0.14f,-0.91f,0.06f}, {0.072f,0.048f,0.145f}, 0x2b323e, 0.42f, 0, 0.038f); b.pairX();
    b.box("Shoe Sole", {0.14f,-0.96f,0.06f}, {0.076f,0.022f,0.152f}, 0xeaeef4, 0.55f, 0, 0.015f); b.pairX();
    break;

  case 11: // Robot (High-Detail Studio Mecha Droid)
    b.box("Helmet", {0,0.80f,0}, {0.23f,0.19f,0.22f}, 0xd8e0ea, 0.18f, 0.82f, 0.055f); b.coat(0.8f);
    b.box("Visor Recess", {0,0.80f,0.19f}, {0.18f,0.075f,0.06f}, 0x10141c, 0.06f, 0, 0.02f, {0,0,0}, 0, CSG_SUBTRACT);
    b.box("Visor Glass", {0,0.80f,0.175f}, {0.17f,0.065f,0.03f}, 0x162230, 0.04f, 0, 0.018f); b.glass(0.75f);
    b.sph("Optic Eye", {0.07f,0.80f,0.175f}, 0.028f, 0x3ad8ff, 0.1f); b.emit(9.0f, 0x3ad8ff); b.pairX();
    b.cyl("Ear Pod", {0.24f,0.80f,0}, 0.065f, 0.04f, 0x2c323e, 0.25f, 0.88f, {0,0,90}); b.pairX();
    b.cyl("Antenna", {0.24f,0.96f,-0.02f}, 0.014f, 0.14f, 0xe59a4a, 0.20f, 0.92f); b.pairX();
    b.cyl("Neck Collar", {0,0.60f,0}, 0.12f, 0.06f, 0x282d38, 0.30f, 0.88f);
    b.box("Chest Core", {0,0.32f,0}, {0.33f,0.29f,0.23f}, 0xc2ccd8, 0.22f, 0.84f, 0.05f); b.tex(1, 0.32f);
    b.box("Chest Vent", {0.18f,0.44f,0.22f}, {0.08f,0.035f,0.03f}, 0x1c2028, 0.4f, 0.8f, 0.01f, {0,0,0}, 0, CSG_SUBTRACT); b.pairX();
    b.tor("Reactor Ring", {0,0.34f,0.23f}, 0.105f, 0.024f, 0x2c323e, 0.22f, 0.92f, {90,0,0});
    b.sph("Reactor Core", {0,0.34f,0.22f}, 0.082f, 0xffb44c, 0.1f); b.emit(10.0f, 0xff9b33);
    b.cyl("Waist Hydraulic", {0,-0.04f,0}, 0.16f, 0.12f, 0x2c323e, 0.28f, 0.88f);
    b.box("Pelvis Armor", {0,-0.16f,0}, {0.26f,0.09f,0.19f}, 0xd8e0ea, 0.20f, 0.82f, 0.035f);
    b.box("Pauldron", {0.42f,0.48f,0}, {0.13f,0.12f,0.14f}, 0xe59a4a, 0.22f, 0.72f, 0.04f, {0,0,-15}); b.coat(0.6f); b.pairX();
    b.cap("Upper Arm", {0.44f,0.26f,0}, 0.068f, 0.13f, 0x343a46, 0.28f, 0.88f); b.pairX();
    b.cyl("Elbow Joint", {0.44f,0.10f,0}, 0.072f, 0.065f, 0xd9ab4c, 0.20f, 0.92f, {0,0,90}); b.pairX();
    b.box("Forearm Armor", {0.44f,-0.08f,0.02f}, {0.082f,0.15f,0.088f}, 0xd8e0ea, 0.20f, 0.82f, 0.03f); b.pairX();
    b.box("Thigh Armor", {0.17f,-0.38f,0}, {0.105f,0.18f,0.115f}, 0xc2ccd8, 0.22f, 0.82f, 0.035f); b.pairX();
    b.cyl("Knee Joint", {0.17f,-0.56f,0}, 0.078f, 0.08f, 0x2c323e, 0.28f, 0.88f, {0,0,90}); b.pairX();
    b.box("Shin Greave", {0.17f,-0.74f,0.01f}, {0.095f,0.16f,0.11f}, 0xd8e0ea, 0.20f, 0.82f, 0.03f); b.pairX();
    b.box("Mecha Boot", {0.17f,-0.92f,0.06f}, {0.115f,0.065f,0.19f}, 0x2c323e, 0.28f, 0.88f, 0.028f); b.pairX();
    break;

  case 12: // Snowman
    b.sph("Bottom Ball", {0,-0.52f,0}, 0.48f, 0xf2f6fa, 0.72f); b.sss(0.3f);
    b.sph("Mid Ball", {0,0.08f,0}, 0.35f, 0xf2f6fa, 0.72f, 0, 0.08f); b.sss(0.3f);
    b.sph("Head", {0,0.56f,0}, 0.24f, 0xf2f6fa, 0.72f, 0, 0.05f); b.sss(0.3f);
    b.cone("Carrot Nose", {0,0.55f,0.28f}, 0.045f, 0.14f, 0xf27824, 0.55f, 0, 0.01f, {90,0,0});
    b.sph("Eye", {0.09f,0.62f,0.21f}, 0.028f, 0x181a20, 0.2f); b.pairX();
    b.tor("Scarf", {0,0.36f,0}, 0.21f, 0.048f, 0xcc2e2e, 0.85f);
    b.cyl("Hat Brim", {0,0.78f,0}, 0.26f, 0.025f, 0x1e2028, 0.65f);
    b.cyl("Hat Top", {0,0.94f,0}, 0.16f, 0.15f, 0x1e2028, 0.65f);
    break;

  case 13: // Teddy Bear
    b.ell("Belly", {0,-0.32f,0}, {0.38f,0.42f,0.34f}, 0x9e6338, 0.88f);
    b.sph("Head", {0,0.32f,0.02f}, 0.30f, 0x9e6338, 0.88f, 0, 0.08f);
    b.sph("Ear", {0.24f,0.56f,0}, 0.10f, 0x9e6338, 0.88f, 0, 0.03f); b.pairX();
    b.ell("Snout", {0,0.24f,0.26f}, {0.13f,0.10f,0.10f}, 0xd6ad85, 0.85f, 0, {0,0,0}, 0.03f);
    b.sph("Nose", {0,0.28f,0.35f}, 0.042f, 0x241914, 0.25f);
    b.sph("Eye", {0.11f,0.38f,0.26f}, 0.035f, 0x141214, 0.12f); b.coat(0.9f); b.pairX();
    b.cap("Arm", {0.42f,-0.16f,0.08f}, 0.11f, 0.18f, 0x9e6338, 0.88f, 0, {18,0,-32}, 0.05f); b.pairX();
    b.cap("Leg", {0.24f,-0.72f,0.14f}, 0.13f, 0.16f, 0x9e6338, 0.88f, 0, {72,0,0}, 0.05f); b.pairX();
    break;

  case 14: // Cat
    b.ell("Body", {0,-0.46f,0}, {0.26f,0.26f,0.46f}, 0xd98a45, 0.82f);
    b.sph("Head", {0,-0.12f,0.42f}, 0.24f, 0xd98a45, 0.82f, 0, 0.06f);
    b.cone("Ear", {0.14f,0.14f,0.42f}, 0.08f, 0.12f, 0xd98a45, 0.82f, 0, 0.01f, {0,0,-14}, 0.02f); b.pairX();
    b.sph("Eye", {0.09f,-0.08f,0.63f}, 0.035f, 0x52c445, 0.10f); b.coat(1.0f); b.pairX();
    b.cap("Leg", {0.15f,-0.74f,0.28f}, 0.065f, 0.22f, 0xd98a45, 0.82f, 0, {0,0,0}, 0.03f); b.quadXZ();
    {
      auto& c = b.push("Tail", SHAPE_CURVE, {0,-0.36f,-0.40f}, {0.5f,0.5f,0.5f}, 0xd98a45, 0.82f);
      c.curveCount=3; c.cp[0]={0,0,0}; c.cp[1]={0,0.32f,-0.22f}; c.cp[2]={0,0.54f,-0.06f};
      c.cr[0]=0.05f; c.cr[1]=0.042f; c.cr[2]=0.035f; c.k=0.04f;
    }
    break;

  case 15: // Dog
    b.ell("Body", {0,-0.42f,0}, {0.28f,0.26f,0.52f}, 0x8f5b34, 0.84f);
    b.sph("Head", {0,-0.08f,0.48f}, 0.25f, 0x8f5b34, 0.84f, 0, 0.06f);
    b.box("Muzzle", {0,-0.14f,0.72f}, {0.11f,0.09f,0.14f}, 0xb58055, 0.82f, 0, 0.05f, {0,0,0}, 0.04f);
    b.sph("Nose", {0,-0.09f,0.85f}, 0.042f, 0x181515, 0.2f);
    b.ell("Ear", {0.24f,-0.14f,0.44f}, {0.06f,0.16f,0.09f}, 0x5c371c, 0.84f, 0, {0,0,-12}, 0.02f); b.pairX();
    b.cap("Leg", {0.17f,-0.72f,0.34f}, 0.072f, 0.24f, 0x8f5b34, 0.84f, 0, {0,0,0}, 0.03f); b.quadXZ();
    b.cap("Tail", {0,-0.24f,-0.54f}, 0.045f, 0.18f, 0x8f5b34, 0.84f, 0, {-40,0,0}, 0.03f);
    break;

  case 16: // Bird
    b.ell("Body", {0,-0.18f,0}, {0.26f,0.24f,0.38f}, 0x3b86d1, 0.55f);
    b.sph("Head", {0,0.08f,0.28f}, 0.18f, 0x3b86d1, 0.55f, 0, 0.06f);
    b.cone("Beak", {0,0.06f,0.50f}, 0.055f, 0.11f, 0xf2b129, 0.35f, 0, 0.01f, {90,0,0});
    b.sph("Eye", {0.10f,0.12f,0.40f}, 0.028f, 0x121418, 0.1f); b.pairX();
    b.ell("Wing", {0.30f,-0.14f,-0.02f}, {0.22f,0.05f,0.28f}, 0x2b6cb0, 0.55f, 0, {0,-10,-16}, 0.03f); b.pairX();
    b.box("Tail", {0,-0.12f,-0.46f}, {0.14f,0.025f,0.20f}, 0x2b6cb0, 0.55f, 0, 0.01f, {16,0,0});
    b.cyl("Leg", {0.09f,-0.58f,0}, 0.02f, 0.20f, 0xe89b2e, 0.5f); b.pairX();
    break;

  case 17: // Fish
    b.ell("Body", {0,0,0}, {0.18f,0.34f,0.58f}, 0xf27d35, 0.25f, 0.15f); b.coat(0.8f);
    b.trap("Tail Fin", {0,0,-0.68f}, {0.03f,0.28f,0.20f}, 0.02f, 0xf7a440, 0.35f, 0, 0.01f, {0,90,0});
    b.cone("Dorsal Fin", {0,0.34f,-0.05f}, 0.12f, 0.18f, 0xf7a440, 0.35f, 0, 0.02f, {-25,0,0});
    b.ell("Side Fin", {0.20f,-0.06f,0.08f}, {0.14f,0.04f,0.10f}, 0xf7a440, 0.35f, 0, {0,25,-22}); b.pairX();
    b.sph("Eye", {0.12f,0.08f,0.38f}, 0.048f, 0xf8f8ff, 0.1f); b.pairX();
    b.sph("Pupil", {0.14f,0.08f,0.41f}, 0.025f, 0x101216, 0.05f); b.pairX();
    break;

  case 18: // Ghost
    b.cap("Body", {0,-0.08f,0}, 0.38f, 0.36f, 0xeef4ff, 0.35f); b.sss(0.75f); b.emit(0.45f, 0xcce4ff);
    b.sph("Hem", {0.26f,-0.56f,0.18f}, 0.16f, 0xeef4ff, 0.35f, 0, 0.10f); b.quadXZ();
    b.ell("Eye", {0.14f,0.22f,0.34f}, {0.06f,0.09f,0.04f}, 0x141822, 0.2f); b.pairX();
    b.ell("Mouth", {0,0.04f,0.36f}, {0.07f,0.10f,0.04f}, 0x141822, 0.2f);
    b.cap("Arm", {0.42f,-0.04f,0.14f}, 0.09f, 0.16f, 0xeef4ff, 0.35f, 0, {28,0,-40}, 0.08f); b.pairX();
    break;

  case 19: // Alien
    b.ell("Cranium", {0,0.68f,0}, {0.24f,0.30f,0.26f}, 0x62b856, 0.32f); b.sss(0.55f); b.coat(0.35f);
    b.ell("Eye", {0.11f,0.64f,0.22f}, {0.085f,0.11f,0.04f}, 0x0c0e14, 0.05f, 0, {0,18,-18}); b.coat(1.0f); b.pairX();
    b.cap("Torso", {0,0.12f,0}, 0.14f, 0.28f, 0x56a64c, 0.35f, 0, {0,0,0}, 0.08f); b.sss(0.5f);
    b.cap("Arm", {0.26f,0.04f,0}, 0.045f, 0.34f, 0x56a64c, 0.35f, 0, {0,0,14}, 0.05f); b.pairX();
    b.cap("Leg", {0.12f,-0.54f,0}, 0.055f, 0.38f, 0x56a64c, 0.35f, 0, {0,0,-4}, 0.05f); b.pairX();
    break;

  // ===========================================================================
  // 20..29: NATURE & PLANTS
  // ===========================================================================
  case 20: // Oak Tree (Multi-Branch Sculpted Oak)
    b.cyl("Main Trunk", {0,-0.40f,0}, 0.21f, 0.60f, 0x5c3b24, 0.86f, 0, {0,0,0}, -0.34f); b.tex(3, 0.65f, 2.0f, 2);
    b.cone("Root Flare", {0,-0.86f,0}, 0.38f, 0.18f, 0x52341f, 0.88f, 0, 0.06f, {0,0,0}, 0.12f);
    {
      auto& c = b.push("Limb 1", SHAPE_CURVE, {0,0.02f,0}, {0.5f,0.5f,0.5f}, 0x5c3b24, 0.86f);
      c.curveCount=3; c.cp[0]={0,0,0}; c.cp[1]={0.28f,0.26f,0.10f}; c.cp[2]={0.56f,0.44f,0.18f};
      c.cr[0]=0.11f; c.cr[1]=0.075f; c.cr[2]=0.045f; c.k=0.08f;
    }
    {
      auto& c = b.push("Limb 2", SHAPE_CURVE, {0,0.04f,0}, {0.5f,0.5f,0.5f}, 0x5c3b24, 0.86f);
      c.curveCount=3; c.cp[0]={0,0,0}; c.cp[1]={-0.26f,0.28f,-0.12f}; c.cp[2]={-0.54f,0.48f,-0.20f};
      c.cr[0]=0.10f; c.cr[1]=0.07f; c.cr[2]=0.04f; c.k=0.08f;
    }
    {
      auto& c = b.push("Limb 3", SHAPE_CURVE, {0,0.06f,0}, {0.5f,0.5f,0.5f}, 0x5c3b24, 0.86f);
      c.curveCount=3; c.cp[0]={0,0,0}; c.cp[1]={-0.06f,0.34f,0.26f}; c.cp[2]={-0.14f,0.58f,0.46f};
      c.cr[0]=0.095f; c.cr[1]=0.065f; c.cr[2]=0.04f; c.k=0.08f;
    }
    b.ell("Canopy Core", {0,0.68f,0}, {0.68f,0.52f,0.64f}, 0x2f6928, 0.74f); b.sss(0.45f);
    b.sph("Crown R", {0.58f,0.52f,0.16f}, 0.44f, 0x3e8235, 0.72f, 0, 0.22f); b.sss(0.50f);
    b.sph("Crown L", {-0.56f,0.56f,-0.18f}, 0.46f, 0x35752e, 0.72f, 0, 0.22f); b.sss(0.50f);
    b.sph("Crown F", {-0.14f,0.64f,0.48f}, 0.40f, 0x4b963d, 0.70f, 0, 0.20f); b.sss(0.55f);
    b.sph("Crown B", {0.18f,0.60f,-0.46f}, 0.42f, 0x285c23, 0.76f, 0, 0.20f); b.sss(0.45f);
    b.sph("Crown Sun Top", {0.06f,1.06f,0.08f}, 0.44f, 0x5cab44, 0.68f, 0, 0.22f); b.sss(0.60f);
    b.sph("Sub Cluster", {-0.38f,0.92f,0.22f}, 0.30f, 0x529e3f, 0.70f, 0, 0.18f); b.sss(0.55f);
    break;

  case 21: // Pine Tree
    b.cyl("Trunk", {0,-0.52f,0}, 0.14f, 0.48f, 0x593922, 0.86f, 0, {0,0,0}, -0.20f); b.tex(3, 0.5f, 1.5f, 2);
    b.cone("Tier 1", {0,-0.12f,0}, 0.76f, 0.44f, 0x23522d, 0.76f, 0, 0.04f); b.sss(0.3f);
    b.cone("Tier 2", {0,0.28f,0}, 0.62f, 0.42f, 0x2a6135, 0.74f, 0, 0.04f, {0,0,0}, 0.06f); b.sss(0.35f);
    b.cone("Tier 3", {0,0.66f,0}, 0.46f, 0.38f, 0x33733e, 0.72f, 0, 0.03f, {0,0,0}, 0.06f); b.sss(0.38f);
    b.cone("Tier 4", {0,1.00f,0}, 0.28f, 0.34f, 0x3e8749, 0.70f, 0, 0.02f, {0,0,0}, 0.05f); b.sss(0.4f);
    break;

  case 22: // Palm Tree
    {
      auto& c = b.push("Trunk", SHAPE_CURVE, {0,-0.98f,0}, {0.5f,0.5f,0.5f}, 0x7d5838, 0.85f);
      c.curveCount=3; c.cp[0]={0,0,0}; c.cp[1]={0.22f,0.95f,0}; c.cp[2]={-0.08f,1.88f,0};
      c.cr[0]=0.14f; c.cr[1]=0.10f; c.cr[2]=0.07f; b.tex(3, 0.5f);
    }
    for (int i = 0; i < 5; i++) {
      float a = i * 72.0f;
      b.ell("Frond", {-0.08f + std::cos(a*0.01745f)*0.48f, 0.84f, std::sin(a*0.01745f)*0.48f},
            {0.52f,0.04f,0.16f}, 0x458f38, 0.65f, 0, {0,-a,-24}); b.sss(0.45f);
    }
    b.sph("Coconut", {-0.04f,0.78f,0.08f}, 0.075f, 0x4a2e18, 0.75f);
    break;

  case 23: // Cactus
    b.cap("Main Stem", {0,-0.16f,0}, 0.20f, 0.64f, 0x3a8244, 0.72f); b.sss(0.35f);
    b.cap("Arm R", {0.34f,0.06f,0}, 0.13f, 0.26f, 0x3a8244, 0.72f, 0, {0,0,-8}, 0.08f);
    b.cap("Arm R Link", {0.18f,-0.12f,0}, 0.12f, 0.14f, 0x3a8244, 0.72f, 0, {0,0,90}, 0.08f);
    b.cap("Arm L", {-0.32f,0.22f,0}, 0.12f, 0.22f, 0x3a8244, 0.72f, 0, {0,0,8}, 0.08f);
    b.cap("Arm L Link", {-0.17f,0.04f,0}, 0.11f, 0.13f, 0x3a8244, 0.72f, 0, {0,0,90}, 0.08f);
    break;

  case 24: // Mushroom
    b.cyl("Stem", {0,-0.48f,0}, 0.16f, 0.50f, 0xf2e8d5, 0.72f, 0, {0,0,0}, -0.25f); b.sss(0.5f);
    b.ell("Cap", {0,0.08f,0}, {0.58f,0.34f,0.58f}, 0xd6362e, 0.42f); b.coat(0.35f); b.sss(0.35f);
    b.box("Cap Cut", {0,-0.18f,0}, {0.65f,0.18f,0.65f}, 0xf2e8d5, 0.7f, 0, 0, {0,0,0}, 0, CSG_SUBTRACT);
    b.sph("Spot", {0.26f,0.24f,0.24f}, 0.09f, 0xf8f4ec, 0.65f, 0, 0.03f, CSG_PAINT); b.quadXZ();
    b.sph("Top Spot", {0,0.40f,0}, 0.11f, 0xf8f4ec, 0.65f, 0, 0.03f, CSG_PAINT);
    break;

  case 25: // Flower
    b.cyl("Stem", {0,-0.44f,0}, 0.035f, 0.54f, 0x3c8a36, 0.65f); b.sss(0.4f);
    b.ell("Leaf", {0.20f,-0.52f,0}, {0.18f,0.03f,0.09f}, 0x499e42, 0.65f, 0, {0,0,28}); b.pairX();
    b.sph("Center", {0,0.18f,0}, 0.14f, 0xf5c238, 0.55f); b.sss(0.4f);
    for (int i = 0; i < 6; i++) {
      float a = i * 60.0f * 0.0174533f;
      b.ell("Petal", {std::cos(a)*0.24f, 0.18f + std::sin(a)*0.24f, 0.02f}, {0.14f,0.14f,0.04f}, 0xe85a8f, 0.50f); b.sss(0.55f);
    }
    break;

  case 26: // Potted Plant
    b.cyl("Terracotta Pot", {0,-0.64f,0}, 0.30f, 0.34f, 0xb85c3a, 0.74f, 0, {0,0,0}, 0.25f);
    b.tor("Pot Rim", {0,-0.32f,0}, 0.35f, 0.045f, 0xb85c3a, 0.74f);
    b.cyl("Soil", {0,-0.34f,0}, 0.30f, 0.04f, 0x3b2a1e, 0.92f);
    for (int i = 0; i < 5; i++) {
      float a = i * 72.0f;
      b.ell("Leaf", {std::cos(a*0.01745f)*0.22f, 0.05f, std::sin(a*0.01745f)*0.22f},
            {0.12f,0.42f,0.04f}, 0x36803e, 0.55f, 0, {24,-a,0}); b.sss(0.45f);
    }
    break;

  case 27: // Boulder
    b.ell("Main Rock", {0,-0.52f,0}, {0.72f,0.48f,0.58f}, 0x747a82, 0.84f, 0, {8,18,-12}); b.tex(4, 0.35f);
    b.ell("Side Rock", {0.56f,-0.68f,0.22f}, {0.42f,0.32f,0.38f}, 0x636970, 0.86f, 0, {-14,35,20}, 0.14f);
    b.sph("Moss Cap", {-0.10f,-0.12f,0.06f}, 0.44f, 0x4d7c38, 0.88f, 0, 0.22f, CSG_PAINT);
    b.ell("Pebble", {-0.62f,-0.82f,0.32f}, {0.22f,0.16f,0.20f}, 0x808790, 0.82f);
    break;

  case 28: // Mountain
    b.pyr("Main Peak", {0,-0.10f,0}, 1.35f, 1.45f, 0x5c636e, 0.86f);
    b.pyr("Side Peak", {0.72f,-0.45f,0.25f}, 0.85f, 0.92f, 0x525863, 0.88f, 0, {0,28,0}, 0.12f);
    b.pyr("Ridge Peak", {-0.68f,-0.50f,-0.20f}, 0.80f, 0.85f, 0x646b75, 0.88f, 0, {0,-22,0}, 0.12f);
    b.sph("Snow Cap", {0,0.55f,0}, 0.56f, 0xf2f6fc, 0.72f, 0, 0.15f, CSG_PAINT);
    break;

  case 29: // Campfire
    for (int i = 0; i < 6; i++) {
      float a = i * 60.0f * 0.0174533f;
      b.ell("Stone", {std::cos(a)*0.48f, -0.88f, std::sin(a)*0.48f}, {0.14f,0.10f,0.12f}, 0x6e737a, 0.86f);
    }
    b.cyl("Log A", {0,-0.86f,0}, 0.065f, 0.36f, 0x543620, 0.85f, 0, {78,30,0});
    b.cyl("Log B", {0,-0.86f,0}, 0.065f, 0.36f, 0x543620, 0.85f, 0, {78,-45,0});
    b.cone("Outer Flame", {0,-0.48f,0}, 0.24f, 0.42f, 0xff5a1f, 0.3f, 0, 0.08f); b.emit(8.0f, 0xff5a1f);
    b.cone("Inner Flame", {0,-0.58f,0}, 0.14f, 0.28f, 0xffd24c, 0.2f, 0, 0.05f); b.emit(12.0f, 0xffd24c);
    break;

  // ===========================================================================
  // 30..39: ARCHITECTURE
  // ===========================================================================
  case 30: // House (Architectural Cottage with Trim, Porch & Framed Windows)
    b.box("Stone Plinth", {0,-0.90f,0}, {0.86f,0.10f,0.72f}, 0x6b7078, 0.86f, 0, 0.02f); b.tex(5, 0.45f, 2.5f);
    b.box("Walls", {0,-0.28f,0}, {0.78f,0.54f,0.64f}, 0xe6dccb, 0.80f, 0, 0.015f); b.tex(5, 0.35f, 2.2f);
    b.box("Corner Timber", {0.78f,-0.28f,0.64f}, {0.045f,0.56f,0.045f}, 0x54351e, 0.60f, 0, 0.01f); b.quadXZ();
    b.trap("Roof", {0,0.58f,0}, {0.98f,0.38f,0.80f}, 0.03f, 0x8f3c2e, 0.72f, 0, 0.02f); b.tex(7, 0.25f, 3.0f);
    b.box("Ridge Beam", {0,0.96f,0}, {0.06f,0.045f,0.82f}, 0x4a2c18, 0.6f, 0, 0.01f);
    b.box("Chimney", {0.46f,0.76f,-0.22f}, {0.13f,0.30f,0.13f}, 0x7a4236, 0.84f, 0, 0.015f); b.tex(5, 0.55f);
    b.box("Chimney Cap", {0.46f,1.07f,-0.22f}, {0.16f,0.03f,0.16f}, 0x5c6068, 0.75f, 0, 0.01f);
    b.box("Door Frame", {0,-0.56f,0.64f}, {0.22f,0.32f,0.045f}, 0x4a2e1a, 0.58f, 0, 0.01f);
    b.box("Door Panel", {0,-0.58f,0.66f}, {0.17f,0.29f,0.03f}, 0x6e4324, 0.52f, 0, 0.01f); b.tex(3, 0.55f);
    b.sph("Door Knob", {0.11f,-0.58f,0.70f}, 0.022f, 0xd9ab4c, 0.20f, 0.94f);
    b.box("Porch Step", {0,-0.92f,0.82f}, {0.30f,0.06f,0.14f}, 0x7c8088, 0.85f, 0, 0.015f);
    b.box("Window Frame", {0.46f,-0.22f,0.64f}, {0.19f,0.20f,0.045f}, 0xf2eee6, 0.55f, 0, 0.01f); b.pairX();
    b.box("Window Glow", {0.46f,-0.22f,0.66f}, {0.15f,0.16f,0.03f}, 0xffe29e, 0.1f, 0, 0.005f); b.emit(5.0f, 0xffcf70); b.pairX();
    b.box("Window Sill", {0.46f,-0.43f,0.68f}, {0.22f,0.025f,0.06f}, 0x5c6068, 0.72f, 0, 0.008f); b.pairX();
    break;

  case 31: // Skyscraper
    b.box("Base Tower", {0,-0.15f,0}, {0.54f,0.85f,0.54f}, 0x3b4d63, 0.22f, 0.65f, 0.02f); b.tex(0, 0.35f, 4.0f);
    b.box("Upper Tier", {0,0.78f,0}, {0.38f,0.42f,0.38f}, 0x4c627d, 0.20f, 0.70f, 0.02f); b.tex(0, 0.35f, 3.0f);
    b.cyl("Spire", {0,1.42f,0}, 0.03f, 0.36f, 0xdce4ed, 0.2f, 0.9f, {0,0,0}, -0.6f);
    b.sph("Beacon", {0,1.78f,0}, 0.045f, 0xff3b3b, 0.2f); b.emit(8.0f, 0xff3b3b);
    break;

  case 32: // Castle Tower
    b.cyl("Tower Shaft", {0,-0.12f,0}, 0.44f, 0.86f, 0x8d9299, 0.84f); b.tex(5, 0.45f, 2.5f, 2);
    b.cyl("Crown Ring", {0,0.78f,0}, 0.50f, 0.14f, 0x7a7f87, 0.84f);
    b.cyl("Inner Cut", {0,0.86f,0}, 0.38f, 0.16f, 0x555a60, 0.85f, 0, {0,0,0}, 0, 0, CSG_SUBTRACT);
    b.box("Merlon", {0.44f,0.96f,0}, {0.09f,0.10f,0.14f}, 0x7a7f87, 0.84f, 0, 0.01f); b.pairX();
    b.box("Merlon Z", {0,0.96f,0.44f}, {0.14f,0.10f,0.09f}, 0x7a7f87, 0.84f, 0, 0.01f); b.pairZ();
    b.box("Gate", {0,-0.74f,0.40f}, {0.18f,0.26f,0.12f}, 0x4d321c, 0.75f, 0, 0.02f);
    break;

  case 33: // Lighthouse
    b.cyl("Tower", {0,-0.12f,0}, 0.36f, 0.86f, 0xf2f0eb, 0.65f, 0, {0,0,0}, -0.32f); b.tex(7, 0.55f, 2.5f, 2);
    b.cyl("Gallery", {0,0.74f,0}, 0.32f, 0.05f, 0x2a2e36, 0.4f, 0.7f);
    b.cyl("Lantern", {0,0.94f,0}, 0.20f, 0.16f, 0xfff0b8, 0.15f); b.emit(9.0f, 0xffd466);
    b.cone("Cap Roof", {0,1.22f,0}, 0.28f, 0.18f, 0xc4342d, 0.45f, 0.2f);
    break;

  case 34: // Greek Column
    b.box("Base Plinth", {0,-0.88f,0}, {0.42f,0.10f,0.42f}, 0xebe6dc, 0.55f, 0, 0.015f); b.tex(4, 0.35f);
    b.tor("Base Torus", {0,-0.74f,0}, 0.28f, 0.06f, 0xebe6dc, 0.55f);
    b.cyl("Shaft", {0,0.02f,0}, 0.24f, 0.74f, 0xf0ece2, 0.52f, 0, {0,0,0}, -0.10f); b.tex(4, 0.35f, 1.5f, 2);
    b.tor("Neck Ring", {0,0.76f,0}, 0.24f, 0.05f, 0xebe6dc, 0.55f);
    b.box("Abacus", {0,0.88f,0}, {0.44f,0.09f,0.44f}, 0xebe6dc, 0.55f, 0, 0.02f);
    break;

  case 35: // Stone Arch
    b.box("Pillar", {0.72f,-0.32f,0}, {0.22f,0.68f,0.28f}, 0xc9bfa8, 0.80f, 0, 0.02f); b.tex(5, 0.4f); b.pairX();
    b.box("Arch Block", {0,0.52f,0}, {0.96f,0.42f,0.28f}, 0xc9bfa8, 0.80f, 0, 0.02f); b.tex(5, 0.4f);
    b.cyl("Arch Cutout", {0,0.22f,0}, 0.52f, 0.40f, 0x8a8272, 0.85f, 0, {90,0,0}, 0, 0, CSG_SUBTRACT);
    b.box("Keystone", {0,0.82f,0}, {0.18f,0.18f,0.32f}, 0xb5aa94, 0.78f, 0, 0.02f);
    break;

  case 36: // Bridge
    b.box("Deck", {0,-0.22f,0}, {1.50f,0.08f,0.46f}, 0x7c828c, 0.78f, 0, 0.02f);
    b.box("Arch Span", {0,-0.62f,0}, {1.30f,0.36f,0.40f}, 0x999286, 0.82f, 0, 0.02f); b.tex(5, 0.45f);
    b.cyl("Water Cut", {0,-0.88f,0}, 0.62f, 0.52f, 0x444444, 0.8f, 0, {90,0,0}, 0, 0, CSG_SUBTRACT);
    b.box("Railing", {0,-0.02f,0.42f}, {1.48f,0.12f,0.04f}, 0x626870, 0.72f, 0, 0.01f); b.pairZ();
    break;

  case 37: // Gazebo
    b.hex("Floor Base", {0,-0.90f,0}, 0.92f, 0.08f, 0xd8d2c5, 0.75f);
    for (int i = 0; i < 6; i++) {
      float a = i * 60.0f * 0.0174533f;
      b.cyl("Post", {std::cos(a)*0.76f, -0.22f, std::sin(a)*0.76f}, 0.055f, 0.62f, 0xf0ece4, 0.55f);
    }
    b.cone("Roof", {0,0.68f,0}, 1.05f, 0.42f, 0x8f3e32, 0.68f, 0, 0.03f);
    break;

  case 38: // Windmill
    b.cyl("Body", {0,-0.16f,0}, 0.44f, 0.82f, 0xdfd4c0, 0.82f, 0, {0,0,0}, -0.35f); b.tex(5, 0.35f, 2.0f, 2);
    b.cone("Cap", {0,0.82f,0}, 0.36f, 0.24f, 0x6e442c, 0.75f);
    b.cyl("Hub", {0,0.48f,0.34f}, 0.08f, 0.14f, 0x4a301e, 0.6f, 0, {90,0,0});
    b.box("Blade V", {0,0.48f,0.42f}, {0.09f,0.78f,0.02f}, 0xc79256, 0.65f, 0, 0.01f, {0,0,22});
    b.box("Blade H", {0,0.48f,0.42f}, {0.78f,0.09f,0.02f}, 0xc79256, 0.65f, 0, 0.01f, {0,0,22});
    break;

  case 39: // Pyramid Temple
    for (int i = 0; i < 5; i++) {
      float w = 1.15f - i * 0.19f;
      b.box("Step", {0,-0.84f + i*0.24f,0}, {w,0.12f,w}, 0xd1b88a, 0.84f, 0, 0.015f); b.tex(5, 0.3f, 2.5f);
    }
    b.box("Sanctum", {0,0.42f,0}, {0.32f,0.20f,0.32f}, 0xc4aa7c, 0.82f, 0, 0.015f);
    b.box("Stairs", {0,-0.32f,0.68f}, {0.26f,0.64f,0.48f}, 0xc9b082, 0.85f, 0, 0.01f, {36,0,0});
    break;

  // ===========================================================================
  // 40..49: VEHICLES
  // ===========================================================================
  case 40: // Sports Car (Sculpted GT Supercar)
    b.box("Main Chassis", {0,-0.60f,0}, {1.28f,0.21f,0.58f}, 0xcf2424, 0.12f, 0.42f, 0.10f); b.coat(1.0f);
    b.ell("Rear Haunch", {-0.58f,-0.46f,0}, {0.68f,0.22f,0.59f}, 0xcf2424, 0.12f, 0.42f, {0,0,0}, 0.10f); b.coat(1.0f);
    b.ell("Nose Slope", {0.82f,-0.56f,0}, {0.52f,0.16f,0.54f}, 0xcf2424, 0.12f, 0.42f, {0,0,-8}, 0.08f); b.coat(1.0f);
    b.box("Side Intake", {-0.18f,-0.60f,0.58f}, {0.28f,0.10f,0.10f}, 0x14171e, 0.5f, 0.2f, 0.03f, {0,0,0}, 0.02f, CSG_SUBTRACT); b.pairZ();
    b.ell("Cabin Glass", {-0.08f,-0.28f,0}, {0.64f,0.24f,0.45f}, 0x16202e, 0.04f, 0, {0,0,0}, 0.06f); b.glass(0.72f, 1.52f);
    b.box("Front Splitter", {1.22f,-0.78f,0}, {0.18f,0.025f,0.58f}, 0x1a1d24, 0.32f, 0.5f, 0.012f); b.tex(1, 0.6f);
    b.box("Rear Diffuser", {-1.24f,-0.76f,0}, {0.12f,0.06f,0.52f}, 0x1a1d24, 0.35f, 0.5f, 0.015f); b.tex(1, 0.6f);
    b.box("Spoiler Wing", {-1.16f,-0.16f,0}, {0.14f,0.022f,0.58f}, 0x1a1d24, 0.24f, 0.6f, 0.012f, {0,0,-8}); b.tex(1, 0.5f);
    b.box("Spoiler Strut", {-1.14f,-0.32f,0.34f}, {0.06f,0.16f,0.022f}, 0x20242c, 0.28f, 0.8f, 0.008f); b.pairZ();
    b.ell("Side Mirror", {0.32f,-0.34f,0.54f}, {0.075f,0.042f,0.095f}, 0xcf2424, 0.14f, 0.42f); b.coat(1.0f); b.pairZ();
    b.cyl("Wheel Arch", {0.76f,-0.74f,0.54f}, 0.27f, 0.24f, 0x121418, 0.8f, 0, {90,0,0}, 0, 0.03f, CSG_SUBTRACT); b.quadXZ();
    b.cyl("Tire", {0.76f,-0.76f,0.50f}, 0.23f, 0.115f, 0x16181e, 0.78f, 0, {90,0,0}); b.quadXZ();
    b.cyl("Alloy Rim", {0.76f,-0.76f,0.565f}, 0.15f, 0.06f, 0xdce4ee, 0.16f, 0.96f, {90,0,0}); b.quadXZ();
    b.cyl("Brake Caliper", {0.76f,-0.76f,0.54f}, 0.075f, 0.068f, 0xe83828, 0.28f, 0.6f, {90,0,0}); b.quadXZ();
    b.cyl("Exhaust", {-1.28f,-0.74f,0.22f}, 0.045f, 0.08f, 0xd0d8e2, 0.18f, 0.96f, {0,0,90}); b.pairZ();
    b.box("LED Headlight", {1.24f,-0.54f,0.38f}, {0.06f,0.035f,0.13f}, 0xf2fbff, 0.1f, 0, 0.015f, {0,-16,0}); b.emit(8.5f, 0xe0f4ff); b.pairZ();
    b.box("LED Tailbar", {-1.26f,-0.48f,0}, {0.035f,0.032f,0.48f}, 0xff2222, 0.1f, 0, 0.012f); b.emit(7.5f, 0xff1e1e);
    break;

  case 41: // Pickup Truck
    b.box("Chassis", {0,-0.48f,0}, {1.28f,0.24f,0.58f}, 0x2d5e8c, 0.24f, 0.35f, 0.06f); b.coat(0.8f);
    b.box("Cab", {0.22f,-0.08f,0}, {0.48f,0.26f,0.52f}, 0x2d5e8c, 0.24f, 0.35f, 0.06f); b.coat(0.8f);
    b.box("Bed Cut", {-0.62f,-0.36f,0}, {0.56f,0.18f,0.48f}, 0x1c2026, 0.7f, 0, 0.02f, {0,0,0}, 0, CSG_SUBTRACT);
    b.box("Windshield", {0.56f,-0.06f,0}, {0.16f,0.18f,0.46f}, 0x1d2736, 0.05f, 0, 0.02f); b.glass(0.7f);
    b.cyl("Tire", {0.76f,-0.74f,0.54f}, 0.25f, 0.12f, 0x181a1f, 0.80f, 0, {90,0,0}); b.quadXZ();
    b.cyl("Rim", {0.76f,-0.74f,0.60f}, 0.13f, 0.06f, 0xd0d8e0, 0.22f, 0.9f, {90,0,0}); b.quadXZ();
    break;

  case 42: // Bus
    b.box("Bus Body", {0,-0.24f,0}, {1.45f,0.52f,0.54f}, 0xe8a82e, 0.28f, 0.15f, 0.08f); b.coat(0.65f);
    b.box("Window Band", {0.12f,-0.04f,0}, {1.26f,0.18f,0.56f}, 0x1c2633, 0.06f, 0, 0.03f); b.glass(0.55f);
    b.cyl("Wheel", {0.88f,-0.76f,0.50f}, 0.23f, 0.10f, 0x1a1c22, 0.80f, 0, {90,0,0}); b.quadXZ();
    b.box("Headlight", {1.43f,-0.52f,0.34f}, {0.04f,0.06f,0.10f}, 0xfff6d6, 0.1f, 0, 0.01f); b.emit(6.0f, 0xfff0c0); b.pairZ();
    break;

  case 43: // Airplane
    b.ell("Fuselage", {0,0,0}, {1.35f,0.22f,0.22f}, 0xeef2f7, 0.22f, 0.35f); b.coat(0.8f);
    b.box("Main Wings", {0.05f,-0.04f,0}, {0.32f,0.035f,1.35f}, 0xdce2ea, 0.24f, 0.45f, 0.03f, {0,0,0});
    b.box("Tail Wing", {-1.12f,0.04f,0}, {0.18f,0.025f,0.52f}, 0xdce2ea, 0.24f, 0.45f, 0.02f);
    b.trap("Tail Fin", {-1.12f,0.32f,0}, {0.26f,0.26f,0.03f}, 0.10f, 0xd43d3d, 0.28f, 0.2f);
    b.cyl("Engine", {0.16f,-0.16f,0.52f}, 0.09f, 0.20f, 0x454d59, 0.25f, 0.85f, {0,0,90}); b.pairZ();
    break;

  case 44: // Helicopter
    b.ell("Cabin", {0.12f,-0.32f,0}, {0.58f,0.34f,0.34f}, 0x365c44, 0.30f, 0.35f); b.coat(0.6f);
    b.ell("Cockpit Glass", {0.42f,-0.24f,0}, {0.32f,0.22f,0.28f}, 0x1c2a3a, 0.05f); b.glass(0.75f);
    b.cyl("Tail Boom", {-0.74f,-0.26f,0}, 0.08f, 0.56f, 0x365c44, 0.35f, 0.35f, {0,0,90}, -0.35f);
    b.box("Rotor Blade", {0.12f,0.16f,0}, {1.25f,0.015f,0.07f}, 0x22262e, 0.35f, 0.7f, 0.005f);
    b.box("Rotor Blade 2", {0.12f,0.16f,0}, {0.07f,0.015f,1.25f}, 0x22262e, 0.35f, 0.7f, 0.005f);
    b.cyl("Skid", {0.12f,-0.88f,0.34f}, 0.028f, 0.58f, 0x252830, 0.3f, 0.85f, {0,0,90}); b.pairZ();
    break;

  case 45: // Sailboat
    b.ell("Hull", {0,-0.62f,0}, {1.15f,0.32f,0.42f}, 0xf2f0eb, 0.25f); b.coat(0.75f);
    b.box("Deck Cut", {0,-0.32f,0}, {1.25f,0.22f,0.50f}, 0x8c5a34, 0.5f, 0, 0, {0,0,0}, 0, CSG_SUBTRACT);
    b.cyl("Mast", {0.08f,0.28f,0}, 0.032f, 0.86f, 0x7a4e2c, 0.55f);
    b.trap("Main Sail", {-0.28f,0.26f,0}, {0.42f,0.68f,0.025f}, 0.02f, 0xf7f4ec, 0.82f); b.sss(0.4f);
    b.trap("Jib Sail", {0.42f,0.14f,0}, {0.28f,0.56f,0.02f}, 0.02f, 0xdf583c, 0.82f); b.sss(0.4f);
    break;

  case 46: // Submarine
    b.cap("Hull", {0,-0.16f,0}, 0.34f, 0.88f, 0x2e3844, 0.35f, 0.75f, {0,0,90}); b.tex(2, 0.3f);
    b.cyl("Conning Tower", {0.18f,0.32f,0}, 0.16f, 0.24f, 0x2e3844, 0.35f, 0.75f);
    b.cyl("Periscope", {0.22f,0.64f,0}, 0.028f, 0.16f, 0xc8d2de, 0.2f, 0.9f);
    b.box("Dive Plane", {0.18f,0.34f,0}, {0.10f,0.025f,0.42f}, 0x2e3844, 0.35f, 0.75f, 0.01f);
    b.box("Tail Fin", {-1.08f,-0.16f,0}, {0.16f,0.42f,0.03f}, 0x2e3844, 0.35f, 0.75f, 0.01f);
    break;

  case 47: // Rocket
    b.cyl("Fuselage", {0,0.02f,0}, 0.28f, 0.68f, 0xf0f2f7, 0.25f, 0.25f); b.coat(0.75f);
    b.cone("Nose Cone", {0,0.92f,0}, 0.28f, 0.32f, 0xd63636, 0.28f, 0.2f, 0.02f);
    b.sph("Porthole", {0,0.32f,0.25f}, 0.10f, 0x4ad4ff, 0.06f); b.glass(0.8f);
    b.trap("Fin", {0.36f,-0.52f,0}, {0.18f,0.26f,0.03f}, 0.04f, 0xd63636, 0.3f); b.pairX();
    b.trap("Fin Z", {0,-0.52f,0.36f}, {0.18f,0.26f,0.03f}, 0.04f, 0xd63636, 0.3f, 0, 0.02f, {0,90,0}); b.pairZ();
    b.cone("Nozzle", {0,-0.78f,0}, 0.20f, 0.16f, 0x2b303a, 0.3f, 0.9f);
    b.cone("Exhaust", {0,-0.94f,0}, 0.14f, 0.18f, 0xff9d3b, 0.2f, 0, 0.04f, {180,0,0}); b.emit(10.0f, 0xff8c2b);
    break;

  case 48: // UFO Saucer
    b.ell("Saucer Disk", {0,0,0}, {1.15f,0.18f,1.15f}, 0xbcc6d4, 0.18f, 0.92f); b.tex(2, 0.3f);
    b.sph("Dome", {0,0.16f,0}, 0.44f, 0x6ce8ff, 0.05f); b.glass(0.82f, 1.45f);
    for (int i = 0; i < 8; i++) {
      float a = i * 45.0f * 0.0174533f;
      b.sph("Rim Light", {std::cos(a)*0.96f, -0.02f, std::sin(a)*0.96f}, 0.065f, 0x52ff9b, 0.1f); b.emit(7.0f, 0x42ff8c);
    }
    b.cyl("Core Glow", {0,-0.16f,0}, 0.34f, 0.05f, 0x4ae8ff, 0.1f); b.emit(6.0f, 0x4ae8ff);
    break;

  case 49: // Train Engine
    b.cyl("Boiler", {0.20f,-0.28f,0}, 0.32f, 0.68f, 0x1f242c, 0.32f, 0.78f, {0,0,90});
    b.box("Cab", {-0.64f,-0.10f,0}, {0.36f,0.48f,0.38f}, 0xb52e2e, 0.34f, 0.25f, 0.03f);
    b.box("Cab Roof", {-0.64f,0.40f,0}, {0.44f,0.05f,0.44f}, 0x262a33, 0.4f, 0.7f, 0.02f);
    b.cyl("Smokestack", {0.66f,0.22f,0}, 0.10f, 0.24f, 0x1a1e24, 0.35f, 0.85f, {0,0,0}, 0.25f);
    b.cyl("Wheel", {0.54f,-0.74f,0.36f}, 0.22f, 0.06f, 0xc4342d, 0.35f, 0.6f, {90,0,0}); b.quadXZ();
    b.sph("Headlamp", {0.90f,-0.22f,0}, 0.10f, 0xfff0b8, 0.1f); b.emit(8.0f, 0xffd86b);
    break;

  // ===========================================================================
  // 50..59: TECH & ELECTRONICS
  // ===========================================================================
  case 50: // Laptop
    b.box("Base", {0,-0.92f,0}, {0.72f,0.03f,0.50f}, 0xc8d0da, 0.22f, 0.88f, 0.015f); b.tex(2, 0.3f);
    b.box("Keyboard", {0,-0.89f,-0.04f}, {0.60f,0.01f,0.24f}, 0x1c2028, 0.6f, 0, 0.005f);
    b.box("Screen Lid", {0,-0.46f,-0.54f}, {0.72f,0.46f,0.025f}, 0xc8d0da, 0.22f, 0.88f, 0.015f, {-15,0,0});
    b.box("Display", {0,-0.46f,-0.52f}, {0.66f,0.40f,0.012f}, 0x3b86ff, 0.12f, 0, 0.005f, {-15,0,0}); b.emit(2.5f, 0x4a94ff);
    break;

  case 51: // Smartphone
    b.box("Chassis", {0,0,0}, {0.34f,0.68f,0.045f}, 0x242830, 0.20f, 0.88f, 0.04f); b.coat(0.8f);
    b.box("Screen", {0,0,0.038f}, {0.31f,0.64f,0.012f}, 0x162436, 0.06f, 0, 0.03f); b.emit(1.8f, 0x3b78cc);
    b.box("Camera Bump", {-0.14f,0.44f,-0.05f}, {0.11f,0.12f,0.02f}, 0x1c2028, 0.25f, 0.8f, 0.02f);
    b.cyl("Lens", {-0.14f,0.48f,-0.07f}, 0.04f, 0.015f, 0x10141c, 0.05f, 0.9f, {90,0,0});
    break;

  case 52: // Monitor
    b.box("Screen Frame", {0,0.06f,0}, {0.98f,0.56f,0.045f}, 0x1e222b, 0.35f, 0.4f, 0.02f);
    b.box("Display Panel", {0,0.06f,0.042f}, {0.92f,0.50f,0.012f}, 0x2a66b8, 0.12f, 0, 0.005f); b.emit(2.2f, 0x3d82d6);
    b.box("Stand Neck", {0,-0.62f,-0.08f}, {0.10f,0.28f,0.04f}, 0xb4bcc8, 0.22f, 0.88f, 0.01f);
    b.box("Stand Base", {0,-0.92f,0}, {0.36f,0.025f,0.24f}, 0xb4bcc8, 0.22f, 0.88f, 0.015f);
    break;

  case 53: // Camera (Pro DSLR with Grip, Hotshoe, Stepped Lens & Rear LCD)
    b.box("Camera Body", {0,-0.32f,0}, {0.58f,0.36f,0.23f}, 0x1e222a, 0.42f, 0.35f, 0.045f); b.tex(1, 0.30f);
    b.cap("Ergonomic Grip", {-0.50f,-0.32f,0.08f}, 0.14f, 0.24f, 0x181b22, 0.68f, 0, {0,0,0}, 0.04f);
    b.trap("Pentaprism", {0,0.12f,0}, {0.26f,0.14f,0.22f}, 0.14f, 0x1e222a, 0.35f, 0.45f, 0.03f);
    b.box("Hotshoe", {0,0.27f,0}, {0.11f,0.018f,0.10f}, 0xd0d8e2, 0.18f, 0.94f, 0.005f);
    b.cyl("Lens Mount", {0,-0.32f,0.24f}, 0.27f, 0.04f, 0xd0d8e2, 0.18f, 0.94f, {90,0,0});
    b.cyl("Lens Barrel", {0,-0.32f,0.42f}, 0.25f, 0.22f, 0x161920, 0.32f, 0.72f, {90,0,0});
    b.tor("Gold Ring", {0,-0.32f,0.52f}, 0.252f, 0.016f, 0xe59a4a, 0.20f, 0.94f, {90,0,0});
    b.cyl("Lens Hood", {0,-0.32f,0.62f}, 0.26f, 0.08f, 0x14171e, 0.42f, 0.5f, {90,0,0});
    b.cyl("Lens Recess", {0,-0.32f,0.66f}, 0.22f, 0.08f, 0x0c0e14, 0.2f, 0, {90,0,0}, 0, 0, CSG_SUBTRACT);
    b.sph("Front Element", {0,-0.32f,0.58f}, 0.19f, 0x3ea8ff, 0.03f); b.glass(0.88f, 1.56f);
    b.cyl("Mode Dial", {0.38f,0.08f,-0.02f}, 0.085f, 0.04f, 0x2a2f3a, 0.25f, 0.85f);
    b.cyl("Shutter", {-0.46f,0.08f,0.10f}, 0.052f, 0.03f, 0xd63636, 0.24f, 0.72f);
    b.box("Rear LCD", {0.06f,-0.34f,-0.235f}, {0.34f,0.24f,0.015f}, 0x1a2c40, 0.06f, 0, 0.01f); b.emit(1.4f, 0x3b78cc);
    break;

  case 54: // Headphones
    b.tor("Headband", {0,0.12f,0}, 0.48f, 0.055f, 0x22262e, 0.35f, 0.5f, {90,0,0});
    b.box("Band Cut", {0,-0.32f,0}, {0.65f,0.45f,0.25f}, 0x22262e, 0.5f, 0, 0, {0,0,0}, 0, CSG_SUBTRACT);
    b.cyl("Ear Cup", {0.48f,-0.20f,0}, 0.22f, 0.09f, 0x2b303a, 0.28f, 0.65f, {0,0,90}); b.pairX();
    b.tor("Cushion", {0.40f,-0.20f,0}, 0.18f, 0.055f, 0x181a20, 0.78f, 0, {0,0,90}); b.pairX();
    b.cyl("Accent", {0.57f,-0.20f,0}, 0.14f, 0.015f, 0xe59a4a, 0.22f, 0.9f, {0,0,90}); b.pairX();
    break;

  case 55: // Speaker
    b.box("Cabinet", {0,-0.16f,0}, {0.44f,0.78f,0.38f}, 0x252830, 0.48f, 0.15f, 0.04f); b.tex(3, 0.35f);
    b.tor("Woofer Ring", {0,-0.44f,0.38f}, 0.24f, 0.035f, 0x14161c, 0.55f, 0, {90,0,0});
    b.sph("Woofer Cone", {0,-0.44f,0.36f}, 0.12f, 0xd4a450, 0.28f, 0.85f);
    b.tor("Tweeter Ring", {0,0.24f,0.38f}, 0.14f, 0.025f, 0x14161c, 0.55f, 0, {90,0,0});
    b.sph("Tweeter Dome", {0,0.24f,0.36f}, 0.07f, 0xd4a450, 0.25f, 0.88f);
    break;

  case 56: // Game Controller
    b.box("Center", {0,0,0}, {0.52f,0.24f,0.12f}, 0x242832, 0.35f, 0.2f, 0.08f); b.coat(0.4f);
    b.cap("Grip", {0.54f,-0.22f,0}, 0.14f, 0.22f, 0x242832, 0.35f, 0.2f, {0,0,24}, 0.08f); b.pairX();
    b.cyl("Thumbstick", {0.26f,-0.04f,0.14f}, 0.075f, 0.04f, 0x16181e, 0.65f, 0, {90,0,0}); b.pairX();
    b.sph("Btn A", {0.36f,0.08f,0.13f}, 0.038f, 0x44d66c, 0.2f); b.emit(2.5f, 0x44d66c);
    b.sph("Btn B", {0.44f,0.00f,0.13f}, 0.038f, 0xf24a4a, 0.2f); b.emit(2.5f, 0xf24a4a);
    break;

  case 57: // Smartwatch
    b.tor("Band", {0,0,0}, 0.42f, 0.055f, 0x282d36, 0.72f, 0, {0,90,0});
    b.box("Watch Case", {0,0.42f,0}, {0.22f,0.06f,0.26f}, 0xc8d0da, 0.18f, 0.92f, 0.04f);
    b.box("Face", {0,0.48f,0}, {0.18f,0.015f,0.22f}, 0x162436, 0.05f, 0, 0.02f); b.emit(2.5f, 0x3ec4ff);
    b.cyl("Crown", {0.24f,0.42f,0}, 0.035f, 0.03f, 0xe59a4a, 0.2f, 0.9f, {0,0,90});
    break;

  case 58: // Drone
    b.box("Core", {0,0,0}, {0.26f,0.09f,0.34f}, 0xe8edf4, 0.25f, 0.25f, 0.05f); b.coat(0.7f);
    b.box("Arm A", {0,0,0}, {0.95f,0.03f,0.04f}, 0x262a33, 0.35f, 0.6f, 0.01f, {0,45,0});
    b.box("Arm B", {0,0,0}, {0.95f,0.03f,0.04f}, 0x262a33, 0.35f, 0.6f, 0.01f, {0,-45,0});
    b.cyl("Motor", {0.64f,0.05f,0.64f}, 0.07f, 0.05f, 0x22262e, 0.3f, 0.85f); b.quadXZ();
    b.tor("Prop Guard", {0.64f,0.09f,0.64f}, 0.24f, 0.018f, 0xe59a4a, 0.35f, 0.4f); b.quadXZ();
    b.sph("Camera", {0,-0.12f,0.28f}, 0.075f, 0x161a22, 0.1f, 0.8f);
    break;

  case 59: // Retro TV
    b.box("Wood Case", {0,-0.32f,0}, {0.72f,0.52f,0.42f}, 0x7d4c2a, 0.48f, 0, 0.04f); b.tex(3, 0.6f);
    b.box("CRT Screen", {-0.12f,-0.30f,0.40f}, {0.48f,0.38f,0.06f}, 0x3b4d5e, 0.08f, 0, 0.05f); b.coat(0.95f); b.emit(1.2f, 0x6ba6cc);
    b.cyl("Dial 1", {0.52f,-0.16f,0.43f}, 0.06f, 0.03f, 0xd4d8e0, 0.25f, 0.85f, {90,0,0});
    b.cyl("Dial 2", {0.52f,-0.36f,0.43f}, 0.06f, 0.03f, 0xd4d8e0, 0.25f, 0.85f, {90,0,0});
    b.cyl("Antenna", {0.16f,0.48f,0}, 0.012f, 0.38f, 0xd0d6de, 0.2f, 0.92f, {0,0,-28}); b.pairX();
    b.cyl("Leg", {0.54f,-0.90f,0.30f}, 0.032f, 0.10f, 0x4a2c18, 0.5f); b.quadXZ();
    break;

  // ===========================================================================
  // 60..69: KITCHEN & FOOD
  // ===========================================================================
  case 60: // Coffee Mug
    b.cyl("Body", {0,-0.46f,0}, 0.38f, 0.48f, 0xf0ece4, 0.18f); b.coat(0.85f);
    b.cyl("Cavity", {0,-0.38f,0}, 0.32f, 0.46f, 0xe8e2d8, 0.22f, 0, {0,0,0}, 0, 0, CSG_SUBTRACT);
    b.tor("Handle", {0.38f,-0.46f,0}, 0.22f, 0.055f, 0xf0ece4, 0.18f, 0, {90,0,0}, 0.04f); b.coat(0.85f);
    b.cyl("Coffee", {0,-0.24f,0}, 0.31f, 0.04f, 0x3a2012, 0.06f); b.coat(1.0f);
    break;

  case 61: // Wine Glass
    b.cyl("Base", {0,-0.94f,0}, 0.28f, 0.025f, 0xe8f6ff, 0.04f); b.glass(0.94f, 1.52f);
    b.cyl("Stem", {0,-0.46f,0}, 0.032f, 0.46f, 0xe8f6ff, 0.04f); b.glass(0.94f, 1.52f);
    b.ell("Bowl", {0,0.24f,0}, {0.34f,0.40f,0.34f}, 0xe8f6ff, 0.04f, 0, {0,0,0}, 0.04f); b.glass(0.94f, 1.52f);
    b.ell("Bowl Cut", {0,0.32f,0}, {0.30f,0.36f,0.30f}, 0xe8f6ff, 0.04f, 0, {0,0,0}, 0, CSG_SUBTRACT);
    b.cyl("Wine", {0,0.08f,0}, 0.26f, 0.14f, 0x7a1224, 0.06f); b.glass(0.75f, 1.34f);
    break;

  case 62: // Teapot
    b.ell("Body", {0,-0.48f,0}, {0.52f,0.42f,0.52f}, 0x3b7a8c, 0.18f); b.coat(0.9f);
    b.tor("Handle", {-0.48f,-0.44f,0}, 0.24f, 0.055f, 0x3b7a8c, 0.18f, 0, {90,0,0}, 0.04f); b.coat(0.9f);
    b.cyl("Spout", {0.56f,-0.32f,0}, 0.08f, 0.28f, 0x3b7a8c, 0.18f, 0, {0,0,-48}, -0.35f, 0.05f); b.coat(0.9f);
    b.cyl("Lid", {0,-0.06f,0}, 0.26f, 0.04f, 0x3b7a8c, 0.18f); b.coat(0.9f);
    b.sph("Knob", {0,0.04f,0}, 0.075f, 0xd4a450, 0.22f, 0.9f);
    break;

  case 63: // Frying Pan
    b.cyl("Pan Body", {0,-0.82f,0}, 0.62f, 0.12f, 0x262930, 0.32f, 0.85f);
    b.cyl("Pan Inside", {0,-0.76f,0}, 0.56f, 0.12f, 0x1c1e24, 0.35f, 0.8f, {0,0,0}, 0, 0, CSG_SUBTRACT);
    b.cap("Handle", {0.96f,-0.72f,0}, 0.055f, 0.38f, 0x1c1e24, 0.65f, 0, {0,0,78});
    break;

  case 64: // Cooking Pot
    b.cyl("Pot", {0,-0.48f,0}, 0.52f, 0.44f, 0xc8d0da, 0.20f, 0.92f); b.tex(2, 0.3f);
    b.cyl("Cavity", {0,-0.40f,0}, 0.46f, 0.42f, 0xb0b8c4, 0.22f, 0.9f, {0,0,0}, 0, 0, CSG_SUBTRACT);
    b.tor("Handle", {0.56f,-0.28f,0}, 0.12f, 0.032f, 0x282c34, 0.4f, 0.7f, {90,0,0}); b.pairX();
    b.cyl("Lid", {0,-0.02f,0}, 0.54f, 0.035f, 0xd4dce6, 0.18f, 0.92f);
    b.tor("Lid Handle", {0,0.08f,0}, 0.10f, 0.028f, 0x282c34, 0.4f, 0.7f, {90,0,0});
    break;

  case 65: // Bottle
    b.cyl("Body", {0,-0.44f,0}, 0.28f, 0.54f, 0x2e7d45, 0.06f); b.glass(0.85f, 1.52f);
    b.sph("Shoulder", {0,0.10f,0}, 0.28f, 0x2e7d45, 0.06f, 0, 0.06f); b.glass(0.85f, 1.52f);
    b.cyl("Neck", {0,0.48f,0}, 0.095f, 0.34f, 0x2e7d45, 0.06f, 0, {0,0,0}, 0, 0.06f); b.glass(0.85f, 1.52f);
    b.cyl("Cork", {0,0.84f,0}, 0.085f, 0.08f, 0xb88b58, 0.85f);
    b.cyl("Label", {0,-0.42f,0}, 0.285f, 0.24f, 0xf2e8d4, 0.75f);
    break;

  case 66: // Apple
    b.sph("Left Lobe", {-0.14f,-0.46f,0}, 0.44f, 0xd42c2c, 0.24f, 0, 0.16f); b.coat(0.75f); b.sss(0.35f);
    b.sph("Right Lobe", {0.14f,-0.46f,0}, 0.44f, 0xd42c2c, 0.24f, 0, 0.16f); b.coat(0.75f); b.sss(0.35f);
    b.cyl("Stem", {0,0.06f,0}, 0.025f, 0.14f, 0x5c3a20, 0.8f, 0, {0,0,-14});
    b.ell("Leaf", {0.14f,0.12f,0}, {0.14f,0.025f,0.07f}, 0x459438, 0.55f, 0, {0,0,26}); b.sss(0.4f);
    break;

  case 67: // Donut
    b.tor("Dough", {0,-0.74f,0}, 0.48f, 0.22f, 0xd99b52, 0.72f); b.sss(0.3f);
    b.tor("Icing", {0,-0.66f,0}, 0.48f, 0.19f, 0xf06ca4, 0.20f, 0, {0,0,0}, 0.04f); b.coat(0.85f);
    for (int i = 0; i < 6; i++) {
      float a = i * 60.0f * 0.0174533f;
      uint32_t sc = (i % 3 == 0) ? 0xffe44d : (i % 3 == 1 ? 0x4ae0ff : 0xffffff);
      b.cap("Sprinkle", {std::cos(a)*0.48f, -0.47f, std::sin(a)*0.48f}, 0.022f, 0.055f, sc, 0.25f, 0, {90, i*45.0f, 0});
    }
    break;

  case 68: // Birthday Cake
    b.cyl("Bottom Tier", {0,-0.70f,0}, 0.64f, 0.26f, 0xf5e8d8, 0.65f);
    b.cyl("Top Tier", {0,-0.24f,0}, 0.46f, 0.22f, 0xf28db4, 0.55f);
    b.tor("Frosting Rim", {0,-0.44f,0}, 0.62f, 0.055f, 0xffffff, 0.5f);
    b.cyl("Candle", {0,0.14f,0}, 0.032f, 0.16f, 0x4da6ff, 0.4f);
    b.cone("Flame", {0,0.36f,0}, 0.038f, 0.08f, 0xffc83d, 0.1f, 0, 0.02f); b.emit(10.0f, 0xffaa2b);
    break;

  case 69: // Burger
    b.cyl("Bottom Bun", {0,-0.84f,0}, 0.52f, 0.12f, 0xd49246, 0.74f);
    b.cyl("Patty", {0,-0.64f,0}, 0.54f, 0.10f, 0x4d2a18, 0.78f);
    b.box("Cheese", {0,-0.52f,0}, {0.48f,0.025f,0.48f}, 0xffb82e, 0.42f, 0, 0.01f, {0,25,0});
    b.cyl("Lettuce", {0,-0.46f,0}, 0.55f, 0.035f, 0x469e38, 0.65f); b.sss(0.4f);
    b.cyl("Tomato", {0,-0.38f,0}, 0.46f, 0.045f, 0xd9342b, 0.30f); b.coat(0.5f);
    b.ell("Top Bun", {0,-0.28f,0}, {0.54f,0.26f,0.54f}, 0xd99648, 0.68f);
    break;

  // ===========================================================================
  // 70..79: TOOLS & WEAPONS
  // ===========================================================================
  case 70: // Hammer
    b.cap("Handle", {0,-0.32f,0}, 0.065f, 0.60f, 0x8f5b32, 0.58f); b.tex(3, 0.6f);
    b.box("Head", {0,0.34f,0}, {0.34f,0.12f,0.12f}, 0x626a75, 0.26f, 0.90f, 0.02f);
    b.cyl("Face", {0.36f,0.34f,0}, 0.11f, 0.06f, 0x7a828e, 0.22f, 0.92f, {0,0,90});
    b.trap("Claw", {-0.38f,0.28f,0}, {0.16f,0.10f,0.10f}, 0.02f, 0x626a75, 0.26f, 0.90f, 0.02f, {0,0,-22});
    break;

  case 71: // Wrench
    b.box("Shaft", {0,0,0}, {0.10f,0.72f,0.04f}, 0xc8d0da, 0.20f, 0.94f, 0.02f);
    b.cyl("Head Top", {0,0.74f,0}, 0.24f, 0.045f, 0xc8d0da, 0.20f, 0.94f, {90,0,0});
    b.box("Jaw Cut", {0,0.88f,0}, {0.11f,0.16f,0.10f}, 0x222222, 0.5f, 0, 0, {0,0,0}, 0, CSG_SUBTRACT);
    b.tor("Box End", {0,-0.74f,0}, 0.16f, 0.055f, 0xc8d0da, 0.20f, 0.94f, {90,0,0});
    break;

  case 72: // Screwdriver
    b.cap("Grip", {0,-0.48f,0}, 0.12f, 0.28f, 0xd63636, 0.35f); b.coat(0.6f);
    b.cyl("Collar", {0,-0.12f,0}, 0.09f, 0.06f, 0x1e222a, 0.5f);
    b.cyl("Shaft", {0,0.36f,0}, 0.032f, 0.44f, 0xd0d8e2, 0.18f, 0.95f);
    b.box("Flat Tip", {0,0.84f,0}, {0.06f,0.08f,0.015f}, 0xd0d8e2, 0.18f, 0.95f, 0.005f);
    break;

  case 73: // Axe
    b.cap("Handle", {0,-0.24f,0}, 0.058f, 0.68f, 0x7d4c2a, 0.60f); b.tex(3, 0.6f);
    b.trap("Blade", {0.26f,0.36f,0}, {0.26f,0.22f,0.045f}, 0.08f, 0x8a929e, 0.22f, 0.92f, 0.015f, {0,0,90});
    b.box("Poll", {-0.08f,0.36f,0}, {0.10f,0.12f,0.08f}, 0x5c636e, 0.28f, 0.90f, 0.02f);
    break;

  case 74: // Sword (Hero Longsword with Fuller, Winged Guard & Gem)
    b.cap("Leather Grip", {0,-0.68f,0}, 0.044f, 0.19f, 0x452816, 0.74f);
    b.tor("Grip Ring", {0,-0.58f,0}, 0.046f, 0.012f, 0xd9ab4c, 0.20f, 0.94f);
    b.tor("Grip Ring 2", {0,-0.76f,0}, 0.046f, 0.012f, 0xd9ab4c, 0.20f, 0.94f);
    b.hex("Pommel", {0,-0.92f,0}, 0.088f, 0.055f, 0xd9ab4c, 0.18f, 0.95f, 0.015f, {90,0,0});
    b.box("Crossguard", {0,-0.44f,0}, {0.36f,0.042f,0.052f}, 0xd9ab4c, 0.18f, 0.95f, 0.018f);
    b.cone("Guard Wing", {0.38f,-0.40f,0}, 0.048f, 0.09f, 0xd9ab4c, 0.18f, 0.95f, 0.01f, {0,0,-72}); b.pairX();
    b.sph("Guard Gem", {0,-0.44f,0.048f}, 0.042f, 0x2496ff, 0.04f); b.glass(0.88f, 1.72f); b.emit(2.5f, 0x2496ff);
    b.box("Blade", {0,0.26f,0}, {0.078f,0.66f,0.022f}, 0xdce4ee, 0.12f, 0.97f, 0.01f);
    b.box("Fuller Groove", {0,0.16f,0.024f}, {0.022f,0.44f,0.016f}, 0x8c96a4, 0.20f, 0.95f, 0.008f, {0,0,0}, 0, CSG_SUBTRACT); b.pairZ();
    b.pyr("Blade Point", {0,1.02f,0}, 0.15f, 0.26f, 0xdce4ee, 0.12f, 0.97f);
    break;

  case 75: // Shield
    b.cyl("Disk", {0,0,0}, 0.72f, 0.045f, 0x2e4a7d, 0.35f, 0.45f, {90,0,0}); b.coat(0.5f);
    b.tor("Rim", {0,0,0}, 0.72f, 0.055f, 0xd4a448, 0.22f, 0.92f, {90,0,0});
    b.sph("Boss", {0,0,0.06f}, 0.16f, 0xd4a448, 0.20f, 0.94f);
    break;

  case 76: // Flashlight
    b.cyl("Body", {0,-0.24f,0}, 0.12f, 0.56f, 0x22262e, 0.32f, 0.85f); b.tex(1, 0.3f);
    b.cyl("Head", {0,0.42f,0}, 0.18f, 0.16f, 0x2b303a, 0.28f, 0.88f, {0,0,0}, 0.25f);
    b.cyl("Lens", {0,0.58f,0}, 0.16f, 0.02f, 0xfff8e0, 0.1f); b.emit(10.0f, 0xfff4cc);
    b.box("Switch", {0,0.12f,0.12f}, {0.04f,0.08f,0.03f}, 0xd63636, 0.4f, 0, 0.01f);
    break;

  case 77: // Key
    b.tor("Bow", {-0.54f,0,0}, 0.24f, 0.055f, 0xd9ab4c, 0.22f, 0.94f, {90,0,0});
    b.cyl("Blade", {0.14f,0,0}, 0.045f, 0.46f, 0xd9ab4c, 0.22f, 0.94f, {0,0,90});
    b.box("Tooth 1", {0.34f,-0.12f,0}, {0.05f,0.10f,0.035f}, 0xd9ab4c, 0.22f, 0.94f, 0.008f);
    b.box("Tooth 2", {0.50f,-0.14f,0}, {0.05f,0.12f,0.035f}, 0xd9ab4c, 0.22f, 0.94f, 0.008f);
    break;

  case 78: // Gear
    b.cyl("Gear Disk", {0,0,0}, 0.56f, 0.10f, 0x8c96a4, 0.24f, 0.92f, {90,0,0});
    b.cyl("Center Hole", {0,0,0}, 0.20f, 0.16f, 0x222222, 0.5f, 0, {90,0,0}, 0, 0, CSG_SUBTRACT);
    for (int i = 0; i < 8; i++) {
      float a = i * 45.0f;
      b.box("Tooth", {std::cos(a*0.01745f)*0.62f, std::sin(a*0.01745f)*0.62f, 0},
            {0.12f,0.08f,0.10f}, 0x8c96a4, 0.24f, 0.92f, 0.01f, {0,0,a});
    }
    break;

  case 79: // Anvil
    b.box("Base", {0,-0.84f,0}, {0.58f,0.12f,0.34f}, 0x30343d, 0.42f, 0.88f, 0.03f);
    b.box("Waist", {0,-0.52f,0}, {0.34f,0.22f,0.22f}, 0x30343d, 0.42f, 0.88f, 0.04f, {0,0,0}, 0.06f);
    b.box("Top Face", {-0.04f,-0.16f,0}, {0.56f,0.16f,0.26f}, 0x3a3f4a, 0.34f, 0.90f, 0.02f, {0,0,0}, 0.05f);
    b.cone("Horn", {0.72f,-0.14f,0}, 0.16f, 0.34f, 0x3a3f4a, 0.34f, 0.90f, 0.02f, {0,0,-90}, 0.04f);
    break;

  // ===========================================================================
  // 80..89: SCI-FI & SPACE
  // ===========================================================================
  case 80: // Space Station (Orbital Habitat with Solar Arrays & Docking Spire)
    b.tor("Hab Ring", {0,0,0}, 0.98f, 0.14f, 0xdce4ee, 0.24f, 0.78f); b.tex(6, 0.35f, 2.5f);
    b.tor("Window Band", {0,0,0}, 1.11f, 0.025f, 0x42e0ff, 0.1f); b.emit(5.0f, 0x3ad8ff);
    b.cyl("Central Hub", {0,0,0}, 0.24f, 0.62f, 0x8e98a6, 0.22f, 0.88f); b.tex(2, 0.3f);
    b.tor("Hub Collar", {0,0.42f,0}, 0.27f, 0.04f, 0xd9ab4c, 0.20f, 0.94f);
    b.cyl("Spire", {0,0.88f,0}, 0.04f, 0.30f, 0xdce4ee, 0.20f, 0.92f, {0,0,0}, -0.5f);
    b.sph("Docking Beacon", {0,1.18f,0}, 0.065f, 0x3ad8ff, 0.1f); b.emit(9.0f, 0x3ad8ff);
    b.cyl("Spoke X", {0,0,0}, 0.065f, 0.94f, 0xb4bcc8, 0.26f, 0.88f, {0,0,90});
    b.cyl("Spoke Z", {0,0,0}, 0.065f, 0.94f, 0xb4bcc8, 0.26f, 0.88f, {90,0,0});
    b.box("Solar Array", {0,0.48f,0.68f}, {0.36f,0.018f,0.42f}, 0x1b3a6e, 0.16f, 0.70f, 0.008f); b.tex(0, 0.45f, 3.0f); b.pairZ();
    break;

  case 81: // Satellite
    b.hex("Bus", {0,0,0}, 0.28f, 0.34f, 0xd4a448, 0.22f, 0.94f);
    b.box("Solar Wing", {0.98f,0,0}, {0.62f,0.02f,0.34f}, 0x1b3a6e, 0.18f, 0.65f, 0.008f); b.tex(0, 0.45f, 3.0f); b.pairX();
    b.cone("Dish", {0,0.44f,0}, 0.28f, 0.12f, 0xe8edf4, 0.25f, 0.7f, 0.02f, {180,0,0});
    b.sph("Receiver", {0,0.56f,0}, 0.045f, 0xff5a36, 0.2f); b.emit(6.0f, 0xff5a36);
    break;

  case 82: // Sci-Fi Crate
    b.box("Main Crate", {0,-0.46f,0}, {0.52f,0.50f,0.52f}, 0x363e4a, 0.38f, 0.72f, 0.04f); b.tex(6, 0.4f);
    b.box("Corner Trim", {0.48f,-0.46f,0.48f}, {0.09f,0.54f,0.09f}, 0xe59a4a, 0.32f, 0.65f, 0.02f); b.quadXZ();
    b.box("Status Strip", {0,-0.46f,0.53f}, {0.26f,0.04f,0.02f}, 0x3ad8ff, 0.1f, 0, 0.005f); b.emit(6.0f, 0x3ad8ff);
    break;

  case 83: // Energy Crystal
    b.hex("Main Shard", {0,-0.12f,0}, 0.26f, 0.78f, 0x3ee8ff, 0.08f); b.glass(0.82f, 1.65f); b.emit(3.5f, 0x26d4ff);
    b.hex("Shard L", {-0.34f,-0.42f,0.12f}, 0.16f, 0.48f, 0x7a4aff, 0.08f, 0, 0.01f, {12,0,22}); b.glass(0.8f, 1.6f); b.emit(3.0f, 0x7a4aff);
    b.hex("Shard R", {0.32f,-0.46f,-0.10f}, 0.18f, 0.44f, 0x3ee8ff, 0.08f, 0, 0.01f, {-10,0,-24}); b.glass(0.8f, 1.6f); b.emit(3.0f, 0x26d4ff);
    break;

  case 84: // Portal Ring
    b.tor("Outer Gate", {0,0.02f,0}, 0.92f, 0.12f, 0x343c4a, 0.28f, 0.88f, {90,0,0}); b.tex(9, 0.45f);
    b.tor("Energy Ring", {0,0.02f,0}, 0.80f, 0.035f, 0x42e0ff, 0.1f, 0, {90,0,0}); b.emit(9.0f, 0x36d4ff);
    b.cyl("Vortex", {0,0.02f,0}, 0.78f, 0.015f, 0x2b6bff, 0.05f, 0, {90,0,0}); b.glass(0.75f, 1.2f); b.emit(2.0f, 0x4298ff);
    b.box("Base", {0,-0.92f,0}, {0.72f,0.08f,0.34f}, 0x282e38, 0.35f, 0.85f, 0.02f);
    break;

  case 85: // Laser Turret
    b.cyl("Pedestal", {0,-0.80f,0}, 0.48f, 0.18f, 0x343a46, 0.35f, 0.85f, {0,0,0}, -0.25f);
    b.sph("Turret Dome", {0,-0.36f,0}, 0.36f, 0x525b6b, 0.28f, 0.85f); b.tex(1, 0.35f);
    b.cyl("Barrel", {0.14f,-0.30f,0.52f}, 0.048f, 0.44f, 0x282d36, 0.25f, 0.92f, {90,0,0}); b.pairX();
    b.sph("Muzzle Glow", {0.14f,-0.30f,0.96f}, 0.052f, 0xff4242, 0.1f); b.emit(9.0f, 0xff3636); b.pairX();
    break;

  case 86: // Hover Bike
    b.ell("Chassis", {0,-0.32f,0}, {1.05f,0.18f,0.28f}, 0xe5562e, 0.18f, 0.45f); b.coat(0.95f);
    b.box("Seat", {-0.18f,-0.12f,0}, {0.36f,0.06f,0.20f}, 0x1c1e24, 0.72f, 0, 0.03f);
    b.box("Front Fork", {0.78f,-0.32f,0.20f}, {0.42f,0.06f,0.05f}, 0x2a2f3a, 0.28f, 0.85f, 0.02f); b.pairZ();
    b.tor("Thruster", {0.68f,-0.52f,0}, 0.22f, 0.04f, 0x3ad8ff, 0.1f); b.emit(8.0f, 0x3ad8ff);
    b.tor("Rear Thruster", {-0.68f,-0.52f,0}, 0.22f, 0.04f, 0x3ad8ff, 0.1f); b.emit(8.0f, 0x3ad8ff);
    break;

  case 87: // Cryo Pod
    b.cyl("Base", {0,-0.84f,0}, 0.48f, 0.14f, 0x2d3340, 0.30f, 0.85f);
    b.cyl("Glass Tube", {0,-0.02f,0}, 0.38f, 0.68f, 0x9ef0ff, 0.04f); b.glass(0.88f, 1.48f);
    b.cyl("Top Cap", {0,0.78f,0}, 0.48f, 0.14f, 0x2d3340, 0.30f, 0.85f);
    b.cyl("Glow Core", {0,-0.02f,0}, 0.16f, 0.56f, 0x3ae8ff, 0.15f); b.emit(4.5f, 0x36d8ff);
    b.cyl("Strut", {0.44f,-0.02f,0}, 0.035f, 0.76f, 0x9aa4b2, 0.25f, 0.9f); b.pairX();
    break;

  case 88: // Mech Core
    b.sph("Plasma Core", {0,0,0}, 0.34f, 0xff9836, 0.1f); b.emit(10.0f, 0xff8822);
    b.tor("Gyro A", {0,0,0}, 0.54f, 0.055f, 0x8c96a4, 0.22f, 0.92f, {35,0,0});
    b.tor("Gyro B", {0,0,0}, 0.68f, 0.055f, 0xd4a448, 0.22f, 0.92f, {-35,45,0});
    b.tor("Gyro C", {0,0,0}, 0.82f, 0.06f, 0x343c4a, 0.28f, 0.88f, {90,0,0});
    break;

  case 89: // Ringed Planet
    b.sph("Planet", {0,0,0}, 0.58f, 0xd6a46c, 0.65f); b.tex(7, 0.45f, 2.0f, 3);
    b.cyl("Ring Outer", {0,0,0}, 1.18f, 0.014f, 0xe0c89e, 0.55f, 0, {18,0,22});
    b.cyl("Ring Hole", {0,0,0}, 0.78f, 0.06f, 0x222222, 0.5f, 0, {18,0,22}, 0, 0, CSG_SUBTRACT);
    break;

  // ===========================================================================
  // 90..99: DECOR & SPORTS
  // ===========================================================================
  case 90: // Trophy
    b.box("Plinth", {0,-0.82f,0}, {0.34f,0.16f,0.34f}, 0x26201c, 0.35f, 0.1f, 0.02f); b.coat(0.6f);
    b.cyl("Stem", {0,-0.44f,0}, 0.075f, 0.24f, 0xf0be48, 0.16f, 0.96f);
    b.ell("Cup", {0,0.08f,0}, {0.34f,0.36f,0.34f}, 0xf0be48, 0.16f, 0.96f);
    b.ell("Cup Cut", {0,0.20f,0}, {0.29f,0.30f,0.29f}, 0xf0be48, 0.18f, 0.95f, {0,0,0}, 0, CSG_SUBTRACT);
    b.tor("Handle", {0.34f,0.12f,0}, 0.14f, 0.032f, 0xf0be48, 0.16f, 0.96f, {90,0,0}); b.pairX();
    break;

  case 91: // Crown
    b.cyl("Band", {0,-0.74f,0}, 0.54f, 0.18f, 0xf2c249, 0.16f, 0.96f);
    b.cyl("Inner Cut", {0,-0.70f,0}, 0.46f, 0.26f, 0x222222, 0.5f, 0, {0,0,0}, 0, 0, CSG_SUBTRACT);
    for (int i = 0; i < 6; i++) {
      float a = i * 60.0f * 0.0174533f;
      b.cone("Spike", {std::cos(a)*0.50f, -0.44f, std::sin(a)*0.50f}, 0.10f, 0.16f, 0xf2c249, 0.16f, 0.96f);
      b.sph("Jewel", {std::cos(a)*0.54f, -0.74f, std::sin(a)*0.54f}, 0.055f, (i%2==0)?0xe0283c:0x2b82f2, 0.06f); b.glass(0.8f);
    }
    break;

  case 92: // Chess Pawn
    b.cyl("Base", {0,-0.88f,0}, 0.34f, 0.10f, 0xf0ece2, 0.22f); b.coat(0.8f);
    b.cyl("Body", {0,-0.40f,0}, 0.22f, 0.40f, 0xf0ece2, 0.22f, 0, {0,0,0}, -0.45f, 0.05f); b.coat(0.8f);
    b.tor("Collar", {0,0.02f,0}, 0.16f, 0.045f, 0xf0ece2, 0.22f); b.coat(0.8f);
    b.sph("Head", {0,0.22f,0}, 0.19f, 0xf0ece2, 0.22f); b.coat(0.8f);
    break;

  case 93: // Chess King
    b.cyl("Base", {0,-0.88f,0}, 0.38f, 0.10f, 0x22252e, 0.20f); b.coat(0.85f);
    b.cyl("Body", {0,-0.28f,0}, 0.24f, 0.52f, 0x22252e, 0.20f, 0, {0,0,0}, -0.35f, 0.05f); b.coat(0.85f);
    b.cyl("Crown", {0,0.34f,0}, 0.22f, 0.14f, 0x22252e, 0.20f, 0, {0,0,0}, 0.28f); b.coat(0.85f);
    b.box("Cross V", {0,0.64f,0}, {0.045f,0.16f,0.045f}, 0xd9ab4c, 0.20f, 0.92f, 0.01f);
    b.box("Cross H", {0,0.68f,0}, {0.12f,0.045f,0.045f}, 0xd9ab4c, 0.20f, 0.92f, 0.01f);
    break;

  case 94: // Dumbbell
    b.cyl("Bar", {0,-0.62f,0}, 0.055f, 0.58f, 0xc8d0da, 0.20f, 0.94f, {0,0,90});
    b.cyl("Plate Inner", {0.38f,-0.62f,0}, 0.34f, 0.06f, 0x22262e, 0.45f, 0.7f, {0,0,90}); b.pairX();
    b.cyl("Plate Outer", {0.52f,-0.62f,0}, 0.28f, 0.05f, 0x2c303a, 0.45f, 0.7f, {0,0,90}); b.pairX();
    break;

  case 95: // Guitar (Studio Acoustic Guitar with Rosette, Bridge & Tuning Pegs)
    b.cyl("Lower Bout", {0,-0.52f,0}, 0.43f, 0.105f, 0xc87436, 0.20f, 0, {90,0,0}); b.coat(0.92f); b.tex(3, 0.6f);
    b.cyl("Upper Bout", {0,-0.04f,0}, 0.32f, 0.105f, 0xc87436, 0.20f, 0, {90,0,0}, 0, 0.14f); b.coat(0.92f); b.tex(3, 0.6f);
    b.cyl("Soundhole", {0,-0.20f,0.09f}, 0.115f, 0.09f, 0x160f0a, 0.9f, 0, {90,0,0}, 0, 0, CSG_SUBTRACT);
    b.tor("Rosette", {0,-0.20f,0.105f}, 0.132f, 0.014f, 0xe8c47a, 0.25f, 0.6f, {90,0,0});
    b.box("Bridge", {0,-0.54f,0.115f}, {0.16f,0.035f,0.022f}, 0x2e1c12, 0.45f, 0, 0.008f);
    b.box("Saddle", {0,-0.54f,0.136f}, {0.12f,0.010f,0.012f}, 0xf2eee4, 0.35f, 0, 0.004f);
    b.ell("Pickguard", {0.18f,-0.32f,0.106f}, {0.11f,0.14f,0.010f}, 0x3b1e14, 0.22f); b.coat(0.85f);
    b.box("Fretboard", {0,0.52f,0.05f}, {0.062f,0.56f,0.024f}, 0x2e1c12, 0.48f, 0, 0.008f);
    b.box("Neck Back", {0,0.56f,0.01f}, {0.058f,0.50f,0.032f}, 0x7d4c2a, 0.40f, 0, 0.02f);
    b.box("Nut", {0,1.06f,0.068f}, {0.064f,0.012f,0.012f}, 0xf2eee4, 0.35f, 0, 0.004f);
    b.box("Headstock", {0,1.20f,0.02f}, {0.095f,0.15f,0.026f}, 0x452816, 0.35f, 0, 0.015f, {-10,0,0});
    for (int i = 0; i < 3; i++) {
      b.cyl("Tuner", {0.115f, 1.12f + i*0.075f, 0.01f}, 0.018f, 0.028f, 0xd8e0ea, 0.16f, 0.96f, {0,0,90}); b.pairX();
    }
    break;

  case 96: // Hourglass
    b.cyl("Bottom Cap", {0,-0.88f,0}, 0.42f, 0.06f, 0x8c5a34, 0.42f); b.tex(3, 0.5f);
    b.cyl("Top Cap", {0,0.48f,0}, 0.42f, 0.06f, 0x8c5a34, 0.42f); b.tex(3, 0.5f);
    b.cyl("Pillar", {0.34f,-0.20f,0}, 0.032f, 0.64f, 0xd4a448, 0.22f, 0.92f); b.pairX();
    b.cone("Lower Bulb", {0,-0.46f,0}, 0.32f, 0.34f, 0xe8f6ff, 0.04f, 0, 0.04f); b.glass(0.92f, 1.5f);
    b.cone("Upper Bulb", {0,0.06f,0}, 0.32f, 0.34f, 0xe8f6ff, 0.04f, 0, 0.04f, {180,0,0}); b.glass(0.92f, 1.5f);
    b.cone("Sand Pile", {0,-0.64f,0}, 0.24f, 0.18f, 0xe8c47a, 0.85f, 0, 0.03f);
    break;

  case 97: // Treasure Chest
    b.box("Chest Base", {0,-0.62f,0}, {0.62f,0.34f,0.40f}, 0x6e4324, 0.55f, 0, 0.03f); b.tex(3, 0.65f);
    b.cyl("Lid", {0,-0.28f,0}, 0.40f, 0.62f, 0x6e4324, 0.55f, 0, {0,0,90}); b.tex(3, 0.65f);
    b.box("Gold Band", {0.42f,-0.46f,0}, {0.06f,0.50f,0.43f}, 0xd9ab4c, 0.24f, 0.92f, 0.01f); b.pairX();
    b.box("Lock Plate", {0,-0.36f,0.41f}, {0.12f,0.14f,0.03f}, 0xd9ab4c, 0.22f, 0.94f, 0.015f);
    break;

  case 98: // Streetlight
    b.cyl("Base", {0,-0.84f,0}, 0.20f, 0.16f, 0x262a33, 0.38f, 0.85f, {0,0,0}, -0.3f);
    b.cyl("Pole", {0,0.16f,0}, 0.055f, 0.92f, 0x262a33, 0.35f, 0.85f, {0,0,0}, -0.2f);
    b.box("Arm", {0.28f,1.06f,0}, {0.32f,0.035f,0.035f}, 0x262a33, 0.35f, 0.85f, 0.01f);
    b.box("Lamp Hood", {0.54f,1.02f,0}, {0.16f,0.04f,0.12f}, 0x262a33, 0.35f, 0.85f, 0.02f);
    b.sph("Lamp Glow", {0.54f,0.95f,0}, 0.095f, 0xfff0c4, 0.1f); b.emit(10.0f, 0xffd26e);
    break;

  case 99: // Traffic Cone
    b.box("Base", {0,-0.92f,0}, {0.42f,0.06f,0.42f}, 0x22242a, 0.72f, 0, 0.02f);
    b.cone("Cone", {0,-0.32f,0}, 0.32f, 0.58f, 0xf25c19, 0.38f, 0, 0.03f);
    b.cyl("Stripe 1", {0,-0.22f,0}, 0.21f, 0.09f, 0xf2f4f8, 0.35f, 0, {0,0,0}, -0.35f, 0.01f, CSG_PAINT);
    b.cyl("Stripe 2", {0,-0.52f,0}, 0.28f, 0.08f, 0xf2f4f8, 0.35f, 0, {0,0,0}, -0.35f, 0.01f, CSG_PAINT);
    break;
  }

  state.selId = gid;
  state.commitUndo();
  state.sceneDirty = state.renderDirty = true;
  state.statusMsg = std::string("Added schematic: ") + SCHEMATICS[idx].name;
}
