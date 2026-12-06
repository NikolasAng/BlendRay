#version 460 core
uniform sampler2D uTex;
uniform sampler2D uAlbedoTex;
uniform sampler2D uNormalTex;
uniform int uDenoise;
uniform int uToneMapper;
uniform float uExposure;
uniform vec2 uRes;
out vec4 o;

vec3 aces(vec3 c) {
  return (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
}

// Troy Sobotka AgX Filmic Tone Mapping (sRGB linear -> display)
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

vec3 linearToSrgb(vec3 c) {
  c = clamp(c, 0.0, 1.0);
  vec3 sLo = c * 12.92;
  vec3 sHi = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
  return mix(sHi, sLo, lessThanEqual(c, vec3(0.0031308)));
}

void main() {
  vec2 uv = gl_FragCoord.xy / uRes;
  ivec2 maxPx = textureSize(uTex, 0) - 1;
  ivec2 px = clamp(ivec2(uv * vec2(maxPx + 1)), ivec2(0), maxPx);
  vec3 center = texelFetch(uTex, px, 0).rgb;
  vec3 c = center;

  if (uDenoise > 0) {
    vec3 aC = texelFetch(uAlbedoTex, px, 0).rgb;
    vec3 nC = normalize(texelFetch(uNormalTex, px, 0).rgb * 2.0 - 1.0 + vec3(1e-5));
    vec3 sum = vec3(0.0);
    float wSum = 0.0;
    for (int dy = -2; dy <= 2; dy++) {
      for (int dx = -2; dx <= 2; dx++) {
        ivec2 q = clamp(px + ivec2(dx, dy), ivec2(0), maxPx);
        vec3 s = texelFetch(uTex, q, 0).rgb;
        vec3 aQ = texelFetch(uAlbedoTex, q, 0).rgb;
        vec3 nQ = normalize(texelFetch(uNormalTex, q, 0).rgb * 2.0 - 1.0 + vec3(1e-5));
        float dist2 = float(dx * dx + dy * dy);
        vec3 diff = s - center;
        vec3 aDiff = aQ - aC;
        float wGeom = exp(-dist2 * 0.25);
        float wCol  = exp(-dot(diff, diff) * 10.0);
        float wAlb  = exp(-dot(aDiff, aDiff) * 28.0);
        float wNorm = pow(max(dot(nC, nQ), 0.0), 16.0);
        float w = wGeom * wCol * wAlb * wNorm;
        sum += s * w;
        wSum += w;
      }
    }
    c = (wSum > 1e-5) ? (sum / wSum) : center;
  }

  c *= exp2(uExposure);
  if (uToneMapper == 1) {
    c = agx(c);
  } else if (uToneMapper == 2) {
    c = c / (1.0 + max(c, vec3(0.0)));
  } else {
    c = aces(c);
  }
  o = vec4(linearToSrgb(c), 1.0);
}
