#include "sdf_ai_runner.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_map>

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

bool runProbeProcess(const std::string& pythonExe,
                     const std::string& scriptPy,
                     const std::string& workDir,
                     const std::string& ollamaUrl,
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
  std::string cmd = quoteArg(pythonExe) + " " + quoteArg(scriptPy) + " --probe --url " + quoteArg(ollamaUrl);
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
  long long deadline = steadyNowMs() + 3500;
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

// ---- Minimal Self-Contained JSON Parser ----
struct SJson {
  enum Type { JNull, JBool, JNum, JStr, JArr, JObj } type = JNull;
  bool b = false;
  double num = 0.0;
  std::string str;
  std::vector<SJson> arr;
  std::unordered_map<std::string, SJson> obj;

  bool isObj() const { return type == JObj; }
  bool isArr() const { return type == JArr; }
  const SJson* get(const std::string& k) const {
    if (type != JObj) return nullptr;
    auto it = obj.find(k);
    return (it == obj.end()) ? nullptr : &it->second;
  }
  float asFloat(float def = 0.0f) const { return (type == JNum && std::isfinite(num)) ? (float)num : def; }
  int asInt(int def = 0) const { return (type == JNum && std::isfinite(num)) ? (int)std::llround(num) : def; }
  bool asBool(bool def = false) const { return (type == JBool) ? b : def; }
  std::string asStr(const std::string& def = "") const { return (type == JStr) ? str : def; }
  Vec3 asVec3(Vec3 def) const {
    if (type != JArr || arr.size() < 3) return def;
    return {arr[0].asFloat(def.x), arr[1].asFloat(def.y), arr[2].asFloat(def.z)};
  }
};

struct SJsonParser {
  const char* s = nullptr;
  size_t len = 0;
  size_t p = 0;

  void skipWs() {
    while (p < len && (s[p] == ' ' || s[p] == '\t' || s[p] == '\r' || s[p] == '\n')) p++;
  }
  bool parseString(std::string& out) {
    if (p >= len || s[p] != '"') return false;
    p++;
    out.clear();
    while (p < len) {
      char c = s[p++];
      if (c == '"') return true;
      if (c == '\\') {
        if (p >= len) return false;
        char e = s[p++];
        switch (e) {
          case '"': out.push_back('"'); break;
          case '\\': out.push_back('\\'); break;
          case '/': out.push_back('/'); break;
          case 'b': out.push_back('\b'); break;
          case 'f': out.push_back('\f'); break;
          case 'n': out.push_back('\n'); break;
          case 'r': out.push_back('\r'); break;
          case 't': out.push_back('\t'); break;
          case 'u':
            if (p + 4 <= len) { p += 4; out.push_back('?'); }
            break;
          default: out.push_back(e); break;
        }
      } else {
        out.push_back(c);
      }
    }
    return false;
  }
  bool parseValue(SJson& out) {
    skipWs();
    if (p >= len) return false;
    char c = s[p];
    if (c == '{') {
      p++;
      out.type = SJson::JObj;
      skipWs();
      if (p < len && s[p] == '}') { p++; return true; }
      while (p < len) {
        skipWs();
        std::string key;
        if (!parseString(key)) return false;
        skipWs();
        if (p >= len || s[p] != ':') return false;
        p++;
        SJson val;
        if (!parseValue(val)) return false;
        out.obj.emplace(std::move(key), std::move(val));
        skipWs();
        if (p < len && s[p] == ',') { p++; continue; }
        if (p < len && s[p] == '}') { p++; return true; }
        return false;
      }
      return false;
    }
    if (c == '[') {
      p++;
      out.type = SJson::JArr;
      skipWs();
      if (p < len && s[p] == ']') { p++; return true; }
      while (p < len) {
        SJson val;
        if (!parseValue(val)) return false;
        out.arr.push_back(std::move(val));
        skipWs();
        if (p < len && s[p] == ',') { p++; continue; }
        if (p < len && s[p] == ']') { p++; return true; }
        return false;
      }
      return false;
    }
    if (c == '"') {
      out.type = SJson::JStr;
      return parseString(out.str);
    }
    if (c == 't' && p + 4 <= len && std::memcmp(s + p, "true", 4) == 0) {
      p += 4; out.type = SJson::JBool; out.b = true; return true;
    }
    if (c == 'f' && p + 5 <= len && std::memcmp(s + p, "false", 5) == 0) {
      p += 5; out.type = SJson::JBool; out.b = false; return true;
    }
    if (c == 'n' && p + 4 <= len && std::memcmp(s + p, "null", 4) == 0) {
      p += 4; out.type = SJson::JNull; return true;
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
      char* endPtr = nullptr;
      double v = std::strtod(s + p, &endPtr);
      if (endPtr == s + p) return false;
      p = (size_t)(endPtr - s);
      out.type = SJson::JNum;
      out.num = v;
      return true;
    }
    return false;
  }
};

std::string toLowerAscii(std::string s) {
  for (char& c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}

int parseShapeTypeName(const std::string& raw) {
  std::string s = toLowerAscii(raw);
  if (s == "sphere") return SHAPE_SPHERE;
  if (s == "box" || s == "cube") return SHAPE_BOX;
  if (s == "torus" || s == "ring") return SHAPE_TORUS;
  if (s == "cylinder") return SHAPE_CYLINDER;
  if (s == "capsule") return SHAPE_CAPSULE;
  if (s == "cone") return SHAPE_CONE;
  if (s == "ellipsoid") return SHAPE_ELLIPSOID;
  if (s == "hexprism" || s == "hex") return SHAPE_HEXPRISM;
  if (s == "pyramid") return SHAPE_PYRAMID;
  if (s == "curve") return SHAPE_CURVE;
  if (s == "trapezoid") return SHAPE_TRAPEZOID;
  if (s == "polygon" || s == "polyline") return SHAPE_POLYGON;
  if (s == "helix") return SHAPE_HELIX;
  if (s == "sweep") return SHAPE_SWEEP;
  return SHAPE_SPHERE;
}

const char* shapeTypeToName(int t) {
  switch (t) {
    case SHAPE_SPHERE: return "sphere";
    case SHAPE_BOX: return "box";
    case SHAPE_TORUS: return "torus";
    case SHAPE_CYLINDER: return "cylinder";
    case SHAPE_CAPSULE: return "capsule";
    case SHAPE_CONE: return "cone";
    case SHAPE_ELLIPSOID: return "ellipsoid";
    case SHAPE_HEXPRISM: return "hexprism";
    case SHAPE_PYRAMID: return "pyramid";
    case SHAPE_CURVE: return "curve";
    case SHAPE_TRAPEZOID: return "trapezoid";
    case SHAPE_POLYGON: return "polygon";
    case SHAPE_HELIX: return "helix";
    case SHAPE_SWEEP: return "sweep";
    default: return "sphere";
  }
}

int parseCsgOpName(const std::string& raw) {
  std::string s = toLowerAscii(raw);
  if (s == "subtract" || s == "sub" || s == "cut") return CSG_SUBTRACT;
  if (s == "intersect" || s == "int") return CSG_INTERSECT;
  if (s == "paint") return CSG_PAINT;
  return CSG_UNION;
}

const char* csgOpToName(int op) {
  switch (op) {
    case CSG_SUBTRACT: return "subtract";
    case CSG_INTERSECT: return "intersect";
    case CSG_PAINT: return "paint";
    default: return "union";
  }
}

int parseProcMatName(const std::string& raw) {
  std::string s = toLowerAscii(raw);
  if (s == "wood") return 1;
  if (s == "fabric") return 2;
  if (s == "stone") return 3;
  if (s == "metal") return 4;
  if (s == "painted") return 5;
  if (s == "plastic") return 6;
  return 0;
}

const char* procMatToName(int pm) {
  switch (pm) {
    case 1: return "wood";
    case 2: return "fabric";
    case 3: return "stone";
    case 4: return "metal";
    case 5: return "painted";
    case 6: return "plastic";
    default: return "none";
  }
}

Vec3 parseColorJson(const SJson* j, Vec3 def) {
  if (!j) return def;
  if (j->isArr() && j->arr.size() >= 3) {
    Vec3 c = j->asVec3(def);
    if (c.x > 1.0f || c.y > 1.0f || c.z > 1.0f) c = c * (1.0f / 255.0f);
    return {clampf(c.x, 0.0f, 1.0f), clampf(c.y, 0.0f, 1.0f), clampf(c.z, 0.0f, 1.0f)};
  }
  if (j->type == SJson::JStr) {
    std::string s = j->str;
    if (!s.empty() && s[0] == '#') s = s.substr(1);
    if (s.size() == 6) {
      unsigned int hex = 0;
      if (std::sscanf(s.c_str(), "%x", &hex) == 1) {
        return SceneState::hexCol(hex);
      }
    }
  }
  return def;
}

std::string jsonEscape(const std::string& s) {
  std::string o = "\"";
  for (char c : s) {
    if (c == '"') o += "\\\"";
    else if (c == '\\') o += "\\\\";
    else if (c == '\n') o += "\\n";
    else if (c == '\r') o += "\\r";
    else o.push_back(c);
  }
  o.push_back('"');
  return o;
}

} // namespace

void SdfAiRunner::detectEnvironment(const std::string& exeDir, const std::string& ollamaUrl) {
  SdfOllamaEnv e;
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
    fs::path pyScript = dir / "sdf_generator.py";
    if (fs::exists(pyScript, ec)) {
      e.scriptFound = true;
      e.scriptDir = fs::weakly_canonical(dir, ec).string();
      e.scriptPath = fs::weakly_canonical(pyScript, ec).string();
      break;
    }
  }

  if (e.scriptFound) {
    fs::path llmPs1 = fs::path(e.scriptDir) / "setup_local_llm.ps1";
    if (fs::exists(llmPs1, ec)) {
      e.llmSetupFound = true;
      e.llmSetupPath = fs::weakly_canonical(llmPs1, ec).string();
    }
    fs::path venvPy = fs::path(e.scriptDir) / ".venv" / "Scripts" / "python.exe";
    if (fs::exists(venvPy, ec)) {
      e.pythonFound = true;
      e.pythonExePath = venvPy.string();
    } else {
      char buf[MAX_PATH] = {};
      if (SearchPathA(nullptr, "python.exe", nullptr, MAX_PATH, buf, nullptr) > 0) {
        e.pythonFound = true;
        e.pythonExePath = buf;
      }
    }

    if (e.pythonFound) {
      std::string out;
      runProbeProcess(e.pythonExePath, e.scriptPath, e.scriptDir, ollamaUrl, out);
      if (size_t gOk = out.find("GGUF:OK:"); gOk != std::string::npos) {
        e.ggufReady = true;
        size_t s = gOk + 8;
        size_t eol = out.find_first_of("\r\n", s);
        e.ggufModelName = out.substr(s, eol == std::string::npos ? std::string::npos : eol - s);
        e.ggufModelPath = (fs::path(e.scriptDir) / "models" / e.ggufModelName).string();
        e.ggufNote = "Ready (" + e.ggufModelName + ")";
      } else if (size_t gMiss = out.find("GGUF:MISSING:"); gMiss != std::string::npos) {
        e.ggufReady = false;
        size_t s = gMiss + 13;
        size_t eol = out.find_first_of("\r\n", s);
        e.ggufNote = out.substr(s, eol == std::string::npos ? std::string::npos : eol - s);
      } else {
        e.ggufNote = "GGUF probe timed out.";
      }

      if (size_t okPos = out.find("OLLAMA:OK:"); okPos != std::string::npos) {
        e.ollamaOnline = true;
        size_t start = okPos + 10;
        size_t eol = out.find_first_of("\r\n", start);
        std::string listStr = out.substr(start, eol == std::string::npos ? std::string::npos : eol - start);
        std::stringstream ss(listStr);
        std::string item;
        while (std::getline(ss, item, ',')) {
          if (!item.empty()) e.models.push_back(item);
        }
        e.statusNote = e.models.empty()
          ? "Ollama online, no models pulled yet (run: ollama pull qwen2.5:7b)."
          : ("Ollama Online (" + std::to_string(e.models.size()) + " model(s))");
      } else if (size_t offPos = out.find("OLLAMA:OFFLINE:"); offPos != std::string::npos) {
        e.ollamaOnline = false;
        size_t start = offPos + 15;
        size_t eol = out.find_first_of("\r\n", start);
        std::string reason = out.substr(start, eol == std::string::npos ? std::string::npos : eol - start);
        e.statusNote = "Ollama Offline (" + reason + ")";
      } else if (e.statusNote.empty()) {
        e.statusNote = "Ollama Offline";
      }
    } else {
      e.statusNote = "Python interpreter not found on PATH.";
      e.ggufNote = "Python interpreter not found.";
    }
  } else {
    e.statusNote = "plugins/ai_worker/sdf_generator.py not found.";
    e.ggufNote = "sdf_generator.py not found.";
  }

  m_env = std::move(e);
}

double SdfAiRunner::elapsedSec() const {
  if (!m_running.load(std::memory_order_relaxed) || m_startMs <= 0) return 0.0;
  return std::max(0.0, (double)(steadyNowMs() - m_startMs) / 1000.0);
}

std::string SdfAiRunner::statusText() const {
  std::lock_guard<std::mutex> lk(m_mtx);
  return m_status;
}

std::string SdfAiRunner::lastError() const {
  std::lock_guard<std::mutex> lk(m_mtx);
  return m_lastError;
}

bool SdfAiRunner::launchAsync(const std::string& cmd,
                              const std::string& workDir,
                              const std::string& initialStatus,
                              bool isSetup,
                              const std::string& expectedOutFile) {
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
    m_completedJson.clear();
    m_finishedPending = false;
    m_finishedOk = false;
    m_lastWasSetup = isSetup;
  }

  m_thread = std::thread([this, cmd, workDir, isSetup, expectedOutFile]() {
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
    BOOL ok = CreateProcessA(
      nullptr, mutableCmd.data(), nullptr, nullptr, TRUE,
      CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, workDir.c_str(), &si, &pi
    );
    CloseHandle(outWrite);
    CloseHandle(errWrite);

    if (!ok) {
      if (job) CloseHandle(job);
      CloseHandle(outRead);
      CloseHandle(errRead);
      std::lock_guard<std::mutex> lk(m_mtx);
      m_lastError = isSetup ? "Failed to launch PowerShell setup process." : "Failed to launch SDF generator Python process.";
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
        if (stage == "connecting") m_status = "Connecting to model...";
        else if (stage == "loading_model") m_status = "Loading 1.5B GGUF model...";
        else if (stage == "generating") m_status = "Generating SDF schematic...";
        else if (stage == "validating") m_status = "Validating SDF geometry...";
        else if (stage == "venv") m_status = "Creating Python .venv...";
        else if (stage == "deps") m_status = "Installing llama-cpp-python (1/3)...";
        else if (stage == "model") m_status = "Downloading Qwen2.5-1.5B GGUF (2/3)...";
        else if (stage == "verify") m_status = "Verifying GGUF model (3/3)...";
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
      m_lastError = isSetup ? "Model setup cancelled." : "SDF generation cancelled by user.";
      m_finishedOk = false;
    } else if (exitCode == 0 && (isSetup || (!expectedOutFile.empty() && fs::exists(expectedOutFile)))) {
      m_status = isSetup ? "Setup Complete" : "Complete";
      m_completedJson = isSetup ? "" : expectedOutFile;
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
        ? ((isSetup ? "Setup exited with code " : "SDF generator exited with code ") + std::to_string(exitCode))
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

bool SdfAiRunner::startGeneration(const std::string& engine,
                                  const std::string& ollamaUrl,
                                  const std::string& modelName,
                                  const std::string& prompt,
                                  const std::string& imagePath,
                                  const std::string& refineJsonPath,
                                  const std::string& outJsonPath) {
  if (m_running.load()) return false;
  if (!m_env.scriptFound || !m_env.pythonFound) {
    std::lock_guard<std::mutex> lk(m_mtx);
    m_lastError = m_env.statusNote.empty() ? "SDF AI generator script or Python not found." : m_env.statusNote;
    return false;
  }
  std::string cmd = quoteArg(m_env.pythonExePath) + " " + quoteArg(m_env.scriptPath) +
                    " --engine " + quoteArg(engine) +
                    " --url " + quoteArg(ollamaUrl) +
                    " --model " + quoteArg(modelName) +
                    " --prompt " + quoteArg(prompt) +
                    " --out " + quoteArg(outJsonPath);
  if (engine == "gguf" && !m_env.ggufModelPath.empty()) cmd += " --gguf-path " + quoteArg(m_env.ggufModelPath);
  if (!imagePath.empty()) cmd += " --image " + quoteArg(imagePath);
  if (!refineJsonPath.empty()) cmd += " --refine-json " + quoteArg(refineJsonPath);
  return launchAsync(cmd, m_env.scriptDir,
                     engine == "gguf" ? "Loading 1.5B GGUF model..." : "Connecting to Ollama...",
                     false, outJsonPath);
}

bool SdfAiRunner::startLocalLlmSetup() {
  if (m_running.load()) return false;
  if (!m_env.scriptFound || !m_env.llmSetupFound) {
    std::lock_guard<std::mutex> lk(m_mtx);
    m_lastError = "Setup script not found at plugins/ai_worker/setup_local_llm.ps1.";
    return false;
  }
  std::string cmd = "powershell.exe -NoProfile -ExecutionPolicy Bypass -File " + quoteArg(m_env.llmSetupPath);
  return launchAsync(cmd, m_env.scriptDir, "Installing small local GGUF model...", true, "");
}

void SdfAiRunner::cancel() {
  m_cancelRequested.store(true);
  std::lock_guard<std::mutex> lk(m_mtx);
  if (m_jobObj) TerminateJobObject(reinterpret_cast<HANDLE>(m_jobObj), 130);
  if (m_childProc) TerminateProcess(reinterpret_cast<HANDLE>(m_childProc), 130);
}

void SdfAiRunner::shutdown() {
  cancel();
  if (m_thread.joinable()) m_thread.join();
}

bool SdfAiRunner::pollCompletion(std::string& outJsonPath, std::string& outErr, bool* outWasSetup) {
  if (m_running.load()) return false;
  std::lock_guard<std::mutex> lk(m_mtx);
  if (!m_finishedPending) return false;
  m_finishedPending = false;
  if (outWasSetup) *outWasSetup = m_lastWasSetup;
  if (m_finishedOk) {
    outJsonPath = m_completedJson;
    outErr.clear();
  } else {
    outJsonPath.clear();
    outErr = m_lastError;
  }
  return true;
}

bool importGeneratedSdfJsonString(const std::string& txt,
                                  SceneState& state,
                                  bool replaceSelectedGroup,
                                  std::string& outGroupName,
                                  int& outShapeCount,
                                  std::string& errOut,
                                  Vec3 origin) {
  SJson root;
  SJsonParser parser{txt.data(), txt.size(), 0};
  if (!parser.parseValue(root) || !root.isObj()) {
    errOut = "Invalid generated SDF JSON format.";
    return false;
  }

  const SJson* shapesJ = root.get("shapes");
  if (!shapesJ || !shapesJ->isArr() || shapesJ->arr.empty()) {
    errOut = "Generated SDF JSON has no shapes.";
    return false;
  }

  std::string groupName = root.get("group_name") ? root.get("group_name")->asStr("AI Schematic") : "AI Schematic";
  if (groupName.empty()) groupName = "AI Schematic";

  std::vector<Shape> newChildren;
  for (size_t i = 0; i < shapesJ->arr.size(); i++) {
    const SJson& sj = shapesJ->arr[i];
    if (!sj.isObj()) continue;
    std::string nm = sj.get("name") ? sj.get("name")->asStr("Part") : ("Part " + std::to_string(i + 1));
    int type = sj.get("type") ? parseShapeTypeName(sj.get("type")->asStr("sphere")) : SHAPE_SPHERE;
    Shape s = state.mk(nm, type);
    if (auto* v = sj.get("op")) s.op = parseCsgOpName(v->asStr("union"));
    if (auto* v = sj.get("pos")) {
      Vec3 p = v->asVec3(s.pos);
      s.pos = {clampf(p.x, -6.0f, 6.0f), clampf(p.y, -6.0f, 6.0f), clampf(p.z, -6.0f, 6.0f)};
    }
    if (auto* v = sj.get("size")) {
      Vec3 sz = v->asVec3(s.size);
      s.size = {clampf(sz.x, 0.02f, 4.0f), clampf(sz.y, 0.02f, 4.0f), clampf(sz.z, 0.02f, 4.0f)};
      if (type == SHAPE_CYLINDER || type == SHAPE_CAPSULE || type == SHAPE_CONE ||
          type == SHAPE_HEXPRISM || type == SHAPE_PYRAMID) {
        s.size.z = s.size.x;
      }
    }
    if (auto* v = sj.get("rot")) {
      Vec3 r = v->asVec3(s.rot);
      s.rot = {clampf(r.x, -180.0f, 180.0f), clampf(r.y, -180.0f, 180.0f), clampf(r.z, -180.0f, 180.0f)};
    }
    if (auto* v = sj.get("rnd")) s.rnd = clampf(v->asFloat(0.0f), 0.0f, 0.5f);
    if (auto* v = sj.get("k")) s.k = clampf(v->asFloat(0.0f), 0.0f, 0.5f);
    s.col = parseColorJson(sj.get("col"), s.col);
    if (auto* v = sj.get("roughness")) s.roughness = clampf(v->asFloat(0.45f), 0.02f, 1.0f);
    if (auto* v = sj.get("metallic")) s.metallic = clampf(v->asFloat(0.0f), 0.0f, 1.0f);
    if (auto* v = sj.get("emission")) s.emission = clampf(v->asFloat(0.0f), 0.0f, 20.0f);
    s.emissiveCol = parseColorJson(sj.get("emissiveCol"), s.emissiveCol);
    if (auto* v = sj.get("transmission")) s.transmission = clampf(v->asFloat(0.0f), 0.0f, 1.0f);
    if (auto* v = sj.get("ior")) s.ior = clampf(v->asFloat(1.5f), 1.0f, 2.5f);
    if (auto* v = sj.get("sss")) s.sss = clampf(v->asFloat(0.0f), 0.0f, 1.0f);
    if (auto* v = sj.get("clearcoat")) s.clearcoat = clampf(v->asFloat(0.0f), 0.0f, 1.0f);

    if (auto* v = sj.get("mirror"); v && v->isArr() && v->arr.size() >= 3) {
      s.mirror[0] = v->arr[0].asBool(false);
      s.mirror[1] = v->arr[1].asBool(false);
      s.mirror[2] = v->arr[2].asBool(false);
    }
    if (auto* v = sj.get("shell")) s.shell = clampf(v->asFloat(0.0f), 0.0f, 0.4f);
    if (auto* v = sj.get("hole")) s.hole = clampf(v->asFloat(0.0f), 0.0f, 0.9f);
    if (auto* v = sj.get("chamfer")) s.chamfer = v->asBool(false);
    if (auto* v = sj.get("twist")) s.twist = clampf(v->asFloat(0.0f), -3.0f, 3.0f);
    if (auto* v = sj.get("bend")) s.bend = clampf(v->asFloat(0.0f), -3.0f, 3.0f);
    if (auto* v = sj.get("taper")) s.taper = clampf(v->asFloat(0.0f), -0.95f, 0.95f);

    if (auto* v = sj.get("arrayMode")) {
      if (v->type == SJson::JStr) {
        std::string am = toLowerAscii(v->str);
        s.arrayMode = (am == "linear") ? 1 : (am == "radial" ? 2 : 0);
      } else {
        s.arrayMode = std::clamp(v->asInt(0), 0, 2);
      }
    }
    if (auto* v = sj.get("arrayCount")) s.arrayCount = std::clamp(v->asInt(3), 2, 12);
    if (auto* v = sj.get("arraySpacing")) s.arraySpacing = clampf(v->asFloat(1.0f), 0.2f, 4.0f);
    if (auto* v = sj.get("spherePower")) s.spherePower = clampf(v->asFloat(2.0f), 0.5f, 8.0f);
    if (auto* v = sj.get("trapTopWidth")) s.trapTopWidth = clampf(v->asFloat(0.0f), 0.0f, 1.0f);
    if (auto* v = sj.get("trapTopOffset")) s.trapTopOffset = clampf(v->asFloat(0.0f), -1.0f, 1.0f);

    if (auto* v = sj.get("procMat")) {
      s.procMat = (v->type == SJson::JStr) ? parseProcMatName(v->str) : std::clamp(v->asInt(0), 0, 6);
    }
    if (auto* v = sj.get("procScale")) s.procScale = clampf(v->asFloat(1.0f), 0.2f, 6.0f);
    if (auto* v = sj.get("edgeWear")) s.edgeWear = clampf(v->asFloat(0.0f), 0.0f, 1.0f);
    if (auto* v = sj.get("sheen")) s.sheen = clampf(v->asFloat(0.0f), 0.0f, 1.0f);

    if (type == SHAPE_CURVE || type == SHAPE_POLYGON || type == SHAPE_SWEEP) {
      if (auto* cpJ = sj.get("cp"); cpJ && cpJ->isArr() && cpJ->arr.size() >= 3) {
        int n = std::clamp((int)cpJ->arr.size(), 3, 8);
        s.curveCount = n;
        const SJson* crJ = sj.get("cr");
        float minR = (type == SHAPE_POLYGON) ? 0.0f : 0.02f;
        for (int p_i = 0; p_i < n; p_i++) {
          Vec3 pt = cpJ->arr[p_i].asVec3(s.cp[p_i]);
          s.cp[p_i] = {clampf(pt.x, -4.0f, 4.0f), clampf(pt.y, -4.0f, 4.0f), clampf(pt.z, -4.0f, 4.0f)};
          if (crJ && crJ->isArr() && p_i < (int)crJ->arr.size()) {
            s.cr[p_i] = clampf(crJ->arr[p_i].asFloat(0.09f), minR, 0.8f);
          }
        }
      }
      if (auto* v = sj.get("curve2D")) s.curve2D = v->asBool(false);
      if (auto* v = sj.get("polyOpen")) s.polyOpen = v->asBool(false);
      if (auto* v = sj.get("sweepProfile")) s.sweepProfile = std::clamp((int)std::round(v->asFloat(1.0f)), 0, 5);
    }
    if (auto* v = sj.get("trimAxis")) s.trimAxis = std::clamp((int)std::round(v->asFloat(0.0f)), 0, 6);
    if (auto* v = sj.get("trimOffset")) s.trimOffset = clampf(v->asFloat(0.0f), -3.0f, 3.0f);
    if (auto* v = sj.get("trimSmooth")) s.trimSmooth = clampf(v->asFloat(0.0f), 0.0f, 0.4f);

    newChildren.push_back(std::move(s));
  }

  if (newChildren.empty()) {
    errOut = "Generated SDF JSON yielded 0 valid shapes.";
    return false;
  }

  // If refining an existing group, locate its group ID and purge its old descendants first.
  int targetGroupId = -1;
  int insertPos = (int)state.ops.size();
  if (replaceSelectedGroup && state.selected()) {
    auto findById = [&](int id) -> Shape* {
      for (auto& s : state.ops) if (s.id == id) return &s;
      return nullptr;
    };
    int selId = state.selected()->id;
    Shape* cur = findById(selId);
    while (cur && cur->type != SHAPE_GROUP && cur->parentId >= 0) {
      cur = findById(cur->parentId);
    }
    if (cur && cur->type == SHAPE_GROUP) {
      targetGroupId = cur->id;
      cur->name = groupName;
      std::vector<int> removeIds;
      std::vector<int> frontier = {targetGroupId};
      while (!frontier.empty()) {
        int pid = frontier.back();
        frontier.pop_back();
        for (const auto& op : state.ops) {
          if (op.parentId == pid) {
            removeIds.push_back(op.id);
            frontier.push_back(op.id);
          }
        }
      }
      state.ops.erase(
        std::remove_if(state.ops.begin(), state.ops.end(),
          [&](const Shape& op) {
            return std::find(removeIds.begin(), removeIds.end(), op.id) != removeIds.end();
          }),
        state.ops.end()
      );
      for (size_t i = 0; i < state.ops.size(); i++) {
        if (state.ops[i].id == targetGroupId) { insertPos = (int)i + 1; break; }
      }
    }
  }

  int room = MAX_GPU_SHAPES - (int)state.ops.size() - (targetGroupId < 0 ? 1 : 0);
  if (room <= 0) {
    errOut = "Scene shape limit (512) reached.";
    return false;
  }
  if ((int)newChildren.size() > room) {
    newChildren.resize(room);
  }

  if (targetGroupId < 0) {
    Shape grp = state.mk(groupName, SHAPE_GROUP);
    grp.pos = origin;
    grp.size = {1, 1, 1};
    grp.rot = {0, 0, 0};
    targetGroupId = grp.id;
    state.ops.push_back(grp);
    insertPos = (int)state.ops.size();
  }

  for (auto& ch : newChildren) {
    ch.parentId = targetGroupId;
  }
  state.ops.insert(state.ops.begin() + insertPos, newChildren.begin(), newChildren.end());

  state.selId = targetGroupId;
  state.selMeshId = -1;
  state.commitUndo();
  state.sceneDirty = state.renderDirty = state.projectDirty = true;

  outGroupName = groupName;
  outShapeCount = (int)newChildren.size();
  return true;
}

bool importGeneratedSdfJson(const std::string& jsonPath,
                            SceneState& state,
                            bool replaceSelectedGroup,
                            std::string& outGroupName,
                            int& outShapeCount,
                            std::string& errOut,
                            Vec3 origin) {
  std::ifstream ifs(jsonPath);
  if (!ifs) {
    errOut = "Cannot open generated SDF JSON: " + jsonPath;
    return false;
  }
  std::string txt((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
  return importGeneratedSdfJsonString(txt, state, replaceSelectedGroup, outGroupName, outShapeCount, errOut, origin);
}

bool exportSelectedGroupToSdfJson(const SceneState& state,
                                  const std::string& outPath,
                                  std::string& errOut) {
  const Shape* sel = nullptr;
  for (const auto& s : state.ops) {
    if (s.id == state.selId) { sel = &s; break; }
  }
  if (!sel) {
    errOut = "No shape or group selected to refine.";
    return false;
  }

  const Shape* root = sel;
  while (root && root->type != SHAPE_GROUP && root->parentId >= 0) {
    const Shape* p = nullptr;
    for (const auto& s : state.ops) if (s.id == root->parentId) { p = &s; break; }
    root = p;
  }

  std::string groupName = root ? root->name : "AI Schematic";
  std::vector<const Shape*> items;
  if (root && root->type == SHAPE_GROUP) {
    for (const auto& s : state.ops) {
      if (s.parentId == root->id && s.type != SHAPE_GROUP) items.push_back(&s);
    }
  } else {
    items.push_back(sel);
  }

  if (items.empty()) {
    errOut = "Selected group contains no child shapes.";
    return false;
  }

  std::ostringstream o;
  o << std::fixed << std::setprecision(4);
  auto fmtV3 = [](Vec3 v) {
    std::ostringstream s;
    s << std::fixed << std::setprecision(4) << "[" << v.x << ", " << v.y << ", " << v.z << "]";
    return s.str();
  };

  o << "{\n";
  o << "  \"group_name\": " << jsonEscape(groupName) << ",\n";
  o << "  \"shapes\": [\n";
  for (size_t i = 0; i < items.size(); i++) {
    const Shape& s = *items[i];
    o << "    {\n";
    o << "      \"name\": " << jsonEscape(s.name) << ",\n";
    o << "      \"type\": " << jsonEscape(shapeTypeToName(s.type)) << ",\n";
    o << "      \"op\": " << jsonEscape(csgOpToName(s.op)) << ",\n";
    o << "      \"pos\": " << fmtV3(s.pos) << ",\n";
    o << "      \"size\": " << fmtV3(s.size) << ",\n";
    o << "      \"rot\": " << fmtV3(s.rot) << ",\n";
    o << "      \"rnd\": " << s.rnd << ",\n";
    o << "      \"k\": " << s.k << ",\n";
    o << "      \"col\": " << fmtV3(s.col) << ",\n";
    o << "      \"roughness\": " << s.roughness << ",\n";
    o << "      \"metallic\": " << s.metallic << ",\n";
    o << "      \"emission\": " << s.emission << ",\n";
    o << "      \"emissiveCol\": " << fmtV3(s.emissiveCol) << ",\n";
    o << "      \"transmission\": " << s.transmission << ",\n";
    o << "      \"ior\": " << s.ior << ",\n";
    o << "      \"clearcoat\": " << s.clearcoat << ",\n";
    o << "      \"mirror\": [" << (s.mirror[0] ? "true" : "false") << ", "
      << (s.mirror[1] ? "true" : "false") << ", " << (s.mirror[2] ? "true" : "false") << "],\n";
    o << "      \"taper\": " << s.taper << ",\n";
    o << "      \"arrayMode\": " << s.arrayMode << ",\n";
    o << "      \"arrayCount\": " << s.arrayCount << ",\n";
    o << "      \"arraySpacing\": " << s.arraySpacing << ",\n";
    o << "      \"procMat\": " << jsonEscape(procMatToName(s.procMat)) << ",\n";
    o << "      \"edgeWear\": " << s.edgeWear << "\n";
    o << "    }" << (i + 1 < items.size() ? "," : "") << "\n";
  }
  o << "  ]\n}\n";

  std::ofstream ofs(outPath);
  if (!ofs) {
    errOut = "Failed to write refine JSON: " + outPath;
    return false;
  }
  ofs << o.str();
  return true;
}

bool appendSelectedGroupToDatasetJsonl(const SceneState& state,
                                       const std::string& promptText,
                                       const std::string& datasetJsonlPath,
                                       std::string& outGroupName,
                                       std::string& errOut) {
  const Shape* sel = nullptr;
  for (const auto& s : state.ops) {
    if (s.id == state.selId) { sel = &s; break; }
  }
  if (!sel) {
    errOut = "Select a shape or group first.";
    return false;
  }

  const Shape* root = sel;
  while (root && root->type != SHAPE_GROUP && root->parentId >= 0) {
    const Shape* p = nullptr;
    for (const auto& s : state.ops) if (s.id == root->parentId) { p = &s; break; }
    root = p;
  }

  std::string groupName = root ? root->name : "Custom Object";
  if (groupName.empty()) groupName = "Custom Object";
  std::vector<const Shape*> items;
  if (root && root->type == SHAPE_GROUP) {
    for (const auto& s : state.ops) {
      if (s.parentId == root->id && s.type != SHAPE_GROUP) items.push_back(&s);
    }
  } else {
    items.push_back(sel);
  }
  if (items.empty()) {
    errOut = "Selected group has no child shapes.";
    return false;
  }

  std::string cleanPrompt = promptText;
  while (!cleanPrompt.empty() && std::isspace((unsigned char)cleanPrompt.back())) cleanPrompt.pop_back();
  size_t l = 0;
  while (l < cleanPrompt.size() && std::isspace((unsigned char)cleanPrompt[l])) l++;
  if (l > 0) cleanPrompt = cleanPrompt.substr(l);
  if (cleanPrompt.empty()) cleanPrompt = "Create a " + groupName;

  auto fmtV3 = [](Vec3 v) {
    std::ostringstream s;
    s << std::fixed << std::setprecision(4) << "[" << v.x << "," << v.y << "," << v.z << "]";
    return s.str();
  };

  std::ostringstream o;
  o << std::fixed << std::setprecision(4);
  o << "{\"prompt\":" << jsonEscape(cleanPrompt) << ",\"output\":{\"group_name\":" << jsonEscape(groupName) << ",\"shapes\":[";
  for (size_t i = 0; i < items.size(); i++) {
    const Shape& s = *items[i];
    if (i > 0) o << ",";
    o << "{";
    o << "\"name\":" << jsonEscape(s.name) << ",";
    o << "\"type\":" << jsonEscape(shapeTypeToName(s.type)) << ",";
    if (s.op != CSG_UNION) o << "\"op\":" << jsonEscape(csgOpToName(s.op)) << ",";
    o << "\"pos\":" << fmtV3(s.pos) << ",";
    o << "\"size\":" << fmtV3(s.size) << ",";
    if (s.rot.x != 0.0f || s.rot.y != 0.0f || s.rot.z != 0.0f) o << "\"rot\":" << fmtV3(s.rot) << ",";
    if (s.rnd > 0.0f) o << "\"rnd\":" << s.rnd << ",";
    if (s.k > 0.0f) o << "\"k\":" << s.k << ",";
    o << "\"col\":" << fmtV3(s.col) << ",";
    o << "\"roughness\":" << s.roughness;
    if (s.metallic > 0.0f) o << ",\"metallic\":" << s.metallic;
    if (s.emission > 0.0f) o << ",\"emission\":" << s.emission << ",\"emissiveCol\":" << fmtV3(s.emissiveCol);
    if (s.transmission > 0.0f) o << ",\"transmission\":" << s.transmission << ",\"ior\":" << s.ior;
    if (s.sss > 0.0f) o << ",\"sss\":" << s.sss;
    if (s.clearcoat > 0.0f) o << ",\"clearcoat\":" << s.clearcoat;
    if (s.mirror[0] || s.mirror[1] || s.mirror[2]) {
      o << ",\"mirror\":[" << (s.mirror[0] ? "true" : "false") << ","
        << (s.mirror[1] ? "true" : "false") << "," << (s.mirror[2] ? "true" : "false") << "]";
    }
    if (s.shell > 0.0f) o << ",\"shell\":" << s.shell;
    if (s.hole > 0.0f) o << ",\"hole\":" << s.hole;
    if (s.chamfer) o << ",\"chamfer\":true";
    if (s.twist != 0.0f) o << ",\"twist\":" << s.twist;
    if (s.bend != 0.0f) o << ",\"bend\":" << s.bend;
    if (s.taper != 0.0f) o << ",\"taper\":" << s.taper;
    if (s.arrayMode > 0) {
      o << ",\"arrayMode\":" << s.arrayMode
        << ",\"arrayCount\":" << s.arrayCount
        << ",\"arraySpacing\":" << s.arraySpacing;
    }
    if (s.trapTopWidth != 0.0f) o << ",\"trapTopWidth\":" << s.trapTopWidth;
    if (s.procMat > 0) o << ",\"procMat\":" << jsonEscape(procMatToName(s.procMat));
    if (s.edgeWear > 0.0f) o << ",\"edgeWear\":" << s.edgeWear;
    if (s.sheen > 0.0f) o << ",\"sheen\":" << s.sheen;
    if (s.type == SHAPE_CURVE && s.curveCount >= 3) {
      int n = std::clamp(s.curveCount, 3, 8);
      o << ",\"curveCount\":" << n << ",\"curve2D\":" << (s.curve2D ? "true" : "false") << ",\"cp\":[";
      for (int c = 0; c < n; c++) o << (c > 0 ? "," : "") << fmtV3(s.cp[c]);
      o << "],\"cr\":[";
      for (int c = 0; c < n; c++) o << (c > 0 ? "," : "") << s.cr[c];
      o << "]";
    }
    o << "}";
  }
  o << "]}}\n";

  std::error_code ec;
  fs::path p(datasetJsonlPath);
  if (!p.parent_path().empty()) fs::create_directories(p.parent_path(), ec);
  std::ofstream ofs(datasetJsonlPath, std::ios::app);
  if (!ofs) {
    errOut = "Cannot open dataset file for append: " + datasetJsonlPath;
    return false;
  }
  ofs << o.str();
  outGroupName = groupName;
  return true;
}
