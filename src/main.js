// RayField — Main Application Bootstrap & Event Wiring

import './styles/theme.css';
import {
  SceneStore,
  createShape,
  SHAPE_TYPES,
  MAX_SHAPES,
  MAX_IMG_SLOTS,
  presetCSGCube,
  presetStudioGlass,
  presetArchitectural,
  presetBugCharacter,
} from './state/store.js';
import { HistoryManager } from './state/history.js';
import {
  serializeScene,
  deserializeScene,
  saveAutoSave,
  loadAutoSave,
  loadUserSettings,
} from './state/persistence.js';
import { TextureManager, readFileAsDataURL } from './engine/textures.js';
import { PathTracerRenderer } from './engine/renderer.js';
import { rayAtPixel, panCamera, focusOnShape, setCameraPreset } from './engine/camera.js';
import { pickRayCpu } from './export/sdfCpu.js';
import { saveBlob, saveText } from './export/download.js';
import { GizmoController } from './viewport/gizmo.js';
import { ViewCube } from './viewport/viewcube.js';
import { InspectorUI } from './ui/inspector.js';
import { SettingsModal } from './ui/settingsModal.js';
import { $, h, showToast } from './ui/dom.js';
import MeshWorker from './export/meshWorker.js?worker';

const cv = $('cv');
const viewEl = $('view');
const sideEl = $('side');
const errEl = $('err');

const store = new SceneStore();
const savedPrefs = loadUserSettings();
if (savedPrefs) Object.assign(store.G, savedPrefs);
document.documentElement.dataset.theme = store.G.theme || 'dark';

const renderer = new PathTracerRenderer(cv, viewEl, (msg) => {
  errEl.textContent = errEl.textContent ? errEl.textContent + '\n' + msg : msg;
});
const textures = new TextureManager(renderer.gl);
const history = new HistoryManager(store);

const getOffX = () => {
  const pw = sideEl.classList.contains('off') || window.innerWidth <= 820 ? 0 : sideEl.offsetWidth + 10;
  return (-pw / 2) * (renderer.W / Math.max(1, viewEl.clientWidth));
};

let decalTarget = null;
let activeWorker = null;

// ---- Actions ----
const actions = {
  async addShape(type) {
    if (store.ops.length >= MAX_SHAPES) {
      showToast(`Maximum of ${MAX_SHAPES} shapes reached.`);
      return;
    }
    const base = {
      name: SHAPE_TYPES[type] + ' ' + (store.ops.length + 1),
      type,
      col: '#7aa2ff',
    };
    if (type === 10) {
      const slot = textures.findFreeImgSlot(store.ops);
      if (slot < 0) {
        showToast(`Up to ${MAX_IMG_SLOTS} image/text shapes at once.`);
        return;
      }
      base.img = slot;
      base.size = [1.2, 1.2, 0.14];
      base.rnd = 0.02;
      base.col = '#e59a4a';
      base.text = 'RAYFIELD';
      await textures.setText(base.text, slot);
    } else if (type === 11) {
      base.name = 'Group ' + (store.ops.filter((o) => o.type === 11).length + 1);
    }
    const s = createShape(base);
    store.ops.push(s);
    store.selId = s.id;
    history.commit();
    store.emit({ scene: true, render: true, ui: true });
  },

  duplicateById(id) {
    if (store.ops.length >= MAX_SHAPES) return;
    const idx = store.ops.findIndex((o) => o.id === id);
    if (idx < 0) return;
    const copy = createShape(JSON.parse(JSON.stringify(store.ops[idx])));
    copy.id = createShape().id;
    copy.name = store.ops[idx].name + ' Copy';
    copy.pos[0] += 0.2;
    store.ops.splice(idx + 1, 0, copy);
    store.selId = copy.id;
    history.commit();
    store.emit({ scene: true, render: true, ui: true });
  },

  deleteById(id) {
    const idx = store.ops.findIndex((o) => o.id === id);
    if (idx < 0) return;
    const removed = store.ops[idx];
    // Detach children if deleting a group
    if (removed.type === 11) {
      store.ops.forEach((o) => {
        if (o.parentId === removed.id) o.parentId = null;
      });
    }
    store.ops.splice(idx, 1);
    store.selId = store.ops[Math.min(idx, store.ops.length - 1)]?.id || null;
    history.commit();
    store.emit({ scene: true, render: true, ui: true });
  },

  triggerImageUpload() {
    $('fi-img').click();
  },

  triggerDecalUpload(shape) {
    decalTarget = shape || store.selected;
    if (decalTarget) $('fi-dec').click();
  },

  triggerEnvUpload() {
    $('fi-env').click();
  },

  clearEnv() {
    textures.clearEnvMap();
    store.emit({ render: true, ui: true });
  },

  async loadPreset(presetFn, label) {
    const p = presetFn();
    store.ops = p.ops;
    store.selId = p.ops[0]?.id || null;
    if (p.G) Object.assign(store.G, p.G);
    Object.assign(store.cam, p.cam);
    history.commit();
    store.emit({ scene: true, render: true, ui: true });
    showToast(`Loaded preset: ${label}`);
  },

  async savePng() {
    const blob = await renderer.capturePngBlob();
    if (!blob) return;
    await saveBlob(blob, 'rayfield-render.png');
    showToast('Saved rayfield-render.png');
  },

  async exportJsonFile() {
    const json = serializeScene(store, textures);
    await saveText(json, 'rayfield-scene.json', 'application/json');
    showToast('Saved rayfield-scene.json');
  },

  exportMesh(format = 'zip') {
    if (activeWorker) {
      activeWorker.terminate();
      activeWorker = null;
    }
    const res = parseInt($('mres').value, 10) || store.G.exportRes || 128;
    const st = $('mst');
    const btnZip = $('mx-zip');
    const btnGlb = $('mx-glb');
    btnZip.disabled = true;
    btnGlb.disabled = true;
    st.textContent = 'Starting Web Worker mesher...';

    activeWorker = new MeshWorker();
    activeWorker.onmessage = async (e) => {
      const msg = e.data;
      if (msg.type === 'progress') {
        st.textContent = msg.text;
      } else if (msg.type === 'done') {
        const blob = new Blob([msg.buffer], { type: msg.mime });
        await saveBlob(blob, msg.filename);
        st.textContent = `Saved ${msg.filename} (${msg.nv.toLocaleString()} verts, ${msg.nt.toLocaleString()} tris).`;
        showToast(`Exported ${msg.filename}`);
        btnZip.disabled = false;
        btnGlb.disabled = false;
        activeWorker.terminate();
        activeWorker = null;
      } else if (msg.type === 'error') {
        st.textContent = 'Export failed: ' + msg.message;
        showToast('Export failed: ' + msg.message);
        btnZip.disabled = false;
        btnGlb.disabled = false;
        activeWorker.terminate();
        activeWorker = null;
      }
    };

    activeWorker.postMessage({
      ops: store.ops,
      imgData: textures.IMG,
      colData: textures.COL,
      decData: textures.DEC,
      res,
      format,
    });
  },
};

// ---- UI Controllers ----
const gizmo = new GizmoController($('gz'), cv, store, history, renderer, getOffX);
const viewCube = new ViewCube($('viewcube'), store);
const inspector = new InspectorUI(store, history, textures, actions);
const settingsModal = new SettingsModal(store, actions);

// Build quick floating toolbar shape buttons
const quickShapes = [0, 1, 2, 3, 4, 6, 12, 10, 11];
quickShapes.forEach((t) => {
  $('bshapes').append(
    h('button', {
      textContent: '+' + SHAPE_TYPES[t].split(' ')[0],
      title: 'Add ' + SHAPE_TYPES[t],
      onclick: () => actions.addShape(t),
    })
  );
});
$('bshapes').append(
  h('button', {
    textContent: '+Image',
    title: 'Extrude PNG Image',
    onclick: () => actions.triggerImageUpload(),
  })
);

function setMode(m) {
  store.mode = m;
  document.querySelectorAll('#bar [data-m]').forEach((b) => b.classList.toggle('on', b.dataset.m === m));
}
document.querySelectorAll('#bar [data-m]').forEach((b) => (b.onclick = () => setMode(b.dataset.m)));

$('bop').onchange = (e) => {
  const o = store.selected;
  if (o) {
    o.op = parseInt(e.target.value, 10);
    history.commit();
    store.emit({ scene: true, render: true, ui: true });
  }
};
$('bdup').onclick = () => store.selId && actions.duplicateById(store.selId);
$('bdel').onclick = () => store.selId && actions.deleteById(store.selId);
$('bgfx').onclick = () => actions.triggerDecalUpload(store.selected);
$('bdm').onchange = (e) => {
  const o = store.selected;
  if (o) {
    o.dm = parseInt(e.target.value, 10);
    history.commit();
    store.emit({ scene: true, render: true, ui: true });
  }
};
$('bgx').onclick = () => {
  const o = store.selected;
  if (o) {
    o.dec = null;
    history.commit();
    store.emit({ scene: true, render: true, ui: true });
  }
};

function syncToolbar() {
  const o = store.selected;
  $('bop').value = o ? o.op : 0;
  $('bop').disabled = !o;
  $('bdup').disabled = $('bdel').disabled = !o;
  $('sn').textContent = o ? o.name : 'Click a shape';
  $('bgfx').disabled = !o || o.type === 11;
  const hasDec = !!(o && o.dec != null);
  $('bdm').hidden = $('bgx').hidden = !hasDec;
  if (o) $('bdm').value = o.dm || 0;
  $('btn-undo').disabled = !history.canUndo();
  $('btn-redo').disabled = !history.canRedo();
  $('st-shapes').textContent = `${store.ops.length} / ${MAX_SHAPES} shapes`;
  $('mode-model').classList.toggle('on', store.G.renderMode === 'model');
  $('mode-render').classList.toggle('on', store.G.renderMode !== 'model');
  $('btn-ortho').textContent = store.G.ortho ? 'Orth' : 'Pers';
  $('btn-ortho').classList.toggle('on', !!store.G.ortho);
}

// ---- Top Menus & Buttons ----
document.querySelectorAll('.menu-wrap').forEach((wrap) => {
  const btn = wrap.querySelector('.menu-btn');
  btn.onclick = (e) => {
    e.stopPropagation();
    const wasOpen = wrap.classList.contains('open');
    document.querySelectorAll('.menu-wrap.open').forEach((w) => w.classList.remove('open'));
    if (!wasOpen) wrap.classList.add('open');
  };
});
document.addEventListener('click', () => {
  document.querySelectorAll('.menu-wrap.open').forEach((w) => w.classList.remove('open'));
});

const menuHandlers = {
  'preset-bug': () => actions.loadPreset(presetBugCharacter, 'Sculpted Bug Character'),
  'preset-cube': () => actions.loadPreset(presetCSGCube, 'CSG Cube'),
  'preset-glass': () => actions.loadPreset(presetStudioGlass, 'Studio Glass & Neon'),
  'preset-arch': () => actions.loadPreset(presetArchitectural, 'Architectural Arch'),
  'import-json-file': () => $('fi-json').click(),
  'export-json-file': () => actions.exportJsonFile(),
  'save-png': () => actions.savePng(),
  'undo': () => history.undo() && showToast('Undo'),
  'redo': () => history.redo() && showToast('Redo'),
  'duplicate': () => store.selId && actions.duplicateById(store.selId),
  'add-group': () => actions.addShape(11),
  'delete': () => store.selId && actions.deleteById(store.selId),
  'focus': () => { focusOnShape(store.cam, store.selected); store.emit({ render: true }); },
  'cam-front': () => { setCameraPreset(store.cam, 'front'); store.emit({ render: true }); },
  'cam-side': () => { setCameraPreset(store.cam, 'side'); store.emit({ render: true }); },
  'cam-top': () => { setCameraPreset(store.cam, 'top'); store.emit({ render: true }); },
  'cam-iso': () => { setCameraPreset(store.cam, 'iso'); store.emit({ render: true }); },
  'toggle-ortho': () => { store.G.ortho = !store.G.ortho; store.emit({ render: true, ui: true }); },
  'toggle-panel': () => $('tg').click(),
  'toggle-theme': () => {
    store.G.theme = store.G.theme === 'dark' ? 'light' : 'dark';
    document.documentElement.dataset.theme = store.G.theme;
  },
  'export-zip': () => actions.exportMesh('zip'),
  'export-glb': () => actions.exportMesh('glb'),
};

document.querySelectorAll('[data-act]').forEach((btn) => {
  btn.onclick = () => {
    document.querySelectorAll('.menu-wrap.open').forEach((w) => w.classList.remove('open'));
    const fn = menuHandlers[btn.dataset.act];
    if (fn) fn();
  };
});

$('btn-undo').onclick = menuHandlers.undo;
$('btn-redo').onclick = menuHandlers.redo;
$('btn-settings').onclick = () => settingsModal.open('general');
$('btn-top-export').onclick = () => actions.exportMesh('zip');
$('mode-model').onclick = () => { store.G.renderMode = 'model'; store.emit({ render: true, ui: true }); };
$('mode-render').onclick = () => { store.G.renderMode = 'render'; store.emit({ render: true, ui: true }); };
$('btn-ortho').onclick = menuHandlers['toggle-ortho'];
$('mx-zip').onclick = () => actions.exportMesh('zip');
$('mx-glb').onclick = () => actions.exportMesh('glb');
$('mx-png').onclick = () => actions.savePng();
$('mx-json').onclick = () => actions.exportJsonFile();

$('tg').onclick = () => {
  const off = sideEl.classList.toggle('off');
  $('tg').textContent = off ? 'Show Panel' : 'Hide Panel';
  $('tg').setAttribute('aria-expanded', String(!off));
  renderer.markRenderDirty();
};

// ---- File Upload Handlers ----
async function handleImageFile(file) {
  try {
    const slot = textures.findFreeImgSlot(store.ops);
    if (slot < 0) throw new Error(`Up to ${MAX_IMG_SLOTS} images at once. Delete an image shape first.`);
    if (store.ops.length >= MAX_SHAPES) throw new Error('Shape limit reached.');
    const src = await readFileAsDataURL(file);
    await textures.setImg(src, slot);
    const s = createShape({
      name: file.name.replace(/\.[^.]+$/, '') || 'Image',
      type: 5,
      img: slot,
      size: [1.2, 1.2, 0.15],
      rnd: 0.02,
      col: '#ffffff',
      tex: true,
    });
    store.ops.push(s);
    store.selId = s.id;
    history.commit();
    store.emit({ scene: true, render: true, ui: true });
    showToast(`Extruded "${s.name}"`);
  } catch (er) {
    showToast(er.message);
  }
}

$('fi-img').onchange = async (e) => {
  const f = e.target.files[0];
  e.target.value = '';
  if (f) await handleImageFile(f);
};

$('fi-dec').onchange = async (e) => {
  const f = e.target.files[0];
  e.target.value = '';
  const o = decalTarget;
  if (!f || !o) return;
  try {
    const slot = textures.findFreeDecSlot(store.ops, o.dec);
    if (slot < 0) throw new Error(`Up to ${MAX_IMG_SLOTS} graphics at once.`);
    await textures.setDec(await readFileAsDataURL(f), slot);
    o.dec = slot;
    if (o.dm == null) o.dm = [3, 1, 0, 2, 2, 0][o.type] ?? 1;
    o.dt = o.dt || 1;
    o.da = o.da ?? 1;
    history.commit();
    store.emit({ scene: true, render: true, ui: true });
    showToast('Applied surface graphic.');
  } catch (er) {
    showToast(er.message);
  }
};

$('fi-env').onchange = async (e) => {
  const f = e.target.files[0];
  e.target.value = '';
  if (!f) return;
  try {
    await textures.setEnvMap(await readFileAsDataURL(f));
    store.emit({ render: true, ui: true });
    showToast('Loaded HDRI / environment image.');
  } catch (er) {
    showToast(er.message);
  }
};

$('fi-json').onchange = async (e) => {
  const f = e.target.files[0];
  e.target.value = '';
  if (!f) return;
  try {
    const text = await f.text();
    await deserializeScene(text, store, textures);
    history.commit();
    showToast(`Loaded scene "${f.name}"`);
  } catch (er) {
    showToast('Could not read JSON: ' + er.message);
  }
};

// ---- Drag & Drop PNG / JSON onto Viewport ----
const dropEl = $('dropzone');
viewEl.addEventListener('dragover', (e) => {
  e.preventDefault();
  dropEl.classList.add('on');
});
viewEl.addEventListener('dragleave', (e) => {
  if (e.target === viewEl) dropEl.classList.remove('on');
});
viewEl.addEventListener('drop', async (e) => {
  e.preventDefault();
  dropEl.classList.remove('on');
  const f = e.dataTransfer?.files?.[0];
  if (!f) return;
  if (f.name.toLowerCase().endsWith('.json')) {
    try {
      await deserializeScene(await f.text(), store, textures);
      history.commit();
      showToast(`Loaded "${f.name}"`);
    } catch (er) {
      showToast('Invalid JSON: ' + er.message);
    }
  } else if (f.type.startsWith('image/')) {
    await handleImageFile(f);
  }
});

// ---- Camera Orbit, Pan, Zoom, Picking & Cursor Readout ----
let drag = null;
let dragDown = null;
let dragPan = false;
let hoverTimer = 0;

cv.addEventListener('contextmenu', (e) => e.preventDefault());

cv.onpointerdown = (e) => {
  drag = [e.clientX, e.clientY];
  dragDown = drag;
  dragPan = e.button === 1 || e.button === 2 || e.shiftKey;
  cv.setPointerCapture(e.pointerId);
  renderer.setInteracting(true, store.G.scale, store.G.interactivePreview);
};

cv.onpointermove = (e) => {
  if (drag) {
    const dx = e.clientX - drag[0];
    const dy = e.clientY - drag[1];
    drag = [e.clientX, e.clientY];
    if (dragPan) {
      panCamera(store.cam, dx, dy);
    } else {
      store.cam.yaw -= dx * 0.008;
      store.cam.pitch = Math.max(-1.48, Math.min(1.48, store.cam.pitch + dy * 0.008));
    }
    renderer.markRenderDirty();
    return;
  }

  // Throttled 3D cursor coordinate readout
  const now = performance.now();
  if (now - hoverTimer > 120) {
    hoverTimer = now;
    const rect = cv.getBoundingClientRect();
    const { ro, rd } = rayAtPixel(e.clientX, e.clientY, rect, renderer.W, renderer.H, getOffX(), store.cam, store.G.fov, store.G.ortho);
    const res = pickRayCpu(store.ops, textures, ro, rd);
    $('st-cursor').textContent = res.point
      ? `Cursor: (${res.point[0].toFixed(2)}, ${res.point[1].toFixed(2)}, ${res.point[2].toFixed(2)})`
      : 'Cursor: —';
  }
};

cv.onpointerup = (e) => {
  if (drag && Math.hypot(e.clientX - dragDown[0], e.clientY - dragDown[1]) < 5 && e.button === 0) {
    const rect = cv.getBoundingClientRect();
    const { ro, rd } = rayAtPixel(e.clientX, e.clientY, rect, renderer.W, renderer.H, getOffX(), store.cam, store.G.fov, store.G.ortho);
    const res = pickRayCpu(store.ops, textures, ro, rd);
    store.selectByIndex(res.hitIndex);
  }
  drag = null;
  renderer.setInteracting(false, store.G.scale, store.G.interactivePreview);
};

cv.onwheel = (e) => {
  e.preventDefault();
  store.cam.dist = Math.max(1.2, Math.min(20, store.cam.dist * Math.exp(e.deltaY * 0.001)));
  renderer.markRenderDirty();
};

// ---- Keyboard Shortcuts ----
window.addEventListener('keydown', (e) => {
  if (/INPUT|TEXTAREA|SELECT/.test(e.target.tagName)) return;
  const k = e.key.toLowerCase();

  if ((e.ctrlKey || e.metaKey) && k === 'z') {
    e.preventDefault();
    if (e.shiftKey) menuHandlers.redo();
    else menuHandlers.undo();
    return;
  }
  if ((e.ctrlKey || e.metaKey) && k === 'y') {
    e.preventDefault();
    menuHandlers.redo();
    return;
  }
  if ((e.ctrlKey || e.metaKey) && k === 'd') {
    e.preventDefault();
    menuHandlers.duplicate();
    return;
  }
  if (k === 'w') setMode('m');
  else if (k === 'e') setMode('s');
  else if (k === 'r') setMode('r');
  else if (k === 'm') {
    store.G.renderMode = store.G.renderMode === 'model' ? 'render' : 'model';
    store.emit({ render: true, ui: true });
  }
  else if (k === 'o') menuHandlers['toggle-ortho']();
  else if (k === 'f') menuHandlers.focus();
  else if (k === '1') menuHandlers['cam-front']();
  else if (k === '3') menuHandlers['cam-side']();
  else if (k === '7') menuHandlers['cam-top']();
  else if (k === '0') menuHandlers['cam-iso']();
  else if (k === 'tab') { e.preventDefault(); menuHandlers['toggle-panel'](); }
  else if ((k === 'delete' || k === 'backspace') && store.selId) {
    e.preventDefault();
    actions.deleteById(store.selId);
  }
});

// ---- Store Subscription & Auto-Save ----
let saveTimer = null;
store.subscribe((flags) => {
  if (flags.resize) renderer.resize(store.G.scale);
  if (flags.scene) renderer.markSceneDirty();
  if (flags.render) renderer.markRenderDirty();
  if (flags.ui) {
    inspector.refresh();
    syncToolbar();
  }
  if (flags.scene || flags.render) {
    clearTimeout(saveTimer);
    saveTimer = setTimeout(() => saveAutoSave(store, textures), 900);
  }
});

new ResizeObserver(() => renderer.resize(store.G.scale)).observe(viewEl);

// ---- Render Loop ----
function tick() {
  gizmo.update();
  viewCube.update();
  if (renderer.renderFrame(store, textures, getOffX())) {
    if (store.G.renderMode === 'model') {
      $('st-samples').innerHTML = `<strong>Model</strong> (60 FPS shaded)`;
    } else {
      const maxS = store.G.maxSamples || 512;
      $('st-samples').innerHTML = `<strong>${renderer.frame}</strong> / ${maxS} samples`;
    }
  }
  requestAnimationFrame(tick);
}

// ---- Boot ----
loadAutoSave(store, textures).then(() => {
  history.reset();
  inspector.refresh();
  syncToolbar();
  renderer.resize(store.G.scale);
  tick();
});
