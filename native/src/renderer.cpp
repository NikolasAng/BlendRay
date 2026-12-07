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

GLuint ComputeRenderer::compileShader(GLenum type, const std::string& path, std::string& errOut, const std::string& extraDefine) {
  std::string src = readTextFile(path);
  if (src.empty()) {
    errOut = "Could not open shader file: " + path;
    return 0;
  }
  if (!extraDefine.empty()) {
    size_t nl = src.find('\n');
    if (nl != std::string::npos) src.insert(nl + 1, extraDefine + "\n");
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
  m_shaderDir = shaderDir;
  m_gpuReset = false;
  auto linkCompute = [&](const std::string& def, GLuint& outProg) -> bool {
    GLuint cs = compileShader(GL_COMPUTE_SHADER, shaderDir + "/pathtracer.comp", errOut, def);
    if (!cs) return false;
    outProg = glf.CreateProgram();
    glf.AttachShader(outProg, cs);
    glf.LinkProgram(outProg);
    glf.DeleteShader(cs);
    GLint ok = 0;
    glf.GetProgramiv(outProg, GL_LINK_STATUS, &ok);
    if (!ok) {
      GLint len = 0; glf.GetProgramiv(outProg, GL_INFO_LOG_LENGTH, &len);
      std::string log(len > 0 ? len : 1, '\0');
      glf.GetProgramInfoLog(outProg, len, nullptr, log.data());
      errOut = "Compute link error:\n" + log;
      return false;
    }
    return true;
  };
  if (!linkCompute("#define MODEL_ONLY 0", m_compProg)) return false;
  if (!linkCompute("#define MODEL_ONLY 1", m_modelCompProg)) return false;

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
  GLint ok = 0;
  glf.GetProgramiv(m_dispProg, GL_LINK_STATUS, &ok);
  if (!ok) {
    GLint len = 0; glf.GetProgramiv(m_dispProg, GL_INFO_LOG_LENGTH, &len);
    std::string log(len > 0 ? len : 1, '\0');
    glf.GetProgramInfoLog(m_dispProg, len, nullptr, log.data());
    errOut = "Display link error:\n" + log;
    return false;
  }

  GLuint mvs = compileShader(GL_VERTEX_SHADER, shaderDir + "/mesh.vert", errOut);
  if (!mvs) return false;
  GLuint mfs = compileShader(GL_FRAGMENT_SHADER, shaderDir + "/mesh.frag", errOut);
  if (!mfs) { glf.DeleteShader(mvs); return false; }
  m_meshProg = glf.CreateProgram();
  glf.AttachShader(m_meshProg, mvs);
  glf.AttachShader(m_meshProg, mfs);
  glf.LinkProgram(m_meshProg);
  glf.DeleteShader(mvs);
  glf.DeleteShader(mfs);
  glf.GetProgramiv(m_meshProg, GL_LINK_STATUS, &ok);
  if (!ok) {
    GLint len = 0; glf.GetProgramiv(m_meshProg, GL_INFO_LOG_LENGTH, &len);
    std::string log(len > 0 ? len : 1, '\0');
    glf.GetProgramInfoLog(m_meshProg, len, nullptr, log.data());
    errOut = "Mesh link error:\n" + log;
    return false;
  }

  glf.GenVertexArrays(1, &m_vao);
  glf.GenBuffers(1, &m_ssbo);
  glf.BindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssbo);
  glf.BufferData(GL_SHADER_STORAGE_BUFFER, sizeof(GpuShape) * MAX_GPU_SHAPES, nullptr, GL_DYNAMIC_DRAW);
  glf.BindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, m_ssbo);

  glGenTextures(1, &m_accumTex);
  glGenTextures(1, &m_albedoTex);
  glGenTextures(1, &m_normalTex);
  glGenTextures(1, &m_denoisedTex);
  glGenTextures(1, &m_presentTex);
  glf.GenFramebuffers(1, &m_accumFbo);
  m_presentW = m_presentH = 0;
  m_hasPresent = false;
  m_denoisedValid = false;
  m_modelScaleMul = 1.0f;
  glf.GenQueries(1, &m_tileTimerQuery);

  {
    size_t sl = shaderDir.find_last_of("\\/");
    std::string exeDir = (sl != std::string::npos) ? shaderDir.substr(0, sl) : ".";
    m_oidn.init(exeDir);
  }

  auto loadCompUniforms = [&](GLuint prog, CompUniforms& outU) {
    auto cu = [&](const char* n) { return glf.GetUniformLocation(prog, n); };
    outU.uN = cu("uN"); outU.uB = cu("uB"); outU.uGroundMode = cu("uGroundMode");
    outU.uModelMode = cu("uModelMode"); outU.uOrtho = cu("uOrtho");
    outU.uTileIdx = cu("uTileIdx"); outU.uTileGrid = cu("uTileGrid");
    outU.uRes = cu("uRes"); outU.uOff = cu("uOff");
    outU.uCam = cu("uCam"); outU.uTarget = cu("uTarget"); outU.uSun = cu("uSun");
    outU.uSunCol = cu("uSunCol"); outU.uGroundCol = cu("uGroundCol"); outU.uBackdropCol = cu("uBackdropCol");
    outU.uF = cu("uF"); outU.uFocal = cu("uFocal"); outU.uOrthoScale = cu("uOrthoScale");
    outU.uSunI = cu("uSunI"); outU.uSky = cu("uSky");
    outU.uDofAper = cu("uDofAper"); outU.uDofFocus = cu("uDofFocus");
    outU.uPtOn = cu("uPtOn"); outU.uPtPos = cu("uPtPos"); outU.uPtCol = cu("uPtCol"); outU.uPtI = cu("uPtI");
    outU.uRimOn = cu("uRimOn"); outU.uRimPos = cu("uRimPos"); outU.uRimCol = cu("uRimCol"); outU.uRimI = cu("uRimI");
    outU.uFireflyClamp = cu("uFireflyClamp"); outU.uSunSoftness = cu("uSunSoftness");
    outU.uUseHdri = cu("uUseHdri"); outU.uHdriRot = cu("uHdriRot");
    outU.uEnvTotalLum = cu("uEnvTotalLum"); outU.uEnvDims = cu("uEnvDims");
    outU.uMaxSteps = cu("uMaxSteps"); outU.uShadowsOn = cu("uShadowsOn"); outU.uTexturesOn = cu("uTexturesOn");
  };
  loadCompUniforms(m_compProg, m_cu);
  loadCompUniforms(m_modelCompProg, m_mu);

  m_du.uTex = glf.GetUniformLocation(m_dispProg, "uTex");
  m_du.uAlbedoTex = glf.GetUniformLocation(m_dispProg, "uAlbedoTex");
  m_du.uNormalTex = glf.GetUniformLocation(m_dispProg, "uNormalTex");
  m_du.uDenoise = glf.GetUniformLocation(m_dispProg, "uDenoise");
  m_du.uToneMapper = glf.GetUniformLocation(m_dispProg, "uToneMapper");
  m_du.uExposure = glf.GetUniformLocation(m_dispProg, "uExposure");
  m_du.uRes = glf.GetUniformLocation(m_dispProg, "uRes");

  {
    auto mu = [&](const char* n) { return glf.GetUniformLocation(m_meshProg, n); };
    m_meshU.uRot = mu("uRot"); m_meshU.uPos = mu("uPos"); m_meshU.uScale = mu("uScale");
    m_meshU.uCam = mu("uCam"); m_meshU.uTarget = mu("uTarget"); m_meshU.uRes = mu("uRes");
    m_meshU.uPanelOffX = mu("uPanelOffX"); m_meshU.uFocal = mu("uFocal");
    m_meshU.uOrthoScale = mu("uOrthoScale"); m_meshU.uOrtho = mu("uOrtho");
    m_meshU.uBaseTex = mu("uBaseTex"); m_meshU.uHasTex = mu("uHasTex");
    m_meshU.uSun = mu("uSun"); m_meshU.uSunCol = mu("uSunCol");
    m_meshU.uSunI = mu("uSunI"); m_meshU.uSky = mu("uSky");
    m_meshU.uRefTint = mu("uRefTint"); m_meshU.uSelected = mu("uSelected");
    m_meshU.uExposure = mu("uExposure"); m_meshU.uToneMapper = mu("uToneMapper");
  }

  resize(1280, 720, 1.0f);
  return true;
}

void ComputeRenderer::shutdown() {
  m_oidn.shutdown();
  if (m_tileTimerQuery) glf.DeleteQueries(1, &m_tileTimerQuery);
  if (m_exportFbo) glf.DeleteFramebuffers(1, &m_exportFbo);
  if (m_accumFbo) glf.DeleteFramebuffers(1, &m_accumFbo);
  if (m_exportTex) glDeleteTextures(1, &m_exportTex);
  if (m_presentTex) glDeleteTextures(1, &m_presentTex);
  if (m_compProg) glf.DeleteProgram(m_compProg);
  if (m_modelCompProg) glf.DeleteProgram(m_modelCompProg);
  if (m_dispProg) glf.DeleteProgram(m_dispProg);
  if (m_meshProg) glf.DeleteProgram(m_meshProg);
  if (m_vao) glf.DeleteVertexArrays(1, &m_vao);
  if (m_ssbo) glf.DeleteBuffers(1, &m_ssbo);
  if (m_accumTex) glDeleteTextures(1, &m_accumTex);
  if (m_albedoTex) glDeleteTextures(1, &m_albedoTex);
  if (m_normalTex) glDeleteTextures(1, &m_normalTex);
  if (m_denoisedTex) glDeleteTextures(1, &m_denoisedTex);
  m_compProg = m_modelCompProg = m_dispProg = m_meshProg = m_vao = m_ssbo = m_accumTex = m_albedoTex = m_normalTex = m_denoisedTex = m_presentTex = m_accumFbo = m_exportFbo = m_exportTex = m_tileTimerQuery = 0;
  m_exportW = m_exportH = m_presentW = m_presentH = 0;
  m_hasPresent = false;
  m_denoisedValid = false;
  m_modelScaleMul = 1.0f;
  m_cu = {};
  m_mu = {};
  m_du = {};
  m_meshU = {};
}

void ComputeRenderer::updatePresentTexture() {
  if (m_w < 1 || m_h < 1 || !m_accumTex || !m_presentTex || !m_accumFbo) return;
  if (m_presentW != m_w || m_presentH != m_h) {
    m_presentW = m_w;
    m_presentH = m_h;
    glBindTexture(GL_TEXTURE_2D, m_presentTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, m_presentW, m_presentH, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  }
  glf.BindFramebuffer(GL_FRAMEBUFFER, m_accumFbo);
  glf.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_accumTex, 0);
  glReadBuffer(GL_COLOR_ATTACHMENT0);
  glBindTexture(GL_TEXTURE_2D, m_presentTex);
  glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, m_w, m_h);
  glReadBuffer(GL_BACK);
  glf.BindFramebuffer(GL_FRAMEBUFFER, 0);
  m_hasPresent = true;
}

bool ComputeRenderer::restart(std::string& errOut) {
  shutdown();
  m_sample = 0;
  m_subTile = 0;
  m_tileGrid = m_forceNoTile ? 1 : 8;
  return init(m_shaderDir, errOut);
}

void ComputeRenderer::resize(int winW, int winH, float scale) {
  int nw = std::max(8, (int)std::floor(winW * scale));
  int nh = std::max(8, (int)std::floor(winH * scale));
  if (nw == m_w && nh == m_h) return;
  m_w = nw;
  m_h = nh;
  auto allocTex = [&](GLuint tex, GLenum intFmt) {
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, intFmt, m_w, m_h, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  };
  allocTex(m_accumTex, GL_RGBA32F);
  allocTex(m_albedoTex, GL_RGBA16F);
  allocTex(m_normalTex, GL_RGBA16F);
  allocTex(m_denoisedTex, GL_RGBA32F);
  m_denoisedValid = false;
  m_sample = 0;
  m_subTile = 0;
  m_tileGrid = m_forceNoTile ? 1 : 8;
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
  m_denoisedValid = false;
  m_tileGrid = m_forceNoTile ? 1 : 8;
}

void ComputeRenderer::render(SceneState& state, const TextureBank& texBank, int winW, int winH, float panelOffsetPx, bool interacting, bool renderDisplay) {
  if (m_gpuReset) return;
  const Settings& G = state.G;
  m_lastExposure = G.exposure;
  m_lastToneMapper = G.toneMapper;
  float effScale = G.renderScale;
  if (renderDisplay && G.modelMode) {
    effScale = std::max(0.20f, G.renderScale * m_modelScaleMul);
  } else {
    m_modelScaleMul = 1.0f;
    if (interacting && G.interactivePreview) effScale = std::min(G.renderScale, 0.5f);
  }
  resize(winW, winH, effScale);

  if (G.modelMode != m_prevModelMode) {
    m_prevModelMode = G.modelMode;
    m_sample = 0;
    m_subTile = 0;
    m_denoisedValid = false;
    m_tileGrid = (m_forceNoTile || (renderDisplay && G.modelMode)) ? 1 : 8;
  }

  if (state.sceneDirty) {
    uploadScene(state);
    state.sceneDirty = false;
    state.renderDirty = true;
  }
  if (state.renderDirty) {
    m_sample = 0;
    m_subTile = 0;
    m_denoisedValid = false;
    state.renderDirty = false;
  }

  int maxS = G.modelMode ? 1 : (interacting ? 1 : std::max(1, G.maxSamples));
  m_lastDispatchMs = 0.0;
  // Interactive Model mode NEVER tiles (always full-frame complete pass; lowers scale if slow).
  // 250 ms adaptive tiling applies to Render mode and headless --bench (!renderDisplay).
  bool allowTiling = !m_forceNoTile && (!G.modelMode || !renderDisplay);
  if (m_sample < maxS) {
    constexpr float D2R = 3.14159265359f / 180.0f;
    float e = G.el * D2R, a = G.az * D2R;
    CamBasis C = getCameraBasis(state.cam);
    Vec3 sunCol = srgbToLinear(G.sunColor);
    Vec3 gndCol = srgbToLinear(G.groundColor);
    Vec3 bgCol = srgbToLinear(G.backdropColor);
    Vec3 ptCol = srgbToLinear(G.ptLightColor);
    Vec3 rimCol = srgbToLinear(G.rimLightColor);
    int bounces = interacting ? std::min(2, G.bounces) : G.bounces;
    float offScaled = panelOffsetPx * ((float)m_w / std::max(1, winW));

    int grid = allowTiling ? std::clamp(m_tileGrid, 1, 16) : 1;
    bool tiled = (grid > 1);
    int tileIdx = tiled ? m_subTile : -1;

    const CompUniforms& cu = G.modelMode ? m_mu : m_cu;
    glf.UseProgram(G.modelMode ? m_modelCompProg : m_compProg);
    glf.BindImageTexture(0, m_accumTex, 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA32F);
    if (!G.modelMode) {
      glf.BindImageTexture(5, m_albedoTex, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
      glf.BindImageTexture(6, m_normalTex, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
    }
    glf.BindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, m_ssbo);
    glf.ActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D_ARRAY, texBank.imgTex());
    glf.ActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D_ARRAY, texBank.colTex());
    glf.ActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D_ARRAY, texBank.decTex());
    glf.ActiveTexture(GL_TEXTURE8); glBindTexture(GL_TEXTURE_3D, texBank.meshSdfTex());
    if (!G.modelMode) {
      glf.ActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D, texBank.envMapTex());
      glf.ActiveTexture(GL_TEXTURE6); glBindTexture(GL_TEXTURE_2D, texBank.envCondCdfTex());
      glf.ActiveTexture(GL_TEXTURE7); glBindTexture(GL_TEXTURE_2D, texBank.envMargCdfTex());
    }
    glf.ActiveTexture(GL_TEXTURE0);

    glf.Uniform1i(cu.uN, m_gpuCount);
    glf.Uniform1i(cu.uB, bounces);
    glf.Uniform1i(cu.uGroundMode, G.groundMode);
    glf.Uniform1i(cu.uModelMode, G.modelMode ? 1 : 0);
    glf.Uniform1i(cu.uOrtho, G.ortho ? 1 : 0);
    glf.Uniform1i(cu.uTileIdx, tileIdx);
    glf.Uniform1i(cu.uTileGrid, grid);
    glf.Uniform2f(cu.uRes, (float)m_w, (float)m_h);
    glf.Uniform2f(cu.uOff, offScaled, 0.0f);
    glf.Uniform3f(cu.uCam, C.P.x, C.P.y, C.P.z);
    glf.Uniform3f(cu.uTarget, C.tgt.x, C.tgt.y, C.tgt.z);
    glf.Uniform3f(cu.uSun, std::cos(e) * std::sin(a), std::sin(e), std::cos(e) * std::cos(a));
    glf.Uniform3f(cu.uSunCol, sunCol.x, sunCol.y, sunCol.z);
    glf.Uniform3f(cu.uGroundCol, gndCol.x, gndCol.y, gndCol.z);
    glf.Uniform3f(cu.uBackdropCol, bgCol.x, bgCol.y, bgCol.z);
    glf.Uniform1f(cu.uF, (float)m_sample);
    glf.Uniform1f(cu.uFocal, fovToFocal(G.fov));
    glf.Uniform1f(cu.uOrthoScale, state.cam.dist * 0.65f);
    glf.Uniform1f(cu.uSunI, G.sunI);
    glf.Uniform1f(cu.uSky, G.sky);
    glf.Uniform1f(cu.uDofAper, interacting ? 0.0f : G.dofAperture);
    glf.Uniform1f(cu.uDofFocus, G.dofFocus);
    glf.Uniform1i(cu.uPtOn, G.ptLightOn ? 1 : 0);
    glf.Uniform3f(cu.uPtPos, G.ptLightPos.x, G.ptLightPos.y, G.ptLightPos.z);
    glf.Uniform3f(cu.uPtCol, ptCol.x, ptCol.y, ptCol.z);
    glf.Uniform1f(cu.uPtI, G.ptLightIntensity);
    glf.Uniform1i(cu.uRimOn, G.rimLightOn ? 1 : 0);
    glf.Uniform3f(cu.uRimPos, G.rimLightPos.x, G.rimLightPos.y, G.rimLightPos.z);
    glf.Uniform3f(cu.uRimCol, rimCol.x, rimCol.y, rimCol.z);
    glf.Uniform1f(cu.uRimI, G.rimLightIntensity);
    glf.Uniform1f(cu.uFireflyClamp, G.fireflyClamp);
    glf.Uniform1f(cu.uSunSoftness, G.sunSoftness);
    glf.Uniform1i(cu.uUseHdri, (G.useHdri && texBank.envMapTex()) ? 1 : 0);
    glf.Uniform1f(cu.uHdriRot, G.hdriRot);
    glf.Uniform1f(cu.uEnvTotalLum, texBank.envTotalLum());
    glf.Uniform2f(cu.uEnvDims, (float)std::max(1, texBank.envW()), (float)std::max(1, texBank.envH()));
    glf.Uniform1i(cu.uMaxSteps, m_maxSteps);
    glf.Uniform1i(cu.uShadowsOn, m_shadowsOn ? 1 : 0);
    glf.Uniform1i(cu.uTexturesOn, m_texturesOn ? 1 : 0);

    int dispW = tiled ? ((m_w + grid - 1) / grid) : m_w;
    int dispH = tiled ? ((m_h + grid - 1) / grid) : m_h;
    glf.BeginQuery(GL_TIME_ELAPSED, m_tileTimerQuery);
    glf.DispatchCompute((dispW + 7) / 8, (dispH + 7) / 8, 1);
    glf.MemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
    glf.EndQuery(GL_TIME_ELAPSED);
    if (tiled || !renderDisplay) glFinish();

    if (glf.hasRobustness) {
      GLenum rst = glf.GetGraphicsResetStatus();
      if (rst != GL_NO_ERROR) {
        m_gpuReset = true;
        m_subTile = 0;
        state.statusMsg = "GPU driver reset, reduce quality settings or resolution";
        return;
      }
    }

    GLuint64 ns = 0;
    glf.GetQueryObjectui64v(m_tileTimerQuery, GL_QUERY_RESULT, &ns);
    double dtMs = (double)ns / 1e6;
    m_lastDispatchMs = dtMs;

    int totalTiles = grid * grid;
    bool finishedSample = true;
    if (tiled) {
      m_subTile++;
      if (m_subTile >= totalTiles) {
        m_subTile = 0;
        m_sample++;
        finishedSample = true;
      } else {
        finishedSample = false;
      }
    } else {
      m_sample++;
      finishedSample = true;
    }

    if (finishedSample) {
      m_denoisedValid = false;
      if (renderDisplay) updatePresentTexture();
    }

    if (renderDisplay && G.modelMode) {
      double budget = (double)clampf(G.tileBudgetMs, 50.0f, 500.0f);
      if (interacting) {
        if (dtMs > 28.0 && m_modelScaleMul > 0.25f) {
          m_modelScaleMul = std::max(0.25f, m_modelScaleMul * 0.5f);
        }
      } else {
        if (dtMs > budget && m_modelScaleMul > 0.25f) {
          m_modelScaleMul = std::max(0.25f, m_modelScaleMul * 0.5f);
        } else if (m_modelScaleMul < 1.0f && dtMs * 4.0 < budget * 0.75) {
          m_modelScaleMul = std::min(1.0f, m_modelScaleMul * 2.0f);
        }
      }
    } else if (allowTiling) {
      double budget = (double)clampf(G.tileBudgetMs, 50.0f, 500.0f);
      if (dtMs > budget * 1.15 && m_tileGrid < 16) {
        // Emergency split mid-sample if single tile overshoots budget significantly
        m_tileGrid = std::min(16, m_tileGrid * 2);
        m_subTile = 0;
      } else if (finishedSample) {
        double estFullMs = dtMs * (double)(grid * grid);
        if (dtMs > budget * 0.90 && m_tileGrid < 16) {
          m_tileGrid = std::min(16, m_tileGrid * 2);
        } else if (m_tileGrid > 1 && (G.modelMode || m_sample >= 2)) {
          int nextGrid = std::max(1, m_tileGrid / 2);
          double nextTileEst = estFullMs / (double)(nextGrid * nextGrid);
          if (nextTileEst < budget * 0.65) {
            m_tileGrid = nextGrid;
          }
        }
      }
    }
  }

  // Display pass: always present complete full frames (never show partial/striped sample 0)
  if (renderDisplay) {
    bool useAccum = G.modelMode || (m_sample >= 1);
    GLuint showTex = (useAccum || !m_hasPresent) ? m_accumTex : m_presentTex;
    bool denoiseOn = useAccum && G.denoiser && !interacting && !G.modelMode;
    bool usedOidn = false;
    if (denoiseOn && m_oidn.available()) {
      if (!m_denoisedValid) runOidnDenoise();
      if (m_denoisedValid) {
        showTex = m_denoisedTex;
        usedOidn = true;
      }
    }
    glViewport(0, 0, winW, winH);
    drawDisplayPass(showTex, denoiseOn && !usedOidn, G.exposure, G.toneMapper, winW, winH);
    if (!state.importedMeshes.empty()) {
      renderImportedMeshes(state, winW, winH, panelOffsetPx);
    }
  }
}

bool ComputeRenderer::runOidnDenoise() {
  if (!m_oidn.available() || m_w < 1 || m_h < 1 || !m_accumFbo) return false;
  size_t need = (size_t)m_w * (size_t)m_h * 3;
  m_oidnCol.resize(need);
  m_oidnAlb.resize(need);
  m_oidnNrm.resize(need);
  m_oidnOut.resize(need);

  glf.BindFramebuffer(GL_FRAMEBUFFER, m_accumFbo);
  auto readTexRgb = [&](GLuint tex, std::vector<float>& dst) {
    glf.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glReadPixels(0, 0, m_w, m_h, GL_RGB, GL_FLOAT, dst.data());
  };
  readTexRgb(m_accumTex, m_oidnCol);
  readTexRgb(m_albedoTex, m_oidnAlb);
  readTexRgb(m_normalTex, m_oidnNrm);
  glReadBuffer(GL_BACK);
  glf.BindFramebuffer(GL_FRAMEBUFFER, 0);

  for (size_t i = 0; i < need; i++) {
    m_oidnNrm[i] = m_oidnNrm[i] * 2.0f - 1.0f;
  }
  if (!m_oidn.denoise(m_w, m_h, m_oidnCol.data(), m_oidnAlb.data(), m_oidnNrm.data(), m_oidnOut.data())) {
    m_denoisedValid = false;
    return false;
  }
  glBindTexture(GL_TEXTURE_2D, m_denoisedTex);
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, m_w, m_h, GL_RGB, GL_FLOAT, m_oidnOut.data());
  m_denoisedValid = true;
  return true;
}

void ComputeRenderer::drawDisplayPass(GLuint colorTex, bool denoise, float exposure, int toneMapper, int viewW, int viewH) {
  glf.UseProgram(m_dispProg);
  glf.ActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, colorTex);
  glf.ActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, m_albedoTex ? m_albedoTex : colorTex);
  glf.ActiveTexture(GL_TEXTURE2);
  glBindTexture(GL_TEXTURE_2D, m_normalTex ? m_normalTex : colorTex);
  glf.ActiveTexture(GL_TEXTURE0);

  glf.Uniform1i(m_du.uTex, 0);
  glf.Uniform1i(m_du.uAlbedoTex, 1);
  glf.Uniform1i(m_du.uNormalTex, 2);
  glf.Uniform1i(m_du.uDenoise, denoise ? 1 : 0);
  glf.Uniform1i(m_du.uToneMapper, toneMapper);
  glf.Uniform1f(m_du.uExposure, exposure);
  glf.Uniform2f(m_du.uRes, (float)viewW, (float)viewH);
  glf.BindVertexArray(m_vao);
  glDrawArrays(GL_TRIANGLES, 0, 3);
}

bool ComputeRenderer::renderAccumToPng(const std::string& path, bool denoise, float exposure, int toneMapper) {
  if (m_w < 1 || m_h < 1 || !m_accumTex) return false;
  if (!m_exportFbo) glf.GenFramebuffers(1, &m_exportFbo);
  if (!m_exportTex) glGenTextures(1, &m_exportTex);
  if (m_exportW != m_w || m_exportH != m_h) {
    m_exportW = m_w;
    m_exportH = m_h;
    glBindTexture(GL_TEXTURE_2D, m_exportTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_exportW, m_exportH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  }

  GLuint srcTex = m_accumTex;
  bool gpuDenoise = denoise;
  if (denoise && m_oidn.available()) {
    if (!m_denoisedValid) runOidnDenoise();
    if (m_denoisedValid) {
      srcTex = m_denoisedTex;
      gpuDenoise = false;
    }
  }

  glf.BindFramebuffer(GL_FRAMEBUFFER, m_exportFbo);
  glf.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_exportTex, 0);
  if (glf.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    glf.BindFramebuffer(GL_FRAMEBUFFER, 0);
    return false;
  }

  glViewport(0, 0, m_exportW, m_exportH);
  drawDisplayPass(srcTex, gpuDenoise, exposure, toneMapper, m_exportW, m_exportH);
  glFinish();

  std::vector<uint8_t> pixels(m_exportW * m_exportH * 4);
  glReadPixels(0, 0, m_exportW, m_exportH, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
  glf.BindFramebuffer(GL_FRAMEBUFFER, 0);

  std::vector<uint8_t> flipped(m_exportW * m_exportH * 4);
  int stride = m_exportW * 4;
  for (int y = 0; y < m_exportH; y++) {
    std::copy_n(pixels.data() + (m_exportH - 1 - y) * stride, stride, flipped.data() + y * stride);
  }
  return stbi_write_png(path.c_str(), m_exportW, m_exportH, 4, flipped.data(), stride) != 0;
}

bool ComputeRenderer::savePng(const std::string& path, bool denoise, float exposure, int toneMapper) {
  return renderAccumToPng(path, denoise, exposure, toneMapper);
}

double ComputeRenderer::measureDisplayPassMs(bool denoise, float exposure, int toneMapper) {
  if (m_w < 1 || m_h < 1 || !m_accumTex) return 0.0;
  if (!m_exportFbo) glf.GenFramebuffers(1, &m_exportFbo);
  if (!m_exportTex) glGenTextures(1, &m_exportTex);
  if (m_exportW != m_w || m_exportH != m_h) {
    m_exportW = m_w;
    m_exportH = m_h;
    glBindTexture(GL_TEXTURE_2D, m_exportTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_exportW, m_exportH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  }
  GLuint srcTex = m_accumTex;
  bool gpuDenoise = denoise;
  if (denoise && m_oidn.available()) {
    if (!m_denoisedValid) runOidnDenoise();
    if (m_denoisedValid) {
      srcTex = m_denoisedTex;
      gpuDenoise = false;
    }
  }
  glf.BindFramebuffer(GL_FRAMEBUFFER, m_exportFbo);
  glf.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_exportTex, 0);
  if (glf.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    glf.BindFramebuffer(GL_FRAMEBUFFER, 0);
    return 0.0;
  }
  glViewport(0, 0, m_exportW, m_exportH);
  glf.BeginQuery(GL_TIME_ELAPSED, m_tileTimerQuery);
  drawDisplayPass(srcTex, gpuDenoise, exposure, toneMapper, m_exportW, m_exportH);
  glf.EndQuery(GL_TIME_ELAPSED);
  glFinish();
  GLuint64 ns = 0;
  glf.GetQueryObjectui64v(m_tileTimerQuery, GL_QUERY_RESULT, &ns);
  glf.BindFramebuffer(GL_FRAMEBUFFER, 0);
  return (double)ns / 1e6;
}

void ComputeRenderer::releaseMeshGpu(ImportedMesh& m) {
  if (m.glTex) { GLuint t = m.glTex; glDeleteTextures(1, &t); m.glTex = 0; }
  if (m.ebo)   { GLuint b = m.ebo;   glf.DeleteBuffers(1, &b); m.ebo = 0; }
  if (m.vbo)   { GLuint b = m.vbo;   glf.DeleteBuffers(1, &b); m.vbo = 0; }
  if (m.vao)   { GLuint v = m.vao;   glf.DeleteVertexArrays(1, &v); m.vao = 0; }
  m.gpuDirty = true;
}

void ComputeRenderer::renderImportedMeshes(SceneState& state, int winW, int winH, float panelOffsetPx) {
  if (!m_meshProg) return;
  bool anyVisible = false;
  for (auto& m : state.importedMeshes) {
    if (m.vis && !m.missingAsset && !m.positions.empty() && !m.indices.empty()) { anyVisible = true; break; }
  }
  if (!anyVisible) return;

  const Settings& G = state.G;
  constexpr float D2R = 3.14159265359f / 180.0f;
  float e = G.el * D2R, a = G.az * D2R;
  CamBasis C = getCameraBasis(state.cam);
  Vec3 sunCol = srgbToLinear(G.sunColor);

  glClear(GL_DEPTH_BUFFER_BIT);
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LESS);

  glf.UseProgram(m_meshProg);
  glf.Uniform3f(m_meshU.uCam, C.P.x, C.P.y, C.P.z);
  glf.Uniform3f(m_meshU.uTarget, C.tgt.x, C.tgt.y, C.tgt.z);
  glf.Uniform2f(m_meshU.uRes, (float)winW, (float)winH);
  glf.Uniform1f(m_meshU.uPanelOffX, panelOffsetPx);
  glf.Uniform1f(m_meshU.uFocal, fovToFocal(G.fov));
  glf.Uniform1f(m_meshU.uOrthoScale, state.cam.dist * 0.65f);
  glf.Uniform1i(m_meshU.uOrtho, G.ortho ? 1 : 0);
  glf.Uniform3f(m_meshU.uSun, std::cos(e) * std::sin(a), std::sin(e), std::cos(e) * std::cos(a));
  glf.Uniform3f(m_meshU.uSunCol, sunCol.x, sunCol.y, sunCol.z);
  glf.Uniform1f(m_meshU.uSunI, G.sunI);
  glf.Uniform1f(m_meshU.uSky, G.sky);
  glf.Uniform1f(m_meshU.uExposure, G.exposure);
  glf.Uniform1i(m_meshU.uToneMapper, G.toneMapper);

  auto ensureGpu = [&](ImportedMesh& m) {
    if (!m.gpuDirty && m.vao) return;
    size_t vCount = m.positions.size() / 3;
    std::vector<float> inter(vCount * 12);
    for (size_t i = 0; i < vCount; i++) {
      inter[i * 12 + 0] = m.positions[i * 3 + 0];
      inter[i * 12 + 1] = m.positions[i * 3 + 1];
      inter[i * 12 + 2] = m.positions[i * 3 + 2];
      inter[i * 12 + 3] = (i * 3 + 2 < m.normals.size()) ? m.normals[i * 3 + 0] : 0.0f;
      inter[i * 12 + 4] = (i * 3 + 2 < m.normals.size()) ? m.normals[i * 3 + 1] : 1.0f;
      inter[i * 12 + 5] = (i * 3 + 2 < m.normals.size()) ? m.normals[i * 3 + 2] : 0.0f;
      inter[i * 12 + 6] = (i * 2 + 1 < m.uvs.size()) ? m.uvs[i * 2 + 0] : 0.0f;
      inter[i * 12 + 7] = (i * 2 + 1 < m.uvs.size()) ? m.uvs[i * 2 + 1] : 0.0f;
      inter[i * 12 + 8]  = (i * 4 + 3 < m.colors.size()) ? m.colors[i * 4 + 0] : 1.0f;
      inter[i * 12 + 9]  = (i * 4 + 3 < m.colors.size()) ? m.colors[i * 4 + 1] : 1.0f;
      inter[i * 12 + 10] = (i * 4 + 3 < m.colors.size()) ? m.colors[i * 4 + 2] : 1.0f;
      inter[i * 12 + 11] = (i * 4 + 3 < m.colors.size()) ? m.colors[i * 4 + 3] : 1.0f;
    }
    if (!m.vao) glf.GenVertexArrays(1, &m.vao);
    if (!m.vbo) glf.GenBuffers(1, &m.vbo);
    if (!m.ebo) glf.GenBuffers(1, &m.ebo);
    glf.BindVertexArray(m.vao);
    glf.BindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glf.BufferData(GL_ARRAY_BUFFER, inter.size() * sizeof(float), inter.data(), GL_STATIC_DRAW);
    glf.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ebo);
    glf.BufferData(GL_ELEMENT_ARRAY_BUFFER, m.indices.size() * sizeof(uint32_t), m.indices.data(), GL_STATIC_DRAW);
    GLsizei stride = 12 * sizeof(float);
    glf.EnableVertexAttribArray(0); glf.VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void*)0);
    glf.EnableVertexAttribArray(1); glf.VertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void*)(3 * sizeof(float)));
    glf.EnableVertexAttribArray(2); glf.VertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void*)(6 * sizeof(float)));
    glf.EnableVertexAttribArray(3); glf.VertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, stride, (void*)(8 * sizeof(float)));
    glf.BindVertexArray(0);

    if (!m.texRgba.empty() && m.texW > 0 && m.texH > 0) {
      if (!m.glTex) glGenTextures(1, &m.glTex);
      glBindTexture(GL_TEXTURE_2D, m.glTex);
      glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, m.texW, m.texH, 0, GL_RGBA, GL_UNSIGNED_BYTE, m.texRgba.data());
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }
    m.gpuDirty = false;
  };

  auto drawPass = [&](bool drawRefTint) {
    for (auto& m : state.importedMeshes) {
      if (!m.vis || m.missingAsset || m.positions.empty() || m.indices.empty()) continue;
      if (m.referenceTint != drawRefTint) continue;
      ensureGpu(m);
      Mat3 R = rotM(m.rot);
      glf.UniformMatrix3fv(m_meshU.uRot, 1, GL_FALSE, R.m);
      glf.Uniform3f(m_meshU.uPos, m.pos.x, m.pos.y, m.pos.z);
      glf.Uniform3f(m_meshU.uScale, m.scale.x, m.scale.y, m.scale.z);
      glf.Uniform1i(m_meshU.uRefTint, m.referenceTint ? 1 : 0);
      glf.Uniform1i(m_meshU.uSelected, (m.id == state.selMeshId) ? 1 : 0);
      if (m.glTex) {
        glf.ActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m.glTex);
        glf.Uniform1i(m_meshU.uBaseTex, 0);
        glf.Uniform1i(m_meshU.uHasTex, 1);
      } else {
        glf.Uniform1i(m_meshU.uHasTex, 0);
      }
      glf.BindVertexArray(m.vao);
      glDrawElements(GL_TRIANGLES, (GLsizei)m.indices.size(), GL_UNSIGNED_INT, nullptr);
    }
  };

  glDisable(GL_BLEND);
  glDepthMask(GL_TRUE);
  drawPass(false);

  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_FALSE);
  drawPass(true);

  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glDisable(GL_DEPTH_TEST);
  glf.BindVertexArray(0);
  glf.UseProgram(0);
}
