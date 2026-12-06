#pragma once
#include "scene.h"
#include "textures.h"
#include <string>
#include <vector>

static constexpr int PROJECT_SCHEMA_VERSION = 1;

// Serializes SceneState + TextureBank sources to a deterministic, versioned .blendray JSON string.
std::string serializeProjectJson(const SceneState& state, const TextureBank& texBank, const std::string& projectDir = "");

// Writes .blendray atomically via temp file + MoveFileExA.
bool saveProjectFile(const std::string& path, const SceneState& state, const TextureBank& texBank, std::string& errOut);

// Loads .blendray (running schema migration hook if needed), restores SceneState, and rebuilds EDT/texture slots.
bool loadProjectFile(const std::string& path, SceneState& state, TextureBank& texBank, std::string& errOut);

// Recent files persistence (<exeDir>/recent_files.txt, max 8 entries).
std::vector<std::string> loadRecentFiles(const std::string& cfgPath);
void pushRecentFile(const std::string& cfgPath, const std::string& projectPath, std::vector<std::string>& list);
