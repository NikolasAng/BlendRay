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
  bool ggufReady = false;
  bool llmSetupFound = false;
  std::string scriptDir;
  std::string scriptPath;
  std::string pythonExePath;
  std::string ggufModelName;
  std::string ggufModelPath;
  std::string llmSetupPath;
  std::vector<std::string> models;
  std::string statusNote;
  std::string ggufNote;
};

class SdfAiRunner {
public:
  SdfAiRunner() = default;
  ~SdfAiRunner() { shutdown(); }

  void detectEnvironment(const std::string& exeDir, const std::string& ollamaUrl);
  const SdfOllamaEnv& env() const { return m_env; }

  bool isRunning() const { return m_running.load(std::memory_order_relaxed); }
  bool isSetupRunning() const { return m_runningSetup.load(std::memory_order_relaxed); }
  double elapsedSec() const;
  std::string statusText() const;
  std::string lastError() const;

  bool startGeneration(const std::string& engine, // "gguf" or "ollama"
                       const std::string& ollamaUrl,
                       const std::string& modelName,
                       const std::string& prompt,
                       const std::string& imagePath,
                       const std::string& refineJsonPath,
                       const std::string& outJsonPath);
  bool startLocalLlmSetup();
  void cancel();
  void shutdown();

  bool pollCompletion(std::string& outJsonPath, std::string& outErr, bool* outWasSetup = nullptr);

private:
  bool launchAsync(const std::string& cmd,
                   const std::string& workDir,
                   const std::string& initialStatus,
                   bool isSetup,
                   const std::string& expectedOutFile);

  SdfOllamaEnv m_env;
  std::thread m_thread;
  mutable std::mutex m_mtx;
  std::atomic<bool> m_running{false};
  std::atomic<bool> m_runningSetup{false};
  std::atomic<bool> m_cancelRequested{false};
  void* m_childProc = nullptr;
  void* m_jobObj = nullptr;
  long long m_startMs = 0;

  std::string m_status = "Idle";
  std::string m_lastError;
  std::string m_completedJson;
  bool m_finishedPending = false;
  bool m_finishedOk = false;
  bool m_lastWasSetup = false;
};

// Parses validated JSON string and spawns a native SHAPE_GROUP (or replaces selected group's children).
bool importGeneratedSdfJsonString(const std::string& jsonText,
                                  SceneState& state,
                                  bool replaceSelectedGroup,
                                  std::string& outGroupName,
                                  int& outShapeCount,
                                  std::string& errOut,
                                  Vec3 origin = {0.0f, 0.0f, 0.0f});

// Parses validated JSON file from sdf_generator.py and spawns a native SHAPE_GROUP (or replaces selected group's children).
bool importGeneratedSdfJson(const std::string& jsonPath,
                            SceneState& state,
                            bool replaceSelectedGroup,
                            std::string& outGroupName,
                            int& outShapeCount,
                            std::string& errOut,
                            Vec3 origin = {0.0f, 0.0f, 0.0f});

// Serializes the currently selected SHAPE_GROUP (and children) or shape to JSON for iterative refinement.
bool exportSelectedGroupToSdfJson(const SceneState& state,
                                  const std::string& outPath,
                                  std::string& errOut);

// Appends the currently selected SHAPE_GROUP (and children) as a training line to datasetJsonlPath.
bool appendSelectedGroupToDatasetJsonl(const SceneState& state,
                                       const std::string& promptText,
                                       const std::string& datasetJsonlPath,
                                       std::string& outGroupName,
                                       std::string& errOut);
