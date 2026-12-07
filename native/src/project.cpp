#include "project.h"
#include "mesh_asset.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace {

// ---- Base64 Codec ----
static const char B64_TBL[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string b64Encode(const uint8_t* data, size_t len) {
  std::string out;
  out.reserve(((len + 2) / 3) * 4);
  for (size_t i = 0; i < len; i += 3) {
    uint32_t v = (uint32_t)data[i] << 16;
    if (i + 1 < len) v |= (uint32_t)data[i + 1] << 8;
    if (i + 2 < len) v |= (uint32_t)data[i + 2];
    out.push_back(B64_TBL[(v >> 18) & 63]);
    out.push_back(B64_TBL[(v >> 12) & 63]);
    out.push_back((i + 1 < len) ? B64_TBL[(v >> 6) & 63] : '=');
    out.push_back((i + 2 < len) ? B64_TBL[v & 63] : '=');
  }
  return out;
}

std::vector<uint8_t> b64Decode(const std::string& in) {
  int T[256];
  std::fill_n(T, 256, -1);
  for (int i = 0; i < 64; i++) T[(unsigned char)B64_TBL[i]] = i;
  std::vector<uint8_t> out;
  uint32_t val = 0;
  int valb = -8;
  for (unsigned char c : in) {
    if (T[c] == -1) continue;
    val = (val << 6) + T[c];
    valb += 6;
    if (valb >= 0) {
      out.push_back((uint8_t)((val >> valb) & 0xFF));
      valb -= 8;
    }
  }
  return out;
}

// ---- Minimal Self-Contained JSON Value & Parser ----
struct JVal {
  enum Kind { JNull, JBool, JNum, JStr, JArr, JObj };
  Kind kind = JNull;
  bool b = false;
  double num = 0.0;
  std::string str;
  std::vector<JVal> arr;
  std::map<std::string, JVal> obj;

  const JVal* get(const char* k) const {
    if (kind != JObj) return nullptr;
    auto it = obj.find(k);
    return (it == obj.end()) ? nullptr : &it->second;
  }
  JVal* getMut(const char* k) {
    if (kind != JObj) return nullptr;
    auto it = obj.find(k);
    return (it == obj.end()) ? nullptr : &it->second;
  }
  double asNum(double def = 0.0) const { return kind == JNum ? num : def; }
  float asF(float def = 0.0f) const { return kind == JNum ? (float)num : def; }
  int asI(int def = 0) const { return kind == JNum ? (int)std::llround(num) : def; }
  bool asB(bool def = false) const { return kind == JBool ? b : def; }
  std::string asS(const std::string& def = "") const { return kind == JStr ? str : def; }

  Vec3 asVec3(Vec3 def = {0,0,0}) const {
    if (kind != JArr || arr.size() < 3) return def;
    return {arr[0].asF(def.x), arr[1].asF(def.y), arr[2].asF(def.z)};
  }
};

struct JParser {
  const std::string& s;
  size_t i = 0;

  void ws() { while (i < s.size() && std::isspace((unsigned char)s[i])) i++; }

  bool parseStr(std::string& out) {
    ws();
    if (i >= s.size() || s[i] != '"') return false;
    i++;
    out.clear();
    while (i < s.size()) {
      char c = s[i++];
      if (c == '"') return true;
      if (c == '\\') {
        if (i >= s.size()) return false;
        char e = s[i++];
        if (e == '"' || e == '\\' || e == '/') out.push_back(e);
        else if (e == 'b') out.push_back('\b');
        else if (e == 'f') out.push_back('\f');
        else if (e == 'n') out.push_back('\n');
        else if (e == 'r') out.push_back('\r');
        else if (e == 't') out.push_back('\t');
        else if (e == 'u' && i + 4 <= s.size()) {
          unsigned int cp = (unsigned int)std::strtoul(s.substr(i, 4).c_str(), nullptr, 16);
          i += 4;
          out.push_back((char)(cp & 0x7F));
        } else return false;
      } else {
        out.push_back(c);
      }
    }
    return false;
  }

  bool parse(JVal& out) {
    ws();
    if (i >= s.size()) return false;
    char c = s[i];
    if (c == '{') {
      i++;
      out = JVal{}; out.kind = JVal::JObj;
      ws();
      if (i < s.size() && s[i] == '}') { i++; return true; }
      while (i < s.size()) {
        std::string key;
        if (!parseStr(key)) return false;
        ws();
        if (i >= s.size() || s[i] != ':') return false;
        i++;
        JVal v;
        if (!parse(v)) return false;
        out.obj[key] = std::move(v);
        ws();
        if (i < s.size() && s[i] == ',') { i++; continue; }
        if (i < s.size() && s[i] == '}') { i++; return true; }
        return false;
      }
      return false;
    }
    if (c == '[') {
      i++;
      out = JVal{}; out.kind = JVal::JArr;
      ws();
      if (i < s.size() && s[i] == ']') { i++; return true; }
      while (i < s.size()) {
        JVal v;
        if (!parse(v)) return false;
        out.arr.push_back(std::move(v));
        ws();
        if (i < s.size() && s[i] == ',') { i++; continue; }
        if (i < s.size() && s[i] == ']') { i++; return true; }
        return false;
      }
      return false;
    }
    if (c == '"') {
      out = JVal{}; out.kind = JVal::JStr;
      return parseStr(out.str);
    }
    if (c == 't' && s.compare(i, 4, "true") == 0) { i += 4; out = JVal{}; out.kind = JVal::JBool; out.b = true; return true; }
    if (c == 'f' && s.compare(i, 5, "false") == 0) { i += 5; out = JVal{}; out.kind = JVal::JBool; out.b = false; return true; }
    if (c == 'n' && s.compare(i, 4, "null") == 0) { i += 4; out = JVal{}; out.kind = JVal::JNull; return true; }
    if (c == '-' || std::isdigit((unsigned char)c)) {
      const char* beg = s.c_str() + i;
      char* end = nullptr;
      double val = std::strtod(beg, &end);
      if (end == beg) return false;
      i += (size_t)(end - beg);
      out = JVal{}; out.kind = JVal::JNum; out.num = val;
      return true;
    }
    return false;
  }
};

// Shortest exact round-trip decimal formatting (ensures save -> load -> save is byte-identical!)
std::string fmtF(float v) {
  if (!std::isfinite(v)) v = 0.0f;
  if (v == 0.0f) v = 0.0f; // avoid -0
  char buf[32];
  auto res = std::to_chars(buf, buf + sizeof(buf), v);
  return std::string(buf, res.ptr);
}

std::string jStr(const std::string& in) {
  std::string o = "\"";
  for (unsigned char c : in) {
    if (c == '"') o += "\\\"";
    else if (c == '\\') o += "\\\\";
    else if (c == '\b') o += "\\b";
    else if (c == '\f') o += "\\f";
    else if (c == '\n') o += "\\n";
    else if (c == '\r') o += "\\r";
    else if (c == '\t') o += "\\t";
    else if (c < 0x20) {
      char u[8]; std::snprintf(u, sizeof(u), "\\u%04x", c); o += u;
    } else o.push_back((char)c);
  }
  o.push_back('"');
  return o;
}

std::string fmtV3(const Vec3& v) {
  return "[" + fmtF(v.x) + ", " + fmtF(v.y) + ", " + fmtF(v.z) + "]";
}

// Migration hook from older schema versions -> PROJECT_SCHEMA_VERSION
bool migrateProjectJson(JVal& root, int fromVer, std::string& errOut) {
  if (fromVer > PROJECT_SCHEMA_VERSION) {
    errOut = "Unsupported newer project schema_version " + std::to_string(fromVer) +
             " (max supported: " + std::to_string(PROJECT_SCHEMA_VERSION) + ").";
    return false;
  }
  if (fromVer < PROJECT_SCHEMA_VERSION) {
    // v1 -> v2 migration: missing Phase 1 fields deserialize to safe defaults
    JVal ver; ver.kind = JVal::JNum; ver.num = PROJECT_SCHEMA_VERSION;
    root.obj["schema_version"] = ver;
  }
  return true;
}

} // namespace

std::string serializeProjectJson(const SceneState& state, const TextureBank& texBank, const std::string& projectDir) {
  std::ostringstream o;
  o << "{\n";
  o << "  \"schema_version\": " << PROJECT_SCHEMA_VERSION << ",\n";
  o << "  \"app\": \"BlendRay\",\n";
  o << "  \"selId\": " << state.selId << ",\n";
  o << "  \"nextUid\": " << state.nextUid << ",\n";

  // Camera
  o << "  \"camera\": {\n";
  o << "    \"yaw\": " << fmtF(state.cam.yaw) << ",\n";
  o << "    \"pitch\": " << fmtF(state.cam.pitch) << ",\n";
  o << "    \"dist\": " << fmtF(state.cam.dist) << ",\n";
  o << "    \"target\": " << fmtV3(state.cam.target) << "\n";
  o << "  },\n";

  // Gizmo-independent Settings (environment, render, export, snap, theme)
  const Settings& G = state.G;
  o << "  \"settings\": {\n";
  o << "    \"modelMode\": " << (G.modelMode ? "true" : "false") << ",\n";
  o << "    \"ortho\": " << (G.ortho ? "true" : "false") << ",\n";
  o << "    \"bounces\": " << G.bounces << ",\n";
  o << "    \"maxSamples\": " << G.maxSamples << ",\n";
  o << "    \"az\": " << fmtF(G.az) << ",\n";
  o << "    \"el\": " << fmtF(G.el) << ",\n";
  o << "    \"sunI\": " << fmtF(G.sunI) << ",\n";
  o << "    \"sunColor\": " << fmtV3(G.sunColor) << ",\n";
  o << "    \"sky\": " << fmtF(G.sky) << ",\n";
  o << "    \"groundMode\": " << G.groundMode << ",\n";
  o << "    \"groundColor\": " << fmtV3(G.groundColor) << ",\n";
  o << "    \"backdropColor\": " << fmtV3(G.backdropColor) << ",\n";
  o << "    \"renderScale\": " << fmtF(G.renderScale) << ",\n";
  o << "    \"interactivePreview\": " << (G.interactivePreview ? "true" : "false") << ",\n";
  o << "    \"denoiser\": " << (G.denoiser ? "true" : "false") << ",\n";
  o << "    \"fov\": " << fmtF(G.fov) << ",\n";
  o << "    \"dofAperture\": " << fmtF(G.dofAperture) << ",\n";
  o << "    \"dofFocus\": " << fmtF(G.dofFocus) << ",\n";
  o << "    \"ptLightOn\": " << (G.ptLightOn ? "true" : "false") << ",\n";
  o << "    \"ptLightPos\": " << fmtV3(G.ptLightPos) << ",\n";
  o << "    \"ptLightColor\": " << fmtV3(G.ptLightColor) << ",\n";
  o << "    \"ptLightIntensity\": " << fmtF(G.ptLightIntensity) << ",\n";
  o << "    \"snapStep\": " << fmtF(G.snapStep) << ",\n";
  o << "    \"snapAngle\": " << fmtF(G.snapAngle) << ",\n";
  o << "    \"exportRes\": " << G.exportRes << ",\n";
  o << "    \"darkTheme\": " << (G.darkTheme ? "true" : "false") << ",\n";
  o << "    \"tileBudgetMs\": " << fmtF(G.tileBudgetMs) << ",\n";
  o << "    \"exposure\": " << fmtF(G.exposure) << ",\n";
  o << "    \"toneMapper\": " << G.toneMapper << ",\n";
  o << "    \"fireflyClamp\": " << fmtF(G.fireflyClamp) << ",\n";
  o << "    \"sunSoftness\": " << fmtF(G.sunSoftness) << ",\n";
  o << "    \"useHdri\": " << (G.useHdri ? "true" : "false") << ",\n";
  o << "    \"hdriRot\": " << fmtF(G.hdriRot) << ",\n";
  o << "    \"hdriPath\": " << jStr(G.hdriPath) << ",\n";
  o << "    \"rimLightOn\": " << (G.rimLightOn ? "true" : "false") << ",\n";
  o << "    \"rimLightPos\": " << fmtV3(G.rimLightPos) << ",\n";
  o << "    \"rimLightColor\": " << fmtV3(G.rimLightColor) << ",\n";
  o << "    \"rimLightIntensity\": " << fmtF(G.rimLightIntensity) << "\n";
  o << "  },\n";

  // Collect used image & custom decal slots
  std::set<int> usedImgSlots, usedDecSlots;
  for (const auto& s : state.ops) {
    if (s.type == SHAPE_IMAGE && s.imgSlot >= 0 && s.imgSlot < MAX_TEX_SLOTS) usedImgSlots.insert(s.imgSlot);
    if (s.decSlot >= BUILTIN_DEC_COUNT && s.decSlot < TOTAL_DEC_SLOTS) usedDecSlots.insert(s.decSlot);
  }

  auto makeRel = [&](const std::string& p) -> std::string {
    if (p.empty() || projectDir.empty() || !fs::path(p).is_absolute()) return p;
    std::error_code ec;
    fs::path rel = fs::relative(fs::path(p), fs::path(projectDir), ec);
    return ec ? p : rel.generic_string();
  };

  o << "  \"images\": [\n";
  {
    bool first = true;
    for (int slot : usedImgSlots) {
      const auto& bytes = texBank.imgRawBytes(slot);
      if (bytes.empty() && texBank.imgPath(slot).empty()) continue;
      if (!first) o << ",\n";
      first = false;
      o << "    {\n";
      o << "      \"slot\": " << slot << ",\n";
      o << "      \"path\": " << jStr(makeRel(texBank.imgPath(slot))) << ",\n";
      o << "      \"base64\": " << jStr(bytes.empty() ? "" : b64Encode(bytes.data(), bytes.size())) << "\n";
      o << "    }";
    }
    if (!first) o << "\n";
  }
  o << "  ],\n";

  o << "  \"custom_decals\": [\n";
  {
    bool first = true;
    for (int slot : usedDecSlots) {
      int ci = slot - BUILTIN_DEC_COUNT;
      const auto& bytes = texBank.decRawBytes(ci);
      if (bytes.empty() && texBank.decPath(ci).empty()) continue;
      if (!first) o << ",\n";
      first = false;
      o << "    {\n";
      o << "      \"slot\": " << slot << ",\n";
      o << "      \"path\": " << jStr(makeRel(texBank.decPath(ci))) << ",\n";
      o << "      \"base64\": " << jStr(bytes.empty() ? "" : b64Encode(bytes.data(), bytes.size())) << "\n";
      o << "    }";
    }
    if (!first) o << "\n";
  }
  o << "  ],\n";

  // Strokes & Groups
  o << "  \"ops\": [\n";
  for (size_t idx = 0; idx < state.ops.size(); idx++) {
    const Shape& s = state.ops[idx];
    o << "    {\n";
    o << "      \"id\": " << s.id << ",\n";
    o << "      \"name\": " << jStr(s.name) << ",\n";
    o << "      \"type\": " << s.type << ",\n";
    o << "      \"op\": " << s.op << ",\n";
    o << "      \"parentId\": " << s.parentId << ",\n";
    o << "      \"vis\": " << (s.vis ? "true" : "false") << ",\n";
    o << "      \"locked\": " << (s.locked ? "true" : "false") << ",\n";
    o << "      \"pos\": " << fmtV3(s.pos) << ",\n";
    o << "      \"size\": " << fmtV3(s.size) << ",\n";
    o << "      \"rot\": " << fmtV3(s.rot) << ",\n";
    o << "      \"rnd\": " << fmtF(s.rnd) << ",\n";
    o << "      \"k\": " << fmtF(s.k) << ",\n";
    o << "      \"col\": " << fmtV3(s.col) << ",\n";
    o << "      \"roughness\": " << fmtF(s.roughness) << ",\n";
    o << "      \"metallic\": " << fmtF(s.metallic) << ",\n";
    o << "      \"emission\": " << fmtF(s.emission) << ",\n";
    o << "      \"emissiveCol\": " << fmtV3(s.emissiveCol) << ",\n";
    o << "      \"transmission\": " << fmtF(s.transmission) << ",\n";
    o << "      \"ior\": " << fmtF(s.ior) << ",\n";
    o << "      \"sss\": " << fmtF(s.sss) << ",\n";
    o << "      \"clearcoat\": " << fmtF(s.clearcoat) << ",\n";
    o << "      \"mirror\": [" << (s.mirror[0]?"true":"false") << ", " << (s.mirror[1]?"true":"false") << ", " << (s.mirror[2]?"true":"false") << "],\n";
    o << "      \"shell\": " << fmtF(s.shell) << ",\n";
    o << "      \"hole\": " << fmtF(s.hole) << ",\n";
    o << "      \"chamfer\": " << (s.chamfer ? "true" : "false") << ",\n";
    o << "      \"twist\": " << fmtF(s.twist) << ",\n";
    o << "      \"bend\": " << fmtF(s.bend) << ",\n";
    o << "      \"taper\": " << fmtF(s.taper) << ",\n";
    o << "      \"arrayMode\": " << s.arrayMode << ",\n";
    o << "      \"arrayCount\": " << s.arrayCount << ",\n";
    o << "      \"arraySpacing\": " << fmtF(s.arraySpacing) << ",\n";
    o << "      \"curveCount\": " << s.curveCount << ",\n";
    o << "      \"curve2D\": " << (s.curve2D ? "true" : "false") << ",\n";
    o << "      \"polyOpen\": " << (s.polyOpen ? "true" : "false") << ",\n";
    o << "      \"instanceOf\": " << s.instanceOf << ",\n";
    o << "      \"instanceScale\": " << fmtF(s.instanceScale) << ",\n";
    o << "      \"trimAxis\": " << s.trimAxis << ",\n";
    o << "      \"trimOffset\": " << fmtF(s.trimOffset) << ",\n";
    o << "      \"trimSmooth\": " << fmtF(s.trimSmooth) << ",\n";
    o << "      \"sweepProfile\": " << s.sweepProfile << ",\n";
    o << "      \"meshSdfSlot\": " << s.meshSdfSlot << ",\n";
    o << "      \"cp\": [";
    for (int i = 0; i < 8; i++) o << (i ? ", " : "") << fmtV3(s.cp[i]);
    o << "],\n";
    o << "      \"cr\": [";
    for (int i = 0; i < 8; i++) o << (i ? ", " : "") << fmtF(s.cr[i]);
    o << "],\n";
    o << "      \"spherePower\": " << fmtF(s.spherePower) << ",\n";
    o << "      \"trapTopWidth\": " << fmtF(s.trapTopWidth) << ",\n";
    o << "      \"trapTopOffset\": " << fmtF(s.trapTopOffset) << ",\n";
    o << "      \"textStr\": " << jStr(s.textStr) << ",\n";
    o << "      \"fontIdx\": " << s.fontIdx << ",\n";
    o << "      \"imgSlot\": " << s.imgSlot << ",\n";
    o << "      \"useImgCol\": " << (s.useImgCol ? "true" : "false") << ",\n";
    o << "      \"decSlot\": " << s.decSlot << ",\n";
    o << "      \"decMode\": " << s.decMode << ",\n";
    o << "      \"decTile\": " << fmtF(s.decTile) << ",\n";
    o << "      \"decAlpha\": " << fmtF(s.decAlpha) << ",\n";
    o << "      \"procMat\": " << s.procMat << ",\n";
    o << "      \"procScale\": " << fmtF(s.procScale) << ",\n";
    o << "      \"edgeWear\": " << fmtF(s.edgeWear) << ",\n";
    o << "      \"sheen\": " << fmtF(s.sheen) << "\n";
    o << "    }" << (idx + 1 < state.ops.size() ? "," : "") << "\n";
  }
  o << "  ]";
  if (!state.importedMeshes.empty()) {
    o << ",\n  \"imported_meshes\": [\n";
    for (size_t idx = 0; idx < state.importedMeshes.size(); idx++) {
      const ImportedMesh& m = state.importedMeshes[idx];
      o << "    {\n";
      o << "      \"id\": " << m.id << ",\n";
      o << "      \"name\": " << jStr(m.name) << ",\n";
      o << "      \"path\": " << jStr(makeRel(m.sourcePath)) << ",\n";
      o << "      \"vis\": " << (m.vis ? "true" : "false") << ",\n";
      o << "      \"referenceTint\": " << (m.referenceTint ? "true" : "false") << ",\n";
      o << "      \"pos\": " << fmtV3(m.pos) << ",\n";
      o << "      \"rot\": " << fmtV3(m.rot) << ",\n";
      o << "      \"scale\": " << fmtV3(m.scale) << "\n";
      o << "    }" << (idx + 1 < state.importedMeshes.size() ? "," : "") << "\n";
    }
    o << "  ]\n";
  } else {
    o << "\n";
  }
  o << "}\n";
  return o.str();
}

bool saveProjectFile(const std::string& path, const SceneState& state, const TextureBank& texBank, std::string& errOut) {
  std::string projDir = fs::path(path).parent_path().string();
  if (!projDir.empty()) {
    std::error_code ec;
    fs::create_directories(projDir, ec);
  }
  std::string data = serializeProjectJson(state, texBank, projDir);
  std::string tmpPath = path + ".tmp";
  {
    std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
    if (!ofs) { errOut = "Failed to open temporary file for atomic save: " + tmpPath; return false; }
    ofs.write(data.data(), (std::streamsize)data.size());
    ofs.flush();
    if (!ofs.good()) { errOut = "Failed to write temporary project file: " + tmpPath; return false; }
  }
  if (!MoveFileExA(tmpPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    errOut = "Atomic rename failed saving " + path;
    DeleteFileA(tmpPath.c_str());
    return false;
  }
  return true;
}

bool loadProjectFile(const std::string& path, SceneState& state, TextureBank& texBank, std::string& errOut) {
  std::ifstream ifs(path, std::ios::binary);
  if (!ifs) { errOut = "Could not open project file: " + path; return false; }
  std::ostringstream ss;
  ss << ifs.rdbuf();
  std::string raw = ss.str();

  JVal root;
  JParser parser{raw, 0};
  if (!parser.parse(root) || root.kind != JVal::JObj) {
    errOut = "Invalid JSON syntax in project file: " + path;
    return false;
  }

  const JVal* sv = root.get("schema_version");
  int ver = sv ? sv->asI(0) : 0;
  if (!migrateProjectJson(root, ver, errOut)) return false;

  SceneState nextState;
  nextState.G = state.G; // preserve showGizmos etc.
  if (auto* v = root.get("selId")) nextState.selId = v->asI(-1);
  if (auto* v = root.get("nextUid")) nextState.nextUid = std::max(1, v->asI(1));

  if (auto* cam = root.get("camera")) {
    if (auto* v = cam->get("yaw")) nextState.cam.yaw = v->asF(nextState.cam.yaw);
    if (auto* v = cam->get("pitch")) nextState.cam.pitch = v->asF(nextState.cam.pitch);
    if (auto* v = cam->get("dist")) nextState.cam.dist = v->asF(nextState.cam.dist);
    if (auto* v = cam->get("target")) nextState.cam.target = v->asVec3(nextState.cam.target);
  }

  if (auto* st = root.get("settings")) {
    Settings& G = nextState.G;
    if (auto* v = st->get("modelMode")) G.modelMode = v->asB(G.modelMode);
    if (auto* v = st->get("ortho")) G.ortho = v->asB(G.ortho);
    if (auto* v = st->get("bounces")) G.bounces = v->asI(G.bounces);
    if (auto* v = st->get("maxSamples")) G.maxSamples = v->asI(G.maxSamples);
    if (auto* v = st->get("az")) G.az = v->asF(G.az);
    if (auto* v = st->get("el")) G.el = v->asF(G.el);
    if (auto* v = st->get("sunI")) G.sunI = v->asF(G.sunI);
    if (auto* v = st->get("sunColor")) G.sunColor = v->asVec3(G.sunColor);
    if (auto* v = st->get("sky")) G.sky = v->asF(G.sky);
    if (auto* v = st->get("groundMode")) G.groundMode = v->asI(G.groundMode);
    if (auto* v = st->get("groundColor")) G.groundColor = v->asVec3(G.groundColor);
    if (auto* v = st->get("backdropColor")) G.backdropColor = v->asVec3(G.backdropColor);
    if (auto* v = st->get("renderScale")) G.renderScale = v->asF(G.renderScale);
    if (auto* v = st->get("interactivePreview")) G.interactivePreview = v->asB(G.interactivePreview);
    if (auto* v = st->get("denoiser")) G.denoiser = v->asB(G.denoiser);
    if (auto* v = st->get("fov")) G.fov = v->asF(G.fov);
    if (auto* v = st->get("dofAperture")) G.dofAperture = v->asF(G.dofAperture);
    if (auto* v = st->get("dofFocus")) G.dofFocus = v->asF(G.dofFocus);
    if (auto* v = st->get("ptLightOn")) G.ptLightOn = v->asB(G.ptLightOn);
    if (auto* v = st->get("ptLightPos")) G.ptLightPos = v->asVec3(G.ptLightPos);
    if (auto* v = st->get("ptLightColor")) G.ptLightColor = v->asVec3(G.ptLightColor);
    if (auto* v = st->get("ptLightIntensity")) G.ptLightIntensity = v->asF(G.ptLightIntensity);
    if (auto* v = st->get("snapStep")) G.snapStep = v->asF(G.snapStep);
    if (auto* v = st->get("snapAngle")) G.snapAngle = v->asF(G.snapAngle);
    if (auto* v = st->get("exportRes")) G.exportRes = v->asI(G.exportRes);
    if (auto* v = st->get("darkTheme")) G.darkTheme = v->asB(G.darkTheme);
    if (auto* v = st->get("tileBudgetMs")) G.tileBudgetMs = v->asF(G.tileBudgetMs);
    if (auto* v = st->get("exposure")) G.exposure = v->asF(G.exposure);
    if (auto* v = st->get("toneMapper")) G.toneMapper = v->asI(G.toneMapper);
    if (auto* v = st->get("fireflyClamp")) G.fireflyClamp = v->asF(G.fireflyClamp);
    if (auto* v = st->get("sunSoftness")) G.sunSoftness = v->asF(G.sunSoftness);
    if (auto* v = st->get("useHdri")) G.useHdri = v->asB(G.useHdri);
    if (auto* v = st->get("hdriRot")) G.hdriRot = v->asF(G.hdriRot);
    if (auto* v = st->get("hdriPath")) G.hdriPath = v->asS(G.hdriPath);
    if (auto* v = st->get("rimLightOn")) G.rimLightOn = v->asB(G.rimLightOn);
    if (auto* v = st->get("rimLightPos")) G.rimLightPos = v->asVec3(G.rimLightPos);
    if (auto* v = st->get("rimLightColor")) G.rimLightColor = v->asVec3(G.rimLightColor);
    if (auto* v = st->get("rimLightIntensity")) G.rimLightIntensity = v->asF(G.rimLightIntensity);
  }

  std::string projDir = fs::path(path).parent_path().string();
  auto resolveAsset = [&](const std::string& p) -> std::string {
    if (p.empty()) return "";
    fs::path fp(p);
    if (fp.is_absolute() || projDir.empty()) return p;
    return (fs::path(projDir) / fp).string();
  };

  if (auto* imgs = root.get("images"); imgs && imgs->kind == JVal::JArr) {
    for (const auto& item : imgs->arr) {
      int slot = item.get("slot") ? item.get("slot")->asI(-1) : -1;
      if (slot < 0 || slot >= MAX_TEX_SLOTS) continue;
      std::string relPath = item.get("path") ? item.get("path")->asS() : "";
      std::string b64 = item.get("base64") ? item.get("base64")->asS() : "";
      std::string tErr;
      if (!b64.empty()) {
        auto bytes = b64Decode(b64);
        if (!texBank.loadImageSdfFromMemory(bytes, slot, relPath, tErr)) {
          errOut = "Warning rebuilding image slot " + std::to_string(slot) + ": " + tErr;
        }
      } else if (!relPath.empty()) {
        texBank.loadImageSdf(resolveAsset(relPath), slot, tErr);
      }
    }
  }

  if (auto* decs = root.get("custom_decals"); decs && decs->kind == JVal::JArr) {
    for (const auto& item : decs->arr) {
      int slot = item.get("slot") ? item.get("slot")->asI(-1) : -1;
      if (slot < BUILTIN_DEC_COUNT || slot >= TOTAL_DEC_SLOTS) continue;
      std::string relPath = item.get("path") ? item.get("path")->asS() : "";
      std::string b64 = item.get("base64") ? item.get("base64")->asS() : "";
      std::string tErr;
      if (!b64.empty()) {
        texBank.loadDecalFromMemory(b64Decode(b64), slot, relPath, tErr);
      } else if (!relPath.empty()) {
        texBank.loadDecal(resolveAsset(relPath), slot, tErr);
      }
    }
  }

  int maxId = 0;
  if (auto* ops = root.get("ops"); ops && ops->kind == JVal::JArr) {
    for (const auto& j : ops->arr) {
      Shape s;
      auto* vid = j.get("id");
      s.id = vid ? vid->asI(1) : nextState.allocId();
      maxId = std::max(maxId, s.id);
      if (auto* v = j.get("name")) s.name = v->asS("Shape");
      if (auto* v = j.get("type")) s.type = v->asI(SHAPE_SPHERE);
      if (auto* v = j.get("op")) s.op = v->asI(CSG_UNION);
      if (auto* v = j.get("parentId")) s.parentId = v->asI(-1);
      if (auto* v = j.get("vis")) s.vis = v->asB(true);
      if (auto* v = j.get("locked")) s.locked = v->asB(false);
      if (auto* v = j.get("pos")) s.pos = v->asVec3();
      if (auto* v = j.get("size")) s.size = v->asVec3({0.5f,0.5f,0.5f});
      if (auto* v = j.get("rot")) s.rot = v->asVec3();
      if (auto* v = j.get("rnd")) s.rnd = v->asF();
      if (auto* v = j.get("k")) s.k = v->asF();
      if (auto* v = j.get("col")) s.col = v->asVec3({0.8f,0.8f,0.8f});
      if (auto* v = j.get("roughness")) s.roughness = v->asF(0.45f);
      if (auto* v = j.get("metallic")) s.metallic = v->asF();
      if (auto* v = j.get("emission")) s.emission = v->asF();
      if (auto* v = j.get("emissiveCol")) s.emissiveCol = v->asVec3({1.0f,0.67f,0.27f});
      if (auto* v = j.get("transmission")) s.transmission = v->asF();
      if (auto* v = j.get("ior")) s.ior = v->asF(1.5f);
      if (auto* v = j.get("sss")) s.sss = v->asF();
      if (auto* v = j.get("clearcoat")) s.clearcoat = v->asF();
      if (auto* v = j.get("mirror"); v && v->kind == JVal::JArr && v->arr.size() >= 3) {
        for (int m = 0; m < 3; m++) s.mirror[m] = v->arr[m].asB(false);
      }
      if (auto* v = j.get("shell")) s.shell = v->asF();
      if (auto* v = j.get("hole")) s.hole = v->asF();
      if (auto* v = j.get("chamfer")) s.chamfer = v->asB();
      if (auto* v = j.get("twist")) s.twist = v->asF();
      if (auto* v = j.get("bend")) s.bend = v->asF();
      if (auto* v = j.get("taper")) s.taper = v->asF();
      if (auto* v = j.get("arrayMode")) s.arrayMode = v->asI();
      if (auto* v = j.get("arrayCount")) s.arrayCount = v->asI(3);
      if (auto* v = j.get("arraySpacing")) s.arraySpacing = v->asF(1.0f);
      if (auto* v = j.get("curveCount")) s.curveCount = v->asI(3);
      if (auto* v = j.get("curve2D")) s.curve2D = v->asB(false);
      if (auto* v = j.get("polyOpen")) s.polyOpen = v->asB(false);
      if (auto* v = j.get("instanceOf")) s.instanceOf = v->asI(-1);
      if (auto* v = j.get("instanceScale")) s.instanceScale = v->asF(1.0f);
      if (auto* v = j.get("trimAxis")) s.trimAxis = v->asI(0);
      if (auto* v = j.get("trimOffset")) s.trimOffset = v->asF(0.0f);
      if (auto* v = j.get("trimSmooth")) s.trimSmooth = v->asF(0.0f);
      if (auto* v = j.get("sweepProfile")) s.sweepProfile = v->asI(1);
      if (auto* v = j.get("meshSdfSlot")) s.meshSdfSlot = v->asI(0);
      if (auto* v = j.get("cp"); v && v->kind == JVal::JArr) {
        for (size_t i = 0; i < std::min<size_t>(8, v->arr.size()); i++) s.cp[i] = v->arr[i].asVec3(s.cp[i]);
      }
      if (auto* v = j.get("cr"); v && v->kind == JVal::JArr) {
        for (size_t i = 0; i < std::min<size_t>(8, v->arr.size()); i++) s.cr[i] = v->arr[i].asF(s.cr[i]);
      }
      if (auto* v = j.get("spherePower")) s.spherePower = v->asF(2.0f);
      if (auto* v = j.get("trapTopWidth")) s.trapTopWidth = v->asF();
      if (auto* v = j.get("trapTopOffset")) s.trapTopOffset = v->asF();
      if (auto* v = j.get("textStr")) s.textStr = v->asS("BLENDRAY");
      if (auto* v = j.get("fontIdx")) s.fontIdx = v->asI(0);
      if (auto* v = j.get("imgSlot")) s.imgSlot = v->asI(0);
      if (auto* v = j.get("useImgCol")) s.useImgCol = v->asB(true);
      if (auto* v = j.get("decSlot")) s.decSlot = v->asI(-1);
      if (auto* v = j.get("decMode")) s.decMode = v->asI(1);
      if (auto* v = j.get("decTile")) s.decTile = v->asF(1.0f);
      if (auto* v = j.get("decAlpha")) s.decAlpha = v->asF(1.0f);
      if (auto* v = j.get("procMat")) s.procMat = v->asI(0);
      if (auto* v = j.get("procScale")) s.procScale = v->asF(1.0f);
      if (auto* v = j.get("edgeWear")) s.edgeWear = v->asF(0.0f);
      if (auto* v = j.get("sheen")) s.sheen = v->asF(0.0f);

      if (s.type == SHAPE_TEXT && s.imgSlot >= 0 && s.imgSlot < MAX_TEX_SLOTS) {
        std::string tErr;
        texBank.renderTextSdf(s.textStr, s.fontIdx, s.imgSlot, tErr);
      }
      nextState.ops.push_back(std::move(s));
    }
  }
  int missingMeshes = 0;
  if (auto* meshes = root.get("imported_meshes"); meshes && meshes->kind == JVal::JArr) {
    for (const auto& j : meshes->arr) {
      std::string relPath = j.get("path") ? j.get("path")->asS() : "";
      std::string resolved = resolveAsset(relPath);
      ImportedMesh m;
      std::string mErr;
      if (!resolved.empty() && loadImportedMesh(resolved, m, mErr)) {
        m.missingAsset = false;
      } else {
        m.missingAsset = true;
        m.sourcePath = resolved.empty() ? relPath : resolved;
        missingMeshes++;
        std::fprintf(stderr, "Warning: missing external mesh asset '%s' (%s)\n", m.sourcePath.c_str(), mErr.c_str());
      }
      int parsedId = j.get("id") ? j.get("id")->asI(-1) : -1;
      m.id = (parsedId >= 0) ? parsedId : nextState.allocId();
      maxId = std::max(maxId, m.id);
      if (auto* v = j.get("name")) m.name = v->asS(m.name.empty() ? "Mesh" : m.name);
      if (auto* v = j.get("vis")) m.vis = v->asB(true);
      if (auto* v = j.get("referenceTint")) m.referenceTint = v->asB(false);
      if (auto* v = j.get("pos")) m.pos = v->asVec3(m.pos);
      if (auto* v = j.get("rot")) m.rot = v->asVec3(m.rot);
      if (auto* v = j.get("scale")) m.scale = v->asVec3(m.scale);
      m.gpuDirty = true;
      nextState.importedMeshes.push_back(std::move(m));
    }
  }

  nextState.nextUid = std::max(nextState.nextUid, maxId + 1);
  nextState.resetHistory("Loaded Project");
  nextState.sceneDirty = nextState.renderDirty = true;
  if (missingMeshes > 0) {
    nextState.statusMsg = "Warning: " + std::to_string(missingMeshes) + " external mesh file(s) missing on disk.";
    errOut = nextState.statusMsg;
  }

  if (!nextState.G.hdriPath.empty()) {
    std::string hErr;
    texBank.loadHdri(resolveAsset(nextState.G.hdriPath), hErr);
  } else {
    texBank.buildStudioHdri();
  }

  state = std::move(nextState);
  return true;
}

std::vector<std::string> loadRecentFiles(const std::string& cfgPath) {
  std::vector<std::string> out;
  std::ifstream ifs(cfgPath);
  std::string line;
  while (std::getline(ifs, line)) {
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
    if (!line.empty() && out.size() < 8) out.push_back(line);
  }
  return out;
}

void pushRecentFile(const std::string& cfgPath, const std::string& projectPath, std::vector<std::string>& list) {
  if (projectPath.empty()) return;
  list.erase(std::remove(list.begin(), list.end(), projectPath), list.end());
  list.insert(list.begin(), projectPath);
  if (list.size() > 8) list.resize(8);
  std::ofstream ofs(cfgPath, std::ios::trunc);
  for (const auto& p : list) ofs << p << "\n";
}
