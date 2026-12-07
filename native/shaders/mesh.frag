#version 460 core
in vec3 vWorldPos;
in vec3 vNorm;
in vec2 vUv;
in vec4 vCol;

uniform sampler2D uBaseTex;
uniform int uHasTex;
uniform vec3 uCam;
uniform vec3 uTarget;
uniform vec3 uSun;
uniform vec3 uSunCol;
uniform float uSunI;
uniform float uSky;
uniform int uRefTint;
uniform int uSelected;
uniform float uExposure;
uniform int uToneMapper;

out vec4 o;

vec3 aces(vec3 c) {
  return (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
}

vec3 agxDefaultContrastApprox(vec3 x) {
  vec3 x2 = x * x;
  vec3 x4 = x2 * x2;
  return + 15.5     * x4 * x2
         - 40.14    * x4 * x
         + 31.96    * x4
         - 6.868    * x2 * x
         + 0.4298   * x2
         + 0.1191   * x
         - 0.00232;
}

vec3 agx(vec3 val) {
  const mat3 agxMat = mat3(
    vec3(0.842479062253094, 0.0423282422610123, 0.0423756549057051),
    vec3(0.0784335999999992, 0.878468636469772, 0.0784336),
    vec3(0.0792237451477643, 0.0791661274605434, 0.879142973793104)
  );
  const mat3 agxOutMat = mat3(
    vec3(1.19687900512017,  -0.0528968517574562, -0.0529716355144438),
    vec3(-0.0980208811401368, 1.15190312990417,   -0.0980434501171241),
    vec3(-0.0990297440797205, -0.0989611768448433, 1.15107367264116)
  );
  const float minEv = -12.47393;
  const float maxEv = 4.026069;
  val = agxMat * max(val, vec3(1e-6));
  val = clamp(log2(val), minEv, maxEv);
  val = (val - minEv) / (maxEv - minEv);
  val = agxDefaultContrastApprox(val);
  val = agxOutMat * val;
  return clamp(val, 0.0, 1.0);
}

vec3 srgbToLinear(vec3 c) {
  c = clamp(c, 0.0, 1.0);
  vec3 sLo = c / 12.92;
  vec3 sHi = pow((c + 0.055) / 1.055, vec3(2.4));
  return mix(sHi, sLo, lessThanEqual(c, vec3(0.04045)));
}

vec3 linearToSrgb(vec3 c) {
  c = clamp(c, 0.0, 1.0);
  vec3 sLo = c * 12.92;
  vec3 sHi = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
  return mix(sHi, sLo, lessThanEqual(c, vec3(0.0031308)));
}

void main() {
  vec3 n = normalize(vNorm);
  vec3 v = normalize(uCam - vWorldPos);
  if (dot(n, v) < 0.0) n = -n;

  vec4 texCol = (uHasTex > 0) ? texture(uBaseTex, vUv) : vec4(1.0);
  vec3 albedo = srgbToLinear(vCol.rgb) * texCol.rgb;

  vec3 fw = normalize(uTarget - uCam);
  vec3 rt = normalize(cross(fw, vec3(0.0, 1.0, 0.0)));
  vec3 up = cross(rt, fw);

  vec3 keyDir = normalize(uSun);
  vec3 fillDir = normalize(-rt * 0.72 + up * 0.48 - fw * 0.35);

  float key = max((dot(n, keyDir) + 0.15) / 1.15, 0.0);
  float fill = max(dot(n, fillDir), 0.0) * 0.38;
  float hemi = (n.y * 0.5 + 0.5) * 0.38 + 0.18;

  vec3 hVec = normalize(keyDir + v);
  float spec = pow(max(dot(n, hVec), 0.0), 24.0) * 0.06;

  vec3 col = albedo * (key * uSunCol * max(uSunI * 0.50, 0.65) + fill * vec3(0.85, 0.90, 1.0) + hemi * max(uSky, 0.5) * vec3(0.92, 0.95, 1.0)) + vec3(spec) * uSunCol;

  float alpha = vCol.a * texCol.a;
  if (uSelected > 0) {
    float rim = pow(1.0 - max(dot(n, v), 0.0), 3.0);
    col += vec3(0.95, 0.62, 0.25) * rim * 0.45;
  }
  if (uRefTint > 0) {
    float fres = pow(1.0 - max(dot(n, v), 0.0), 2.0);
    col = mix(col * 0.55, vec3(0.28, 0.78, 0.98), 0.42 + 0.35 * fres);
    alpha = 0.48;
  }

  col *= exp2(uExposure);
  if (uToneMapper == 1) col = agx(col);
  else if (uToneMapper == 2) col = col / (1.0 + max(col, vec3(0.0)));
  else col = aces(col);

  o = vec4(linearToSrgb(col), alpha);
}
