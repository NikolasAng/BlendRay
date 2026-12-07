#include "ai_worker_runner.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <chrono>
#include <cstdlib>
#include <filesystem>

namespace fs = std::filesystem;

namespace {

long long steadyNowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
    std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::string quoteArg(const std::string& s) {
  std::string o = "\"";
  for (char c : s) {
    if (c == '"') o += "\\\"";
    else o.push_back(c);
  }
  o.push_back('"');
  return o;
}

bool hasCachedTripoSrWeights(const std::string& workerDir, std::string& noteOut) {
  fs::path localCkpt = fs::path(workerDir) / "weights" / "model.ckpt";
  if (fs::exists(localCkpt)) {
    noteOut = "Local weights found.";
    return true;
  }
  const char* up = std::getenv("USERPROFILE");
  if (up) {
    fs::path hfDir = fs::path(up) / ".cache" / "huggingface" / "hub" / "models--stabilityai--TripoSR";
    std::error_code ec;
    if (fs::exists(hfDir, ec) && fs::is_directory(hfDir, ec)) {
      for (auto it = fs::recursive_directory_iterator(hfDir, ec); it != fs::recursive_directory_iterator(); ++it) {
        if (it->is_regular_file(ec) && it->path().filename() == "model.ckpt") {
          noteOut = "Cached HuggingFace weights found.";
          return true;
        }
      }
      noteOut = "HuggingFace repo dir exists (model.ckpt downloads on first run).";
      return true;
    }
  }
  noteOut = "Weights not cached yet (first run fetches stabilityai/TripoSR).";
  return false;
}

bool runWorkerCheckProbe(const std::string& pythonExe,
                         const std::string& workerPy,
                         const std::string& workDir,
                         std::string& stdoutOut) {
  SECURITY_ATTRIBUTES sa{};
  sa.nLength = sizeof(sa);
  sa.bInheritHandle = TRUE;

  HANDLE outRead = nullptr, outWrite = nullptr;
  if (!CreatePipe(&outRead, &outWrite, &sa, 0)) return false;
  SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);

  STARTUPINFOA si{};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
  si.wShowWindow = SW_HIDE;
  si.hStdOutput = outWrite;
  si.hStdError = outWrite;
  si.hStdInput = nullptr;

  PROCESS_INFORMATION pi{};
  std::string cmd = quoteArg(pythonExe) + " " + quoteArg(workerPy) + " --check";
  BOOL ok = CreateProcessA(
    nullptr, cmd.data(), nullptr, nullptr, TRUE,
    CREATE_NO_WINDOW, nullptr, workDir.c_str(), &si, &pi
  );
  CloseHandle(outWrite);
  if (!ok) {
    CloseHandle(outRead);
    return false;
  }

  stdoutOut.clear();
  long long deadline = steadyNowMs() + 5000;
  bool exited = false;
  while (true) {
    DWORD avail = 0;
    while (PeekNamedPipe(outRead, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
      char buf[512];
      DWORD got = 0;
      if (ReadFile(outRead, buf, std::min<DWORD>(avail, sizeof(buf) - 1), &got, nullptr) && got > 0) {
        stdoutOut.append(buf, buf + got);
      } else {
        break;
      }
    }
    DWORD w = WaitForSingleObject(pi.hProcess, 25);
    if (w == WAIT_OBJECT_0) { exited = true; break; }
    if (steadyNowMs() >= deadline) {
      TerminateProcess(pi.hProcess, 1);
      break;
    }
  }
  DWORD avail = 0;
  while (PeekNamedPipe(outRead, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
    char buf[512];
    DWORD got = 0;
    if (ReadFile(outRead, buf, std::min<DWORD>(avail, sizeof(buf) - 1), &got, nullptr) && got > 0) {
      stdoutOut.append(buf, buf + got);
    } else {
      break;
    }
  }
  CloseHandle(outRead);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return exited;
}

} // namespace

void AiWorkerRunner::detectEnvironment(const std::string& exeDir) {
  AiWorkerEnv e;
  std::vector<fs::path> candidates;
  if (!exeDir.empty()) {
    fs::path p(exeDir);
    candidates.push_back(p / "plugins" / "ai_worker");
    candidates.push_back(p.parent_path() / "plugins" / "ai_worker");
    candidates.push_back(p.parent_path().parent_path() / "plugins" / "ai_worker");
    candidates.push_back(p.parent_path().parent_path().parent_path() / "plugins" / "ai_worker");
  }
  std::error_code ec;
  candidates.push_back(fs::current_path(ec) / "plugins" / "ai_worker");

  for (const auto& dir : candidates) {
    fs::path pyScript = dir / "worker.py";
    if (fs::exists(pyScript, ec)) {
      e.workerFound = true;
      e.workerDir = fs::weakly_canonical(dir, ec).string();
      e.workerPyPath = fs::weakly_canonical(pyScript, ec).string();
      break;
    }
  }

  if (e.workerFound) {
    fs::path setupPs1 = fs::path(e.workerDir) / "setup_venv.ps1";
    if (fs::exists(setupPs1, ec)) {
      e.setupScriptFound = true;
      e.setupScriptPath = fs::weakly_canonical(setupPs1, ec).string();
    }
    fs::path hyPs1 = fs::path(e.workerDir) / "setup_hunyuan.ps1";
    if (fs::exists(hyPs1, ec)) {
      e.hunyuanSetupFound = true;
      e.hunyuanSetupPath = fs::weakly_canonical(hyPs1, ec).string();
    }
    fs::path venvPy = fs::path(e.workerDir) / ".venv" / "Scripts" / "python.exe";
    if (fs::exists(venvPy, ec)) {
      e.venvPythonFound = true;
      e.pythonExePath = venvPy.string();
    } else {
      char buf[MAX_PATH] = {};
      if (SearchPathA(nullptr, "python.exe", nullptr, MAX_PATH, buf, nullptr) > 0) {
        e.systemPythonFallback = true;
        e.pythonExePath = buf;
      }
    }

    if (!e.pythonExePath.empty()) {
      std::string probeOut;
      if (runWorkerCheckProbe(e.pythonExePath, e.workerPyPath, e.workerDir, probeOut)) {
        e.hunyuanReady = (probeOut.find("hy3d=1") != std::string::npos);
        e.bakeReady = (probeOut.find("bake=1") != std::string::npos);
        if (probeOut.find("CHECK:OK:cuda=1") != std::string::npos) {
          e.depsReady = true;
          e.cudaAvailable = true;
        } else if (probeOut.find("CHECK:OK:cuda=0") != std::string::npos) {
          e.depsReady = true;
          e.cudaAvailable = false;
        } else if (size_t pos = probeOut.find("CHECK:MISSING:"); pos != std::string::npos) {
          size_t start = pos + 14;
          size_t eol = probeOut.find_first_of("\r\n:", start);
          std::string miss = probeOut.substr(start, eol == std::string::npos ? std::string::npos : eol - start);
          e.depsReady = false;
          e.missingDepsNote = "Missing packages: " + miss;
        } else {
          e.depsReady = false;
          e.missingDepsNote = "Worker dependency check failed.";
        }
      } else {
        e.depsReady = false;
        e.missingDepsNote = "Worker dependency check timed out or failed.";
      }
    } else {
      e.missingDepsNote = "Python interpreter not found.";
    }

    e.weightsFound = hasCachedTripoSrWeights(e.workerDir, e.weightsNote);
  } else {
    e.missingDepsNote = "plugins/ai_worker/worker.py not found.";
  }
  m_env = std::move(e);
}

double AiWorkerRunner::elapsedSec() const {
  if (!m_running.load(std::memory_order_relaxed) || m_startMs <= 0) return 0.0;
  return std::max(0.0, (double)(steadyNowMs() - m_startMs) / 1000.0);
}

std::string AiWorkerRunner::statusText() const {
  std::lock_guard<std::mutex> lk(m_mtx);
  return m_status;
}

std::string AiWorkerRunner::lastError() const {
  std::lock_guard<std::mutex> lk(m_mtx);
  return m_lastError;
}

bool AiWorkerRunner::launchAsyncCommand(const std::string& cmd,
                                        const std::string& workDir,
                                        const std::string& initialStatus,
                                        bool isSetup,
                                        const std::string& expectedOutFile,
                                        const std::string& envVarName,
                                        const std::string& envVarValue) {
  if (m_running.load()) return false;
  if (m_thread.joinable()) m_thread.join();

  m_cancelRequested.store(false);
  m_running.store(true);
  m_runningSetup.store(isSetup);
  m_startMs = steadyNowMs();
  {
    std::lock_guard<std::mutex> lk(m_mtx);
    m_status = initialStatus;
    m_lastError.clear();
    m_completedGlb.clear();
    m_finishedPending = false;
    m_finishedOk = false;
    m_lastWasSetup = isSetup;
  }

  m_thread = std::thread([this, cmd, workDir, isSetup, expectedOutFile, envVarName, envVarValue]() {
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE outRead = nullptr, outWrite = nullptr;
    HANDLE errRead = nullptr, errWrite = nullptr;
    if (!CreatePipe(&outRead, &outWrite, &sa, 0) || !CreatePipe(&errRead, &errWrite, &sa, 0)) {
      if (outRead) CloseHandle(outRead);
      if (outWrite) CloseHandle(outWrite);
      if (errRead) CloseHandle(errRead);
      if (errWrite) CloseHandle(errWrite);
      std::lock_guard<std::mutex> lk(m_mtx);
      m_lastError = "Failed to create process pipes.";
      m_status = "Failed";
      m_finishedOk = false;
      m_finishedPending = true;
      m_runningSetup.store(false);
      m_running.store(false);
      return;
    }
    SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(errRead, HANDLE_FLAG_INHERIT, 0);

    HANDLE job = CreateJobObjectA(nullptr, nullptr);
    if (job) {
      JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli{};
      jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
      SetInformationJobObject(job, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));
    }

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = outWrite;
    si.hStdError = errWrite;
    si.hStdInput = nullptr;

    PROCESS_INFORMATION pi{};
    std::string mutableCmd = cmd;
    BOOL ok = FALSE;
    {
      static std::mutex envMtx;
      std::lock_guard<std::mutex> elk(envMtx);
      if (!envVarName.empty() && !envVarValue.empty()) {
        SetEnvironmentVariableA(envVarName.c_str(), envVarValue.c_str());
      }
      ok = CreateProcessA(
        nullptr, mutableCmd.data(), nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, workDir.c_str(), &si, &pi
      );
      if (!envVarName.empty() && !envVarValue.empty()) {
        SetEnvironmentVariableA(envVarName.c_str(), nullptr);
      }
    }
    CloseHandle(outWrite);
    CloseHandle(errWrite);

    if (!ok) {
      if (job) CloseHandle(job);
      CloseHandle(outRead);
      CloseHandle(errRead);
      std::lock_guard<std::mutex> lk(m_mtx);
      m_lastError = isSetup ? "Failed to launch PowerShell setup process." : "Failed to launch Python worker process.";
      m_status = "Failed";
      m_finishedOk = false;
      m_finishedPending = true;
      m_runningSetup.store(false);
      m_running.store(false);
      return;
    }

    if (job) AssignProcessToJobObject(job, pi.hProcess);
    ResumeThread(pi.hThread);

    {
      std::lock_guard<std::mutex> lk(m_mtx);
      m_childProc = pi.hProcess;
      m_jobObj = job;
    }

    std::string outAcc, errAcc;
    auto drainPipe = [](HANDLE h, std::string& dst) {
      DWORD avail = 0;
      while (PeekNamedPipe(h, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
        char buf[1024];
        DWORD got = 0;
        if (ReadFile(h, buf, std::min<DWORD>(avail, sizeof(buf) - 1), &got, nullptr) && got > 0) {
          dst.append(buf, buf + got);
        } else {
          break;
        }
      }
    };

    while (true) {
      drainPipe(outRead, outAcc);
      drainPipe(errRead, errAcc);

      size_t stPos = outAcc.rfind("STAGE:");
      if (stPos != std::string::npos) {
        size_t eol = outAcc.find_first_of("\r\n", stPos);
        std::string stage = outAcc.substr(stPos + 6, eol == std::string::npos ? std::string::npos : eol - (stPos + 6));
        std::lock_guard<std::mutex> lk(m_mtx);
        if (stage == "preprocessing") m_status = "Preprocessing image...";
        else if (stage == "loading_model") m_status = "Loading AI model...";
        else if (stage == "generating") m_status = "Generating 3D geometry...";
        else if (stage == "smoothing") m_status = "Smoothing surface...";
        else if (stage == "baking") m_status = "Baking UV texture...";
        else if (stage == "exporting") m_status = "Exporting GLB...";
        else if (stage == "venv") m_status = "Creating Python .venv (1/5)...";
        else if (stage == "pytorch") m_status = "Installing PyTorch (2/5)...";
        else if (stage == "deps") m_status = "Installing worker packages (3/5)...";
        else if (stage == "triposr") m_status = "Cloning AI model repo...";
        else if (stage == "verify") m_status = "Verifying AI worker...";
      }

      if (m_cancelRequested.load()) {
        if (job) TerminateJobObject(job, 130);
        TerminateProcess(pi.hProcess, 130);
        break;
      }
      DWORD waitRes = WaitForSingleObject(pi.hProcess, 50);
      if (waitRes == WAIT_OBJECT_0) break;
    }

    drainPipe(outRead, outAcc);
    drainPipe(errRead, errAcc);

    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);

    {
      std::lock_guard<std::mutex> lk(m_mtx);
      m_childProc = nullptr;
      m_jobObj = nullptr;
    }
    if (job) CloseHandle(job);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(outRead);
    CloseHandle(errRead);

    std::lock_guard<std::mutex> lk(m_mtx);
    if (m_cancelRequested.load()) {
      m_status = "Cancelled";
      m_lastError = isSetup ? "Setup cancelled by user." : "Generation cancelled by user.";
      m_finishedOk = false;
    } else if (exitCode == 0 && (isSetup || (!expectedOutFile.empty() && fs::exists(expectedOutFile)))) {
      m_status = isSetup ? "Setup Complete" : "Complete";
      m_completedGlb = isSetup ? "" : expectedOutFile;
      m_finishedOk = true;
    } else {
      auto extractErr = [](std::string src) {
        while (!src.empty() && (src.back() == '\r' || src.back() == '\n' || src.back() == ' ')) src.pop_back();
        size_t errPos = src.rfind("ERROR:");
        if (errPos != std::string::npos) src = src.substr(errPos);
        else if (src.size() > 260) src = src.substr(src.size() - 260);
        if (src.size() > 280) {
          src.resize(277);
          src += "...";
        }
        return src;
      };
      std::string msg = extractErr(errAcc);
      if (msg.empty() && isSetup) msg = extractErr(outAcc);
      m_lastError = msg.empty()
        ? ((isSetup ? "Setup exited with code " : "Worker exited with code ") + std::to_string(exitCode))
        : msg;
      m_status = "Failed";
      m_finishedOk = false;
    }
    m_finishedPending = true;
    m_runningSetup.store(false);
    m_running.store(false);
  });

  return true;
}

bool AiWorkerRunner::hasCloudEnvKey(const std::string& backend) const {
  const char* var = (backend == "cloud_tripo") ? "TRIPO_API_KEY" : (backend == "cloud_fal" ? "FAL_KEY" : "");
  if (!var[0]) return false;
  const char* val = std::getenv(var);
  return (val && val[0] != '\0');
}

bool AiWorkerRunner::startGeneration(const std::string& imagePath,
                                     const std::string& outGlbPath,
                                     const AiGenOptions& opts) {
  if (m_running.load()) return false;
  if (!m_env.workerFound || m_env.pythonExePath.empty()) {
    std::lock_guard<std::mutex> lk(m_mtx);
    m_lastError = "Python interpreter or plugins/ai_worker/worker.py not found.";
    return false;
  }
  bool isCloud = (opts.backend == "cloud_tripo" || opts.backend == "cloud_fal");
  bool isHunyuan = (opts.backend == "hunyuan3d");
  if (!isCloud && !isHunyuan && !m_env.depsReady) {
    std::lock_guard<std::mutex> lk(m_mtx);
    m_lastError = "TripoSR environment incomplete (" +
                  (m_env.missingDepsNote.empty() ? "run Install AI Worker (One-Time)" : m_env.missingDepsNote) + ").";
    return false;
  }
  if (isHunyuan && !m_env.hunyuanReady) {
    std::lock_guard<std::mutex> lk(m_mtx);
    m_lastError = "Hunyuan3D add-on not installed. Click 'Install Hunyuan3D Add-on'.";
    return false;
  }

  char smBuf[32];
  std::snprintf(smBuf, sizeof(smBuf), "%.2f", std::clamp(opts.smoothStrength, 0.0f, 1.0f));
  std::string cmd = quoteArg(m_env.pythonExePath) + " " + quoteArg(m_env.workerPyPath) +
                    " --backend " + opts.backend +
                    " --image " + quoteArg(imagePath) +
                    " --out " + quoteArg(outGlbPath) +
                    " --device " + (opts.useCuda ? "cuda" : "cpu") +
                    " --mc-resolution " + std::to_string(opts.mcResolution) +
                    " --smooth-iters " + std::to_string(opts.smoothIters) +
                    " --smooth " + smBuf;
  if (!opts.removeBg) cmd += " --no-remove-bg";
  if (opts.bakeTexture) {
    cmd += " --bake-texture --tex-resolution " + std::to_string(opts.texResolution);
  }
  std::string initMsg = isCloud ? "Uploading image to cloud 3D API..." : "Starting AI worker...";
  std::string envName = (!opts.apiKey.empty()) ? "RAYFIELD_AI_API_KEY" : "";
  return launchAsyncCommand(cmd, m_env.workerDir, initMsg, false, outGlbPath, envName, opts.apiKey);
}

bool AiWorkerRunner::startSetup(bool useCuda) {
  if (m_running.load()) return false;
  if (!m_env.workerFound || !m_env.setupScriptFound) {
    std::lock_guard<std::mutex> lk(m_mtx);
    m_lastError = "Setup script not found at plugins/ai_worker/setup_venv.ps1.";
    return false;
  }
  std::string cmd = "powershell.exe -NoProfile -ExecutionPolicy Bypass -File " + quoteArg(m_env.setupScriptPath);
  if (!useCuda) cmd += " -CpuOnly";
  return launchAsyncCommand(cmd, m_env.workerDir, "Starting AI worker setup...", true, "");
}

bool AiWorkerRunner::startHunyuanSetup() {
  if (m_running.load()) return false;
  if (!m_env.workerFound || !m_env.hunyuanSetupFound) {
    std::lock_guard<std::mutex> lk(m_mtx);
    m_lastError = "Hunyuan3D setup script not found at plugins/ai_worker/setup_hunyuan.ps1.";
    return false;
  }
  std::string cmd = "powershell.exe -NoProfile -ExecutionPolicy Bypass -File " + quoteArg(m_env.hunyuanSetupPath);
  return launchAsyncCommand(cmd, m_env.workerDir, "Installing Hunyuan3D-2 add-on...", true, "");
}

void AiWorkerRunner::cancel() {
  m_cancelRequested.store(true);
  std::lock_guard<std::mutex> lk(m_mtx);
  if (m_jobObj) {
    TerminateJobObject(reinterpret_cast<HANDLE>(m_jobObj), 130);
  }
  if (m_childProc) {
    TerminateProcess(reinterpret_cast<HANDLE>(m_childProc), 130);
  }
}

void AiWorkerRunner::shutdown() {
  cancel();
  if (m_thread.joinable()) m_thread.join();
}

bool AiWorkerRunner::pollCompletion(std::string& outGlbPath, std::string& outErr, bool* outWasSetup) {
  if (m_running.load()) return false;
  std::lock_guard<std::mutex> lk(m_mtx);
  if (!m_finishedPending) return false;
  m_finishedPending = false;
  if (outWasSetup) *outWasSetup = m_lastWasSetup;
  if (m_finishedOk) {
    outGlbPath = m_completedGlb;
    outErr.clear();
  } else {
    outGlbPath.clear();
    outErr = m_lastError;
  }
  return true;
}
