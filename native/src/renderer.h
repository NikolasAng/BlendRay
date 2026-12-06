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
  void render(SceneState& state, const TextureBank& texBank, int winW, int winH, float panelOffsetPx, bool interacting);
  bool savePng(const std::string& path, int winW, int winH);

  int frameCount() const { return m_sample; }
  void resetAccum() { m_sample = 0; m_subTile = 0; }
  int texW() const { return m_w; }
  int texH() const { return m_h; }

private:
  GLuint compileShader(GLenum type, const std::string& path, std::string& errOut);
  GLuint m_compProg = 0;
  GLuint m_dispProg = 0;
  GLuint m_vao = 0;
  GLuint m_accumTex = 0;
  GLuint m_ssbo = 0;
  int m_w = 2, m_h = 2;
  int m_sample = 0;
  int m_subTile = 0;
  int m_gpuCount = 0;
};
