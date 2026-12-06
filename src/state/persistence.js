// LocalStorage auto-save & JSON scene import/export

const STORAGE_KEY = 'rayfield_autosave_v1';
const SETTINGS_KEY = 'rayfield_settings_v1';

export function serializeScene(store, textures) {
  return JSON.stringify(
    {
      version: 2,
      app: 'RayField',
      ops: store.ops,
      G: store.G,
      cam: store.cam,
      imgs: textures.imgSrc.map((s, i) =>
        store.ops.some((o) => (o.type === 5 || o.type === 10) && o.img === i) ? s : null
      ),
      decs: textures.decSrc.map((s, i) =>
        store.ops.some((o) => o.dec === i) ? s : null
      ),
    },
    null,
    2
  );
}

export async function deserializeScene(jsonStr, store, textures) {
  const data = JSON.parse(jsonStr);
  if (!Array.isArray(data.ops)) {
    throw new Error('Scene JSON must contain an "ops" array.');
  }
  store.restore({
    ops: data.ops,
    G: data.G,
    cam: data.cam,
  });
  textures.clearSources();
  const tasks = [];
  (data.imgs || []).forEach((u, i) => {
    if (u) tasks.push(textures.setImg(u, i).catch(() => {}));
  });
  (data.decs || []).forEach((u, i) => {
    if (u) tasks.push(textures.setDec(u, i).catch(() => {}));
  });
  // Re-rasterize any text shapes that didn't have saved image data
  for (const o of store.ops) {
    if (o.type === 10 && !textures.imgSrc[o.img]) {
      tasks.push(textures.setText(o.text || 'RAYFIELD', o.img).catch(() => {}));
    }
  }
  await Promise.all(tasks);
  store.emit({ scene: true, render: true, ui: true, resize: true });
}

export function saveAutoSave(store, textures) {
  if (!store.G.autoSave) return;
  try {
    const payload = serializeScene(store, textures);
    if (payload.length < 3_500_000) {
      localStorage.setItem(STORAGE_KEY, payload);
    }
  } catch {
    // Ignore quota errors
  }
}

export async function loadAutoSave(store, textures) {
  try {
    const saved = localStorage.getItem(STORAGE_KEY);
    if (!saved) return false;
    await deserializeScene(saved, store, textures);
    return true;
  } catch {
    return false;
  }
}

export function clearAutoSave() {
  try {
    localStorage.removeItem(STORAGE_KEY);
  } catch {
    // ignore
  }
}

export function saveUserSettings(G) {
  try {
    localStorage.setItem(SETTINGS_KEY, JSON.stringify(G));
  } catch {
    // ignore
  }
}

export function loadUserSettings() {
  try {
    const raw = localStorage.getItem(SETTINGS_KEY);
    return raw ? JSON.parse(raw) : null;
  } catch {
    return null;
  }
}
