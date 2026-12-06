#pragma once
#include "scene.h"

struct SchematicDef {
  const char* name;
  int catIdx;
};

static constexpr int SCHEMATIC_CAT_COUNT = 10;
static constexpr int SCHEMATIC_COUNT = 100;

extern const char* SCHEMATIC_CATEGORIES[SCHEMATIC_CAT_COUNT];
extern const SchematicDef SCHEMATICS[SCHEMATIC_COUNT];

// Spawns a ready-to-edit grouped object schematic (0..99) into the current scene at `origin`.
void spawnSchematic(SceneState& state, int idx, Vec3 origin = {0.0f, 0.0f, 0.0f});
