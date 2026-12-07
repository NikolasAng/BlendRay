#include "mesh_asset.h"
#include "stb_image.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <tuple>
#include <unordered_map>

namespace fs = std::filesystem;

namespace {

std::string toLowerAscii(std::string s) {
  for (char& c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}

void computeSmoothNormalsIfNeeded(ImportedMesh& mesh, bool forceRecompute) {
  size_t vCount = mesh.positions.size() / 3;
  if (vCount == 0 || mesh.indices.size() < 3) return;

  bool needs = forceRecompute || (mesh.normals.size() != vCount * 3);
  if (!needs) {
    for (size_t i = 0; i < vCount; i++) {
      float nx = mesh.normals[i * 3 + 0];
      float ny = mesh.normals[i * 3 + 1];
      float nz = mesh.normals[i * 3 + 2];
      if (!std::isfinite(nx) || !std::isfinite(ny) || !std::isfinite(nz) ||
          (nx * nx + ny * ny + nz * nz) < 1e-8f) {
        needs = true;
        break;
      }
    }
  }
  if (!needs) return;

  mesh.normals.assign(vCount * 3, 0.0f);
  for (size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
    uint32_t i0 = mesh.indices[t + 0];
    uint32_t i1 = mesh.indices[t + 1];
    uint32_t i2 = mesh.indices[t + 2];
    if (i0 >= vCount || i1 >= vCount || i2 >= vCount) continue;

    Vec3 p0{mesh.positions[i0 * 3], mesh.positions[i0 * 3 + 1], mesh.positions[i0 * 3 + 2]};
    Vec3 p1{mesh.positions[i1 * 3], mesh.positions[i1 * 3 + 1], mesh.positions[i1 * 3 + 2]};
    Vec3 p2{mesh.positions[i2 * 3], mesh.positions[i2 * 3 + 1], mesh.positions[i2 * 3 + 2]};
    Vec3 fn = vCross(p1 - p0, p2 - p0); // area-weighted
    uint32_t idx[3] = {i0, i1, i2};
    for (uint32_t k : idx) {
      mesh.normals[k * 3 + 0] += fn.x;
      mesh.normals[k * 3 + 1] += fn.y;
      mesh.normals[k * 3 + 2] += fn.z;
    }
  }
  for (size_t i = 0; i < vCount; i++) {
    Vec3 n{mesh.normals[i * 3], mesh.normals[i * 3 + 1], mesh.normals[i * 3 + 2]};
    float l = vLen(n);
    if (l > 1e-8f) { n = n * (1.0f / l); }
    else { n = {0.0f, 1.0f, 0.0f}; }
    mesh.normals[i * 3 + 0] = n.x;
    mesh.normals[i * 3 + 1] = n.y;
    mesh.normals[i * 3 + 2] = n.z;
  }
}

struct Mat4Col {
  float m[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
};

Mat4Col mulMat4(const Mat4Col& A, const Mat4Col& B) {
  Mat4Col R{};
  for (int c = 0; c < 4; c++) {
    for (int r = 0; r < 4; r++) {
      float s = 0.0f;
      for (int k = 0; k < 4; k++) s += A.m[k * 4 + r] * B.m[c * 4 + k];
      R.m[c * 4 + r] = s;
    }
  }
  return R;
}

Vec3 transformPoint(const Mat4Col& M, Vec3 p) {
  return {
    M.m[0] * p.x + M.m[4] * p.y + M.m[8]  * p.z + M.m[12],
    M.m[1] * p.x + M.m[5] * p.y + M.m[9]  * p.z + M.m[13],
    M.m[2] * p.x + M.m[6] * p.y + M.m[10] * p.z + M.m[14]
  };
}

Vec3 transformDir(const Mat4Col& M, Vec3 d) {
  Vec3 r{
    M.m[0] * d.x + M.m[4] * d.y + M.m[8]  * d.z,
    M.m[1] * d.x + M.m[5] * d.y + M.m[9]  * d.z,
    M.m[2] * d.x + M.m[6] * d.y + M.m[10] * d.z
  };
  float l = vLen(r);
  return (l > 1e-8f) ? (r * (1.0f / l)) : Vec3{0, 1, 0};
}

struct GJson {
  enum Type { JNull, JBool, JNum, JStr, JArr, JObj } type = JNull;
  bool b = false;
  double num = 0.0;
  std::string str;
  std::vector<GJson> arr;
  std::unordered_map<std::string, GJson> obj;

  bool isObj() const { return type == JObj; }
  bool isArr() const { return type == JArr; }
  const GJson* get(const std::string& k) const {
    if (type != JObj) return nullptr;
    auto it = obj.find(k);
    return (it == obj.end()) ? nullptr : &it->second;
  }
  int asInt(int def = -1) const { return (type == JNum) ? (int)std::llround(num) : def; }
  size_t asSize(size_t def = 0) const { return (type == JNum && num >= 0.0) ? (size_t)std::llround(num) : def; }
  double asNum(double def = 0.0) const { return (type == JNum) ? num : def; }
  bool asBool(bool def = false) const { return (type == JBool) ? b : def; }
  std::string asStr(const std::string& def = "") const { return (type == JStr) ? str : def; }
};

struct GJsonParser {
  const char* s = nullptr;
  size_t len = 0;
  size_t p = 0;

  void skipWs() {
    while (p < len && (s[p] == ' ' || s[p] == '\t' || s[p] == '\r' || s[p] == '\n')) p++;
  }
  bool parseString(std::string& out) {
    if (p >= len || s[p] != '"') return false;
    p++;
    out.clear();
    while (p < len) {
      char c = s[p++];
      if (c == '"') return true;
      if (c == '\\') {
        if (p >= len) return false;
        char e = s[p++];
        switch (e) {
          case '"': out.push_back('"'); break;
          case '\\': out.push_back('\\'); break;
          case '/': out.push_back('/'); break;
          case 'b': out.push_back('\b'); break;
          case 'f': out.push_back('\f'); break;
          case 'n': out.push_back('\n'); break;
          case 'r': out.push_back('\r'); break;
          case 't': out.push_back('\t'); break;
          case 'u':
            if (p + 4 <= len) { p += 4; out.push_back('?'); }
            break;
          default: out.push_back(e); break;
        }
      } else {
        out.push_back(c);
      }
    }
    return false;
  }
  bool parseValue(GJson& out) {
    skipWs();
    if (p >= len) return false;
    char c = s[p];
    if (c == '{') {
      p++;
      out.type = GJson::JObj;
      skipWs();
      if (p < len && s[p] == '}') { p++; return true; }
      while (p < len) {
        skipWs();
        std::string key;
        if (!parseString(key)) return false;
        skipWs();
        if (p >= len || s[p] != ':') return false;
        p++;
        GJson val;
        if (!parseValue(val)) return false;
        out.obj.emplace(std::move(key), std::move(val));
        skipWs();
        if (p < len && s[p] == ',') { p++; continue; }
        if (p < len && s[p] == '}') { p++; return true; }
        return false;
      }
      return false;
    }
    if (c == '[') {
      p++;
      out.type = GJson::JArr;
      skipWs();
      if (p < len && s[p] == ']') { p++; return true; }
      while (p < len) {
        GJson val;
        if (!parseValue(val)) return false;
        out.arr.push_back(std::move(val));
        skipWs();
        if (p < len && s[p] == ',') { p++; continue; }
        if (p < len && s[p] == ']') { p++; return true; }
        return false;
      }
      return false;
    }
    if (c == '"') {
      out.type = GJson::JStr;
      return parseString(out.str);
    }
    if (c == 't' && p + 4 <= len && std::memcmp(s + p, "true", 4) == 0) {
      p += 4; out.type = GJson::JBool; out.b = true; return true;
    }
    if (c == 'f' && p + 5 <= len && std::memcmp(s + p, "false", 5) == 0) {
      p += 5; out.type = GJson::JBool; out.b = false; return true;
    }
    if (c == 'n' && p + 4 <= len && std::memcmp(s + p, "null", 4) == 0) {
      p += 4; out.type = GJson::JNull; return true;
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
      char* endPtr = nullptr;
      double v = std::strtod(s + p, &endPtr);
      if (endPtr == s + p) return false;
      p = (size_t)(endPtr - s);
      out.type = GJson::JNum;
      out.num = v;
      return true;
    }
    return false;
  }
};

std::vector<uint8_t> decodeBase64(const std::string& b64) {
  static const int8_t T[256] = {
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,62,-1,-1,-1,63,
    52,53,54,55,56,57,58,59,60,61,-1,-1,-1,-1,-1,-1,
    -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,
    15,16,17,18,19,20,21,22,23,24,25,-1,-1,-1,-1,-1,
    -1,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,
    41,42,43,44,45,46,47,48,49,50,51,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1
  };
  std::vector<uint8_t> out;
  out.reserve((b64.size() * 3) / 4);
  int val = 0, valb = -8;
  for (unsigned char c : b64) {
    if (T[c] == -1) {
      if (c == '=') break;
      continue;
    }
    val = (val << 6) + T[c];
    valb += 6;
    if (valb >= 0) {
      out.push_back((uint8_t)((val >> valb) & 0xFF));
      valb -= 8;
    }
  }
  return out;
}

bool readFileBytes(const std::string& p, std::vector<uint8_t>& out) {
  std::ifstream ifs(p, std::ios::binary | std::ios::ate);
  if (!ifs) return false;
  std::streamsize sz = ifs.tellg();
  if (sz < 0) return false;
  ifs.seekg(0, std::ios::beg);
  out.resize((size_t)sz);
  if (sz > 0) ifs.read((char*)out.data(), sz);
  return (bool)ifs;
}

int gltfTypeComps(const std::string& t) {
  if (t == "SCALAR") return 1;
  if (t == "VEC2") return 2;
  if (t == "VEC3") return 3;
  if (t == "VEC4") return 4;
  return 0;
}

int gltfCompSize(int compType) {
  switch (compType) {
    case 5120: case 5121: return 1;
    case 5122: case 5123: return 2;
    case 5125: case 5126: return 4;
    default: return 0;
  }
}

Mat4Col nodeLocalMatrixFromJson(const GJson& nd) {
  Mat4Col R{};
  if (const GJson* m = nd.get("matrix"); m && m->isArr() && m->arr.size() == 16) {
    for (int i = 0; i < 16; i++) R.m[i] = (float)m->arr[i].asNum(i % 5 == 0 ? 1.0 : 0.0);
    return R;
  }
  Vec3 t{0, 0, 0};
  if (const GJson* tv = nd.get("translation"); tv && tv->isArr() && tv->arr.size() == 3) {
    t = {(float)tv->arr[0].asNum(), (float)tv->arr[1].asNum(), (float)tv->arr[2].asNum()};
  }
  Vec3 s{1, 1, 1};
  if (const GJson* sv = nd.get("scale"); sv && sv->isArr() && sv->arr.size() == 3) {
    s = {(float)sv->arr[0].asNum(1.0), (float)sv->arr[1].asNum(1.0), (float)sv->arr[2].asNum(1.0)};
  }
  float qx = 0, qy = 0, qz = 0, qw = 1;
  if (const GJson* rv = nd.get("rotation"); rv && rv->isArr() && rv->arr.size() == 4) {
    qx = (float)rv->arr[0].asNum(); qy = (float)rv->arr[1].asNum();
    qz = (float)rv->arr[2].asNum(); qw = (float)rv->arr[3].asNum(1.0);
  }
  float xx = qx * qx, yy = qy * qy, zz = qz * qz;
  float xy = qx * qy, xz = qx * qz, yz = qy * qz;
  float wx = qw * qx, wy = qw * qy, wz = qw * qz;

  R.m[0]  = (1.0f - 2.0f * (yy + zz)) * s.x;
  R.m[1]  = (2.0f * (xy + wz)) * s.x;
  R.m[2]  = (2.0f * (xz - wy)) * s.x;
  R.m[3]  = 0.0f;

  R.m[4]  = (2.0f * (xy - wz)) * s.y;
  R.m[5]  = (1.0f - 2.0f * (xx + zz)) * s.y;
  R.m[6]  = (2.0f * (yz + wx)) * s.y;
  R.m[7]  = 0.0f;

  R.m[8]  = (2.0f * (xz + wy)) * s.z;
  R.m[9]  = (2.0f * (yz - wx)) * s.z;
  R.m[10] = (1.0f - 2.0f * (xx + yy)) * s.z;
  R.m[11] = 0.0f;

  R.m[12] = t.x; R.m[13] = t.y; R.m[14] = t.z; R.m[15] = 1.0f;
  return R;
}

bool loadGltfOrGlb(const std::string& path, bool isBinary, ImportedMesh& outMesh, std::string& errOut) {
  std::vector<uint8_t> fileBytes;
  if (!readFileBytes(path, fileBytes) || fileBytes.empty()) {
    errOut = "Could not open glTF/GLB file: " + path;
    return false;
  }

  std::string jsonText;
  std::vector<uint8_t> glbBin;
  if (isBinary) {
    if (fileBytes.size() < 20) {
      errOut = "GLB file too small/corrupt: " + path;
      return false;
    }
    uint32_t magic = 0, version = 0, totalLen = 0;
    std::memcpy(&magic, fileBytes.data() + 0, 4);
    std::memcpy(&version, fileBytes.data() + 4, 4);
    std::memcpy(&totalLen, fileBytes.data() + 8, 4);
    (void)totalLen;
    if (magic != 0x46546C67u || version != 2u) {
      errOut = "Invalid GLB header (expected glTF v2): " + path;
      return false;
    }
    size_t pos = 12;
    while (pos + 8 <= fileBytes.size()) {
      uint32_t chunkLen = 0, chunkType = 0;
      std::memcpy(&chunkLen, fileBytes.data() + pos, 4);
      std::memcpy(&chunkType, fileBytes.data() + pos + 4, 4);
      pos += 8;
      if (pos + chunkLen > fileBytes.size()) break;
      if (chunkType == 0x4E4F534Au) {
        jsonText.assign((const char*)(fileBytes.data() + pos), chunkLen);
      } else if (chunkType == 0x004E4942u) {
        glbBin.assign(fileBytes.begin() + (ptrdiff_t)pos, fileBytes.begin() + (ptrdiff_t)(pos + chunkLen));
      }
      pos += chunkLen;
    }
    if (jsonText.empty()) {
      errOut = "GLB missing JSON chunk: " + path;
      return false;
    }
  } else {
    jsonText.assign((const char*)fileBytes.data(), fileBytes.size());
  }

  GJson root;
  GJsonParser parser{jsonText.data(), jsonText.size(), 0};
  if (!parser.parseValue(root) || !root.isObj()) {
    errOut = "Failed to parse glTF JSON: " + path;
    return false;
  }

  const GJson* meshesJ = root.get("meshes");
  const GJson* accessorsJ = root.get("accessors");
  const GJson* viewsJ = root.get("bufferViews");
  const GJson* buffersJ = root.get("buffers");
  if (!meshesJ || !meshesJ->isArr() || meshesJ->arr.empty() ||
      !accessorsJ || !accessorsJ->isArr() || !viewsJ || !viewsJ->isArr()) {
    errOut = "glTF/GLB contains no valid meshes/accessors: " + path;
    return false;
  }

  std::string baseDir = fs::path(path).parent_path().string();
  std::vector<std::vector<uint8_t>> buffers;
  if (buffersJ && buffersJ->isArr()) {
    buffers.resize(buffersJ->arr.size());
    for (size_t i = 0; i < buffersJ->arr.size(); i++) {
      const GJson& bj = buffersJ->arr[i];
      const GJson* uriJ = bj.get("uri");
      if (!uriJ || uriJ->asStr().empty()) {
        if (i == 0 && !glbBin.empty()) buffers[i] = glbBin;
      } else {
        std::string uri = uriJ->asStr();
        if (uri.rfind("data:", 0) == 0) {
          size_t comma = uri.find(',');
          if (comma != std::string::npos) buffers[i] = decodeBase64(uri.substr(comma + 1));
        } else {
          fs::path bp = fs::path(baseDir) / uri;
          readFileBytes(bp.string(), buffers[i]);
        }
      }
    }
  } else if (!glbBin.empty()) {
    buffers.push_back(glbBin);
  }

  auto readAccessorFloat = [&](int accIdx, size_t elemIdx, float* dst, int maxComps) -> bool {
    if (accIdx < 0 || accIdx >= (int)accessorsJ->arr.size()) return false;
    const GJson& acc = accessorsJ->arr[accIdx];
    size_t count = acc.get("count") ? acc.get("count")->asSize() : 0;
    int bvIdx = acc.get("bufferView") ? acc.get("bufferView")->asInt(-1) : -1;
    if (elemIdx >= count || bvIdx < 0 || bvIdx >= (int)viewsJ->arr.size()) return false;
    const GJson& bv = viewsJ->arr[bvIdx];
    int bufIdx = bv.get("buffer") ? bv.get("buffer")->asInt(-1) : -1;
    if (bufIdx < 0 || bufIdx >= (int)buffers.size()) return false;
    const auto& buf = buffers[bufIdx];

    int compType = acc.get("componentType") ? acc.get("componentType")->asInt(0) : 0;
    int numComp = acc.get("type") ? gltfTypeComps(acc.get("type")->asStr()) : 0;
    int compSize = gltfCompSize(compType);
    if (numComp <= 0 || compSize <= 0) return false;

    bool normalized = acc.get("normalized") ? acc.get("normalized")->asBool(false) : false;
    size_t bvOff = bv.get("byteOffset") ? bv.get("byteOffset")->asSize(0) : 0;
    size_t accOff = acc.get("byteOffset") ? acc.get("byteOffset")->asSize(0) : 0;
    size_t stride = bv.get("byteStride") ? bv.get("byteStride")->asSize(0) : 0;
    if (stride == 0) stride = (size_t)numComp * (size_t)compSize;

    size_t off = bvOff + accOff + elemIdx * stride;
    if (off + (size_t)numComp * (size_t)compSize > buf.size()) return false;
    const uint8_t* ptr = buf.data() + off;

    int n = std::min(numComp, maxComps);
    for (int c = 0; c < n; c++) {
      const uint8_t* cp = ptr + (size_t)c * (size_t)compSize;
      float v = 0.0f;
      if (compType == 5126) {
        std::memcpy(&v, cp, sizeof(float));
      } else if (compType == 5121) {
        v = normalized ? (cp[0] / 255.0f) : (float)cp[0];
      } else if (compType == 5123) {
        uint16_t u16 = 0; std::memcpy(&u16, cp, 2);
        v = normalized ? (u16 / 65535.0f) : (float)u16;
      } else if (compType == 5120) {
        int8_t s8 = (int8_t)cp[0];
        v = normalized ? std::max(-1.0f, s8 / 127.0f) : (float)s8;
      } else if (compType == 5122) {
        int16_t s16 = 0; std::memcpy(&s16, cp, 2);
        v = normalized ? std::max(-1.0f, s16 / 32767.0f) : (float)s16;
      }
      dst[c] = v;
    }
    return true;
  };

  outMesh = ImportedMesh{};
  outMesh.sourcePath = path;
  outMesh.name = fs::path(path).stem().string();
  bool anyMissingNorms = false;
  int capturedTexIdx = -1;

  const GJson* materialsJ = root.get("materials");
  auto appendPrimitive = [&](const GJson& prim, const Mat4Col& xform) {
    int mode = prim.get("mode") ? prim.get("mode")->asInt(4) : 4;
    if (mode != 4) return;
    const GJson* attrs = prim.get("attributes");
    if (!attrs || !attrs->isObj()) return;
    const GJson* posIdxJ = attrs->get("POSITION");
    if (!posIdxJ) return;
    int posIdx = posIdxJ->asInt(-1);
    if (posIdx < 0 || posIdx >= (int)accessorsJ->arr.size()) return;
    size_t vCount = accessorsJ->arr[posIdx].get("count") ? accessorsJ->arr[posIdx].get("count")->asSize(0) : 0;
    if (vCount == 0) return;

    int normIdx = attrs->get("NORMAL") ? attrs->get("NORMAL")->asInt(-1) : -1;
    if (normIdx < 0) anyMissingNorms = true;
    int uvIdx = attrs->get("TEXCOORD_0") ? attrs->get("TEXCOORD_0")->asInt(-1) : -1;
    int colIdx = attrs->get("COLOR_0") ? attrs->get("COLOR_0")->asInt(-1) : -1;

    float matFactor[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    int matIdx = prim.get("material") ? prim.get("material")->asInt(-1) : -1;
    if (materialsJ && materialsJ->isArr() && matIdx >= 0 && matIdx < (int)materialsJ->arr.size()) {
      const GJson* pbr = materialsJ->arr[matIdx].get("pbrMetallicRoughness");
      if (pbr && pbr->isObj()) {
        if (const GJson* bcf = pbr->get("baseColorFactor"); bcf && bcf->isArr() && bcf->arr.size() == 4) {
          for (int k = 0; k < 4; k++) matFactor[k] = (float)bcf->arr[k].asNum(1.0);
        }
        if (capturedTexIdx < 0) {
          if (const GJson* bct = pbr->get("baseColorTexture"); bct && bct->isObj() && bct->get("index")) {
            capturedTexIdx = bct->get("index")->asInt(-1);
          }
        }
      }
    }

    uint32_t baseVertex = (uint32_t)(outMesh.positions.size() / 3);
    for (size_t v = 0; v < vCount; v++) {
      float pRaw[3] = {0, 0, 0};
      readAccessorFloat(posIdx, v, pRaw, 3);
      Vec3 wp = transformPoint(xform, {pRaw[0], pRaw[1], pRaw[2]});
      outMesh.positions.push_back(wp.x);
      outMesh.positions.push_back(wp.y);
      outMesh.positions.push_back(wp.z);

      float nRaw[3] = {0, 0, 0};
      if (normIdx >= 0 && readAccessorFloat(normIdx, v, nRaw, 3)) {
        Vec3 wn = transformDir(xform, {nRaw[0], nRaw[1], nRaw[2]});
        outMesh.normals.push_back(wn.x);
        outMesh.normals.push_back(wn.y);
        outMesh.normals.push_back(wn.z);
      } else {
        outMesh.normals.push_back(0.0f);
        outMesh.normals.push_back(0.0f);
        outMesh.normals.push_back(0.0f);
      }

      float uvRaw[2] = {0, 0};
      if (uvIdx >= 0) readAccessorFloat(uvIdx, v, uvRaw, 2);
      outMesh.uvs.push_back(uvRaw[0]);
      outMesh.uvs.push_back(uvRaw[1]);

      float colRaw[4] = {1.0f, 1.0f, 1.0f, 1.0f};
      if (colIdx >= 0) readAccessorFloat(colIdx, v, colRaw, 4);
      outMesh.colors.push_back(colRaw[0] * matFactor[0]);
      outMesh.colors.push_back(colRaw[1] * matFactor[1]);
      outMesh.colors.push_back(colRaw[2] * matFactor[2]);
      outMesh.colors.push_back(colRaw[3] * matFactor[3]);
    }

    int idxAccIdx = prim.get("indices") ? prim.get("indices")->asInt(-1) : -1;
    if (idxAccIdx >= 0 && idxAccIdx < (int)accessorsJ->arr.size()) {
      const GJson& acc = accessorsJ->arr[idxAccIdx];
      int bvIdx = acc.get("bufferView") ? acc.get("bufferView")->asInt(-1) : -1;
      size_t count = acc.get("count") ? acc.get("count")->asSize(0) : 0;
      int compType = acc.get("componentType") ? acc.get("componentType")->asInt(0) : 0;
      int cs = gltfCompSize(compType);
      if (bvIdx >= 0 && bvIdx < (int)viewsJ->arr.size() && cs > 0) {
        const GJson& bv = viewsJ->arr[bvIdx];
        int bufIdx = bv.get("buffer") ? bv.get("buffer")->asInt(-1) : -1;
        if (bufIdx >= 0 && bufIdx < (int)buffers.size()) {
          const auto& buf = buffers[bufIdx];
          size_t bvOff = bv.get("byteOffset") ? bv.get("byteOffset")->asSize(0) : 0;
          size_t accOff = acc.get("byteOffset") ? acc.get("byteOffset")->asSize(0) : 0;
          size_t stride = bv.get("byteStride") ? bv.get("byteStride")->asSize(0) : 0;
          if (stride == 0) stride = (size_t)cs;
          for (size_t i = 0; i < count; i++) {
            size_t off = bvOff + accOff + i * stride;
            if (off + (size_t)cs > buf.size()) break;
            uint32_t idxVal = 0;
            if (compType == 5125) std::memcpy(&idxVal, buf.data() + off, 4);
            else if (compType == 5123) { uint16_t u16 = 0; std::memcpy(&u16, buf.data() + off, 2); idxVal = u16; }
            else if (compType == 5121) idxVal = buf[off];
            outMesh.indices.push_back(baseVertex + idxVal);
          }
        }
      }
    } else {
      for (size_t v = 0; v < vCount; v++) {
        outMesh.indices.push_back(baseVertex + (uint32_t)v);
      }
    }
  };

  const GJson* nodesJ = root.get("nodes");
  auto visitNode = [&](auto& self, int nodeIdx, const Mat4Col& parentM) -> void {
    if (!nodesJ || !nodesJ->isArr() || nodeIdx < 0 || nodeIdx >= (int)nodesJ->arr.size()) return;
    const GJson& nd = nodesJ->arr[nodeIdx];
    Mat4Col worldM = mulMat4(parentM, nodeLocalMatrixFromJson(nd));
    int meshIdx = nd.get("mesh") ? nd.get("mesh")->asInt(-1) : -1;
    if (meshIdx >= 0 && meshIdx < (int)meshesJ->arr.size()) {
      if (const GJson* prims = meshesJ->arr[meshIdx].get("primitives"); prims && prims->isArr()) {
        for (const auto& prim : prims->arr) appendPrimitive(prim, worldM);
      }
    }
    if (const GJson* ch = nd.get("children"); ch && ch->isArr()) {
      for (const auto& c : ch->arr) self(self, c.asInt(-1), worldM);
    }
  };

  Mat4Col ident{};
  const GJson* scenesJ = root.get("scenes");
  if (scenesJ && scenesJ->isArr() && !scenesJ->arr.empty()) {
    int scIdx = root.get("scene") ? root.get("scene")->asInt(0) : 0;
    if (scIdx < 0 || scIdx >= (int)scenesJ->arr.size()) scIdx = 0;
    if (const GJson* roots = scenesJ->arr[scIdx].get("nodes"); roots && roots->isArr()) {
      for (const auto& rn : roots->arr) visitNode(visitNode, rn.asInt(-1), ident);
    }
  } else {
    for (const auto& mesh : meshesJ->arr) {
      if (const GJson* prims = mesh.get("primitives"); prims && prims->isArr()) {
        for (const auto& prim : prims->arr) appendPrimitive(prim, ident);
      }
    }
  }

  if (outMesh.positions.empty() || outMesh.indices.size() < 3) {
    errOut = "glTF/GLB mesh has no valid triangles: " + path;
    return false;
  }

  const GJson* texturesJ = root.get("textures");
  const GJson* imagesJ = root.get("images");
  if (capturedTexIdx >= 0 && texturesJ && texturesJ->isArr() && capturedTexIdx < (int)texturesJ->arr.size() &&
      imagesJ && imagesJ->isArr()) {
    int imgIdx = texturesJ->arr[capturedTexIdx].get("source")
                   ? texturesJ->arr[capturedTexIdx].get("source")->asInt(-1)
                   : -1;
    if (imgIdx >= 0 && imgIdx < (int)imagesJ->arr.size()) {
      const GJson& imgJ = imagesJ->arr[imgIdx];
      int w = 0, h = 0, ch = 0;
      unsigned char* pixels = nullptr;
      stbi_set_flip_vertically_on_load(0);
      int bvIdx = imgJ.get("bufferView") ? imgJ.get("bufferView")->asInt(-1) : -1;
      if (bvIdx >= 0 && bvIdx < (int)viewsJ->arr.size()) {
        const GJson& bv = viewsJ->arr[bvIdx];
        int bufIdx = bv.get("buffer") ? bv.get("buffer")->asInt(-1) : -1;
        size_t off = bv.get("byteOffset") ? bv.get("byteOffset")->asSize(0) : 0;
        size_t len = bv.get("byteLength") ? bv.get("byteLength")->asSize(0) : 0;
        if (bufIdx >= 0 && bufIdx < (int)buffers.size() && off + len <= buffers[bufIdx].size()) {
          pixels = stbi_load_from_memory(buffers[bufIdx].data() + off, (int)len, &w, &h, &ch, 4);
        }
      } else if (const GJson* uriJ = imgJ.get("uri"); uriJ && !uriJ->asStr().empty()) {
        std::string uri = uriJ->asStr();
        if (uri.rfind("data:", 0) == 0) {
          size_t comma = uri.find(',');
          if (comma != std::string::npos) {
            auto raw = decodeBase64(uri.substr(comma + 1));
            if (!raw.empty()) pixels = stbi_load_from_memory(raw.data(), (int)raw.size(), &w, &h, &ch, 4);
          }
        } else {
          fs::path ip = fs::path(baseDir) / uri;
          pixels = stbi_load(ip.string().c_str(), &w, &h, &ch, 4);
        }
      }
      if (pixels && w > 0 && h > 0) {
        outMesh.texW = w;
        outMesh.texH = h;
        outMesh.texRgba.assign(pixels, pixels + (size_t)w * (size_t)h * 4);
      }
      if (pixels) stbi_image_free(pixels);
    }
  }

  computeSmoothNormalsIfNeeded(outMesh, anyMissingNorms);
  return true;
}

bool loadObj(const std::string& path, ImportedMesh& outMesh, std::string& errOut) {
  std::ifstream ifs(path);
  if (!ifs) {
    errOut = "Could not open OBJ file: " + path;
    return false;
  }

  outMesh = ImportedMesh{};
  outMesh.sourcePath = path;
  outMesh.name = fs::path(path).stem().string();

  std::vector<float> tmpPos;
  std::vector<float> tmpCol; // 4 per v
  std::vector<float> tmpUv;
  std::vector<float> tmpNrm;

  std::string baseDir = fs::path(path).parent_path().string();
  std::string mtlTexPath;

  auto parseMtl = [&](const std::string& mtlFile) {
    fs::path mp = fs::path(mtlFile).is_absolute() ? fs::path(mtlFile) : (fs::path(baseDir) / mtlFile);
    std::ifstream mfs(mp);
    if (!mfs) return;
    std::string line;
    while (std::getline(mfs, line)) {
      std::istringstream ss(line);
      std::string tok; ss >> tok;
      if (tok == "map_Kd") {
        std::string texRel;
        std::getline(ss >> std::ws, texRel);
        if (!texRel.empty()) {
          while (!texRel.empty() && (texRel.back() == '\r' || texRel.back() == '\n' || texRel.back() == ' ')) texRel.pop_back();
          fs::path tp = fs::path(texRel).is_absolute() ? fs::path(texRel) : (mp.parent_path() / texRel);
          if (mtlTexPath.empty()) mtlTexPath = tp.string();
        }
      }
    }
  };

  std::map<std::tuple<int, int, int>, uint32_t> vertMap;
  bool anyMissingNorms = false;

  auto resolveIdx = [](int raw, int count) -> int {
    if (raw > 0) return raw - 1;
    if (raw < 0) return count + raw;
    return -1;
  };

  auto getOrAddVertex = [&](int vi, int ti, int ni) -> uint32_t {
    if (ni < 0) anyMissingNorms = true;
    auto key = std::make_tuple(vi, ti, ni);
    auto it = vertMap.find(key);
    if (it != vertMap.end()) return it->second;

    uint32_t newIdx = (uint32_t)(outMesh.positions.size() / 3);
    vertMap[key] = newIdx;

    if (vi >= 0 && (size_t)vi * 3 + 2 < tmpPos.size()) {
      outMesh.positions.push_back(tmpPos[vi * 3 + 0]);
      outMesh.positions.push_back(tmpPos[vi * 3 + 1]);
      outMesh.positions.push_back(tmpPos[vi * 3 + 2]);
      outMesh.colors.push_back(tmpCol[vi * 4 + 0]);
      outMesh.colors.push_back(tmpCol[vi * 4 + 1]);
      outMesh.colors.push_back(tmpCol[vi * 4 + 2]);
      outMesh.colors.push_back(tmpCol[vi * 4 + 3]);
    } else {
      outMesh.positions.insert(outMesh.positions.end(), {0, 0, 0});
      outMesh.colors.insert(outMesh.colors.end(), {1, 1, 1, 1});
    }

    if (ni >= 0 && (size_t)ni * 3 + 2 < tmpNrm.size()) {
      outMesh.normals.push_back(tmpNrm[ni * 3 + 0]);
      outMesh.normals.push_back(tmpNrm[ni * 3 + 1]);
      outMesh.normals.push_back(tmpNrm[ni * 3 + 2]);
    } else {
      outMesh.normals.insert(outMesh.normals.end(), {0, 0, 0});
    }

    if (ti >= 0 && (size_t)ti * 2 + 1 < tmpUv.size()) {
      outMesh.uvs.push_back(tmpUv[ti * 2 + 0]);
      outMesh.uvs.push_back(tmpUv[ti * 2 + 1]);
    } else {
      outMesh.uvs.insert(outMesh.uvs.end(), {0, 0});
    }
    return newIdx;
  };

  struct ObjSpan { size_t idxStart = 0, idxEnd = 0; };
  std::vector<ObjSpan> objSpans;
  objSpans.push_back({0, 0});

  std::string line;
  while (std::getline(ifs, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream ss(line);
    std::string tag; ss >> tag;
    if (tag == "o") {
      if (!objSpans.empty()) objSpans.back().idxEnd = outMesh.indices.size();
      if (objSpans.empty() || objSpans.back().idxEnd > objSpans.back().idxStart) {
        objSpans.push_back({outMesh.indices.size(), outMesh.indices.size()});
      }
    } else if (tag == "v") {
      float x = 0, y = 0, z = 0;
      if (!(ss >> x >> y >> z)) continue;
      tmpPos.push_back(x); tmpPos.push_back(y); tmpPos.push_back(z);
      float r = 1.0f, g = 1.0f, b = 1.0f;
      if (ss >> r >> g >> b) {
        if (r > 1.0f || g > 1.0f || b > 1.0f) { r /= 255.0f; g /= 255.0f; b /= 255.0f; }
      }
      tmpCol.push_back(r); tmpCol.push_back(g); tmpCol.push_back(b); tmpCol.push_back(1.0f);
    } else if (tag == "vn") {
      float nx = 0, ny = 0, nz = 0;
      if (ss >> nx >> ny >> nz) { tmpNrm.push_back(nx); tmpNrm.push_back(ny); tmpNrm.push_back(nz); }
    } else if (tag == "vt") {
      float u = 0, v = 0;
      if (ss >> u >> v) { tmpUv.push_back(u); tmpUv.push_back(1.0f - v); }
    } else if (tag == "mtllib") {
      std::string mtlName;
      std::getline(ss >> std::ws, mtlName);
      while (!mtlName.empty() && (mtlName.back() == '\r' || mtlName.back() == '\n' || mtlName.back() == ' ')) mtlName.pop_back();
      if (!mtlName.empty()) parseMtl(mtlName);
    } else if (tag == "f") {
      std::vector<uint32_t> poly;
      std::string vertTok;
      while (ss >> vertTok) {
        int rawV = 0, rawT = 0, rawN = 0;
        size_t s1 = vertTok.find('/');
        if (s1 == std::string::npos) {
          rawV = std::atoi(vertTok.c_str());
        } else {
          rawV = std::atoi(vertTok.substr(0, s1).c_str());
          size_t s2 = vertTok.find('/', s1 + 1);
          if (s2 == std::string::npos) {
            if (s1 + 1 < vertTok.size()) rawT = std::atoi(vertTok.substr(s1 + 1).c_str());
          } else {
            if (s2 > s1 + 1) rawT = std::atoi(vertTok.substr(s1 + 1, s2 - s1 - 1).c_str());
            if (s2 + 1 < vertTok.size()) rawN = std::atoi(vertTok.substr(s2 + 1).c_str());
          }
        }
        int vi = resolveIdx(rawV, (int)(tmpPos.size() / 3));
        int ti = resolveIdx(rawT, (int)(tmpUv.size() / 2));
        int ni = resolveIdx(rawN, (int)(tmpNrm.size() / 3));
        if (vi >= 0) poly.push_back(getOrAddVertex(vi, ti, ni));
      }
      for (size_t k = 1; k + 1 < poly.size(); k++) {
        outMesh.indices.push_back(poly[0]);
        outMesh.indices.push_back(poly[k]);
        outMesh.indices.push_back(poly[k + 1]);
      }
    }
  }

  if (!objSpans.empty()) objSpans.back().idxEnd = outMesh.indices.size();

  if (outMesh.positions.empty() || outMesh.indices.size() < 3) {
    errOut = "OBJ file contains no valid triangles: " + path;
    return false;
  }

  // Filter out sparse giant studio/backdrop helper objects (e.g. <1% of faces, >3x extent of hero mesh)
  if (objSpans.size() > 1) {
    struct SpanInfo { size_t s, e, tris; float ext; };
    std::vector<SpanInfo> infos;
    size_t maxTris = 0, totalTris = outMesh.indices.size() / 3;
    float heroExt = 1e-6f;
    for (const auto& sp : objSpans) {
      if (sp.idxEnd <= sp.idxStart) continue;
      Vec3 bmin{1e30f, 1e30f, 1e30f}, bmax{-1e30f, -1e30f, -1e30f};
      for (size_t i = sp.idxStart; i < sp.idxEnd; i++) {
        uint32_t vi = outMesh.indices[i];
        float x = outMesh.positions[vi * 3 + 0];
        float y = outMesh.positions[vi * 3 + 1];
        float z = outMesh.positions[vi * 3 + 2];
        bmin.x = std::min(bmin.x, x); bmax.x = std::max(bmax.x, x);
        bmin.y = std::min(bmin.y, y); bmax.y = std::max(bmax.y, y);
        bmin.z = std::min(bmin.z, z); bmax.z = std::max(bmax.z, z);
      }
      float ext = std::max({bmax.x - bmin.x, bmax.y - bmin.y, bmax.z - bmin.z, 1e-6f});
      size_t tris = (sp.idxEnd - sp.idxStart) / 3;
      infos.push_back({sp.idxStart, sp.idxEnd, tris, ext});
      if (tris > maxTris) { maxTris = tris; heroExt = ext; }
    }
    if (maxTris >= 500) {
      std::vector<uint32_t> keptIdx;
      for (const auto& inf : infos) {
        if (inf.tris * 20 < totalTris && inf.ext > heroExt * 3.0f) continue;
        keptIdx.insert(keptIdx.end(), outMesh.indices.begin() + inf.s, outMesh.indices.begin() + inf.e);
      }
      if (keptIdx.size() >= 3 && keptIdx.size() < outMesh.indices.size()) {
        std::vector<int32_t> remap(outMesh.positions.size() / 3, -1);
        std::vector<float> nPos, nCol, nNrm, nUv;
        for (uint32_t& idx : keptIdx) {
          if (remap[idx] < 0) {
            int32_t ni = (int32_t)(nPos.size() / 3);
            remap[idx] = ni;
            nPos.insert(nPos.end(), {outMesh.positions[idx*3], outMesh.positions[idx*3+1], outMesh.positions[idx*3+2]});
            if (idx*4+3 < outMesh.colors.size())
              nCol.insert(nCol.end(), {outMesh.colors[idx*4], outMesh.colors[idx*4+1], outMesh.colors[idx*4+2], outMesh.colors[idx*4+3]});
            if (idx*3+2 < outMesh.normals.size())
              nNrm.insert(nNrm.end(), {outMesh.normals[idx*3], outMesh.normals[idx*3+1], outMesh.normals[idx*3+2]});
            if (idx*2+1 < outMesh.uvs.size())
              nUv.insert(nUv.end(), {outMesh.uvs[idx*2], outMesh.uvs[idx*2+1]});
          }
          idx = (uint32_t)remap[idx];
        }
        outMesh.positions = std::move(nPos);
        outMesh.colors    = std::move(nCol);
        outMesh.normals   = std::move(nNrm);
        outMesh.uvs       = std::move(nUv);
        outMesh.indices   = std::move(keptIdx);
      }
    }
  }

  if (!mtlTexPath.empty() && fs::exists(mtlTexPath)) {
    int tw = 0, th = 0, comp = 0;
    stbi_set_flip_vertically_on_load(0);
    uint8_t* raw = stbi_load(mtlTexPath.c_str(), &tw, &th, &comp, 4);
    if (raw && tw > 0 && th > 0) {
      outMesh.texW = tw;
      outMesh.texH = th;
      outMesh.texRgba.assign(raw, raw + (size_t)tw * th * 4);
      outMesh.texturePath = mtlTexPath;
    }
    if (raw) stbi_image_free(raw);
  }

  computeSmoothNormalsIfNeeded(outMesh, anyMissingNorms);
  return true;
}

} // namespace

void normalizeImportedMesh(ImportedMesh& mesh, float targetExtent) {
  size_t vCount = mesh.positions.size() / 3;
  if (vCount == 0) return;

  float minX = 1e30f, minY = 1e30f, minZ = 1e30f;
  float maxX = -1e30f, maxY = -1e30f, maxZ = -1e30f;
  for (size_t i = 0; i < vCount; i++) {
    float x = mesh.positions[i * 3 + 0];
    float y = mesh.positions[i * 3 + 1];
    float z = mesh.positions[i * 3 + 2];
    minX = std::min(minX, x); maxX = std::max(maxX, x);
    minY = std::min(minY, y); maxY = std::max(maxY, y);
    minZ = std::min(minZ, z); maxZ = std::max(maxZ, z);
  }

  float cx = 0.5f * (minX + maxX);
  float cz = 0.5f * (minZ + maxZ);
  float extent = std::max({maxX - minX, maxY - minY, maxZ - minZ, 1e-6f});
  float sc = targetExtent / extent;

  for (size_t i = 0; i < vCount; i++) {
    mesh.positions[i * 3 + 0] = (mesh.positions[i * 3 + 0] - cx) * sc;
    mesh.positions[i * 3 + 1] = (mesh.positions[i * 3 + 1] - minY) * sc;
    mesh.positions[i * 3 + 2] = (mesh.positions[i * 3 + 2] - cz) * sc;
  }

  mesh.aabbMin = {(minX - cx) * sc, 0.0f, (minZ - cz) * sc};
  mesh.aabbMax = {(maxX - cx) * sc, (maxY - minY) * sc, (maxZ - cz) * sc};
  mesh.pos = {0.0f, -1.0f, 0.0f};
  mesh.rot = {0.0f, 0.0f, 0.0f};
  mesh.scale = {1.0f, 1.0f, 1.0f};
  mesh.gpuDirty = true;
}

// ============================================================================
// Native C++ Blender (.blend) Loader — Supports Blender 2.8, 3.x, 4.x & 5.0+
// Zero external Blender installation required! Parses SDNA dynamically, reads
// Mesh geometry (AttributeStorage / CustomData / MVert), applies Object world
// transforms (Z-up -> Y-up), and extracts packed PNG/JPG textures.
// ============================================================================
static bool loadBlendFile(const std::string& path, ImportedMesh& outMesh, std::string& errOut) {
  std::ifstream ifs(path, std::ios::binary | std::ios::ate);
  if (!ifs) { errOut = "Could not open .blend file: " + path; return false; }
  std::streamsize fsz = ifs.tellg();
  if (fsz < 64) { errOut = "File too small to be a valid .blend file."; return false; }
  ifs.seekg(0, std::ios::beg);
  std::vector<uint8_t> data((size_t)fsz);
  if (!ifs.read((char*)data.data(), fsz)) { errOut = "Failed reading .blend file."; return false; }

  if ((data[0] == 0x1F && data[1] == 0x8B) ||
      (data[0] == 0x28 && data[1] == 0xB5 && data[2] == 0x2F && data[3] == 0xFD)) {
    errOut = "Compressed .blend (gzip/zstd) detected. Please re-save uncompressed in Blender (Save As -> uncheck Compress) or export .glb.";
    return false;
  }
  if (std::memcmp(data.data(), "BLENDER", 7) != 0) {
    errOut = "Invalid .blend magic header.";
    return false;
  }

  bool largeBHead = false;
  int ptrSize = 8;
  size_t off = 12;
  if (std::isdigit((unsigned char)data[7]) && std::isdigit((unsigned char)data[8])) {
    int hdrLen = (data[7] - '0') * 10 + (data[8] - '0');
    if (hdrLen >= 16 && hdrLen <= 32) {
      off = (size_t)hdrLen;
      ptrSize = (data[9] == '-') ? 8 : 4;
      largeBHead = true;
    }
  } else {
    ptrSize = (data[7] == '-') ? 8 : 4;
    off = 12;
  }

  auto rdU16 = [&](const uint8_t* p) -> uint16_t { uint16_t v; std::memcpy(&v, p, 2); return v; };
  auto rdI32 = [&](const uint8_t* p) -> int32_t  { int32_t v;  std::memcpy(&v, p, 4); return v; };
  auto rdU32 = [&](const uint8_t* p) -> uint32_t { uint32_t v; std::memcpy(&v, p, 4); return v; };
  auto rdU64 = [&](const uint8_t* p) -> uint64_t { uint64_t v; std::memcpy(&v, p, 8); return v; };
  auto rdPtr = [&](const uint8_t* p) -> uint64_t { return (ptrSize == 8) ? rdU64(p) : (uint64_t)rdU32(p); };

  struct BlendBlock {
    char code[5] = {};
    int32_t sdna = 0;
    uint64_t oldAddr = 0;
    uint64_t len = 0;
    uint64_t nr = 0;
    size_t dataOff = 0;
  };

  std::unordered_map<uint64_t, size_t> addrToIdx;
  std::vector<BlendBlock> blocks;
  size_t dnaBlockIdx = SIZE_MAX;

  size_t bheadSize = largeBHead ? 32 : (ptrSize == 8 ? 24 : 20);
  while (off + bheadSize <= data.size()) {
    BlendBlock b;
    std::memcpy(b.code, data.data() + off, 4);
    b.code[4] = '\0';
    if (largeBHead) {
      b.sdna    = rdI32(data.data() + off + 4);
      b.oldAddr = rdU64(data.data() + off + 8);
      b.len     = rdU64(data.data() + off + 16);
      b.nr      = rdU64(data.data() + off + 24);
    } else if (ptrSize == 8) {
      b.len     = rdU32(data.data() + off + 4);
      b.oldAddr = rdU64(data.data() + off + 8);
      b.sdna    = rdI32(data.data() + off + 16);
      b.nr      = rdU32(data.data() + off + 20);
    } else {
      b.len     = rdU32(data.data() + off + 4);
      b.oldAddr = rdU32(data.data() + off + 8);
      b.sdna    = rdI32(data.data() + off + 12);
      b.nr      = rdU32(data.data() + off + 16);
    }
    b.dataOff = off + bheadSize;
    if (b.dataOff + b.len > data.size()) break;
    size_t idx = blocks.size();
    blocks.push_back(b);
    if (b.oldAddr != 0) addrToIdx[b.oldAddr] = idx;
    if (std::memcmp(b.code, "DNA1", 4) == 0) dnaBlockIdx = idx;
    if (std::memcmp(b.code, "ENDB", 4) == 0) break;
    off = b.dataOff + (size_t)b.len;
  }

  if (dnaBlockIdx == SIZE_MAX) {
    errOut = "Missing DNA1 schema block in .blend file.";
    return false;
  }

  struct DnaField { std::string typeName; std::string rawName; std::string cleanName; int offset; int size; bool isPtr; };
  struct DnaStruct { std::string name; int totalSize = 0; std::vector<DnaField> fields; };
  std::vector<DnaStruct> dnaStructs;
  std::unordered_map<std::string, size_t> structByName;
  {
    const uint8_t* dna = data.data() + blocks[dnaBlockIdx].dataOff;
    size_t dnaLen = (size_t)blocks[dnaBlockIdx].len;
    size_t p = 8;
    if (dnaLen < 24 || std::memcmp(dna, "SDNANAME", 8) != 0) {
      errOut = "Corrupt DNA1 block in .blend file.";
      return false;
    }
    uint32_t nn = rdU32(dna + p); p += 4;
    std::vector<std::string> names(nn);
    for (uint32_t i = 0; i < nn && p < dnaLen; i++) {
      const char* s = (const char*)(dna + p);
      names[i] = s;
      p += names[i].size() + 1;
    }
    p = (p + 3) & ~size_t(3);
    if (p + 8 > dnaLen || std::memcmp(dna + p, "TYPE", 4) != 0) { errOut = "Corrupt DNA1 TYPE."; return false; }
    p += 4;
    uint32_t nt = rdU32(dna + p); p += 4;
    std::vector<std::string> types(nt);
    for (uint32_t i = 0; i < nt && p < dnaLen; i++) {
      const char* s = (const char*)(dna + p);
      types[i] = s;
      p += types[i].size() + 1;
    }
    p = (p + 3) & ~size_t(3);
    if (p + 4 + 2 * nt > dnaLen || std::memcmp(dna + p, "TLEN", 4) != 0) { errOut = "Corrupt DNA1 TLEN."; return false; }
    p += 4;
    std::vector<uint16_t> tlens(nt);
    for (uint32_t i = 0; i < nt; i++) { tlens[i] = rdU16(dna + p); p += 2; }
    p = (p + 3) & ~size_t(3);
    if (p + 8 > dnaLen || std::memcmp(dna + p, "STRC", 4) != 0) { errOut = "Corrupt DNA1 STRC."; return false; }
    p += 4;
    uint32_t ns = rdU32(dna + p); p += 4;
    dnaStructs.resize(ns);
    for (uint32_t i = 0; i < ns && p + 4 <= dnaLen; i++) {
      uint16_t ti = rdU16(dna + p); uint16_t nf = rdU16(dna + p + 2); p += 4;
      DnaStruct& st = dnaStructs[i];
      st.name = (ti < nt) ? types[ti] : "";
      int foff = 0;
      for (uint16_t fi = 0; fi < nf && p + 4 <= dnaLen; fi++) {
        uint16_t ft = rdU16(dna + p); uint16_t fn = rdU16(dna + p + 2); p += 4;
        std::string rname = (fn < nn) ? names[fn] : "";
        std::string tname = (ft < nt) ? types[ft] : "";
        bool isPtr = (!rname.empty() && rname[0] == '*') || (rname.find("(*") != std::string::npos);
        int cnt = 1;
        for (size_t bp = rname.find('['); bp != std::string::npos; bp = rname.find('[', bp + 1)) {
          size_t be = rname.find(']', bp + 1);
          if (be != std::string::npos) {
            int dim = std::atoi(rname.substr(bp + 1, be - bp - 1).c_str());
            if (dim > 0) cnt *= dim;
          }
        }
        int baseSz = isPtr ? ptrSize : ((ft < nt) ? (int)tlens[ft] : 0);
        int fsz = baseSz * cnt;
        std::string cname = rname;
        while (!cname.empty() && cname[0] == '*') cname.erase(cname.begin());
        size_t br = cname.find('[');
        if (br != std::string::npos) cname = cname.substr(0, br);
        st.fields.push_back({tname, rname, cname, foff, fsz, isPtr});
        foff += fsz;
      }
      st.totalSize = foff;
      if (!st.name.empty()) structByName[st.name] = i;
    }
  }

  auto findField = [&](const std::string& stName, const std::string& fieldName) -> const DnaField* {
    auto it = structByName.find(stName);
    if (it == structByName.end()) return nullptr;
    for (const auto& f : dnaStructs[it->second].fields) {
      if (f.cleanName == fieldName) return &f;
    }
    return nullptr;
  };
  auto getBlock = [&](uint64_t addr) -> const BlendBlock* {
    if (addr == 0) return nullptr;
    auto it = addrToIdx.find(addr);
    return (it != addrToIdx.end()) ? &blocks[it->second] : nullptr;
  };
  auto readCString = [&](uint64_t addr) -> std::string {
    const BlendBlock* b = getBlock(addr);
    if (!b || b->len == 0) return "";
    const char* s = (const char*)(data.data() + b->dataOff);
    size_t n = 0;
    while (n < (size_t)b->len && s[n] != '\0') n++;
    return std::string(s, n);
  };

  struct MeshInstance { uint64_t meshAddr; float mat[16]; bool hasMat; };
  std::vector<MeshInstance> meshInsts;
  const DnaField* obTypeF = findField("Object", "type");
  const DnaField* obDataF = findField("Object", "data");
  const DnaField* obMatF  = findField("Object", "object_to_world");
  if (!obMatF) obMatF = findField("Object", "obmat");

  for (const auto& b : blocks) {
    if (std::memcmp(b.code, "OB", 2) != 0) continue;
    const uint8_t* buf = data.data() + b.dataOff;
    if (obTypeF && obTypeF->offset + 2 <= (int)b.len) {
      int16_t otype = (int16_t)rdU16(buf + obTypeF->offset);
      if (otype != 1) continue;
    }
    if (!obDataF || obDataF->offset + ptrSize > (int)b.len) continue;
    uint64_t mAddr = rdPtr(buf + obDataF->offset);
    if (!mAddr) continue;
    MeshInstance mi{};
    mi.meshAddr = mAddr;
    mi.hasMat = false;
    if (obMatF && obMatF->offset + 64 <= (int)b.len) {
      std::memcpy(mi.mat, buf + obMatF->offset, 64);
      float sum = 0.0f;
      for (int k = 0; k < 16; k++) sum += std::abs(mi.mat[k]);
      mi.hasMat = (sum > 1e-4f);
    }
    meshInsts.push_back(mi);
  }
  if (meshInsts.empty()) {
    for (const auto& b : blocks) {
      if (std::memcmp(b.code, "ME", 2) == 0 && b.oldAddr != 0) {
        MeshInstance mi{};
        mi.meshAddr = b.oldAddr;
        mi.hasMat = false;
        meshInsts.push_back(mi);
      }
    }
  }

  outMesh = ImportedMesh{};
  outMesh.name = fs::path(path).stem().string();
  outMesh.sourcePath = path;

  const DnaField* fTotVert   = findField("Mesh", "totvert");
  const DnaField* fTotPoly   = findField("Mesh", "totpoly");
  const DnaField* fTotLoop   = findField("Mesh", "totloop");
  const DnaField* fPolyOff   = findField("Mesh", "poly_offset_indices");
  const DnaField* fAttrStor  = findField("Mesh", "attribute_storage");
  const DnaField* fVdata     = findField("Mesh", "vdata");
  const DnaField* fLdata     = findField("Mesh", "ldata");
  const DnaField* fMVert     = findField("Mesh", "mvert");
  const DnaField* fMLoop     = findField("Mesh", "mloop");
  const DnaField* fMPoly     = findField("Mesh", "mpoly");

  auto findCustomDataLayer = [&](const uint8_t* meshBuf, size_t meshLen, const DnaField* cdField,
                                 const char* wantName, int wantType) -> const BlendBlock* {
    if (!cdField || cdField->offset + 16 > (int)meshLen) return nullptr;
    const DnaField* cdTot = findField("CustomData", "totlayer");
    const DnaField* cdLay = findField("CustomData", "layers");
    if (!cdTot || !cdLay) return nullptr;
    int32_t totL = rdI32(meshBuf + cdField->offset + cdTot->offset);
    uint64_t layPtr = rdPtr(meshBuf + cdField->offset + cdLay->offset);
    const BlendBlock* lb = getBlock(layPtr);
    if (!lb || totL <= 0) return nullptr;
    auto it = structByName.find("CustomDataLayer");
    if (it == structByName.end()) return nullptr;
    int laySz = dnaStructs[it->second].totalSize;
    const DnaField* lType = findField("CustomDataLayer", "type");
    const DnaField* lName = findField("CustomDataLayer", "name");
    const DnaField* lData = findField("CustomDataLayer", "data");
    if (!lType || !lName || !lData || laySz <= 0) return nullptr;
    const uint8_t* lbuf = data.data() + lb->dataOff;
    for (int i = 0; i < totL && (size_t)(i + 1) * laySz <= (size_t)lb->len; i++) {
      const uint8_t* row = lbuf + (size_t)i * laySz;
      int32_t lt = rdI32(row + lType->offset);
      const char* ln = (const char*)(row + lName->offset);
      bool nameOk = (!wantName || std::strncmp(ln, wantName, 64) == 0);
      bool typeOk = (wantType < 0 || lt == wantType);
      if (nameOk && typeOk) {
        return getBlock(rdPtr(row + lData->offset));
      }
    }
    return nullptr;
  };

  for (const auto& inst : meshInsts) {
    const BlendBlock* mb = getBlock(inst.meshAddr);
    if (!mb) continue;
    const uint8_t* mbuf = data.data() + mb->dataOff;
    int32_t totVert = (fTotVert && fTotVert->offset + 4 <= (int)mb->len) ? rdI32(mbuf + fTotVert->offset) : 0;
    int32_t totPoly = (fTotPoly && fTotPoly->offset + 4 <= (int)mb->len) ? rdI32(mbuf + fTotPoly->offset) : 0;
    int32_t totLoop = (fTotLoop && fTotLoop->offset + 4 <= (int)mb->len) ? rdI32(mbuf + fTotLoop->offset) : 0;
    if (totVert <= 0) continue;

    const float* posPtr = nullptr;
    const int32_t* cornerVertPtr = nullptr;
    const float* uvPtr = nullptr;
    const int32_t* polyOffPtr = nullptr;
    int32_t polyOffCount = 0;

    if (fPolyOff && fPolyOff->offset + ptrSize <= (int)mb->len) {
      if (const BlendBlock* pb = getBlock(rdPtr(mbuf + fPolyOff->offset))) {
        polyOffPtr = reinterpret_cast<const int32_t*>(data.data() + pb->dataOff);
        polyOffCount = (int32_t)(pb->len / 4);
      }
    }

    // 1) Blender 5.0+ AttributeStorage
    if (fAttrStor && fAttrStor->offset + 12 <= (int)mb->len) {
      const DnaField* asArr = findField("AttributeStorage", "dna_attributes");
      const DnaField* asNum = findField("AttributeStorage", "dna_attributes_num");
      auto itAttr = structByName.find("Attribute");
      auto itArr  = structByName.find("AttributeArray");
      if (asArr && asNum && itAttr != structByName.end() && itArr != structByName.end()) {
        uint64_t aPtr = rdPtr(mbuf + fAttrStor->offset + asArr->offset);
        int32_t aNum = rdI32(mbuf + fAttrStor->offset + asNum->offset);
        const BlendBlock* ab = getBlock(aPtr);
        int attrSz = dnaStructs[itAttr->second].totalSize;
        const DnaField* afName = findField("Attribute", "name");
        const DnaField* afData = findField("Attribute", "data");
        const DnaField* afDt   = findField("Attribute", "data_type");
        const DnaField* aaData = findField("AttributeArray", "data");
        if (ab && afName && afData && aaData && attrSz > 0) {
          const uint8_t* abuf = data.data() + ab->dataOff;
          for (int i = 0; i < aNum && (size_t)(i + 1) * attrSz <= (size_t)ab->len; i++) {
            const uint8_t* row = abuf + (size_t)i * attrSz;
            std::string aname = readCString(rdPtr(row + afName->offset));
            const BlendBlock* aab = getBlock(rdPtr(row + afData->offset));
            if (!aab || aaData->offset + ptrSize > (int)aab->len) continue;
            const BlendBlock* rawB = getBlock(rdPtr(data.data() + aab->dataOff + aaData->offset));
            if (!rawB) continue;
            if (aname == "position" && rawB->len >= (uint64_t)totVert * 12) {
              posPtr = reinterpret_cast<const float*>(data.data() + rawB->dataOff);
            } else if (aname == ".corner_vert" && rawB->len >= (uint64_t)totLoop * 4) {
              cornerVertPtr = reinterpret_cast<const int32_t*>(data.data() + rawB->dataOff);
            } else if (!uvPtr && afDt && rdU16(row + afDt->offset) == 6 && rawB->len >= (uint64_t)totLoop * 8) {
              uvPtr = reinterpret_cast<const float*>(data.data() + rawB->dataOff);
            }
          }
        }
      }
    }

    // 2) Blender 3.6 - 4.x CustomData fallback
    if (!posPtr) {
      if (const BlendBlock* vb = findCustomDataLayer(mbuf, (size_t)mb->len, fVdata, "position", -1)) {
        if (vb->len >= (uint64_t)totVert * 12) posPtr = reinterpret_cast<const float*>(data.data() + vb->dataOff);
      }
    }
    if (!cornerVertPtr) {
      if (const BlendBlock* lb = findCustomDataLayer(mbuf, (size_t)mb->len, fLdata, ".corner_vert", -1)) {
        if (lb->len >= (uint64_t)totLoop * 4) cornerVertPtr = reinterpret_cast<const int32_t*>(data.data() + lb->dataOff);
      }
    }
    if (!uvPtr) {
      if (const BlendBlock* ub = findCustomDataLayer(mbuf, (size_t)mb->len, fLdata, nullptr, 49)) {
        if (ub->len >= (uint64_t)totLoop * 8) uvPtr = reinterpret_cast<const float*>(data.data() + ub->dataOff);
      }
    }

    // 3) Legacy Blender 2.x - 3.5 MVert / MLoop / MPoly fallback
    std::vector<float> legacyPos;
    std::vector<int32_t> legacyCornerVert, legacyPolyOff;
    if (!posPtr && fMVert && fMVert->offset + ptrSize <= (int)mb->len) {
      const BlendBlock* mvb = getBlock(rdPtr(mbuf + fMVert->offset));
      auto itMv = structByName.find("MVert");
      if (mvb && itMv != structByName.end()) {
        int mvSz = dnaStructs[itMv->second].totalSize;
        if (mvSz >= 12 && mvb->len >= (uint64_t)totVert * mvSz) {
          legacyPos.resize((size_t)totVert * 3);
          for (int i = 0; i < totVert; i++) {
            std::memcpy(&legacyPos[(size_t)i * 3], data.data() + mvb->dataOff + (size_t)i * mvSz, 12);
          }
          posPtr = legacyPos.data();
        }
      }
    }
    if (!cornerVertPtr && fMLoop && fMLoop->offset + ptrSize <= (int)mb->len) {
      const BlendBlock* mlb = getBlock(rdPtr(mbuf + fMLoop->offset));
      auto itMl = structByName.find("MLoop");
      if (mlb && itMl != structByName.end()) {
        int mlSz = dnaStructs[itMl->second].totalSize;
        if (mlSz >= 4 && mlb->len >= (uint64_t)totLoop * mlSz) {
          legacyCornerVert.resize((size_t)totLoop);
          for (int i = 0; i < totLoop; i++) {
            legacyCornerVert[i] = rdI32(data.data() + mlb->dataOff + (size_t)i * mlSz);
          }
          cornerVertPtr = legacyCornerVert.data();
        }
      }
    }
    if (!polyOffPtr && fMPoly && fMPoly->offset + ptrSize <= (int)mb->len && totPoly > 0) {
      const BlendBlock* mpb = getBlock(rdPtr(mbuf + fMPoly->offset));
      auto itMp = structByName.find("MPoly");
      if (mpb && itMp != structByName.end()) {
        int mpSz = dnaStructs[itMp->second].totalSize;
        const DnaField* mpStart = findField("MPoly", "loopstart");
        const DnaField* mpTot   = findField("MPoly", "totloop");
        if (mpSz >= 8 && mpStart && mpTot && mpb->len >= (uint64_t)totPoly * mpSz) {
          legacyPolyOff.resize((size_t)totPoly + 1);
          for (int i = 0; i < totPoly; i++) {
            const uint8_t* row = data.data() + mpb->dataOff + (size_t)i * mpSz;
            legacyPolyOff[i] = rdI32(row + mpStart->offset);
            if (i + 1 == totPoly) legacyPolyOff[totPoly] = legacyPolyOff[i] + rdI32(row + mpTot->offset);
          }
          polyOffPtr = legacyPolyOff.data();
          polyOffCount = totPoly + 1;
        }
      }
    }

    if (!posPtr || !cornerVertPtr || !polyOffPtr || polyOffCount < 2) continue;

    uint32_t baseVert = (uint32_t)(outMesh.positions.size() / 3);
    outMesh.positions.reserve(outMesh.positions.size() + (size_t)totVert * 3);
    outMesh.uvs.resize(outMesh.uvs.size() + (size_t)totVert * 2, 0.0f);
    for (int i = 0; i < totVert; i++) {
      float bx = posPtr[i * 3 + 0], by = posPtr[i * 3 + 1], bz = posPtr[i * 3 + 2];
      if (inst.hasMat) {
        const float* M = inst.mat;
        float wx = M[0]*bx + M[4]*by + M[8]*bz  + M[12];
        float wy = M[1]*bx + M[5]*by + M[9]*bz  + M[13];
        float wz = M[2]*bx + M[6]*by + M[10]*bz + M[14];
        bx = wx; by = wy; bz = wz;
      }
      outMesh.positions.push_back(bx);
      outMesh.positions.push_back(bz);
      outMesh.positions.push_back(-by);
    }

    int32_t nFaces = std::min(totPoly, polyOffCount - 1);
    outMesh.indices.reserve(outMesh.indices.size() + (size_t)nFaces * 3);
    for (int32_t f = 0; f < nFaces; f++) {
      int32_t l0 = polyOffPtr[f];
      int32_t l1 = polyOffPtr[f + 1];
      int32_t cnt = l1 - l0;
      if (cnt < 3 || l0 < 0 || l1 > totLoop) continue;
      if (uvPtr) {
        for (int32_t k = l0; k < l1; k++) {
          int32_t vi = cornerVertPtr[k];
          if (vi >= 0 && vi < totVert) {
            outMesh.uvs[(size_t)(baseVert + vi) * 2 + 0] = uvPtr[k * 2 + 0];
            outMesh.uvs[(size_t)(baseVert + vi) * 2 + 1] = 1.0f - uvPtr[k * 2 + 1];
          }
        }
      }
      int32_t v0 = cornerVertPtr[l0];
      if (v0 < 0 || v0 >= totVert) continue;
      for (int32_t k = 1; k + 1 < cnt; k++) {
        int32_t v1 = cornerVertPtr[l0 + k];
        int32_t v2 = cornerVertPtr[l0 + k + 1];
        if (v1 < 0 || v1 >= totVert || v2 < 0 || v2 >= totVert) continue;
        outMesh.indices.push_back(baseVert + (uint32_t)v0);
        outMesh.indices.push_back(baseVert + (uint32_t)v1);
        outMesh.indices.push_back(baseVert + (uint32_t)v2);
      }
    }
  }

  if (outMesh.positions.empty() || outMesh.indices.size() < 3) {
    errOut = "No mesh geometry found inside .blend file.";
    return false;
  }

  const DnaField* imPacked = findField("Image", "packedfile");
  const DnaField* pfSize   = findField("PackedFile", "size");
  const DnaField* pfData   = findField("PackedFile", "data");
  if (imPacked && pfSize && pfData) {
    for (const auto& b : blocks) {
      if (std::memcmp(b.code, "IM", 2) != 0) continue;
      if (imPacked->offset + ptrSize > (int)b.len) continue;
      const BlendBlock* pfb = getBlock(rdPtr(data.data() + b.dataOff + imPacked->offset));
      if (!pfb || pfData->offset + ptrSize > (int)pfb->len) continue;
      int32_t pLen = rdI32(data.data() + pfb->dataOff + pfSize->offset);
      const BlendBlock* imgB = getBlock(rdPtr(data.data() + pfb->dataOff + pfData->offset));
      if (!imgB || pLen <= 16 || (uint64_t)pLen > imgB->len) continue;
      int w = 0, h = 0, ch = 0;
      stbi_set_flip_vertically_on_load(0);
      uint8_t* px = stbi_load_from_memory(data.data() + imgB->dataOff, pLen, &w, &h, &ch, 4);
      if (px && w > 0 && h > 0) {
        outMesh.texW = w;
        outMesh.texH = h;
        outMesh.texRgba.assign(px, px + (size_t)w * h * 4);
        stbi_image_free(px);
        break;
      }
      if (px) stbi_image_free(px);
    }
  }
  // Fallback: if no packed texture was found inside .blend, check for an external PNG/JPG alongside the .blend file
  if (outMesh.texRgba.empty()) {
    fs::path dir = fs::path(path).parent_path();
    std::error_code ec;
    if (!dir.empty() && fs::is_directory(dir, ec)) {
      for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        std::string eext = toLowerAscii(entry.path().extension().string());
        if (eext == ".png" || eext == ".jpg" || eext == ".jpeg") {
          int w = 0, h = 0, ch = 0;
          stbi_set_flip_vertically_on_load(0);
          uint8_t* px = stbi_load(entry.path().string().c_str(), &w, &h, &ch, 4);
          if (px && w > 0 && h > 0) {
            outMesh.texW = w;
            outMesh.texH = h;
            outMesh.texRgba.assign(px, px + (size_t)w * h * 4);
            stbi_image_free(px);
            break;
          }
          if (px) stbi_image_free(px);
        }
      }
    }
  }
  return true;
}

bool loadImportedMesh(const std::string& path, ImportedMesh& outMesh, std::string& errOut, float targetExtent) {
  if (path.empty() || !fs::exists(path)) {
    errOut = "Mesh file not found: " + path;
    return false;
  }
  std::string ext = toLowerAscii(fs::path(path).extension().string());
  bool ok = false;
  if (ext == ".glb") {
    ok = loadGltfOrGlb(path, true, outMesh, errOut);
  } else if (ext == ".gltf") {
    ok = loadGltfOrGlb(path, false, outMesh, errOut);
  } else if (ext == ".obj") {
    ok = loadObj(path, outMesh, errOut);
  } else if (ext == ".blend") {
    ok = loadBlendFile(path, outMesh, errOut);
  } else {
    errOut = "Unsupported mesh extension (expected .blend, .glb, .gltf, or .obj): " + ext;
    return false;
  }
  if (!ok) return false;
  normalizeImportedMesh(outMesh, targetExtent);
  return true;
}

void smoothImportedMesh(ImportedMesh& mesh, int iterations) {
  size_t vCount = mesh.positions.size() / 3;
  if (vCount < 3 || mesh.indices.size() < 3 || iterations <= 0) return;

  // Weld duplicate vertices at seams using quantized coordinates so smoothing never tears UV splits.
  struct QKey {
    int64_t x, y, z;
    bool operator<(const QKey& o) const {
      if (x != o.x) return x < o.x;
      if (y != o.y) return y < o.y;
      return z < o.z;
    }
  };
  std::map<QKey, uint32_t> qMap;
  std::vector<uint32_t> vertToCanon(vCount);
  std::vector<Vec3> canonPos;
  canonPos.reserve(vCount);

  for (size_t i = 0; i < vCount; i++) {
    Vec3 p{mesh.positions[i * 3 + 0], mesh.positions[i * 3 + 1], mesh.positions[i * 3 + 2]};
    QKey k{
      (int64_t)std::llround(p.x * 10000.0f),
      (int64_t)std::llround(p.y * 10000.0f),
      (int64_t)std::llround(p.z * 10000.0f)
    };
    auto it = qMap.find(k);
    if (it == qMap.end()) {
      uint32_t cid = (uint32_t)canonPos.size();
      qMap[k] = cid;
      canonPos.push_back(p);
      vertToCanon[i] = cid;
    } else {
      vertToCanon[i] = it->second;
    }
  }

  size_t cCount = canonPos.size();
  std::vector<std::vector<uint32_t>> adj(cCount);
  auto addEdge = [&](uint32_t a, uint32_t b) {
    if (a == b || a >= cCount || b >= cCount) return;
    adj[a].push_back(b);
    adj[b].push_back(a);
  };
  for (size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
    uint32_t i0 = mesh.indices[t + 0], i1 = mesh.indices[t + 1], i2 = mesh.indices[t + 2];
    if (i0 >= vCount || i1 >= vCount || i2 >= vCount) continue;
    uint32_t c0 = vertToCanon[i0], c1 = vertToCanon[i1], c2 = vertToCanon[i2];
    addEdge(c0, c1);
    addEdge(c1, c2);
    addEdge(c2, c0);
  }
  for (auto& nbrs : adj) {
    std::sort(nbrs.begin(), nbrs.end());
    nbrs.erase(std::unique(nbrs.begin(), nbrs.end()), nbrs.end());
  }

  std::vector<Vec3> nextPos(cCount);
  auto laplaceStep = [&](float weight) {
    for (size_t i = 0; i < cCount; i++) {
      const auto& nbrs = adj[i];
      if (nbrs.empty()) {
        nextPos[i] = canonPos[i];
        continue;
      }
      Vec3 avg{0, 0, 0};
      for (uint32_t nb : nbrs) avg = avg + canonPos[nb];
      avg = avg * (1.0f / (float)nbrs.size());
      nextPos[i] = canonPos[i] + (avg - canonPos[i]) * weight;
    }
    canonPos.swap(nextPos);
  };

  for (int it = 0; it < iterations; it++) {
    laplaceStep(0.50f);
    laplaceStep(-0.53f);
  }

  float minX = 1e30f, minY = 1e30f, minZ = 1e30f;
  float maxX = -1e30f, maxY = -1e30f, maxZ = -1e30f;
  for (size_t i = 0; i < vCount; i++) {
    Vec3 p = canonPos[vertToCanon[i]];
    mesh.positions[i * 3 + 0] = p.x;
    mesh.positions[i * 3 + 1] = p.y;
    mesh.positions[i * 3 + 2] = p.z;
    minX = std::min(minX, p.x); maxX = std::max(maxX, p.x);
    minY = std::min(minY, p.y); maxY = std::max(maxY, p.y);
    minZ = std::min(minZ, p.z); maxZ = std::max(maxZ, p.z);
  }
  mesh.aabbMin = {minX, minY, minZ};
  mesh.aabbMax = {maxX, maxY, maxZ};
  computeSmoothNormalsIfNeeded(mesh, true);
  mesh.gpuDirty = true;
}
