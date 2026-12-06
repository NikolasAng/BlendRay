#include "renderer.h"
#include <fstream>
#include <sstream>
#include <vector>
#include <cmath>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

static std::string readTextFile(const std::string& path) {
  std::ifstream ifs(path);
  if (!ifs) return "";
  std::stringstream ss;
  ss << ifs.rdbuf();
  return ss.str();
}

GLuint ComputeRenderer::compileShader(GLenum type, const std::string& path, std::string& errOut) {
  std::string src = readTextFile(path);
  if (src.empty()) {
    errOut = "Could not open shader file: " + path;
    return 0;
  }
  GLuint sh = glf.CreateShader(type);
  const char* csrc = src.c_str();
  glf.ShaderSource(sh, 1, &csrc, nullptr);
  glf.CompileShader(sh);
  GLint ok = 0;
  glf.GetShaderiv(sh, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    GLint len = 0;
    glf.GetShaderiv(sh, GL_INFO_LOG_LENGTH, &len);
    std::string log(len > 0 ? len : 1, '\0');
    glf.GetShaderInfoLog(sh, len, nullptr, log.data());
    errOut = "Shader compile error (" + path + "):\n" + log;
    glf.DeleteShader(sh);
    return 0;
  }
  return sh;
}

bool ComputeRenderer::init(const std::string& shaderDir, std::string& errOut) {
  GLuint cs = compileShader(GL_COMPUTE_SHADER, shaderDir + "/pathtracer.comp", errOut);
  if (!cs) return false;
  m_compProg = glf.CreateProgram();
  glf.AttachShader(m_compProg, cs);
  glf.LinkProgram(m_compProg);
  glf.DeleteShader(cs);
  GLint ok = 0;
  glf.GetProgramiv(m_compProg, GL_LINK_STATUS, &ok);
  if (!ok) {
    GLint len = 0; glf.GetProgramiv(m_compProg, GL_INFO_LOG_LENGTH, &len);
    std::string log(len > 0 ? len : 1, '\0');
    glf.GetProgramInfoLog(m_compProg, len, nullptr, log.data());
    errOut = "Compute link error:\n" + log;
    return false;
  }

  GLuint vs = compileShader(GL_VERTEX_SHADER, shaderDir + "/display.vert", errOut);
  if (!vs) return false;
  GLuint fs = compileShader(GL_FRAGMENT_SHADER, shaderDir + "/display.frag", errOut);
  if (!fs) { glf.DeleteShader(vs); return false; }
  m_dispProg = glf.CreateProgram();
  glf.AttachShader(m_dispProg, vs);
  glf.AttachShader(m_dispProg, fs);
  glf.LinkProgram(m_dispProg);
  glf.DeleteShader(vs);
  glf.DeleteShader(fs);
  glf.GetProgramiv(m_dispProg, GL_LINK_STATUS, &ok);
  if (!ok) {
    GLint len = 0; glf.GetProgramiv(m_dispProg, GL_INFO_LOG_LENGTH, &len);
    std::string log(len > 0 ? len : 1, '\0');
    glf.GetProgramInfoLog(m_dispProg, len, nullptr, log.data());
    errOut = "Display link error:\n" + log;
    return false;
  }

  glf.GenVertexArrays(1, &m_vao);
  glf.GenBuffers(1, &m_ssbo);
  glf.BindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssbo);
  glf.BufferData(GL_SHADER_STORAGE_BUFFER, sizeof(GpuShape) * MAX_GPU_SHAPES, nullptr, GL_DYNAMIC_DRAW);
  glf.BindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, m_ssbo);

  glGenTextures(1, &m_accumTex);
  resize(1280, 720, 1.0f);
  return true;
}

void ComputeRenderer::shutdown() {
  if (m_compProg) glf.DeleteProgram(m_compProg);
  if (m_dispProg) glf.DeleteProgram(m_dispProg);
  if (m_vao) glf.DeleteVertexArrays(1, &m_vao);
  if (m_ssbo) glf.DeleteBuffers(1, &m_ssbo);
  if (m_accumTex) glDeleteTextures(1, &m_accumTex);
  m_compProg = m_dispProg = m_vao = m_ssbo = m_accumTex = 0;
}

void ComputeRenderer::resize(int winW, int winH, float scale) {
  int nw = std::max(8, (int)std::floor(winW * scale));
  int nh = std::max(8, (int)std::floor(winH * scale));
  if (nw == m_w && nh == m_h) return;
  m_w = nw;
  m_h = nh;
  glBindTexture(GL_TEXTURE_2D, m_accumTex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, m_w, m_h, 0, GL_RGBA, GL_FLOAT, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  m_sample = 0;
  m_subTile = 0;
}

void ComputeRenderer::uploadScene(const SceneState& state) {
  auto flat = flattenScene(state.ops);
  auto gpu = packGpuShapes(flat);
  m_gpuCount = (int)gpu.size();
  glf.BindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssbo);
  if (!gpu.empty()) {
    glf.BufferSubData(GL_SHADER_STORAGE_BUFFER, 0, gpu.size() * sizeof(GpuShape), gpu.data());
  }
  m_sample = 0;
  m_subTile = 0;
}

void ComputeRenderer::render(SceneState& state, const TextureBank& texBank, int winW, int winH, float panelOffsetPx, bool interacting) {
  const Settings& G = state.G;
  float effScale = (!G.modelMode && interacting && G.interactivePreview) ? std::min(G.renderScale, 0.5f) : G.renderScale;
  resize(winW, winH, effScale);

  if (state.sceneDirty) {
    uploadScene(state);
    state.sceneDirty = false;
    state.renderDirty = true;
  }
  if (state.renderDirty) {
    m_sample = 0;
    m_subTile = 0;
    state.renderDirty = false;
  }

  int maxS = G.modelMode ? 1 : (interacting ? 1 : std::max(1, G.maxSamples));
  if (m_sample < maxS) {
    constexpr float D2R = 3.14159265359f / 180.0f;
    float e = G.el * D2R, a = G.az * D2R;
    CamBasis C = getCameraBasis(state.cam);
    Vec3 sunCol = srgbToLinear(G.sunColor);
    Vec3 gndCol = srgbToLinear(G.groundColor);
    Vec3 bgCol = srgbToLinear(G.backdropColor);
    Vec3 ptCol = srgbToLinear(G.ptLightColor);
    int bounces = (interacting || m_sample == 0) ? std::min(2, G.bounces) : G.bounces;
    float offScaled = panelOffsetPx * ((float)m_w / std::max(1, winW));

    // Sample 0 is always full-screen (never leaves black tiles), subsequent samples use 2x2 tiling
    bool tiled = (!G.modelMode && !interacting && m_sample > 0);
    int tileIdx = tiled ? m_subTile : -1;

    glf.UseProgram(m_compProg);
    glf.BindImageTexture(0, m_accumTex, 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA32F);
    glf.BindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, m_ssbo);
    glf.ActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D_ARRAY, texBank.imgTex());
    glf.ActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D_ARRAY, texBank.colTex());
    glf.ActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D_ARRAY, texBank.decTex());
    glf.ActiveTexture(GL_TEXTURE0);

    auto U = [&](const char* n) { return glf.GetUniformLocation(m_compProg, n); };
    glf.Uniform1i(U("uN"), m_gpuCount);
    glf.Uniform1i(U("uB"), bounces);
    glf.Uniform1i(U("uGroundMode"), G.groundMode);
    glf.Uniform1i(U("uModelMode"), G.modelMode ? 1 : 0);
    glf.Uniform1i(U("uOrtho"), G.ortho ? 1 : 0);
    glf.Uniform1i(U("uTileIdx"), tileIdx);
    glf.Uniform2f(U("uRes"), (float)m_w, (float)m_h);
    glf.Uniform2f(U("uOff"), offScaled, 0.0f);
    glf.Uniform3f(U("uCam"), C.P.x, C.P.y, C.P.z);
    glf.Uniform3f(U("uTarget"), C.tgt.x, C.tgt.y, C.tgt.z);
    glf.Uniform3f(U("uSun"), std::cos(e) * std::sin(a), std::sin(e), std::cos(e) * std::cos(a));
    glf.Uniform3f(U("uSunCol"), sunCol.x, sunCol.y, sunCol.z);
    glf.Uniform3f(U("uGroundCol"), gndCol.x, gndCol.y, gndCol.z);
    glf.Uniform3f(U("uBackdropCol"), bgCol.x, bgCol.y, bgCol.z);
    glf.Uniform1f(U("uF"), (float)m_sample);
    glf.Uniform1f(U("uFocal"), fovToFocal(G.fov));
    glf.Uniform1f(U("uOrthoScale"), state.cam.dist * 0.65f);
    glf.Uniform1f(U("uSunI"), G.sunI);
    glf.Uniform1f(U("uSky"), G.sky);
    glf.Uniform1f(U("uDofAper"), interacting ? 0.0f : G.dofAperture);
    glf.Uniform1f(U("uDofFocus"), G.dofFocus);
    glf.Uniform1i(U("uPtOn"), G.ptLightOn ? 1 : 0);
    glf.Uniform3f(U("uPtPos"), G.ptLightPos.x, G.ptLightPos.y, G.ptLightPos.z);
    glf.Uniform3f(U("uPtCol"), ptCol.x, ptCol.y, ptCol.z);
    glf.Uniform1f(U("uPtI"), G.ptLightIntensity);

    int dispW = tiled ? ((m_w + 1) / 2) : m_w;
    int dispH = tiled ? ((m_h + 1) / 2) : m_h;
    glf.DispatchCompute((dispW + 7) / 8, (dispH + 7) / 8, 1);
    glf.MemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

    if (tiled) {
      m_subTile++;
      if (m_subTile >= 4) {
        m_subTile = 0;
        m_sample++;
      }
    } else {
      m_sample++;
    }
  }

  // Display pass
  glViewport(0, 0, winW, winH);
  glf.UseProgram(m_dispProg);
  glf.ActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, m_accumTex);
  glf.Uniform1i(glf.GetUniformLocation(m_dispProg, "uTex"), 0);
  glf.Uniform1i(glf.GetUniformLocation(m_dispProg, "uDenoise"), (G.denoiser && !interacting && !G.modelMode) ? 1 : 0);
  glf.Uniform2f(glf.GetUniformLocation(m_dispProg, "uRes"), (float)winW, (float)winH);
  glf.BindVertexArray(m_vao);
  glDrawArrays(GL_TRIANGLES, 0, 3);
}

bool ComputeRenderer::savePng(const std::string& path, int winW, int winH) {
  std::vector<uint8_t> pixels(winW * winH * 4);
  glReadPixels(0, 0, winW, winH, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
  // Flip vertically
  std::vector<uint8_t> flipped(winW * winH * 4);
  int stride = winW * 4;
  for (int y = 0; y < winH; y++) {
    std::copy_n(pixels.data() + (winH - 1 - y) * stride, stride, flipped.data() + y * stride);
  }
  return stbi_write_png(path.c_str(), winW, winH, 4, flipped.data(), stride) != 0;
}
