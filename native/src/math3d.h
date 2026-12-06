#pragma once
#include <cmath>
#include <algorithm>
#include <array>

struct Vec3 {
  float x = 0, y = 0, z = 0;
  Vec3() = default;
  Vec3(float a, float b, float c) : x(a), y(b), z(c) {}
  float& operator[](int i) { return i == 0 ? x : (i == 1 ? y : z); }
  float operator[](int i) const { return i == 0 ? x : (i == 1 ? y : z); }
  Vec3 operator+(const Vec3& b) const { return {x + b.x, y + b.y, z + b.z}; }
  Vec3 operator-(const Vec3& b) const { return {x - b.x, y - b.y, z - b.z}; }
  Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
  Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
  Vec3 operator-() const { return {-x, -y, -z}; }
};

inline float vDot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 vCross(const Vec3& a, const Vec3& b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float vLen(const Vec3& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
inline Vec3 vNorm(const Vec3& a) {
  float l = vLen(a);
  return l > 1e-6f ? a / l : Vec3{0, 0, 1};
}
inline float clampf(float x, float lo = 0.0f, float hi = 1.0f) {
  return std::max(lo, std::min(hi, x));
}

struct Mat3 {
  // Column-major matching GLSL mat3
  float m[9] = {1,0,0, 0,1,0, 0,0,1};
};

inline Mat3 m3Mul(const Mat3& A, const Mat3& B) {
  Mat3 R{};
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++)
      R.m[i * 3 + j] = A.m[i * 3] * B.m[j] + A.m[i * 3 + 1] * B.m[3 + j] + A.m[i * 3 + 2] * B.m[6 + j];
  return R;
}

inline Mat3 m3Transpose(const Mat3& M) {
  Mat3 T{};
  T.m[0]=M.m[0]; T.m[1]=M.m[3]; T.m[2]=M.m[6];
  T.m[3]=M.m[1]; T.m[4]=M.m[4]; T.m[5]=M.m[7];
  T.m[6]=M.m[2]; T.m[7]=M.m[5]; T.m[8]=M.m[8];
  return T;
}

inline Vec3 m3MulVec(const Mat3& M, const Vec3& v) {
  return {
    M.m[0] * v.x + M.m[3] * v.y + M.m[6] * v.z,
    M.m[1] * v.x + M.m[4] * v.y + M.m[7] * v.z,
    M.m[2] * v.x + M.m[5] * v.y + M.m[8] * v.z
  };
}

inline Mat3 rotM(const Vec3& deg) {
  constexpr float D2R = 3.14159265359f / 180.0f;
  float a = deg.x * D2R, b = deg.y * D2R, c = deg.z * D2R;
  float ca = std::cos(a), sa = std::sin(a);
  float cb = std::cos(b), sb = std::sin(b);
  float cc = std::cos(c), sc = std::sin(c);
  Mat3 X{{1,0,0, 0,ca,-sa, 0,sa,ca}};
  Mat3 Y{{cb,0,sb, 0,1,0, -sb,0,cb}};
  Mat3 Z{{cc,-sc,0, sc,cc,0, 0,0,1}};
  return m3Mul(Z, m3Mul(Y, X));
}

inline Mat3 axRot(int axisIdx, float th) {
  static const Vec3 W[3] = {{1,0,0}, {0,1,0}, {0,0,1}};
  Vec3 a = W[axisIdx];
  float c = std::cos(th), s = std::sin(th), t = 1.0f - c;
  return Mat3{{
    t*a.x*a.x + c,       t*a.x*a.y - s*a.z, t*a.x*a.z + s*a.y,
    t*a.x*a.y + s*a.z,   t*a.y*a.y + c,     t*a.y*a.z - s*a.x,
    t*a.x*a.z - s*a.y,   t*a.y*a.z + s*a.x, t*a.z*a.z + c
  }};
}

inline Vec3 matToEuler(const Mat3& R) {
  constexpr float R2D = 180.0f / 3.14159265359f;
  float b = std::asin(clampf(-R.m[6], -1.0f, 1.0f));
  if (std::abs(R.m[6]) < 0.9999f) {
    return {std::atan2(R.m[7], R.m[8]) * R2D, b * R2D, std::atan2(R.m[3], R.m[0]) * R2D};
  }
  return {std::atan2(-R.m[5], R.m[4]) * R2D, b * R2D, 0.0f};
}

inline float srgbChannelToLinear(float c) {
  c = clampf(c);
  return (c <= 0.04045f) ? (c / 12.92f) : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

inline Vec3 srgbToLinear(const Vec3& c) {
  return {srgbChannelToLinear(c.x), srgbChannelToLinear(c.y), srgbChannelToLinear(c.z)};
}

struct Camera {
  float yaw = 0.38f;
  float pitch = 0.14f;
  float dist = 4.5f;
  Vec3 target = {0.0f, 0.15f, 0.0f};
};

struct CamBasis {
  Vec3 P, tgt, fw, rt, u;
};

inline float fovToFocal(float fovDeg) {
  float rad = fovDeg * 3.14159265359f / 180.0f;
  return 0.5f / std::tan(rad * 0.5f);
}

inline CamBasis getCameraBasis(const Camera& cam) {
  float cp = std::cos(cam.pitch);
  Vec3 off = {
    cam.dist * cp * std::sin(cam.yaw),
    cam.dist * std::sin(cam.pitch),
    cam.dist * cp * std::cos(cam.yaw)
  };
  Vec3 P = cam.target + off;
  Vec3 fw = vNorm(cam.target - P);
  Vec3 rt = vNorm({-fw.z, 0.0f, fw.x});
  Vec3 u = vCross(rt, fw);
  return {P, cam.target, fw, rt, u};
}

inline void rayAtPixel(float mx, float my, float vpW, float vpH, float offX, const Camera& cam, float fovDeg, bool ortho, Vec3& ro, Vec3& rd) {
  CamBasis C = getCameraBasis(cam);
  float ux = (mx - 0.5f * vpW - offX) / vpH;
  float uy = (0.5f * vpH - my) / vpH;
  if (ortho) {
    float sc = cam.dist * 0.65f;
    ro = C.P + C.rt * (ux * sc) + C.u * (uy * sc);
    rd = C.fw;
  } else {
    float focal = fovToFocal(fovDeg);
    ro = C.P;
    rd = vNorm(C.fw * focal + C.rt * ux + C.u * uy);
  }
}

inline bool projectPoint(const Vec3& p, float vpW, float vpH, float offX, const Camera& cam, float fovDeg, bool ortho, float& sx, float& sy) {
  CamBasis C = getCameraBasis(cam);
  Vec3 v = p - C.P;
  float z = vDot(v, C.fw);
  if (ortho) {
    float sc = cam.dist * 0.65f;
    sx = 0.5f * vpW + offX + (vDot(v, C.rt) / sc) * vpH;
    sy = 0.5f * vpH - (vDot(v, C.u) / sc) * vpH;
    return true;
  }
  if (z < 0.05f) return false;
  float focal = fovToFocal(fovDeg);
  sx = 0.5f * vpW + offX + (focal * vDot(v, C.rt) * vpH) / z;
  sy = 0.5f * vpH - (focal * vDot(v, C.u) * vpH) / z;
  return true;
}
