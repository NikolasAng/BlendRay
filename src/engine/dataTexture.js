// Flattens scene graph (including CSG Groups) and packs 128+ entries into a 16x128 RGBA32F texture

import { MAX_SHAPES } from '../state/store.js';
import { rotM, m3Mul, m3Transpose, m3MulVec, vAdd, hexToLinear } from '../math/vec3.js';

export const DATA_TEX_WIDTH = 16;
export const OP_BEGIN_GROUP = 98;
export const OP_END_GROUP = 99;

export function estimateShapeBoundR(o) {
  const s = o.size;
  let r = Math.hypot(s[0], s[1], s[2]);
  if (o.type === 0) r = s[0];
  else if (o.type === 2) r = s[0] + s[1];
  else if (o.type === 3 || o.type === 6 || o.type === 8 || o.type === 9) r = Math.hypot(s[0], s[1]);
  else if (o.type === 4) r = s[0] + s[1];
  else if (o.type === 12) {
    const pts = [o.cp0 || [-0.5, 0, 0], o.cp1 || [0, 0.55, 0], o.cp2 || [0.5, 0, 0]];
    const cr = o.cr || [0.1, 0.14, 0.08];
    r = 0;
    for (let i = 0; i < 3; i++) {
      r = Math.max(r, Math.hypot(pts[i][0], pts[i][1], pts[i][2]) + (cr[i] || 0.1));
    }
  }
  r += (o.shell || 0) + (o.rnd || 0) + 0.12;
  // Disable tight early-out if non-local modifiers are active
  if (o.arrayMode > 0 || Math.abs(o.twist || 0) > 0.001 || Math.abs(o.bend || 0) > 0.001 || Math.abs(o.taper || 0) > 0.001) {
    return 1e5;
  }
  return r;
}

export function flattenScene(ops) {
  const byId = new Map();
  for (const o of ops) byId.set(o.id, o);

  const childrenOf = new Map();
  const roots = [];
  for (const o of ops) {
    if (o.parentId && byId.has(o.parentId) && byId.get(o.parentId).type === 11) {
      if (!childrenOf.has(o.parentId)) childrenOf.set(o.parentId, []);
      childrenOf.get(o.parentId).push(o);
    } else {
      roots.push(o);
    }
  }

  const out = [];
  const ID_MAT = [1, 0, 0, 0, 1, 0, 0, 0, 1];

  function visit(node, parentPos, parentRotMat, depth) {
    if (!node.vis || out.length >= MAX_SHAPES) return;

    const localR = rotM(node.rot);
    const invParentR = m3Transpose(parentRotMat);
    const worldPos = vAdd(parentPos, m3MulVec(invParentR, node.pos));
    const worldToLocalR = m3Mul(localR, parentRotMat);

    if (node.type === 11) {
      const kids = (childrenOf.get(node.id) || []).filter((c) => c.vis);
      if (!kids.length || depth >= 3) return;
      if (out.length + 2 > MAX_SHAPES) return;
      out.push({ kind: 'begin', node });
      for (const kid of kids) {
        visit(kid, worldPos, worldToLocalR, depth + 1);
      }
      if (out.length < MAX_SHAPES) {
        out.push({ kind: 'end', node });
      }
      return;
    }

    out.push({
      kind: 'shape',
      node,
      worldPos,
      R: worldToLocalR,
      origIndex: ops.indexOf(node),
    });
  }

  for (const r of roots) {
    visit(r, [0, 0, 0], ID_MAT, 0);
  }

  return out;
}

export function packSceneData(flat) {
  const buf = new Float32Array(DATA_TEX_WIDTH * MAX_SHAPES * 4);
  const count = Math.min(flat.length, MAX_SHAPES);

  for (let i = 0; i < count; i++) {
    const entry = flat[i];
    const base = i * DATA_TEX_WIDTH * 4;

    if (entry.kind === 'begin') {
      buf[base + 3] = OP_BEGIN_GROUP;
      continue;
    }

    if (entry.kind === 'end') {
      const o = entry.node;
      buf[base + 3] = OP_END_GROUP;
      buf[base + 8 + 3] = o.k || 0;
      buf[base + 12 + 0] = o.op || 0;
      continue;
    }

    const o = entry.node;
    const p = entry.worldPos;
    const R = entry.R;
    const alb = hexToLinear(o.col);
    const emi = hexToLinear(o.emissiveCol || o.col);
    const emPow = o.emission || 0;
    const mirrorMask =
      (o.mirror?.[0] ? 1 : 0) +
      (o.mirror?.[1] ? 2 : 0) +
      (o.mirror?.[2] ? 4 : 0);

    // Texel 0 (A): pos.xyz, type
    buf[base + 0] = p[0];
    buf[base + 1] = p[1];
    buf[base + 2] = p[2];
    buf[base + 3] = o.type;

    // Texel 1 (B): size.xyz, rnd
    buf[base + 4] = o.size[0];
    buf[base + 5] = o.size[1];
    buf[base + 6] = o.size[2];
    buf[base + 7] = o.rnd || 0;

    // Texel 2 (C): albedo.rgb, k
    buf[base + 8] = alb[0];
    buf[base + 9] = alb[1];
    buf[base + 10] = alb[2];
    buf[base + 11] = o.k || 0;

    // Texel 3 (D): op, imgSlot + texFlag*16, decMode, decTile
    const isImgOrText = o.type === 5 || o.type === 10;
    buf[base + 12] = o.op || 0;
    buf[base + 13] = (o.img || 0) + (isImgOrText && o.tex ? 16 : 0);
    buf[base + 14] = o.dm || 0;
    buf[base + 15] = o.dt || 1;

    // Texel 4 (E): decSlotPlus1, decAlpha, roughness, metallic
    buf[base + 16] = o.dec != null ? o.dec + 1 : 0;
    buf[base + 17] = o.da ?? 1;
    buf[base + 18] = Math.max(0.02, Math.min(1.0, o.roughness ?? 0.45));
    buf[base + 19] = Math.max(0.0, Math.min(1.0, o.metallic ?? 0.0));

    // Texel 5 (F): emissive.rgb * power, transmission
    buf[base + 20] = emi[0] * emPow;
    buf[base + 21] = emi[1] * emPow;
    buf[base + 22] = emi[2] * emPow;
    buf[base + 23] = Math.max(0.0, Math.min(1.0, o.transmission ?? 0.0));

    // Texel 6 (G): ior, mirrorMask, shell, twist
    buf[base + 24] = Math.max(1.0, Math.min(2.5, o.ior ?? 1.5));
    buf[base + 25] = mirrorMask;
    buf[base + 26] = o.shell || 0;
    buf[base + 27] = o.twist || 0;

    // Texel 7 (H): bend, arrayMode, arrayCount, arraySpacing
    buf[base + 28] = o.bend || 0;
    buf[base + 29] = o.arrayMode || 0;
    buf[base + 30] = Math.max(1, Math.min(12, Math.round(o.arrayCount || 3)));
    buf[base + 31] = o.arraySpacing ?? 1.0;

    // Texels 8, 9, 10: 3x3 rotation matrix + sss, clearcoat, taper in .w
    buf[base + 32] = R[0]; buf[base + 33] = R[1]; buf[base + 34] = R[2]; buf[base + 35] = Math.max(0, Math.min(1, o.sss || 0));
    buf[base + 36] = R[3]; buf[base + 37] = R[4]; buf[base + 38] = R[5]; buf[base + 39] = Math.max(0, Math.min(1, o.clearcoat || 0));
    buf[base + 40] = R[6]; buf[base + 41] = R[7]; buf[base + 42] = R[8]; buf[base + 43] = Math.max(-0.9, Math.min(0.9, o.taper || 0));

    // Texel 11 (M): origIndex, boundR
    buf[base + 44] = entry.origIndex;
    buf[base + 45] = estimateShapeBoundR(o);

    // Texels 12, 13, 14: Curve control points & radii
    const cp0 = o.cp0 || [-0.5, 0, 0];
    const cp1 = o.cp1 || [0, 0.55, 0];
    const cp2 = o.cp2 || [0.5, 0, 0];
    const cr = o.cr || [0.1, 0.14, 0.08];
    buf[base + 48] = cp0[0]; buf[base + 49] = cp0[1]; buf[base + 50] = cp0[2]; buf[base + 51] = Math.max(0.01, cr[0] || 0.1);
    buf[base + 52] = cp1[0]; buf[base + 53] = cp1[1]; buf[base + 54] = cp1[2]; buf[base + 55] = Math.max(0.01, cr[1] || 0.12);
    buf[base + 56] = cp2[0]; buf[base + 57] = cp2[1]; buf[base + 58] = cp2[2]; buf[base + 59] = Math.max(0.01, cr[2] || 0.08);
  }

  return { data: buf, count };
}
