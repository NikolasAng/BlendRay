#version 460 core
uniform sampler2D uTex;
uniform int uDenoise;
uniform vec2 uRes;
out vec4 o;

vec3 aces(vec3 c) {
  return (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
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
    vec3 sum = vec3(0.0);
    float wSum = 0.0;
    for (int dy = -2; dy <= 2; dy++) {
      for (int dx = -2; dx <= 2; dx++) {
        ivec2 q = clamp(px + ivec2(dx, dy), ivec2(0), maxPx);
        vec3 s = texelFetch(uTex, q, 0).rgb;
        float dist2 = float(dx * dx + dy * dy);
        vec3 diff = s - center;
        float w = exp(-dist2 * 0.28) * exp(-dot(diff, diff) * 14.0);
        sum += s * w;
        wSum += w;
      }
    }
    c = sum / max(wSum, 1e-5);
  }

  c = aces(c);
  o = vec4(linearToSrgb(c), 1.0);
}
