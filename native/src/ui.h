#pragma once
#include "scene.h"
#include "renderer.h"
#include "textures.h"
#include "ai_worker_runner.h"
#include "sdf_ai_runner.h"
#include "imgui.h"
#include <vector>

struct UiContext {
  bool showInspector = true;
  bool showSettings = false;
  int settingsTab = 0;

  // Typography & HiDPI scale
  ImFont* fontRegular = nullptr;
  ImFont* fontBold    = nullptr;
  ImFont* fontMono    = nullptr;
  float uiScale       = 1.0f;

  // Resizable 4-column studio panel widths (base pixels, scaled via applyUiScale)
  float sceneW  = 200.0f;
  float strokeW = 225.0f;
  float gizmoW  = 220.0f;
  float matterW = 235.0f;
  int activeSplitter = -1; // 0: Scene|Stroke, 1: Stroke|VP, 2: VP|Gizmo, 3: Gizmo|Matter

  // Layout test telemetry (verified by --test-ui-dpi)
  float lastBrandMaxX      = 0.0f;
  float lastRightGroupMinX = 0.0f;
  float lastExportMaxX     = 0.0f;

  // Gizmo drag state
  bool gizmoDragging = false;
  int gizmoActiveKind = 0; // 1=moveAxis, 2=movePlane, 3=scaleAxis, 4=curvePt, 5=rotateRing, 6=surfaceSlide, 7=planarMove, 8=uniformScale, 9=round, 10=blendK
  int gizmoAxis = 0;
  Vec3 dragStartPos;
  Vec3 dragStartSize;
  Vec3 dragStartRot;
  Vec3 dragStartCp;
  Vec3 dragPlaneHit0;
  Vec3 dragPlaneNormal = {0, 1, 0};
  float dragStartVal = 0.0f;
  float dragStartMouseX = 0.0f;
  float dragStartMouseY = 0.0f;
  float dragT0 = 0.0f;
  float dragAng0 = 0.0f;
  Mat3 dragR0;
  Mat3 dragInvR0;
  Vec3 dragWorldP0;
  Vec3 dragAxisVec;
  std::string gizmoHudText;

  // Live Shift+Gizmo Array Duplicates
  std::vector<int> dupIds;

  // Group resize snapshot (for drift-free 3D gizmo & Gizmo panel scaling of SHAPE_GROUP)
  std::vector<Shape> dragGroupSnap;
  float groupScaleUi = 1.0f;
  Vec3 groupAxisScaleUi = {1.0f, 1.0f, 1.0f};
  int groupPanelScaleId = -1;

  // Inline rename state (Groups, Shapes/Strokes, Imported Meshes)
  int renameTargetId = -1;
  bool renameTargetIsMesh = false;
  bool renameFocusPending = false;
  char renameBuf[96] = {};

  // Floating History Window & Scene Editor toggles
  bool showHistoryWindow = false;
  bool showSceneEditor = false;
  char sceneEditorFilter[64] = {};

  // Drag & Drop stroke from toolbar to 3D viewport
  int draggingStrokeType = -1;

  // Interactive Command Console
  char consoleBuf[128] = {};

  // Right-click 3D viewport context menu trigger
  bool openViewportMenu = false;
  bool ctxHitShape = false;
  Vec3 ctxDropPos = {0, 0, 0};

  // Project save/load & autosave state
  std::string currentProjectPath;
  std::string recentCfgPath;
  std::string autosavePath;
  std::vector<std::string> recentFiles;
  bool suppressDirtyMark = true;
  bool autosaveDirty = false;
  bool allowForceClose = false;
  bool showUnsavedModal = false;
  bool showRecoveryPrompt = false;
  int pendingAction = 0; // 0=none, 1=new, 2=open, 3=quit, 4=openRecent, 5..9=preset
  std::string pendingOpenPath;
  bool triggerNewProject = false;
  bool triggerOpenProject = false;
  bool triggerSaveProject = false;
  bool triggerSaveProjectAs = false;
  AiWorkerRunner aiWorker;
  std::string exeDir;
  char aiImgPath[512] = {};
  int aiDeviceIdx = 0;
  bool aiRemoveBg = true;
  int aiBackendIdx = 0; // 0=triposr, 1=hunyuan3d, 2=cloud_tripo, 3=cloud_fal
  int aiQualityIdx = 1; // 0=Fast(192), 1=Balanced(256), 2=High(320)
  float aiSmoothStrength = 0.65f;
  bool aiBakeTex = false;
  char aiApiKey[256] = {};
  SdfAiRunner sdfAi;
  int sdfEngineIdx = 0; // 0 = Instant Composer (Offline), 1 = Small Model (1.5B GGUF), 2 = Local Ollama
  char sdfOllamaUrl[128] = "http://127.0.0.1:11434";
  char sdfModel[128] = "qwen2.5:7b";
  int sdfModelIdx = 0;
  char sdfPrompt[1024] = {};
  char sdfRefImg[512] = {};
  bool sdfRefineSel = false;
  bool sdfPendingReplace = false;
};

void applyRayFieldTheme(bool dark);
bool performProjectSave(UiContext& ui, SceneState& state, const TextureBank& texBank, bool saveAs);
bool performProjectOpen(UiContext& ui, SceneState& state, TextureBank& texBank, const std::string& path);
void drawRayFieldUI(UiContext& ui, SceneState& state, ComputeRenderer& renderer, TextureBank& texBank, int winW, int winH, float panelOffX, float fps);
