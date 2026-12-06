#version 460 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNorm;
layout(location = 2) in vec2 aUv;
layout(location = 3) in vec4 aCol;

uniform mat3 uRot;
uniform vec3 uPos;
uniform vec3 uScale;
uniform vec3 uCam;
uniform vec3 uTarget;
uniform vec2 uRes;
uniform float uPanelOffX;
uniform float uFocal;
uniform float uOrthoScale;
uniform int uOrtho;

out vec3 vWorldPos;
out vec3 vNorm;
out vec2 vUv;
out vec4 vCol;

void main() {
  vec3 worldPos = uPos + uRot * (aPos * uScale);
  vWorldPos = worldPos;
  vec3 invS = 1.0 / max(abs(uScale), vec3(1e-4));
  vNorm = normalize(uRot * (aNorm * invS));
  vUv = aUv;
  vCol = aCol;

  vec3 fw = normalize(uTarget - uCam);
  vec3 rt = normalize(cross(fw, vec3(0.0, 1.0, 0.0)));
  vec3 u  = cross(rt, fw);
  vec3 v  = worldPos - uCam;

  float z = dot(v, fw);
  float aspect = uRes.y / max(uRes.x, 1.0);
  float offNdc = 2.0 * uPanelOffX / max(uRes.x, 1.0);
  const float zNear = 0.05;
  const float zFar  = 200.0;

  if (uOrtho > 0) {
    float nx = offNdc + 2.0 * (dot(v, rt) / max(uOrthoScale, 1e-4)) * aspect;
    float ny = 2.0 * (dot(v, u) / max(uOrthoScale, 1e-4));
    float nz = 2.0 * ((z - zNear) / (zFar - zNear)) - 1.0;
    gl_Position = vec4(nx, ny, nz, 1.0);
  } else {
    float cx = offNdc * z + 2.0 * uFocal * dot(v, rt) * aspect;
    float cy = 2.0 * uFocal * dot(v, u);
    float cz = z * ((zFar + zNear) / (zFar - zNear)) - (2.0 * zNear * zFar) / (zFar - zNear);
    gl_Position = vec4(cx, cy, cz, z);
  }
}
