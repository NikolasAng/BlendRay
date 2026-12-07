#include "textures.h"
#include "mesh_asset.h"
#include <cmath>
#include <cstring>
#include <algorithm>
#include <fstream>
#include <set>
#include <queue>
#include <sstream>
#include <cctype>
#include <filesystem>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

const char* FONT_NAMES[6] = {
  "Segoe UI Bold",
  "Impact",
  "Georgia Bold",
  "Consolas Bold",
  "Arial Black",
  "Trebuchet MS Bold"
};

static const char* WIN_FONT_FACES[6] = {
  "Segoe UI", "Impact", "Georgia", "Consolas", "Arial Black", "Trebuchet MS"
};

const char* BUILTIN_TEX_NAMES[BUILTIN_DEC_COUNT] = {
  "Checker", "Carbon", "Brushed", "Wood", "Marble",
  "Brick", "Hex Tech", "Stripes", "Dots", "Circuit"
};

const char* GLYPH_NAMES[GLYPH_PRESET_COUNT] = {
  "Star", "Heart", "Lightning", "Shield",
  "Crown", "Arrow", "Gear", "Crescent",
  "Cross", "Diamond", "Leaf", "Flame",
  "Note", "Hex Badge", "Key", "Sun"
};

static float hash21(float x, float y) {
  float h = std::sin(x * 127.1f + y * 311.7f) * 43758.5453f;
  return h - std::floor(h);
}

static float perHash21(int ix, int iy, int px, int py) {
  int wx = ((ix % px) + px) % px;
  int wy = ((iy % py) + py) % py;
  return hash21((float)wx, (float)wy);
}

static float perNoise(float x, float y, int px, int py) {
  int ix = (int)std::floor(x), iy = (int)std::floor(y);
  float fx = x - (float)ix, fy = y - (float)iy;
  float ux = fx * fx * (3.0f - 2.0f * fx);
  float uy = fy * fy * (3.0f - 2.0f * fy);
  float a = perHash21(ix,     iy,     px, py);
  float b = perHash21(ix + 1, iy,     px, py);
  float c = perHash21(ix,     iy + 1, px, py);
  float d = perHash21(ix + 1, iy + 1, px, py);
  return (a * (1.0f - ux) + b * ux) * (1.0f - uy) + (c * (1.0f - ux) + d * ux) * uy;
}

static float perFbm(float x, float y, int px, int py) {
  float v = 0.0f, amp = 0.5f;
  for (int i = 0; i < 4; i++) {
    v += amp * perNoise(x, y, px, py);
    x *= 2.0f; y *= 2.0f;
    px *= 2; py *= 2;
    amp *= 0.5f;
  }
  return v;
}

static std::vector<uint8_t> buildBuiltinTexture(int idx, int N) {
  std::vector<uint8_t> out((size_t)N * N * 4);
  for (int y = 0; y < N; y++) {
    float v = (float)y / N;
    for (int x = 0; x < N; x++) {
      float u = (float)x / N;
      float r = 0.8f, g = 0.8f, b = 0.8f;

      if (idx == 0) { // Checker
        int c = ((int)(u * 8.0f) + (int)(v * 8.0f)) & 1;
        r = g = b = c ? 0.92f : 0.16f;
      } else if (idx == 1) { // Carbon Fiber
        int gx = (int)(u * 32.0f), gy = (int)(v * 32.0f);
        float fx = (u * 32.0f) - gx, fy = (v * 32.0f) - gy;
        bool horiz = ((gx + gy) & 1) == 0;
        float shade = horiz ? (0.14f + 0.18f * std::sin(fx * 3.14159f)) : (0.10f + 0.16f * std::sin(fy * 3.14159f));
        r = shade * 0.95f; g = shade; b = shade * 1.08f;
      } else if (idx == 2) { // Brushed Steel (tileable)
        float streak = 0.58f + 0.14f * perNoise(u * 4.0f, v * 160.0f, 4, 160) + 0.08f * perNoise(u * 12.0f, v * 48.0f, 12, 48);
        r = streak * 0.94f; g = streak * 0.97f; b = streak * 1.03f;
      } else if (idx == 3) { // Realistic Tileable Wood Grain (rings + organic warp + fine pores)
        float warp = (perFbm(u * 3.0f, v * 2.0f, 3, 2) - 0.5f) * 1.35f
                   + (perNoise(u * 6.0f, v * 3.0f, 6, 3) - 0.5f) * 0.30f;
        float ringCoord = u * 8.0f + warp;
        float ringWave = 0.5f - 0.5f * std::cos(ringCoord * 2.0f * 3.14159265f);
        float latewood = std::pow(ringWave, 1.85f);
        float pore = perNoise(u * 48.0f, v * 12.0f, 48, 12);
        float poreDark = clampf((pore - 0.62f) * 2.4f) * 0.16f;
        float plankVar = 0.92f + 0.14f * perNoise(u * 4.0f, v * 1.0f, 4, 1);
        r = clampf((0.58f - 0.26f * latewood - poreDark) * plankVar);
        g = clampf((0.36f - 0.19f * latewood - poreDark * 0.8f) * plankVar);
        b = clampf((0.20f - 0.11f * latewood - poreDark * 0.5f) * plankVar);
      } else if (idx == 4) { // Marble (tileable)
        float n = perFbm(u * 6.0f, v * 6.0f, 6, 6);
        float vein = std::pow(std::abs(std::sin((u * 5.0f + v * 3.0f + n * 2.6f) * 3.14159f)), 0.35f);
        r = 0.30f + 0.65f * vein; g = 0.32f + 0.63f * vein; b = 0.36f + 0.60f * vein;
      } else if (idx == 5) { // Brick Wall
        float row = std::floor(v * 10.0f);
        float bx = std::fmod(u * 5.0f + (std::fmod(row, 2.0f) * 0.5f), 1.0f);
        float by = std::fmod(v * 10.0f, 1.0f);
        bool mortar = (bx < 0.06f || by < 0.09f);
        if (mortar) { r = 0.72f; g = 0.70f; b = 0.66f; }
        else {
          float var = 0.85f + 0.25f * hash21(std::floor(u * 5.0f + row * 0.5f), row);
          r = clampf(0.68f * var); g = clampf(0.28f * var); b = clampf(0.20f * var);
        }
      } else if (idx == 6) { // Hex Tech
        float sx = u * 12.0f, sy = v * 12.0f * 0.866f;
        float gx = std::fmod(sx + 0.5f * std::floor(sy), 1.0f) - 0.5f;
        float gy = std::fmod(sy, 1.0f) - 0.5f;
        float d = std::max(std::abs(gx), std::abs(gx) * 0.5f + std::abs(gy) * 0.866f);
        bool edge = d > 0.41f;
        r = edge ? 0.90f : 0.14f; g = edge ? 0.60f : 0.17f; b = edge ? 0.28f : 0.23f;
      } else if (idx == 7) { // Diagonal Stripes
        float s = std::fmod((u + v) * 8.0f, 1.0f);
        bool a = s < 0.5f;
        r = a ? 0.92f : 0.14f; g = a ? 0.68f : 0.15f; b = a ? 0.20f : 0.18f;
      } else if (idx == 8) { // Polka Dots
        float fx = std::fmod(u * 8.0f, 1.0f) - 0.5f;
        float fy = std::fmod(v * 8.0f, 1.0f) - 0.5f;
        bool dot = std::hypot(fx, fy) < 0.24f;
        r = dot ? 0.95f : 0.20f; g = dot ? 0.88f : 0.28f; b = dot ? 0.76f : 0.42f;
      } else { // Circuit Grid
        float fx = std::fmod(u * 10.0f, 1.0f), fy = std::fmod(v * 10.0f, 1.0f);
        bool trace = (fx < 0.08f || fy < 0.08f);
        bool node = std::hypot(fx - 0.04f, fy - 0.04f) < 0.13f;
        if (node) { r = 0.96f; g = 0.68f; b = 0.30f; }
        else if (trace) { r = 0.22f; g = 0.52f; b = 0.68f; }
        else { r = 0.09f; g = 0.12f; b = 0.17f; }
      }

      size_t o = ((size_t)y * N + x) * 4;
      out[o + 0] = (uint8_t)std::clamp((int)(r * 255.0f), 0, 255);
      out[o + 1] = (uint8_t)std::clamp((int)(g * 255.0f), 0, 255);
      out[o + 2] = (uint8_t)std::clamp((int)(b * 255.0f), 0, 255);
      out[o + 3] = 255;
    }
  }
  return out;
}

static void edt1(const std::vector<double>& f, int n, std::vector<double>& d, std::vector<int>& v, std::vector<double>& z) {
  int k = 0;
  v[0] = 0;
  z[0] = -1e20;
  z[1] = 1e20;
  for (int q = 1; q < n; q++) {
    double s;
    for (;;) {
      int p = v[k];
      s = ((f[q] + (double)q * q) - (f[p] + (double)p * p)) / (2.0 * q - 2.0 * p);
      if (s <= z[k]) k--;
      else break;
    }
    k++;
    v[k] = q;
    z[k] = s;
    z[k + 1] = 1e20;
  }
  k = 0;
  for (int q = 0; q < n; q++) {
    while (z[k + 1] < q) k++;
    d[q] = (double)(q - v[k]) * (q - v[k]) + f[v[k]];
  }
}

static std::vector<double> edt2(const std::vector<uint8_t>& on, int N) {
  std::vector<double> g((size_t)N * N), f(N), d(N), z(N + 1);
  std::vector<int> v(N);
  for (int x = 0; x < N; x++) {
    for (int y = 0; y < N; y++) f[y] = on[(size_t)y * N + x] ? 0.0 : 1e9;
    edt1(f, N, d, v, z);
    for (int y = 0; y < N; y++) g[(size_t)y * N + x] = d[y];
  }
  for (int y = 0; y < N; y++) {
    for (int x = 0; x < N; x++) f[x] = g[(size_t)y * N + x];
    edt1(f, N, d, v, z);
    for (int x = 0; x < N; x++) g[(size_t)y * N + x] = d[x];
  }
  return g;
}

static std::vector<uint8_t> resampleFit(const uint8_t* src, int sw, int sh, int dstN, int pad) {
  std::vector<uint8_t> out((size_t)dstN * dstN * 4, 0);
  float sc = (float)(dstN - pad) / (float)std::max(sw, sh);
  float dw = sw * sc, dh = sh * sc;
  float ox = (dstN - dw) * 0.5f, oy = (dstN - dh) * 0.5f;

  for (int y = 0; y < dstN; y++) {
    float sy = (y + 0.5f - oy) / sc - 0.5f;
    if (sy < -0.5f || sy > sh - 0.5f) continue;
    int y0 = std::clamp((int)std::floor(sy), 0, sh - 1);
    int y1 = std::clamp(y0 + 1, 0, sh - 1);
    float fy = std::clamp(sy - y0, 0.0f, 1.0f);
    for (int x = 0; x < dstN; x++) {
      float sx = (x + 0.5f - ox) / sc - 0.5f;
      if (sx < -0.5f || sx > sw - 0.5f) continue;
      int x0 = std::clamp((int)std::floor(sx), 0, sw - 1);
      int x1 = std::clamp(x0 + 1, 0, sw - 1);
      float fx = std::clamp(sx - x0, 0.0f, 1.0f);

      size_t oIdx = ((size_t)y * dstN + x) * 4;
      for (int c = 0; c < 4; c++) {
        float c00 = src[((size_t)y0 * sw + x0) * 4 + c];
        float c10 = src[((size_t)y0 * sw + x1) * 4 + c];
        float c01 = src[((size_t)y1 * sw + x0) * 4 + c];
        float c11 = src[((size_t)y1 * sw + x1) * 4 + c];
        float val = (c00 * (1 - fx) + c10 * fx) * (1 - fy) + (c01 * (1 - fx) + c11 * fx) * fy;
        out[oIdx + c] = (uint8_t)std::clamp((int)std::round(val), 0, 255);
      }
    }
  }
  return out;
}

static std::vector<uint8_t> dilateRgba(const std::vector<uint8_t>& px, int N, bool keepAlpha) {
  std::vector<float> rgb((size_t)N * N * 3, 0.0f);
  std::vector<uint8_t> have((size_t)N * N, 0);
  for (int i = 0; i < N * N; i++) {
    if (px[i * 4 + 3] > 127) {
      have[i] = 1;
      rgb[i * 3 + 0] = px[i * 4 + 0];
      rgb[i * 3 + 1] = px[i * 4 + 1];
      rgb[i * 3 + 2] = px[i * 4 + 2];
    }
  }
  for (int it = 0; it < 16; it++) {
    auto nh = have;
    auto nr = rgb;
    for (int y = 0; y < N; y++) {
      for (int x = 0; x < N; x++) {
        int i = y * N + x;
        if (have[i]) continue;
        float r = 0, g = 0, b = 0; int cnt = 0;
        for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
          int yy = y + dy, xx = x + dx;
          if (yy < 0 || xx < 0 || yy >= N || xx >= N) continue;
          int j = yy * N + xx;
          if (have[j]) { r += rgb[j*3]; g += rgb[j*3+1]; b += rgb[j*3+2]; cnt++; }
        }
        if (cnt) { nh[i] = 1; nr[i*3] = r/cnt; nr[i*3+1] = g/cnt; nr[i*3+2] = b/cnt; }
      }
    }
    have.swap(nh);
    rgb.swap(nr);
  }
  std::vector<uint8_t> out((size_t)N * N * 4);
  for (int y = 0; y < N; y++) {
    for (int x = 0; x < N; x++) {
      int i = y * N + x;
      int o = ((N - 1 - y) * N + x) * 4;
      out[o + 0] = (uint8_t)std::clamp((int)rgb[i*3 + 0], 0, 255);
      out[o + 1] = (uint8_t)std::clamp((int)rgb[i*3 + 1], 0, 255);
      out[o + 2] = (uint8_t)std::clamp((int)rgb[i*3 + 2], 0, 255);
      out[o + 3] = keepAlpha ? px[i*4 + 3] : 255;
    }
  }
  return out;
}

void TextureBank::init() {
  glGenTextures(1, &m_imgTex);
  glf.ActiveTexture(GL_TEXTURE2);
  glBindTexture(GL_TEXTURE_2D_ARRAY, m_imgTex);
  glf.TexStorage3D(GL_TEXTURE_2D_ARRAY, 1, GL_R16F, TEX_NI, TEX_NI, MAX_TEX_SLOTS);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  std::vector<float> ones((size_t)TEX_NI * TEX_NI * MAX_TEX_SLOTS, 1.0f);
  glf.TexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, 0, TEX_NI, TEX_NI, MAX_TEX_SLOTS, GL_RED, GL_FLOAT, ones.data());

  // 3D Volumetric Mesh SDF texture (64 x 64 x 256 = 4 slots of 64^3)
  glGenTextures(1, &m_meshSdfTex);
  glf.ActiveTexture(GL_TEXTURE8);
  glBindTexture(GL_TEXTURE_3D, m_meshSdfTex);
  glf.TexStorage3D(GL_TEXTURE_3D, 1, GL_R16F, MESH_SDF_RES, MESH_SDF_RES, MESH_SDF_RES * MAX_MESH_SDF_SLOTS);
  glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
  {
    const int N = MESH_SDF_RES;
    std::vector<float> defVol((size_t)N * N * N);
    for (int z = 0; z < N; z++) {
      float fz = ((float)z + 0.5f) / (float)N * 2.0f - 1.0f;
      for (int y = 0; y < N; y++) {
        float fy = ((float)y + 0.5f) / (float)N * 2.0f - 1.0f;
        for (int x = 0; x < N; x++) {
          float fx = ((float)x + 0.5f) / (float)N * 2.0f - 1.0f;
          defVol[(size_t)z * N * N + (size_t)y * N + x] = std::sqrt(fx * fx + fy * fy + fz * fz) - 0.72f;
        }
      }
    }
    for (int s = 0; s < MAX_MESH_SDF_SLOTS; s++) {
      glf.TexSubImage3D(GL_TEXTURE_3D, 0, 0, 0, s * N, N, N, N, GL_RED, GL_FLOAT, defVol.data());
    }
  }

  glGenTextures(1, &m_colTex);
  glf.ActiveTexture(GL_TEXTURE3);
  glBindTexture(GL_TEXTURE_2D_ARRAY, m_colTex);
  glf.TexStorage3D(GL_TEXTURE_2D_ARRAY, 6, GL_SRGB8_ALPHA8, TEX_NC, TEX_NC, MAX_TEX_SLOTS);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

  glGenTextures(1, &m_decTex);
  glf.ActiveTexture(GL_TEXTURE4);
  glBindTexture(GL_TEXTURE_2D_ARRAY, m_decTex);
  glf.TexStorage3D(GL_TEXTURE_2D_ARRAY, 6, GL_SRGB8_ALPHA8, TEX_NC, TEX_NC, TOTAL_DEC_SLOTS);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);

  // Populate 10 built-in studio textures into layers 0..9 and generate mipmaps
  for (int i = 0; i < BUILTIN_DEC_COUNT; i++) {
    auto texData = buildBuiltinTexture(i, TEX_NC);
    glf.TexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, i, TEX_NC, TEX_NC, 1, GL_RGBA, GL_UNSIGNED_BYTE, texData.data());
  }
  glf.GenerateMipmap(GL_TEXTURE_2D_ARRAY);

  buildStudioHdri();

  glf.ActiveTexture(GL_TEXTURE0);
}

void TextureBank::shutdown() {
  if (m_imgTex) glDeleteTextures(1, &m_imgTex);
  if (m_colTex) glDeleteTextures(1, &m_colTex);
  if (m_decTex) glDeleteTextures(1, &m_decTex);
  if (m_iconTex) glDeleteTextures(1, &m_iconTex);
  if (m_sliderTex) glDeleteTextures(1, &m_sliderTex);
  if (m_logoTex) glDeleteTextures(1, &m_logoTex);
  if (m_envMap) glDeleteTextures(1, &m_envMap);
  if (m_envCondCdf) glDeleteTextures(1, &m_envCondCdf);
  if (m_envMargCdf) glDeleteTextures(1, &m_envMargCdf);
  if (m_meshSdfTex) glDeleteTextures(1, &m_meshSdfTex);
  m_imgTex = m_colTex = m_decTex = m_iconTex = m_sliderTex = m_logoTex = m_envMap = m_envCondCdf = m_envMargCdf = m_meshSdfTex = 0;
}

bool TextureBank::loadLogo(const std::string& path, GLFWwindow* win) {
  int w = 0, h = 0, comp = 0;
  uint8_t* raw = stbi_load(path.c_str(), &w, &h, &comp, 4);
  if (!raw) return false;
  if (win) {
    GLFWimage icon{w, h, raw};
    glfwSetWindowIcon(win, 1, &icon);
  }
  glGenTextures(1, &m_logoTex);
  glBindTexture(GL_TEXTURE_2D, m_logoTex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, raw);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  stbi_image_free(raw);
  return true;
}

bool TextureBank::loadSliderSheet(const std::string& path) {
  int w = 0, h = 0, comp = 0;
  uint8_t* raw = stbi_load(path.c_str(), &w, &h, &comp, 4);
  if (!raw) return false;
  glGenTextures(1, &m_sliderTex);
  glBindTexture(GL_TEXTURE_2D, m_sliderTex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, raw);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  stbi_image_free(raw);
  return true;
}

bool TextureBank::loadIconSheet(const std::string& path) {
  int w = 0, h = 0, comp = 0;
  uint8_t* raw = stbi_load(path.c_str(), &w, &h, &comp, 4);
  if (!raw) return false;

  // If the sheet is an opaque RGB preview (like buttons1.png with dark slate bg + 1px grid),
  // convert luminance above the dark slate background into clean antialiased alpha on pure white RGB!
  bool hasTrans = false;
  for (int i = 0; i < w * h; i++) {
    if (raw[i * 4 + 3] < 250) { hasTrans = true; break; }
  }
  if (!hasTrans && w == 512 && h == 256) {
    for (int y = 0; y < h; y++) {
      for (int x = 0; x < w; x++) {
        int i = (y * w + x) * 4;
        if (x % 64 <= 1 || y % 64 <= 1 || x % 64 >= 63 || y % 64 >= 63) {
          raw[i] = raw[i+1] = raw[i+2] = 255; raw[i+3] = 0;
          continue;
        }
        float lum = 0.299f * raw[i] + 0.587f * raw[i+1] + 0.114f * raw[i+2];
        float a = std::clamp((lum - 36.0f) / (215.0f - 36.0f), 0.0f, 1.0f);
        raw[i] = raw[i+1] = raw[i+2] = 255;
        raw[i+3] = (uint8_t)std::round(a * 255.0f);
      }
    }
  }

  glGenTextures(1, &m_iconTex);
  glBindTexture(GL_TEXTURE_2D, m_iconTex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, raw);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  stbi_image_free(raw);
  return true;
}

int TextureBank::findFreeImgSlot(const std::vector<Shape>& ops) const {
  std::set<int> used;
  for (const auto& s : ops) if (s.type == SHAPE_IMAGE || s.type == SHAPE_TEXT) used.insert(s.imgSlot);
  for (int i = 0; i < MAX_TEX_SLOTS; i++) if (!used.count(i)) return i;
  return -1;
}

int TextureBank::findFreeDecSlot(const std::vector<Shape>& ops, int currentSlot) const {
  if (currentSlot >= BUILTIN_DEC_COUNT) return currentSlot;
  std::set<int> used;
  for (const auto& s : ops) if (s.decSlot >= BUILTIN_DEC_COUNT) used.insert(s.decSlot);
  for (int i = BUILTIN_DEC_COUNT; i < TOTAL_DEC_SLOTS; i++) if (!used.count(i)) return i;
  return -1;
}

bool TextureBank::renderTextSdf(const std::string& text, int fontIdx, int layer, std::string& errOut) {
  std::string str = text.empty() ? "BLENDRAY" : text;
  int fi = std::clamp(fontIdx, 0, 5);
  const int N = TEX_NI;

  BITMAPINFO bmi{};
  bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bmi.bmiHeader.biWidth = N;
  bmi.bmiHeader.biHeight = -N; // top-down
  bmi.bmiHeader.biPlanes = 1;
  bmi.bmiHeader.biBitCount = 32;
  bmi.bmiHeader.biCompression = BI_RGB;

  void* bits = nullptr;
  HDC hdc = CreateCompatibleDC(nullptr);
  HBITMAP bmp = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
  if (!bmp || !bits) {
    if (hdc) DeleteDC(hdc);
    errOut = "Failed to create GDI text bitmap.";
    return false;
  }
  HGDIOBJ oldBmp = SelectObject(hdc, bmp);
  std::memset(bits, 0, (size_t)N * N * 4);

  // Auto-fit font size to fit nicely within 230px width
  int fontPx = 110;
  HFONT hf = nullptr;
  SIZE sz{};
  while (fontPx >= 18) {
    if (hf) DeleteObject(hf);
    hf = CreateFontA(-fontPx, 0, 0, 0, FW_HEAVY, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                     OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                     DEFAULT_PITCH | FF_DONTCARE, WIN_FONT_FACES[fi]);
    SelectObject(hdc, hf);
    GetTextExtentPoint32A(hdc, str.c_str(), (int)str.size(), &sz);
    if (sz.cx <= N - 24 && sz.cy <= N - 24) break;
    fontPx -= 6;
  }

  SetBkMode(hdc, TRANSPARENT);
  SetTextColor(hdc, RGB(255, 255, 255));
  RECT rc{0, 0, N, N};
  DrawTextA(hdc, str.c_str(), (int)str.size(), &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  GdiFlush();

  const uint8_t* px = reinterpret_cast<const uint8_t*>(bits);
  std::vector<uint8_t> on((size_t)N * N), off((size_t)N * N);
  int cnt = 0;
  for (int i = 0; i < N * N; i++) {
    bool a = px[i * 4 + 0] > 90 || px[i * 4 + 1] > 90 || px[i * 4 + 2] > 90;
    on[i] = a ? 1 : 0; off[i] = a ? 0 : 1; cnt += on[i];
  }

  SelectObject(hdc, oldBmp);
  if (hf) DeleteObject(hf);
  DeleteObject(bmp);
  DeleteDC(hdc);

  if (cnt == 0) { errOut = "Text produced no visible glyphs."; return false; }

  auto dO = edt2(on, N);
  auto dI = edt2(off, N);
  std::vector<float> F((size_t)N * N);
  for (int y = 0; y < N; y++) {
    for (int x = 0; x < N; x++) {
      int i = y * N + x;
      double s = on[i] ? -(std::sqrt(dI[i]) - 0.5) : (std::sqrt(dO[i]) - 0.5);
      F[(size_t)(N - 1 - y) * N + x] = (float)(s / N);
    }
  }

  glf.ActiveTexture(GL_TEXTURE2);
  glBindTexture(GL_TEXTURE_2D_ARRAY, m_imgTex);
  glf.TexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer, N, N, 1, GL_RED, GL_FLOAT, F.data());
  glf.ActiveTexture(GL_TEXTURE0);
  return true;
}

static bool readFileBytes(const std::string& path, std::vector<uint8_t>& out) {
  std::ifstream ifs(path, std::ios::binary | std::ios::ate);
  if (!ifs) return false;
  std::streamsize sz = ifs.tellg();
  if (sz <= 0) return false;
  out.resize((size_t)sz);
  ifs.seekg(0);
  return ifs.read(reinterpret_cast<char*>(out.data()), sz).good();
}

bool TextureBank::uploadImageRaw(const uint8_t* raw, int w, int h, int layer, std::string& errOut) {
  auto smallPx = resampleFit(raw, w, h, TEX_NI, 8);
  std::vector<uint8_t> on((size_t)TEX_NI * TEX_NI), off((size_t)TEX_NI * TEX_NI);
  int cnt = 0;
  for (int i = 0; i < TEX_NI * TEX_NI; i++) {
    bool a = smallPx[i * 4 + 3] > 127;
    on[i] = a ? 1 : 0; off[i] = a ? 0 : 1; cnt += on[i];
  }
  if (cnt == 0) {
    errOut = "Image has no opaque pixels. Use a transparent PNG.";
    return false;
  }

  auto dO = edt2(on, TEX_NI);
  auto dI = edt2(off, TEX_NI);
  std::vector<float> F((size_t)TEX_NI * TEX_NI);
  for (int y = 0; y < TEX_NI; y++) {
    for (int x = 0; x < TEX_NI; x++) {
      int i = y * TEX_NI + x;
      double s = on[i] ? -(std::sqrt(dI[i]) - 0.5) : (std::sqrt(dO[i]) - 0.5);
      F[(size_t)(TEX_NI - 1 - y) * TEX_NI + x] = (float)(s / TEX_NI);
    }
  }

  auto colPx = resampleFit(raw, w, h, TEX_NC, 16);
  auto dilCol = dilateRgba(colPx, TEX_NC, false);

  glf.ActiveTexture(GL_TEXTURE2);
  glBindTexture(GL_TEXTURE_2D_ARRAY, m_imgTex);
  glf.TexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer, TEX_NI, TEX_NI, 1, GL_RED, GL_FLOAT, F.data());

  glf.ActiveTexture(GL_TEXTURE3);
  glBindTexture(GL_TEXTURE_2D_ARRAY, m_colTex);
  glf.TexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer, TEX_NC, TEX_NC, 1, GL_RGBA, GL_UNSIGNED_BYTE, dilCol.data());
  glf.GenerateMipmap(GL_TEXTURE_2D_ARRAY);

  glf.ActiveTexture(GL_TEXTURE0);
  return true;
}

bool TextureBank::loadImageSdfFromMemory(const std::vector<uint8_t>& fileBytes, int layer, const std::string& origPath, std::string& errOut) {
  if (layer < 0 || layer >= MAX_TEX_SLOTS || fileBytes.empty()) { errOut = "Invalid image slot/data."; return false; }
  int w = 0, h = 0, comp = 0;
  uint8_t* raw = stbi_load_from_memory(fileBytes.data(), (int)fileBytes.size(), &w, &h, &comp, 4);
  if (!raw) { errOut = "Failed to decode image bytes."; return false; }
  bool ok = uploadImageRaw(raw, w, h, layer, errOut);
  stbi_image_free(raw);
  if (ok) {
    m_imgRawBytes[layer] = fileBytes;
    m_imgPaths[layer] = origPath;
  }
  return ok;
}

bool TextureBank::loadImageSdf(const std::string& path, int layer, std::string& errOut) {
  std::vector<uint8_t> bytes;
  if (!readFileBytes(path, bytes)) { errOut = "Could not open image: " + path; return false; }
  return loadImageSdfFromMemory(bytes, layer, path, errOut);
}

bool TextureBank::uploadDecalRaw(const uint8_t* raw, int w, int h, int layer) {
  auto colPx = resampleFit(raw, w, h, TEX_NC, 0);
  auto dilCol = dilateRgba(colPx, TEX_NC, true);
  glf.ActiveTexture(GL_TEXTURE4);
  glBindTexture(GL_TEXTURE_2D_ARRAY, m_decTex);
  glf.TexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer, TEX_NC, TEX_NC, 1, GL_RGBA, GL_UNSIGNED_BYTE, dilCol.data());
  glf.GenerateMipmap(GL_TEXTURE_2D_ARRAY);
  glf.ActiveTexture(GL_TEXTURE0);
  return true;
}

bool TextureBank::loadDecalFromMemory(const std::vector<uint8_t>& fileBytes, int layer, const std::string& origPath, std::string& errOut) {
  if (layer < BUILTIN_DEC_COUNT || layer >= TOTAL_DEC_SLOTS || fileBytes.empty()) { errOut = "Invalid custom decal slot."; return false; }
  int w = 0, h = 0, comp = 0;
  uint8_t* raw = stbi_load_from_memory(fileBytes.data(), (int)fileBytes.size(), &w, &h, &comp, 4);
  if (!raw) { errOut = "Failed to decode decal bytes."; return false; }
  bool ok = uploadDecalRaw(raw, w, h, layer);
  stbi_image_free(raw);
  if (ok) {
    int ci = layer - BUILTIN_DEC_COUNT;
    m_decRawBytes[ci] = fileBytes;
    m_decPaths[ci] = origPath;
  }
  return ok;
}

bool TextureBank::loadDecal(const std::string& path, int layer, std::string& errOut) {
  std::vector<uint8_t> bytes;
  if (!readFileBytes(path, bytes)) { errOut = "Could not load decal image: " + path; return false; }
  return loadDecalFromMemory(bytes, layer, path, errOut);
}

void TextureBank::uploadHdriData(const float* rgbData, int w, int h) {
  if (!rgbData || w < 1 || h < 1) return;
  constexpr float PI = 3.14159265359f;
  constexpr float TAU = 6.28318530718f;
  (void)TAU;

  std::vector<float> rgba((size_t)w * h * 4);
  std::vector<float> condCdf((size_t)w * h);
  std::vector<float> margCdf((size_t)h);

  double sumRowWeights = 0.0;
  for (int y = 0; y < h; y++) {
    float theta = ((float)y + 0.5f) / (float)h * PI;
    float sinTheta = std::max(std::sin(theta), 1e-4f);
    double rowSum = 0.0;
    for (int x = 0; x < w; x++) {
      size_t idx3 = ((size_t)y * w + x) * 3;
      size_t idx4 = ((size_t)y * w + x) * 4;
      float r = std::isfinite(rgbData[idx3 + 0]) ? std::clamp(rgbData[idx3 + 0], 0.0f, 500.0f) : 0.0f;
      float g = std::isfinite(rgbData[idx3 + 1]) ? std::clamp(rgbData[idx3 + 1], 0.0f, 500.0f) : 0.0f;
      float b = std::isfinite(rgbData[idx3 + 2]) ? std::clamp(rgbData[idx3 + 2], 0.0f, 500.0f) : 0.0f;
      rgba[idx4 + 0] = r; rgba[idx4 + 1] = g; rgba[idx4 + 2] = b; rgba[idx4 + 3] = 1.0f;

      float lum = 0.2126f * r + 0.7152f * g + 0.0722f * b + 1e-4f;
      rowSum += (double)lum;
      condCdf[(size_t)y * w + x] = (float)rowSum;
    }
    float invRow = (rowSum > 0.0) ? (float)(1.0 / rowSum) : 1.0f;
    for (int x = 0; x < w; x++) condCdf[(size_t)y * w + x] *= invRow;
    condCdf[(size_t)y * w + (w - 1)] = 1.0f;

    double rowMeanSin = (rowSum / (double)w) * (double)sinTheta;
    sumRowWeights += rowMeanSin;
    margCdf[y] = (float)sumRowWeights;
  }
  float invMarg = (sumRowWeights > 0.0) ? (float)(1.0 / sumRowWeights) : 1.0f;
  for (int y = 0; y < h; y++) margCdf[y] *= invMarg;
  margCdf[h - 1] = 1.0f;

  m_envW = w;
  m_envH = h;
  m_envTotalLum = std::max((float)(sumRowWeights / (double)h), 1e-4f);

  if (!m_envMap) glGenTextures(1, &m_envMap);
  glf.ActiveTexture(GL_TEXTURE5);
  glBindTexture(GL_TEXTURE_2D, m_envMap);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, w, h, 0, GL_RGBA, GL_FLOAT, rgba.data());
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

  if (!m_envCondCdf) glGenTextures(1, &m_envCondCdf);
  glf.ActiveTexture(GL_TEXTURE6);
  glBindTexture(GL_TEXTURE_2D, m_envCondCdf);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, w, h, 0, GL_RED, GL_FLOAT, condCdf.data());
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

  if (!m_envMargCdf) glGenTextures(1, &m_envMargCdf);
  glf.ActiveTexture(GL_TEXTURE7);
  glBindTexture(GL_TEXTURE_2D, m_envMargCdf);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, h, 1, 0, GL_RED, GL_FLOAT, margCdf.data());
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glf.ActiveTexture(GL_TEXTURE0);
}

void TextureBank::buildStudioHdri() {
  const int W = 256, H = 128;
  constexpr float PI = 3.14159265359f;
  constexpr float TAU = 6.28318530718f;
  auto norm3 = [](Vec3 v) {
    float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return l > 1e-6f ? Vec3{v.x / l, v.y / l, v.z / l} : Vec3{0, 1, 0};
  };
  auto dot3 = [](Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
  auto smooth = [](float e0, float e1, float x) {
    float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
  };
  Vec3 dKey = norm3({0.45f, 0.78f, 0.42f});
  Vec3 dFill = norm3({-0.82f, 0.32f, 0.45f});
  Vec3 dRim = norm3({-0.20f, 0.45f, -0.86f});

  std::vector<float> rgb((size_t)W * H * 3);
  for (int y = 0; y < H; y++) {
    float theta = ((float)y + 0.5f) / (float)H * PI;
    float sinT = std::sin(theta), cosT = std::cos(theta);
    for (int x = 0; x < W; x++) {
      float phi = ((float)x + 0.5f) / (float)W * TAU;
      Vec3 d = {sinT * std::cos(phi), cosT, sinT * std::sin(phi)};
      float dy = d.y;
      Vec3 col;
      if (dy >= 0.0f) {
        float k = std::pow(std::clamp(dy, 0.0f, 1.0f), 0.7f);
        col = {0.76f + (0.20f - 0.76f) * k, 0.82f + (0.36f - 0.82f) * k, 0.92f + (0.72f - 0.92f) * k};
      } else {
        float k = std::clamp(-dy * 2.5f, 0.0f, 1.0f);
        col = {0.289f + (0.11f - 0.289f) * k, 0.312f + (0.12f - 0.312f) * k, 0.350f + (0.15f - 0.350f) * k};
      }
      float kBox = smooth(0.78f, 0.96f, dot3(d, dKey));
      float fStrip = smooth(0.84f, 0.97f, dot3(d, dFill));
      float rStrip = smooth(0.86f, 0.98f, dot3(d, dRim));
      col.x += 1.65f * kBox + 0.68f * fStrip + 1.10f * rStrip;
      col.y += 1.56f * kBox + 0.82f * fStrip + 0.95f * rStrip;
      col.z += 1.42f * kBox + 1.05f * fStrip + 0.80f * rStrip;

      size_t idx = ((size_t)y * W + x) * 3;
      rgb[idx + 0] = col.x; rgb[idx + 1] = col.y; rgb[idx + 2] = col.z;
    }
  }
  uploadHdriData(rgb.data(), W, H);
}

bool TextureBank::loadHdri(const std::string& path, std::string& errOut) {
  int w = 0, h = 0, comp = 0;
  stbi_set_flip_vertically_on_load(0);
  float* raw = stbi_loadf(path.c_str(), &w, &h, &comp, 3);
  if (!raw) {
    errOut = "Failed to load HDRI file: " + path;
    return false;
  }
  uploadHdriData(raw, w, h);
  stbi_image_free(raw);
  return true;
}

int TextureBank::findFreeMeshSdfSlot(const std::vector<Shape>& ops) const {
  std::set<int> used;
  for (const auto& s : ops) if (s.type == SHAPE_MESH_SDF) used.insert(s.meshSdfSlot);
  for (int i = 0; i < MAX_MESH_SDF_SLOTS; i++) if (!used.count(i)) return i;
  return 0;
}

// ============================================================================
// Glyphs SDF (16 crisp analytic 2D vector glyphs -> 256x256 2D SDF layer)
// ============================================================================
static float evalGlyph2D(int g, float x, float y) {
  constexpr float PI_F = 3.14159265359f;
  auto sdSeg = [](float px, float py, float ax, float ay, float bx, float by) {
    float ex = bx - ax, ey = by - ay, wx = px - ax, wy = py - ay;
    float h = std::clamp((wx * ex + wy * ey) / std::max(ex * ex + ey * ey, 1e-6f), 0.0f, 1.0f);
    return std::hypot(wx - ex * h, wy - ey * h);
  };
  auto sdBox = [](float px, float py, float bx, float by, float r) {
    float wx = std::abs(px) - (bx - r), wy = std::abs(py) - (by - r);
    return std::hypot(std::max(wx, 0.0f), std::max(wy, 0.0f)) + std::min(std::max(wx, wy), 0.0f) - r;
  };
  auto sdPoly = [](float px, float py, const std::vector<std::pair<float, float>>& pts) {
    int n = (int)pts.size();
    float d2 = 1e9f, sgn = 1.0f;
    for (int i = 0, j = n - 1; i < n; j = i++) {
      float ax = pts[j].first, ay = pts[j].second, bx = pts[i].first, by = pts[i].second;
      float ex = bx - ax, ey = by - ay, wx = px - ax, wy = py - ay;
      float h = std::clamp((wx * ex + wy * ey) / std::max(ex * ex + ey * ey, 1e-6f), 0.0f, 1.0f);
      float dx = wx - ex * h, dy = wy - ey * h;
      d2 = std::min(d2, dx * dx + dy * dy);
      bool c0 = py >= ay, c1 = py < by, c2 = ex * wy > ey * wx;
      if ((c0 && c1 && c2) || (!c0 && !c1 && !c2)) sgn = -sgn;
    }
    return sgn * std::sqrt(d2);
  };

  switch (g) {
    case 0: { // 5-Point Star
      std::vector<std::pair<float, float>> pts;
      for (int i = 0; i < 10; i++) {
        float a = PI_F * 0.5f + i * PI_F / 5.0f;
        float r = (i % 2 == 0) ? 0.80f : 0.34f;
        pts.push_back({std::cos(a) * r, std::sin(a) * r});
      }
      return sdPoly(x, y, pts);
    }
    case 1: { // Heart
      float ax = std::abs(x), py = y + 0.52f;
      if (py + ax > 1.0f) return std::hypot(ax - 0.25f, py - 0.75f) - 0.35355f;
      float d1 = std::hypot(ax, py - 1.0f);
      float t = 0.5f * std::max(ax + py, 0.0f);
      float d2 = std::hypot(ax - t, py - t);
      return std::min(d1, d2) * ((ax - py < 0.0f) ? -1.0f : 1.0f) - 0.02f;
    }
    case 2: { // Lightning Bolt
      return sdPoly(x, y, {{0.10f, 0.82f}, {-0.46f, 0.02f}, {-0.04f, 0.02f},
                           {-0.18f, -0.82f}, {0.46f, -0.02f}, {0.04f, -0.02f}});
    }
    case 3: { // Shield
      return sdPoly(x, y, {{-0.62f, 0.72f}, {0.62f, 0.72f}, {0.62f, 0.05f},
                           {0.34f, -0.52f}, {0.0f, -0.80f}, {-0.34f, -0.52f}, {-0.62f, 0.05f}});
    }
    case 4: { // Crown
      return sdPoly(x, y, {{-0.72f, -0.50f}, {0.72f, -0.50f}, {0.78f, 0.48f},
                           {0.36f, 0.02f}, {0.0f, 0.64f}, {-0.36f, 0.02f}, {-0.78f, 0.48f}});
    }
    case 5: { // Right Arrow
      return sdPoly(x, y, {{-0.76f, 0.24f}, {0.06f, 0.24f}, {0.06f, 0.62f},
                           {0.78f, 0.0f}, {0.06f, -0.62f}, {0.06f, -0.24f}, {-0.76f, -0.24f}});
    }
    case 6: { // Gear (8-tooth)
      float r = std::hypot(x, y), a = std::atan2(y, x);
      float tooth = 0.66f + 0.13f * std::clamp(std::cos(8.0f * a) * 2.4f, -1.0f, 1.0f);
      float outer = r - tooth;
      float hole = 0.26f - r;
      return std::max(outer, hole);
    }
    case 7: { // Crescent Moon
      float d1 = std::hypot(x + 0.12f, y) - 0.72f;
      float d2 = std::hypot(x - 0.28f, y - 0.08f) - 0.58f;
      return std::max(d1, -d2);
    }
    case 8: { // Cross / Plus
      return std::min(sdBox(x, y, 0.74f, 0.24f, 0.06f), sdBox(x, y, 0.24f, 0.74f, 0.06f));
    }
    case 9: { // Diamond Gem
      return sdPoly(x, y, {{-0.44f, 0.62f}, {0.44f, 0.62f}, {0.76f, 0.16f}, {0.0f, -0.76f}, {-0.76f, 0.16f}});
    }
    case 10: { // Leaf
      float d1 = std::hypot(x - 0.42f, y) - 0.88f;
      float d2 = std::hypot(x + 0.42f, y) - 0.88f;
      float leaf = std::max(d1, d2);
      float stem = sdSeg(x, y, 0.0f, -0.78f, 0.0f, -0.52f) - 0.065f;
      return std::min(leaf, stem);
    }
    case 11: { // Flame
      return sdPoly(x, y, {{0.0f, 0.84f}, {0.42f, 0.24f}, {0.58f, -0.22f}, {0.38f, -0.70f},
                           {0.0f, -0.82f}, {-0.38f, -0.70f}, {-0.58f, -0.22f}, {-0.28f, 0.18f}});
    }
    case 12: { // Music Note
      float h1 = std::hypot((x + 0.22f) * 0.82f, y + 0.46f) - 0.22f;
      float stem = sdBox(x + 0.04f, y - 0.06f, 0.075f, 0.56f, 0.02f);
      float flag = sdPoly(x, y, {{-0.02f, 0.62f}, {0.52f, 0.40f}, {0.48f, 0.18f}, {-0.02f, 0.36f}});
      return std::min({h1, stem, flag});
    }
    case 13: { // Hex Tech Badge
      std::vector<std::pair<float, float>> pts;
      for (int i = 0; i < 6; i++) {
        float a = i * PI_F / 3.0f;
        pts.push_back({std::cos(a) * 0.78f, std::sin(a) * 0.78f});
      }
      float hex = sdPoly(x, y, pts);
      float inner = std::hypot(x, y) - 0.30f;
      return std::max(hex, -inner);
    }
    case 14: { // Key
      float head = std::max(std::hypot(x + 0.40f, y) - 0.32f, 0.14f - std::hypot(x + 0.40f, y));
      float shaft = sdBox(x - 0.18f, y, 0.56f, 0.085f, 0.03f);
      float b1 = sdBox(x - 0.46f, y + 0.16f, 0.075f, 0.14f, 0.02f);
      float b2 = sdBox(x - 0.64f, y + 0.18f, 0.075f, 0.16f, 0.02f);
      return std::min({head, shaft, b1, b2});
    }
    default: { // 15: Sun
      float core = std::hypot(x, y) - 0.42f;
      float rays = 1e5f;
      for (int i = 0; i < 8; i++) {
        float a = i * PI_F * 0.25f;
        float ca = std::cos(a), sa = std::sin(a);
        rays = std::min(rays, sdSeg(x, y, ca * 0.54f, sa * 0.54f, ca * 0.80f, sa * 0.80f) - 0.065f);
      }
      return std::min(core, rays);
    }
  }
}

bool TextureBank::renderGlyphSdf(int glyphIdx, int layer, std::string& errOut) {
  if (layer < 0 || layer >= MAX_TEX_SLOTS) { errOut = "Invalid SDF layer."; return false; }
  int g = std::clamp(glyphIdx, 0, GLYPH_PRESET_COUNT - 1);
  const int N = TEX_NI;
  std::vector<uint8_t> rgba((size_t)N * N * 4, 0);
  for (int py = 0; py < N; py++) {
    float y = 1.0f - ((float)py + 0.5f) / (float)N * 2.0f;
    for (int px = 0; px < N; px++) {
      float x = ((float)px + 0.5f) / (float)N * 2.0f - 1.0f;
      if (evalGlyph2D(g, x, y) <= 0.0f) {
        size_t o = ((size_t)py * N + px) * 4;
        rgba[o + 0] = 255; rgba[o + 1] = 255; rgba[o + 2] = 255; rgba[o + 3] = 255;
      }
    }
  }
  return uploadImageRaw(rgba.data(), N, N, layer, errOut);
}

// ============================================================================
// SVG SDF Importer (parses <path>, <rect>, <circle>, <ellipse>, <polygon>, <polyline>)
// ============================================================================
static std::string extractAttr(const std::string& tag, const std::string& attr) {
  std::string key = attr + "=";
  size_t p = tag.find(key);
  while (p != std::string::npos) {
    if (p == 0 || std::isspace((unsigned char)tag[p - 1])) {
      size_t q = p + key.size();
      while (q < tag.size() && std::isspace((unsigned char)tag[q])) q++;
      if (q < tag.size() && (tag[q] == '"' || tag[q] == '\'')) {
        char qt = tag[q++];
        size_t e = tag.find(qt, q);
        if (e != std::string::npos) return tag.substr(q, e - q);
      }
    }
    p = tag.find(key, p + 1);
  }
  return "";
}

static std::vector<float> parseSvgNums(const std::string& s) {
  std::vector<float> out;
  const char* p = s.c_str();
  while (*p) {
    while (*p && (*p == ' ' || *p == ',' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    if (!*p) break;
    char* end = nullptr;
    float v = std::strtof(p, &end);
    if (end == p) { p++; continue; }
    out.push_back(v);
    p = end;
  }
  return out;
}

bool TextureBank::loadSvgSdf(const std::string& path, int layer, std::string& errOut) {
  if (layer < 0 || layer >= MAX_TEX_SLOTS) { errOut = "Invalid SDF layer."; return false; }
  std::ifstream ifs(path);
  if (!ifs) { errOut = "Could not open SVG file: " + path; return false; }
  std::ostringstream ss; ss << ifs.rdbuf();
  std::string svg = ss.str();

  struct Pt2 { float x, y; };
  std::vector<std::vector<Pt2>> polys;

  auto addCubic = [](std::vector<Pt2>& cur, Pt2 p0, Pt2 p1, Pt2 p2, Pt2 p3) {
    for (int i = 1; i <= 12; i++) {
      float t = (float)i / 12.0f, u = 1.0f - t;
      cur.push_back({u*u*u*p0.x + 3*u*u*t*p1.x + 3*u*t*t*p2.x + t*t*t*p3.x,
                     u*u*u*p0.y + 3*u*u*t*p1.y + 3*u*t*t*p2.y + t*t*t*p3.y});
    }
  };
  auto addQuad = [](std::vector<Pt2>& cur, Pt2 p0, Pt2 p1, Pt2 p2) {
    for (int i = 1; i <= 10; i++) {
      float t = (float)i / 10.0f, u = 1.0f - t;
      cur.push_back({u*u*p0.x + 2*u*t*p1.x + t*t*p2.x, u*u*p0.y + 2*u*t*p1.y + t*t*p2.y});
    }
  };

  size_t pos = 0;
  while ((pos = svg.find('<', pos)) != std::string::npos) {
    size_t end = svg.find('>', pos);
    if (end == std::string::npos) break;
    std::string tag = svg.substr(pos + 1, end - pos - 1);
    pos = end + 1;
    if (tag.empty() || tag[0] == '/' || tag[0] == '?' || tag[0] == '!') continue;
    std::string tname;
    for (char c : tag) { if (std::isspace((unsigned char)c) || c == '/') break; tname.push_back((char)std::tolower((unsigned char)c)); }

    if (tname == "rect") {
      float x = std::strtof(extractAttr(tag, "x").c_str(), nullptr);
      float y = std::strtof(extractAttr(tag, "y").c_str(), nullptr);
      float w = std::strtof(extractAttr(tag, "width").c_str(), nullptr);
      float h = std::strtof(extractAttr(tag, "height").c_str(), nullptr);
      if (w > 0 && h > 0) polys.push_back({{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}});
    } else if (tname == "circle" || tname == "ellipse") {
      float cx = std::strtof(extractAttr(tag, "cx").c_str(), nullptr);
      float cy = std::strtof(extractAttr(tag, "cy").c_str(), nullptr);
      float rx = (tname == "circle") ? std::strtof(extractAttr(tag, "r").c_str(), nullptr)
                                     : std::strtof(extractAttr(tag, "rx").c_str(), nullptr);
      float ry = (tname == "circle") ? rx : std::strtof(extractAttr(tag, "ry").c_str(), nullptr);
      if (rx > 0 && ry > 0) {
        std::vector<Pt2> p;
        for (int i = 0; i < 48; i++) {
          float a = (float)i / 48.0f * 6.2831853f;
          p.push_back({cx + std::cos(a) * rx, cy + std::sin(a) * ry});
        }
        polys.push_back(std::move(p));
      }
    } else if (tname == "polygon" || tname == "polyline") {
      auto nums = parseSvgNums(extractAttr(tag, "points"));
      std::vector<Pt2> p;
      for (size_t i = 0; i + 1 < nums.size(); i += 2) p.push_back({nums[i], nums[i + 1]});
      if (p.size() >= 3) polys.push_back(std::move(p));
    } else if (tname == "path") {
      std::string d = extractAttr(tag, "d");
      const char* p = d.c_str();
      char cmd = 0;
      Pt2 cur{0, 0}, startPt{0, 0};
      std::vector<Pt2> sub;
      auto nextF = [&](float& out) -> bool {
        while (*p && (*p == ' ' || *p == ',' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
        if (!*p || std::isalpha((unsigned char)*p)) return false;
        char* e = nullptr;
        out = std::strtof(p, &e);
        if (e == p) return false;
        p = e;
        return true;
      };
      while (*p) {
        while (*p && (*p == ' ' || *p == ',' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
        if (!*p) break;
        if (std::isalpha((unsigned char)*p)) { cmd = *p++; }
        if (cmd == 'Z' || cmd == 'z') {
          if (sub.size() >= 3) polys.push_back(sub);
          sub.clear(); cur = startPt; cmd = 0; continue;
        }
        float a, b, c, d2, e, f;
        if (cmd == 'M' || cmd == 'm') {
          if (sub.size() >= 3) polys.push_back(sub);
          sub.clear();
          if (nextF(a) && nextF(b)) {
            cur = (cmd == 'm') ? Pt2{cur.x + a, cur.y + b} : Pt2{a, b};
            startPt = cur; sub.push_back(cur);
            cmd = (cmd == 'm') ? 'l' : 'L';
          }
        } else if (cmd == 'L' || cmd == 'l') {
          if (nextF(a) && nextF(b)) { cur = (cmd == 'l') ? Pt2{cur.x + a, cur.y + b} : Pt2{a, b}; sub.push_back(cur); }
          else break;
        } else if (cmd == 'H' || cmd == 'h') {
          if (nextF(a)) { cur.x = (cmd == 'h') ? (cur.x + a) : a; sub.push_back(cur); }
          else break;
        } else if (cmd == 'V' || cmd == 'v') {
          if (nextF(a)) { cur.y = (cmd == 'v') ? (cur.y + a) : a; sub.push_back(cur); }
          else break;
        } else if (cmd == 'C' || cmd == 'c') {
          if (nextF(a) && nextF(b) && nextF(c) && nextF(d2) && nextF(e) && nextF(f)) {
            Pt2 p1 = (cmd == 'c') ? Pt2{cur.x + a, cur.y + b} : Pt2{a, b};
            Pt2 p2 = (cmd == 'c') ? Pt2{cur.x + c, cur.y + d2} : Pt2{c, d2};
            Pt2 p3 = (cmd == 'c') ? Pt2{cur.x + e, cur.y + f} : Pt2{e, f};
            addCubic(sub, cur, p1, p2, p3); cur = p3;
          } else break;
        } else if (cmd == 'Q' || cmd == 'q') {
          if (nextF(a) && nextF(b) && nextF(c) && nextF(d2)) {
            Pt2 p1 = (cmd == 'q') ? Pt2{cur.x + a, cur.y + b} : Pt2{a, b};
            Pt2 p2 = (cmd == 'q') ? Pt2{cur.x + c, cur.y + d2} : Pt2{c, d2};
            addQuad(sub, cur, p1, p2); cur = p2;
          } else break;
        } else if (cmd == 'A' || cmd == 'a') {
          float rx, ry, rot, la, sw;
          if (nextF(rx) && nextF(ry) && nextF(rot) && nextF(la) && nextF(sw) && nextF(e) && nextF(f)) {
            cur = (cmd == 'a') ? Pt2{cur.x + e, cur.y + f} : Pt2{e, f};
            sub.push_back(cur);
          } else break;
        } else {
          if (!nextF(a)) p++;
        }
      }
      if (sub.size() >= 3) polys.push_back(std::move(sub));
    }
  }

  if (polys.empty()) { errOut = "No vector shapes found in SVG: " + path; return false; }

  float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
  for (const auto& p : polys) for (const auto& pt : p) {
    minX = std::min(minX, pt.x); maxX = std::max(maxX, pt.x);
    minY = std::min(minY, pt.y); maxY = std::max(maxY, pt.y);
  }
  float bw = std::max(1e-4f, maxX - minX), bh = std::max(1e-4f, maxY - minY);
  const int N = TEX_NI;
  float pad = 16.0f;
  float sc = (N - 2.0f * pad) / std::max(bw, bh);
  float ox = (N - bw * sc) * 0.5f - minX * sc;
  float oy = (N - bh * sc) * 0.5f - minY * sc;

  std::vector<uint8_t> rgba((size_t)N * N * 4, 0);
  std::vector<float> xs;
  for (int py = 0; py < N; py++) {
    float sy = (float)py + 0.5f;
    xs.clear();
    for (const auto& poly : polys) {
      int n = (int)poly.size();
      for (int i = 0, j = n - 1; i < n; j = i++) {
        float y0 = poly[j].y * sc + oy, y1 = poly[i].y * sc + oy;
        if ((y0 <= sy && y1 > sy) || (y1 <= sy && y0 > sy)) {
          float x0 = poly[j].x * sc + ox, x1 = poly[i].x * sc + ox;
          xs.push_back(x0 + (sy - y0) * (x1 - x0) / (y1 - y0));
        }
      }
    }
    std::sort(xs.begin(), xs.end());
    for (size_t k = 0; k + 1 < xs.size(); k += 2) {
      int xStart = std::clamp((int)std::ceil(xs[k]), 0, N - 1);
      int xEnd = std::clamp((int)std::floor(xs[k + 1]), 0, N - 1);
      for (int px = xStart; px <= xEnd; px++) {
        size_t o = ((size_t)py * N + px) * 4;
        rgba[o + 0] = 255; rgba[o + 1] = 255; rgba[o + 2] = 255; rgba[o + 3] = 255;
      }
    }
  }
  return uploadImageRaw(rgba.data(), N, N, layer, errOut);
}

// ============================================================================
// 3D Mesh SDF Baker (OBJ/GLB/STL -> 64^3 surface voxelizer + BFS + 3D EDT)
// ============================================================================
static void edt1DVol(const float* f, float* d, int n, int* v, float* z) {
  int k = 0;
  v[0] = 0; z[0] = -1e20f; z[1] = 1e20f;
  for (int q = 1; q < n; q++) {
    float s = ((f[q] + (float)(q * q)) - (f[v[k]] + (float)(v[k] * v[k]))) / (float)(2 * q - 2 * v[k]);
    while (s <= z[k]) {
      k--;
      s = ((f[q] + (float)(q * q)) - (f[v[k]] + (float)(v[k] * v[k]))) / (float)(2 * q - 2 * v[k]);
    }
    k++; v[k] = q; z[k] = s; z[k + 1] = 1e20f;
  }
  k = 0;
  for (int q = 0; q < n; q++) {
    while (z[k + 1] < (float)q) k++;
    float dq = (float)(q - v[k]);
    d[q] = dq * dq + f[v[k]];
  }
}

bool TextureBank::bakeMeshSdf(const std::string& path, int slot, std::string& errOut) {
  if (slot < 0 || slot >= MAX_MESH_SDF_SLOTS) { errOut = "Invalid Mesh SDF slot."; return false; }
  ImportedMesh mesh;
  if (!loadImportedMesh(path, mesh, errOut, 1.72f)) return false;
  if (mesh.positions.size() < 9 || mesh.indices.size() < 3) { errOut = "Mesh has no triangles."; return false; }

  // Center mesh tightly around (0, 0, 0) in [-0.86, 0.86]^3
  auto getVert = [&](size_t vi) -> Vec3 {
    size_t o = vi * 3;
    if (o + 2 >= mesh.positions.size()) return {0, 0, 0};
    return {mesh.positions[o], mesh.positions[o + 1], mesh.positions[o + 2]};
  };
  size_t nVerts = mesh.positions.size() / 3;
  Vec3 bmin = getVert(0), bmax = getVert(0);
  for (size_t vi = 1; vi < nVerts; vi++) {
    Vec3 p = getVert(vi);
    bmin.x = std::min(bmin.x, p.x); bmin.y = std::min(bmin.y, p.y); bmin.z = std::min(bmin.z, p.z);
    bmax.x = std::max(bmax.x, p.x); bmax.y = std::max(bmax.y, p.y); bmax.z = std::max(bmax.z, p.z);
  }
  Vec3 cen = (bmin + bmax) * 0.5f;
  float maxExt = std::max({bmax.x - bmin.x, bmax.y - bmin.y, bmax.z - bmin.z, 1e-4f});
  float normScale = 1.68f / maxExt; // fits in [-0.84, +0.84]^3 with clean margin

  const int N = MESH_SDF_RES;
  const size_t N3 = (size_t)N * N * N;
  std::vector<uint8_t> occ(N3, 0);

  auto toVox = [&](Vec3 p) -> Vec3 {
    Vec3 q = (p - cen) * normScale;
    return {(q.x * 0.5f + 0.5f) * (float)(N - 1),
            (q.y * 0.5f + 0.5f) * (float)(N - 1),
            (q.z * 0.5f + 0.5f) * (float)(N - 1)};
  };
  auto markPt = [&](Vec3 vp) {
    int ix = std::clamp((int)std::round(vp.x), 1, N - 2);
    int iy = std::clamp((int)std::round(vp.y), 1, N - 2);
    int iz = std::clamp((int)std::round(vp.z), 1, N - 2);
    occ[(size_t)iz * N * N + (size_t)iy * N + ix] = 1;
  };

  // Surface voxelization by dense barycentric triangle sampling
  for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
    Vec3 v0 = toVox(getVert(mesh.indices[i + 0]));
    Vec3 v1 = toVox(getVert(mesh.indices[i + 1]));
    Vec3 v2 = toVox(getVert(mesh.indices[i + 2]));
    float maxEdge = std::max({vLen(v1 - v0), vLen(v2 - v1), vLen(v0 - v2)});
    int steps = std::clamp((int)std::ceil(maxEdge * 1.6f), 1, 64);
    for (int a = 0; a <= steps; a++) {
      float u = (float)a / (float)steps;
      for (int b = 0; b <= steps - a; b++) {
        float w = (float)b / (float)steps;
        float t = 1.0f - u - w;
        markPt(v0 * t + v1 * u + v2 * w);
      }
    }
  }

  // Flood-fill exterior from the 6 faces of the cube
  std::vector<uint8_t> outside(N3, 0);
  std::queue<int> q;
  auto pushExt = [&](int x, int y, int z) {
    int idx = (z * N + y) * N + x;
    if (!occ[idx] && !outside[idx]) { outside[idx] = 1; q.push(idx); }
  };
  for (int i = 0; i < N; i++) {
    for (int j = 0; j < N; j++) {
      pushExt(i, j, 0); pushExt(i, j, N - 1);
      pushExt(i, 0, j); pushExt(i, N - 1, j);
      pushExt(0, i, j); pushExt(N - 1, i, j);
    }
  }
  while (!q.empty()) {
    int idx = q.front(); q.pop();
    int x = idx % N, y = (idx / N) % N, z = idx / (N * N);
    if (x > 0)     pushExt(x - 1, y, z);
    if (x + 1 < N) pushExt(x + 1, y, z);
    if (y > 0)     pushExt(x, y - 1, z);
    if (y + 1 < N) pushExt(x, y + 1, z);
    if (z > 0)     pushExt(x, y, z - 1);
    if (z + 1 < N) pushExt(x, y, z + 1);
  }

  // Exact 3-pass 3D Euclidean Distance Transform to surface (and interior distance)
  auto runEdt3D = [&](std::vector<float>& grid) {
    std::vector<float> tmp(N), out(N), zBuf(N + 1);
    std::vector<int> vBuf(N);
    // X pass
    for (int z = 0; z < N; z++) for (int y = 0; y < N; y++) {
      float* row = &grid[(size_t)(z * N + y) * N];
      edt1DVol(row, out.data(), N, vBuf.data(), zBuf.data());
      std::memcpy(row, out.data(), (size_t)N * sizeof(float));
    }
    // Y pass
    for (int z = 0; z < N; z++) for (int x = 0; x < N; x++) {
      for (int y = 0; y < N; y++) tmp[y] = grid[(size_t)(z * N + y) * N + x];
      edt1DVol(tmp.data(), out.data(), N, vBuf.data(), zBuf.data());
      for (int y = 0; y < N; y++) grid[(size_t)(z * N + y) * N + x] = out[y];
    }
    // Z pass
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
      for (int z = 0; z < N; z++) tmp[z] = grid[(size_t)(z * N + y) * N + x];
      edt1DVol(tmp.data(), out.data(), N, vBuf.data(), zBuf.data());
      for (int z = 0; z < N; z++) grid[(size_t)(z * N + y) * N + x] = out[z];
    }
  };

  std::vector<float> dSurf(N3, 1e12f);
  for (size_t i = 0; i < N3; i++) if (occ[i]) dSurf[i] = 0.0f;
  runEdt3D(dSurf);

  float voxSize = 2.0f / (float)(N - 1);
  std::vector<float> sdf(N3);
  for (size_t i = 0; i < N3; i++) {
    float dist = std::sqrt(std::max(0.0f, dSurf[i])) * voxSize;
    sdf[i] = outside[i] ? (dist - voxSize * 0.35f) : -(dist + voxSize * 0.35f);
  }

  glf.ActiveTexture(GL_TEXTURE8);
  glBindTexture(GL_TEXTURE_3D, m_meshSdfTex);
  glf.TexSubImage3D(GL_TEXTURE_3D, 0, 0, 0, slot * N, N, N, N, GL_RED, GL_FLOAT, sdf.data());
  glf.ActiveTexture(GL_TEXTURE0);
  return true;
}

int TextureBank::findOrAllocDecSlotForPath(const std::vector<Shape>& ops, const std::string& fullPath) const {
  // Reuse slot if this HD texture is already uploaded to GPU
  for (int ci = 0; ci < MAX_CUSTOM_DEC_SLOTS; ci++) {
    if (!m_decPaths[ci].empty() && m_decPaths[ci] == fullPath) {
      return BUILTIN_DEC_COUNT + ci;
    }
  }
  // Otherwise pick an unused custom slot
  int freeSlot = findFreeDecSlot(ops, -1);
  if (freeSlot >= BUILTIN_DEC_COUNT) return freeSlot;
  // Fallback: overwrite last slot
  return BUILTIN_DEC_COUNT + MAX_CUSTOM_DEC_SLOTS - 1;
}

int TextureBank::scanHdTextureLibrary(const std::string& exeDir) {
  m_hdTextures.clear();
  m_indoorHdriPath.clear();
  namespace fs = std::filesystem;
  std::vector<fs::path> roots;
  if (!exeDir.empty()) {
    fs::path ep(exeDir);
    roots.push_back(ep / "textures");
    roots.push_back(ep.parent_path() / "textures");
    roots.push_back(ep.parent_path().parent_path() / "textures");
  }
  roots.push_back(fs::current_path() / "textures");

  fs::path foundTexRoot;
  for (const auto& r : roots) {
    std::error_code ec;
    if (fs::is_regular_file(r / "pbr_library" / "library.txt", ec)) {
      foundTexRoot = r;
      break;
    }
  }
  if (foundTexRoot.empty()) return 0;

  std::error_code ec;
  fs::path hdriCandidate = foundTexRoot / "hdri" / "IndoorEnvironmentHDRI018_1K_TONEMAPPED.jpg";
  if (fs::is_regular_file(hdriCandidate, ec)) m_indoorHdriPath = hdriCandidate.string();

  std::ifstream ifs(foundTexRoot / "pbr_library" / "library.txt");
  std::string line;
  while (std::getline(ifs, line)) {
    if (line.empty()) continue;
    std::vector<std::string> parts;
    std::stringstream ss(line);
    std::string tok;
    while (std::getline(ss, tok, '|')) parts.push_back(tok);
    if (parts.size() < 5) continue;
    fs::path imgP = foundTexRoot / "pbr_library" / parts[2];
    if (!fs::is_regular_file(imgP, ec)) continue;
    HdTextureEntry e;
    e.name = parts[0];
    e.category = parts[1];
    e.fullPath = imgP.string();
    e.roughness = clampf(std::strtof(parts[3].c_str(), nullptr), 0.05f, 0.95f);
    e.metallic  = clampf(std::strtof(parts[4].c_str(), nullptr), 0.0f, 1.0f);
    m_hdTextures.push_back(std::move(e));
  }
  return (int)m_hdTextures.size();
}
