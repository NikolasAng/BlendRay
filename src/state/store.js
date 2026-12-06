// Reactive scene state, primitives, groups, materials, lighting, and presets

export const MAX_SHAPES = 64;
export const MAX_IMG_SLOTS = 8;

export const SHAPE_TYPES = [
  'Sphere',      // 0
  'Box',         // 1
  'Torus',       // 2
  'Cylinder',    // 3
  'Capsule',     // 4
  'Image',       // 5
  'Cone',        // 6
  'Ellipsoid',   // 7
  'Hex Prism',   // 8
  'Pyramid',     // 9
  'Text',        // 10
  'Group',       // 11
  'Curve',       // 12
];

export const CSG_OPS = ['Union', 'Subtract', 'Intersect', 'Paint'];

export const SHAPE_HINTS = [
  'Size X = radius',
  'Size XYZ = half extents; Round softens edges',
  'Size X = ring radius, Y = tube radius',
  'Size X = radius, Y = half height',
  'Size X = radius, Y = half length',
  'Size X/Y = width/height, Z = half thickness; Round softens edges',
  'Size X = base radius, Y = half height; Round softens edges',
  'Size XYZ = ellipsoid radii along X, Y, Z',
  'Size X = hex radius, Y = half height; Round softens edges',
  'Size X = half base width, Y = height',
  '3D extruded text: Size X/Y = width/height, Z = half thickness',
  'Group container: transforms & combines child shapes together',
  'Bezier Curve tube: drag orange P0/P1/P2 handles in viewport or adjust radii',
];

export const USED_AXES = [
  [0],       // Sphere
  [0, 1, 2], // Box
  [0, 1],    // Torus
  [0, 1],    // Cylinder
  [0, 1],    // Capsule
  [0, 1, 2], // Image
  [0, 1],    // Cone
  [0, 1, 2], // Ellipsoid
  [0, 1],    // Hex Prism
  [0, 1],    // Pyramid
  [0, 1, 2], // Text
  [0, 1, 2], // Group
  [0, 1, 2], // Curve
];

export const GROUND_MODES = [
  'Off',
  'Checkerboard',
  'Matte Studio',
  'Reflective Floor',
  'Shadow Catcher',
  'Studio Cyclorama',
];

let _uid = 1;
export const nextId = () => 's_' + (_uid++) + '_' + Math.random().toString(36).slice(2, 6);

export function createShape(overrides = {}) {
  const base = {
    id: nextId(),
    name: 'Shape',
    type: 0,
    op: 0,
    pos: [0, 0, 0],
    size: [0.5, 0.5, 0.5],
    rnd: 0,
    rot: [0, 0, 0],
    col: '#cccccc',
    k: 0,
    vis: true,
    locked: false,
    parentId: null,
    // PBR Material
    roughness: 0.45,
    metallic: 0.0,
    emission: 0.0,
    emissiveCol: '#ffaa44',
    transmission: 0.0,
    ior: 1.5,
    sss: 0.0,
    clearcoat: 0.0,
    // Domain Modifiers
    mirror: [false, false, false],
    shell: 0.0,
    twist: 0.0,
    bend: 0.0,
    taper: 0.0,
    arrayMode: 0,     // 0: None, 1: Linear, 2: Radial
    arrayCount: 3,
    arraySpacing: 1.0,
    // Curve control points (local space) + per-point radii
    cp0: [-0.5, 0.0, 0.0],
    cp1: [0.0, 0.55, 0.0],
    cp2: [0.5, 0.0, 0.0],
    cr: [0.1, 0.14, 0.08],
    // Image / Text / Decal
    img: 0,
    tex: false,
    text: 'RAYFIELD',
    dec: null,
    dm: 0,
    dt: 1,
    da: 1,
  };
  const s = Object.assign(base, overrides);
  s.pos = [...(s.pos || [0, 0, 0])];
  s.size = [...(s.size || [0.5, 0.5, 0.5])];
  s.rot = [...(s.rot || [0, 0, 0])];
  s.mirror = [...(s.mirror || [false, false, false])];
  s.cp0 = [...(s.cp0 || [-0.5, 0, 0])];
  s.cp1 = [...(s.cp1 || [0, 0.55, 0])];
  s.cp2 = [...(s.cp2 || [0.5, 0, 0])];
  s.cr = [...(s.cr || [0.1, 0.14, 0.08])];
  return s;
}

export function defaultSettings() {
  return {
    renderMode: 'render', // 'model' | 'render'
    ortho: false,
    bounces: 4,
    maxSamples: 512,
    az: 40,
    el: 45,
    sunI: 3.0,
    sunColor: '#fff4e0',
    sky: 1.0,
    groundMode: 1, // 0: Off, 1: Checker, 2: Matte, 3: Reflective, 4: Shadow Catcher, 5: Studio Cyclorama
    groundColor: '#484c56',
    backdropColor: '#c9934c',
    scale: 0.75,
    interactivePreview: true,
    denoiser: false,
    // Camera / Lens
    fov: 38,
    dofAperture: 0.0,
    dofFocus: 5.2,
    // Point Light
    ptLightOn: false,
    ptLightPos: [-2.2, 2.2, 2.0],
    ptLightColor: '#ffaa55',
    ptLightIntensity: 6.0,
    // Viewport & Preferences
    theme: 'dark',
    autoSave: true,
    snapStep: 0.25,
    snapAngle: 15,
    exportRes: 128,
    showGizmos: true,
    showGrid: true,
  };
}

export function defaultCamera() {
  return {
    yaw: 0.78,
    pitch: 0.34,
    dist: 5.2,
    target: [0, 0, 0],
  };
}

export function presetCSGCube() {
  return {
    ops: [
      createShape({ name: 'Cube', type: 1, size: [0.8, 0.8, 0.8], rnd: 0.06, col: '#d8704a', roughness: 0.35 }),
      createShape({ name: 'Sphere Trim', type: 0, op: 2, size: [1.05, 0.5, 0.5], k: 0.1, col: '#d8704a', roughness: 0.35 }),
      createShape({ name: 'Hole X', type: 3, op: 1, size: [0.35, 1.2, 0.5], rot: [0, 0, 90], k: 0.05, col: '#2b303a', roughness: 0.5 }),
      createShape({ name: 'Hole Y', type: 3, op: 1, size: [0.35, 1.2, 0.5], k: 0.05, col: '#2b303a', roughness: 0.5 }),
      createShape({ name: 'Gold Ring', type: 2, size: [1.3, 0.075, 0.5], col: '#e8b954', roughness: 0.18, metallic: 0.92 }),
    ],
    cam: defaultCamera(),
  };
}

export function presetStudioGlass() {
  return {
    ops: [
      createShape({ name: 'Pedestal', type: 3, pos: [0, -0.75, 0], size: [1.4, 0.25, 0.5], col: '#2a2e38', roughness: 0.25, metallic: 0.2 }),
      createShape({ name: 'Glass Orb', type: 0, pos: [0, 0.15, 0], size: [0.65, 0.5, 0.5], col: '#dff4ff', roughness: 0.04, transmission: 0.92, ior: 1.48 }),
      createShape({ name: 'Core Glow', type: 0, pos: [0, 0.15, 0], size: [0.22, 0.5, 0.5], col: '#ffaa44', emission: 5.5, emissiveCol: '#ff9933' }),
      createShape({ name: 'Orbiting Pillars', type: 8, pos: [1.1, -0.1, 0], size: [0.14, 0.45, 0.5], rnd: 0.02, col: '#c8d2de', roughness: 0.2, metallic: 0.85, arrayMode: 2, arrayCount: 6, arraySpacing: 0 }),
    ],
    cam: { yaw: 0.65, pitch: 0.3, dist: 5.0, target: [0, -0.1, 0] },
  };
}

export function presetArchitectural() {
  const gId = nextId();
  return {
    ops: [
      createShape({ id: gId, name: 'Archway Group', type: 11, pos: [0, 0, 0], op: 0 }),
      createShape({ name: 'Base Wall', type: 1, parentId: gId, pos: [0, -0.1, 0], size: [1.2, 0.9, 0.35], rnd: 0.03, col: '#dfd6c7', roughness: 0.65 }),
      createShape({ name: 'Arch Cutout', type: 4, parentId: gId, op: 1, pos: [0, -0.45, 0], size: [0.48, 0.38, 0.5], k: 0.04, col: '#3a3f4a', roughness: 0.5 }),
      createShape({ name: 'Gold Trim', type: 2, parentId: gId, pos: [0, -0.05, 0.32], rot: [90, 0, 0], size: [0.54, 0.05, 0.5], col: '#e5a94c', roughness: 0.22, metallic: 0.88 }),
      createShape({ name: 'Twin Columns', type: 3, pos: [1.35, -0.05, 0.1], size: [0.18, 0.95, 0.5], col: '#e6dfd3', roughness: 0.5, mirror: [true, false, false] }),
      createShape({ name: 'Capitals', type: 9, pos: [1.35, 0.9, 0.1], size: [0.28, 0.35, 0.5], col: '#e5a94c', roughness: 0.25, metallic: 0.85, mirror: [true, false, false] }),
      createShape({ name: 'Dome', type: 0, pos: [0, 0.85, 0], size: [0.65, 0.5, 0.5], col: '#3c527a', roughness: 0.3, metallic: 0.35 }),
    ],
    cam: { yaw: 0.48, pitch: 0.24, dist: 5.8, target: [0, 0.1, 0] },
  };
}

export function presetBugCharacter() {
  return {
    ops: [
      // Segmented organic body with SSS + slight clearcoat
      createShape({ name: 'Body Lower', type: 7, pos: [0, -0.25, 0], size: [0.62, 0.44, 0.58], col: '#7da12f', roughness: 0.34, sss: 0.55, clearcoat: 0.35 }),
      createShape({ name: 'Body Mid', type: 7, pos: [0, 0.14, 0], size: [0.56, 0.34, 0.52], k: 0.14, col: '#90b83a', roughness: 0.34, sss: 0.55, clearcoat: 0.35 }),
      createShape({ name: 'Head', type: 7, pos: [0, 0.62, 0.04], size: [0.54, 0.48, 0.50], k: 0.18, col: '#a4ca44', roughness: 0.32, sss: 0.6, clearcoat: 0.35 }),
      // Paint CSG: soft warm belly highlight
      createShape({ name: 'Belly Paint', type: 0, op: 3, pos: [0, -0.32, 0.35], size: [0.36, 0.36, 0.36], k: 0.35, col: '#c7df6b', roughness: 0.3, sss: 0.65 }),
      // Snout / Mouth (tapered cylinder + hollow subtract)
      createShape({ name: 'Snout', type: 3, pos: [0, 0.32, 0.52], rot: [98, 0, 0], size: [0.16, 0.16, 0.5], taper: -0.45, k: 0.08, col: '#84a832', roughness: 0.34, sss: 0.5, clearcoat: 0.3 }),
      createShape({ name: 'Mouth Hole', type: 0, op: 1, pos: [0, 0.28, 0.66], size: [0.14, 0.14, 0.14], k: 0.04, col: '#2d3a12', roughness: 0.6 }),
      // Glossy glass drool droplet
      createShape({ name: 'Drool Drop', type: 12, pos: [0, 0.08, 0.62], cp0: [0, 0.16, 0], cp1: [0, 0.02, 0.02], cp2: [0, -0.14, 0], cr: [0.02, 0.035, 0.055], col: '#e8f7ff', roughness: 0.04, transmission: 0.9, ior: 1.38, clearcoat: 1.0 }),
      // Large expressive mirrored eyes + Paint iris + Paint pupil + Glossy cornea
      createShape({ name: 'Eyes Base', type: 0, pos: [0.27, 0.66, 0.40], size: [0.27, 0.27, 0.27], col: '#ff8a3d', roughness: 0.12, clearcoat: 0.95, sss: 0.35, mirror: [true, false, false] }),
      createShape({ name: 'Eye Glow Paint', type: 0, op: 3, pos: [0.27, 0.72, 0.56], size: [0.16, 0.16, 0.16], k: 0.18, col: '#ffe28a', roughness: 0.1, clearcoat: 1.0, mirror: [true, false, false] }),
      createShape({ name: 'Pupil Paint', type: 0, op: 3, pos: [0.24, 0.68, 0.66], size: [0.075, 0.075, 0.075], k: 0.02, col: '#141318', roughness: 0.04, clearcoat: 1.0, mirror: [true, false, false] }),
      // Curved Antennae (Mirror X)
      createShape({ name: 'Antennae', type: 12, pos: [0.16, 1.04, 0.06], cp0: [0, 0, 0], cp1: [0.08, 0.34, 0.06], cp2: [0.30, 0.28, 0.14], cr: [0.048, 0.035, 0.068], k: 0.06, col: '#a4ca44', roughness: 0.3, sss: 0.6, clearcoat: 0.35, mirror: [true, false, false] }),
      // Upper & Lower Curved Arms (Mirror X)
      createShape({ name: 'Upper Arms', type: 12, pos: [0.44, 0.18, 0.14], cp0: [0, 0, 0], cp1: [0.22, -0.18, 0.16], cp2: [0.38, 0.04, 0.28], cr: [0.05, 0.04, 0.055], k: 0.05, col: '#7da12f', roughness: 0.35, sss: 0.5, mirror: [true, false, false] }),
      createShape({ name: 'Lower Arms', type: 12, pos: [0.46, -0.12, 0.12], cp0: [0, 0, 0], cp1: [0.20, -0.16, 0.14], cp2: [0.36, 0.02, 0.24], cr: [0.05, 0.04, 0.055], k: 0.05, col: '#75992a', roughness: 0.35, sss: 0.5, mirror: [true, false, false] }),
      // Curved Legs (Mirror X)
      createShape({ name: 'Legs', type: 12, pos: [0.22, -0.60, 0.0], cp0: [0, 0, 0], cp1: [0.08, -0.22, -0.04], cp2: [0.14, -0.36, 0.12], cr: [0.055, 0.042, 0.05], k: 0.05, col: '#698b24', roughness: 0.38, sss: 0.4, mirror: [true, false, false] }),
      // Translucent Glass Wings (Mirror X)
      createShape({ name: 'Wings', type: 7, pos: [0.58, 0.52, -0.44], rot: [-18, -28, -32], size: [0.44, 0.18, 0.04], col: '#eef5ff', roughness: 0.12, transmission: 0.78, ior: 1.32, clearcoat: 0.9, mirror: [true, false, false] }),
    ],
    G: {
      groundMode: 5, // Studio Cyclorama
      backdropColor: '#c9934c',
      sunI: 3.4,
      az: 35,
      el: 48,
      sky: 0.95,
    },
    cam: { yaw: 0.38, pitch: 0.14, dist: 4.5, target: [0, 0.15, 0] },
  };
}

export class SceneStore {
  constructor() {
    const init = presetCSGCube();
    this.ops = init.ops;
    this.selId = this.ops[0]?.id || null;
    this.G = defaultSettings();
    this.cam = init.cam;
    this.mode = 'm'; // 'm' | 's' | 'r'
    this.listeners = new Set();
    this.dirtyFlags = { scene: true, render: true, ui: true };
  }

  get selectedIndex() {
    if (!this.selId) return -1;
    return this.ops.findIndex((o) => o.id === this.selId);
  }

  get selected() {
    const idx = this.selectedIndex;
    return idx >= 0 ? this.ops[idx] : null;
  }

  selectById(id) {
    this.selId = id || null;
    this.emit({ ui: true });
  }

  selectByIndex(idx) {
    this.selId = idx >= 0 && idx < this.ops.length ? this.ops[idx].id : null;
    this.emit({ ui: true });
  }

  subscribe(fn) {
    this.listeners.add(fn);
    return () => this.listeners.delete(fn);
  }

  emit(flags = { scene: true, render: true, ui: true }) {
    for (const fn of this.listeners) fn(flags);
  }

  snapshot() {
    return JSON.stringify({
      ops: this.ops,
      selId: this.selId,
      G: this.G,
      cam: this.cam,
    });
  }

  restore(jsonStr) {
    const data = typeof jsonStr === 'string' ? JSON.parse(jsonStr) : jsonStr;
    this.ops = (data.ops || []).map(createShape);
    this.selId = data.selId && this.ops.some((o) => o.id === data.selId)
      ? data.selId
      : (this.ops[0]?.id || null);
    if (data.G) Object.assign(this.G, defaultSettings(), data.G);
    if (data.cam) {
      Object.assign(this.cam, defaultCamera(), data.cam);
      this.cam.target = [...(this.cam.target || [0, 0, 0])];
    }
    this.emit({ scene: true, render: true, ui: true, resize: true });
  }
}
