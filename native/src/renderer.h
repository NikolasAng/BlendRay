#pragma once
#include "gl_loader.h"
#include "scene.h"
#include "textures.h"
#include <string>

class ComputeRenderer {
public:
  bool init(const std::string& shaderDir, std::string& errOut);
  void shutdown();
  void resize(int winW, int winH, float scale);
  void uploadScene(const SceneState& state);
  void render(SceneState& state, const TextureBank& texBank, int winW, int winH, float panelOffsetPx, bool interacting, bool renderDisplay = true);
  bool renderAccumToPng(const std::string& path, bool denoise);
  bool savePng(const std::string& path, bool denoise = false);

  int frameCount() const { return m_sample; }
  void resetAccum() { m_sample = 0; m_subTile = 0; }
  int texW() const { return m_w; }
  int texH() const { return m_h; }
  void setForceNoTile(bool v) { m_forceNoTile = v; if (v) { m_tileGrid = 1; m_subTile = 0; } }
  int currentTileGrid() const { return m_tileGrid; }
  double lastDispatchMs() const { return m_lastDispatchMs; }
  bool sampleInProgress() const { return m_subTile > 0; }
  bool gpuResetOccurred() const { return m_gpuReset; }
  bool restart(std::string& errOut);
  void setBenchAblation(int maxSteps, bool shadowsOn, bool texturesOn) {
    m_maxSteps = maxSteps; m_shadowsOn = shadowsOn; m_texturesOn = texturesOn;
  }
  double measureDisplayPassMs(bool denoise);

private:
  GLuint compileShader(GLenum type, const std::string& path, std::string& errOut, const std::string& extraDefine = "");
  void updatePresentTexture();
  std::string m_shaderDir;
  GLuint m_compProg = 0;
  GLuint m_modelCompProg = 0;
  GLuint m_dispProg = 0;
  GLuint m_vao = 0;
  GLuint m_accumTex = 0;
  GLuint m_presentTex = 0;
  GLuint m_accumFbo = 0;
  GLuint m_ssbo = 0;
  GLuint m_exportFbo = 0;
  GLuint m_exportTex = 0;
  GLuint m_tileTimerQuery = 0;
  int m_presentW = 0;
  int m_presentH = 0;
  bool m_hasPresent = false;
  float m_modelScaleMul = 1.0f;
  int m_exportW = 0;
  int m_exportH = 0;
  int m_w = 2, m_h = 2;
  int m_sample = 0;
  int m_subTile = 0;
  int m_tileGrid = 8; // Conservative initial tile grid (8x8)
  bool m_forceNoTile = false;
  bool m_prevModelMode = true;
  bool m_gpuReset = false;
  double m_lastDispatchMs = 0.0;
  int m_gpuCount = 0;
  int m_maxSteps = 96;
  bool m_shadowsOn = true;
  bool m_texturesOn = true;

  // Cached uniform locations (populated once in init(), cleared in shutdown())
  struct CompUniforms {
    GLint uN = -1, uB = -1, uGroundMode = -1, uModelMode = -1, uOrtho = -1;
    GLint uTileIdx = -1, uTileGrid = -1, uRes = -1, uOff = -1;
    GLint uCam = -1, uTarget = -1, uSun = -1;
    GLint uSunCol = -1, uGroundCol = -1, uBackdropCol = -1;
    GLint uF = -1, uFocal = -1, uOrthoScale = -1, uSunI = -1, uSky = -1;
    GLint uDofAper = -1, uDofFocus = -1;
    GLint uPtOn = -1, uPtPos = -1, uPtCol = -1, uPtI = -1;
    GLint uRimOn = -1, uRimPos = -1, uRimCol = -1, uRimI = -1;
    GLint uFireflyClamp = -1, uSunSoftness = -1;
    GLint uUseHdri = -1, uHdriRot = -1, uEnvTotalLum = -1, uEnvDims = -1;
    GLint uMaxSteps = -1, uShadowsOn = -1, uTexturesOn = -1;
  } m_cu, m_mu;
  struct {
    GLint uTex = -1, uDenoise = -1, uRes = -1;
  } m_du;
};
