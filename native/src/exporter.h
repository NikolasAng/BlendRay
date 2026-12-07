#pragma once
#include "scene.h"
#include <string>
#include <vector>
#include <cstdint>

class TextureBank;

struct PickResult {
  int hitIndex = -1;
  Vec3 point = {0, 0, 0};
  Vec3 normal = {0, 1, 0};
  bool hit = false;
};

struct ExportMaterial {
  std::string name = "BlendRayMat";
  Vec3 col = {0.8f, 0.8f, 0.8f};
  float roughness = 0.45f;
  float metallic = 0.0f;
  float emission = 0.0f;
  Vec3 emissiveCol = {1.0f, 0.67f, 0.27f};
  int decSlot = -1;
  float decTile = 1.0f;
  float decAlpha = 1.0f;
  std::vector<uint8_t> texBytes; // embedded JPG or PNG bytes when textured
  std::string texMime;           // "image/jpeg" or "image/png"
  std::string texExt;            // ".jpg" or ".png"
};

struct MeshData {
  std::vector<float> P;    // x,y,z per vertex
  std::vector<float> Col;  // r,g,b sRGB per vertex
  std::vector<uint32_t> T; // triangle indices
  std::vector<int> triMat; // material index per triangle (size == T.size() / 3)
  std::vector<ExportMaterial> mats;
  int nv = 0;
};

PickResult pickRayCpu(const std::vector<Shape>& ops, const Vec3& ro, const Vec3& rd, int excludeId = -1, bool includeReplaceOps = true);
MeshData buildMeshMultiThreaded(const std::vector<Shape>& ops, int res, const TextureBank* texBank = nullptr);
bool exportObjFile(const MeshData& m, const std::string& path);
bool exportStlFile(const MeshData& m, const std::string& path);
bool exportGlbFile(const MeshData& m, const std::string& path);
std::string openSaveDialog(const char* filter, const char* defaultExt, const char* defaultName);
std::string openLoadDialog(const char* filter);
