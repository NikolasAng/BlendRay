#pragma once
#include <string>
#include <vector>

// Dynamically loads Intel Open Image Denoise (OpenImageDenoise.dll) if installed next to
// the executable or on system PATH. Falls back gracefully when the DLL is not present.
class OidnDenoiser {
public:
  ~OidnDenoiser() { shutdown(); }
  bool init(const std::string& exeDir);
  void shutdown();
  bool available() const { return m_ready; }

  // All buffers are packed RGB float3 (3 floats/pixel), width * height * 3 floats.
  bool denoise(int w, int h,
               const float* colorRgb,
               const float* albedoRgb,
               const float* normalRgb,
               float* outRgb);

private:
  void* m_dll = nullptr;
  void* m_device = nullptr;
  void* m_filter = nullptr;
  bool m_ready = false;

  using FnNewDevice = void* (*)(int);
  using FnCommitDevice = void (*)(void*);
  using FnReleaseDevice = void (*)(void*);
  using FnGetError = int (*)(void*, const char**);
  using FnNewFilter = void* (*)(void*, const char*);
  using FnSetSharedImage = void (*)(void*, const char*, void*, int, size_t, size_t, size_t, size_t, size_t);
  using FnSetBool = void (*)(void*, const char*, bool);
  using FnCommitFilter = void (*)(void*);
  using FnExecuteFilter = void (*)(void*);
  using FnReleaseFilter = void (*)(void*);

  FnNewDevice pNewDevice = nullptr;
  FnCommitDevice pCommitDevice = nullptr;
  FnReleaseDevice pReleaseDevice = nullptr;
  FnGetError pGetError = nullptr;
  FnNewFilter pNewFilter = nullptr;
  FnSetSharedImage pSetSharedImage = nullptr;
  FnSetBool pSetBool = nullptr;
  FnCommitFilter pCommitFilter = nullptr;
  FnExecuteFilter pExecuteFilter = nullptr;
  FnReleaseFilter pReleaseFilter = nullptr;
};
