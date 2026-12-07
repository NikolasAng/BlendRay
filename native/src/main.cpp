#include "gl_loader.h"
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include <dwmapi.h>
#include "scene.h"
#include "textures.h"
#include "renderer.h"
#include "exporter.h"
#include "mesh_asset.h"
#include "project.h"
#include "bench.h"
#include "schematics.h"
#include "sdf_composer.h"
#include "ui.h"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include <cstdio>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <string>

// Request discrete GPU (AMD RX 7600 / NVIDIA) on Windows hybrid graphics
extern "C" {
  __declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
  __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

static std::string getExeDir() {
  char buf[MAX_PATH] = {};
  GetModuleFileNameA(nullptr, buf, MAX_PATH);
  std::string s(buf);
  size_t pos = s.find_last_of("\\/");
  return pos != std::string::npos ? s.substr(0, pos) : ".";
}

int main(int argc, char** argv) {
  loadExternalSchematicsDb(getExeDir());
  for (int i = 1; i < argc; i++) {
    if (std::strcmp(argv[i], "--bench") == 0) {
      return runBenchCli(argc, argv, getExeDir());
    }
    if (std::strcmp(argv[i], "--test-project") == 0) {
      return runProjectTestCli(getExeDir());
    }
    if (std::strcmp(argv[i], "--test-ui-dpi") == 0) {
      return runUiDpiTestCli();
    }
    if (std::strcmp(argv[i], "--test-group-gizmo") == 0) {
      return runGroupGizmoTestCli();
    }
    if (std::strcmp(argv[i], "--test-mesh-import") == 0) {
      return runMeshImportTestCli(getExeDir());
    }
    if (std::strcmp(argv[i], "--test-blend") == 0 && i + 1 < argc) {
      ImportedMesh bm;
      std::string berr;
      if (!loadImportedMesh(argv[i + 1], bm, berr, 2.0f)) {
        std::fprintf(stderr, "BLEND_TEST_FAIL %s\n", berr.c_str());
        return 1;
      }
      std::printf("BLEND_TEST_PASS name=\"%s\" verts=%zu tris=%zu tex=%dx%d aabb=[%.2f..%.2f, %.2f..%.2f, %.2f..%.2f]\n",
                  bm.name.c_str(), bm.positions.size() / 3, bm.indices.size() / 3, bm.texW, bm.texH,
                  bm.aabbMin.x, bm.aabbMax.x, bm.aabbMin.y, bm.aabbMax.y, bm.aabbMin.z, bm.aabbMax.z);
      return 0;
    }
    if (std::strcmp(argv[i], "--test-sdf-gen") == 0) {
      return runSdfGenTestCli(getExeDir());
    }
    if (std::strcmp(argv[i], "--eval-sdf-json") == 0 || std::strcmp(argv[i], "--eval-sdf-batch") == 0) {
      return runEvalSdfCli(argc, argv, getExeDir());
    }
    if (std::strcmp(argv[i], "--export-schematics-dataset") == 0 && i + 1 < argc) {
      int cnt = 0;
      std::string err;
      if (!exportSchematicsDatasetJsonl(argv[i + 1], cnt, err)) {
        std::fprintf(stderr, "Export failed: %s\n", err.c_str());
        return 1;
      }
      std::printf("EXPORTED_SCHEMATICS_DATASET count=%d path=%s\n", cnt, argv[i + 1]);
      return 0;
    }
  }

  if (!glfwInit()) {
    MessageBoxA(nullptr, "Failed to initialize GLFW.", "RayField", MB_ICONERROR);
    return 1;
  }

  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_SAMPLES, 0);
  glfwWindowHint(GLFW_CONTEXT_ROBUSTNESS, GLFW_LOSE_CONTEXT_ON_RESET);

  GLFWwindow* win = glfwCreateWindow(1440, 860, "BlendRay — Native C++ SDF Modeler & Path Tracer", nullptr, nullptr);
  if (!win) {
    glfwWindowHint(GLFW_CONTEXT_ROBUSTNESS, GLFW_NO_ROBUSTNESS);
    win = glfwCreateWindow(1440, 860, "BlendRay — Native C++ SDF Modeler & Path Tracer", nullptr, nullptr);
  }
  if (!win) {
    MessageBoxA(nullptr, "Failed to create OpenGL 4.6 window.", "BlendRay", MB_ICONERROR);
    glfwTerminate();
    return 1;
  }
  glfwMakeContextCurrent(win);
  glfwSwapInterval(1);

  // Seamless Windows 11/10 Dark Title Bar matching BlendRay obsidian chrome (#101319)
  {
    HWND hwnd = glfwGetWin32Window(win);
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &dark, sizeof(dark));
    COLORREF captionCol = RGB(16, 19, 25);
    DwmSetWindowAttribute(hwnd, 35 /*DWMWA_CAPTION_COLOR*/, &captionCol, sizeof(captionCol));
    COLORREF borderCol = RGB(36, 42, 56);
    DwmSetWindowAttribute(hwnd, 34 /*DWMWA_BORDER_COLOR*/, &borderCol, sizeof(borderCol));
  }

  if (!loadGL46()) {
    MessageBoxA(nullptr, "Failed to load OpenGL 4.6 Compute Shader functions.", "BlendRay", MB_ICONERROR);
    glfwDestroyWindow(win);
    glfwTerminate();
    return 1;
  }

  // Dear ImGui setup with HiDPI Segoe UI font
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

  float xscale = 1.0f, yscale = 1.0f;
  glfwGetWindowContentScale(win, &xscale, &yscale);
  float uiScale = std::max(1.0f, std::min(2.2f, xscale));
  float fontPx = std::round(16.0f * uiScale);
  ImFont* fReg = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", fontPx);
  if (!fReg) fReg = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\arial.ttf", fontPx);
  if (!fReg) { io.Fonts->AddFontDefault(); io.FontGlobalScale = 1.3f * uiScale; }
  ImFont* fBold = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\seguisb.ttf", std::round(15.5f * uiScale));
  ImFont* fMono = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\consola.ttf", std::round(14.0f * uiScale));

  applyRayFieldTheme(true);
  ImGui::GetStyle().ScaleAllSizes(uiScale);
  ImGui_ImplGlfw_InitForOpenGL(win, true);
  ImGui_ImplOpenGL3_Init("#version 460 core");

  ComputeRenderer renderer;
  std::string shaderErr;
  if (!renderer.init(getExeDir() + "/shaders", shaderErr)) {
    MessageBoxA(nullptr, shaderErr.c_str(), "RayField Shader Error", MB_ICONERROR);
    return 1;
  }
  TextureBank texBank;
  texBank.init();
  texBank.loadIconSheet(getExeDir() + "/assets/buttons1.png");
  texBank.loadSliderSheet(getExeDir() + "/assets/sliders_sheet.png");
  texBank.loadLogo(getExeDir() + "/assets/blendray_logo.png", win);
  texBank.scanHdTextureLibrary(getExeDir());

  SceneState state;
  state.loadPresetTokamak(); // Start with the mechanical Tokamak Fusion Core in Model mode!
  state.G.modelMode = true;
  const char* gpuName = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
  if (gpuName) state.statusMsg = std::string("GPU: ") + gpuName;
  UiContext ui;
  ui.fontRegular = fReg;
  ui.fontBold = fBold ? fBold : fReg;
  ui.fontMono = fMono ? fMono : fReg;
  ui.uiScale = uiScale;
  {
    float pScale = std::min(1.5f, uiScale);
    ui.sceneW  *= pScale;
    ui.strokeW *= pScale;
    ui.gizmoW  *= pScale;
    ui.matterW *= pScale;
  }
  ui.exeDir = getExeDir();
  ui.aiWorker.detectEnvironment(ui.exeDir);
  {
    const AiWorkerEnv& env = ui.aiWorker.env();
    bool hasNvidiaGpu = false;
    if (gpuName) {
      std::string gLower = gpuName;
      for (char& c : gLower) c = (char)std::tolower((unsigned char)c);
      hasNvidiaGpu = (gLower.find("nvidia") != std::string::npos);
    }
    bool preferCuda = env.depsReady ? env.cudaAvailable : hasNvidiaGpu;
    ui.aiDeviceIdx = preferCuda ? 0 : 1;
  }
  ui.sdfAi.detectEnvironment(ui.exeDir, ui.sdfOllamaUrl);
  if (!ui.sdfAi.env().models.empty()) {
    ui.sdfModelIdx = 0;
    std::snprintf(ui.sdfModel, sizeof(ui.sdfModel), "%s", ui.sdfAi.env().models[0].c_str());
  }
  ui.recentCfgPath = ui.exeDir + "/recent_files.txt";
  ui.autosavePath = ui.exeDir + "/autosave_recovery.blendray";
  ui.recentFiles = loadRecentFiles(ui.recentCfgPath);
  if (std::filesystem::exists(ui.autosavePath)) {
    ui.showRecoveryPrompt = true;
  }

  std::string lastWinTitle;
  double lastAutosaveTime = glfwGetTime();

  bool draggingCam = false;
  bool draggingPan = false;
  bool rightClickStart = false;
  double downX = 0, downY = 0, lastX = 0, lastY = 0;

  while (!ui.allowForceClose) {
    if (glfwWindowShouldClose(win)) {
      if (state.projectDirty) {
        glfwSetWindowShouldClose(win, GLFW_FALSE);
        ui.pendingAction = 3;
        ui.pendingOpenPath.clear();
        ui.showUnsavedModal = true;
      } else {
        break;
      }
    }
    glfwPollEvents();
    int winW, winH;
    glfwGetFramebufferSize(win, &winW, &winH);
    if (winW < 10 || winH < 10) continue;

    // Start ImGui frame FIRST so io.MouseWheel, io.WantCaptureMouse, and IsKeyPressed are fresh!
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    // Dynamically center the 3D viewport between the resizable left & right studio panels
    float panelOffX = ui.showInspector ? ((ui.sceneW + ui.strokeW) - (ui.gizmoW + ui.matterW)) * 0.5f : 0.0f;

    // ---- Camera & Viewport Input (when ImGui, Gizmo & Splitters don't own mouse) ----
    if (!io.WantCaptureMouse && !ui.gizmoDragging && ui.activeSplitter < 0) {
      double mx, my;
      glfwGetCursorPos(win, &mx, &my);
      bool lDown = glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
      bool rDown = glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS ||
                   glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS;

      if (!draggingCam && (lDown || rDown)) {
        draggingCam = true;
        draggingPan = rDown || io.KeyShift;
        rightClickStart = (glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS);
        downX = lastX = mx;
        downY = lastY = my;
      } else if (draggingCam) {
        if (!lDown && !rDown) {
          bool isShortClick = std::hypot(mx - downX, my - downY) < 5.0;
          if (isShortClick && rightClickStart) {
            // Short Right-Click in 3D viewport -> open context menu!
            Vec3 ro, rd;
            rayAtPixel((float)mx, (float)my, (float)winW, (float)winH, panelOffX, state.cam, state.G.fov, state.G.ortho, ro, rd);
            PickResult pk = pickRayCpu(state.ops, ro, rd, -1, state.pickReplaceOps);
            if (pk.hit && pk.hitIndex >= 0 && pk.hitIndex < (int)state.ops.size()) {
              state.selId = state.ops[pk.hitIndex].id;
              ui.ctxHitShape = true;
              ui.ctxDropPos = pk.point;
            } else {
              ui.ctxHitShape = false;
              float den = rd.y;
              if (std::abs(den) > 1e-4f && (-ro.y / den) > 0.0f) ui.ctxDropPos = ro + rd * (-ro.y / den);
              else ui.ctxDropPos = state.cam.target;
            }
            ui.openViewportMenu = true;
          } else if (!draggingPan && isShortClick) {
            Vec3 ro, rd;
            rayAtPixel((float)mx, (float)my, (float)winW, (float)winH, panelOffX, state.cam, state.G.fov, state.G.ortho, ro, rd);
            PickResult pk = pickRayCpu(state.ops, ro, rd, -1, state.pickReplaceOps);
            if (pk.hit && pk.hitIndex >= 0 && pk.hitIndex < (int)state.ops.size()) {
              state.selId = state.ops[pk.hitIndex].id;
            }
          }
          draggingCam = false;
          rightClickStart = false;
        } else {
          float dx = (float)(mx - lastX);
          float dy = (float)(my - lastY);
          lastX = mx; lastY = my;
          if (std::abs(dx) > 0.01f || std::abs(dy) > 0.01f) {
            if (draggingPan) {
              CamBasis C = getCameraBasis(state.cam);
              float sp = state.cam.dist * 0.0018f;
              state.cam.target = state.cam.target + C.rt * (-dx * sp) + C.u * (dy * sp);
            } else {
              state.cam.yaw -= dx * 0.008f;
              state.cam.pitch = clampf(state.cam.pitch + dy * 0.008f, -1.48f, 1.48f);
            }
            state.renderDirty = true;
          }
        }
      }

      if (std::abs(io.MouseWheel) > 0.001f) {
        state.cam.dist = clampf(state.cam.dist * std::exp(-io.MouseWheel * 0.14f), 1.0f, 18.0f);
        state.renderDirty = true;
      }
    }

    // ---- Keyboard Shortcuts ----
    if (!io.WantCaptureKeyboard) {
      if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_N, false)) ui.triggerNewProject = true;
      if (io.KeyCtrl && !io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_O, false)) ui.triggerOpenProject = true;
      if (io.KeyCtrl && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_S, false)) ui.triggerSaveProjectAs = true;
      else if (io.KeyCtrl && !io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_S, false)) ui.triggerSaveProject = true;
      if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z, false)) { if (state.undo()) { state.projectDirty = true; ui.autosaveDirty = true; } }
      if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Y, false)) { if (state.redo()) { state.projectDirty = true; ui.autosaveDirty = true; } }
      if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D, false) && state.selected()) {
        int idx = state.selectedIndex();
        if (idx >= 0 && (int)state.ops.size() < MAX_GPU_SHAPES) {
          Shape cp = state.ops[idx];
          cp.id = state.allocId();
          cp.name += " Copy";
          cp.pos.x += 0.25f;
          state.ops.insert(state.ops.begin() + idx + 1, cp);
          state.selId = cp.id;
          state.commitUndo();
          state.sceneDirty = state.renderDirty = state.projectDirty = true;
          ui.autosaveDirty = true;
          state.statusMsg = "Duplicated stroke.";
        }
      }
      if (ImGui::IsKeyPressed(ImGuiKey_W, false)) state.gizmoMode = 0;
      if (ImGui::IsKeyPressed(ImGuiKey_E, false)) state.gizmoMode = 1;
      if (ImGui::IsKeyPressed(ImGuiKey_R, false)) state.gizmoMode = 2;
      if (ImGui::IsKeyPressed(ImGuiKey_G, false)) state.gizmoMode = 3;
      if (ImGui::IsKeyPressed(ImGuiKey_M, false)) { state.G.modelMode = !state.G.modelMode; state.renderDirty = true; }
      if (ImGui::IsKeyPressed(ImGuiKey_O, false)) { state.G.ortho = !state.G.ortho; state.renderDirty = true; }
      if (ImGui::IsKeyPressed(ImGuiKey_Tab, false)) { ui.showInspector = !ui.showInspector; state.renderDirty = true; }
      if (ImGui::IsKeyPressed(ImGuiKey_F, false) && state.selected()) {
        Shape* s = state.selected();
        state.cam.target = s->pos;
        state.cam.dist = clampf(std::max({s->size.x, s->size.y, s->size.z, 0.35f}) * 4.2f, 1.8f, 12.0f);
        state.renderDirty = true;
      }
      if (ImGui::IsKeyPressed(ImGuiKey_Delete, false) && state.selected()) {
        int idx = state.selectedIndex();
        state.ops.erase(state.ops.begin() + idx);
        state.selId = state.ops.empty() ? -1 : state.ops[std::min(idx, (int)state.ops.size() - 1)].id;
        state.commitUndo(); state.sceneDirty = state.renderDirty = true;
      }
    }

    // Track project dirty flag on scene mutations & periodic 60s autosave
    if (state.sceneDirty) {
      if (ui.suppressDirtyMark) ui.suppressDirtyMark = false;
      else { state.projectDirty = true; ui.autosaveDirty = true; }
    }
    double nowSec = glfwGetTime();
    if (state.projectDirty && ui.autosaveDirty && (nowSec - lastAutosaveTime) >= 60.0) {
      std::string aErr;
      if (saveProjectFile(ui.autosavePath, state, texBank, aErr)) ui.autosaveDirty = false;
      lastAutosaveTime = nowSec;
    }

    // Update window title with filename + dirty '*' marker
    {
      std::string fname = ui.currentProjectPath.empty()
        ? "Untitled"
        : std::filesystem::path(ui.currentProjectPath).filename().string();
      std::string title = "BlendRay — " + fname + (state.projectDirty ? " *" : "") + " — SDF Modeler & Path Tracer";
      if (title != lastWinTitle) {
        glfwSetWindowTitle(win, title.c_str());
        lastWinTitle = title;
      }
    }

    // ---- Render Compute Path Tracer ----
    bool interacting = draggingCam || ui.gizmoDragging;
    renderer.render(state, texBank, winW, winH, panelOffX, interacting);

    // ---- Build & Render Dear ImGui ----
    drawRayFieldUI(ui, state, renderer, texBank, winW, winH, panelOffX, io.Framerate);
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    glfwSwapBuffers(win);
  }

  // Clean exit removes crash-recovery file
  ui.aiWorker.shutdown();
  ui.sdfAi.shutdown();
  for (auto& m : state.importedMeshes) renderer.releaseMeshGpu(m);
  DeleteFileA(ui.autosavePath.c_str());
  texBank.shutdown();
  renderer.shutdown();
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();
  glfwDestroyWindow(win);
  glfwTerminate();
  return 0;
}
