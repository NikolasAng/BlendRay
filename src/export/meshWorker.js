// Off-thread Surface Nets mesher + OBJ / STL / GLB / ZIP generator

import { createCpuEvaluator, computeAnalyticalBounds } from './sdfCpu.js';
import { toObj, toStl, toGlb, packZip } from './formats.js';

function buildMeshSurfaceNets(ops, imgData, colData, decData, res, onProgress) {
  const f = createCpuEvaluator(ops, imgData, colData, decData);
  if (!f.count) throw new Error('Nothing visible to export.');

  const bounds = computeAnalyticalBounds(f.flat);
  if (!bounds) throw new Error('Nothing visible to export.');

  // Refine bounds with coarse probe inside analytical bounds
  const { lo: aLo, hi: aHi } = bounds;
  const lo = [Infinity, Infinity, Infinity];
  const hi = [-Infinity, -Infinity, -Infinity];
  const C = 32;
  const step = [0, 1, 2].map((a) => (aHi[a] - aLo[a]) / (C - 1));
  const padTol = Math.max(...step) * 0.9;

  for (let i = 0; i < C; i++) {
    for (let j = 0; j < C; j++) {
      for (let k = 0; k < C; k++) {
        const px = aLo[0] + i * step[0];
        const py = aLo[1] + j * step[1];
        const pz = aLo[2] + k * step[2];
        if (f(px, py, pz) < padTol) {
          if (px < lo[0]) lo[0] = px; if (px > hi[0]) hi[0] = px;
          if (py < lo[1]) lo[1] = py; if (py > hi[1]) hi[1] = py;
          if (pz < lo[2]) lo[2] = pz; if (pz > hi[2]) hi[2] = pz;
        }
      }
    }
  }

  const useLo = lo[0] < hi[0] ? lo : aLo;
  const useHi = lo[0] < hi[0] ? hi : aHi;

  const ext = [0, 1, 2].map((a) => Math.max(useHi[a] - useLo[a], 0.1) + 0.25);
  const vox = Math.max(...ext) / res;
  const n = ext.map((e) => Math.ceil(e / vox) + 3);
  const o = useLo.map((l) => l - 0.125 - vox);
  const [n0, n1, n2] = n;

  const F = new Float32Array(n0 * n1 * n2);
  for (let k = 0; k < n2; k++) {
    const pz = o[2] + k * vox;
    for (let j = 0; j < n1; j++) {
      const py = o[1] + j * vox;
      const rowOff = (k * n1 + j) * n0;
      for (let i = 0; i < n0; i++) {
        F[rowOff + i] = f(o[0] + i * vox, py, pz);
      }
    }
    if (k % 4 === 0) {
      onProgress('Sampling volume ' + Math.round((100 * k) / n2) + '%', k / n2);
    }
  }

  onProgress('Extracting surface...', 0.92);
  const m0 = n0 - 1, m1 = n1 - 1, m2 = n2 - 1;
  const vm = new Int32Array(m0 * m1 * m2).fill(-1);
  const P = [];
  const Col = [];
  let nv = 0;
  const val = new Float32Array(8);

  for (let k = 0; k < m2; k++) {
    for (let j = 0; j < m1; j++) {
      for (let i = 0; i < m0; i++) {
        for (let a = 0; a < 8; a++) {
          val[a] = F[((k + (a >> 2)) * n1 + j + ((a >> 1) & 1)) * n0 + i + (a & 1)];
        }
        let sx = 0, sy = 0, sz = 0, cnt = 0;
        for (let a = 0; a < 8; a++) {
          for (let b = 0; b < 3; b++) {
            if ((a >> b) & 1) continue;
            const va = val[a], vb = val[a | (1 << b)];
            if ((va < 0) === (vb < 0)) continue;
            const t = va / (va - vb);
            sx += (a & 1) + (b === 0 ? t : 0);
            sy += ((a >> 1) & 1) + (b === 1 ? t : 0);
            sz += (a >> 2) + (b === 2 ? t : 0);
            cnt++;
          }
        }
        if (!cnt) continue;
        const x = o[0] + (i + sx / cnt) * vox;
        const y = o[1] + (j + sy / cnt) * vox;
        const z = o[2] + (k + sz / cnt) * vox;
        f(x, y, z, true);
        P.push(x, y, z);
        Col.push(f.col[0], f.col[1], f.col[2]);
        vm[(k * m1 + j) * m0 + i] = nv++;
      }
    }
  }

  const T = [];
  const M = [m0, m1, m2];
  for (let a = 0; a < 3; a++) {
    const u = (a + 1) % 3;
    const v = (a + 2) % 3;
    for (let k = 0; k < n2; k++) {
      for (let j = 0; j < n1; j++) {
        for (let i = 0; i < n0; i++) {
          const s = [i, j, k];
          if (s[a] + 1 >= n[a] || s[u] < 1 || s[v] < 1 || s[u] >= M[u] || s[v] >= M[v]) continue;
          const e = [i, j, k];
          e[a]++;
          const fa = F[(k * n1 + j) * n0 + i];
          const fb = F[(e[2] * n1 + e[1]) * n0 + e[0]];
          if ((fa < 0) === (fb < 0)) continue;
          const id = (du, dv) => {
            const c = [i, j, k];
            c[u] -= du;
            c[v] -= dv;
            return vm[(c[2] * m1 + c[1]) * m0 + c[0]];
          };
          const q0 = id(1, 1), q1 = id(0, 1), q2 = id(0, 0), q3 = id(1, 0);
          if (q0 < 0 || q1 < 0 || q2 < 0 || q3 < 0) continue;
          if (fa < 0) T.push(q0, q1, q2, q0, q2, q3);
          else T.push(q0, q2, q1, q0, q3, q2);
        }
      }
    }
  }

  return { P, Col, T, nv };
}

self.onmessage = (e) => {
  const { ops, imgData, colData, decData, res, format } = e.data;
  try {
    const mesh = buildMeshSurfaceNets(ops, imgData, colData, decData, res, (text, pct) => {
      self.postMessage({ type: 'progress', text, pct });
    });
    if (!mesh.T.length) throw new Error('The generated mesh came out empty.');

    const triCount = mesh.T.length / 3;
    self.postMessage({ type: 'progress', text: `Packing ${mesh.nv.toLocaleString()} verts, ${triCount.toLocaleString()} tris...`, pct: 0.96 });

    if (format === 'glb') {
      const glb = toGlb(mesh);
      self.postMessage({
        type: 'done',
        filename: 'rayfield-model.glb',
        mime: 'model/gltf-binary',
        buffer: glb.buffer,
        nv: mesh.nv,
        nt: triCount,
      }, [glb.buffer]);
    } else {
      const zipBlob = packZip([
        { name: 'rayfield_model.obj', data: toObj(mesh) },
        { name: 'rayfield_model.stl', data: toStl(mesh) },
        { name: 'rayfield_model.glb', data: toGlb(mesh) },
      ]);
      zipBlob.arrayBuffer().then((buf) => {
        self.postMessage({
          type: 'done',
          filename: 'rayfield-export.zip',
          mime: 'application/zip',
          buffer: buf,
          nv: mesh.nv,
          nt: triCount,
        }, [buf]);
      });
    }
  } catch (err) {
    self.postMessage({ type: 'error', message: err.message || String(err) });
  }
};
