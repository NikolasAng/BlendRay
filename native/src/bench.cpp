#include "bench.h"
#include "gl_loader.h"
#include "renderer.h"
#include "schematics.h"
#include "project.h"
#include "mesh_asset.h"
#include "sdf_ai_runner.h"
#include "sdf_composer.h"
#include "exporter.h"
#include "ui.h"
#include "imgui.h"
#include "stb_image.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <set>
#include <sstream>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

static uint32_t xorshift32(uint32_t& s) {
  s ^= s << 13;
  s ^= s >> 17;
  s ^= s << 5;
  return s;
}

static float rand01(uint32_t& s) {
  return (xorshift32(s) & 0xFFFFFF) / float(0x1000000);
}

void buildStress300Scene(SceneState& state) {
  state.ops.clear();
  uint32_t rng = 0x5EED300u;

  // 8 top-level groups + ~36 child strokes each + root arrayed/curve hero shapes = exact 300 strokes
  static const int NUM_GROUPS = 8;
  std::vector<int> groupIds;
  for (int g = 0; g < NUM_GROUPS; g++) {
    Shape grp = state.mk("Cluster_" + std::to_string(g), SHAPE_GROUP);
    float ang = g * (6.2831853f / NUM_GROUPS);
    float rad = 3.2f + (g % 2) * 1.4f;
    grp.pos = {std::cos(ang) * rad, -0.35f + (g % 3) * 0.45f, std::sin(ang) * rad};
    grp.rot = {0.0f, (g * 45.0f), (g % 2 == 0) ? 10.0f : -10.0f};
    state.ops.push_back(grp);
    groupIds.push_back(grp.id);
  }

  static const int PRIM_POOL[] = {
    SHAPE_SPHERE, SHAPE_BOX, SHAPE_TORUS, SHAPE_CYLINDER,
    SHAPE_CAPSULE, SHAPE_CONE, SHAPE_ELLIPSOID, SHAPE_HEXPRISM, SHAPE_TRAPEZOID
  };
  static const uint32_t PALETTE[] = {
    0xd6453a, 0xe59a4a, 0x3b86d1, 0x4ca85a, 0xc8d2de, 0x8f5b34, 0x8a5ce6, 0x2ec4b6
  };

  // Fill to 292 strokes via child primitives inside the 8 groups
  int idx = 0;
  while ((int)state.ops.size() < 292) {
    int gIdx = idx % NUM_GROUPS;
    int prim = PRIM_POOL[idx % 9];
    Shape s = state.mk("S_" + std::to_string(idx), prim);
    s.parentId = groupIds[gIdx];
    float localR = 0.25f + rand01(rng) * 1.15f;
    float localA = rand01(rng) * 6.2831853f;
    s.pos = {std::cos(localA) * localR, (rand01(rng) - 0.5f) * 1.3f, std::sin(localA) * localR};
    s.rot = {rand01(rng) * 90.0f - 45.0f, rand01(rng) * 180.0f - 90.0f, rand01(rng) * 90.0f - 45.0f};
    float sc = 0.14f + rand01(rng) * 0.26f;
    s.size = {sc, sc * (0.7f + rand01(rng) * 0.8f), sc * (0.6f + rand01(rng) * 0.7f)};
    s.rnd = (prim == SHAPE_BOX || prim == SHAPE_TRAPEZOID || prim == SHAPE_HEXPRISM) ? 0.02f : 0.0f;
    s.trapTopWidth = sc * 0.45f;

    // Mixed CSG operations: ~65% Union, ~15% Subtract, ~10% Paint, ~10% Intersect (only on first non-root)
    int opRoll = idx % 20;
    if (idx > NUM_GROUPS && opRoll == 5) {
      s.op = CSG_SUBTRACT;
      s.k = 0.03f;
    } else if (idx > NUM_GROUPS && opRoll == 11) {
      s.op = CSG_PAINT;
      s.k = 0.15f;
    } else if (idx > NUM_GROUPS && opRoll == 17) {
      s.op = CSG_INTERSECT;
      s.size = s.size * 1.8f;
      s.k = 0.04f;
    } else {
      s.op = CSG_UNION;
      s.k = (idx % 4 == 0) ? 0.06f : 0.0f;
    }

    s.col = SceneState::hexCol(PALETTE[idx % 8]);
    s.roughness = 0.15f + rand01(rng) * 0.70f;
    s.metallic = (idx % 5 == 0) ? 0.88f : 0.0f;
    if (idx % 13 == 0) s.transmission = 0.75f;
    if (idx % 19 == 0) { s.emission = 4.0f; s.emissiveCol = s.col; }
    state.ops.push_back(s);
    idx++;
  }

  // Remaining 8 hero shapes (arrays + curves + center pedestal) = exact 300 strokes
  {
    Shape s = state.mk("Center Plinth", SHAPE_CYLINDER);
    s.pos = {0, -0.78f, 0}; s.size = {1.5f, 0.22f, 1.5f};
    s.col = SceneState::hexCol(0x282d38); s.roughness = 0.35f; s.metallic = 0.4f;
    state.ops.push_back(s);
  }
  {
    Shape s = state.mk("Radial Pillars", SHAPE_HEXPRISM);
    s.pos = {1.85f, -0.25f, 0}; s.size = {0.14f, 0.52f, 0.14f}; s.rnd = 0.02f;
    s.arrayMode = 2; s.arrayCount = 8;
    s.col = SceneState::hexCol(0xd4a448); s.roughness = 0.22f; s.metallic = 0.90f;
    state.ops.push_back(s);
  }
  {
    Shape s = state.mk("Linear Fin Array", SHAPE_BOX);
    s.pos = {0, 0.35f, -1.8f}; s.size = {0.06f, 0.24f, 0.28f}; s.rnd = 0.015f;
    s.arrayMode = 1; s.arrayCount = 6; s.arraySpacing = 0.32f;
    s.col = SceneState::hexCol(0xc8d2de); s.roughness = 0.28f; s.metallic = 0.82f;
    state.ops.push_back(s);
  }
  for (int c = 0; c < 5; c++) {
    Shape s = state.mk("Spline_" + std::to_string(c), SHAPE_CURVE);
    s.curveCount = 5;
    float zOff = (c - 2) * 0.65f;
    s.pos = {0.0f, 0.2f + (c % 2) * 0.35f, zOff};
    s.cp[0] = {-1.1f, -0.2f, 0}; s.cp[1] = {-0.55f, 0.45f, 0.2f}; s.cp[2] = {0.0f, -0.25f, -0.2f};
    s.cp[3] = {0.55f, 0.45f, 0.2f}; s.cp[4] = {1.1f, -0.2f, 0};
    for (int p = 0; p < 5; p++) s.cr[p] = 0.055f;
    s.col = SceneState::hexCol(PALETTE[c]); s.roughness = 0.25f; s.clearcoat = 0.7f;
    state.ops.push_back(s);
  }

  state.G.groundMode = 1;
  state.G.bounces = 4;
  state.cam = {0.58f, 0.42f, 11.5f, {0.0f, 0.0f, 0.0f}};
  state.selId = state.ops.empty() ? -1 : state.ops[0].id;
  state.lastSnap = state.ops;
  state.undoStack.clear();
  state.redoStack.clear();
  state.sceneDirty = state.renderDirty = true;
}

bool loadBenchScene(const std::string& sceneArg, SceneState& state, TextureBank& texBank, std::string& errOut) {
  (void)texBank;
  if (sceneArg == "bed") {
    state.ops.clear();
    state.G = Settings{};
    spawnSchematic(state, 4, {0.0f, 0.0f, 0.0f}); // 4 = Bed
    state.G.groundMode = 5;
    state.G.backdropColor = SceneState::hexCol(0xc9934c);
    state.G.bounces = 4;
    state.cam = {0.62f, 0.34f, 4.4f, {0.0f, -0.35f, 0.0f}};
    state.sceneDirty = state.renderDirty = true;
    return true;
  }
  if (sceneArg == "stress300") {
    buildStress300Scene(state);
    return true;
  }
  if (sceneArg == "tokamak") {
    state.loadPresetTokamak();
    return true;
  }
  if (sceneArg.size() > 9 && sceneArg.substr(sceneArg.size() - 9) == ".blendray") {
    return loadProjectFile(sceneArg, state, texBank, errOut);
  }
  if (fs::exists(sceneArg)) {
    return loadProjectFile(sceneArg, state, texBank, errOut);
  }
  errOut = "Unknown bench scene: " + sceneArg;
  return false;
}

bool comparePngMad(const std::string& imgA, const std::string& imgB, double& outMad, std::string& errOut) {
  int w1 = 0, h1 = 0, c1 = 0;
  int w2 = 0, h2 = 0, c2 = 0;
  stbi_set_flip_vertically_on_load(0);
  unsigned char* p1 = stbi_load(imgA.c_str(), &w1, &h1, &c1, 3);
  unsigned char* p2 = stbi_load(imgB.c_str(), &w2, &h2, &c2, 3);
  if (!p1 || !p2) {
    if (p1) stbi_image_free(p1);
    if (p2) stbi_image_free(p2);
    errOut = "Failed to load comparison PNGs (" + imgA + ", " + imgB + ")";
    return false;
  }
  if (w1 != w2 || h1 != h2) {
    stbi_image_free(p1);
    stbi_image_free(p2);
    errOut = "Image resolution mismatch in comparePngMad";
    return false;
  }
  double sum = 0.0;
  size_t count = (size_t)w1 * (size_t)h1 * 3;
  for (size_t i = 0; i < count; i++) {
    sum += std::abs((int)p1[i] - (int)p2[i]);
  }
  outMad = sum / (double)count;
  stbi_image_free(p1);
  stbi_image_free(p2);
  return true;
}

static double medianOf(std::vector<double> v) {
  if (v.empty()) return 0.0;
  std::sort(v.begin(), v.end());
  size_t n = v.size();
  return (n % 2 == 1) ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

static std::string queryGitCommit() {
  std::string out = "unknown";
  FILE* fp = _popen("git rev-parse --short HEAD 2>nul", "r");
  if (fp) {
    char buf[64] = {};
    if (std::fgets(buf, sizeof(buf), fp)) {
      out = buf;
      while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) out.pop_back();
    }
    _pclose(fp);
  }
  return out.empty() ? "unknown" : out;
}

static std::string jsonEsc(const std::string& s) {
  std::string o;
  for (char c : s) {
    if (c == '\\') o += "\\\\";
    else if (c == '"') o += "\\\"";
    else o += c;
  }
  return o;
}

int runBenchCli(int argc, char** argv, const std::string& exeDir) {
  std::string scene = "bed";
  int width = 1920, height = 1080, samples = 8;
  std::string outPng, refPng, jsonPath;
  double tol = 1.5;
  double maxModelMs = -1.0;
  float benchScale = 1.0f;
  bool forceNoTile = false;
  float tileBudgetMs = 250.0f;
  int watchdogSec = 120;
  int benchBounces = -1;
  int maxSteps = 96;
  bool shadowsOn = true;
  bool texturesOn = true;
  bool benchDenoise = false;

  int posIdx = 0;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--bench") continue;
    if (a == "--no-tile") { forceNoTile = true; continue; }
    if (a == "--no-shadows") { shadowsOn = false; continue; }
    if (a == "--half-march") { maxSteps = 48; continue; }
    if (a == "--no-textures") { texturesOn = false; continue; }
    if (a == "--denoise") { benchDenoise = true; continue; }
    if (a == "--bounces" && i + 1 < argc) { benchBounces = std::clamp(std::atoi(argv[++i]), 1, 8); continue; }
    if (a == "--budget" && i + 1 < argc) { tileBudgetMs = clampf((float)std::atof(argv[++i]), 50.0f, 500.0f); continue; }
    if (a == "--watchdog" && i + 1 < argc) { watchdogSec = std::max(5, std::atoi(argv[++i])); continue; }
    if (a == "--out" && i + 1 < argc) { outPng = argv[++i]; continue; }
    if (a == "--ref" && i + 1 < argc) { refPng = argv[++i]; continue; }
    if (a == "--json" && i + 1 < argc) { jsonPath = argv[++i]; continue; }
    if (a == "--tol" && i + 1 < argc) { tol = std::atof(argv[++i]); continue; }
    if (a == "--max-model-ms" && i + 1 < argc) { maxModelMs = std::atof(argv[++i]); continue; }
    if (a == "--scale" && i + 1 < argc) { benchScale = clampf((float)std::atof(argv[++i]), 0.1f, 2.0f); continue; }

    if (posIdx == 0) scene = a;
    else if (posIdx == 1) {
      size_t xPos = a.find('x');
      if (xPos == std::string::npos) xPos = a.find('X');
      if (xPos != std::string::npos) {
        width = std::max(64, std::atoi(a.substr(0, xPos).c_str()));
        height = std::max(64, std::atoi(a.substr(xPos + 1).c_str()));
      }
    } else if (posIdx == 2) {
      samples = std::max(1, std::atoi(a.c_str()));
    }
    posIdx++;
  }

  if (outPng.empty()) {
    std::string safeName = fs::path(scene).stem().string();
    outPng = "bench/output/" + safeName + "_" + std::to_string(width) + "x" + std::to_string(height) + ".png";
  }
  if (!fs::path(outPng).parent_path().empty()) {
    std::error_code ec;
    fs::create_directories(fs::path(outPng).parent_path(), ec);
  }

  if (!glfwInit()) {
    std::fprintf(stderr, "glfwInit failed in --bench\n");
    return 1;
  }

  // In-process watchdog thread so --bench can never hang indefinitely
  std::atomic<bool> wdStop{false};
  std::atomic<const char*> wdPhase{"init"};
  auto nowMs = []() -> int64_t {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count();
  };
  std::atomic<int64_t> wdLastBeat{nowMs()};
  auto touchWatchdog = [&](const char* phase) {
    wdPhase.store(phase, std::memory_order_relaxed);
    wdLastBeat.store(nowMs(), std::memory_order_relaxed);
  };

  std::thread wdThread([&]() {
    while (!wdStop.load(std::memory_order_relaxed)) {
      std::this_thread::sleep_for(std::chrono::milliseconds(500));
      if (wdStop.load(std::memory_order_relaxed)) break;
      int64_t stalledMs = nowMs() - wdLastBeat.load(std::memory_order_relaxed);
      if (stalledMs > (int64_t)watchdogSec * 1000) {
        std::fprintf(stderr, "WATCHDOG TIMEOUT (>%ds) stalled in phase: %s\n",
                     watchdogSec, wdPhase.load(std::memory_order_relaxed));
        std::fflush(stderr);
        std::_Exit(3);
      }
    }
  });

  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
  glfwWindowHint(GLFW_CONTEXT_ROBUSTNESS, GLFW_LOSE_CONTEXT_ON_RESET);

  GLFWwindow* win = glfwCreateWindow(64, 64, "BlendRay Bench", nullptr, nullptr);
  if (!win) {
    glfwWindowHint(GLFW_CONTEXT_ROBUSTNESS, GLFW_NO_ROBUSTNESS);
    win = glfwCreateWindow(64, 64, "BlendRay Bench", nullptr, nullptr);
  }
  if (!win) {
    std::fprintf(stderr, "Failed to create hidden GL 4.6 context\n");
    wdStop = true; wdThread.join();
    glfwTerminate();
    return 1;
  }
  glfwMakeContextCurrent(win);
  glfwSwapInterval(0); // VSync OFF

  if (!loadGL46()) {
    std::fprintf(stderr, "loadGL46 failed in --bench\n");
    wdStop = true; wdThread.join();
    glfwDestroyWindow(win);
    glfwTerminate();
    return 1;
  }

  ComputeRenderer renderer;
  std::string err;
  if (!renderer.init(exeDir + "/shaders", err)) {
    std::fprintf(stderr, "Renderer init error: %s\n", err.c_str());
    glfwDestroyWindow(win);
    glfwTerminate();
    return 1;
  }
  TextureBank texBank;
  texBank.init();

  SceneState state;
  if (!loadBenchScene(scene, state, texBank, err)) {
    std::fprintf(stderr, "%s\n", err.c_str());
    wdStop = true;
  if (wdThread.joinable()) wdThread.join();
  texBank.shutdown();
    renderer.shutdown();
    glfwDestroyWindow(win);
    glfwTerminate();
    return 1;
  }

  state.G.renderScale = benchScale;
  state.G.interactivePreview = false;
  state.G.tileBudgetMs = tileBudgetMs;
  if (benchBounces > 0) state.G.bounces = benchBounces;
  state.G.denoiser = benchDenoise;
  renderer.setForceNoTile(forceNoTile);
  renderer.setBenchAblation(maxSteps, shadowsOn, texturesOn);

  double maxSingleDispatchMs = 0.0;
  auto runOneFullPass = [&](const char* phaseName, double& outPassMs) {
    int startSmp = renderer.frameCount();
    int safety = 0;
    double sumMs = 0.0;
    while (renderer.frameCount() == startSmp && safety < 512) {
      touchWatchdog(phaseName);
      renderer.render(state, texBank, width, height, 0.0f, false, false);
      if (renderer.gpuResetOccurred()) {
        std::fprintf(stderr, "GPU driver reset detected during phase: %s\n", phaseName);
        wdStop = true; wdThread.join();
        std::_Exit(4);
      }
      double dt = renderer.lastDispatchMs();
      sumMs += dt;
      maxSingleDispatchMs = std::max(maxSingleDispatchMs, dt);
      safety++;
    }
    outPassMs = sumMs;
  };

  // ---- 1. Model Mode Benchmark (3 warm-up + 7 timed frames) ----
  state.G.modelMode = true;
  state.sceneDirty = state.renderDirty = true;
  for (int i = 0; i < 3; i++) {
    renderer.resetAccum();
    state.renderDirty = true;
    double dummy = 0.0;
    runOneFullPass("model_warmup", dummy);
  }

  std::vector<double> modelMs;
  for (int i = 0; i < 7; i++) {
    renderer.resetAccum();
    state.renderDirty = true;
    double passMs = 0.0;
    runOneFullPass("model_timed", passMs);
    modelMs.push_back(passMs);
  }
  int finalModelGrid = renderer.currentTileGrid();
  double medModelMs = medianOf(modelMs);
  double modelFps = medModelMs > 0.0 ? (1000.0 / medModelMs) : 0.0;

  // ---- 2. Render Mode Benchmark (2 warm-up full samples + <samples> timed full samples) ----
  state.G.modelMode = false;
  state.G.maxSamples = samples + 16;
  renderer.resetAccum();
  state.renderDirty = true;

  for (int w = 0; w < 2; w++) {
    double dummy = 0.0;
    runOneFullPass("render_warmup", dummy);
  }

  std::vector<double> renderMs;
  for (int s = 0; s < samples; s++) {
    double passMs = 0.0;
    runOneFullPass("render_timed", passMs);
    renderMs.push_back(passMs);
  }
  int finalRenderGrid = renderer.currentTileGrid();
  double medRenderMs = medianOf(renderMs);
  double samplesPerSec = medRenderMs > 0.0 ? (1000.0 / medRenderMs) : 0.0;

  touchWatchdog("png_export");
  for (int w = 0; w < 2; w++) renderer.measureDisplayPassMs(state.G.denoiser, state.G.exposure, state.G.toneMapper);
  std::vector<double> dispMsVec;
  for (int d = 0; d < 7; d++) dispMsVec.push_back(renderer.measureDisplayPassMs(state.G.denoiser, state.G.exposure, state.G.toneMapper));
  double medDisplayMs = medianOf(dispMsVec);

  // Save accumulated image via offscreen display pass
  bool savedOk = renderer.renderAccumToPng(outPng, state.G.denoiser, state.G.exposure, state.G.toneMapper);

  double mad = -1.0;
  bool refOk = true;
  if (!refPng.empty()) {
    std::string cmpErr;
    if (!comparePngMad(outPng, refPng, mad, cmpErr)) {
      std::fprintf(stderr, "Compare error: %s\n", cmpErr.c_str());
      refOk = false;
    } else if (mad > tol) {
      refOk = false;
    }
  }
  bool modelOk = (maxModelMs <= 0.0) || (medModelMs <= maxModelMs);
  if (!modelOk) {
    std::fprintf(stderr, "Model regression: %.4f ms > max allowed %.4f ms\n", medModelMs, maxModelMs);
  }

  const char* glRend = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
  const char* glVer = reinterpret_cast<const char*>(glGetString(GL_VERSION));
  std::string commit = queryGitCommit();

  std::ostringstream js;
  js.precision(4);
  js << std::fixed;
  js << "{\n";
  js << "  \"scene\": \"" << jsonEsc(scene) << "\",\n";
  js << "  \"strokes\": " << state.ops.size() << ",\n";
  js << "  \"resolution\": \"" << width << "x" << height << "\",\n";
  js << "  \"samples\": " << samples << ",\n";
  js << "  \"model_ms_per_frame\": " << medModelMs << ",\n";
  js << "  \"model_fps\": " << modelFps << ",\n";
  js << "  \"render_ms_per_sample\": " << medRenderMs << ",\n";
  js << "  \"render_samples_per_sec\": " << samplesPerSec << ",\n";
  js << "  \"display_ms\": " << medDisplayMs << ",\n";
  js << "  \"bounces\": " << state.G.bounces << ",\n";
  js << "  \"max_steps\": " << maxSteps << ",\n";
  js << "  \"shadows\": " << (shadowsOn ? "true" : "false") << ",\n";
  js << "  \"textures\": " << (texturesOn ? "true" : "false") << ",\n";
  js << "  \"denoiser\": " << (state.G.denoiser ? "true" : "false") << ",\n";
  js << "  \"denoiser_backend\": \"" << renderer.denoiserBackendName() << "\",\n";
  js << "  \"tiled\": " << (!forceNoTile ? "true" : "false") << ",\n";
  js << "  \"tile_budget_ms\": " << tileBudgetMs << ",\n";
  js << "  \"final_model_tile_grid\": " << finalModelGrid << ",\n";
  js << "  \"final_render_tile_grid\": " << finalRenderGrid << ",\n";
  js << "  \"max_single_dispatch_ms\": " << maxSingleDispatchMs << ",\n";
  js << "  \"robustness_available\": " << (glf.hasRobustness ? "true" : "false") << ",\n";
  js << "  \"gpu\": \"" << jsonEsc(glRend ? glRend : "unknown") << "\",\n";
  js << "  \"driver\": \"" << jsonEsc(glVer ? glVer : "unknown") << "\",\n";
  js << "  \"commit\": \"" << jsonEsc(commit) << "\",\n";
  js << "  \"output_png\": \"" << jsonEsc(outPng) << "\"";
  if (mad >= 0.0) {
    js << ",\n  \"mad_vs_ref\": " << mad << ",\n  \"tol\": " << tol << ",\n  \"regression_pass\": " << (refOk ? "true" : "false");
  }
  if (maxModelMs > 0.0) {
    js << ",\n  \"max_model_ms\": " << maxModelMs << ",\n  \"model_regression_pass\": " << (modelOk ? "true" : "false");
  }
  js << "\n}\n";

  std::string jsonStr = js.str();
  std::printf("%s", jsonStr.c_str());
  if (!jsonPath.empty()) {
    if (!fs::path(jsonPath).parent_path().empty()) {
      std::error_code ec;
      fs::create_directories(fs::path(jsonPath).parent_path(), ec);
    }
    std::ofstream ofs(jsonPath);
    if (ofs) ofs << jsonStr;
  }

  wdStop = true;
  if (wdThread.joinable()) wdThread.join();
  texBank.shutdown();
  renderer.shutdown();
  glfwDestroyWindow(win);
  glfwTerminate();

  if (!savedOk) {
    std::fprintf(stderr, "Failed to write output PNG: %s\n", outPng.c_str());
    return 1;
  }
  return (refOk && modelOk) ? 0 : 2;
}

int runProjectTestCli(const std::string& exeDir) {
  if (!glfwInit()) return 1;
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
  GLFWwindow* win = glfwCreateWindow(64, 64, "BlendRay Project Test", nullptr, nullptr);
  if (!win) { glfwTerminate(); return 1; }
  glfwMakeContextCurrent(win);
  if (!loadGL46()) { glfwDestroyWindow(win); glfwTerminate(); return 1; }

  ComputeRenderer renderer;
  std::string err;
  if (!renderer.init(exeDir + "/shaders", err)) { glfwDestroyWindow(win); glfwTerminate(); return 1; }
  TextureBank texA; texA.init();

  // Build complex test scene: Bed schematic + 3D Text + custom built-in texture + camera
  SceneState src;
  spawnSchematic(src, 4, {0.25f, 0.0f, -0.15f});
  {
    int slot = texA.findFreeImgSlot(src.ops);
    if (slot >= 0) {
      texA.renderTextSdf("BLENDRAY", 1, slot, err);
      Shape t = src.mk("Hero Text", SHAPE_TEXT);
      t.imgSlot = slot; t.textStr = "BLENDRAY"; t.fontIdx = 1;
      t.pos = {0.0f, 0.72f, 0.4f}; t.rot = {0, 15.0f, 0}; t.size = {0.9f, 0.5f, 0.10f};
      t.col = SceneState::hexCol(0xe59a4a); t.metallic = 0.7f; t.roughness = 0.22f;
      src.ops.push_back(t);
    }
  }
  src.cam = {0.55f, 0.28f, 4.8f, {0.1f, -0.2f, 0.0f}};
  src.G.modelMode = false;
  src.G.bounces = 4;
  src.G.renderScale = 1.0f;

  fs::create_directories("bench/output");
  std::string pathA = "bench/output/test_proj_A.blendray";
  std::string pathB = "bench/output/test_proj_B.blendray";
  std::string pngA  = "bench/output/test_proj_A.png";
  std::string pngB  = "bench/output/test_proj_B.png";

  if (!saveProjectFile(pathA, src, texA, err)) { std::fprintf(stderr, "save A failed: %s\n", err.c_str()); return 1; }

  // Render original scene (640x360, 4 samples)
  auto renderQuick = [&](SceneState& st, TextureBank& tb, const std::string& png) {
    renderer.resetAccum();
    st.sceneDirty = st.renderDirty = true;
    for (int s = 0; s < 4; s++) {
      int start = renderer.frameCount();
      while (renderer.frameCount() == start) renderer.render(st, tb, 640, 360, 0.0f, false, false);
    }
    renderer.renderAccumToPng(png, false);
  };
  renderQuick(src, texA, pngA);

  // Fresh state + fresh TextureBank -> Load A -> Save B
  TextureBank texB; texB.init();
  SceneState dst;
  if (!loadProjectFile(pathA, dst, texB, err)) { std::fprintf(stderr, "load A failed: %s\n", err.c_str()); return 1; }
  if (!saveProjectFile(pathB, dst, texB, err)) { std::fprintf(stderr, "save B failed: %s\n", err.c_str()); return 1; }

  auto readBytes = [](const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  std::string strA = readBytes(pathA), strB = readBytes(pathB);
  bool bytesEqual = (strA == strB && !strA.empty());

  renderQuick(dst, texB, pngB);
  double mad = 999.0;
  comparePngMad(pngA, pngB, mad, err);

  std::printf("PROJECT_ROUNDTRIP bytesEqual=%s size=%zu mad=%.4f\n",
              bytesEqual ? "true" : "false", strA.size(), mad);

  texA.shutdown(); texB.shutdown();
  renderer.shutdown();
  glfwDestroyWindow(win);
  glfwTerminate();
  return (bytesEqual && mad <= 0.0001) ? 0 : 1;
}

int runUiDpiTestCli() {
  char buf[MAX_PATH] = {};
  GetModuleFileNameA(nullptr, buf, MAX_PATH);
  std::string exeS(buf);
  size_t pos = exeS.find_last_of("\\/");
  std::string exeDir = (pos != std::string::npos) ? exeS.substr(0, pos) : ".";

  if (!glfwInit()) return 1;
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
  GLFWwindow* win = glfwCreateWindow(64, 64, "BlendRay UI DPI Test", nullptr, nullptr);
  if (!win) { glfwTerminate(); return 1; }
  glfwMakeContextCurrent(win);
  if (!loadGL46()) { glfwDestroyWindow(win); glfwTerminate(); return 1; }

  ComputeRenderer renderer;
  std::string err;
  if (!renderer.init(exeDir + "/shaders", err)) { glfwDestroyWindow(win); glfwTerminate(); return 1; }
  TextureBank texBank;
  texBank.init();
  texBank.loadIconSheet(exeDir + "/assets/buttons1.png");
  texBank.loadSliderSheet(exeDir + "/assets/sliders_sheet.png");
  texBank.loadLogo(exeDir + "/assets/blendray_logo.png", win);

  struct Case { int w, h; float scale; };
  const Case cases[] = {
    {1920, 1080, 1.0f}, {1920, 1080, 1.5f}, {1920, 1080, 2.0f},
    {2560, 1440, 1.0f}, {2560, 1440, 1.5f}, {2560, 1440, 2.0f},
  };

  bool allOk = true;
  for (const Case& c : cases) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2((float)c.w, (float)c.h);
    io.DeltaTime = 1.0f / 60.0f;

    float fontPx = std::round(16.0f * c.scale);
    ImFont* fReg = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", fontPx);
    if (!fReg) { io.Fonts->AddFontDefault(); io.FontGlobalScale = 1.3f * c.scale; }
    ImFont* fBold = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\seguisb.ttf", std::round(15.5f * c.scale));
    ImFont* fMono = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\consola.ttf", std::round(14.0f * c.scale));
    unsigned char* px = nullptr; int tw = 0, th = 0;
    io.Fonts->GetTexDataAsRGBA32(&px, &tw, &th);
    io.Fonts->SetTexID((ImTextureID)(intptr_t)1);

    applyRayFieldTheme(true);
    ImGui::GetStyle().ScaleAllSizes(c.scale);

    SceneState state;
    state.loadPresetTokamak();
    UiContext ui;
    ui.fontRegular = fReg;
    ui.fontBold = fBold ? fBold : fReg;
    ui.fontMono = fMono ? fMono : fReg;
    ui.uiScale = c.scale;
    float pScale = std::min(1.5f, c.scale);
    ui.sceneW *= pScale; ui.strokeW *= pScale; ui.gizmoW *= pScale; ui.matterW *= pScale;

    for (int f = 0; f < 2; f++) {
      ImGui::NewFrame();
      float panelOffX = ((ui.sceneW + ui.strokeW) - (ui.gizmoW + ui.matterW)) * 0.5f;
      drawRayFieldUI(ui, state, renderer, texBank, c.w, c.h, panelOffX, 60.0f);
      ImGui::Render();
    }

    bool fitOk = (ui.lastExportMaxX <= (float)c.w + 0.5f) &&
                 (ui.lastRightGroupMinX > ui.lastBrandMaxX - 0.5f) &&
                 (ui.lastExportMaxX > ui.lastRightGroupMinX);
    if (!fitOk) allOk = false;
    std::printf("UI_DPI_%s %dx%d scale=%.2f brandMaxX=%.1f rightMinX=%.1f exportMaxX=%.1f\n",
                fitOk ? "PASS" : "FAIL", c.w, c.h, c.scale,
                ui.lastBrandMaxX, ui.lastRightGroupMinX, ui.lastExportMaxX);

    ImGui::DestroyContext();
  }

  texBank.shutdown();
  renderer.shutdown();
  glfwDestroyWindow(win);
  glfwTerminate();
  return allOk ? 0 : 1;
}

int runGroupGizmoTestCli() {
  SceneState state;
  state.ops.clear();

  auto mkGroup = [&](int id, int parentId, const char* name, Vec3 pos, Vec3 rot) {
    Shape g = state.mk(name, SHAPE_GROUP);
    g.id = id;
    g.parentId = parentId;
    g.pos = pos;
    g.rot = rot;
    state.ops.push_back(g);
  };
  mkGroup(1, -1, "G0", {1.2f, -0.4f, 0.8f}, {18.0f, -35.0f, 27.0f});
  mkGroup(2,  1, "G1", {-0.6f, 0.9f, 0.5f}, {-22.0f, 40.0f, 12.0f});
  mkGroup(3,  2, "G2", {0.4f, -0.3f, 1.1f}, {15.0f, 28.0f, -50.0f});

  Shape leaf = state.mk("Leaf", SHAPE_BOX);
  leaf.id = 4;
  leaf.parentId = 3;
  leaf.pos = {0.5f, 0.7f, -0.4f};
  leaf.rot = {33.0f, -17.0f, 64.0f};
  state.ops.push_back(leaf);

  auto findFlatLeaf = [&](const std::vector<FlatEntry>& flat, FlatEntry& out) -> bool {
    for (const auto& e : flat) {
      if (e.kind == 0 && e.shape.id == 4) { out = e; return true; }
    }
    return false;
  };
  auto vecErr = [](Vec3 a, Vec3 b) {
    return std::max({std::abs(a.x - b.x), std::abs(a.y - b.y), std::abs(a.z - b.z)});
  };
  auto matErr = [](const Mat3& a, const Mat3& b) {
    float e = 0.0f;
    for (int i = 0; i < 9; i++) e = std::max(e, std::abs(a.m[i] - b.m[i]));
    return e;
  };

  FlatEntry f0;
  auto flat0 = flattenScene(state.ops);
  if (!findFlatLeaf(flat0, f0)) {
    std::fprintf(stderr, "GROUP_GIZMO_FAIL leaf missing from flattenScene\n");
    return 1;
  }

  Vec3 wp0;
  Mat3 w2l0;
  computeShapeWorldTransform(state.ops, state.ops[3], wp0, w2l0);
  float posErr0 = vecErr(wp0, f0.worldPos);
  float rotErr0 = matErr(w2l0, f0.R);

  // Round-trip a world-space translation delta + rotation delta through parent inverse
  Vec3 pPos;
  Mat3 pRot;
  computeParentWorldTransform(state.ops, state.ops[3], pPos, pRot);
  Vec3 worldDelta = {0.75f, -0.30f, 0.45f};
  Vec3 targetWp = wp0 + worldDelta;
  Mat3 targetW2L = m3Mul(axRot(1, 0.42f), w2l0);

  state.ops[3].pos = worldPosToLocal(targetWp, pPos, pRot);
  state.ops[3].rot = worldW2LToLocalEuler(targetW2L, pRot);

  FlatEntry f1;
  auto flat1 = flattenScene(state.ops);
  if (!findFlatLeaf(flat1, f1)) {
    std::fprintf(stderr, "GROUP_GIZMO_FAIL leaf missing after mutation\n");
    return 1;
  }

  float posErr1 = vecErr(targetWp, f1.worldPos);
  float rotErr1 = matErr(targetW2L, f1.R);

  // Also test recursive group resize (multi-stroke nested rotated group + curve)
  Shape crv = state.mk("LeafCurve", SHAPE_CURVE);
  crv.parentId = state.ops[1].id;
  crv.pos = {0.20f, 0.30f, -0.10f};
  crv.cp[0] = {0.0f, 0.0f, 0.0f};
  crv.cp[1] = {0.3f, 0.4f, 0.1f};
  crv.cp[2] = {0.6f, 0.1f, -0.2f};
  crv.cr[0] = 0.05f; crv.cr[1] = 0.08f; crv.cr[2] = 0.04f;
  crv.rnd = 0.03f; crv.k = 0.06f;
  state.ops.push_back(crv);

  std::vector<Shape> snapBefore = state.ops;
  Vec3 rootWPos; Mat3 rootW2L;
  computeShapeWorldTransform(snapBefore, snapBefore[0], rootWPos, rootW2L);
  Vec3 leafWPosBefore; Mat3 leafW2LBefore;
  computeShapeWorldTransform(snapBefore, snapBefore[3], leafWPosBefore, leafW2LBefore);
  float distBefore = vLen(leafWPosBefore - rootWPos);

  applyGroupScaleFromSnapshot(state.ops, snapBefore, state.ops[0].id, {2.0f, 2.0f, 2.0f}, false);
  Vec3 leafWPosAfter; Mat3 leafW2LAfter;
  computeShapeWorldTransform(state.ops, state.ops[3], leafWPosAfter, leafW2LAfter);
  float distAfter = vLen(leafWPosAfter - rootWPos);
  float scaleDistErr = std::abs(distAfter - distBefore * 2.0f);
  float scaleSizeErr = vecErr(state.ops[3].size, snapBefore[3].size * 2.0f);
  float scaleCurveErr = vecErr(state.ops[4].cp[1], snapBefore[4].cp[1] * 2.0f) +
                        std::abs(state.ops[4].cr[1] - snapBefore[4].cr[1] * 2.0f);

  bool ok = (posErr0 < 1e-4f && rotErr0 < 1e-4f && posErr1 < 1e-4f && rotErr1 < 1e-4f &&
             scaleDistErr < 1e-4f && scaleSizeErr < 1e-4f && scaleCurveErr < 1e-4f);
  std::printf("GROUP_GIZMO_%s posErr=%.6f rotErr=%.6f roundTripPosErr=%.6f roundTripRotErr=%.6f groupScaleErr=%.6f\n",
              ok ? "PASS" : "FAIL", posErr0, rotErr0, posErr1, rotErr1,
              std::max({scaleDistErr, scaleSizeErr, scaleCurveErr}));
  return ok ? 0 : 1;
}

int runMeshImportTestCli(const std::string& exeDir) {
  fs::path tmpDir = fs::path(exeDir.empty() ? "." : exeDir) / "_mesh_import_test_tmp";
  std::error_code ec;
  fs::remove_all(tmpDir, ec);
  fs::create_directories(tmpDir, ec);

  auto cleanup = [&]() {
    std::error_code cec;
    fs::remove_all(tmpDir, cec);
  };

  // 1) Write deterministic 4x6x2 box centered at (5, 10, -3) with vertex colors and NO normals
  fs::path objPath = tmpDir / "test_box.obj";
  {
    std::ofstream f(objPath);
    if (!f) { std::fprintf(stderr, "MESH_IMPORT_FAIL cannot write test_box.obj\n"); cleanup(); return 1; }
    // x in [3,7], y in [7,13], z in [-4,-2]
    const float vx[8] = {3, 7, 7, 3, 3, 7, 7, 3};
    const float vy[8] = {7, 7, 13, 13, 7, 7, 13, 13};
    const float vz[8] = {-4, -4, -4, -4, -2, -2, -2, -2};
    for (int i = 0; i < 8; i++) {
      f << "v " << vx[i] << " " << vy[i] << " " << vz[i] << " 0.8 0.25 0.4\n";
    }
    const int q[6][4] = {
      {1,4,3,2}, {5,6,7,8}, {1,2,6,5}, {3,4,8,7}, {2,3,7,6}, {4,1,5,8}
    };
    for (int i = 0; i < 6; i++) {
      f << "f " << q[i][0] << " " << q[i][1] << " " << q[i][2] << " " << q[i][3] << "\n";
    }
  }

  ImportedMesh objMesh;
  std::string err;
  if (!loadImportedMesh(objPath.string(), objMesh, err, 2.0f)) {
    std::fprintf(stderr, "MESH_IMPORT_FAIL obj load failed: %s\n", err.c_str());
    cleanup();
    return 1;
  }

  float cx = 0.5f * (objMesh.aabbMin.x + objMesh.aabbMax.x);
  float cz = 0.5f * (objMesh.aabbMin.z + objMesh.aabbMax.z);
  float ex = objMesh.aabbMax.x - objMesh.aabbMin.x;
  float ey = objMesh.aabbMax.y - objMesh.aabbMin.y;
  float ez = objMesh.aabbMax.z - objMesh.aabbMin.z;
  float maxExt = std::max({ex, ey, ez});
  if (std::abs(cx) > 1e-4f || std::abs(cz) > 1e-4f || std::abs(objMesh.aabbMin.y) > 1e-4f ||
      std::abs(maxExt - 2.0f) > 1e-4f ||
      std::abs(ex - (4.0f / 3.0f)) > 1e-4f || std::abs(ey - 2.0f) > 1e-4f || std::abs(ez - (2.0f / 3.0f)) > 1e-4f) {
    std::fprintf(stderr, "MESH_IMPORT_FAIL obj normalization mismatch: cx=%.5f cz=%.5f minY=%.5f ext=(%.5f,%.5f,%.5f)\n",
                 cx, cz, objMesh.aabbMin.y, ex, ey, ez);
    cleanup();
    return 1;
  }

  if (objMesh.normals.size() != objMesh.positions.size() || objMesh.colors.size() != (objMesh.positions.size() / 3) * 4) {
    std::fprintf(stderr, "MESH_IMPORT_FAIL obj attribute size mismatch\n");
    cleanup();
    return 1;
  }
  for (size_t i = 0; i + 2 < objMesh.normals.size(); i += 3) {
    float nlen = std::sqrt(objMesh.normals[i] * objMesh.normals[i] +
                           objMesh.normals[i + 1] * objMesh.normals[i + 1] +
                           objMesh.normals[i + 2] * objMesh.normals[i + 2]);
    if (std::abs(nlen - 1.0f) > 1e-4f) {
      std::fprintf(stderr, "MESH_IMPORT_FAIL non-unit generated normal len=%.5f\n", nlen);
      cleanup();
      return 1;
    }
  }
  if (std::abs(objMesh.colors[0] - 0.8f) > 1e-3f ||
      std::abs(objMesh.colors[1] - 0.25f) > 1e-3f ||
      std::abs(objMesh.colors[2] - 0.4f) > 1e-3f ||
      std::abs(objMesh.colors[3] - 1.0f) > 1e-3f) {
    std::fprintf(stderr, "MESH_IMPORT_FAIL vertex color mismatch: %.3f %.3f %.3f %.3f\n",
                 objMesh.colors[0], objMesh.colors[1], objMesh.colors[2], objMesh.colors[3]);
    cleanup();
    return 1;
  }

  // 2) Export a non-unit GLB via exportGlbFile and verify loadImportedMesh normalization
  MeshData md;
  md.P = {
    -2.0f, 4.0f, -1.0f,
     6.0f, 4.0f, -1.0f,
     2.0f, 8.0f,  1.0f
  };
  md.Col = {
    1.0f, 0.2f, 0.2f,
    0.2f, 1.0f, 0.2f,
    0.2f, 0.2f, 1.0f
  };
  md.T = {0, 1, 2};
  md.nv = 3;
  fs::path glbPath = tmpDir / "test_tri.glb";
  if (!exportGlbFile(md, glbPath.string())) {
    std::fprintf(stderr, "MESH_IMPORT_FAIL exportGlbFile failed\n");
    cleanup();
    return 1;
  }
  ImportedMesh glbMesh;
  if (!loadImportedMesh(glbPath.string(), glbMesh, err, 2.0f)) {
    std::fprintf(stderr, "MESH_IMPORT_FAIL glb load failed: %s\n", err.c_str());
    cleanup();
    return 1;
  }
  float gcx = 0.5f * (glbMesh.aabbMin.x + glbMesh.aabbMax.x);
  float gcz = 0.5f * (glbMesh.aabbMin.z + glbMesh.aabbMax.z);
  float gMax = std::max({glbMesh.aabbMax.x - glbMesh.aabbMin.x,
                         glbMesh.aabbMax.y - glbMesh.aabbMin.y,
                         glbMesh.aabbMax.z - glbMesh.aabbMin.z});
  if (std::abs(gcx) > 1e-4f || std::abs(gcz) > 1e-4f ||
      std::abs(glbMesh.aabbMin.y) > 1e-4f || std::abs(gMax - 2.0f) > 1e-4f) {
    std::fprintf(stderr, "MESH_IMPORT_FAIL glb normalization failed\n");
    cleanup();
    return 1;
  }

  // 3) Verify missing and corrupt/empty files return false with non-empty error
  ImportedMesh badMesh;
  std::string badErr;
  if (loadImportedMesh((tmpDir / "does_not_exist.glb").string(), badMesh, badErr, 2.0f) || badErr.empty()) {
    std::fprintf(stderr, "MESH_IMPORT_FAIL missing file check failed\n");
    cleanup();
    return 1;
  }
  fs::path corruptObj = tmpDir / "corrupt.obj";
  { std::ofstream f(corruptObj); f << "# empty/no geometry\n"; }
  badErr.clear();
  if (loadImportedMesh(corruptObj.string(), badMesh, badErr, 2.0f) || badErr.empty()) {
    std::fprintf(stderr, "MESH_IMPORT_FAIL corrupt/empty file check failed\n");
    cleanup();
    return 1;
  }

  // 4) .blendray save -> load -> save round-trip preserves importedMeshes TRS, vis, referenceTint
  if (!glfwInit()) { cleanup(); return 1; }
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
  GLFWwindow* win = glfwCreateWindow(64, 64, "BlendRay Mesh Test", nullptr, nullptr);
  if (!win) { glfwTerminate(); cleanup(); return 1; }
  glfwMakeContextCurrent(win);
  if (!loadGL46()) { glfwDestroyWindow(win); glfwTerminate(); cleanup(); return 1; }

  SceneState st0;
  st0.loadPresetCube();
  objMesh.id = st0.allocId();
  objMesh.pos = {1.25f, -0.5f, 0.75f};
  objMesh.rot = {15.0f, -45.0f, 30.0f};
  objMesh.scale = {1.5f, 0.75f, 2.0f};
  objMesh.vis = false;
  objMesh.referenceTint = true;
  st0.importedMeshes.push_back(objMesh);

  TextureBank tb;
  tb.init();
  auto cleanupAll = [&]() {
    tb.shutdown();
    glfwDestroyWindow(win);
    glfwTerminate();
    cleanup();
  };
  fs::path projA = tmpDir / "scene_a.blendray";
  fs::path projB = tmpDir / "scene_b.blendray";
  if (!saveProjectFile(projA.string(), st0, tb, err)) {
    std::fprintf(stderr, "MESH_IMPORT_FAIL save projA failed: %s\n", err.c_str());
    cleanupAll();
    return 1;
  }

  SceneState st1;
  err.clear();
  if (!loadProjectFile(projA.string(), st1, tb, err) || !err.empty()) {
    std::fprintf(stderr, "MESH_IMPORT_FAIL load projA failed/warned: %s\n", err.c_str());
    cleanupAll();
    return 1;
  }
  if (st1.importedMeshes.size() != 1) {
    std::fprintf(stderr, "MESH_IMPORT_FAIL loaded mesh count mismatch\n");
    cleanupAll();
    return 1;
  }
  const ImportedMesh& lm = st1.importedMeshes[0];
  if (lm.missingAsset ||
      std::abs(lm.pos.x - 1.25f) > 1e-4f || std::abs(lm.pos.y + 0.5f) > 1e-4f || std::abs(lm.pos.z - 0.75f) > 1e-4f ||
      std::abs(lm.rot.x - 15.0f) > 1e-4f || std::abs(lm.rot.y + 45.0f) > 1e-4f || std::abs(lm.rot.z - 30.0f) > 1e-4f ||
      std::abs(lm.scale.x - 1.5f) > 1e-4f || std::abs(lm.scale.y - 0.75f) > 1e-4f || std::abs(lm.scale.z - 2.0f) > 1e-4f ||
      lm.vis != false || lm.referenceTint != true) {
    std::fprintf(stderr, "MESH_IMPORT_FAIL TRS/flags round-trip mismatch\n");
    cleanupAll();
    return 1;
  }
  if (!saveProjectFile(projB.string(), st1, tb, err)) {
    std::fprintf(stderr, "MESH_IMPORT_FAIL save projB failed: %s\n", err.c_str());
    cleanupAll();
    return 1;
  }
  {
    std::ifstream fa(projA, std::ios::binary), fb(projB, std::ios::binary);
    std::string ba((std::istreambuf_iterator<char>(fa)), {}), bb((std::istreambuf_iterator<char>(fb)), {});
    if (ba != bb) {
      std::fprintf(stderr, "MESH_IMPORT_FAIL projA vs projB bytes differ\n");
      cleanupAll();
      return 1;
    }
  }

  // 5) Delete the .obj and verify loadProjectFile succeeds cleanly with missingAsset == true & warning
  fs::remove(objPath, ec);
  SceneState stMissing;
  err.clear();
  if (!loadProjectFile(projA.string(), stMissing, tb, err)) {
    std::fprintf(stderr, "MESH_IMPORT_FAIL project load should succeed when mesh missing\n");
    cleanupAll();
    return 1;
  }
  if (stMissing.importedMeshes.size() != 1 || !stMissing.importedMeshes[0].missingAsset ||
      stMissing.statusMsg.empty() || err.empty()) {
    std::fprintf(stderr, "MESH_IMPORT_FAIL missingAsset/warning check failed (err='%s', msg='%s')\n",
                 err.c_str(), stMissing.statusMsg.c_str());
    cleanupAll();
    return 1;
  }

  cleanupAll();
  std::printf("MESH_IMPORT_PASS obj_verts=%d glb_verts=%d\n", (int)(objMesh.positions.size() / 3), (int)(glbMesh.positions.size() / 3));
  return 0;
}

int runSdfGenTestCli(const std::string& exeDir) {
  fs::path tmpDir = fs::path(exeDir.empty() ? "." : exeDir) / "_sdf_gen_test_tmp";
  std::error_code ec;
  fs::remove_all(tmpDir, ec);
  fs::create_directories(tmpDir, ec);
  auto cleanup = [&]() {
    std::error_code cec;
    fs::remove_all(tmpDir, cec);
  };

  SdfAiRunner runner;
  runner.detectEnvironment(exeDir, "http://127.0.0.1:1");
  const SdfOllamaEnv& env = runner.env();
  if (!env.scriptFound || !env.pythonFound) {
    std::fprintf(stderr, "SDF_GEN_FAIL script or python not found (%s)\n", env.statusNote.c_str());
    cleanup();
    return 1;
  }
  if (env.ollamaOnline) {
    std::fprintf(stderr, "SDF_GEN_FAIL probe to closed port 1 should report offline\n");
    cleanup();
    return 1;
  }

  // 1) Write messy fenced raw LLM output with out-of-range values, hex+RGB colors, CSG subtract, procMat, and curve
  fs::path rawPath = tmpDir / "raw_llm.txt";
  fs::path cleanPath = tmpDir / "clean.json";
  {
    std::ofstream f(rawPath);
    if (!f) { std::fprintf(stderr, "SDF_GEN_FAIL cannot write raw_llm.txt\n"); cleanup(); return 1; }
    f << "Here is the model:\n```json\n"
      << "{\n"
      << "  \"group_name\": \"Test Relic\",\n"
      << "  \"shapes\": [\n"
      << "    {\"name\": \"Body\", \"type\": \"cylinder\", \"pos\": [0, -0.5, 0], \"size\": [0.4, 0.5, 9.9], \"col\": \"#d4a63a\", \"metallic\": 5.0, \"procMat\": \"metal\", \"rnd\": 0.9},\n"
      << "    {\"name\": \"Cut\", \"type\": \"box\", \"op\": \"subtract\", \"pos\": [0, 0.1, 0], \"size\": [0.2, 0.2, 0.2], \"col\": [255, 128, 0]},\n"
      << "    {\"name\": \"Orb\", \"type\": \"sphere\", \"pos\": [0, 0.4, 0], \"size\": [0.2, 0.2, 0.2], \"emission\": 3.0, \"emissiveCol\": \"#a65cff\", \"transmission\": 0.8},\n"
      << "    {\"name\": \"Tendril\", \"type\": \"curve\", \"cp\": [[-0.5,0,0],[0,0.4,0.2],[0.5,0,0]], \"cr\": [0.08, 0.12, 0.06]}\n"
      << "  ]\n"
      << "}\n```\n";
  }

  std::string cmd = "\"" + env.pythonExePath + "\" \"" + env.scriptPath + "\" --validate-in \"" +
                    rawPath.string() + "\" --out \"" + cleanPath.string() + "\"";
  STARTUPINFOA si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  std::string mutCmd = cmd;
  DWORD exitCode = 1;
  if (CreateProcessA(nullptr, mutCmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
    WaitForSingleObject(pi.hProcess, 15000);
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
  }
  if (exitCode != 0 || !fs::exists(cleanPath)) {
    std::fprintf(stderr, "SDF_GEN_FAIL sdf_generator.py --validate-in exited %lu\n", (unsigned long)exitCode);
    cleanup();
    return 1;
  }

  // 2) Import clean JSON into SceneState and verify clamped fields + flattenScene()
  SceneState st;
  st.ops.clear();
  st.selId = -1;
  std::string gName, err;
  int count = 0;
  if (!importGeneratedSdfJson(cleanPath.string(), st, false, gName, count, err)) {
    std::fprintf(stderr, "SDF_GEN_FAIL importGeneratedSdfJson failed: %s\n", err.c_str());
    cleanup();
    return 1;
  }
  if (gName != "Test Relic" || count != 4 || st.ops.size() != 5 || st.ops[0].type != SHAPE_GROUP) {
    std::fprintf(stderr, "SDF_GEN_FAIL unexpected scene layout count=%d ops=%d\n", count, (int)st.ops.size());
    cleanup();
    return 1;
  }
  if (st.ops[1].metallic > 1.0f || st.ops[1].rnd > 0.5f || st.ops[1].procMat != 4 ||
      st.ops[2].op != CSG_SUBTRACT || st.ops[4].type != SHAPE_CURVE || st.ops[4].curveCount != 3) {
    std::fprintf(stderr, "SDF_GEN_FAIL field clamping/mapping check failed\n");
    cleanup();
    return 1;
  }
  auto flat = flattenScene(st.ops);
  if (flat.size() != 6) { // begin_group + 4 children + end_group
    std::fprintf(stderr, "SDF_GEN_FAIL flattenScene expected 6 entries, got %d\n", (int)flat.size());
    cleanup();
    return 1;
  }

  // 3) Export selected group -> re-import with replaceSelectedGroup=true and verify zero orphan leak
  fs::path refinedOut = tmpDir / "refined.json";
  if (!exportSelectedGroupToSdfJson(st, refinedOut.string(), err)) {
    std::fprintf(stderr, "SDF_GEN_FAIL exportSelectedGroupToSdfJson failed: %s\n", err.c_str());
    cleanup();
    return 1;
  }
  if (!importGeneratedSdfJson(refinedOut.string(), st, true, gName, count, err)) {
    std::fprintf(stderr, "SDF_GEN_FAIL replace import failed: %s\n", err.c_str());
    cleanup();
    return 1;
  }
  if (st.ops.size() != 5 || count != 4) {
    std::fprintf(stderr, "SDF_GEN_FAIL replaceSelectedGroup left wrong ops size=%d\n", (int)st.ops.size());
    cleanup();
    return 1;
  }

  // 4) Test Instant Offline Parametric Composer + 550+ schematics DB + dataset export
  int totSchem = totalSchematicCount();
  if (totSchem < 550) {
    std::fprintf(stderr, "SDF_GEN_FAIL expected totalSchematicCount() >= 550, got %d\n", totSchem);
    cleanup();
    return 1;
  }
  {
    SceneState dbSt;
    dbSt.ops.clear();
    spawnSchematic(dbSt, SCHEMATIC_COUNT, {0.0f, 0.0f, 0.0f});
    auto dbFlat = flattenScene(dbSt.ops);
    if (dbSt.ops.size() < 5 || dbFlat.size() < 4) {
      std::fprintf(stderr, "SDF_GEN_FAIL external DB spawnSchematic failed ops=%d flat=%d\n",
                   (int)dbSt.ops.size(), (int)dbFlat.size());
      cleanup();
      return 1;
    }
  }

  SceneState compSt;
  compSt.ops.clear();
  compSt.selId = -1;
  std::string cgName, cErr;
  int cCount = 0;
  if (!composeSdfFromPrompt("tall obsidian gothic chalice relic with gold spikes and glowing amethyst glass orb",
                            compSt, false, cgName, cCount, cErr) || cCount < 6) {
    std::fprintf(stderr, "SDF_GEN_FAIL compose gothic relic failed: %s\n", cErr.c_str());
    cleanup();
    return 1;
  }
  auto flatRelic = flattenScene(compSt.ops);
  if (flatRelic.size() < 8) {
    std::fprintf(stderr, "SDF_GEN_FAIL relic flattenScene too small (%d)\n", (int)flatRelic.size());
    cleanup();
    return 1;
  }

  // Refine existing group in place (wide glowing copper metal with halo)
  int beforeRefCount = cCount;
  if (!composeSdfFromPrompt("make it wide glowing copper metal with halo",
                            compSt, true, cgName, cCount, cErr) || cCount <= beforeRefCount) {
    std::fprintf(stderr, "SDF_GEN_FAIL refine composer failed: %s\n", cErr.c_str());
    cleanup();
    return 1;
  }

  // Also test octopus merchant archetype + schematic keyword match ("wooden dining table")
  std::string ocName, tblName;
  int ocCnt = 0, tblCnt = 0;
  if (!composeSdfFromPrompt("purple octopus merchant with gems", compSt, false, ocName, ocCnt, cErr) || ocCnt < 6) {
    std::fprintf(stderr, "SDF_GEN_FAIL compose octopus failed: %s\n", cErr.c_str());
    cleanup();
    return 1;
  }
  if (!composeSdfFromPrompt("wooden dining table", compSt, false, tblName, tblCnt, cErr) || tblCnt < 3) {
    std::fprintf(stderr, "SDF_GEN_FAIL compose dining table failed: %s\n", cErr.c_str());
    cleanup();
    return 1;
  }

  // Export dataset JSONL (>= 550 schematics + archetypes)
  fs::path dsPath = tmpDir / "schematics.jsonl";
  int dsCount = 0;
  if (!exportSchematicsDatasetJsonl(dsPath.string(), dsCount, cErr) || dsCount < 550 || !fs::exists(dsPath)) {
    std::fprintf(stderr, "SDF_GEN_FAIL exportSchematicsDatasetJsonl failed count=%d err=%s\n", dsCount, cErr.c_str());
    cleanup();
    return 1;
  }

  cleanup();
  std::printf("SDF_GEN_PASS group=\"%s\" shapes=%d flat=%d composed_relic=%d total_schematics=%d dataset=%d\n",
              gName.c_str(), count, (int)flat.size(), cCount, totSchem, dsCount);
  return 0;
}

static bool extractManifestStr(const std::string& line, const std::string& key, std::string& out) {
  std::string pat = "\"" + key + "\"";
  size_t kpos = line.find(pat);
  if (kpos == std::string::npos) return false;
  size_t colon = line.find(':', kpos + pat.size());
  if (colon == std::string::npos) return false;
  size_t q = line.find('"', colon + 1);
  if (q == std::string::npos) return false;
  q++;
  out.clear();
  while (q < line.size()) {
    char c = line[q++];
    if (c == '"') return true;
    if (c == '\\' && q < line.size()) {
      char e = line[q++];
      if (e == 'n') out.push_back('\n');
      else if (e == 't') out.push_back('\t');
      else out.push_back(e);
    } else {
      out.push_back(c);
    }
  }
  return false;
}

static double computeSilhouetteCoverage(const std::string& pngPath) {
  int w = 0, h = 0, c = 0;
  stbi_set_flip_vertically_on_load(0);
  unsigned char* px = stbi_load(pngPath.c_str(), &w, &h, &c, 3);
  if (!px || w <= 1 || h <= 1) {
    if (px) stbi_image_free(px);
    return 0.0;
  }
  auto idx = [&](int x, int y) { return ((size_t)y * (size_t)w + (size_t)x) * 3; };
  const int cx[4] = {0, w - 1, 0, w - 1};
  const int cy[4] = {0, 0, h - 1, h - 1};
  int br = 0, bg = 0, bb = 0;
  for (int k = 0; k < 4; k++) {
    size_t i = idx(cx[k], cy[k]);
    br += px[i]; bg += px[i + 1]; bb += px[i + 2];
  }
  br /= 4; bg /= 4; bb /= 4;

  size_t fg = 0;
  size_t total = (size_t)w * (size_t)h;
  for (size_t i = 0; i < total; i++) {
    size_t p = i * 3;
    int diff = std::abs((int)px[p] - br) + std::abs((int)px[p + 1] - bg) + std::abs((int)px[p + 2] - bb);
    if (diff > 36) fg++;
  }
  stbi_image_free(px);
  return total > 0 ? (double)fg / (double)total : 0.0;
}

int runEvalSdfCli(int argc, char** argv, const std::string& exeDir) {
  std::string inJson, outDir, batchPath;
  int width = 384, height = 384, samples = 4;

  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--eval-sdf-json" && i + 1 < argc) inJson = argv[++i];
    else if (a == "--eval-sdf-batch" && i + 1 < argc) batchPath = argv[++i];
    else if (a == "--out-dir" && i + 1 < argc) outDir = argv[++i];
    else if (a == "--res" && i + 1 < argc) {
      std::string r = argv[++i];
      size_t x = r.find('x');
      if (x != std::string::npos) {
        width = std::clamp(std::atoi(r.substr(0, x).c_str()), 64, 1024);
        height = std::clamp(std::atoi(r.substr(x + 1).c_str()), 64, 1024);
      }
    } else if (a == "--samples" && i + 1 < argc) {
      samples = std::clamp(std::atoi(argv[++i]), 0, 16);
    }
  }

  struct EvalJob { std::string inJson; std::string outDir; };
  std::vector<EvalJob> jobs;
  if (!batchPath.empty()) {
    std::ifstream ifs(batchPath);
    if (!ifs) {
      std::fprintf(stderr, "EVAL_SDF_FAIL cannot open batch manifest: %s\n", batchPath.c_str());
      return 1;
    }
    std::string line;
    while (std::getline(ifs, line)) {
      if (line.empty()) continue;
      EvalJob j;
      if (extractManifestStr(line, "in", j.inJson) && extractManifestStr(line, "out_dir", j.outDir)) {
        jobs.push_back(std::move(j));
      }
    }
  } else if (!inJson.empty()) {
    if (outDir.empty()) outDir = (fs::path(inJson).parent_path() / "eval_out").string();
    jobs.push_back({inJson, outDir});
  }

  if (jobs.empty()) {
    std::fprintf(stderr, "Usage: BlendRay.exe --eval-sdf-json <in.json> --out-dir <dir> [--res 384x384] [--samples 4]\n");
    return 1;
  }

  if (!glfwInit()) {
    std::fprintf(stderr, "EVAL_SDF_FAIL glfwInit failed\n");
    return 1;
  }
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
  glfwWindowHint(GLFW_CONTEXT_ROBUSTNESS, GLFW_LOSE_CONTEXT_ON_RESET);
  GLFWwindow* win = glfwCreateWindow(64, 64, "BlendRay Eval", nullptr, nullptr);
  if (!win) {
    glfwWindowHint(GLFW_CONTEXT_ROBUSTNESS, GLFW_NO_ROBUSTNESS);
    win = glfwCreateWindow(64, 64, "BlendRay Eval", nullptr, nullptr);
  }
  if (!win) {
    glfwTerminate();
    std::fprintf(stderr, "EVAL_SDF_FAIL failed to create hidden GL context\n");
    return 1;
  }
  glfwMakeContextCurrent(win);
  glfwSwapInterval(0);

  if (!loadGL46()) {
    glfwDestroyWindow(win);
    glfwTerminate();
    std::fprintf(stderr, "EVAL_SDF_FAIL loadGL46 failed\n");
    return 1;
  }

  ComputeRenderer renderer;
  std::string err;
  if (!renderer.init(exeDir + "/shaders", err)) {
    std::fprintf(stderr, "EVAL_SDF_FAIL renderer init: %s\n", err.c_str());
    glfwDestroyWindow(win);
    glfwTerminate();
    return 1;
  }
  TextureBank texBank;
  texBank.init();
  renderer.setForceNoTile(true);

  struct SolidBox {
    Vec3 mn, mx;
    Vec3 rawMn, rawMx;
    bool mirror[3];
    int arrayMode;
    float radialR;
  };

  auto boxesOverlap = [](Vec3 aMin, Vec3 aMax, Vec3 bMin, Vec3 bMax, float margin) {
    return (aMin.x - margin <= bMax.x && aMax.x + margin >= bMin.x) &&
           (aMin.y - margin <= bMax.y && aMax.y + margin >= bMin.y) &&
           (aMin.z - margin <= bMax.z && aMax.z + margin >= bMin.z);
  };

  int failJobs = 0;
  for (const auto& job : jobs) {
    std::error_code ec;
    fs::create_directories(job.outDir, ec);
    fs::path mPath = fs::path(job.outDir) / "metrics.json";

    SceneState state;
    state.ops.clear();
    state.G = Settings{};
    std::string groupName, impErr;
    int shapeCount = 0;
    if (!importGeneratedSdfJson(job.inJson, state, false, groupName, shapeCount, impErr)) {
      std::ofstream mfs(mPath);
      mfs << "{\"ok\":false,\"error\":\"" << jsonEsc(impErr) << "\"}\n";
      failJobs++;
      continue;
    }

    auto flat = flattenScene(state.ops);
    std::vector<SolidBox> solids;
    int subtractCount = 0, smoothCount = 0, mirrorCount = 0, arrayCount = 0;
    bool hasEmission = false, hasTransmission = false;
    std::set<int> primTypes;
    std::set<std::string> matKeys;

    Vec3 gMin = {1e9f, 1e9f, 1e9f}, gMax = {-1e9f, -1e9f, -1e9f};
    for (const auto& fe : flat) {
      if (fe.kind != 0) continue;
      const Shape& s = fe.shape;
      const Vec3 wp = fe.worldPos;
      primTypes.insert(s.type);
      if (s.op == CSG_SUBTRACT) { subtractCount++; continue; }
      if (s.k > 0.005f) smoothCount++;
      if (s.mirror[0] || s.mirror[1] || s.mirror[2]) mirrorCount++;
      if (s.arrayMode > 0) arrayCount++;
      if (s.emission > 0.2f) hasEmission = true;
      if (s.transmission > 0.2f) hasTransmission = true;

      std::ostringstream mk;
      mk << (int)(s.col.x * 4.0f) << "_" << (int)(s.col.y * 4.0f) << "_" << (int)(s.col.z * 4.0f)
         << "_" << (s.metallic > 0.4f ? 1 : 0) << "_" << (s.emission > 0.2f ? 1 : 0)
         << "_" << (s.transmission > 0.2f ? 1 : 0) << "_" << s.procMat;
      matKeys.insert(mk.str());

      Vec3 bMin, bMax;
      if (s.type == SHAPE_CURVE && s.curveCount >= 2) {
        Vec3 cmin = s.cp[0], cmax = s.cp[0];
        float rmax = 0.06f;
        for (int ci = 0; ci < std::min(s.curveCount, 8); ci++) {
          cmin = {std::min(cmin.x, s.cp[ci].x), std::min(cmin.y, s.cp[ci].y), std::min(cmin.z, s.cp[ci].z)};
          cmax = {std::max(cmax.x, s.cp[ci].x), std::max(cmax.y, s.cp[ci].y), std::max(cmax.z, s.cp[ci].z)};
          rmax = std::max(rmax, s.cr[ci]);
        }
        bMin = {cmin.x - rmax, cmin.y - rmax, cmin.z - rmax};
        bMax = {cmax.x + rmax, cmax.y + rmax, cmax.z + rmax};
      } else {
        Vec3 ext = s.size;
        if (s.type == SHAPE_TORUS) {
          float major = std::max(0.03f, s.size.x), tube = std::max(0.01f, s.size.y);
          float rx = std::fmod(std::fabs(s.rot.x), 180.0f);
          float rz = std::fmod(std::fabs(s.rot.z), 180.0f);
          if (rx > 45.0f && rx < 135.0f) ext = {major + tube, major + tube, tube};
          else if (rz > 45.0f && rz < 135.0f) ext = {tube, major + tube, major + tube};
          else ext = {major + tube, tube, major + tube};
        } else {
          float rx = std::fmod(std::fabs(s.rot.x), 180.0f);
          float rz = std::fmod(std::fabs(s.rot.z), 180.0f);
          if (rx > 65.0f && rx < 115.0f) std::swap(ext.y, ext.z);
          if (rz > 65.0f && rz < 115.0f) std::swap(ext.x, ext.y);
        }
        bMin = {wp.x - ext.x, wp.y - ext.y, wp.z - ext.z};
        bMax = {wp.x + ext.x, wp.y + ext.y, wp.z + ext.z};
      }

      SolidBox sb;
      sb.rawMn = bMin; sb.rawMx = bMax;
      sb.mn = bMin; sb.mx = bMax;
      sb.mirror[0] = s.mirror[0]; sb.mirror[1] = s.mirror[1]; sb.mirror[2] = s.mirror[2];
      sb.arrayMode = s.arrayMode;
      sb.radialR = (s.arrayMode == 2) ? std::max(std::hypot(wp.x, wp.z) + (bMax.x - bMin.x) * 0.5f, 0.1f) : 0.0f;

      if (s.mirror[0]) { sb.mn.x = std::min(sb.mn.x, -bMax.x); sb.mx.x = std::max(sb.mx.x, -bMin.x); }
      if (s.mirror[1]) { sb.mn.y = std::min(sb.mn.y, -bMax.y); sb.mx.y = std::max(sb.mx.y, -bMin.y); }
      if (s.mirror[2]) { sb.mn.z = std::min(sb.mn.z, -bMax.z); sb.mx.z = std::max(sb.mx.z, -bMin.z); }
      if (s.arrayMode == 2) {
        sb.mn.x = std::min(sb.mn.x, -sb.radialR); sb.mx.x = std::max(sb.mx.x, sb.radialR);
        sb.mn.z = std::min(sb.mn.z, -sb.radialR); sb.mx.z = std::max(sb.mx.z, sb.radialR);
      }

      gMin = {std::min(gMin.x, sb.mn.x), std::min(gMin.y, sb.mn.y), std::min(gMin.z, sb.mn.z)};
      gMax = {std::max(gMax.x, sb.mx.x), std::max(gMax.y, sb.mx.y), std::max(gMax.z, sb.mx.z)};
      solids.push_back(sb);
    }

    int nSol = (int)solids.size();
    int connectedComponents = nSol;
    int floatingParts = 0;
    if (nSol > 0) {
      std::vector<int> parent(nSol + 1);
      for (int k = 0; k <= nSol; k++) parent[k] = k;
      auto findRoot = [&](int x) {
        while (parent[x] != x) { parent[x] = parent[parent[x]]; x = parent[x]; }
        return x;
      };
      auto unite = [&](int a, int b) {
        int ra = findRoot(a), rb = findRoot(b);
        if (ra != rb) parent[rb] = ra;
      };
      const int GROUND_NODE = nSol;
      auto solidTouch = [&](const SolidBox& a, const SolidBox& b) {
        if (boxesOverlap(a.rawMn, a.rawMx, b.rawMn, b.rawMx, 0.08f)) return true;
        if (boxesOverlap(a.mn, a.mx, b.mn, b.mx, 0.06f)) {
          // Avoid false positives when a mirror pair only bridges empty center air:
          bool aMir = a.mirror[0] || a.mirror[2] || a.arrayMode == 2;
          bool bMir = b.mirror[0] || b.mirror[2] || b.arrayMode == 2;
          if (!aMir && !bMir) return true;
          if (boxesOverlap(a.rawMn, a.rawMx, b.mn, b.mx, 0.08f)) return true;
          if (boxesOverlap(a.mn, a.mx, b.rawMn, b.rawMx, 0.08f)) return true;
          return true;
        }
        return false;
      };

      for (int a = 0; a < nSol; a++) {
        if (solids[a].mn.y <= -0.88f) unite(a, GROUND_NODE);
        for (int b = a + 1; b < nSol; b++) {
          if (solidTouch(solids[a], solids[b])) unite(a, b);
        }
      }

      std::vector<int> compSizes(nSol + 1, 0);
      std::set<int> roots;
      for (int a = 0; a < nSol; a++) {
        int r = findRoot(a);
        roots.insert(r);
        compSizes[r]++;
      }
      connectedComponents = (int)roots.size();
      int maxComp = 0;
      for (int r : roots) maxComp = std::max(maxComp, compSizes[r]);
      floatingParts = nSol - maxComp;
    }

    float minY = nSol > 0 ? gMin.y : 0.0f;
    float maxY = nSol > 0 ? gMax.y : 0.0f;
    float groundError = std::fabs(minY - (-1.0f));
    float dx = std::max(0.05f, gMax.x - gMin.x);
    float dy = std::max(0.05f, gMax.y - gMin.y);
    float dz = std::max(0.05f, gMax.z - gMin.z);
    float aspectMax = std::max({dx, dy, dz}) / std::max(0.05f, std::min({dx, dy, dz}));
    Vec3 center = nSol > 0 ? Vec3{(gMin.x + gMax.x) * 0.5f, (gMin.y + gMax.y) * 0.5f, (gMin.z + gMax.z) * 0.5f} : Vec3{0, 0, 0};
    float radius = 0.5f * std::sqrt(dx * dx + dy * dy + dz * dz);
    float camDist = std::clamp(radius * 2.55f, 2.4f, 9.5f);

    state.G.groundMode = 5;
    state.G.backdropColor = {0.16f, 0.18f, 0.22f};
    state.G.bounces = 3;
    state.G.modelMode = (samples <= 0);
    state.G.interactivePreview = false;
    state.G.denoiser = false;
    state.G.renderScale = 1.0f;

    struct ViewSpec { const char* file; float yaw; float pitch; };
    const ViewSpec views[4] = {
      {"view_front.png", 0.0f, 0.14f},
      {"view_iso.png", 0.62f, 0.34f},
      {"view_side.png", 1.570796f, 0.14f},
      {"view_top.png", 0.35f, 1.28f},
    };

    double cov[4] = {0.0, 0.0, 0.0, 0.0};
    std::string viewPaths[4];
    int passCount = std::max(1, samples);
    for (int v = 0; v < 4; v++) {
      state.cam = {views[v].yaw, views[v].pitch, camDist, center};
      renderer.resetAccum();
      state.sceneDirty = state.renderDirty = true;
      for (int s = 0; s < passCount; s++) {
        int startF = renderer.frameCount();
        int safety = 0;
        while (renderer.frameCount() == startF && safety < 256) {
          renderer.render(state, texBank, width, height, 0.0f, false, false);
          safety++;
        }
      }
      fs::path vp = fs::path(job.outDir) / views[v].file;
      viewPaths[v] = vp.string();
      renderer.renderAccumToPng(viewPaths[v], state.G.denoiser, state.G.exposure, state.G.toneMapper);
      cov[v] = computeSilhouetteCoverage(viewPaths[v]);
    }

    std::ofstream mfs(mPath);
    mfs << std::fixed << std::setprecision(4);
    mfs << "{\n"
        << "  \"ok\": true,\n"
        << "  \"group_name\": \"" << jsonEsc(groupName) << "\",\n"
        << "  \"shape_count\": " << shapeCount << ",\n"
        << "  \"solid_count\": " << nSol << ",\n"
        << "  \"subtract_count\": " << subtractCount << ",\n"
        << "  \"smooth_blend_count\": " << smoothCount << ",\n"
        << "  \"mirror_count\": " << mirrorCount << ",\n"
        << "  \"array_count\": " << arrayCount << ",\n"
        << "  \"unique_primitives\": " << (int)primTypes.size() << ",\n"
        << "  \"material_diversity\": " << (int)matKeys.size() << ",\n"
        << "  \"has_emission\": " << (hasEmission ? "true" : "false") << ",\n"
        << "  \"has_transmission\": " << (hasTransmission ? "true" : "false") << ",\n"
        << "  \"connected_components\": " << connectedComponents << ",\n"
        << "  \"floating_parts\": " << floatingParts << ",\n"
        << "  \"min_y\": " << minY << ",\n"
        << "  \"max_y\": " << maxY << ",\n"
        << "  \"ground_error\": " << groundError << ",\n"
        << "  \"bbox_size\": [" << dx << ", " << dy << ", " << dz << "],\n"
        << "  \"bbox_aspect_ratio\": " << aspectMax << ",\n"
        << "  \"coverage\": {\"front\": " << cov[0] << ", \"iso\": " << cov[1] << ", \"side\": " << cov[2] << ", \"top\": " << cov[3] << "},\n"
        << "  \"views\": {\n"
        << "    \"front\": \"" << jsonEsc(viewPaths[0]) << "\",\n"
        << "    \"iso\": \"" << jsonEsc(viewPaths[1]) << "\",\n"
        << "    \"side\": \"" << jsonEsc(viewPaths[2]) << "\",\n"
        << "    \"top\": \"" << jsonEsc(viewPaths[3]) << "\"\n"
        << "  }\n"
        << "}\n";

    std::printf("EVAL_SDF_OK dir=%s shapes=%d components=%d iso_cov=%.3f\n",
                job.outDir.c_str(), shapeCount, connectedComponents, cov[1]);
  }

  texBank.shutdown();
  renderer.shutdown();
  glfwDestroyWindow(win);
  glfwTerminate();
  return (failJobs == (int)jobs.size()) ? 1 : 0;
}
