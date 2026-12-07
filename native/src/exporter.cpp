#include "exporter.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commdlg.h>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <thread>
#include <cmath>
#include <cstring>

static constexpr float TAU = 6.28318530718f;

static float sdConeCpu(Vec3 q, float r, float h) {
  float q0 = std::hypot(q.x, q.z), q1 = q.y + h;
  float k1y = 2.0f * h, k2x = -r, k2y = 2.0f * h;
  float cax = q0 - std::min(q0, q1 < h ? r : 0.0f);
  float cay = std::abs(q1 - h) - h;
  float t = clampf(((-q0) * k2x + (k1y - q1) * k2y) / std::max(k2x * k2x + k2y * k2y, 1e-5f));
  float cbx = q0 + k2x * t, cby = q1 - k1y + k2y * t;
  float s = (cbx < 0.0f && cay < 0.0f) ? -1.0f : 1.0f;
  return s * std::sqrt(std::min(cax * cax + cay * cay, cbx * cbx + cby * cby));
}

// High-Quality Exact Euclidean Ellipsoid SDF (matches GPU sdEllipsoid)
static float sdEllipsoidCpu(Vec3 p, Vec3 s) {
  Vec3 a = {std::max(s.x, 0.005f), std::max(s.y, 0.005f), std::max(s.z, 0.005f)};
  Vec3 q = {std::abs(p.x), std::abs(p.y), std::abs(p.z)};
  float minA = std::min({a.x, a.y, a.z});
  float maxA = std::max({a.x, a.y, a.z});
  if (maxA - minA < 1e-4f) return vLen(q) - a.x;

  float k0 = std::hypot(q.x / a.x, q.y / a.y, q.z / a.z);
  if (k0 < 1e-5f) return -minA;

  Vec3 a2 = {a.x * a.x, a.y * a.y, a.z * a.z};
  float m2 = minA * minA;
  if (k0 < 1.0f) {
    bool deg = false;
    Vec3 x = {0, 0, 0};
    if (a.x <= a.y && a.x <= a.z && q.x < 1e-5f) {
      float uy = a2.y * q.y / std::max(a2.y - m2, 1e-6f);
      float uz = a2.z * q.z / std::max(a2.z - m2, 1e-6f);
      float s2 = (uy / a.y) * (uy / a.y) + (uz / a.z) * (uz / a.z);
      if (s2 < 1.0f) { x = {a.x * std::sqrt(1.0f - s2), uy, uz}; deg = true; }
    } else if (a.y <= a.x && a.y <= a.z && q.y < 1e-5f) {
      float ux = a2.x * q.x / std::max(a2.x - m2, 1e-6f);
      float uz = a2.z * q.z / std::max(a2.z - m2, 1e-6f);
      float s2 = (ux / a.x) * (ux / a.x) + (uz / a.z) * (uz / a.z);
      if (s2 < 1.0f) { x = {ux, a.y * std::sqrt(1.0f - s2), uz}; deg = true; }
    } else if (a.z <= a.x && a.z <= a.y && q.z < 1e-5f) {
      float ux = a2.x * q.x / std::max(a2.x - m2, 1e-6f);
      float uy = a2.y * q.y / std::max(a2.y - m2, 1e-6f);
      float s2 = (ux / a.x) * (ux / a.x) + (uy / a.y) * (uy / a.y);
      if (s2 < 1.0f) { x = {ux, uy, a.z * std::sqrt(1.0f - s2)}; deg = true; }
    }
    if (deg) return -vLen(x - q);
  }

  Vec3 a2q2 = {a2.x * q.x * q.x, a2.y * q.y * q.y, a2.z * q.z * q.z};
  float t = (k0 > 1.0f) ? std::max(0.0f, std::hypot(q.x * a.x, q.y * a.y, q.z * a.z) - maxA * maxA)
                        : (-m2 + minA * std::max(vLen(q), 1e-4f));
  t = std::max(t, -m2 + 1e-6f);
  for (int i = 0; i < 6; i++) {
    float dx = std::max(a2.x + t, 1e-6f), dy = std::max(a2.y + t, 1e-6f), dz = std::max(a2.z + t, 1e-6f);
    float ix = 1.0f / dx, iy = 1.0f / dy, iz = 1.0f / dz;
    float g = a2q2.x * ix * ix + a2q2.y * iy * iy + a2q2.z * iz * iz - 1.0f;
    float gp = -2.0f * (a2q2.x * ix * ix * ix + a2q2.y * iy * iy * iy + a2q2.z * iz * iz * iz);
    if (std::abs(g) < 1e-5f || std::abs(gp) < 1e-7f) break;
    t = std::max(t - g / gp, -m2 + 1e-6f);
  }
  Vec3 x = {a2.x * q.x / std::max(a2.x + t, 1e-6f),
            a2.y * q.y / std::max(a2.y + t, 1e-6f),
            a2.z * q.z / std::max(a2.z + t, 1e-6f)};
  float dist = vLen(x - q);
  return (k0 < 1.0f) ? -dist : dist;
}

static float sdHexPrismCpu(Vec3 q, float hx, float hy) {
  const float kx = -0.8660254f, ky = 0.5f, kz = 0.57735f;
  float px = std::abs(q.x), py = std::abs(q.y), pz = std::abs(q.z);
  float dot = 2.0f * std::min(kx * px + ky * pz, 0.0f);
  px -= dot * kx; pz -= dot * ky;
  float cx = clampf(px, -kz * hx, kz * hx);
  float dx = std::hypot(px - cx, pz - hx) * (pz < hx ? -1.0f : 1.0f);
  float dy = py - hy;
  return std::min(std::max(dx, dy), 0.0f) + std::hypot(std::max(dx, 0.0f), std::max(dy, 0.0f));
}

static float sdPyramidCpu(Vec3 q, float b, float h) {
  float sc = std::max(b, 0.01f);
  float px = std::abs(q.x / sc), pz = std::abs(q.z / sc);
  float hh = std::max(h / sc, 0.05f);
  float py = q.y / sc + hh * 0.5f;
  float m2 = hh * hh + 0.25f;
  if (pz > px) std::swap(px, pz);
  px -= 0.5f; pz -= 0.5f;
  float ux = pz, uy = hh * py - 0.5f * px, uz = hh * px + 0.5f * py;
  float s = std::max(-ux, 0.0f);
  float t = clampf((uy - 0.5f * pz) / (m2 + 0.25f));
  float a = m2 * (ux + s) * (ux + s) + uy * uy;
  float b2 = m2 * (ux + 0.5f * t) * (ux + 0.5f * t) + (uy - m2 * t) * (uy - m2 * t);
  float d2 = (std::min(uy, -ux * m2 - uy * 0.5f) > 0.0f) ? 0.0f : std::min(a, b2);
  return std::sqrt((d2 + uz * uz) / m2) * (std::max(uz, -py) < 0.0f ? -1.0f : 1.0f) * sc;
}

static float sdCubicSegCpu(Vec3 p, Vec3 A, float r0, Vec3 B, float r1, Vec3 C, float r2, Vec3 D, float r3) {
  float tBest = 0.0f, minD2 = 1e12f;
  for (int i = 0; i <= 12; i++) {
    float t = (float)i / 12.0f, mt = 1.0f - t;
    Vec3 pt = A*(mt*mt*mt) + B*(3*mt*mt*t) + C*(3*mt*t*t) + D*(t*t*t);
    Vec3 diff = pt - p;
    float d2 = vDot(diff, diff);
    if (d2 < minD2) { minD2 = d2; tBest = t; }
  }
  float t = tBest;
  for (int it = 0; it < 4; it++) {
    float mt = 1.0f - t;
    Vec3 pt = A*(mt*mt*mt) + B*(3*mt*mt*t) + C*(3*mt*t*t) + D*(t*t*t);
    Vec3 d1 = ((B - A)*(mt*mt) + (C - B)*(2*mt*t) + (D - C)*(t*t)) * 3.0f;
    Vec3 d2 = ((C - B*2.0f + A)*mt + (D - C*2.0f + B)*t) * 6.0f;
    Vec3 diff = pt - p;
    float f = vDot(diff, d1);
    float fp = vDot(d1, d1) + vDot(diff, d2);
    float denom = std::max(fp, vDot(d1, d1) * 0.5f + 1e-5f);
    t = clampf(t - f / denom);
  }
  float mt = 1.0f - t;
  float w0 = mt*mt*mt, w1 = 3*mt*mt*t, w2 = 3*mt*t*t, w3 = t*t*t;
  Vec3 pt = A*w0 + B*w1 + C*w2 + D*w3;
  float r = r0*w0 + r1*w1 + r2*w2 + r3*w3;
  return vLen(p - pt) - r;
}

static float sdCurveCpu(Vec3 p, const Shape& o) {
  int nPts = std::clamp(o.curveCount, 3, 8);
  Vec3 pts[8]; float rs[8];
  for (int i = 0; i < nPts; i++) {
    pts[i] = o.cp[i];
    if (o.curve2D) pts[i].z = 0.0f;
    rs[i] = std::max(0.01f, o.cr[i]);
  }

  if (nPts <= 3) {
    Vec3 A = pts[0], B = pts[1], C = pts[2];
    Vec3 a = B - A;
    Vec3 b = A - B * 2.0f + C;
    Vec3 c = a * 2.0f;
    Vec3 d = A - p;
    float bb = vDot(b, b);
    float tBest = 0.0f;
    if (bb < 1e-6f) {
      Vec3 ca = C - A;
      tBest = clampf(vDot(p - A, ca) / std::max(vDot(ca, ca), 1e-6f));
    } else {
      float kk = 1.0f / bb;
      float kx = kk * vDot(a, b);
      float ky = kk * (2.0f * vDot(a, a) + vDot(d, b)) / 3.0f;
      float kz = kk * vDot(d, a);
      float p1 = ky - kx * kx;
      float p3 = p1 * p1 * p1;
      float q1 = kx * (2.0f * kx * kx - 3.0f * ky) + kz;
      float h = q1 * q1 + 4.0f * p3;
      if (h >= 0.0f) {
        h = std::sqrt(h);
        float x0 = (h - q1) * 0.5f, x1 = (-h - q1) * 0.5f;
        tBest = clampf(std::cbrt(x0) + std::cbrt(x1) - kx);
      } else {
        float z = std::sqrt(-p1);
        float v = std::acos(clampf(q1 / (p1 * z * 2.0f), -1.0f, 1.0f)) / 3.0f;
        float m = std::cos(v), n = std::sin(v) * 1.732050808f;
        float ts[3] = {clampf((m + m) * z - kx), clampf((-n - m) * z - kx), clampf((n - m) * z - kx)};
        float bestD2 = 1e12f;
        for (int k = 0; k < 3; k++) {
          Vec3 qv = d + (c + b * ts[k]) * ts[k];
          float d2 = vDot(qv, qv);
          if (d2 < bestD2) { bestD2 = d2; tBest = ts[k]; }
        }
      }
    }
    float mt = 1.0f - tBest;
    Vec3 pt = A * (mt * mt) + B * (2.0f * mt * tBest) + C * (tBest * tBest);
    float r = rs[0] * (mt * mt) + rs[1] * (2.0f * mt * tBest) + rs[2] * (tBest * tBest);
    return vLen(p - pt) - r;
  } else {
    float d = 1e5f;
    for (int i = 0; i < nPts - 1; i++) {
      Vec3 P0 = pts[i], P1 = pts[i + 1];
      float R0 = rs[i], R1 = rs[i + 1];
      Vec3 T0 = (i == 0) ? (P1 - P0) : (P1 - pts[i - 1]) * 0.5f;
      Vec3 T1 = (i + 2 >= nPts) ? (P1 - P0) : (pts[i + 2] - P0) * 0.5f;
      float rT0 = (i == 0) ? (R1 - R0) : (R1 - rs[i - 1]) * 0.5f;
      float rT1 = (i + 2 >= nPts) ? (R1 - R0) : (rs[i + 2] - R0) * 0.5f;
      Vec3 B1 = P0 + T0 * (1.0f / 3.0f), B2 = P1 - T1 * (1.0f / 3.0f);
      float rB1 = std::max(0.01f, R0 + rT0 * (1.0f / 3.0f));
      float rB2 = std::max(0.01f, R1 - rT1 * (1.0f / 3.0f));
      d = std::min(d, sdCubicSegCpu(p, P0, R0, B1, rB1, B2, rB2, P1, R1));
    }
    return d;
  }
}

static float sdVarFilletPolyCpu(Vec3 q, const Shape& o) {
  int nPts = std::clamp(o.curveCount, 3, 8);
  bool isOpen = o.polyOpen;
  struct V2 { float x, y; };
  V2 v[8], aPt[8], bPt[8], cen[8];
  float r[8], rEff[8];
  bool hasArc[8];
  for (int i = 0; i < nPts; i++) {
    v[i] = {o.cp[i].x, o.cp[i].y};
    r[i] = std::max(0.0f, o.cr[i]);
    aPt[i] = bPt[i] = cen[i] = v[i];
    rEff[i] = 0.0f;
    hasArc[i] = false;
  }
  for (int i = 0; i < nPts; i++) {
    if (isOpen && (i == 0 || i == nPts - 1)) continue;
    int ip = (i + nPts - 1) % nPts;
    int inx = (i + 1) % nPts;
    V2 eIn = {v[ip].x - v[i].x, v[ip].y - v[i].y};
    V2 eOut = {v[inx].x - v[i].x, v[inx].y - v[i].y};
    float lIn = std::hypot(eIn.x, eIn.y);
    float lOut = std::hypot(eOut.x, eOut.y);
    if (r[i] > 1e-4f && lIn > 1e-4f && lOut > 1e-4f) {
      V2 uIn = {eIn.x / lIn, eIn.y / lIn};
      V2 uOut = {eOut.x / lOut, eOut.y / lOut};
      float c = clampf(uIn.x * uOut.x + uIn.y * uOut.y, -0.999f, 0.999f);
      float sinH = std::sqrt(std::max(0.5f * (1.0f - c), 1e-6f));
      float cosH = std::sqrt(std::max(0.5f * (1.0f + c), 1e-6f));
      float tanH = sinH / cosH;
      float dt = std::min(r[i] / std::max(tanH, 1e-4f), 0.45f * std::min(lIn, lOut));
      if (dt > 1e-4f) {
        aPt[i] = {v[i].x + uIn.x * dt, v[i].y + uIn.y * dt};
        bPt[i] = {v[i].x + uOut.x * dt, v[i].y + uOut.y * dt};
        rEff[i] = dt * tanH;
        V2 bs = {uIn.x + uOut.x, uIn.y + uOut.y};
        float bl = std::max(std::hypot(bs.x, bs.y), 1e-6f);
        cen[i] = {v[i].x + (bs.x / bl) * (rEff[i] / sinH), v[i].y + (bs.y / bl) * (rEff[i] / sinH)};
        hasArc[i] = true;
      }
    }
  }
  V2 p = {q.x, q.y};
  float minD2 = 1e10f;
  float sgn = 1.0f;
  int edgeCount = isOpen ? (nPts - 1) : nPts;
  for (int i = 0; i < edgeCount; i++) {
    int j = (i + 1) % nPts;
    V2 p0 = bPt[i], p1 = aPt[j];
    V2 e = {p1.x - p0.x, p1.y - p0.y};
    V2 w = {p.x - p0.x, p.y - p0.y};
    float ee = e.x * e.x + e.y * e.y;
    float h = clampf(ee > 1e-8f ? (w.x * e.x + w.y * e.y) / ee : 0.0f, 0.0f, 1.0f);
    V2 b = {w.x - e.x * h, w.y - e.y * h};
    minD2 = std::min(minD2, b.x * b.x + b.y * b.y);
    if (!isOpen) {
      bool c0 = p.y >= p0.y, c1 = p.y < p1.y, c2 = e.x * w.y > e.y * w.x;
      if ((c0 && c1 && c2) || (!c0 && !c1 && !c2)) sgn = -sgn;
    }
  }
  for (int i = 0; i < nPts; i++) {
    if (!hasArc[i]) continue;
    V2 p0 = aPt[i], p1 = bPt[i];
    if (!isOpen) {
      V2 e = {p1.x - p0.x, p1.y - p0.y};
      V2 w = {p.x - p0.x, p.y - p0.y};
      bool c0 = p.y >= p0.y, c1 = p.y < p1.y, c2 = e.x * w.y > e.y * w.x;
      if ((c0 && c1 && c2) || (!c0 && !c1 && !c2)) sgn = -sgn;
      V2 dc = {p.x - cen[i].x, p.y - cen[i].y};
      if (dc.x * dc.x + dc.y * dc.y < rEff[i] * rEff[i]) {
        float crP = e.x * w.y - e.y * w.x;
        V2 wv = {v[i].x - p0.x, v[i].y - p0.y};
        float crV = e.x * wv.y - e.y * wv.x;
        if (crP * crV > 0.0f) sgn = -sgn;
      }
    }
    V2 da = {p0.x - cen[i].x, p0.y - cen[i].y};
    V2 db = {p1.x - cen[i].x, p1.y - cen[i].y};
    V2 dp = {p.x - cen[i].x, p.y - cen[i].y};
    float ab = da.x * db.y - da.y * db.x;
    float ap = da.x * dp.y - da.y * dp.x;
    float pb = dp.x * db.y - dp.y * db.x;
    if (ab * ap >= 0.0f && ab * pb >= 0.0f) {
      float ad = std::abs(std::hypot(dp.x, dp.y) - rEff[i]);
      minD2 = std::min(minD2, ad * ad);
    }
  }
  float d2 = std::sqrt(minD2);
  d2 = isOpen ? (d2 - std::max(0.015f, o.size.x)) : (sgn * d2);
  float rv = std::min(o.rnd, std::max(0.0f, o.size.z - 0.005f));
  float wx = d2 + rv;
  float wy = std::abs(q.z) - std::max(o.size.z - rv, 0.005f);
  return std::min(std::max(wx, wy), 0.0f) + std::hypot(std::max(wx, 0.0f), std::max(wy, 0.0f)) - rv;
}

static float sdHelixCpu(Vec3 p, float majR, float halfH, float tubeR, float turns) {
  constexpr float PI_F = 3.14159265359f;
  constexpr float TAU_F = 6.28318530718f;
  float R = std::max(0.04f, majR);
  float H = std::max(0.05f, halfH);
  float tr = std::max(0.012f, tubeR);
  float nT = std::max(0.5f, turns);
  float pitch = (2.0f * H) / nT;
  float k = pitch / TAU_F;
  float tMax = nT * PI_F;
  float ang = std::atan2(p.z, p.x);
  float n0 = std::round((p.y - k * ang) / pitch);
  float bestD = 1e5f;
  for (int j = -1; j <= 1; j++) {
    float t = clampf(ang + (n0 + (float)j) * TAU_F, -tMax, tMax);
    Vec3 c = {R * std::cos(t), k * t, R * std::sin(t)};
    Vec3 T = {-R * std::sin(t), k, R * std::cos(t)};
    float dt = vDot(p - c, T) / std::max(vDot(T, T), 1e-6f);
    t = clampf(t + dt, -tMax, tMax);
    c = {R * std::cos(t), k * t, R * std::sin(t)};
    bestD = std::min(bestD, vLen(p - c) - tr);
  }
  return bestD;
}

static float sdSweepProfile2DCpu(float ux, float uy, float r, int prof) {
  float rad = std::max(0.015f, r);
  if (prof == 0) return std::hypot(ux, uy) - rad;
  if (prof == 1) {
    float rr = rad * 0.25f;
    float wx = std::abs(ux) - (rad - rr), wy = std::abs(uy) - (rad - rr);
    return std::hypot(std::max(wx, 0.0f), std::max(wy, 0.0f)) + std::min(std::max(wx, wy), 0.0f) - rr;
  }
  if (prof == 2) return (std::abs(ux) + std::abs(uy) - rad * 1.35f) * 0.70710678f;
  if (prof == 3) {
    float a = std::atan2(uy, ux);
    float m = 0.72f + 0.28f * std::cos(5.0f * a);
    return (std::hypot(ux, uy) - rad * m) * 0.75f;
  }
  if (prof == 4) return std::abs(std::hypot(ux, uy) - rad * 0.85f) - rad * 0.22f;
  float wx = std::abs(ux) - rad * 1.45f, wy = std::abs(uy) - rad * 0.28f;
  return std::hypot(std::max(wx, 0.0f), std::max(wy, 0.0f)) + std::min(std::max(wx, wy), 0.0f) - rad * 0.08f;
}

static float sdSweepCpu(Vec3 p, const Shape& o) {
  int nPts = std::clamp(o.curveCount, 3, 8);
  int prof = std::clamp(o.sweepProfile, 0, 5);
  float bestD = 1e5f;
  for (int i = 0; i < nPts - 1; i++) {
    Vec3 a = o.cp[i], b = o.cp[i + 1];
    Vec3 ab = b - a;
    float segLen = vLen(ab);
    if (segLen < 1e-4f) continue;
    Vec3 T = ab * (1.0f / segLen);
    Vec3 ap = p - a;
    float s = vDot(ap, T);
    float h = clampf(s / segLen, 0.0f, 1.0f);
    float rad = o.cr[i] + (o.cr[i + 1] - o.cr[i]) * h;
    Vec3 refUp = (std::abs(T.y) < 0.92f) ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
    Vec3 U = vNorm(vCross(refUp, T));
    Vec3 V = vCross(T, U);
    Vec3 perp = ap - T * (h * segLen);
    float ux = vDot(perp, U), uy = vDot(perp, V);
    if (std::abs(o.twist) > 1e-4f) {
      float ang = o.twist * ((float)i + h) * 1.5f;
      float cs = std::cos(ang), sn = std::sin(ang);
      float nx = cs * ux - sn * uy, ny = sn * ux + cs * uy;
      ux = nx; uy = ny;
    }
    float d2 = sdSweepProfile2DCpu(ux, uy, rad, prof);
    float ax = std::max(0.0f, std::abs(s - 0.5f * segLen) - 0.5f * segLen);
    float dSeg = (ax > 0.0f) ? std::hypot(std::max(d2, 0.0f), ax) : d2;
    bestD = std::min(bestD, dSeg);
  }
  return bestD;
}

static float sdTrapezoidCpu(Vec3 q, const Shape& o) {
  float r1 = o.size.x, r2 = std::max(0.0f, o.trapTopWidth), he = o.size.y, hz = o.size.z, off = o.trapTopOffset;
  float vx[4] = {-r1, r1, off + r2, off - r2};
  float vy[4] = {-he, -he, he, he};
  float d2 = 1e9f;
  bool inside = true;
  for (int i = 0; i < 4; i++) {
    int j = (i + 1) % 4;
    float ex = vx[j] - vx[i], ey = vy[j] - vy[i];
    float px = q.x - vx[i], py = q.y - vy[i];
    float ee = ex * ex + ey * ey;
    float h = clampf((px * ex + py * ey) / std::max(ee, 1e-6f));
    float dx = px - ex * h, dy = py - ey * h;
    d2 = std::min(d2, dx * dx + dy * dy);
    if (ee > 1e-6f && (ex * py - ey * px) < 0.0f) inside = false;
  }
  float d2d = (inside ? -1.0f : 1.0f) * std::sqrt(d2);
  float wx = d2d + o.rnd, wy = std::abs(q.z) - hz + o.rnd;
  return std::min(std::max(wx, wy), 0.0f) + std::hypot(std::max(wx, 0.0f), std::max(wy, 0.0f)) - o.rnd;
}

struct CpuHit { float d; Vec3 col; };

static CpuHit combCpu(CpuHit a, CpuHit b, float k, int op) {
  if (op == CSG_PAINT) {
    float kk = std::max(k, 0.005f);
    float h = clampf(1.0f - std::max(b.d, 0.0f) / kk);
    h = h * h * (3.0f - 2.0f * h);
    return {a.d, a.col * (1.0f - h) + b.col * h};
  }
  if (op == CSG_UNION) {
    if (k <= 0.0f) return a.d < b.d ? a : b;
    float h = clampf(0.5f + 0.5f * (b.d - a.d) / k);
    return {b.d * (1 - h) + a.d * h - k * h * (1 - h), b.col * (1 - h) + a.col * h};
  }
  if (op == CSG_SUBTRACT) {
    if (k <= 0.0f) return (-b.d > a.d) ? CpuHit{-b.d, b.col} : a;
    float h = clampf(0.5f - 0.5f * (a.d + b.d) / k);
    return {a.d * (1 - h) - b.d * h + k * h * (1 - h), a.col * (1 - h) + b.col * h};
  }
  if (k <= 0.0f) return a.d > b.d ? a : b;
  float h = clampf(0.5f - 0.5f * (b.d - a.d) / k);
  return {b.d * (1 - h) + a.d * h + k * h * (1 - h), b.col * (1 - h) + a.col * h};
}

static CpuHit evalFlat(const std::vector<FlatEntry>& flat, Vec3 p, int* outPick = nullptr, int excludeId = -1, bool includeReplaceOps = true) {
  CpuHit cur = {1e5f, {0.8f, 0.8f, 0.8f}};
  CpuHit stk[4]; int sp = 0;
  float bestD = 1e9f; int bestIdx = -1;

  for (const auto& e : flat) {
    if (e.kind == 1) { if (sp < 4) { stk[sp++] = cur; cur = {1e5f, {0.8f,0.8f,0.8f}}; } continue; }
    if (e.kind == 2) { if (sp > 0) cur = combCpu(stk[--sp], cur, e.shape.k, e.shape.op); continue; }
    const Shape& o = e.shape;
    if (excludeId >= 0 && o.id == excludeId) continue;
    Vec3 pp = p;
    if (o.mirror[0]) pp.x = std::abs(pp.x);
    if (o.mirror[1]) pp.y = std::abs(pp.y);
    if (o.mirror[2]) pp.z = std::abs(pp.z);

    if (o.arrayMode == 2 && o.arrayCount > 1) {
      float an = TAU / o.arrayCount;
      float a = std::atan2(pp.z, pp.x);
      float id = std::floor(a / an + 0.5f);
      float ca = std::cos(id * an), sa = std::sin(id * an);
      float nx = ca * pp.x + sa * pp.z, nz = -sa * pp.x + ca * pp.z;
      pp.x = nx; pp.z = nz;
    }

    Vec3 q = m3MulVec(e.R, pp - e.worldPos);
    if (o.arrayMode == 1 && o.arrayCount > 1) {
      float spc = std::max(o.arraySpacing, 0.05f);
      float halfN = (o.arrayCount - 1) * 0.5f;
      float id = clampf(std::round(q.x / spc + halfN) - halfN, -halfN, halfN);
      q.x -= id * spc;
    }

    float taperScale = 1.0f;
    if (std::abs(o.taper) > 0.001f) {
      float sT = clampf(1.0f + o.taper * q.y, 0.2f, 3.0f);
      q.x /= sT; q.z /= sT; taperScale = std::min(sT, 1.0f);
    }
    if (std::abs(o.twist) > 0.001f) {
      float ang = o.twist * q.y, cs = std::cos(ang), sn = std::sin(ang);
      float nx = cs * q.x - sn * q.z, nz = sn * q.x + cs * q.z; q.x = nx; q.z = nz;
    }
    if (std::abs(o.bend) > 0.001f) {
      float ang = o.bend * q.x, cs = std::cos(ang), sn = std::sin(ang);
      float nx = cs * q.x - sn * q.y, ny = sn * q.x + cs * q.y; q.x = nx; q.y = ny;
    }

    float d = 1e5f;
    Vec3 s = o.size;
    if (o.type == SHAPE_SPHERE) {
      if (std::abs(o.spherePower - 2.0f) < 0.02f) d = vLen(q) - s.x;
      else {
        float pw = clampf(o.spherePower, 0.5f, 8.0f);
        float lp = std::pow(std::pow(std::max(std::abs(q.x), 1e-6f), pw) +
                            std::pow(std::max(std::abs(q.y), 1e-6f), pw) +
                            std::pow(std::max(std::abs(q.z), 1e-6f), pw), 1.0f / pw);
        d = (lp - s.x) * 0.72f;
      }
    }
    else if (o.type == SHAPE_BOX) {
      float r = o.rnd;
      Vec3 w = {std::abs(q.x) - (s.x - r), std::abs(q.y) - (s.y - r), std::abs(q.z) - (s.z - r)};
      d = std::hypot(std::max(w.x, 0.0f), std::max(w.y, 0.0f), std::max(w.z, 0.0f)) + std::min(std::max({w.x, w.y, w.z}), 0.0f) - r;
    }
    else if (o.type == SHAPE_TORUS) d = std::hypot(std::hypot(q.x, q.z) - s.x, q.y) - s.y;
    else if (o.type == SHAPE_CYLINDER) {
      float rv = std::min(o.rnd, std::max(0.0f, std::min(s.x, s.y) - 0.005f));
      float a = std::hypot(q.x, q.z) - (s.x - rv), b = std::abs(q.y) - (s.y - rv);
      d = std::min(std::max(a, b), 0.0f) + std::hypot(std::max(a, 0.0f), std::max(b, 0.0f)) - rv;
    }
    else if (o.type == SHAPE_CAPSULE) { q.y -= clampf(q.y, -s.y, s.y); d = vLen(q) - s.x; }
    else if (o.type == SHAPE_CONE) d = sdConeCpu(q, std::max(s.x - o.rnd, 0.01f), std::max(s.y - o.rnd, 0.01f)) - o.rnd;
    else if (o.type == SHAPE_ELLIPSOID) d = sdEllipsoidCpu(q, s);
    else if (o.type == SHAPE_HEXPRISM) d = sdHexPrismCpu(q, std::max(s.x - o.rnd, 0.01f), std::max(s.y - o.rnd, 0.01f)) - o.rnd;
    else if (o.type == SHAPE_PYRAMID) d = sdPyramidCpu(q, s.x, s.y);
    else if (o.type == SHAPE_CURVE) d = sdCurveCpu(q, o);
    else if (o.type == SHAPE_TRAPEZOID) d = sdTrapezoidCpu(q, o);
    else if (o.type == SHAPE_POLYGON) d = sdVarFilletPolyCpu(q, o);
    else if (o.type == SHAPE_HELIX) d = sdHelixCpu(q, s.x, s.y, s.z, std::max(0.5f, o.trapTopWidth));
    else if (o.type == SHAPE_SWEEP) d = sdSweepCpu(q, o);
    else if (o.type == SHAPE_IMAGE || o.type == SHAPE_TEXT || o.type == SHAPE_MESH_SDF) {
      Vec3 w = {std::abs(q.x) - s.x, std::abs(q.y) - s.y, std::abs(q.z) - s.z};
      d = std::hypot(std::max(w.x, 0.0f), std::max(w.y, 0.0f), std::max(w.z, 0.0f)) + std::min(std::max({w.x, w.y, w.z}), 0.0f);
    }

    d *= taperScale;
    if (o.shell > 0.001f) d = std::abs(d) - o.shell;
    if (o.hole > 0.001f) d = std::max(d, -(std::hypot(q.x, q.z) - o.hole));
    if (o.trimAxis > 0 && o.trimAxis <= 6) {
      float dp = 0.0f;
      if (o.trimAxis == 1) dp = q.x - o.trimOffset;
      else if (o.trimAxis == 2) dp = -q.x - o.trimOffset;
      else if (o.trimAxis == 3) dp = q.y - o.trimOffset;
      else if (o.trimAxis == 4) dp = -q.y - o.trimOffset;
      else if (o.trimAxis == 5) dp = q.z - o.trimOffset;
      else dp = -q.z - o.trimOffset;
      if (o.trimSmooth > 0.001f) {
        float h = clampf(0.5f - 0.5f * (dp - d) / o.trimSmooth, 0.0f, 1.0f);
        d = dp * (1.0f - h) + d * h + o.trimSmooth * h * (1.0f - h);
      } else {
        d = std::max(d, dp);
      }
    }

    bool canPick = (o.op == CSG_UNION) || includeReplaceOps;
    if (outPick && canPick && std::abs(d) < bestD) { bestD = std::abs(d); bestIdx = e.origIndex; }
    cur = combCpu(cur, {d, o.col}, o.k, o.op);
  }
  if (outPick) *outPick = bestIdx;
  return cur;
}

PickResult pickRayCpu(const std::vector<Shape>& ops, const Vec3& ro, const Vec3& rd, int excludeId, bool includeReplaceOps) {
  auto flat = flattenScene(ops);
  if (flat.empty()) return {};
  float t = 0.0f;
  for (int i = 0; i < 160 && t < 45.0f; i++) {
    Vec3 p = ro + rd * t;
    int pickIdx = -1;
    float d = evalFlat(flat, p, &pickIdx, excludeId, includeReplaceOps).d;
    if (d < 0.0008f * t + 0.001f) {
      float e = 0.002f;
      Vec3 n = vNorm({
        evalFlat(flat, p + Vec3{e,0,0}, nullptr, excludeId).d - evalFlat(flat, p - Vec3{e,0,0}, nullptr, excludeId).d,
        evalFlat(flat, p + Vec3{0,e,0}, nullptr, excludeId).d - evalFlat(flat, p - Vec3{0,e,0}, nullptr, excludeId).d,
        evalFlat(flat, p + Vec3{0,0,e}, nullptr, excludeId).d - evalFlat(flat, p - Vec3{0,0,e}, nullptr, excludeId).d
      });
      return {pickIdx, p, n, true};
    }
    t += std::max(d * 0.85f, 0.002f);
  }
  return {};
}

MeshData buildMeshMultiThreaded(const std::vector<Shape>& ops, int res) {
  auto flat = flattenScene(ops);
  MeshData m;
  if (flat.empty()) return m;

  Vec3 lo = {1e9f, 1e9f, 1e9f}, hi = {-1e9f, -1e9f, -1e9f};
  for (const auto& e : flat) {
    if (e.kind != 0 || e.shape.op == CSG_SUBTRACT || e.shape.op == CSG_PAINT) continue;
    float rad = std::min(estimateBoundR(e.shape), 4.0f) + 0.25f;
    for (int mx : (e.shape.mirror[0] ? std::vector<int>{-1,1} : std::vector<int>{1}))
    for (int my : (e.shape.mirror[1] ? std::vector<int>{-1,1} : std::vector<int>{1}))
    for (int mz : (e.shape.mirror[2] ? std::vector<int>{-1,1} : std::vector<int>{1})) {
      Vec3 c = {e.worldPos.x * mx, e.worldPos.y * my, e.worldPos.z * mz};
      for (int a = 0; a < 3; a++) {
        lo[a] = std::min(lo[a], c[a] - rad);
        hi[a] = std::max(hi[a], c[a] + rad);
      }
    }
  }
  if (lo.x > hi.x) return m;

  Vec3 ext = {std::max(hi.x - lo.x, 0.2f), std::max(hi.y - lo.y, 0.2f), std::max(hi.z - lo.z, 0.2f)};
  float vox = std::max({ext.x, ext.y, ext.z}) / (float)res;
  int n0 = (int)std::ceil(ext.x / vox) + 3;
  int n1 = (int)std::ceil(ext.y / vox) + 3;
  int n2 = (int)std::ceil(ext.z / vox) + 3;
  Vec3 orig = {lo.x - vox, lo.y - vox, lo.z - vox};

  std::vector<float> F((size_t)n0 * n1 * n2);
  int numThreads = std::max(1u, std::thread::hardware_concurrency());
  std::vector<std::thread> workers;
  for (int t = 0; t < numThreads; t++) {
    workers.emplace_back([&, t]() {
      for (int k = t; k < n2; k += numThreads) {
        float pz = orig.z + k * vox;
        for (int j = 0; j < n1; j++) {
          float py = orig.y + j * vox;
          size_t row = ((size_t)k * n1 + j) * n0;
          for (int i = 0; i < n0; i++) {
            F[row + i] = evalFlat(flat, {orig.x + i * vox, py, pz}).d;
          }
        }
      }
    });
  }
  for (auto& th : workers) th.join();

  int m0 = n0 - 1, m1 = n1 - 1, m2 = n2 - 1;
  std::vector<int32_t> vm((size_t)m0 * m1 * m2, -1);
  float val[8];

  for (int k = 0; k < m2; k++) {
    for (int j = 0; j < m1; j++) {
      for (int i = 0; i < m0; i++) {
        for (int a = 0; a < 8; a++)
          val[a] = F[((size_t)(k + (a >> 2)) * n1 + j + ((a >> 1) & 1)) * n0 + i + (a & 1)];
        float sx = 0, sy = 0, sz = 0; int cnt = 0;
        for (int a = 0; a < 8; a++) {
          for (int b = 0; b < 3; b++) {
            if ((a >> b) & 1) continue;
            float va = val[a], vb = val[a | (1 << b)];
            if ((va < 0) == (vb < 0)) continue;
            float tt = va / (va - vb);
            sx += (a & 1) + (b == 0 ? tt : 0);
            sy += ((a >> 1) & 1) + (b == 1 ? tt : 0);
            sz += (a >> 2) + (b == 2 ? tt : 0);
            cnt++;
          }
        }
        if (!cnt) continue;
        Vec3 vp = {orig.x + (i + sx / cnt) * vox, orig.y + (j + sy / cnt) * vox, orig.z + (k + sz / cnt) * vox};
        CpuHit h = evalFlat(flat, vp);
        m.P.push_back(vp.x); m.P.push_back(vp.y); m.P.push_back(vp.z);
        m.Col.push_back(h.col.x); m.Col.push_back(h.col.y); m.Col.push_back(h.col.z);
        vm[((size_t)k * m1 + j) * m0 + i] = m.nv++;
      }
    }
  }

  int N[3] = {n0, n1, n2}, M[3] = {m0, m1, m2};
  for (int a = 0; a < 3; a++) {
    int u = (a + 1) % 3, v = (a + 2) % 3;
    for (int k = 0; k < n2; k++) for (int j = 0; j < n1; j++) for (int i = 0; i < n0; i++) {
      int s[3] = {i, j, k};
      if (s[a] + 1 >= N[a] || s[u] < 1 || s[v] < 1 || s[u] >= M[u] || s[v] >= M[v]) continue;
      int e[3] = {i, j, k}; e[a]++;
      float fa = F[((size_t)k * n1 + j) * n0 + i];
      float fb = F[((size_t)e[2] * n1 + e[1]) * n0 + e[0]];
      if ((fa < 0) == (fb < 0)) continue;
      auto id = [&](int du, int dv) {
        int c[3] = {i, j, k}; c[u] -= du; c[v] -= dv;
        return vm[((size_t)c[2] * m1 + c[1]) * m0 + c[0]];
      };
      int32_t q0 = id(1,1), q1 = id(0,1), q2 = id(0,0), q3 = id(1,0);
      if (q0 < 0 || q1 < 0 || q2 < 0 || q3 < 0) continue;
      if (fa < 0) { m.T.insert(m.T.end(), {(uint32_t)q0,(uint32_t)q1,(uint32_t)q2,(uint32_t)q0,(uint32_t)q2,(uint32_t)q3}); }
      else        { m.T.insert(m.T.end(), {(uint32_t)q0,(uint32_t)q2,(uint32_t)q1,(uint32_t)q0,(uint32_t)q3,(uint32_t)q2}); }
    }
  }
  return m;
}

bool exportObjFile(const MeshData& m, const std::string& path) {
  std::ofstream f(path);
  if (!f) return false;
  f << "# BlendRay Native C++ Export\n" << std::fixed;
  for (int i = 0; i < m.nv; i++) {
    f << std::setprecision(5) << "v " << m.P[i*3] << " " << m.P[i*3+1] << " " << m.P[i*3+2]
      << std::setprecision(3) << " " << m.Col[i*3] << " " << m.Col[i*3+1] << " " << m.Col[i*3+2] << "\n";
  }
  for (size_t i = 0; i < m.T.size(); i += 3)
    f << "f " << (m.T[i]+1) << " " << (m.T[i+1]+1) << " " << (m.T[i+2]+1) << "\n";
  return true;
}

bool exportStlFile(const MeshData& m, const std::string& path) {
  std::ofstream f(path, std::ios::binary);
  if (!f) return false;
  char hdr[80] = "BlendRay Native Binary STL";
  f.write(hdr, 80);
  uint32_t nt = (uint32_t)(m.T.size() / 3);
  f.write((char*)&nt, 4);
  for (uint32_t t = 0; t < nt; t++) {
    auto pt = [&](uint32_t idx) { return Vec3{m.P[idx*3], m.P[idx*3+1], m.P[idx*3+2]}; };
    Vec3 a = pt(m.T[t*3]), b = pt(m.T[t*3+1]), c = pt(m.T[t*3+2]);
    Vec3 n = vNorm(vCross(b - a, c - a));
    float tri[12] = {n.x,n.y,n.z, a.x,a.y,a.z, b.x,b.y,b.z, c.x,c.y,c.z};
    f.write((char*)tri, 48);
    uint16_t attr = 0;
    f.write((char*)&attr, 2);
  }
  return true;
}

bool exportGlbFile(const MeshData& m, const std::string& path) {
  if (m.nv == 0 || m.T.empty()) return false;
  std::vector<float> norm(m.nv * 3, 0.0f);
  for (size_t i = 0; i < m.T.size(); i += 3) {
    uint32_t a = m.T[i]*3, b = m.T[i+1]*3, c = m.T[i+2]*3;
    Vec3 va{m.P[a],m.P[a+1],m.P[a+2]}, vb{m.P[b],m.P[b+1],m.P[b+2]}, vc{m.P[c],m.P[c+1],m.P[c+2]};
    Vec3 n = vCross(vb - va, vc - va);
    for (uint32_t k : {a,b,c}) { norm[k]+=n.x; norm[k+1]+=n.y; norm[k+2]+=n.z; }
  }
  for (int i = 0; i < m.nv; i++) {
    Vec3 n = vNorm({norm[i*3], norm[i*3+1], norm[i*3+2]});
    norm[i*3]=n.x; norm[i*3+1]=n.y; norm[i*3+2]=n.z;
  }
  std::vector<float> linCol(m.nv * 3);
  for (int i = 0; i < m.nv * 3; i++) linCol[i] = std::pow(clampf(m.Col[i]), 2.2f);

  float minP[3] = {1e9f,1e9f,1e9f}, maxP[3] = {-1e9f,-1e9f,-1e9f};
  for (int i = 0; i < m.nv; i++) for (int a = 0; a < 3; a++) {
    minP[a] = std::min(minP[a], m.P[i*3+a]);
    maxP[a] = std::max(maxP[a], m.P[i*3+a]);
  }

  uint32_t posBytes = (uint32_t)(m.P.size() * 4);
  uint32_t nrmBytes = (uint32_t)(norm.size() * 4);
  uint32_t colBytes = (uint32_t)(linCol.size() * 4);
  uint32_t idxBytes = (uint32_t)(m.T.size() * 4);
  uint32_t binLen = posBytes + nrmBytes + colBytes + idxBytes;
  uint32_t binPad = (4 - (binLen % 4)) % 4;
  uint32_t totalBin = binLen + binPad;

  std::ostringstream js;
  js << "{\"asset\":{\"version\":\"2.0\",\"generator\":\"BlendRay Native\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],"
     << "\"nodes\":[{\"mesh\":0,\"name\":\"BlendRayModel\"}],"
     << "\"materials\":[{\"name\":\"BlendRayPBR\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[1,1,1,1],\"metallicFactor\":0.1,\"roughnessFactor\":0.4}}],"
     << "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1,\"COLOR_0\":2},\"indices\":3,\"material\":0}]}],"
     << "\"buffers\":[{\"byteLength\":" << totalBin << "}],"
     << "\"bufferViews\":["
     << "{\"buffer\":0,\"byteOffset\":0,\"byteLength\":" << posBytes << ",\"target\":34962},"
     << "{\"buffer\":0,\"byteOffset\":" << posBytes << ",\"byteLength\":" << nrmBytes << ",\"target\":34962},"
     << "{\"buffer\":0,\"byteOffset\":" << (posBytes+nrmBytes) << ",\"byteLength\":" << colBytes << ",\"target\":34962},"
     << "{\"buffer\":0,\"byteOffset\":" << (posBytes+nrmBytes+colBytes) << ",\"byteLength\":" << idxBytes << ",\"target\":34963}],"
     << "\"accessors\":["
     << "{\"bufferView\":0,\"componentType\":5126,\"count\":" << m.nv << ",\"type\":\"VEC3\",\"min\":[" << minP[0] << "," << minP[1] << "," << minP[2] << "],\"max\":[" << maxP[0] << "," << maxP[1] << "," << maxP[2] << "]},"
     << "{\"bufferView\":1,\"componentType\":5126,\"count\":" << m.nv << ",\"type\":\"VEC3\"},"
     << "{\"bufferView\":2,\"componentType\":5126,\"count\":" << m.nv << ",\"type\":\"VEC3\"},"
     << "{\"bufferView\":3,\"componentType\":5125,\"count\":" << m.T.size() << ",\"type\":\"SCALAR\"}]}";

  std::string jsonStr = js.str();
  while (jsonStr.size() % 4 != 0) jsonStr.push_back(' ');
  uint32_t totalJson = (uint32_t)jsonStr.size();
  uint32_t totalSize = 12 + 8 + totalJson + 8 + totalBin;

  std::ofstream f(path, std::ios::binary);
  if (!f) return false;
  uint32_t hdr[3] = {0x46546c67u, 2u, totalSize};
  uint32_t jHdr[2] = {totalJson, 0x4e4f534au};
  uint32_t bHdr[2] = {totalBin, 0x004e4942u};
  f.write((char*)hdr, 12);
  f.write((char*)jHdr, 8);
  f.write(jsonStr.data(), totalJson);
  f.write((char*)bHdr, 8);
  f.write((char*)m.P.data(), posBytes);
  f.write((char*)norm.data(), nrmBytes);
  f.write((char*)linCol.data(), colBytes);
  f.write((char*)m.T.data(), idxBytes);
  char z[4] = {0,0,0,0};
  if (binPad) f.write(z, binPad);
  return true;
}

std::string openSaveDialog(const char* filter, const char* defaultExt, const char* defaultName) {
  char fileBuf[MAX_PATH] = {};
  if (defaultName) std::strncpy(fileBuf, defaultName, MAX_PATH - 1);
  OPENFILENAMEA ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.lpstrFilter = filter;
  ofn.lpstrFile = fileBuf;
  ofn.nMaxFile = MAX_PATH;
  ofn.lpstrDefExt = defaultExt;
  ofn.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
  if (GetSaveFileNameA(&ofn)) return std::string(fileBuf);
  return "";
}

std::string openLoadDialog(const char* filter) {
  char fileBuf[MAX_PATH] = {};
  OPENFILENAMEA ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.lpstrFilter = filter;
  ofn.lpstrFile = fileBuf;
  ofn.nMaxFile = MAX_PATH;
  ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
  if (GetOpenFileNameA(&ofn)) return std::string(fileBuf);
  return "";
}
