#pragma once
#include "scene.h"
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct SdfOllamaEnv {
  bool scriptFound = false;
  bool pythonFound = false;
  bool ollamaOnline = false;
  std::string scriptDir;
  std::string scriptPath;
  std::string pythonExePath;
  std::vector<std::string> models;
  std::string statusNote;
};

class SdfAiRunner {
public:
  SdfAiRunner() = default;
  ~SdfAiRunner() { shutdown(); }

  void detectEnvironment(const std::string& exeDir, const std::string& ollamaUrl);
  const SdfOllamaEnv& env() const { return m_env; }

  bool isRunning() const { return m_running.load(std::memory_order_relaxed); }
  double elapsedSec() const;
  std::string statusText() const;
  std::string lastError() const;

  bool startGeneration(const std::string& ollamaUrl,
                       const std::string& modelName,
                       const std::string& prompt,
                       const std::string& imagePath,
                       const std::string& refineJsonPath,
                       const std::string& outJsonPath);
  void cancel();
  void shutdown();

  bool pollCompletion(std::string& outJsonPath, std::string& outErr);

private:
  SdfOllamaEnv m_env;
  std::thread m_thread;
  mutable std::mutex m_mtx;
  std::atomic<bool> m_running{false};
  std::atomic<bool> m_cancelRequested{false};
  void* m_childProc = nullptr;
  void* m_jobObj = nullptr;
  long long m_startMs = 0;

  std::string m_status = "Idle";
  std::string m_lastError;
  std::string m_completedJson;
  bool m_finishedPending = false;
  bool m_finishedOk = false;
};

// Parses validated JSON from sdf_generator.py and spawns a native SHAPE_GROUP (or replaces selected group's children).
bool importGeneratedSdfJson(const std::string& jsonPath,
                            SceneState& state,
                            bool replaceSelectedGroup,
                            std::string& outGroupName,
                            int& outShapeCount,
                            std::string& errOut);

// Serializes the currently selected SHAPE_GROUP (and children) or shape to JSON for iterative refinement.
bool exportSelectedGroupToSdfJson(const SceneState& state,
                                  const std::string& outPath,
                                  std::string& errOut);
