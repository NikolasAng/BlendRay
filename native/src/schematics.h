#pragma once
#include "scene.h"
#include <string>

struct SchematicDef {
  const char* name;
  int catIdx;
};

struct ExternalSchematic {
  std::string name;
  int catIdx = 0;
  std::string prompt;
  std::string outputJson;
};

static constexpr int SCHEMATIC_CAT_COUNT = 10;
static constexpr int SCHEMATIC_COUNT = 100;

extern const char* SCHEMATIC_CATEGORIES[SCHEMATIC_CAT_COUNT];
extern const SchematicDef SCHEMATICS[SCHEMATIC_COUNT];

// Loads extended schematics database from plugins/ai_worker/schematics_db.jsonl.
int loadExternalSchematicsDb(const std::string& exeDir);
int totalSchematicCount();
const char* schematicName(int idx);
int schematicCatIdx(int idx);
const ExternalSchematic* getExternalSchematic(int idx);

// Spawns a ready-to-edit grouped object schematic (0..totalSchematicCount()-1) into the current scene at `origin`.
void spawnSchematic(SceneState& state, int idx, Vec3 origin = {0.0f, 0.0f, 0.0f});
