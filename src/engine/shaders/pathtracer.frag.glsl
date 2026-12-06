#version 300 es
precision highp float;
precision highp int;

#define MAXN 64
#define PI 3.14159265359
#define TAU 6.28318530718

uniform int uN, uB, uGroundMode, uModelMode, uOrtho;
uniform vec2 uRes, uOff;
uniform vec3 uCam, uTarget, uSun, uSunCol, uGroundCol, uBackdropCol;
uniform float uF, uFocal, uOrthoScale, uSunI, uSky, uDofAper, uDofFocus, uHasEnv;
uniform int uPtOn;
uniform vec3 uPtPos, uPtCol;
uniform float uPtI;

uniform sampler2D uPrev;
uniform highp sampler2DArray uImg, uCol, uDec;
uniform highp sampler2D uData;
uniform sampler2D uEnv;

out vec4 o;

uint st;
uint pcg() {
  st = st * 747796405u + 2891336053u;
  uint w = ((st >> ((st >> 28u) + 4u)) ^ st) * 277803737u;
  return (w >> 22u) ^ w;
}
float rnd() { return float(pcg()) / 4294967295.0; }

vec3 randSphere() {
  float z = rnd() * 2.0 - 1.0;
  float a = rnd() * TAU;
  float r = sqrt(max(0.0, 1.0 - z * z));
  return vec3(r * cos(a), r * sin(a), z);
}

vec2 randDisk() {
  float r = sqrt(rnd());
  float a = rnd() * TAU;
  return vec2(cos(a), sin(a)) * r;
}

struct Hit {
  float d;
  vec3 alb;
  float rough;
  float metal;
  vec3 emi;
  float trans;
  float ior;
  float sss;
  float coat;
};

Hit emptyHit() {
  return Hit(1e5, vec3(0.8), 0.5, 0.0, vec3(0.0), 0.0, 1.5, 0.0, 0.0);
}

Hit mixHit(Hit a, Hit b, float d, float h) {
  return Hit(
    d,
    mix(b.alb, a.alb, h),
    mix(b.rough, a.rough, h),
    mix(b.metal, a.metal, h),
    mix(b.emi, a.emi, h),
    mix(b.trans, a.trans, h),
    mix(b.ior, a.ior, h),
    mix(b.sss, a.sss, h),
    mix(b.coat, a.coat, h)
  );
}

float combDist(float a, float b, float k, float op) {
  if (op > 2.5) return a; // Paint does not alter geometry
  if (op < 0.5) {
    if (k <= 0.0) return min(a, b);
    float h = clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0);
    return mix(b, a, h) - k * h * (1.0 - h);
  }
  if (op < 1.5) {
    if (k <= 0.0) return max(a, -b);
    float h = clamp(0.5 - 0.5 * (a + b) / k, 0.0, 1.0);
    return mix(a, -b, h) + k * h * (1.0 - h);
  }
  if (k <= 0.0) return max(a, b);
  float h = clamp(0.5 - 0.5 * (b - a) / k, 0.0, 1.0);
  return mix(b, a, h) + k * h * (1.0 - h);
}

Hit comb(Hit a, Hit b, float k, float op) {
  if (op > 2.5) {
    float kk = max(k, 0.005);
    float h = clamp(1.0 - max(b.d, 0.0) / kk, 0.0, 1.0);
    h = h * h * (3.0 - 2.0 * h);
    return mixHit(b, a, a.d, h);
  }
  if (op < 0.5) {
    if (k <= 0.0) {
      if (a.d < b.d) return a;
      return b;
    }
    float h = clamp(0.5 + 0.5 * (b.d - a.d) / k, 0.0, 1.0);
    float d = mix(b.d, a.d, h) - k * h * (1.0 - h);
    return mixHit(a, b, d, h);
  }
  if (op < 1.5) {
    if (k <= 0.0) {
      if (-b.d > a.d) { b.d = -b.d; return b; }
      return a;
    }
    float h = clamp(0.5 - 0.5 * (a.d + b.d) / k, 0.0, 1.0);
    float d = mix(a.d, -b.d, h) + k * h * (1.0 - h);
    return mixHit(b, a, d, h);
  }
  if (k <= 0.0) {
    if (a.d > b.d) return a;
    return b;
  }
  float h = clamp(0.5 - 0.5 * (b.d - a.d) / k, 0.0, 1.0);
  float d = mix(b.d, a.d, h) + k * h * (1.0 - h);
  return mixHit(a, b, d, h);
}

float sdCone(vec3 p, float r, float h) {
  vec2 q = vec2(length(p.xz), p.y + h);
  vec2 k1 = vec2(0.0, 2.0 * h);
  vec2 k2 = vec2(-r, 2.0 * h);
  vec2 ca = vec2(q.x - min(q.x, (q.y < h) ? r : 0.0), abs(q.y - h) - h);
  vec2 cb = q - k1 + k2 * clamp(dot(k1 - q, k2) / max(dot(k2, k2), 1e-5), 0.0, 1.0);
  float s = (cb.x < 0.0 && ca.y < 0.0) ? -1.0 : 1.0;
  return s * sqrt(min(dot(ca, ca), dot(cb, cb)));
}

float sdEllipsoid(vec3 p, vec3 r) {
  vec3 rr = max(r, vec3(0.005));
  float k0 = length(p / rr);
  if (k0 < 1e-5) return -min(rr.x, min(rr.y, rr.z));
  float k1 = length(p / (rr * rr));
  return k0 * (k0 - 1.0) / max(k1, 1e-5);
}

float sdHexPrism(vec3 p, vec2 h) {
  const vec3 k = vec3(-0.8660254, 0.5, 0.57735);
  p = abs(p);
  p.xz -= 2.0 * min(dot(k.xy, p.xz), 0.0) * k.xy;
  vec2 d = vec2(
    length(p.xz - vec2(clamp(p.x, -k.z * h.x, k.z * h.x), h.x)) * sign(p.z - h.x),
    p.y - h.y
  );
  return min(max(d.x, d.y), 0.0) + length(max(d, 0.0));
}

float sdPyramid(vec3 p, float b, float h) {
  float sc = max(b, 0.01);
  vec3 q = p / sc;
  float hh = max(h / sc, 0.05);
  q.y += hh * 0.5;
  float m2 = hh * hh + 0.25;
  q.xz = abs(q.xz);
  q.xz = (q.z > q.x) ? q.zx : q.xz;
  q.xz -= 0.5;
  vec3 u = vec3(q.z, hh * q.y - 0.5 * q.x, hh * q.x + 0.5 * q.y);
  float s = max(-u.x, 0.0);
  float t = clamp((u.y - 0.5 * q.z) / (m2 + 0.25), 0.0, 1.0);
  float a = m2 * (u.x + s) * (u.x + s) + u.y * u.y;
  float b2 = m2 * (u.x + 0.5 * t) * (u.x + 0.5 * t) + (u.y - m2 * t) * (u.y - m2 * t);
  float d2 = min(u.y, -u.x * m2 - u.y * 0.5) > 0.0 ? 0.0 : min(a, b2);
  return sqrt((d2 + u.z * u.z) / m2) * sign(max(u.z, -q.y)) * sc;
}

float sdCurve(vec3 p, vec4 P0, vec4 P1, vec4 P2) {
  float d = 1e5;
  vec3 a = P0.xyz;
  float ra = P0.w;
  for (int i = 1; i <= 5; i++) {
    float t = float(i) * 0.2;
    float mt = 1.0 - t;
    vec3 b = mt * mt * P0.xyz + 2.0 * mt * t * P1.xyz + t * t * P2.xyz;
    float rb = mt * mt * P0.w + 2.0 * mt * t * P1.w + t * t * P2.w;
    vec3 pa = p - a;
    vec3 ba = b - a;
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-6), 0.0, 1.0);
    d = min(d, length(pa - ba * h) - mix(ra, rb, h));
    a = b;
    ra = rb;
  }
  return d;
}

float groundDist(vec3 p) {
  if (uGroundMode <= 0) return 1e5;
  if (uGroundMode == 5) {
    vec2 qC = vec2(p.y + 1.0 - 2.2, p.z + 3.2 - 2.2);
    if (qC.x < 0.0 && qC.y < 0.0) return 2.2 - length(qC);
    return min(p.y + 1.0, p.z + 3.2);
  }
  return p.y + 1.0;
}

float evalShapeDist(int i, vec3 p, vec4 A, vec4 B, vec4 D, vec4 G, vec4 H, out vec3 q0Out) {
  vec4 R0w = texelFetch(uData, ivec2(8, i), 0);
  vec4 R1w = texelFetch(uData, ivec2(9, i), 0);
  vec4 R2w = texelFetch(uData, ivec2(10, i), 0);
  mat3 R = mat3(R0w.xyz, R1w.xyz, R2w.xyz);
  float taperVal = R2w.w;
  float t = A.w;

  vec3 pp = p;
  int mMask = int(G.y + 0.5);
  if ((mMask & 1) != 0) pp.x = abs(pp.x);
  if ((mMask & 2) != 0) pp.y = abs(pp.y);
  if ((mMask & 4) != 0) pp.z = abs(pp.z);

  if (H.y > 1.5 && H.z > 1.5) {
    float an = TAU / H.z;
    float a = atan(pp.z, pp.x);
    float id = floor(a / an + 0.5);
    float ca = cos(id * an), sa = sin(id * an);
    pp.xz = mat2(ca, sa, -sa, ca) * pp.xz;
  }

  vec3 q = R * (pp - A.xyz);

  if (H.y > 0.5 && H.y < 1.5 && H.z > 1.5) {
    float spc = max(H.w, 0.05);
    float halfN = (H.z - 1.0) * 0.5;
    float id = clamp(round(q.x / spc + halfN) - halfN, -halfN, halfN);
    q.x -= id * spc;
  }

  float taperScale = 1.0;
  if (abs(taperVal) > 0.001) {
    float sT = clamp(1.0 + taperVal * q.y, 0.2, 3.0);
    q.xz /= sT;
    taperScale = min(sT, 1.0);
  }

  if (abs(G.w) > 0.001) {
    float ang = G.w * q.y;
    float cs = cos(ang), sn = sin(ang);
    q.xz = mat2(cs, -sn, sn, cs) * q.xz;
  }

  if (abs(H.x) > 0.001) {
    float ang = H.x * q.x;
    float cs = cos(ang), sn = sin(ang);
    q.xy = mat2(cs, -sn, sn, cs) * q.xy;
  }

  q0Out = q;
  vec3 s = B.xyz;
  float d = 1e5;

  if (t < 0.5) {
    d = length(q) - s.x;
  } else if (t < 1.5) {
    vec3 w = abs(q) - (s - B.w);
    d = length(max(w, 0.0)) + min(max(w.x, max(w.y, w.z)), 0.0) - B.w;
  } else if (t < 2.5) {
    d = length(vec2(length(q.xz) - s.x, q.y)) - s.y;
  } else if (t < 3.5) {
    vec2 w = vec2(length(q.xz) - s.x, abs(q.y) - s.y);
    d = min(max(w.x, w.y), 0.0) + length(max(w, 0.0));
  } else if (t < 4.5) {
    q.y -= clamp(q.y, -s.y, s.y);
    d = length(q) - s.x;
  } else if (t < 5.5 || (t > 9.5 && t < 10.5)) {
    float layer = mod(D.y, 16.0);
    vec2 uv = clamp(q.xy / (2.0 * s.xy) + 0.5, 0.0, 1.0);
    float dd = texture(uImg, vec3(uv, layer)).r * 2.0 * min(s.x, s.y) + length(max(abs(q.xy) - s.xy, 0.0));
    vec2 w = vec2(dd + B.w, abs(q.z) - s.z + B.w);
    d = min(max(w.x, w.y), 0.0) + length(max(w, 0.0)) - B.w;
  } else if (t < 6.5) {
    d = sdCone(q, max(s.x - B.w, 0.01), max(s.y - B.w, 0.01)) - B.w;
  } else if (t < 7.5) {
    d = sdEllipsoid(q, s);
  } else if (t < 8.5) {
    d = sdHexPrism(q, max(s.xy - B.w, vec2(0.01))) - B.w;
  } else if (t < 9.5) {
    d = sdPyramid(q, s.x, s.y);
  } else if (t > 11.5 && t < 12.5) {
    vec4 P0 = texelFetch(uData, ivec2(12, i), 0);
    vec4 P1 = texelFetch(uData, ivec2(13, i), 0);
    vec4 P2 = texelFetch(uData, ivec2(14, i), 0);
    d = sdCurve(q, P0, P1, P2);
  }

  d *= taperScale;
  if (G.z > 0.001) d = abs(d) - G.z;
  return d;
}

// Fast geometry-only distance evaluator (used for raymarching, normals, shadows, AO)
float mapDist(vec3 p) {
  float r = 1e5;
  float stk0 = 1e5, stk1 = 1e5, stk2 = 1e5;
  int sp = 0;

  for (int i = 0; i < MAXN; i++) {
    if (i >= uN) break;
    vec4 A = texelFetch(uData, ivec2(0, i), 0);
    float t = A.w;

    if (t > 97.5 && t < 98.5) {
      if (sp == 0) stk0 = r;
      else if (sp == 1) stk1 = r;
      else if (sp == 2) stk2 = r;
      if (sp < 3) { sp++; r = 1e5; }
      continue;
    }
    if (t > 98.5) {
      if (sp > 0) {
        sp--;
        float prevG = stk0;
        if (sp == 1) prevG = stk1;
        else if (sp == 2) prevG = stk2;
        vec4 Cg = texelFetch(uData, ivec2(2, i), 0);
        vec4 Dg = texelFetch(uData, ivec2(3, i), 0);
        r = combDist(prevG, r, Cg.w, Dg.x);
      }
      continue;
    }

    vec4 D = texelFetch(uData, ivec2(3, i), 0);
    if (D.x > 2.5) continue; // Skip Paint shapes during pure distance evaluation

    vec4 C = texelFetch(uData, ivec2(2, i), 0);
    vec4 G = texelFetch(uData, ivec2(6, i), 0);
    vec4 M = texelFetch(uData, ivec2(11, i), 0);

    if (M.y < 1e4 && D.x < 0.5) {
      vec3 pp = p;
      int mMask = int(G.y + 0.5);
      if ((mMask & 1) != 0) pp.x = abs(pp.x);
      if ((mMask & 2) != 0) pp.y = abs(pp.y);
      if ((mMask & 4) != 0) pp.z = abs(pp.z);
      if (length(pp - A.xyz) - M.y > r + C.w + 0.01) continue;
    }

    vec4 B = texelFetch(uData, ivec2(1, i), 0);
    vec4 H = texelFetch(uData, ivec2(7, i), 0);
    vec3 q0;
    float d = evalShapeDist(i, p, A, B, D, G, H, q0);
    r = combDist(r, d, C.w, D.x);
  }

  return min(r, groundDist(p));
}

// Full material + distance evaluator (called ONLY once at the hit point!)
Hit mapMat(vec3 p) {
  Hit r = emptyHit();
  Hit stk0 = emptyHit();
  Hit stk1 = emptyHit();
  Hit stk2 = emptyHit();
  int sp = 0;

  for (int i = 0; i < MAXN; i++) {
    if (i >= uN) break;
    vec4 A = texelFetch(uData, ivec2(0, i), 0);
    float t = A.w;

    if (t > 97.5 && t < 98.5) {
      if (sp == 0) stk0 = r;
      else if (sp == 1) stk1 = r;
      else if (sp == 2) stk2 = r;
      if (sp < 3) { sp++; r = emptyHit(); }
      continue;
    }
    if (t > 98.5) {
      if (sp > 0) {
        sp--;
        Hit prevG = stk0;
        if (sp == 1) prevG = stk1;
        else if (sp == 2) prevG = stk2;
        vec4 Cg = texelFetch(uData, ivec2(2, i), 0);
        vec4 Dg = texelFetch(uData, ivec2(3, i), 0);
        r = comb(prevG, r, Cg.w, Dg.x);
      }
      continue;
    }

    vec4 C = texelFetch(uData, ivec2(2, i), 0);
    vec4 D = texelFetch(uData, ivec2(3, i), 0);
    vec4 G = texelFetch(uData, ivec2(6, i), 0);
    vec4 M = texelFetch(uData, ivec2(11, i), 0);

    if (M.y < 1e4) {
      vec3 pp = p;
      int mMask = int(G.y + 0.5);
      if ((mMask & 1) != 0) pp.x = abs(pp.x);
      if ((mMask & 2) != 0) pp.y = abs(pp.y);
      if ((mMask & 4) != 0) pp.z = abs(pp.z);
      float boundD = length(pp - A.xyz) - M.y;
      if (D.x < 0.5 && boundD > r.d + C.w + 0.02) continue;
      if (D.x > 2.5 && boundD > C.w + 0.02) continue;
    }

    vec4 B = texelFetch(uData, ivec2(1, i), 0);
    vec4 E = texelFetch(uData, ivec2(4, i), 0);
    vec4 F = texelFetch(uData, ivec2(5, i), 0);
    vec4 H = texelFetch(uData, ivec2(7, i), 0);
    float sssVal = texelFetch(uData, ivec2(8, i), 0).w;
    float coatVal = texelFetch(uData, ivec2(9, i), 0).w;

    vec3 q0;
    float d = evalShapeDist(i, p, A, B, D, G, H, q0);
    vec3 cc = C.rgb;
    vec3 s = B.xyz;

    if ((t > 4.5 && t < 5.5 || (t > 9.5 && t < 10.5)) && D.y >= 16.0) {
      float layer = mod(D.y, 16.0);
      vec2 uv = clamp(q0.xy / (2.0 * s.xy) + 0.5, 0.0, 1.0);
      cc *= texture(uCol, vec3(uv, layer)).rgb;
    }

    if (E.x > 0.5) {
      vec3 ex = (t < 0.5) ? vec3(s.x) :
                (t < 1.5 || t > 6.5) ? s :
                (t < 2.5) ? vec3(s.x + s.y, s.x + s.y, s.y) :
                (t < 3.5 || t < 6.5) ? vec3(s.x, s.y, s.x) :
                (t < 4.5) ? vec3(s.x, s.y + s.x, s.x) : s;
      ex = max(ex, vec3(0.01));
      vec3 ab = ((t > 0.5 && t < 1.5) || t > 4.5) ? abs(q0 / ex) : abs(normalize(q0 + 1e-5));
      float ly = E.x - 1.0;
      float tl = D.w;
      vec4 tx;
      if (D.z < 0.5) {
        tx = texture(uDec, vec3(q0.xy / (2.0 * ex.xy) * tl + 0.5, ly));
      } else if (D.z < 1.5) {
        vec3 wt = pow(ab, vec3(8.0));
        wt /= max(wt.x + wt.y + wt.z, 1e-5);
        tx = wt.z * texture(uDec, vec3(q0.xy / (2.0 * ex.xy) * tl + 0.5, ly)) +
             wt.x * texture(uDec, vec3(q0.zy / (2.0 * ex.zy) * tl + 0.5, ly)) +
             wt.y * texture(uDec, vec3(q0.xz / (2.0 * ex.xz) * tl + 0.5, ly));
      } else if (D.z < 2.5) {
        tx = texture(uDec, vec3(atan(q0.x, q0.z) / TAU * tl + 0.5, q0.y / (2.0 * ex.y) * tl + 0.5, ly));
      } else {
        tx = texture(uDec, vec3(atan(q0.x, q0.z) / TAU * tl + 0.5, asin(clamp(q0.y / max(length(q0), 1e-5), -1.0, 1.0)) / PI * tl + 0.5, ly));
      }
      cc = mix(cc, tx.rgb, tx.a * E.y);
    }

    Hit cur = Hit(d, cc, E.z, E.w, F.rgb, F.w, G.x, sssVal, coatVal);
    r = comb(r, cur, C.w, D.x);
  }

  float g = groundDist(p);
  if (g < r.d) {
    if (uGroundMode == 1) {
      float c = mod(floor(p.x) + floor(p.z), 2.0);
      r = Hit(g, vec3(0.28 + 0.24 * c), 0.55, 0.0, vec3(0.0), 0.0, 1.5, 0.0, 0.0);
    } else if (uGroundMode == 2) {
      r = Hit(g, uGroundCol, 0.82, 0.0, vec3(0.0), 0.0, 1.5, 0.0, 0.0);
    } else if (uGroundMode == 3) {
      r = Hit(g, uGroundCol, 0.08, 0.15, vec3(0.0), 0.0, 1.5, 0.0, 0.0);
    } else if (uGroundMode == 4) {
      r = Hit(g, vec3(0.85), 0.9, 0.0, vec3(0.0), 0.0, 1.5, 0.0, 0.0);
    } else {
      r = Hit(g, uBackdropCol, 0.88, 0.0, vec3(0.0), 0.0, 1.5, 0.0, 0.0);
    }
  }
  return r;
}

float march(vec3 ro, vec3 rd, float side) {
  float t = 0.0;
  for (int i = 0; i < 96; i++) {
    float d = mapDist(ro + rd * t) * side;
    if (d < 0.0008 * t + 0.0004) return t;
    t += max(d * 0.92, 0.001);
    if (t > 40.0) break;
  }
  return -1.0;
}

bool shadowRay(vec3 ro, vec3 rd, float maxT) {
  float t = 0.015;
  for (int i = 0; i < 40; i++) {
    float d = mapDist(ro + rd * t);
    if (d < 0.0008) return true;
    t += max(abs(d) * 0.95, 0.004);
    if (t > maxT) break;
  }
  return false;
}

float calcAO(vec3 p, vec3 n) {
  float occ = 0.0;
  float sca = 1.0;
  for (int i = 0; i < 4; i++) {
    float h = 0.03 + 0.10 * float(i);
    float d = mapDist(p + h * n);
    occ += (h - d) * sca;
    sca *= 0.72;
  }
  return clamp(1.0 - 2.0 * occ, 0.18, 1.0);
}

vec3 calcNormal(vec3 p) {
  vec2 e = vec2(1.0, -1.0) * 0.0008;
  return normalize(
    e.xyy * mapDist(p + e.xyy) +
    e.yyx * mapDist(p + e.yyx) +
    e.yxy * mapDist(p + e.yxy) +
    e.xxx * mapDist(p + e.xxx)
  );
}

vec3 sampleSky(vec3 d) {
  if (uHasEnv > 0.5) {
    vec2 uv = vec2(atan(d.z, d.x) / TAU + 0.5, asin(clamp(d.y, -1.0, 1.0)) / PI + 0.5);
    return texture(uEnv, uv).rgb * uSky * 1.4;
  }
  if (uGroundMode == 5) {
    vec3 top = vec3(1.15, 1.08, 0.98);
    vec3 mid = uBackdropCol * 1.1;
    return mix(mid, top, pow(clamp(d.y * 0.5 + 0.5, 0.0, 1.0), 1.4)) * uSky;
  }
  vec3 horizon = vec3(0.82, 0.86, 0.95);
  vec3 zenith = vec3(0.22, 0.42, 0.88);
  vec3 ground = vec3(0.14, 0.15, 0.18);
  vec3 col = d.y >= 0.0
    ? mix(horizon, zenith, pow(clamp(d.y, 0.0, 1.0), 0.65))
    : mix(horizon * 0.45, ground, clamp(-d.y * 2.5, 0.0, 1.0));
  return col * uSky;
}

float schlick(float cosTheta, float f0) {
  return f0 + (1.0 - f0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

void main() {
  st = uint(gl_FragCoord.x) + uint(gl_FragCoord.y) * uint(uRes.x) + uint(uF) * uint(uRes.x * uRes.y) + 17u;
  pcg(); pcg();

  vec3 fw = normalize(uTarget - uCam);
  vec3 rt = normalize(cross(fw, vec3(0.0, 1.0, 0.0)));
  vec3 u = cross(rt, fw);

  vec2 jitter = (uModelMode > 0) ? vec2(0.5) : vec2(rnd(), rnd());
  vec2 uv = (gl_FragCoord.xy + jitter - 0.5 * uRes - uOff) / uRes.y;

  vec3 ro, rd;
  if (uOrtho > 0) {
    ro = uCam + (rt * uv.x + u * uv.y) * uOrthoScale;
    rd = fw;
  } else {
    ro = uCam;
    rd = normalize(fw * uFocal + rt * uv.x + u * uv.y);
    if (uModelMode == 0 && uDofAper > 0.0005) {
      vec3 focusPt = ro + rd * uDofFocus;
      vec2 disk = randDisk() * uDofAper;
      ro += rt * disk.x + u * disk.y;
      rd = normalize(focusPt - ro);
    }
  }

  // ---- Fast 60 FPS Model Mode ----
  if (uModelMode > 0) {
    float t = march(ro, rd, 1.0);
    if (t < 0.0) {
      vec3 bg = mix(vec3(0.09, 0.10, 0.13), vec3(0.16, 0.18, 0.23), clamp(uv.y + 0.5, 0.0, 1.0));
      o = vec4(bg, 1.0);
      return;
    }
    vec3 p = ro + rd * t;
    Hit hit = mapMat(p);
    vec3 n = calcNormal(p);
    float ao = calcAO(p, n);
    vec3 keyDir = normalize(uSun);
    vec3 fillDir = normalize(-rt * 0.7 + u * 0.5 - fw * 0.4);
    float wrap = max((dot(n, keyDir) + hit.sss * 0.7) / (1.0 + hit.sss * 0.7), 0.0);
    float fill = max(dot(n, fillDir), 0.0) * 0.35;
    float hemi = (n.y * 0.5 + 0.5) * 0.45 + 0.15;
    vec3 hVec = normalize(keyDir - rd);
    float specPow = mix(96.0, 6.0, hit.rough);
    float spec = pow(max(dot(n, hVec), 0.0), specPow) * mix(0.25, 1.0, max(hit.metal, hit.coat));
    float rim = pow(1.0 - max(dot(n, -rd), 0.0), 3.0) * (0.22 + hit.coat * 0.45);
    vec3 col = hit.alb * (wrap * 0.85 * uSunCol + fill + hemi) * ao + vec3(spec + rim) * 0.55 + hit.emi;
    o = vec4(col, 1.0);
    return;
  }

  // ---- Progressive Path Tracer (Render Mode) ----
  vec3 col = vec3(0.0);
  vec3 thr = vec3(1.0);
  float side = 1.0;

  for (int b = 0; b < 8; b++) {
    if (b >= uB) break;
    float t = march(ro, rd, side);
    if (t < 0.0) {
      col += thr * sampleSky(rd);
      break;
    }

    vec3 p = ro + rd * t;
    Hit hit = mapMat(p);
    vec3 n = calcNormal(p) * side;
    if (dot(n, rd) > 0.0) n = -n;

    col += thr * hit.emi;

    if (uGroundMode == 4 && b == 0 && abs(p.y + 1.0) < 0.004) {
      vec3 sd = normalize(uSun + randSphere() * 0.045);
      bool inShadow = shadowRay(p + n * 0.005, sd, 20.0);
      vec3 bg = sampleSky(rd);
      col += thr * (inShadow ? bg * 0.35 : bg);
      break;
    }

    float rough = clamp(hit.rough, 0.02, 1.0);
    float cosTheta = clamp(dot(-rd, n), 0.0, 1.0);

    if (hit.coat > 0.01 && side > 0.0) {
      float coatFresnel = schlick(cosTheta, 0.04) * hit.coat;
      if (rnd() < coatFresnel) {
        vec3 refl = reflect(rd, n);
        rd = normalize(refl + randSphere() * 0.018);
        ro = p + n * 0.005;
        continue;
      }
    }

    if (hit.trans > 0.01 && rnd() < hit.trans) {
      float eta = side > 0.0 ? (1.0 / hit.ior) : hit.ior;
      float f0 = pow((1.0 - hit.ior) / (1.0 + hit.ior), 2.0);
      float fresnel = schlick(cosTheta, f0);
      vec3 refr = refract(rd, n, eta);
      if (length(refr) < 0.001 || rnd() < fresnel) {
        rd = normalize(reflect(rd, n) + randSphere() * (rough * rough * 0.5));
        ro = p + n * 0.005;
      } else {
        rd = normalize(refr + randSphere() * (rough * rough * 0.35));
        ro = p - n * 0.006;
        side = -side;
        thr *= mix(vec3(1.0), hit.alb, 0.25);
      }
      continue;
    }

    float f0Scalar = mix(0.04, 0.95, hit.metal);
    float specProb = clamp(schlick(cosTheta, f0Scalar), 0.04, 0.98);
    if (hit.metal > 0.5) specProb = mix(specProb, 1.0, hit.metal);

    if (rnd() < specProb) {
      vec3 refl = reflect(rd, n);
      vec3 specDir = normalize(refl + randSphere() * (rough * rough));
      if (dot(specDir, n) < 0.0) specDir = normalize(n + randSphere());
      vec3 tint = mix(vec3(1.0), hit.alb, hit.metal);
      vec3 sd = normalize(uSun + randSphere() * 0.05);
      float ndl = dot(n, sd);
      if (ndl > 0.0 && dot(refl, sd) > 1.0 - rough * 0.5 && !shadowRay(p + n * 0.005, sd, 20.0)) {
        col += thr * tint * uSunCol * uSunI * 0.35;
      }
      rd = specDir;
      thr *= tint;
    } else {
      vec3 sd = normalize(uSun + randSphere() * 0.06);
      float nl = dot(n, sd);
      if (nl > 0.0 && !shadowRay(p + n * 0.005, sd, 20.0)) {
        col += thr * hit.alb * uSunCol * nl * uSunI;
      }
      if (hit.sss > 0.01) {
        float thick = clamp(-mapDist(p - n * 0.22) * 3.5, 0.0, 1.0);
        float transTerm = (1.0 - thick * 0.65) * hit.sss;
        float wrap = clamp((dot(n, sd) + 0.65) / 1.65, 0.0, 1.0);
        float backGlow = pow(clamp(dot(-rd, sd), 0.0, 1.0), 2.5) * 0.5;
        vec3 sssTint = pow(max(hit.alb, vec3(0.01)), vec3(0.7)) * vec3(1.15, 1.0, 0.85);
        col += thr * sssTint * uSunCol * (wrap * 0.32 + backGlow) * transTerm * uSunI;
      }
      if (uPtOn > 0) {
        vec3 toL = uPtPos + randSphere() * 0.12 - p;
        float distL = length(toL);
        vec3 lDir = toL / max(distL, 1e-4);
        float nlP = dot(n, lDir);
        if (nlP > 0.0 && !shadowRay(p + n * 0.005, lDir, distL - 0.05)) {
          float atten = 1.0 / (1.0 + distL * distL * 0.35);
          col += thr * hit.alb * uPtCol * nlP * uPtI * atten;
        }
      }
      rd = normalize(n + randSphere());
      thr *= hit.alb;
    }

    ro = p + n * 0.005;

    if (b >= 3) {
      float pSurv = clamp(max(thr.r, max(thr.g, thr.b)), 0.08, 0.95);
      if (rnd() > pSurv) break;
      thr /= pSurv;
    }
  }

  vec3 prev = texelFetch(uPrev, ivec2(gl_FragCoord.xy), 0).rgb;
  vec3 sampleCol = clamp(col, vec3(0.0), vec3(14.0));
  o = vec4(mix(prev, sampleCol, 1.0 / (uF + 1.0)), 1.0);
}
