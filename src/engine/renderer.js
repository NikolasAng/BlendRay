// WebGL2 progressive path tracer renderer with data texture, interactive preview, and PNG capture

import VS from './shaders/fullscreen.vert.glsl?raw';
import PT from './shaders/pathtracer.frag.glsl?raw';
import DS from './shaders/display.frag.glsl?raw';
import { MAX_SHAPES } from '../state/store.js';
import { DATA_TEX_WIDTH, flattenScene, packSceneData } from './dataTexture.js';
import { getCameraVectors, fovToFocal } from './camera.js';
import { hexToLinear } from '../math/vec3.js';

export class PathTracerRenderer {
  constructor(canvas, viewEl, onError) {
    this.cv = canvas;
    this.viewEl = viewEl;
    this.onError = onError || console.error;
    this.gl = canvas.getContext('webgl2', {
      preserveDrawingBuffer: true,
      antialias: false,
      powerPreference: 'high-performance',
      failIfMajorPerformanceCaveat: false,
    });
    this.W = 2;
    this.H = 2;
    this.frame = 0;
    this.cur = 0;
    this.last = 0;
    this.tex = [];
    this.fb = [];
    this.interacting = false;
    this.interactTimer = null;
    this.needsUpload = true;
    this.flatCount = 0;

    if (!this.gl) {
      this.onError(
        'WebGL2 context could not be created. If your browser recently hit a GPU reset, close and reopen the browser (or enable Hardware Acceleration in browser settings).'
      );
      return;
    }
    canvas.addEventListener('webglcontextlost', (e) => {
      e.preventDefault();
      this.onError('WebGL2 context was lost. Reload the page to restore.');
    });
    this.useFloatFB = !!(
      this.gl.getExtension('EXT_color_buffer_float') ||
      this.gl.getExtension('EXT_color_buffer_half_float')
    );

    const gl = this.gl;
    this.P1 = this.createProgram(PT);
    this.P2 = this.createProgram(DS);
    this.u1 = {};
    this.u2 = {};

    const ptUniforms = [
      'uN', 'uB', 'uGroundMode', 'uModelMode', 'uOrtho', 'uRes', 'uOff', 'uCam', 'uTarget',
      'uSun', 'uSunCol', 'uGroundCol', 'uBackdropCol', 'uF', 'uFocal', 'uOrthoScale', 'uSunI', 'uSky',
      'uDofAper', 'uDofFocus', 'uHasEnv', 'uPtOn', 'uPtPos', 'uPtCol', 'uPtI',
      'uPrev', 'uImg', 'uCol', 'uDec', 'uData', 'uEnv',
    ];
    for (const name of ptUniforms) {
      this.u1[name] = gl.getUniformLocation(this.P1, name);
    }
    for (const name of ['uT', 'uDenoise', 'uRes']) {
      this.u2[name] = gl.getUniformLocation(this.P2, name);
    }

    // Scene data texture (unit 4, RGBA32F, 12 x MAX_SHAPES)
    this.dataTex = gl.createTexture();
    gl.activeTexture(gl.TEXTURE4);
    gl.bindTexture(gl.TEXTURE_2D, this.dataTex);
    gl.texImage2D(
      gl.TEXTURE_2D, 0, gl.RGBA32F, DATA_TEX_WIDTH, MAX_SHAPES, 0,
      gl.RGBA, gl.FLOAT, new Float32Array(DATA_TEX_WIDTH * MAX_SHAPES * 4)
    );
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.activeTexture(gl.TEXTURE0);
  }

  createProgram(fragSrc) {
    const gl = this.gl;
    const mk = (type, src) => {
      const sh = gl.createShader(type);
      gl.shaderSource(sh, src);
      gl.compileShader(sh);
      if (!gl.getShaderParameter(sh, gl.COMPILE_STATUS)) {
        const log = 'Shader compile error:\n' + gl.getShaderInfoLog(sh);
        console.error(log);
        this.onError(log);
      }
      return sh;
    };
    const p = gl.createProgram();
    gl.attachShader(p, mk(gl.VERTEX_SHADER, VS));
    gl.attachShader(p, mk(gl.FRAGMENT_SHADER, fragSrc));
    gl.linkProgram(p);
    if (!gl.getProgramParameter(p, gl.LINK_STATUS)) {
      const log = 'Shader link error:\n' + gl.getProgramInfoLog(p);
      console.error(log);
      this.onError(log);
    }
    return p;
  }

  resize(scale) {
    if (!this.gl) return;
    const gl = this.gl;
    const r = this.viewEl.getBoundingClientRect();
    const effScale = this.interacting ? Math.min(scale, 0.45) : scale;
    const nw = Math.max(2, Math.floor(r.width * effScale));
    const nh = Math.max(2, Math.floor(r.height * effScale));
    if (nw === this.W && nh === this.H && this.tex.length === 2) {
      this.frame = 0;
      return;
    }
    this.W = nw;
    this.H = nh;
    this.cv.width = nw;
    this.cv.height = nh;
    this.tex.forEach((t) => gl.deleteTexture(t));
    this.fb.forEach((f) => gl.deleteFramebuffer(f));
    this.tex = [];
    this.fb = [];
    for (let i = 0; i < 2; i++) {
      const t = gl.createTexture();
      gl.bindTexture(gl.TEXTURE_2D, t);
      if (this.useFloatFB) {
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA16F, nw, nh, 0, gl.RGBA, gl.HALF_FLOAT, null);
      } else {
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, nw, nh, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
      }
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
      const f = gl.createFramebuffer();
      gl.bindFramebuffer(gl.FRAMEBUFFER, f);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, t, 0);
      this.tex.push(t);
      this.fb.push(f);
    }
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    this.frame = 0;
  }

  setInteracting(active, scale, enabled) {
    if (!enabled) return;
    if (active) {
      clearTimeout(this.interactTimer);
      if (!this.interacting) {
        this.interacting = true;
        this.resize(scale);
      }
    } else if (this.interacting) {
      clearTimeout(this.interactTimer);
      this.interactTimer = setTimeout(() => {
        this.interacting = false;
        this.resize(scale);
      }, 120);
    }
  }

  markSceneDirty() {
    this.needsUpload = true;
    this.frame = 0;
  }

  markRenderDirty() {
    this.frame = 0;
  }

  uploadScene(ops) {
    if (!this.gl) return;
    const gl = this.gl;
    const flat = flattenScene(ops);
    const { data, count } = packSceneData(flat);
    this.flatCount = count;

    gl.activeTexture(gl.TEXTURE4);
    gl.bindTexture(gl.TEXTURE_2D, this.dataTex);
    gl.texSubImage2D(
      gl.TEXTURE_2D, 0, 0, 0, DATA_TEX_WIDTH, MAX_SHAPES,
      gl.RGBA, gl.FLOAT, data
    );
    gl.activeTexture(gl.TEXTURE0);
    this.needsUpload = false;
  }

  renderFrame(store, textures, panelOffsetPx) {
    if (!this.gl) return false;
    const gl = this.gl;
    const G = store.G;
    const cam = store.cam;

    if (this.needsUpload) {
      this.uploadScene(store.ops);
    }

    const isModel = G.renderMode === 'model';
    const maxS = isModel ? 1 : (this.interacting ? 4 : Math.max(1, G.maxSamples || 512));
    if (this.frame >= maxS) return false;

    const e = (G.el * Math.PI) / 180;
    const a = (G.az * Math.PI) / 180;
    const C = getCameraVectors(cam);
    const sunCol = hexToLinear(G.sunColor || '#fff4e0');
    const gndCol = hexToLinear(G.groundColor || '#484c56');
    const bgCol = hexToLinear(G.backdropColor || '#c9934c');
    const ptCol = hexToLinear(G.ptLightColor || '#ffaa55');
    const bounces = this.interacting ? Math.min(2, G.bounces) : G.bounces;

    gl.useProgram(this.P1);
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.fb[this.cur]);
    gl.viewport(0, 0, this.W, this.H);

    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, this.tex[1 - this.cur]);
    gl.uniform1i(this.u1.uPrev, 0);
    gl.uniform1i(this.u1.uImg, 1);
    gl.uniform1i(this.u1.uCol, 2);
    gl.uniform1i(this.u1.uDec, 3);
    gl.uniform1i(this.u1.uData, 4);
    gl.uniform1i(this.u1.uEnv, 5);

    gl.uniform1i(this.u1.uN, this.flatCount);
    gl.uniform1i(this.u1.uB, bounces);
    gl.uniform1i(this.u1.uGroundMode, G.groundMode ?? 1);
    gl.uniform1i(this.u1.uModelMode, isModel ? 1 : 0);
    gl.uniform1i(this.u1.uOrtho, G.ortho ? 1 : 0);
    gl.uniform2f(this.u1.uRes, this.W, this.H);
    gl.uniform2f(this.u1.uOff, panelOffsetPx, 0);
    gl.uniform3f(this.u1.uCam, C.P[0], C.P[1], C.P[2]);
    gl.uniform3f(this.u1.uTarget, C.tgt[0], C.tgt[1], C.tgt[2]);
    gl.uniform3f(this.u1.uSun, Math.cos(e) * Math.sin(a), Math.sin(e), Math.cos(e) * Math.cos(a));
    gl.uniform3f(this.u1.uSunCol, sunCol[0], sunCol[1], sunCol[2]);
    gl.uniform3f(this.u1.uGroundCol, gndCol[0], gndCol[1], gndCol[2]);
    gl.uniform3f(this.u1.uBackdropCol, bgCol[0], bgCol[1], bgCol[2]);
    gl.uniform1f(this.u1.uF, this.frame);
    gl.uniform1f(this.u1.uFocal, fovToFocal(G.fov));
    gl.uniform1f(this.u1.uOrthoScale, cam.dist * 0.65);
    gl.uniform1f(this.u1.uSunI, G.sunI);
    gl.uniform1f(this.u1.uSky, G.sky);
    gl.uniform1f(this.u1.uDofAper, this.interacting ? 0 : (G.dofAperture || 0));
    gl.uniform1f(this.u1.uDofFocus, G.dofFocus || cam.dist);
    gl.uniform1f(this.u1.uHasEnv, textures.hasEnv ? 1 : 0);

    gl.uniform1i(this.u1.uPtOn, G.ptLightOn ? 1 : 0);
    gl.uniform3f(this.u1.uPtPos, G.ptLightPos[0], G.ptLightPos[1], G.ptLightPos[2]);
    gl.uniform3f(this.u1.uPtCol, ptCol[0], ptCol[1], ptCol[2]);
    gl.uniform1f(this.u1.uPtI, G.ptLightIntensity || 6.0);

    gl.drawArrays(gl.TRIANGLES, 0, 3);
    this.last = this.cur;
    this.cur = 1 - this.cur;
    this.frame++;

    // Display pass
    gl.useProgram(this.P2);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, this.tex[this.last]);
    gl.uniform1i(this.u2.uT, 0);
    gl.uniform1i(this.u2.uDenoise, G.denoiser && !this.interacting ? 1 : 0);
    gl.uniform2f(this.u2.uRes, this.W, this.H);
    gl.drawArrays(gl.TRIANGLES, 0, 3);

    return true;
  }

  capturePngBlob() {
    return new Promise((resolve) => {
      this.cv.toBlob((blob) => resolve(blob), 'image/png');
    });
  }
}
