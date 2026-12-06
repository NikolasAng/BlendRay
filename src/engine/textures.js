// Image-to-SDF (2D Euclidean Distance Transform), dilated color textures, decals, 3D text, and HDRI env maps

import { MAX_IMG_SLOTS } from '../state/store.js';

export const NI = 256;
export const NC = 512;

function edt1(f, n, d, v, z) {
  let k = 0;
  v[0] = 0;
  z[0] = -1e20;
  z[1] = 1e20;
  for (let q = 1; q < n; q++) {
    let s;
    for (;;) {
      const p = v[k];
      s = (f[q] + q * q - (f[p] + p * p)) / (2 * q - 2 * p);
      if (s <= z[k]) k--;
      else break;
    }
    k++;
    v[k] = q;
    z[k] = s;
    z[k + 1] = 1e20;
  }
  k = 0;
  for (let q = 0; q < n; q++) {
    while (z[k + 1] < q) k++;
    d[q] = (q - v[k]) * (q - v[k]) + f[v[k]];
  }
}

function edt2(on) {
  const N = NI;
  const g = new Float64Array(N * N);
  const f = new Float64Array(N);
  const d = new Float64Array(N);
  const v = new Int32Array(N);
  const z = new Float64Array(N + 1);
  for (let x = 0; x < N; x++) {
    for (let y = 0; y < N; y++) f[y] = on[y * N + x] ? 0 : 1e9;
    edt1(f, N, d, v, z);
    for (let y = 0; y < N; y++) g[y * N + x] = d[y];
  }
  for (let y = 0; y < N; y++) {
    for (let x = 0; x < N; x++) f[x] = g[y * N + x];
    edt1(f, N, d, v, z);
    for (let x = 0; x < N; x++) g[y * N + x] = d[x];
  }
  return g;
}

export function buildSDF(im) {
  const c = document.createElement('canvas');
  c.width = c.height = NI;
  const x = c.getContext('2d', { willReadFrequently: true });
  const sc = (NI - 8) / Math.max(im.width, im.height);
  x.drawImage(im, (NI - im.width * sc) / 2, (NI - im.height * sc) / 2, im.width * sc, im.height * sc);
  const px = x.getImageData(0, 0, NI, NI).data;
  const on = new Uint8Array(NI * NI);
  const off = new Uint8Array(NI * NI);
  let cnt = 0;
  for (let i = 0; i < NI * NI; i++) {
    const a = px[i * 4 + 3] > 127;
    on[i] = a ? 1 : 0;
    off[i] = a ? 0 : 1;
    cnt += on[i];
  }
  if (!cnt) {
    throw new Error('That image has no opaque pixels. Use a PNG with a transparent background.');
  }
  const dO = edt2(on);
  const dI = edt2(off);
  const F = new Float32Array(NI * NI);
  for (let y = 0; y < NI; y++) {
    for (let xx = 0; xx < NI; xx++) {
      const i = y * NI + xx;
      const s = on[i] ? -(Math.sqrt(dI[i]) - 0.5) : Math.sqrt(dO[i]) - 0.5;
      F[(NI - 1 - y) * NI + xx] = s / NI;
    }
  }
  return F;
}

export function buildCol(im, pad = 16, keepAlpha = false) {
  const N = NC;
  const c = document.createElement('canvas');
  c.width = c.height = N;
  const x = c.getContext('2d', { willReadFrequently: true });
  const sc = (N - pad) / Math.max(im.width, im.height);
  x.drawImage(im, (N - im.width * sc) / 2, (N - im.height * sc) / 2, im.width * sc, im.height * sc);
  const px = x.getImageData(0, 0, N, N).data;
  const rgb = new Float32Array(N * N * 3);
  const have = new Uint8Array(N * N);
  for (let i = 0; i < N * N; i++) {
    if (px[i * 4 + 3] > 127) {
      have[i] = 1;
      rgb[i * 3] = px[i * 4];
      rgb[i * 3 + 1] = px[i * 4 + 1];
      rgb[i * 3 + 2] = px[i * 4 + 2];
    }
  }
  for (let it = 0; it < 20; it++) {
    const nh = have.slice();
    const nr = rgb.slice();
    for (let y = 0; y < N; y++) {
      for (let xx = 0; xx < N; xx++) {
        const i = y * N + xx;
        if (have[i]) continue;
        let r = 0, g = 0, b = 0, n = 0;
        for (let dy = -1; dy <= 1; dy++) {
          for (let dx = -1; dx <= 1; dx++) {
            const yy = y + dy, x2 = xx + dx;
            if (yy < 0 || x2 < 0 || yy >= N || x2 >= N) continue;
            const j = yy * N + x2;
            if (have[j]) {
              r += rgb[j * 3];
              g += rgb[j * 3 + 1];
              b += rgb[j * 3 + 2];
              n++;
            }
          }
        }
        if (n) {
          nh[i] = 1;
          nr[i * 3] = r / n;
          nr[i * 3 + 1] = g / n;
          nr[i * 3 + 2] = b / n;
        }
      }
    }
    have.set(nh);
    rgb.set(nr);
  }
  const out = new Uint8Array(N * N * 4);
  for (let y = 0; y < N; y++) {
    for (let xx = 0; xx < N; xx++) {
      const i = y * N + xx;
      const o = ((N - 1 - y) * N + xx) * 4;
      out[o] = rgb[i * 3];
      out[o + 1] = rgb[i * 3 + 1];
      out[o + 2] = rgb[i * 3 + 2];
      out[o + 3] = keepAlpha ? px[i * 4 + 3] : 255;
    }
  }
  return out;
}

export function renderTextToCanvas(text) {
  const c = document.createElement('canvas');
  c.width = 512;
  c.height = 512;
  const ctx = c.getContext('2d');
  ctx.clearRect(0, 0, 512, 512);
  const str = (text || 'RAYFIELD').trim() || 'A';
  let fontSize = 180;
  ctx.font = `900 ${fontSize}px "Inter", "IBM Plex Sans", system-ui, sans-serif`;
  const w = ctx.measureText(str).width;
  if (w > 440) {
    fontSize = Math.max(28, Math.floor((fontSize * 440) / w));
    ctx.font = `900 ${fontSize}px "Inter", "IBM Plex Sans", system-ui, sans-serif`;
  }
  ctx.textAlign = 'center';
  ctx.textBaseline = 'middle';
  ctx.fillStyle = '#ffffff';
  ctx.fillText(str, 256, 256);
  return c;
}

export function readFileAsDataURL(file) {
  return new Promise((resolve, reject) => {
    const fr = new FileReader();
    fr.onload = () => resolve(fr.result);
    fr.onerror = () => reject(new Error('Could not read the file.'));
    fr.readAsDataURL(file);
  });
}

export class TextureManager {
  constructor(gl) {
    this.gl = gl;
    this.IMG = new Array(MAX_IMG_SLOTS).fill(null);
    this.COL = new Array(MAX_IMG_SLOTS).fill(null);
    this.DEC = new Array(MAX_IMG_SLOTS).fill(null);
    this.imgSrc = new Array(MAX_IMG_SLOTS).fill(null);
    this.decSrc = new Array(MAX_IMG_SLOTS).fill(null);
    this.hasEnv = false;

    if (!gl) return;

    this.imgTex = gl.createTexture();
    gl.activeTexture(gl.TEXTURE1);
    gl.bindTexture(gl.TEXTURE_2D_ARRAY, this.imgTex);
    gl.texStorage3D(gl.TEXTURE_2D_ARRAY, 1, gl.R16F, NI, NI, MAX_IMG_SLOTS);
    gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.texSubImage3D(
      gl.TEXTURE_2D_ARRAY, 0, 0, 0, 0, NI, NI, MAX_IMG_SLOTS,
      gl.RED, gl.FLOAT, new Float32Array(NI * NI * MAX_IMG_SLOTS).fill(1)
    );

    this.colTex = gl.createTexture();
    gl.activeTexture(gl.TEXTURE2);
    gl.bindTexture(gl.TEXTURE_2D_ARRAY, this.colTex);
    gl.texStorage3D(gl.TEXTURE_2D_ARRAY, 1, gl.SRGB8_ALPHA8, NC, NC, MAX_IMG_SLOTS);
    gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);

    this.decTex = gl.createTexture();
    gl.activeTexture(gl.TEXTURE3);
    gl.bindTexture(gl.TEXTURE_2D_ARRAY, this.decTex);
    gl.texStorage3D(gl.TEXTURE_2D_ARRAY, 1, gl.SRGB8_ALPHA8, NC, NC, MAX_IMG_SLOTS);
    gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_WRAP_S, gl.REPEAT);
    gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_WRAP_T, gl.REPEAT);

    // Environment map texture (unit 5)
    this.envTex = gl.createTexture();
    gl.activeTexture(gl.TEXTURE5);
    gl.bindTexture(gl.TEXTURE_2D, this.envTex);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.SRGB8_ALPHA8, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array([128, 128, 128, 255]));
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.REPEAT);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);

    gl.activeTexture(gl.TEXTURE0);
  }

  clearSources() {
    this.imgSrc.fill(null);
    this.decSrc.fill(null);
  }

  findFreeImgSlot(ops) {
    const used = new Set(ops.filter((o) => o.type === 5 || o.type === 10).map((o) => o.img));
    for (let i = 0; i < MAX_IMG_SLOTS; i++) {
      if (!used.has(i)) return i;
    }
    return -1;
  }

  findFreeDecSlot(ops, currentSlot) {
    if (currentSlot != null) return currentSlot;
    const used = new Set(ops.map((o) => o.dec).filter((d) => d != null));
    for (let i = 0; i < MAX_IMG_SLOTS; i++) {
      if (!used.has(i)) return i;
    }
    return -1;
  }

  uploadImageElement(im, layer, srcUrl) {
    const gl = this.gl;
    const F = buildSDF(im);
    const C = buildCol(im);
    this.IMG[layer] = F;
    this.COL[layer] = C;
    this.imgSrc[layer] = srcUrl;
    if (gl) {
      gl.activeTexture(gl.TEXTURE2);
      gl.bindTexture(gl.TEXTURE_2D_ARRAY, this.colTex);
      gl.texSubImage3D(gl.TEXTURE_2D_ARRAY, 0, 0, 0, layer, NC, NC, 1, gl.RGBA, gl.UNSIGNED_BYTE, C);
      gl.activeTexture(gl.TEXTURE1);
      gl.bindTexture(gl.TEXTURE_2D_ARRAY, this.imgTex);
      gl.texSubImage3D(gl.TEXTURE_2D_ARRAY, 0, 0, 0, layer, NI, NI, 1, gl.RED, gl.FLOAT, F);
      gl.activeTexture(gl.TEXTURE0);
    }
  }

  setImg(src, layer) {
    return new Promise((resolve, reject) => {
      const im = new Image();
      im.onload = () => {
        try {
          this.uploadImageElement(im, layer, src);
          resolve();
        } catch (e) {
          reject(e);
        }
      };
      im.onerror = () => reject(new Error('Could not read that image.'));
      im.src = src;
    });
  }

  setText(text, layer) {
    const canvas = renderTextToCanvas(text);
    this.uploadImageElement(canvas, layer, null);
    return Promise.resolve();
  }

  setDec(src, layer) {
    return new Promise((resolve, reject) => {
      const im = new Image();
      im.onload = () => {
        try {
          const C = buildCol(im, 0, true);
          this.DEC[layer] = C;
          this.decSrc[layer] = src;
          const gl = this.gl;
          if (gl) {
            gl.activeTexture(gl.TEXTURE3);
            gl.bindTexture(gl.TEXTURE_2D_ARRAY, this.decTex);
            gl.texSubImage3D(gl.TEXTURE_2D_ARRAY, 0, 0, 0, layer, NC, NC, 1, gl.RGBA, gl.UNSIGNED_BYTE, C);
            gl.activeTexture(gl.TEXTURE0);
          }
          resolve();
        } catch (e) {
          reject(e);
        }
      };
      im.onerror = () => reject(new Error('Could not read that decal image.'));
      im.src = src;
    });
  }

  setEnvMap(src) {
    return new Promise((resolve, reject) => {
      const im = new Image();
      im.onload = () => {
        const gl = this.gl;
        if (gl) {
          gl.activeTexture(gl.TEXTURE5);
          gl.bindTexture(gl.TEXTURE_2D, this.envTex);
          gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, true);
          gl.texImage2D(gl.TEXTURE_2D, 0, gl.SRGB8_ALPHA8, gl.RGBA, gl.UNSIGNED_BYTE, im);
          gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);
          gl.activeTexture(gl.TEXTURE0);
        }
        this.hasEnv = true;
        resolve();
      };
      im.onerror = () => reject(new Error('Could not load environment image.'));
      im.src = src;
    });
  }

  clearEnvMap() {
    this.hasEnv = false;
  }
}
