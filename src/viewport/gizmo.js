// SVG 3D transform gizmo (Move / Scale / Rotate) with Shift snapping & history batching

import { USED_AXES } from '../state/store.js';
import { W3, vSub, vAdd, vMul, vDot, rotM, axRot, m3Mul, m3MulVec, m3Transpose, matToEuler } from '../math/vec3.js';
import { rayAtPixel, projectPoint } from '../engine/camera.js';

const NS = 'http://www.w3.org/2000/svg';
const AXC = ['#ff5f5f', '#4fd175', '#5a94ff'];

function axisT(P0, u, ro, rd) {
  const w = vSub(P0, ro);
  const b = vDot(u, rd);
  const d = vDot(u, w);
  const e = vDot(rd, w);
  const den = 1 - b * b;
  return den < 1e-4 ? null : (b * e - d) / den;
}

function rayPlane(ro, rd, P, n) {
  const den = vDot(rd, n);
  if (Math.abs(den) < 1e-4) return null;
  const t = vDot(vSub(P, ro), n) / den;
  return t < 0 ? null : vAdd(ro, vMul(rd, t));
}

function planeAng(h, P, a) {
  const u = (a + 1) % 3;
  const v = (a + 2) % 3;
  return Math.atan2(h[v] - P[v], h[u] - P[u]);
}

function snapVal(val, step) {
  if (!step || step <= 0) return val;
  return Math.round(val / step) * step;
}

export class GizmoController {
  constructor(svgEl, canvasEl, store, history, renderer, getOffX) {
    this.svg = svgEl;
    this.cv = canvasEl;
    this.store = store;
    this.history = history;
    this.renderer = renderer;
    this.getOffX = getOffX;
    this.drag = null;

    const mk = (tag, attrs) => {
      const el = document.createElementNS(NS, tag);
      for (const k in attrs) el.setAttribute(k, attrs[k]);
      this.svg.append(el);
      return el;
    };

    this.GZ = { rr: [], ml: [], mt: [], sl: [], sr: [] };
    for (let a = 0; a < 3; a++) {
      const c = AXC[a];
      const n = 'xyz'[a];
      this.GZ.rr.push(mk('polyline', { fill: 'none', stroke: c, 'stroke-width': 5, 'stroke-opacity': 0.9, 'data-h': 'r' + n }));
      this.GZ.ml.push(mk('line', { stroke: c, 'stroke-width': 3.5, 'data-h': 'm' + n }));
      this.GZ.mt.push(mk('circle', { r: 7.5, fill: c, stroke: '#fff', 'stroke-width': 1.5, 'data-h': 'm' + n }));
      this.GZ.sl.push(mk('line', { stroke: c, 'stroke-width': 3, 'data-h': 's' + n }));
      this.GZ.sr.push(mk('rect', { width: 12, height: 12, rx: 2, fill: c, stroke: '#fff', 'stroke-width': 1.5, 'data-h': 's' + n }));
    }
    this.GZ.mc = mk('circle', { r: 8.5, fill: '#f0a24a', 'fill-opacity': 0.92, stroke: '#12151c', 'stroke-width': 2, 'data-h': 'mc' });
    this.GZ.sc = mk('rect', { width: 15, height: 15, rx: 3, fill: '#f0a24a', stroke: '#12151c', 'stroke-width': 2, 'data-h': 'sc' });

    // Curve control hull & draggable P0/P1/P2 handles
    this.GZ.cl = mk('polyline', { fill: 'none', stroke: '#f0a24a', 'stroke-width': 2, 'stroke-dasharray': '4,3', 'stroke-opacity': 0.85 });
    this.GZ.cp = [0, 1, 2].map((i) =>
      mk('circle', { r: 7, fill: i === 1 ? '#5ad4ff' : '#f0a24a', stroke: '#12151c', 'stroke-width': 2, 'data-h': 'c' + i })
    );

    this.onMove = this.onMove.bind(this);
    this.onEnd = this.onEnd.bind(this);
    this.svg.addEventListener('pointerdown', (e) => this.onDown(e));
  }

  getWorldPos(o) {
    // If child of a group, add parent's pos for gizmo display
    if (o.parentId) {
      const parent = this.store.ops.find((p) => p.id === o.parentId);
      if (parent) return vAdd(parent.pos, o.pos);
    }
    return o.pos;
  }

  update() {
    const o = this.store.selected;
    const all = [
      ...this.GZ.rr, ...this.GZ.ml, ...this.GZ.mt,
      ...this.GZ.sl, ...this.GZ.sr, this.GZ.mc, this.GZ.sc,
      this.GZ.cl, ...this.GZ.cp,
    ];
    const vis = (e, on) => (e.style.display = on ? '' : 'none');
    const at = (e, q) => { for (const k in q) e.setAttribute(k, q[k]); };

    if (!this.store.G.showGizmos || !o || !o.vis || o.locked) {
      all.forEach((e) => vis(e, false));
      return;
    }

    const rect = this.cv.getBoundingClientRect();
    const proj = (p) => projectPoint(
      p, rect, this.renderer.W, this.renderer.H,
      this.getOffX(), this.store.cam, this.store.G.fov, this.store.G.ortho
    );
    const wp = this.getWorldPos(o);
    const c = proj(wp);
    if (!c) {
      all.forEach((e) => vis(e, false));
      return;
    }

    const L = this.store.cam.dist * 0.16;
    const R = rotM(o.rot);
    const invR = m3Transpose(R);

    // Curve control point handles
    if (o.type === 12) {
      const cps = [o.cp0, o.cp1, o.cp2].map((lp) => proj(vAdd(wp, m3MulVec(invR, lp))));
      const ok = cps.every(Boolean);
      vis(this.GZ.cl, ok);
      if (ok) at(this.GZ.cl, { points: cps.map((p) => `${p[0].toFixed(1)},${p[1].toFixed(1)}`).join(' ') });
      cps.forEach((p, idx) => {
        vis(this.GZ.cp[idx], !!p);
        if (p) at(this.GZ.cp[idx], { cx: p[0], cy: p[1] });
      });
    } else {
      vis(this.GZ.cl, false);
      this.GZ.cp.forEach((el) => vis(el, false));
    }
    const mode = this.store.mode;
    const m = mode === 'm';
    const s = mode === 's';
    const r = mode === 'r';

    vis(this.GZ.mc, m);
    vis(this.GZ.sc, s);
    if (m) at(this.GZ.mc, { cx: c[0], cy: c[1] });
    if (s) at(this.GZ.sc, { x: c[0] - 7.5, y: c[1] - 7.5 });

    const used = USED_AXES[o.type] || [0, 1, 2];
    for (let a = 0; a < 3; a++) {
      const tip = m ? proj(vAdd(wp, vMul(W3[a], L))) : null;
      vis(this.GZ.ml[a], !!tip);
      vis(this.GZ.mt[a], !!tip);
      if (tip) {
        at(this.GZ.ml[a], { x1: c[0], y1: c[1], x2: tip[0], y2: tip[1] });
        at(this.GZ.mt[a], { cx: tip[0], cy: tip[1] });
      }

      const sp = s && used.includes(a)
        ? proj(vAdd(wp, vMul([R[a], R[3 + a], R[6 + a]], o.size[a])))
        : null;
      vis(this.GZ.sl[a], !!sp);
      vis(this.GZ.sr[a], !!sp);
      if (sp) {
        at(this.GZ.sl[a], { x1: c[0], y1: c[1], x2: sp[0], y2: sp[1] });
        at(this.GZ.sr[a], { x: sp[0] - 6, y: sp[1] - 6 });
      }

      let pts = null;
      if (r) {
        const u = (a + 1) % 3;
        const v = (a + 2) % 3;
        const q = [];
        for (let i = 0; i <= 48; i++) {
          const t = (i / 48) * Math.PI * 2;
          const p = [...wp];
          p[u] += Math.cos(t) * L * 0.9;
          p[v] += Math.sin(t) * L * 0.9;
          const pp = proj(p);
          if (!pp) { q.length = 0; break; }
          q.push(pp[0].toFixed(1) + ',' + pp[1].toFixed(1));
        }
        pts = q.length ? q.join(' ') : null;
      }
      vis(this.GZ.rr[a], !!pts);
      if (pts) at(this.GZ.rr[a], { points: pts });
    }
  }

  onDown(e) {
    const hd = e.target.dataset && e.target.dataset.h;
    const o = this.store.selected;
    if (!hd || !o || o.locked) return;
    e.preventDefault();
    e.stopPropagation();

    const rect = this.cv.getBoundingClientRect();
    const { ro, rd, fw } = rayAtPixel(
      e.clientX, e.clientY, rect, this.renderer.W, this.renderer.H,
      this.getOffX(), this.store.cam, this.store.G.fov, this.store.G.ortho
    );
    const k = hd[0];
    const a = 'xyz'.indexOf(hd[1]);
    const R0 = rotM(o.rot);
    const invR0 = m3Transpose(R0);
    const wp = this.getWorldPos(o);

    this.drag = {
      k, a, o, fw, R0, invR0,
      p0: [...o.pos],
      wp0: [...wp],
      s0: [...o.size],
      r0: o.rnd || 0,
      x0: e.clientX,
    };

    if (k === 'c') {
      const ci = parseInt(hd[1], 10);
      const key = 'cp' + ci;
      const cpWorld = vAdd(wp, m3MulVec(invR0, o[key]));
      this.drag.cpKey = key;
      this.drag.cp0 = [...o[key]];
      this.drag.cpWorld = cpWorld;
      this.drag.h0 = rayPlane(ro, rd, cpWorld, fw);
    } else if (k === 'm' && a >= 0) this.drag.ax = W3[a];
    else if (k === 's' && a >= 0) this.drag.ax = [R0[a], R0[3 + a], R0[6 + a]];

    if (this.drag.ax) {
      this.drag.t0 = axisT(wp, this.drag.ax, ro, rd);
    } else if (hd === 'mc') {
      this.drag.h0 = rayPlane(ro, rd, wp, fw);
    } else if (k === 'r') {
      this.drag.h0 = rayPlane(ro, rd, wp, W3[a]);
      this.drag.a0 = this.drag.h0 ? planeAng(this.drag.h0, wp, a) : null;
    }

    this.history.beginBatch();
    this.renderer.setInteracting(true, this.store.G.scale, this.store.G.interactivePreview);
    window.addEventListener('pointermove', this.onMove);
    window.addEventListener('pointerup', this.onEnd, { once: true });
  }

  onMove(e) {
    const gd = this.drag;
    if (!gd) return;
    const o = gd.o;
    const rect = this.cv.getBoundingClientRect();
    const { ro, rd } = rayAtPixel(
      e.clientX, e.clientY, rect, this.renderer.W, this.renderer.H,
      this.getOffX(), this.store.cam, this.store.G.fov, this.store.G.ortho
    );
    const snap = e.shiftKey;
    const step = this.store.G.snapStep || 0.25;
    const angStep = this.store.G.snapAngle || 15;

    if (gd.k === 'c') {
      const h = rayPlane(ro, rd, gd.cpWorld, gd.fw);
      if (!h || !gd.h0) return;
      const worldDelta = vSub(h, gd.h0);
      const localDelta = m3MulVec(gd.R0, worldDelta);
      const np = vAdd(gd.cp0, localDelta);
      o[gd.cpKey] = snap ? np.map((v) => snapVal(v, step)) : np;
    } else if (gd.ax) {
      const t = axisT(gd.wp0, gd.ax, ro, rd);
      if (t == null || gd.t0 == null) return;
      const dt = t - gd.t0;
      if (gd.k === 'm') {
        const np = vAdd(gd.p0, vMul(gd.ax, dt));
        o.pos = snap ? np.map((v) => snapVal(v, step)) : np;
      } else {
        let nv = Math.max(0.01, Math.min(4, gd.s0[gd.a] + dt));
        if (snap) nv = Math.max(0.05, snapVal(nv, step));
        o.size[gd.a] = nv;
      }
    } else if (gd.k === 'm') {
      const h = rayPlane(ro, rd, gd.wp0, gd.fw);
      if (!h || !gd.h0) return;
      const np = vAdd(gd.p0, vSub(h, gd.h0));
      o.pos = snap ? np.map((v) => snapVal(v, step)) : np;
    } else if (gd.k === 's') {
      const f = Math.exp((e.clientX - gd.x0) / 160);
      o.size = gd.s0.map((x) => {
        const nv = Math.max(0.01, Math.min(4, x * f));
        return snap ? Math.max(0.05, snapVal(nv, step)) : nv;
      });
      o.rnd = gd.r0 * f;
    } else {
      const h = rayPlane(ro, rd, gd.wp0, W3[gd.a]);
      if (!h || gd.a0 == null) return;
      let da = planeAng(h, gd.wp0, gd.a) - gd.a0;
      da = Math.atan2(Math.sin(da), Math.cos(da));
      if (snap) {
        const radStep = (angStep * Math.PI) / 180;
        da = Math.round(da / radStep) * radStep;
      }
      o.rot = matToEuler(m3Mul(axRot(gd.a, da), gd.R0));
    }

    this.store.emit({ scene: true, render: true, ui: false });
  }

  onEnd() {
    window.removeEventListener('pointermove', this.onMove);
    this.drag = null;
    this.renderer.setInteracting(false, this.store.G.scale, this.store.G.interactivePreview);
    this.history.endBatch();
    this.store.emit({ scene: true, render: true, ui: true });
  }
}
