#include "sdf_composer.h"
#include "schematics.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace {

std::string toLower(std::string s) {
  for (char& c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}

std::vector<std::string> tokenizePrompt(const std::string& raw) {
  std::vector<std::string> toks;
  std::string cur;
  for (char c : raw) {
    if (std::isalnum((unsigned char)c)) {
      cur.push_back((char)std::tolower((unsigned char)c));
    } else if (!cur.empty()) {
      toks.push_back(cur);
      cur.clear();
    }
  }
  if (!cur.empty()) toks.push_back(cur);
  return toks;
}

bool hasAny(const std::string& lower, const std::vector<const char*>& keys) {
  for (const char* k : keys) {
    if (lower.find(k) != std::string::npos) return true;
  }
  return false;
}

bool hasToken(const std::vector<std::string>& toks, const char* w) {
  for (const auto& t : toks) if (t == w) return true;
  return false;
}

struct PromptDirectives {
  bool hasPrimaryCol = false;
  Vec3 primaryCol = {0.75f, 0.75f, 0.78f};
  bool hasAccentCol = false;
  Vec3 accentCol = {0.90f, 0.72f, 0.28f};

  int procMat = -1; // -1 = unspecified
  float roughness = -1.0f;
  float metallic = -1.0f;
  float transmission = -1.0f;
  float clearcoat = -1.0f;
  float edgeWear = -1.0f;

  bool glowing = false;
  bool smooth = false;
  bool sharp = false;
  float scaleX = 1.0f, scaleY = 1.0f, scaleZ = 1.0f;

  bool addSpikes = false;
  bool addOrb = false;
  bool addHalo = false;
  bool addPedestal = false;
  bool addHorns = false;
};

PromptDirectives parseDirectives(const std::string& prompt) {
  PromptDirectives d;
  std::string lo = toLower(prompt);
  auto toks = tokenizePrompt(prompt);

  struct ColDef { const char* key; uint32_t hex; };
  static const ColDef COLS[] = {
    {"obsidian", 0x161924}, {"black", 0x181a20}, {"dark", 0x222633},
    {"white", 0xedeff4}, {"ivory", 0xf2ece1}, {"silver", 0xc8ced8},
    {"gold", 0xd8ab3e}, {"golden", 0xd8ab3e}, {"brass", 0xc6983b},
    {"copper", 0xc96b3b}, {"bronze", 0x9c6438},
    {"purple", 0x7b3fb5}, {"amethyst", 0x9b4de6}, {"violet", 0x8642d6},
    {"red", 0xc92c32}, {"crimson", 0xa81c28}, {"ruby", 0xd62442},
    {"green", 0x2ca858}, {"emerald", 0x24b862}, {"jade", 0x32a67a},
    {"blue", 0x336ce0}, {"sapphire", 0x2b5ad8},
    {"cyan", 0x2ed4eb}, {"teal", 0x28999e},
    {"orange", 0xe87b27}, {"amber", 0xe89c28},
    {"pink", 0xe362a4}, {"brown", 0x734928}, {"walnut", 0x5c361c}, {"oak", 0x8c5c32},
  };

  for (const auto& c : COLS) {
    if (hasToken(toks, c.key) || (std::strlen(c.key) >= 5 && lo.find(c.key) != std::string::npos)) {
      Vec3 rgb = SceneState::hexCol(c.hex);
      if (!d.hasPrimaryCol) {
        d.hasPrimaryCol = true;
        d.primaryCol = rgb;
      } else if (!d.hasAccentCol) {
        d.hasAccentCol = true;
        d.accentCol = rgb;
      }
    }
  }
  if (hasAny(lo, {"gold", "golden", "brass"}) && !d.hasAccentCol) {
    d.hasAccentCol = true;
    d.accentCol = SceneState::hexCol(0xd8ab3e);
  }

  if (hasAny(lo, {"glass", "crystal", "translucent", "transparent"})) {
    d.transmission = 0.85f;
    d.roughness = 0.06f;
    d.clearcoat = 0.75f;
    d.metallic = 0.0f;
  } else if (hasAny(lo, {"metal", "metallic", "steel", "chrome", "iron", "titanium", "gold", "silver", "copper", "bronze", "brass", "obsidian"})) {
    d.procMat = 4;
    d.metallic = 0.88f;
    d.roughness = 0.26f;
    d.edgeWear = 0.22f;
  } else if (hasAny(lo, {"wood", "wooden", "walnut", "oak", "timber"})) {
    d.procMat = 1;
    d.roughness = 0.56f;
    d.metallic = 0.0f;
  } else if (hasAny(lo, {"stone", "marble", "granite", "rock", "brick"})) {
    d.procMat = 3;
    d.roughness = 0.82f;
    d.edgeWear = 0.30f;
  } else if (hasAny(lo, {"fabric", "cloth", "velvet", "leather"})) {
    d.procMat = 2;
    d.roughness = 0.78f;
  } else if (hasAny(lo, {"plastic", "acrylic"})) {
    d.procMat = 6;
    d.roughness = 0.30f;
  }

  if (hasAny(lo, {"glossy", "polished", "shiny"})) { d.roughness = 0.14f; d.clearcoat = 0.80f; }
  if (hasAny(lo, {"matte", "chalky", "dull"})) { d.roughness = 0.86f; d.clearcoat = 0.0f; }
  if (hasAny(lo, {"worn", "weathered", "rusted", "ancient"})) { d.edgeWear = 0.48f; }
  if (hasAny(lo, {"glow", "glowing", "neon", "luminous", "magic", "emissive", "radiant"})) { d.glowing = true; }
  if (hasAny(lo, {"smooth", "organic", "blobby", "soft", "rounded"})) { d.smooth = true; }
  if (hasAny(lo, {"sharp", "angular", "geometric", "faceted"})) { d.sharp = true; }

  if (hasAny(lo, {"tall", "slender", "thin", "elongated"})) { d.scaleY *= 1.28f; d.scaleX *= 0.88f; d.scaleZ *= 0.88f; }
  if (hasAny(lo, {"wide", "fat", "chunky", "thick", "broad"})) { d.scaleX *= 1.25f; d.scaleZ *= 1.25f; }
  if (hasAny(lo, {"small", "mini", "tiny"})) { d.scaleX *= 0.70f; d.scaleY *= 0.70f; d.scaleZ *= 0.70f; }
  if (hasAny(lo, {"giant", "huge", "large", "massive"})) { d.scaleX *= 1.32f; d.scaleY *= 1.32f; d.scaleZ *= 1.32f; }

  if (hasAny(lo, {"spike", "spikes", "spiked", "crown"})) d.addSpikes = true;
  if (hasAny(lo, {"orb", "crystal orb", "core", "sphere"})) d.addOrb = true;
  if (hasAny(lo, {"halo", "floating ring"})) d.addHalo = true;
  if (hasAny(lo, {"pedestal", "stand", "plinth"})) d.addPedestal = true;
  if (hasAny(lo, {"horn", "horns"})) d.addHorns = true;
  return d;
}

struct GroupBuilder {
  SceneState& st;
  int gid;

  Shape& add(const char* nm, int type, Vec3 pos, Vec3 sz, uint32_t hex,
             float rough = 0.45f, float met = 0.0f, float rnd = 0.0f,
             Vec3 rot = {0,0,0}, float k = 0.0f, int op = CSG_UNION) {
    Shape s = st.mk(nm, type);
    s.parentId = gid;
    s.pos = pos; s.size = sz; s.rot = rot; s.rnd = rnd; s.k = k; s.op = op;
    s.col = SceneState::hexCol(hex);
    s.roughness = rough; s.metallic = met;
    st.ops.push_back(s);
    return st.ops.back();
  }
};

// Fantasy archetypes built natively with BlendRay CSG + curves + PBR materials
bool spawnCustomArchetype(const std::string& lo, SceneState& st, int& outGid, std::string& outName) {
  auto beginGrp = [&](const char* nm) -> int {
    Shape g = st.mk(nm, SHAPE_GROUP);
    g.pos = {0, 0, 0}; g.size = {1, 1, 1}; g.rot = {0, 0, 0};
    st.ops.push_back(g);
    outGid = g.id;
    outName = nm;
    return g.id;
  };

  if (hasAny(lo, {"chalice", "goblet", "relic", "grail"})) {
    GroupBuilder b{st, beginGrp("Gothic Relic Chalice")};
    Shape& foot = b.add("Foot Base", SHAPE_CYLINDER, {0, -0.82f, 0}, {0.42f, 0.14f, 0.42f}, 0x1c1f2b, 0.32f, 0.85f, 0.02f);
    foot.taper = 0.35f; foot.procMat = 4; foot.edgeWear = 0.25f;
    b.add("Gold Face Stem", SHAPE_ELLIPSOID, {0, -0.45f, 0.02f}, {0.19f, 0.26f, 0.18f}, 0xd4a63a, 0.24f, 0.92f, 0.0f, {0,0,0}, 0.04f);
    b.add("Brow Band", SHAPE_BOX, {0, -0.22f, 0.05f}, {0.16f, 0.04f, 0.14f}, 0xb88628, 0.28f, 0.90f, 0.02f);
    Shape& cup = b.add("Crown Cup", SHAPE_CYLINDER, {0, 0.16f, 0}, {0.48f, 0.32f, 0.48f}, 0x1b1d28, 0.34f, 0.82f, 0.03f);
    cup.taper = -0.22f; cup.procMat = 4; cup.edgeWear = 0.28f;
    b.add("Cup Hollow", SHAPE_CYLINDER, {0, 0.26f, 0}, {0.39f, 0.28f, 0.39f}, 0x1b1d28, 0.4f, 0.0f, 0.0f, {0,0,0}, 0.0f, CSG_SUBTRACT);
    b.add("Gold Trim Ring", SHAPE_TORUS, {0, 0.02f, 0}, {0.46f, 0.035f, 0.035f}, 0xe0b347, 0.20f, 0.95f);
    Shape& sp = b.add("Crown Spikes", SHAPE_CONE, {0.42f, 0.52f, 0}, {0.09f, 0.26f, 0.09f}, 0x252938, 0.30f, 0.88f, 0.01f);
    sp.arrayMode = 2; sp.arrayCount = 8;
    Shape& orb = b.add("Amethyst Core Orb", SHAPE_SPHERE, {0, 0.38f, 0}, {0.28f, 0.28f, 0.28f}, 0xa65cff, 0.08f, 0.0f);
    orb.transmission = 0.82f; orb.ior = 1.55f; orb.emission = 2.4f; orb.emissiveCol = SceneState::hexCol(0xb46cff); orb.clearcoat = 0.8f;
    return true;
  }

  if (hasAny(lo, {"octopus", "squid", "kraken", "mindflayer"})) {
    GroupBuilder b{st, beginGrp("Octopus Merchant")};
    b.add("Head Dome", SHAPE_ELLIPSOID, {0, 0.42f, 0}, {0.34f, 0.36f, 0.32f}, 0x733282, 0.45f, 0.0f, 0.0f, {0,0,0}, 0.06f);
    Shape& eye = b.add("Eye", SHAPE_SPHERE, {0.14f, 0.46f, 0.25f}, {0.085f, 0.085f, 0.085f}, 0xe8b954, 0.15f);
    eye.mirror[0] = true;
    Shape& pup = b.add("Pupil", SHAPE_SPHERE, {0.145f, 0.46f, 0.315f}, {0.045f, 0.045f, 0.045f}, 0x111218, 0.1f);
    pup.mirror[0] = true;
    Shape& beard = b.add("Face Tentacles", SHAPE_CAPSULE, {0.09f, 0.16f, 0.26f}, {0.055f, 0.12f, 0.055f}, 0x7a388c, 0.42f, 0.0f, 0.0f, {15,0,-12}, 0.05f);
    beard.mirror[0] = true;
    b.add("Mid Tentacle", SHAPE_CAPSULE, {0, 0.14f, 0.28f}, {0.055f, 0.12f, 0.055f}, 0x7a388c, 0.42f, 0.0f, 0.0f, {18,0,0}, 0.04f);
    Shape& torso = b.add("Torso Vest", SHAPE_CYLINDER, {0, -0.14f, 0}, {0.32f, 0.32f, 0.32f}, 0x9c5b2e, 0.72f, 0.0f, 0.03f);
    torso.taper = 0.18f; torso.procMat = 2;
    Shape& arm = b.add("Tentacle Arm", SHAPE_CURVE, {0.30f, -0.12f, 0.02f}, {0.2f, 0.2f, 0.2f}, 0x3b2645, 0.48f, 0.0f, 0.0f, {0,0,0}, 0.04f);
    arm.curveCount = 4; arm.mirror[0] = true;
    arm.cp[0] = {0.0f, 0.22f, 0.0f}; arm.cp[1] = {0.26f, 0.05f, 0.05f};
    arm.cp[2] = {0.34f, -0.28f, 0.10f}; arm.cp[3] = {0.22f, -0.48f, 0.14f};
    arm.cr[0] = 0.09f; arm.cr[1] = 0.085f; arm.cr[2] = 0.07f; arm.cr[3] = 0.05f;
    Shape& leg = b.add("Tentacle Leg", SHAPE_CAPSULE, {0.18f, -0.68f, 0.02f}, {0.095f, 0.28f, 0.095f}, 0x2e213d, 0.50f, 0.0f, 0.0f, {0,0,8});
    leg.mirror[0] = true;
    Shape& gem = b.add("Chest Gem", SHAPE_SPHERE, {0.12f, -0.02f, 0.30f}, {0.055f, 0.055f, 0.055f}, 0x38b6ff, 0.08f);
    gem.emission = 2.0f; gem.emissiveCol = SceneState::hexCol(0x38b6ff); gem.transmission = 0.75f; gem.mirror[0] = true;
    Shape& pouch = b.add("Belt Pouch", SHAPE_BOX, {0.20f, -0.22f, 0.25f}, {0.09f, 0.11f, 0.07f}, 0xb57a42, 0.68f, 0.0f, 0.03f);
    pouch.mirror[0] = true; pouch.procMat = 2;
    return true;
  }

  if (hasAny(lo, {"potion", "flask", "vial"})) {
    GroupBuilder b{st, beginGrp("Alchemist Potion")};
    Shape& outer = b.add("Glass Bulb", SHAPE_SPHERE, {0, -0.40f, 0}, {0.42f, 0.42f, 0.42f}, 0xdbeeff, 0.06f);
    outer.transmission = 0.88f; outer.ior = 1.50f; outer.clearcoat = 0.8f;
    Shape& neck = b.add("Bottle Neck", SHAPE_CYLINDER, {0, 0.12f, 0}, {0.14f, 0.24f, 0.14f}, 0xdbeeff, 0.06f, 0.0f, 0.0f, {0,0,0}, 0.05f);
    neck.transmission = 0.88f; neck.ior = 1.50f;
    b.add("Lip Ring", SHAPE_TORUS, {0, 0.35f, 0}, {0.16f, 0.035f, 0.035f}, 0xdbeeff, 0.06f);
    Shape& liq = b.add("Glowing Liquid", SHAPE_SPHERE, {0, -0.44f, 0}, {0.34f, 0.32f, 0.34f}, 0x38e898, 0.12f);
    liq.emission = 2.5f; liq.emissiveCol = SceneState::hexCol(0x38e898); liq.transmission = 0.6f;
    Shape& cork = b.add("Cork Stopper", SHAPE_CYLINDER, {0, 0.44f, 0}, {0.11f, 0.10f, 0.11f}, 0x996b3d, 0.78f);
    cork.taper = 0.2f; cork.procMat = 1;
    return true;
  }

  if (hasAny(lo, {"staff", "wand", "scepter"})) {
    GroupBuilder b{st, beginGrp("Arcane Staff")};
    Shape& shaft = b.add("Shaft", SHAPE_CYLINDER, {0, -0.22f, 0}, {0.065f, 0.78f, 0.065f}, 0x5c3820, 0.55f);
    shaft.procMat = 1; shaft.taper = -0.15f; shaft.twist = 0.8f;
    b.add("Gold Collar", SHAPE_TORUS, {0, 0.45f, 0}, {0.12f, 0.035f, 0.035f}, 0xe0b347, 0.22f, 0.92f);
    Shape& prong = b.add("Prong", SHAPE_CAPSULE, {0.12f, 0.64f, 0}, {0.035f, 0.16f, 0.035f}, 0x262936, 0.30f, 0.85f, 0.0f, {0,0,-18});
    prong.mirror[0] = true;
    Shape& gem = b.add("Crystal Head", SHAPE_HEXPRISM, {0, 0.72f, 0}, {0.13f, 0.22f, 0.13f}, 0x45d8ff, 0.06f);
    gem.transmission = 0.85f; gem.emission = 3.0f; gem.emissiveCol = SceneState::hexCol(0x45d8ff);
    return true;
  }

  if (hasAny(lo, {"crystal", "gem cluster", "shard", "obelisk"})) {
    GroupBuilder b{st, beginGrp("Crystal Cluster")};
    Shape& base = b.add("Stone Base", SHAPE_CYLINDER, {0, -0.84f, 0}, {0.52f, 0.14f, 0.52f}, 0x2f333d, 0.82f, 0.0f, 0.03f);
    base.procMat = 3; base.edgeWear = 0.35f;
    Shape& main = b.add("Main Shard", SHAPE_HEXPRISM, {0, -0.20f, 0}, {0.22f, 0.56f, 0.22f}, 0x8b4cff, 0.08f);
    main.taper = 0.55f; main.transmission = 0.82f; main.emission = 2.2f; main.emissiveCol = SceneState::hexCol(0x9b5cff);
    Shape& side = b.add("Side Shard", SHAPE_HEXPRISM, {0.26f, -0.40f, 0.08f}, {0.14f, 0.36f, 0.14f}, 0x733ee8, 0.08f, 0.0f, 0.0f, {10, 0, -24});
    side.taper = 0.55f; side.transmission = 0.80f; side.emission = 1.6f; side.emissiveCol = SceneState::hexCol(0x8b4cff);
    side.mirror[0] = true;
    return true;
  }

  if (hasAny(lo, {"lantern"})) {
    GroupBuilder b{st, beginGrp("Mystic Lantern")};
    b.add("Base", SHAPE_BOX, {0, -0.86f, 0}, {0.34f, 0.10f, 0.34f}, 0x232630, 0.36f, 0.88f, 0.02f);
    b.add("Top Cap", SHAPE_PYRAMID, {0, 0.22f, 0}, {0.38f, 0.20f, 0.38f}, 0x232630, 0.36f, 0.88f);
    b.add("Handle Ring", SHAPE_TORUS, {0, 0.44f, 0}, {0.11f, 0.025f, 0.025f}, 0xd4a63a, 0.25f, 0.92f, 0.0f, {90,0,0});
    Shape& bar = b.add("Cage Pillars", SHAPE_CYLINDER, {0.26f, -0.34f, 0.26f}, {0.03f, 0.44f, 0.03f}, 0x232630, 0.35f, 0.88f);
    bar.arrayMode = 2; bar.arrayCount = 4;
    Shape& core = b.add("Flame Core", SHAPE_SPHERE, {0, -0.34f, 0}, {0.19f, 0.24f, 0.19f}, 0xffb347, 0.10f);
    core.emission = 4.2f; core.emissiveCol = SceneState::hexCol(0xffa638); core.transmission = 0.70f;
    return true;
  }

  if (hasAny(lo, {"totem", "statue", "idol"})) {
    GroupBuilder b{st, beginGrp("Carved Stone Idol")};
    Shape& ped = b.add("Plinth", SHAPE_BOX, {0, -0.84f, 0}, {0.42f, 0.14f, 0.42f}, 0x3b3e46, 0.82f, 0.0f, 0.03f);
    ped.procMat = 3; ped.edgeWear = 0.3f;
    Shape& body = b.add("Idol Body", SHAPE_CYLINDER, {0, -0.22f, 0}, {0.28f, 0.48f, 0.28f}, 0x4c505a, 0.78f, 0.0f, 0.02f);
    body.procMat = 3; body.edgeWear = 0.28f;
    Shape& head = b.add("Idol Head", SHAPE_BOX, {0, 0.38f, 0}, {0.26f, 0.22f, 0.24f}, 0x565a64, 0.76f, 0.0f, 0.04f);
    head.procMat = 3;
    Shape& eye = b.add("Glowing Eye", SHAPE_BOX, {0.10f, 0.42f, 0.23f}, {0.05f, 0.035f, 0.03f}, 0x45f0df, 0.1f);
    eye.emission = 3.2f; eye.emissiveCol = SceneState::hexCol(0x45f0df); eye.mirror[0] = true;
    return true;
  }

  return false;
}

int matchSchematicIndex(const std::string& prompt) {
  std::string lo = toLower(prompt);
  auto ptoks = tokenizePrompt(prompt);

  int bestIdx = -1;
  int bestScore = 0;
  int tot = totalSchematicCount();
  for (int i = 0; i < tot; i++) {
    std::string nm = toLower(schematicName(i));
    if (lo.find(nm) != std::string::npos) {
      int sc = 100 + (int)nm.size();
      if (sc > bestScore) { bestScore = sc; bestIdx = i; }
      continue;
    }
    auto ntoks = tokenizePrompt(nm);
    int matches = 0;
    for (const auto& nt : ntoks) {
      if (hasToken(ptoks, nt.c_str())) matches++;
    }
    if (matches > 0) {
      int sc = matches * 25;
      if (sc > bestScore) { bestScore = sc; bestIdx = i; }
    }
  }
  return bestIdx;
}

void applyDirectivesToGroup(SceneState& st, int groupId, const PromptDirectives& d, bool isRefinement) {
  int childIdx = 0;
  float minY = 1e30f;
  for (auto& s : st.ops) {
    if (s.parentId != groupId || s.type == SHAPE_GROUP) continue;
    s.pos = {s.pos.x * d.scaleX, s.pos.y * d.scaleY, s.pos.z * d.scaleZ};
    s.size = {
      clampf(s.size.x * d.scaleX, 0.02f, 4.0f),
      clampf(s.size.y * d.scaleY, 0.02f, 4.0f),
      clampf(s.size.z * d.scaleZ, 0.02f, 4.0f)
    };
    minY = std::min(minY, s.pos.y - s.size.y);

    if (d.smooth) {
      s.rnd = std::max(s.rnd, 0.035f);
      if (s.op == CSG_UNION && childIdx > 0) s.k = std::max(s.k, 0.055f);
    } else if (d.sharp) {
      s.rnd = 0.0f;
      s.k = 0.0f;
    }

    bool isCutout = (s.op == CSG_SUBTRACT);
    if (!isCutout) {
      if (d.hasPrimaryCol && (childIdx % 2 == 0 || !d.hasAccentCol)) {
        s.col = d.primaryCol;
      } else if (d.hasAccentCol && (childIdx % 2 == 1)) {
        s.col = d.accentCol;
      }
      if (d.procMat >= 0 && (isRefinement || s.procMat == 0)) s.procMat = d.procMat;
      if (d.roughness >= 0.0f) s.roughness = d.roughness;
      if (d.metallic >= 0.0f) s.metallic = d.metallic;
      if (d.transmission >= 0.0f && (s.transmission > 0.0f || childIdx % 2 == 0)) s.transmission = d.transmission;
      if (d.clearcoat >= 0.0f) s.clearcoat = d.clearcoat;
      if (d.edgeWear >= 0.0f) s.edgeWear = d.edgeWear;

      if (d.glowing && (s.emission > 0.0f || s.transmission > 0.2f || (isRefinement && childIdx == 0))) {
        s.emission = std::max(s.emission, 2.6f);
        s.emissiveCol = d.hasAccentCol ? d.accentCol : (d.hasPrimaryCol ? d.primaryCol : s.col);
      }
    }
    childIdx++;
  }

  float baseFloorY = (minY < 1e20f) ? minY : -0.9f;
  int room = MAX_GPU_SHAPES - (int)st.ops.size();
  auto addExtra = [&](const char* nm, int type, Vec3 pos, Vec3 sz, Vec3 col) -> Shape* {
    if (room <= 0) return nullptr;
    room--;
    Shape s = st.mk(nm, type);
    s.parentId = groupId;
    s.pos = pos; s.size = sz; s.col = col;
    st.ops.push_back(s);
    return &st.ops.back();
  };

  if (d.addPedestal) {
    if (Shape* p = addExtra("Pedestal", SHAPE_CYLINDER, {0, baseFloorY - 0.12f, 0}, {0.58f, 0.12f, 0.58f},
                            d.hasPrimaryCol ? d.primaryCol : SceneState::hexCol(0x2a2e38))) {
      p->rnd = 0.02f; p->procMat = 3; p->edgeWear = 0.25f;
    }
  }
  if (d.addOrb) {
    if (Shape* o = addExtra("Floating Orb", SHAPE_SPHERE, {0, 0.55f * d.scaleY, 0}, {0.22f, 0.22f, 0.22f},
                            d.hasAccentCol ? d.accentCol : SceneState::hexCol(0x9b5cff))) {
      o->transmission = 0.82f; o->roughness = 0.06f; o->ior = 1.55f;
      o->emission = d.glowing ? 2.8f : 1.4f; o->emissiveCol = o->col;
    }
  }
  if (d.addSpikes) {
    if (Shape* sp = addExtra("Radial Spikes", SHAPE_CONE, {0.36f * d.scaleX, 0.48f * d.scaleY, 0}, {0.07f, 0.20f, 0.07f},
                             d.hasAccentCol ? d.accentCol : SceneState::hexCol(0xd4a63a))) {
      sp->arrayMode = 2; sp->arrayCount = 8; sp->metallic = 0.85f; sp->roughness = 0.28f;
    }
  }
  if (d.addHalo) {
    if (Shape* h = addExtra("Energy Halo", SHAPE_TORUS, {0, 0.65f * d.scaleY, 0}, {0.42f * d.scaleX, 0.03f, 0.03f},
                            d.hasAccentCol ? d.accentCol : SceneState::hexCol(0x45e0ff))) {
      h->emission = d.glowing ? 3.0f : 1.2f; h->emissiveCol = h->col; h->roughness = 0.15f;
    }
  }
  if (d.addHorns) {
    if (Shape* hr = addExtra("Horns", SHAPE_CONE, {0.22f * d.scaleX, 0.58f * d.scaleY, 0}, {0.07f, 0.24f, 0.07f},
                             d.hasAccentCol ? d.accentCol : SceneState::hexCol(0xd8c8a8))) {
      hr->rot = {0, 0, -25.0f}; hr->mirror[0] = true;
    }
  }
}

std::string jsonEscape(const std::string& s) {
  std::string o = "\"";
  for (char c : s) {
    if (c == '"') o += "\\\"";
    else if (c == '\\') o += "\\\\";
    else if (c == '\n') o += "\\n";
    else if (c == '\r') o += "\\r";
    else o.push_back(c);
  }
  o.push_back('"');
  return o;
}

const char* shapeName(int t) {
  switch (t) {
    case SHAPE_SPHERE: return "sphere";
    case SHAPE_BOX: return "box";
    case SHAPE_TORUS: return "torus";
    case SHAPE_CYLINDER: return "cylinder";
    case SHAPE_CAPSULE: return "capsule";
    case SHAPE_CONE: return "cone";
    case SHAPE_ELLIPSOID: return "ellipsoid";
    case SHAPE_HEXPRISM: return "hexprism";
    case SHAPE_PYRAMID: return "pyramid";
    case SHAPE_CURVE: return "curve";
    case SHAPE_TRAPEZOID: return "trapezoid";
    default: return "sphere";
  }
}

const char* opName(int op) {
  switch (op) {
    case CSG_SUBTRACT: return "subtract";
    case CSG_INTERSECT: return "intersect";
    case CSG_PAINT: return "paint";
    default: return "union";
  }
}

const char* pmName(int pm) {
  switch (pm) {
    case 1: return "wood";
    case 2: return "fabric";
    case 3: return "stone";
    case 4: return "metal";
    case 5: return "painted";
    case 6: return "plastic";
    default: return "none";
  }
}

std::string serializeGroupForDataset(const SceneState& st, int gid, const std::string& gName) {
  auto fmt3 = [](Vec3 v) {
    std::ostringstream s;
    s << std::fixed << std::setprecision(4) << "[" << v.x << "," << v.y << "," << v.z << "]";
    return s.str();
  };
  std::ostringstream o;
  o << std::fixed << std::setprecision(4);
  o << "{\"group_name\":" << jsonEscape(gName) << ",\"shapes\":[";
  bool first = true;
  for (const auto& s : st.ops) {
    if (s.parentId != gid || s.type == SHAPE_GROUP) continue;
    if (!first) o << ",";
    first = false;
    o << "{\"name\":" << jsonEscape(s.name)
      << ",\"type\":" << jsonEscape(shapeName(s.type))
      << ",\"op\":" << jsonEscape(opName(s.op))
      << ",\"pos\":" << fmt3(s.pos)
      << ",\"size\":" << fmt3(s.size)
      << ",\"rot\":" << fmt3(s.rot)
      << ",\"rnd\":" << s.rnd
      << ",\"k\":" << s.k
      << ",\"col\":" << fmt3(s.col)
      << ",\"roughness\":" << s.roughness
      << ",\"metallic\":" << s.metallic;
    if (s.emission > 0.0f) o << ",\"emission\":" << s.emission << ",\"emissiveCol\":" << fmt3(s.emissiveCol);
    if (s.transmission > 0.0f) o << ",\"transmission\":" << s.transmission << ",\"ior\":" << s.ior;
    if (s.clearcoat > 0.0f) o << ",\"clearcoat\":" << s.clearcoat;
    if (s.mirror[0] || s.mirror[1] || s.mirror[2]) {
      o << ",\"mirror\":[" << (s.mirror[0] ? "true" : "false") << ","
        << (s.mirror[1] ? "true" : "false") << "," << (s.mirror[2] ? "true" : "false") << "]";
    }
    if (s.arrayMode > 0) o << ",\"arrayMode\":" << s.arrayMode << ",\"arrayCount\":" << s.arrayCount;
    if (s.procMat > 0) o << ",\"procMat\":" << jsonEscape(pmName(s.procMat));
    if (s.edgeWear > 0.0f) o << ",\"edgeWear\":" << s.edgeWear;
    o << "}";
  }
  o << "]}";
  return o.str();
}

} // namespace

bool composeSdfFromPrompt(const std::string& prompt,
                          SceneState& state,
                          bool refineSelected,
                          std::string& outGroupName,
                          int& outShapeCount,
                          std::string& errOut) {
  std::string trimmed = prompt;
  while (!trimmed.empty() && std::isspace((unsigned char)trimmed.front())) trimmed.erase(trimmed.begin());
  while (!trimmed.empty() && std::isspace((unsigned char)trimmed.back())) trimmed.pop_back();
  if (trimmed.empty()) {
    errOut = "Enter a prompt to compose an SDF object.";
    return false;
  }

  PromptDirectives dir = parseDirectives(trimmed);

  if (refineSelected && state.selected()) {
    auto findById = [&](int id) -> Shape* {
      for (auto& s : state.ops) if (s.id == id) return &s;
      return nullptr;
    };
    Shape* cur = state.selected();
    while (cur && cur->type != SHAPE_GROUP && cur->parentId >= 0) {
      cur = findById(cur->parentId);
    }
    if (cur && cur->type == SHAPE_GROUP) {
      int gid = cur->id;
      applyDirectivesToGroup(state, gid, dir, true);
      int cnt = 0;
      for (const auto& s : state.ops) if (s.parentId == gid && s.type != SHAPE_GROUP) cnt++;
      outGroupName = cur->name;
      outShapeCount = cnt;
      state.commitUndo();
      state.sceneDirty = state.renderDirty = state.projectDirty = true;
      return true;
    }
  }

  if ((int)state.ops.size() >= MAX_GPU_SHAPES - 4) {
    errOut = "Scene shape limit (512) nearly full.";
    return false;
  }

  int gid = -1;
  std::string gName;
  std::string lo = toLower(trimmed);

  if (!spawnCustomArchetype(lo, state, gid, gName)) {
    int idx = matchSchematicIndex(trimmed);
    if (idx >= 0) {
      size_t prevN = state.ops.size();
      spawnSchematic(state, idx, {0.0f, 0.0f, 0.0f});
      if (state.ops.size() > prevN && state.ops[prevN].type == SHAPE_GROUP) {
        gid = state.ops[prevN].id;
        gName = schematicName(idx);
      }
    }
  }

  if (gid < 0) {
    // Generic composite sculpture when no known schematic keyword matched
    GroupBuilder b{state, -1};
    Shape g = state.mk("AI Sculpture", SHAPE_GROUP);
    g.pos = {0, 0, 0}; g.size = {1, 1, 1}; g.rot = {0, 0, 0};
    state.ops.push_back(g);
    gid = g.id;
    gName = "AI Sculpture";
    b.gid = gid;
    b.add("Base", SHAPE_CYLINDER, {0, -0.78f, 0}, {0.42f, 0.14f, 0.42f}, 0x2c303b, 0.45f, 0.5f, 0.02f);
    b.add("Body", SHAPE_ELLIPSOID, {0, -0.18f, 0}, {0.32f, 0.46f, 0.30f}, 0x7b52c9, 0.40f, 0.2f, 0.0f, {0,0,0}, 0.05f);
    b.add("Crown", SHAPE_TORUS, {0, 0.34f, 0}, {0.26f, 0.05f, 0.05f}, 0xd4a63a, 0.25f, 0.85f);
    b.add("Core", SHAPE_SPHERE, {0, 0.36f, 0}, {0.16f, 0.16f, 0.16f}, 0x45d8ff, 0.12f);
  }

  applyDirectivesToGroup(state, gid, dir, false);

  int cnt = 0;
  for (const auto& s : state.ops) {
    if (s.parentId == gid && s.type != SHAPE_GROUP) cnt++;
  }
  state.selId = gid;
  state.selMeshId = -1;
  state.commitUndo();
  state.sceneDirty = state.renderDirty = state.projectDirty = true;

  outGroupName = gName;
  outShapeCount = cnt;
  return cnt > 0;
}

bool exportSchematicsDatasetJsonl(const std::string& outPath, int& outCount, std::string& errOut) {
  std::ofstream ofs(outPath, std::ios::trunc);
  if (!ofs) {
    errOut = "Cannot open dataset output path: " + outPath;
    return false;
  }

  outCount = 0;
  for (int i = 0; i < SCHEMATIC_COUNT; i++) {
    SceneState tmp;
    tmp.ops.clear();
    tmp.nextUid = 1;
    spawnSchematic(tmp, i, {0.0f, 0.0f, 0.0f});
    if (tmp.ops.empty() || tmp.ops[0].type != SHAPE_GROUP) continue;
    int gid = tmp.ops[0].id;
    std::string gName = SCHEMATICS[i].name;
    std::string cat = SCHEMATIC_CATEGORIES[std::clamp(SCHEMATICS[i].catIdx, 0, SCHEMATIC_CAT_COUNT - 1)];
    std::string prompt = std::string("Create a ") + gName + " (" + cat + ")";
    std::string objJson = serializeGroupForDataset(tmp, gid, gName);
    ofs << "{\"prompt\":" << jsonEscape(prompt) << ",\"output\":" << objJson << "}\n";
    outCount++;
  }

  int total = totalSchematicCount();
  for (int i = SCHEMATIC_COUNT; i < total; i++) {
    const ExternalSchematic* ext = getExternalSchematic(i);
    if (!ext || ext->outputJson.empty()) continue;
    std::string cat = SCHEMATIC_CATEGORIES[std::clamp(ext->catIdx, 0, SCHEMATIC_CAT_COUNT - 1)];
    std::string prompt = !ext->prompt.empty() ? ext->prompt : (std::string("Create a ") + ext->name + " (" + cat + ")");
    ofs << "{\"prompt\":" << jsonEscape(prompt) << ",\"output\":" << ext->outputJson << "}\n";
    outCount++;
  }

  static const char* FANTASY[7] = {
    "gothic chalice relic", "octopus merchant creature", "alchemist glowing potion flask",
    "arcane crystal staff", "glowing amethyst crystal cluster", "mystic metal lantern", "carved stone totem"
  };
  for (const char* fp : FANTASY) {
    SceneState tmp;
    tmp.ops.clear();
    tmp.nextUid = 1;
    int gid = -1;
    std::string gName;
    if (spawnCustomArchetype(fp, tmp, gid, gName) && gid > 0) {
      std::string prompt = std::string("Create a ") + fp;
      std::string objJson = serializeGroupForDataset(tmp, gid, gName);
      ofs << "{\"prompt\":" << jsonEscape(prompt) << ",\"output\":" << objJson << "}\n";
      outCount++;
    }
  }

  namespace fs = std::filesystem;
  std::error_code ec;
  for (const char* up : {"plugins/ai_worker/dataset/user_schematics.jsonl",
                         "../plugins/ai_worker/dataset/user_schematics.jsonl",
                         "../../plugins/ai_worker/dataset/user_schematics.jsonl"}) {
    if (fs::exists(up, ec) && fs::is_regular_file(up, ec)) {
      std::ifstream ufs(up);
      std::string uline;
      while (std::getline(ufs, uline)) {
        if (!uline.empty() && uline.front() == '{') {
          ofs << uline << "\n";
          outCount++;
        }
      }
      break;
    }
  }
  return outCount > 0;
}
