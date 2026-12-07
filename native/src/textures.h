#pragma once
#include "gl_loader.h"
#include "scene.h"
#include <string>
#include <vector>

constexpr int TEX_NI = 256;
constexpr int TEX_NC = 512;
constexpr int MAX_TEX_SLOTS = 8;
constexpr int MAX_CUSTOM_DEC_SLOTS = 16;
constexpr int BUILTIN_DEC_COUNT = 10;
constexpr int TOTAL_DEC_SLOTS = BUILTIN_DEC_COUNT + MAX_CUSTOM_DEC_SLOTS; // 0..9 built-in, 10..25 custom/HD
constexpr int MESH_SDF_RES = 128;
constexpr int MAX_MESH_SDF_SLOTS = 4;
constexpr int GLYPH_PRESET_COUNT = 16;

struct HdTextureEntry {
  std::string name;
  std::string category;
  std::string fullPath;
  float roughness = 0.5f;
  float metallic = 0.0f;
};

extern const char* FONT_NAMES[6];
extern const char* BUILTIN_TEX_NAMES[BUILTIN_DEC_COUNT];
extern const char* GLYPH_NAMES[GLYPH_PRESET_COUNT];

class TextureBank {
public:
  void init();
  void shutdown();
  bool loadIconSheet(const std::string& path);
  bool loadSliderSheet(const std::string& path);
  bool loadLogo(const std::string& path, GLFWwindow* win = nullptr);
  bool loadImageSdf(const std::string& path, int layer, std::string& errOut);
  bool loadImageSdfFromMemory(const std::vector<uint8_t>& fileBytes, int layer, const std::string& origPath, std::string& errOut);
  bool renderTextSdf(const std::string& text, int fontIdx, int layer, std::string& errOut);
  bool renderGlyphSdf(int glyphIdx, int layer, std::string& errOut);
  bool loadSvgSdf(const std::string& path, int layer, std::string& errOut);
  bool bakeMeshSdf(const std::string& path, int slot, std::string& errOut);
  bool loadDecal(const std::string& path, int layer, std::string& errOut);
  bool loadDecalFromMemory(const std::vector<uint8_t>& fileBytes, int layer, const std::string& origPath, std::string& errOut);
  void buildStudioHdri();
  bool loadHdri(const std::string& path, std::string& errOut);
  int findFreeImgSlot(const std::vector<Shape>& ops) const;
  int findFreeDecSlot(const std::vector<Shape>& ops, int currentSlot) const;
  int findOrAllocDecSlotForPath(const std::vector<Shape>& ops, const std::string& fullPath) const;
  int findFreeMeshSdfSlot(const std::vector<Shape>& ops) const;
  int scanHdTextureLibrary(const std::string& exeDir);
  const std::vector<HdTextureEntry>& hdTextures() const { return m_hdTextures; }
  const std::string& indoorHdriPath() const { return m_indoorHdriPath; }

  const std::vector<uint8_t>& imgRawBytes(int slot) const { return m_imgRawBytes[slot]; }
  const std::string& imgPath(int slot) const { return m_imgPaths[slot]; }
  const std::vector<uint8_t>& decRawBytes(int customIdx) const { return m_decRawBytes[customIdx]; }
  const std::string& decPath(int customIdx) const { return m_decPaths[customIdx]; }

  GLuint imgTex() const { return m_imgTex; }
  GLuint colTex() const { return m_colTex; }
  GLuint decTex() const { return m_decTex; }
  GLuint iconTex() const { return m_iconTex; }
  GLuint sliderTex() const { return m_sliderTex; }
  GLuint logoTex() const { return m_logoTex; }
  GLuint envMapTex() const { return m_envMap; }
  GLuint envCondCdfTex() const { return m_envCondCdf; }
  GLuint envMargCdfTex() const { return m_envMargCdf; }
  GLuint meshSdfTex() const { return m_meshSdfTex; }
  int envW() const { return m_envW; }
  int envH() const { return m_envH; }
  float envTotalLum() const { return m_envTotalLum; }

private:
  bool uploadImageRaw(const uint8_t* rgba, int w, int h, int layer, std::string& errOut);
  bool uploadDecalRaw(const uint8_t* rgba, int w, int h, int layer);
  void uploadHdriData(const float* rgbData, int w, int h);
  GLuint m_imgTex = 0;
  GLuint m_colTex = 0;
  GLuint m_decTex = 0;
  GLuint m_iconTex = 0;
  GLuint m_sliderTex = 0;
  GLuint m_logoTex = 0;
  GLuint m_envMap = 0;
  GLuint m_envCondCdf = 0;
  GLuint m_envMargCdf = 0;
  GLuint m_meshSdfTex = 0;
  int m_envW = 0;
  int m_envH = 0;
  float m_envTotalLum = 1.0f;
  std::vector<uint8_t> m_imgRawBytes[MAX_TEX_SLOTS];
  std::string m_imgPaths[MAX_TEX_SLOTS];
  std::vector<uint8_t> m_decRawBytes[MAX_CUSTOM_DEC_SLOTS];
  std::string m_decPaths[MAX_CUSTOM_DEC_SLOTS];
  std::vector<HdTextureEntry> m_hdTextures;
  std::string m_indoorHdriPath;
};
