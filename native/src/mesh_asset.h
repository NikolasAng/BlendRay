#pragma once
#include "scene.h"
#include <string>

// Loads .glb, .gltf, or .obj into outMesh, auto-normalizes geometry to fit viewport
// (horizontally centered at (0, y_min=0, 0), largest AABB extent scaled to targetExtent),
// computes smooth normals if omitted, and populates vertex colors (default white) & optional texture.
bool loadImportedMesh(const std::string& path, ImportedMesh& outMesh, std::string& errOut, float targetExtent = 2.0f);

// Centers horizontally on (0, y_min=0, 0) and uniformly scales largest extent to targetExtent.
void normalizeImportedMesh(ImportedMesh& mesh, float targetExtent = 2.0f);

// Applies seam-safe Taubin volume-preserving smoothing and recomputes smooth vertex normals.
void smoothImportedMesh(ImportedMesh& mesh, int iterations = 12);
