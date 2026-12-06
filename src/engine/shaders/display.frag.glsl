#version 300 es
precision highp float;

uniform sampler2D uT;
uniform int uDenoise;
uniform vec2 uRes;

out vec4 o;

vec3 aces(vec3 c) {
  return (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
}

void main() {
  ivec2 px = ivec2(gl_FragCoord.xy);
  vec3 center = texelFetch(uT, px, 0).rgb;

  vec3 c = center;
  if (uDenoise > 0) {
    // Lightweight 5x5 edge-aware bilateral filter
    vec3 sum = vec3(0.0);
    float wSum = 0.0;
    ivec2 maxPx = ivec2(uRes) - 1;
    for (int dy = -2; dy <= 2; dy++) {
      for (int dx = -2; dx <= 2; dx++) {
        ivec2 q = clamp(px + ivec2(dx, dy), ivec2(0), maxPx);
        vec3 s = texelFetch(uT, q, 0).rgb;
        float dist2 = float(dx * dx + dy * dy);
        vec3 diff = s - center;
        float colDist2 = dot(diff, diff);
        float w = exp(-dist2 * 0.28) * exp(-colDist2 * 14.0);
        sum += s * w;
        wSum += w;
      }
    }
    c = sum / max(wSum, 1e-5);
  }

  c = aces(c);
  o = vec4(pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
}
