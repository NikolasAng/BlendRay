#pragma once
#include "scene.h"
#include <string>
#include <vector>

struct PickResult {
  int hitIndex = -1;
  Vec3 point = {0, 0, 0};
  Vec3 normal = {0, 1, 0};
  bool hit = false;
};

struct MeshData {
  std::vector<float> P;    // x,y,z per vertex
  std::vector<float> Col;  // r,g,b sRGB per vertex
  std::vector<uint32_t> T; // triangle indices
  int nv = 0;
};

PickResult pickRayCpu(const std::vector<Shape>& ops, const Vec3& ro, const Vec3& rd, int excludeId = -1, bool includeReplaceOps = true);
MeshData buildMeshMultiThreaded(const std::vector<Shape>& ops, int res);
bool exportObjFile(const MeshData& m, const std::string& path);
bool exportStlFile(const MeshData& m, const std::string& path);
bool exportGlbFile(const MeshData& m, const std::string& path);
std::string openSaveDialog(const char* filter, const char* defaultExt, const char* defaultName);
std::string openLoadDialog(const char* filter);
