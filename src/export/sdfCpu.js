// Shared CPU SDF evaluator (matches GPU shader: CSG groups, all 11 shapes, modifiers, decals, analytical bounds)

import { flattenScene } from '../engine/dataTexture.js';
import { hexToSrgb, clamp } from '../math/vec3.js';

const NI = 256;
const NC = 512;
const TAU = Math.PI * 2;

function imgAt(F, u, v) {
  u = Math.max(0, Math.min(NI - 1.001, u * NI - 0.5));
  v = Math.max(0, Math.min(NI - 1.001, v * NI - 0.5));
  const i = u | 0;
  const j = v | 0;
  const a = u - i;
  const b = v - j;
  return (
    (F[j * NI + i] * (1 - a) + F[j * NI + i + 1] * a) * (1 - b) +
    (F[(j + 1) * NI + i] * (1 - a) + F[(j + 1) * NI + i + 1] * a) * b
  );
}

function sampleRgbaRepeat(buf, u, v) {
  const uu = ((u % 1) + 1) % 1;
  const vv = ((v % 1) + 1) % 1;
  const i = Math.min(NC - 1, Math.floor(uu * NC));
  const j = Math.min(NC - 1, Math.floor(vv * NC));
  const idx = (j * NC + i) * 4;
  return [buf[idx] / 255, buf[idx + 1] / 255, buf[idx + 2] / 255, buf[idx + 3] / 255];
}

function sampleRgbaClamp(buf, u, v) {
  const i = Math.min(NC - 1, Math.max(0, Math.floor(clamp(u, 0, 1) * NC)));
  const j = Math.min(NC - 1, Math.max(0, Math.floor(clamp(v, 0, 1) * NC)));
  const idx = (j * NC + i) * 4;
  return [buf[idx] / 255, buf[idx + 1] / 255, buf[idx + 2] / 255, buf[idx + 3] / 255];
}

function sdConeCpu(qx, qy, qz, r, h) {
  const q0 = Math.hypot(qx, qz);
  const q1 = qy + h;
  const k1x = 0, k1y = 2 * h;
  const k2x = -r, k2y = 2 * h;
  const cax = q0 - Math.min(q0, q1 < h ? r : 0);
  const cay = Math.abs(q1 - h) - h;
  const dotK2 = Math.max(k2x * k2x + k2y * k2y, 1e-5);
  const t = clamp(((k1x - q0) * k2x + (k1y - q1) * k2y) / dotK2, 0, 1);
  const cbx = q0 - k1x + k2x * t;
  const cby = q1 - k1y + k2y * t;
  const s = cbx < 0 && cay < 0 ? -1 : 1;
  return s * Math.sqrt(Math.min(cax * cax + cay * cay, cbx * cbx + cby * cby));
}

function sdEllipsoidCpu(qx, qy, qz, sx, sy, sz) {
  const rx = Math.max(sx, 0.005);
  const ry = Math.max(sy, 0.005);
  const rz = Math.max(sz, 0.005);
  const k0 = Math.hypot(qx / rx, qy / ry, qz / rz);
  if (k0 < 1e-5) return -Math.min(rx, ry, rz);
  const k1 = Math.hypot(qx / (rx * rx), qy / (ry * ry), qz / (rz * rz));
  return (k0 * (k0 - 1)) / Math.max(k1, 1e-5);
}

function sdHexPrismCpu(qx, qy, qz, hx, hy) {
  const kx = -0.8660254, ky = 0.5, kz = 0.57735;
  let px = Math.abs(qx), py = Math.abs(qy), pz = Math.abs(qz);
  const dot = 2 * Math.min(kx * px + ky * pz, 0);
  px -= dot * kx;
  pz -= dot * ky;
  const cx = clamp(px, -kz * hx, kz * hx);
  const dx = Math.hypot(px - cx, pz - hx) * Math.sign(pz - hx);
  const dy = py - hy;
  return Math.min(Math.max(dx, dy), 0) + Math.hypot(Math.max(dx, 0), Math.max(dy, 0));
}

function sdPyramidCpu(qx, qy, qz, b, h) {
  const sc = Math.max(b, 0.01);
  let px = Math.abs(qx / sc);
  const py = qy / sc + Math.max(h / sc, 0.05) * 0.5;
  let pz = Math.abs(qz / sc);
  const hh = Math.max(h / sc, 0.05);
  const m2 = hh * hh + 0.25;
  if (pz > px) { const tmp = px; px = pz; pz = tmp; }
  px -= 0.5; pz -= 0.5;
  const ux = pz;
  const uy = hh * py - 0.5 * px;
  const uz = hh * px + 0.5 * py;
  const s = Math.max(-ux, 0);
  const t = clamp((uy - 0.5 * pz) / (m2 + 0.25), 0, 1);
  const a = m2 * (ux + s) * (ux + s) + uy * uy;
  const b2 = m2 * (ux + 0.5 * t) * (ux + 0.5 * t) + (uy - m2 * t) * (uy - m2 * t);
  const d2 = Math.min(uy, -ux * m2 - uy * 0.5) > 0 ? 0 : Math.min(a, b2);
  return Math.sqrt((d2 + uz * uz) / m2) * Math.sign(Math.max(uz, -py)) * sc;
}

function sdCurveCpu(qx, qy, qz, p0, p1, p2, cr) {
  let d = 1e5;
  let ax = p0[0], ay = p0[1], az = p0[2], ra = cr[0] || 0.1;
  for (let i = 1; i <= 8; i++) {
    const t = i / 8;
    const mt = 1 - t;
    const bx = mt * mt * p0[0] + 2 * mt * t * p1[0] + t * t * p2[0];
    const by = mt * mt * p0[1] + 2 * mt * t * p1[1] + t * t * p2[1];
    const bz = mt * mt * p0[2] + 2 * mt * t * p1[2] + t * t * p2[2];
    const rb = mt * mt * (cr[0] || 0.1) + 2 * mt * t * (cr[1] || 0.12) + t * t * (cr[2] || 0.08);
    const pax = qx - ax, pay = qy - ay, paz = qz - az;
    const bax = bx - ax, bay = by - ay, baz = bz - az;
    const h = clamp((pax * bax + pay * bay + paz * baz) / Math.max(bax * bax + bay * bay + baz * baz, 1e-6), 0, 1);
    const segD = Math.hypot(pax - bax * h, pay - bay * h, paz - baz * h) - (ra * (1 - h) + rb * h);
    if (segD < d) d = segD;
    ax = bx; ay = by; az = bz; ra = rb;
  }
  return d;
}

function combState(a, b, k, op) {
  if (op === 3) {
    // Paint CSG: keeps geometry a.d untouched
    const kk = Math.max(k, 0.005);
    let h = clamp(1 - Math.max(b.d, 0) / kk, 0, 1);
    h = h * h * (3 - 2 * h);
    return {
      d: a.d,
      r: a.r * (1 - h) + b.r * h,
      g: a.g * (1 - h) + b.g * h,
      b: a.b * (1 - h) + b.b * h,
    };
  }
  if (op === 0) {
    if (k <= 0) return a.d < b.d ? a : b;
    const h = clamp(0.5 + (0.5 * (b.d - a.d)) / k, 0, 1);
    const d = b.d * (1 - h) + a.d * h - k * h * (1 - h);
    return {
      d,
      r: b.r * (1 - h) + a.r * h,
      g: b.g * (1 - h) + a.g * h,
      b: b.b * (1 - h) + a.b * h,
    };
  }
  if (op === 1) {
    if (k <= 0) return -b.d > a.d ? { d: -b.d, r: b.r, g: b.g, b: b.b } : a;
    const h = clamp(0.5 - (0.5 * (a.d + b.d)) / k, 0, 1);
    const d = a.d * (1 - h) - b.d * h + k * h * (1 - h);
    return {
      d,
      r: a.r * (1 - h) + b.r * h,
      g: a.g * (1 - h) + b.g * h,
      b: a.b * (1 - h) + b.b * h,
    };
  }
  if (k <= 0) return a.d > b.d ? a : b;
  const h = clamp(0.5 - (0.5 * (b.d - a.d)) / k, 0, 1);
  const d = b.d * (1 - h) + a.d * h + k * h * (1 - h);
  return {
    d,
    r: b.r * (1 - h) + a.r * h,
    g: b.g * (1 - h) + a.g * h,
    b: b.b * (1 - h) + a.b * h,
  };
}

export function createCpuEvaluator(ops, imgData = [], colData = [], decData = []) {
  const flat = flattenScene(ops);
  const items = flat.map((entry) => {
    if (entry.kind !== 'shape') return entry;
    return {
      ...entry,
      rgb: hexToSrgb(entry.node.col),
    };
  });

  const evalFn = (x, y, z, wantInfo = false) => {
    let cur = { d: 1e5, r: 0.8, g: 0.8, b: 0.8 };
    const stk = [];
    let bestDist = 1e9;
    let bestPick = -1;

    for (let idx = 0; idx < items.length; idx++) {
      const it = items[idx];
      if (it.kind === 'begin') {
        stk.push(cur);
        cur = { d: 1e5, r: 0.8, g: 0.8, b: 0.8 };
        continue;
      }
      if (it.kind === 'end') {
        const prev = stk.pop() || { d: 1e5, r: 0.8, g: 0.8, b: 0.8 };
        cur = combState(prev, cur, it.node.k || 0, it.node.op || 0);
        continue;
      }

      const o = it.node;
      const R = it.R;
      const s = o.size;
      let px = x, py = y, pz = z;

      if (o.mirror?.[0]) px = Math.abs(px);
      if (o.mirror?.[1]) py = Math.abs(py);
      if (o.mirror?.[2]) pz = Math.abs(pz);

      if (o.arrayMode === 2 && o.arrayCount > 1) {
        const an = TAU / o.arrayCount;
        const a = Math.atan2(pz, px);
        const id = Math.floor(a / an + 0.5);
        const ca = Math.cos(id * an), sa = Math.sin(id * an);
        const nx = ca * px + sa * pz;
        const nz = -sa * px + ca * pz;
        px = nx; pz = nz;
      }

      const dx = px - it.worldPos[0];
      const dy = py - it.worldPos[1];
      const dz = pz - it.worldPos[2];
      let qx = R[0] * dx + R[3] * dy + R[6] * dz;
      let qy = R[1] * dx + R[4] * dy + R[7] * dz;
      let qz = R[2] * dx + R[5] * dy + R[8] * dz;

      if (o.arrayMode === 1 && o.arrayCount > 1) {
        const spc = Math.max(o.arraySpacing || 1, 0.05);
        const halfN = (o.arrayCount - 1) * 0.5;
        const id = clamp(Math.round(qx / spc + halfN) - halfN, -halfN, halfN);
        qx -= id * spc;
      }

      let taperScale = 1;
      if (Math.abs(o.taper || 0) > 0.001) {
        const sT = clamp(1 + o.taper * qy, 0.2, 3.0);
        qx /= sT; qz /= sT;
        taperScale = Math.min(sT, 1);
      }

      if (Math.abs(o.twist || 0) > 0.001) {
        const ang = o.twist * qy;
        const cs = Math.cos(ang), sn = Math.sin(ang);
        const nx = cs * qx - sn * qz;
        const nz = sn * qx + cs * qz;
        qx = nx; qz = nz;
      }

      if (Math.abs(o.bend || 0) > 0.001) {
        const ang = o.bend * qx;
        const cs = Math.cos(ang), sn = Math.sin(ang);
        const nx = cs * qx - sn * qy;
        const ny = sn * qx + cs * qy;
        qx = nx; qy = ny;
      }

      const q0x = qx, q0y = qy, q0z = qz;
      let e = 1e5;
      let cr = it.rgb[0], cg = it.rgb[1], cb = it.rgb[2];

      if (o.type === 0) {
        e = Math.hypot(qx, qy, qz) - s[0];
      } else if (o.type === 1) {
        const q = o.rnd || 0;
        const wx = Math.abs(qx) - (s[0] - q);
        const wy = Math.abs(qy) - (s[1] - q);
        const wz = Math.abs(qz) - (s[2] - q);
        e = Math.hypot(Math.max(wx, 0), Math.max(wy, 0), Math.max(wz, 0)) +
            Math.min(Math.max(wx, wy, wz), 0) - q;
      } else if (o.type === 2) {
        e = Math.hypot(Math.hypot(qx, qz) - s[0], qy) - s[1];
      } else if (o.type === 3) {
        const a = Math.hypot(qx, qz) - s[0];
        const q = Math.abs(qy) - s[1];
        e = Math.min(Math.max(a, q), 0) + Math.hypot(Math.max(a, 0), Math.max(q, 0));
      } else if (o.type === 4) {
        const cy = qy - clamp(qy, -s[1], s[1]);
        e = Math.hypot(qx, cy, qz) - s[0];
      } else if (o.type === 5 || o.type === 10) {
        const F = imgData[o.img];
        const u = qx / (2 * s[0]) + 0.5;
        const v = qy / (2 * s[1]) + 0.5;
        const dd = (F ? imgAt(F, u, v) * 2 * Math.min(s[0], s[1]) : 1) +
                   Math.hypot(Math.max(Math.abs(qx) - s[0], 0), Math.max(Math.abs(qy) - s[1], 0));
        const q = o.rnd || 0;
        const w1 = dd + q;
        const w2 = Math.abs(qz) - s[2] + q;
        e = Math.min(Math.max(w1, w2), 0) + Math.hypot(Math.max(w1, 0), Math.max(w2, 0)) - q;
        if (wantInfo && o.tex && colData[o.img]) {
          const tc = sampleRgbaClamp(colData[o.img], u, v);
          cr *= tc[0]; cg *= tc[1]; cb *= tc[2];
        }
      } else if (o.type === 6) {
        const q = o.rnd || 0;
        e = sdConeCpu(qx, qy, qz, Math.max(s[0] - q, 0.01), Math.max(s[1] - q, 0.01)) - q;
      } else if (o.type === 7) {
        e = sdEllipsoidCpu(qx, qy, qz, s[0], s[1], s[2]);
      } else if (o.type === 8) {
        const q = o.rnd || 0;
        e = sdHexPrismCpu(qx, qy, qz, Math.max(s[0] - q, 0.01), Math.max(s[1] - q, 0.01)) - q;
      } else if (o.type === 9) {
        e = sdPyramidCpu(qx, qy, qz, s[0], s[1]);
      } else if (o.type === 12) {
        e = sdCurveCpu(qx, qy, qz, o.cp0 || [-0.5, 0, 0], o.cp1 || [0, 0.55, 0], o.cp2 || [0.5, 0, 0], o.cr || [0.1, 0.14, 0.08]);
      }

      e *= taperScale;

      if ((o.shell || 0) > 0.001) {
        e = Math.abs(e) - o.shell;
      }

      // Decal baking on CPU when wantInfo is requested
      if (wantInfo && o.dec != null && decData[o.dec]) {
        const buf = decData[o.dec];
        const tl = o.dt || 1;
        const da = o.da ?? 1;
        let ex, ey, ez;
        if (o.type === 0) { ex = ey = ez = s[0]; }
        else if (o.type === 2) { ex = ey = s[0] + s[1]; ez = s[1]; }
        else if (o.type === 3 || o.type === 6 || o.type === 8 || o.type === 9) { ex = s[0]; ey = s[1]; ez = s[0]; }
        else if (o.type === 4) { ex = s[0]; ey = s[1] + s[0]; ez = s[0]; }
        else { ex = s[0]; ey = s[1]; ez = s[2]; }
        ex = Math.max(ex, 0.01); ey = Math.max(ey, 0.01); ez = Math.max(ez, 0.01);

        let tx;
        const dm = o.dm || 0;
        if (dm === 0) {
          tx = sampleRgbaRepeat(buf, (q0x / (2 * ex)) * tl + 0.5, (q0y / (2 * ey)) * tl + 0.5);
        } else if (dm === 1) {
          const ql = Math.hypot(q0x, q0y, q0z) + 1e-5;
          const ax = o.type === 1 || o.type === 5 ? Math.abs(q0x / ex) : Math.abs(q0x / ql);
          const ay = o.type === 1 || o.type === 5 ? Math.abs(q0y / ey) : Math.abs(q0y / ql);
          const az = o.type === 1 || o.type === 5 ? Math.abs(q0z / ez) : Math.abs(q0z / ql);
          const wx = Math.pow(ax, 8), wy = Math.pow(ay, 8), wz = Math.pow(az, 8);
          const ws = wx + wy + wz || 1;
          const txy = sampleRgbaRepeat(buf, (q0x / (2 * ex)) * tl + 0.5, (q0y / (2 * ey)) * tl + 0.5);
          const tzy = sampleRgbaRepeat(buf, (q0z / (2 * ez)) * tl + 0.5, (q0y / (2 * ey)) * tl + 0.5);
          const txz = sampleRgbaRepeat(buf, (q0x / (2 * ex)) * tl + 0.5, (q0z / (2 * ez)) * tl + 0.5);
          tx = [0, 1, 2, 3].map((k) => (wz * txy[k] + wx * tzy[k] + wy * txz[k]) / ws);
        } else if (dm === 2) {
          tx = sampleRgbaRepeat(buf, (Math.atan2(q0x, q0z) / TAU) * tl + 0.5, (q0y / (2 * ey)) * tl + 0.5);
        } else {
          const ql = Math.hypot(q0x, q0y, q0z) + 1e-5;
          tx = sampleRgbaRepeat(buf, (Math.atan2(q0x, q0z) / TAU) * tl + 0.5, (Math.asin(clamp(q0y / ql, -1, 1)) / Math.PI) * tl + 0.5);
        }
        const aBlend = tx[3] * da;
        cr = cr * (1 - aBlend) + tx[0] * aBlend;
        cg = cg * (1 - aBlend) + tx[1] * aBlend;
        cb = cb * (1 - aBlend) + tx[2] * aBlend;
      }

      if (wantInfo && Math.abs(e) < bestDist) {
        bestDist = Math.abs(e);
        bestPick = it.origIndex;
      }

      cur = combState(cur, { d: e, r: cr, g: cg, b: cb }, o.k || 0, o.op || 0);
    }

    if (wantInfo) {
      evalFn.col = [cur.r, cur.g, cur.b];
      evalFn.pick = bestPick;
    }
    return cur.d;
  };

  evalFn.flat = flat;
  evalFn.count = items.filter((i) => i.kind === 'shape').length;
  return evalFn;
}

/**
 * Compute conservative analytical bounding box for all unioned shapes (handles mirrors & arrays).
 */
export function computeAnalyticalBounds(flat) {
  const lo = [Infinity, Infinity, Infinity];
  const hi = [-Infinity, -Infinity, -Infinity];
  let any = false;

  for (const it of flat) {
    if (it.kind !== 'shape') continue;
    const o = it.node;
    if (o.op === 1 || o.op === 3) continue; // subtractions & paint don't expand bounds
    any = true;
    const s = o.size;
    let rad = Math.hypot(s[0], s[1], s[2]) + (o.shell || 0) + (o.k || 0) + 0.15;
    if (o.type === 2) rad = s[0] + s[1] + (o.shell || 0) + 0.15;
    if (o.type === 4) rad = s[0] + s[1] + (o.shell || 0) + 0.15;
    if (o.type === 12) {
      const pts = [o.cp0 || [-0.5, 0, 0], o.cp1 || [0, 0.55, 0], o.cp2 || [0.5, 0, 0]];
      const cr = o.cr || [0.1, 0.14, 0.08];
      rad = 0.2;
      for (let i = 0; i < 3; i++) rad = Math.max(rad, Math.hypot(pts[i][0], pts[i][1], pts[i][2]) + (cr[i] || 0.1) + 0.15);
    }
    if (o.arrayMode === 1 && o.arrayCount > 1) {
      rad += ((o.arrayCount - 1) * 0.5) * Math.max(o.arraySpacing || 1, 0.05);
    }
    const p = it.worldPos;
    const expand = (cx, cy, cz) => {
      lo[0] = Math.min(lo[0], cx - rad); hi[0] = Math.max(hi[0], cx + rad);
      lo[1] = Math.min(lo[1], cy - rad); hi[1] = Math.max(hi[1], cy + rad);
      lo[2] = Math.min(lo[2], cz - rad); hi[2] = Math.max(hi[2], cz + rad);
    };

    if (o.arrayMode === 2 && o.arrayCount > 1) {
      const rOrbit = Math.hypot(p[0], p[2]) + rad;
      lo[0] = Math.min(lo[0], -rOrbit); hi[0] = Math.max(hi[0], rOrbit);
      lo[1] = Math.min(lo[1], p[1] - rad); hi[1] = Math.max(hi[1], p[1] + rad);
      lo[2] = Math.min(lo[2], -rOrbit); hi[2] = Math.max(hi[2], rOrbit);
    } else {
      const sx = o.mirror?.[0] ? [-1, 1] : [1];
      const sy = o.mirror?.[1] ? [-1, 1] : [1];
      const sz = o.mirror?.[2] ? [-1, 1] : [1];
      for (const mx of sx) for (const my of sy) for (const mz of sz) {
        expand(p[0] * mx, p[1] * my, p[2] * mz);
      }
    }
  }

  if (!any) return null;
  return { lo, hi };
}

/**
 * Raymarch CPU SDF to find hit shape index & 3D world point
 */
export function pickRayCpu(ops, textures, ro, rd) {
  const f = createCpuEvaluator(ops, textures.IMG, textures.COL, textures.DEC);
  if (!f.count) return { hitIndex: -1, point: null };
  let t = 0;
  for (let i = 0; i < 180 && t < 45; i++) {
    const px = ro[0] + rd[0] * t;
    const py = ro[1] + rd[1] * t;
    const pz = ro[2] + rd[2] * t;
    const d = f(px, py, pz, true);
    if (d < 0.0008 * t + 0.001) {
      return { hitIndex: f.pick, point: [px, py, pz], t };
    }
    t += Math.max(d * 0.85, 0.002);
  }
  return { hitIndex: -1, point: null };
}
