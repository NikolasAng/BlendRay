// Camera vectors, ray generation, 3D-to-screen projection, panning, focus, and view presets

import { vAdd, vSub, vMul, vDot, vCross, vNorm } from '../math/vec3.js';

export function fovToFocal(fovDeg) {
  const rad = ((fovDeg || 38) * Math.PI) / 180;
  return 0.5 / Math.tan(rad * 0.5);
}

export function getCameraVectors(cam) {
  const cp = Math.cos(cam.pitch);
  const tgt = cam.target || [0, 0, 0];
  const offset = [
    cam.dist * cp * Math.sin(cam.yaw),
    cam.dist * Math.sin(cam.pitch),
    cam.dist * cp * Math.cos(cam.yaw),
  ];
  const P = vAdd(tgt, offset);
  const fw = vNorm(vSub(tgt, P));
  const rt = vNorm([-fw[2], 0, fw[0]]);
  const u = vCross(rt, fw);
  return { P, tgt, fw, rt, u };
}

export function rayAtPixel(clientX, clientY, rect, W, H, offX, cam, fovDeg, ortho = false) {
  const C = getCameraVectors(cam);
  const ux = (((clientX - rect.left) * W) / rect.width - 0.5 * W - offX) / H;
  const uy = (H - ((clientY - rect.top) * H) / rect.height - 0.5 * H) / H;
  if (ortho) {
    const sc = cam.dist * 0.65;
    const ro = vAdd(C.P, vAdd(vMul(C.rt, ux * sc), vMul(C.u, uy * sc)));
    return { ro, fw: C.fw, rd: C.fw };
  }
  const focal = fovToFocal(fovDeg);
  const rd = vNorm(vAdd(vAdd(vMul(C.fw, focal), vMul(C.rt, ux)), vMul(C.u, uy)));
  return { ro: C.P, fw: C.fw, rd };
}

export function projectPoint(p, rect, W, H, offX, cam, fovDeg, ortho = false) {
  const C = getCameraVectors(cam);
  const v = vSub(p, C.P);
  const z = vDot(v, C.fw);
  if (ortho) {
    const sc = cam.dist * 0.65;
    const fx = 0.5 * W + offX + (vDot(v, C.rt) / sc) * H;
    const fy = 0.5 * H + (vDot(v, C.u) / sc) * H;
    return [(fx * rect.width) / W, ((H - fy) * rect.height) / H];
  }
  if (z < 0.05) return null;
  const focal = fovToFocal(fovDeg);
  const fx = 0.5 * W + offX + (focal * vDot(v, C.rt) * H) / z;
  const fy = 0.5 * H + (focal * vDot(v, C.u) * H) / z;
  return [(fx * rect.width) / W, ((H - fy) * rect.height) / H];
}

export function panCamera(cam, dx, dy) {
  const C = getCameraVectors(cam);
  const speed = cam.dist * 0.0018;
  const move = vAdd(vMul(C.rt, -dx * speed), vMul(C.u, dy * speed));
  cam.target = vAdd(cam.target || [0, 0, 0], move);
}

export function focusOnShape(cam, shape) {
  if (!shape) return;
  cam.target = [...shape.pos];
  const maxS = Math.max(shape.size[0], shape.size[1], shape.size[2], 0.35);
  cam.dist = Math.max(1.8, Math.min(12, maxS * 4.2));
}

export function setCameraPreset(cam, preset) {
  if (preset === 'front') {
    cam.yaw = 0;
    cam.pitch = 0.02;
  } else if (preset === 'side') {
    cam.yaw = Math.PI * 0.5;
    cam.pitch = 0.02;
  } else if (preset === 'top') {
    cam.yaw = 0;
    cam.pitch = 1.48;
  } else if (preset === 'iso') {
    cam.yaw = 0.78;
    cam.pitch = 0.34;
    cam.dist = 5.2;
    cam.target = [0, 0, 0];
  }
}
