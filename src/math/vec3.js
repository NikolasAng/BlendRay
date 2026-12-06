// 3D vector & 3x3 matrix math helpers

export const W3 = [
  [1, 0, 0],
  [0, 1, 0],
  [0, 0, 1],
];

export const vSub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
export const vAdd = (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]];
export const vMul = (a, s) => [a[0] * s, a[1] * s, a[2] * s];
export const vDot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
export const vCross = (a, b) => [
  a[1] * b[2] - a[2] * b[1],
  a[2] * b[0] - a[0] * b[2],
  a[0] * b[1] - a[1] * b[0],
];
export const vLen = (a) => Math.hypot(a[0], a[1], a[2]);
export const vNorm = (a) => {
  const l = vLen(a) || 1;
  return [a[0] / l, a[1] / l, a[2] / l];
};

export function m3Mul(A, B) {
  const R = new Array(9);
  for (let i = 0; i < 3; i++) {
    for (let j = 0; j < 3; j++) {
      R[i * 3 + j] =
        A[i * 3] * B[j] +
        A[i * 3 + 1] * B[3 + j] +
        A[i * 3 + 2] * B[6 + j];
    }
  }
  return R;
}

export function m3MulVec(M, v) {
  // Column-major convention matching GLSL mat3(R) * v
  return [
    M[0] * v[0] + M[3] * v[1] + M[6] * v[2],
    M[1] * v[0] + M[4] * v[1] + M[7] * v[2],
    M[2] * v[0] + M[5] * v[1] + M[8] * v[2],
  ];
}

export function m3Transpose(M) {
  return [M[0], M[3], M[6], M[1], M[4], M[7], M[2], M[5], M[8]];
}

export function rotM(r) {
  const a = (r[0] * Math.PI) / 180;
  const b = (r[1] * Math.PI) / 180;
  const c = (r[2] * Math.PI) / 180;
  const ca = Math.cos(a), sa = Math.sin(a);
  const cb = Math.cos(b), sb = Math.sin(b);
  const cc = Math.cos(c), sc = Math.sin(c);
  const X = [1, 0, 0, 0, ca, -sa, 0, sa, ca];
  const Y = [cb, 0, sb, 0, 1, 0, -sb, 0, cb];
  const Z = [cc, -sc, 0, sc, cc, 0, 0, 0, 1];
  return m3Mul(Z, m3Mul(Y, X));
}

export function axRot(axisIdx, th) {
  const [x, y, z] = W3[axisIdx];
  const c = Math.cos(th), s = Math.sin(th), t = 1 - c;
  return [
    t * x * x + c, t * x * y - s * z, t * x * z + s * y,
    t * x * y + s * z, t * y * y + c, t * y * z - s * x,
    t * x * z - s * y, t * y * z + s * x, t * z * z + c,
  ];
}

export function matToEuler(R) {
  const D = 180 / Math.PI;
  const b = Math.asin(Math.max(-1, Math.min(1, -R[6])));
  if (Math.abs(R[6]) < 0.9999) {
    return [
      Math.atan2(R[7], R[8]) * D,
      b * D,
      Math.atan2(R[3], R[0]) * D,
    ];
  }
  return [Math.atan2(-R[5], R[4]) * D, b * D, 0];
}

export function hexToLinear(hex) {
  if (!hex || hex.length < 7) return [0.8, 0.8, 0.8];
  return [
    Math.pow(parseInt(hex.slice(1, 3), 16) / 255, 2.2),
    Math.pow(parseInt(hex.slice(3, 5), 16) / 255, 2.2),
    Math.pow(parseInt(hex.slice(5, 7), 16) / 255, 2.2),
  ];
}

export function hexToSrgb(hex) {
  if (!hex || hex.length < 7) return [0.8, 0.8, 0.8];
  return [
    parseInt(hex.slice(1, 3), 16) / 255,
    parseInt(hex.slice(3, 5), 16) / 255,
    parseInt(hex.slice(5, 7), 16) / 255,
  ];
}

export const clamp = (x, lo = 0, hi = 1) => Math.max(lo, Math.min(hi, x));
