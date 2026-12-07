#pragma once
#include "scene.h"
#include <string>

// Instant offline prompt-to-SDF composer (0 MB model, <5 ms).
// Matches built-in fantasy archetypes + all 100 schematics, applies parsed color/material/glow/
// proportion/feature modifiers, or refines the currently selected group when refineSelected is true.
bool composeSdfFromPrompt(const std::string& prompt,
                          SceneState& state,
                          bool refineSelected,
                          std::string& outGroupName,
                          int& outShapeCount,
                          std::string& errOut);

// Exports all 100 Object Schematics + fantasy archetypes as (prompt -> BlendRay JSON) JSONL records
// for LoRA fine-tuning a small custom BlendRay SDF model (e.g. blendray-sdf-1.5b.gguf).
bool exportSchematicsDatasetJsonl(const std::string& outPath, int& outCount, std::string& errOut);
