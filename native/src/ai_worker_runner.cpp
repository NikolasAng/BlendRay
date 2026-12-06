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
        if (probeOut.find("CHECK:OK:cuda=1") != std::string::npos) {
          e.depsReady = true;
          e.cudaAvailable = true;
        } else if (probeOut.find("CHECK:OK:cuda=0") != std::string::npos) {
          e.depsReady = true;
          e.cudaAvailable = false;
        } else if (size_t pos = probeOut.find("CHECK:MISSING:"); pos != std::string::npos) {
          size_t start = pos + 14;
          size_t eol = probeOut.find_first_of("\r\n", start);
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

bool AiWorkerRunner::startGeneration(const std::string& imagePath,
                                     const std::string& outGlbPath,
                                     bool useCuda,
                                     bool removeBg,
                                     int mcResolution) {
  if (m_running.load()) return false;
  if (!m_env.workerFound || m_env.pythonExePath.empty() || !m_env.depsReady) {
    std::lock_guard<std::mutex> lk(m_mtx);
    m_lastError = "TripoSR environment incomplete (" +
                  (m_env.missingDepsNote.empty() ? "run plugins/ai_worker/setup_venv.ps1" : m_env.missingDepsNote) +
                  "). See plugins/ai_worker/README.md.";
    return false;
  }
  if (m_thread.joinable()) m_thread.join();

  m_cancelRequested.store(false);
  m_running.store(true);
  m_startMs = steadyNowMs();
  {
    std::lock_guard<std::mutex> lk(m_mtx);
    m_status = "Starting TripoSR worker...";
    m_lastError.clear();
    m_completedGlb.clear();
    m_finishedPending = false;
    m_finishedOk = false;
  }

  std::string cmd = quoteArg(m_env.pythonExePath) + " " + quoteArg(m_env.workerPyPath) +
                    " --image " + quoteArg(imagePath) +
                    " --out " + quoteArg(outGlbPath) +
                    " --device " + (useCuda ? "cuda" : "cpu") +
                    " --mc-resolution " + std::to_string(mcResolution);
  if (!removeBg) cmd += " --no-remove-bg";
  std::string workDir = m_env.workerDir;

  m_thread = std::thread([this, cmd, workDir, outGlbPath]() {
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
      m_running.store(false);
      return;
    }
    SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(errRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = outWrite;
    si.hStdError = errWrite;
    si.hStdInput = nullptr;

    PROCESS_INFORMATION pi{};
    std::string mutableCmd = cmd;
    BOOL ok = CreateProcessA(
      nullptr, mutableCmd.data(), nullptr, nullptr, TRUE,
      CREATE_NO_WINDOW, nullptr, workDir.c_str(), &si, &pi
    );
    CloseHandle(outWrite);
    CloseHandle(errWrite);

    if (!ok) {
      CloseHandle(outRead);
      CloseHandle(errRead);
      std::lock_guard<std::mutex> lk(m_mtx);
      m_lastError = "Failed to launch Python worker process.";
      m_status = "Failed";
      m_finishedOk = false;
      m_finishedPending = true;
      m_running.store(false);
      return;
    }

    {
      std::lock_guard<std::mutex> lk(m_mtx);
      m_childProc = pi.hProcess;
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

      // Parse latest STAGE line from stdout
      size_t stPos = outAcc.rfind("STAGE:");
      if (stPos != std::string::npos) {
        size_t eol = outAcc.find_first_of("\r\n", stPos);
        std::string stage = outAcc.substr(stPos + 6, eol == std::string::npos ? std::string::npos : eol - (stPos + 6));
        std::lock_guard<std::mutex> lk(m_mtx);
        if (stage == "preprocessing") m_status = "Preprocessing image...";
        else if (stage == "loading_model") m_status = "Loading TripoSR model...";
        else if (stage == "generating") m_status = "Generating 3D mesh...";
        else if (stage == "exporting") m_status = "Exporting GLB...";
      }

      if (m_cancelRequested.load()) {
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
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(outRead);
    CloseHandle(errRead);

    std::lock_guard<std::mutex> lk(m_mtx);
    if (m_cancelRequested.load()) {
      m_status = "Cancelled";
      m_lastError = "Generation cancelled by user.";
      m_finishedOk = false;
    } else if (exitCode == 0 && fs::exists(outGlbPath)) {
      m_status = "Complete";
      m_completedGlb = outGlbPath;
      m_finishedOk = true;
    } else {
      // Extract cleanest single-line error from stderr
      while (!errAcc.empty() && (errAcc.back() == '\r' || errAcc.back() == '\n' || errAcc.back() == ' ')) errAcc.pop_back();
      size_t errPos = errAcc.rfind("ERROR:");
      if (errPos != std::string::npos) errAcc = errAcc.substr(errPos);
      else if (errAcc.size() > 260) errAcc = errAcc.substr(errAcc.size() - 260);
      m_lastError = errAcc.empty() ? ("Worker exited with code " + std::to_string(exitCode)) : errAcc;
      m_status = "Failed";
      m_finishedOk = false;
    }
    m_finishedPending = true;
    m_running.store(false);
  });

  return true;
}

void AiWorkerRunner::cancel() {
  m_cancelRequested.store(true);
  std::lock_guard<std::mutex> lk(m_mtx);
  if (m_childProc) {
    TerminateProcess(reinterpret_cast<HANDLE>(m_childProc), 130);
  }
}

void AiWorkerRunner::shutdown() {
  cancel();
  if (m_thread.joinable()) m_thread.join();
}

bool AiWorkerRunner::pollCompletion(std::string& outGlbPath, std::string& outErr) {
  if (m_running.load()) return false;
  std::lock_guard<std::mutex> lk(m_mtx);
  if (!m_finishedPending) return false;
  m_finishedPending = false;
  if (m_finishedOk) {
    outGlbPath = m_completedGlb;
    outErr.clear();
  } else {
    outGlbPath.clear();
    outErr = m_lastError;
  }
  return true;
}
