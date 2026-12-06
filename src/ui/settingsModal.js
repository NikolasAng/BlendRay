// Tabbed Settings Modal matching RayField settingsUI mockup

import { h, sliderRow, selectEl, showToast } from './dom.js';
import { defaultSettings, GROUND_MODES } from '../state/store.js';
import { saveUserSettings } from '../state/persistence.js';

const TABS = [
  { id: 'general', label: 'General' },
  { id: 'viewport', label: 'Viewport & Grid' },
  { id: 'pathtracer', label: 'Path Tracer' },
  { id: 'export', label: 'Export & Mesh' },
  { id: 'shortcuts', label: 'Shortcuts' },
];

const SHORTCUTS = [
  ['Move Gizmo', 'W'],
  ['Scale Gizmo', 'E'],
  ['Rotate Gizmo', 'R'],
  ['Snap while dragging gizmo', 'Shift + Drag'],
  ['Orbit Camera', 'Left Drag'],
  ['Pan Camera', 'Right / Middle Drag'],
  ['Zoom Camera', 'Scroll Wheel'],
  ['Focus Selected Shape', 'F'],
  ['Front / Side / Top / Iso View', '1 / 3 / 7 / 0'],
  ['Undo / Redo', 'Ctrl+Z / Ctrl+Y'],
  ['Duplicate Selected', 'Ctrl+D'],
  ['Delete Selected', 'Delete / Backspace'],
  ['Toggle Inspector Panel', 'Tab'],
];

export class SettingsModal {
  constructor(store, actions) {
    this.store = store;
    this.actions = actions;
    this.activeTab = 'general';

    this.bg = document.getElementById('modal-bg');
    this.nav = document.getElementById('modal-nav');
    this.content = document.getElementById('modal-content');

    this.bg.addEventListener('click', (e) => {
      if (e.target === this.bg) this.close();
    });

    document.getElementById('btn-save-settings').onclick = () => {
      saveUserSettings(this.store.G);
      showToast('Settings saved.');
      this.close();
    };

    document.getElementById('btn-reset-settings').onclick = () => {
      Object.assign(this.store.G, defaultSettings());
      document.documentElement.dataset.theme = this.store.G.theme;
      this.store.emit({ scene: true, render: true, ui: true, resize: true });
      this.render();
      showToast('Settings reset to defaults.');
    };
  }

  open(tab = 'general') {
    this.activeTab = tab;
    this.bg.classList.add('open');
    this.render();
  }

  close() {
    this.bg.classList.remove('open');
  }

  render() {
    const G = this.store.G;
    this.nav.replaceChildren(
      ...TABS.map((t) =>
        h('button', {
          textContent: t.label,
          className: t.id === this.activeTab ? 'on' : '',
          onclick: () => {
            this.activeTab = t.id;
            this.render();
          },
        })
      )
    );

    this.content.replaceChildren();
    const emitRender = () => this.store.emit({ render: true, ui: true });
    const emitResize = () => this.store.emit({ render: true, ui: true, resize: true });

    if (this.activeTab === 'general') {
      const scales = [0.5, 0.75, 1.0];
      const scIdx = Math.max(0, scales.indexOf(G.scale));
      this.content.append(
        h('h2', { textContent: 'General Settings' }),
        h('div', { className: 'kv-row' },
          h('span', { textContent: 'Render Resolution' }),
          selectEl(['Res 50% (Fast)', 'Res 75% (Balanced)', 'Res 100% (Crisp)'], scIdx, (i) => {
            G.scale = scales[i];
            emitResize();
          })
        ),
        sliderRow('Max Samples', 32, 4096, 32, G.maxSamples, (v) => { G.maxSamples = v; emitRender(); }),
        sliderRow('Bounce Limit', 1, 8, 1, G.bounces, (v) => { G.bounces = v; emitRender(); }),
        h('div', { className: 'kv-row' },
          h('span', { textContent: 'Ground Plane' }),
          selectEl(GROUND_MODES, G.groundMode, (v) => { G.groundMode = v; emitRender(); })
        ),
        h('div', { className: 'kv-row' },
          h('span', { textContent: 'Auto-Save Scene JSON' }),
          h('input', {
            type: 'checkbox',
            checked: !!G.autoSave,
            onchange: (e) => { G.autoSave = e.target.checked; },
          })
        ),
        h('div', { className: 'kv-row' },
          h('span', { textContent: 'Export Mesh Quality' }),
          selectEl(['Draft (64)', 'Medium (128)', 'Fine (192)'], [64, 128, 192].indexOf(G.exportRes), (i) => {
            G.exportRes = [64, 128, 192][i];
            emitRender();
          })
        ),
        h('div', { className: 'kv-row' },
          h('span', { textContent: 'Theme' }),
          selectEl(['Dark Mode', 'Light Mode'], G.theme === 'light' ? 1 : 0, (i) => {
            G.theme = i === 1 ? 'light' : 'dark';
            document.documentElement.dataset.theme = G.theme;
          })
        )
      );
    } else if (this.activeTab === 'viewport') {
      this.content.append(
        h('h2', { textContent: 'Viewport & Snapping' }),
        h('div', { className: 'kv-row' },
          h('span', { textContent: 'Show Transform Gizmos' }),
          h('input', {
            type: 'checkbox',
            checked: !!G.showGizmos,
            onchange: (e) => { G.showGizmos = e.target.checked; emitRender(); },
          })
        ),
        sliderRow('Move Snap', 0.05, 1.0, 0.05, G.snapStep, (v) => { G.snapStep = v; }),
        sliderRow('Angle Snap', 5, 45, 5, G.snapAngle, (v) => { G.snapAngle = v; }),
        sliderRow('Camera FOV', 20, 85, 1, G.fov, (v) => { G.fov = v; emitRender(); })
      );
    } else if (this.activeTab === 'pathtracer') {
      this.content.append(
        h('h2', { textContent: 'Path Tracer & Denoising' }),
        h('div', { className: 'kv-row' },
          h('span', { textContent: 'Interactive Fast Preview while Dragging' }),
          h('input', {
            type: 'checkbox',
            checked: !!G.interactivePreview,
            onchange: (e) => { G.interactivePreview = e.target.checked; },
          })
        ),
        h('div', { className: 'kv-row' },
          h('span', { textContent: 'Edge-Aware Display Denoiser' }),
          h('input', {
            type: 'checkbox',
            checked: !!G.denoiser,
            onchange: (e) => { G.denoiser = e.target.checked; emitRender(); },
          })
        ),
        sliderRow('DoF Aperture', 0, 0.25, 0.005, G.dofAperture, (v) => { G.dofAperture = v; emitRender(); }),
        sliderRow('Focus Dist', 0.5, 15, 0.1, G.dofFocus, (v) => { G.dofFocus = v; emitRender(); })
      );
    } else if (this.activeTab === 'export') {
      this.content.append(
        h('h2', { textContent: 'Export & Mesh Pipeline' }),
        h('p', {
          className: 'hint',
          textContent: 'Mesh extraction runs off-thread in a Web Worker using Surface Nets with analytical bounding boxes and CPU decal baking.',
        }),
        h('div', { className: 'row' },
          h('button', { className: 'btn-primary', textContent: 'Export ZIP (OBJ + STL + GLB)', onclick: () => { this.close(); this.actions.exportMesh('zip'); } }),
          h('button', { textContent: 'Export GLB Only', onclick: () => { this.close(); this.actions.exportMesh('glb'); } }),
          h('button', { textContent: 'Save PNG Render', onclick: () => { this.close(); this.actions.savePng(); } })
        )
      );
    } else if (this.activeTab === 'shortcuts') {
      this.content.append(
        h('h2', { textContent: 'Keyboard & Mouse Shortcuts' }),
        ...SHORTCUTS.map(([desc, key]) =>
          h('div', { className: 'shortcut-row' }, h('span', { textContent: desc }), h('kbd', { textContent: key }))
        )
      );
    }
  }
}
