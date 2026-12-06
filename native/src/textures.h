#pragma once
#include "gl_loader.h"
#include "scene.h"
#include <string>
#include <vector>

constexpr int TEX_NI = 256;
constexpr int TEX_NC = 512;
constexpr int MAX_TEX_SLOTS = 8;
constexpr int BUILTIN_DEC_COUNT = 10;
constexpr int TOTAL_DEC_SLOTS = BUILTIN_DEC_COUNT + MAX_TEX_SLOTS; // 0..9 built-in, 10..17 custom

extern const char* FONT_NAMES[6];
extern const char* BUILTIN_TEX_NAMES[BUILTIN_DEC_COUNT];

class TextureBank {
public:
  void init();
  void shutdown();
  bool loadIconSheet(const std::string& path);
  bool loadSliderSheet(const std::string& path);
  bool loadLogo(const std::string& path, GLFWwindow* win = nullptr);
  bool loadImageSdf(const std::string& path, int layer, std::string& errOut);
  bool renderTextSdf(const std::string& text, int fontIdx, int layer, std::string& errOut);
  bool loadDecal(const std::string& path, int layer, std::string& errOut);
  int findFreeImgSlot(const std::vector<Shape>& ops) const;
  int findFreeDecSlot(const std::vector<Shape>& ops, int currentSlot) const;

  GLuint imgTex() const { return m_imgTex; }
  GLuint colTex() const { return m_colTex; }
  GLuint decTex() const { return m_decTex; }
  GLuint iconTex() const { return m_iconTex; }
  GLuint sliderTex() const { return m_sliderTex; }
  GLuint logoTex() const { return m_logoTex; }

private:
  GLuint m_imgTex = 0;
  GLuint m_colTex = 0;
  GLuint m_decTex = 0;
  GLuint m_iconTex = 0;
  GLuint m_sliderTex = 0;
  GLuint m_logoTex = 0;
};
