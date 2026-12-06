// Interactive 3D Orientation ViewCube (SVG) synced with camera yaw/pitch

import { getCameraVectors } from '../engine/camera.js';
import { vDot } from '../math/vec3.js';

const NS = 'http://www.w3.org/2000/svg';

const VERTS = [
  [-1, -1,  1], [ 1, -1,  1], [ 1,  1,  1], [-1,  1,  1], // front (+Z)
  [-1, -1, -1], [ 1, -1, -1], [ 1,  1, -1], [-1,  1, -1], // back (-Z)
];

const FACES = [
  { id: 'front',  label: 'F', idx: [0, 1, 2, 3], n: [ 0,  0,  1], yaw: 0,               pitch: 0.02,  col: '#2a3448' },
  { id: 'back',   label: 'B', idx: [5, 4, 7, 6], n: [ 0,  0, -1], yaw: Math.PI,         pitch: 0.02,  col: '#232b3b' },
  { id: 'right',  label: 'R', idx: [1, 5, 6, 2], n: [ 1,  0,  0], yaw: Math.PI * 0.5,   pitch: 0.02,  col: '#382a2e' },
  { id: 'left',   label: 'L', idx: [4, 0, 3, 7], n: [-1,  0,  0], yaw: -Math.PI * 0.5,  pitch: 0.02,  col: '#302428' },
  { id: 'top',    label: 'T', idx: [3, 2, 6, 7], n: [ 0,  1,  0], yaw: 0,               pitch: 1.48,  col: '#263830' },
  { id: 'bottom', label: 'D', idx: [4, 5, 1, 0], n: [ 0, -1,  0], yaw: 0,               pitch: -1.48, col: '#1e2c26' },
];

export class ViewCube {
  constructor(svgEl, store) {
    this.svg = svgEl;
    this.store = store;
    this.faceEls = [];

    for (const f of FACES) {
      const g = document.createElementNS(NS, 'g');
      g.style.cursor = 'pointer';
      const poly = document.createElementNS(NS, 'polygon');
      poly.setAttribute('fill', f.col);
      poly.setAttribute('stroke', '#556178');
      poly.setAttribute('stroke-width', '1.2');
      const txt = document.createElementNS(NS, 'text');
      txt.textContent = f.label;
      txt.setAttribute('fill', '#e9ecf2');
      txt.setAttribute('font-size', '11');
      txt.setAttribute('font-weight', '700');
      txt.setAttribute('text-anchor', 'middle');
      txt.setAttribute('dominant-baseline', 'central');
      txt.style.pointerEvents = 'none';
      g.append(poly, txt);
      g.onclick = (e) => {
        e.stopPropagation();
        this.store.cam.yaw = f.yaw;
        this.store.cam.pitch = f.pitch;
        this.store.emit({ render: true });
      };
      this.faceEls.push({ f, g, poly, txt });
      this.svg.append(g);
    }
  }

  update() {
    const C = getCameraVectors(this.store.cam);
    const cx = 42, cy = 42, sc = 22;

    const projV = VERTS.map((v) => [
      cx + vDot(v, C.rt) * sc,
      cy - vDot(v, C.u) * sc,
      vDot(v, C.fw),
    ]);

    const sorted = this.faceEls
      .map((item) => {
        const facing = -vDot(item.f.n, C.fw);
        return { item, facing };
      })
      .sort((a, b) => a.facing - b.facing);

    for (const { item, facing } of sorted) {
      const { f, g, poly, txt } = item;
      if (facing <= 0.02) {
        g.style.display = 'none';
        continue;
      }
      g.style.display = '';
      const pts = f.idx.map((i) => projV[i]);
      poly.setAttribute('points', pts.map((p) => `${p[0].toFixed(1)},${p[1].toFixed(1)}`).join(' '));
      const mx = (pts[0][0] + pts[1][0] + pts[2][0] + pts[3][0]) * 0.25;
      const my = (pts[0][1] + pts[1][1] + pts[2][1] + pts[3][1]) * 0.25;
      txt.setAttribute('x', mx.toFixed(1));
      txt.setAttribute('y', my.toFixed(1));
      this.svg.append(g);
    }
  }
}
