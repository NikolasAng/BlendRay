#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <thread>

struct AiWorkerEnv {
  bool workerFound = false;
  bool setupScriptFound = false;
  bool hunyuanSetupFound = false;
  bool venvPythonFound = false;
  bool systemPythonFallback = false;
  bool depsReady = false;
  bool cudaAvailable = false;
  bool hunyuanReady = false;
  bool bakeReady = false;
  bool weightsFound = false;
  std::string workerDir;
  std::string workerPyPath;
  std::string setupScriptPath;
  std::string hunyuanSetupPath;
  std::string pythonExePath;
  std::string missingDepsNote;
  std::string weightsNote;
};

struct AiGenOptions {
  std::string backend = "triposr"; // "triposr", "hunyuan3d", "cloud_tripo", "cloud_fal"
  bool useCuda = false;
  bool removeBg = true;
  int mcResolution = 256;
  int smoothIters = 10;
  float smoothStrength = 0.65f;
  bool bakeTexture = false;
  int texResolution = 1024;
  std::string apiKey;
};

class AiWorkerRunner {
public:
  AiWorkerRunner() = default;
  ~AiWorkerRunner() { shutdown(); }

  void detectEnvironment(const std::string& exeDir);
  const AiWorkerEnv& env() const { return m_env; }

  bool isRunning() const { return m_running.load(std::memory_order_relaxed); }
  bool isSetupRunning() const { return m_runningSetup.load(std::memory_order_relaxed); }
  double elapsedSec() const;
  std::string statusText() const;
  std::string lastError() const;

  bool startGeneration(const std::string& imagePath,
                       const std::string& outGlbPath,
                       const AiGenOptions& opts);
  bool startSetup(bool useCuda);
  bool startHunyuanSetup();
  bool hasCloudEnvKey(const std::string& backend) const;
  void cancel();
  void shutdown();

  // Returns true exactly once when a background job finishes (either success or error).
  bool pollCompletion(std::string& outGlbPath, std::string& outErr, bool* outWasSetup = nullptr);

private:
  bool launchAsyncCommand(const std::string& cmd,
                          const std::string& workDir,
                          const std::string& initialStatus,
                          bool isSetup,
                          const std::string& expectedOutFile,
                          const std::string& envVarName = "",
                          const std::string& envVarValue = "");

  AiWorkerEnv m_env;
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
  std::string m_completedGlb;
  bool m_finishedPending = false;
  bool m_finishedOk = false;
  bool m_lastWasSetup = false;
};
