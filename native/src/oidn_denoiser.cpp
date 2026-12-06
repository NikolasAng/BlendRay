#include "oidn_denoiser.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace {
constexpr int OIDN_DEVICE_TYPE_DEFAULT_VAL = 0;
constexpr int OIDN_FORMAT_FLOAT3_VAL = 3;
}

bool OidnDenoiser::init(const std::string& exeDir) {
  shutdown();
  std::string localDll = exeDir.empty() ? "OpenImageDenoise.dll" : (exeDir + "\\OpenImageDenoise.dll");
  HMODULE mod = LoadLibraryA(localDll.c_str());
  if (!mod) mod = LoadLibraryA("OpenImageDenoise.dll");
  if (!mod) return false;
  m_dll = mod;

  pNewDevice      = reinterpret_cast<FnNewDevice>(GetProcAddress(mod, "oidnNewDevice"));
  pCommitDevice   = reinterpret_cast<FnCommitDevice>(GetProcAddress(mod, "oidnCommitDevice"));
  pReleaseDevice  = reinterpret_cast<FnReleaseDevice>(GetProcAddress(mod, "oidnReleaseDevice"));
  pGetError       = reinterpret_cast<FnGetError>(GetProcAddress(mod, "oidnGetDeviceError"));
  pNewFilter      = reinterpret_cast<FnNewFilter>(GetProcAddress(mod, "oidnNewFilter"));
  pSetSharedImage = reinterpret_cast<FnSetSharedImage>(GetProcAddress(mod, "oidnSetSharedFilterImage"));
  pSetBool        = reinterpret_cast<FnSetBool>(GetProcAddress(mod, "oidnSetFilterBool"));
  pCommitFilter   = reinterpret_cast<FnCommitFilter>(GetProcAddress(mod, "oidnCommitFilter"));
  pExecuteFilter  = reinterpret_cast<FnExecuteFilter>(GetProcAddress(mod, "oidnExecuteFilter"));
  pReleaseFilter  = reinterpret_cast<FnReleaseFilter>(GetProcAddress(mod, "oidnReleaseFilter"));

  if (!pNewDevice || !pCommitDevice || !pReleaseDevice || !pNewFilter ||
      !pSetSharedImage || !pSetBool || !pCommitFilter || !pExecuteFilter || !pReleaseFilter) {
    shutdown();
    return false;
  }

  m_device = pNewDevice(OIDN_DEVICE_TYPE_DEFAULT_VAL);
  if (!m_device) { shutdown(); return false; }
  pCommitDevice(m_device);
  if (pGetError && pGetError(m_device, nullptr) != 0) { shutdown(); return false; }

  m_filter = pNewFilter(m_device, "RT");
  if (!m_filter) { shutdown(); return false; }
  m_ready = true;
  return true;
}

void OidnDenoiser::shutdown() {
  if (m_filter && pReleaseFilter) pReleaseFilter(m_filter);
  if (m_device && pReleaseDevice) pReleaseDevice(m_device);
  m_filter = nullptr;
  m_device = nullptr;
  if (m_dll) {
    FreeLibrary(reinterpret_cast<HMODULE>(m_dll));
    m_dll = nullptr;
  }
  m_ready = false;
}

bool OidnDenoiser::denoise(int w, int h,
                           const float* colorRgb,
                           const float* albedoRgb,
                           const float* normalRgb,
                           float* outRgb) {
  if (!m_ready || !m_filter || !colorRgb || !outRgb || w < 1 || h < 1) return false;
  size_t pixStride = 3 * sizeof(float);
  size_t rowStride = (size_t)w * pixStride;
  pSetSharedImage(m_filter, "color", const_cast<float*>(colorRgb), OIDN_FORMAT_FLOAT3_VAL, (size_t)w, (size_t)h, 0, pixStride, rowStride);
  if (albedoRgb) {
    pSetSharedImage(m_filter, "albedo", const_cast<float*>(albedoRgb), OIDN_FORMAT_FLOAT3_VAL, (size_t)w, (size_t)h, 0, pixStride, rowStride);
  }
  if (normalRgb) {
    pSetSharedImage(m_filter, "normal", const_cast<float*>(normalRgb), OIDN_FORMAT_FLOAT3_VAL, (size_t)w, (size_t)h, 0, pixStride, rowStride);
  }
  pSetSharedImage(m_filter, "output", outRgb, OIDN_FORMAT_FLOAT3_VAL, (size_t)w, (size_t)h, 0, pixStride, rowStride);
  pSetBool(m_filter, "hdr", true);
  pSetBool(m_filter, "cleanAux", false);
  pCommitFilter(m_filter);
  pExecuteFilter(m_filter);
  return !(pGetError && pGetError(m_device, nullptr) != 0);
}
