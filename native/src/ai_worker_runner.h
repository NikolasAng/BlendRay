#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <thread>

struct AiWorkerEnv {
  bool workerFound = false;
  bool venvPythonFound = false;
  bool systemPythonFallback = false;
  bool depsReady = false;
  bool cudaAvailable = false;
  bool weightsFound = false;
  std::string workerDir;
  std::string workerPyPath;
  std::string pythonExePath;
  std::string missingDepsNote;
  std::string weightsNote;
};

class AiWorkerRunner {
public:
  AiWorkerRunner() = default;
  ~AiWorkerRunner() { shutdown(); }

  void detectEnvironment(const std::string& exeDir);
  const AiWorkerEnv& env() const { return m_env; }

  bool isRunning() const { return m_running.load(std::memory_order_relaxed); }
  double elapsedSec() const;
  std::string statusText() const;
  std::string lastError() const;

  bool startGeneration(const std::string& imagePath,
                       const std::string& outGlbPath,
                       bool useCuda,
                       bool removeBg,
                       int mcResolution = 256);
  void cancel();
  void shutdown();

  // Returns true exactly once when a background job finishes (either success or error).
  bool pollCompletion(std::string& outGlbPath, std::string& outErr);

private:
  AiWorkerEnv m_env;
  std::thread m_thread;
  mutable std::mutex m_mtx;
  std::atomic<bool> m_running{false};
  std::atomic<bool> m_cancelRequested{false};
  void* m_childProc = nullptr;
  long long m_startMs = 0;

  std::string m_status = "Idle";
  std::string m_lastError;
  std::string m_completedGlb;
  bool m_finishedPending = false;
  bool m_finishedOk = false;
};
