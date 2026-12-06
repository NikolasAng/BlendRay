// Right Inspector panel: Add Shapes, Operation Stack (with Groups), Selected Properties (Transform/PBR/Modifiers/Decal), Render & Environment, Export

import { h, sliderRow, selectEl } from './dom.js';
import {
  SHAPE_TYPES,
  CSG_OPS,
  SHAPE_HINTS,
  GROUND_MODES,
  MAX_SHAPES,
} from '../state/store.js';

export class InspectorUI {
  constructor(store, history, textures, actions) {
    this.store = store;
    this.history = history;
    this.textures = textures;
    this.actions = actions;

    this.listEl = document.getElementById('list');
    this.propsEl = document.getElementById('props');
    this.hintEl = document.getElementById('shape-hint');
    this.globEl = document.getElementById('glob');
    this.addEl = document.getElementById('add');

    this.buildAddButtons();
    this.buildRenderControls();
    this.wireCollapsibleHeaders();
  }

  wireCollapsibleHeaders() {
    document.querySelectorAll('.sec-hdr').forEach((hdr) => {
      hdr.addEventListener('click', () => {
        hdr.parentElement.classList.toggle('collapsed');
      });
    });
  }

  buildAddButtons() {
    const primIndices = [0, 1, 2, 3, 4, 6, 7, 8, 9, 12, 10, 11];
    this.addEl.replaceChildren(
      ...primIndices.map((t) =>
        h('button', {
          textContent: '+ ' + SHAPE_TYPES[t],
          onclick: () => this.actions.addShape(t),
        })
      ),
      h('button', {
        textContent: '+ Image (PNG)',
        onclick: () => this.actions.triggerImageUpload(),
      })
    );
  }

  buildRenderControls() {
    const G = this.store.G;
    const emitR = () => this.store.emit({ render: true });
    const commit = () => this.history.commit();

    this.globEl.replaceChildren(
      sliderRow('Bounces', 1, 8, 1, G.bounces, (v) => { G.bounces = v; emitR(); }, commit),
      sliderRow('Sun Angle', 0, 360, 1, G.az, (v) => { G.az = v; emitR(); }, commit),
      sliderRow('Sun Height', 2, 89, 1, G.el, (v) => { G.el = v; emitR(); }, commit),
      sliderRow('Sun Power', 0, 10, 0.1, G.sunI, (v) => { G.sunI = v; emitR(); }, commit),
      h('div', { className: 'row' },
        h('span', { className: 'hint', textContent: 'Sun Tint' }),
        h('input', {
          type: 'color',
          value: G.sunColor,
          oninput: (e) => { G.sunColor = e.target.value; emitR(); },
        }),
        h('span', { className: 'hint', textContent: 'Ground' }),
        selectEl(GROUND_MODES, G.groundMode, (v) => { G.groundMode = v; emitR(); commit(); }, 'Ground Mode'),
        h('input', {
          type: 'color',
          value: G.groundMode === 5 ? (G.backdropColor || '#c9934c') : G.groundColor,
          title: G.groundMode === 5 ? 'Studio Backdrop Color' : 'Ground Color',
          oninput: (e) => {
            if (G.groundMode === 5) G.backdropColor = e.target.value;
            else G.groundColor = e.target.value;
            emitR();
          },
        })
      ),
      sliderRow('Sky Power', 0, 2.5, 0.05, G.sky, (v) => { G.sky = v; emitR(); }, commit),
      h('div', { className: 'row' },
        h('button', { textContent: '+ HDRI / Sky Image', onclick: () => this.actions.triggerEnvUpload() }),
        this.textures.hasEnv
          ? h('button', { textContent: 'Clear Sky', onclick: () => this.actions.clearEnv() })
          : null
      ),
      h('div', { className: 'sub-hdr', textContent: 'Point Light' }),
      h('div', { className: 'row' },
        h('label', { className: 'row' },
          h('input', {
            type: 'checkbox',
            checked: !!G.ptLightOn,
            onchange: (e) => { G.ptLightOn = e.target.checked; emitR(); commit(); },
          }),
          'Enable Point Light'
        ),
        h('input', {
          type: 'color',
          value: G.ptLightColor,
          oninput: (e) => { G.ptLightColor = e.target.value; emitR(); },
        })
      ),
      sliderRow('Light Power', 0, 25, 0.5, G.ptLightIntensity, (v) => { G.ptLightIntensity = v; emitR(); }, commit),
      sliderRow('Light X', -6, 6, 0.1, G.ptLightPos[0], (v) => { G.ptLightPos[0] = v; emitR(); }, commit),
      sliderRow('Light Y', -1, 8, 0.1, G.ptLightPos[1], (v) => { G.ptLightPos[1] = v; emitR(); }, commit),
      sliderRow('Light Z', -6, 6, 0.1, G.ptLightPos[2], (v) => { G.ptLightPos[2] = v; emitR(); }, commit),
      h('div', { className: 'sub-hdr', textContent: 'Camera & Lens' }),
      sliderRow('FOV', 20, 85, 1, G.fov, (v) => { G.fov = v; emitR(); }, commit),
      sliderRow('DoF Aper', 0, 0.25, 0.005, G.dofAperture, (v) => { G.dofAperture = v; emitR(); }, commit),
      sliderRow('Focus Dist', 0.5, 15, 0.1, G.dofFocus, (v) => { G.dofFocus = v; emitR(); }, commit)
    );
  }

  renderList() {
    const ops = this.store.ops;
    const selId = this.store.selId;
    this.listEl.replaceChildren();

    const groups = new Set(ops.filter((o) => o.type === 11).map((o) => o.id));

    ops.forEach((o, i) => {
      const isChild = !!(o.parentId && groups.has(o.parentId));
      const isGroup = o.type === 11;
      const btn = (txt, fn, title) =>
        h('button', {
          textContent: txt,
          title,
          'aria-label': title,
          onclick: (e) => {
            e.stopPropagation();
            fn();
          },
        });

      const opTag = isGroup ? 'Group' : CSG_OPS[o.op];
      this.listEl.append(
        h('div', { className: 'it' + (o.id === selId ? ' on' : '') + (isChild ? ' child' : '') },
          btn(o.vis ? '●' : '○', () => {
            o.vis = !o.vis;
            this.history.commit();
            this.store.emit({ scene: true, render: true, ui: true });
          }, 'Toggle visibility'),
          h('button', {
            className: 'n',
            textContent: (isGroup ? '📁 ' : '') + o.name,
            onclick: () => this.store.selectById(o.id),
          }),
          h('span', { className: 'badge', textContent: opTag }),
          btn(o.locked ? '🔒' : '🔓', () => {
            o.locked = !o.locked;
            this.store.emit({ ui: true });
          }, o.locked ? 'Unlock' : 'Lock'),
          btn('↑', () => {
            if (i > 0) {
              [ops[i - 1], ops[i]] = [ops[i], ops[i - 1]];
              this.history.commit();
              this.store.emit({ scene: true, render: true, ui: true });
            }
          }, 'Move up'),
          btn('↓', () => {
            if (i < ops.length - 1) {
              [ops[i + 1], ops[i]] = [ops[i], ops[i + 1]];
              this.history.commit();
              this.store.emit({ scene: true, render: true, ui: true });
            }
          }, 'Move down'),
          btn('⧉', () => this.actions.duplicateById(o.id), 'Duplicate'),
          btn('✕', () => this.actions.deleteById(o.id), 'Delete')
        )
      );
    });
  }

  renderProps() {
    const o = this.store.selected;
    this.propsEl.replaceChildren();
    this.hintEl.textContent = o ? SHAPE_HINTS[o.type] || '' : 'Select a shape in the viewport or stack.';
    if (!o) return;

    const emitS = () => this.store.emit({ scene: true, render: true });
    const commit = () => this.history.commit();

    // Name + Type + CSG Op + Color
    const canChangeType = o.type !== 5 && o.type !== 10 && o.type !== 11 && o.type !== 12;
    const typeOptions = canChangeType
      ? SHAPE_TYPES.map((n, idx) => ({ n, idx })).filter((x) => x.idx !== 5 && x.idx !== 10 && x.idx !== 11 && x.idx !== 12)
      : [{ n: SHAPE_TYPES[o.type], idx: o.type }];

    const typeSel = h(
      'select',
      {
        disabled: !canChangeType,
        onchange: (e) => {
          o.type = parseInt(e.target.value, 10);
          commit();
          this.store.emit({ scene: true, render: true, ui: true });
        },
      },
      ...typeOptions.map((x) =>
        h('option', { value: x.idx, textContent: x.n, selected: x.idx === o.type })
      )
    );

    this.propsEl.append(
      h('input', {
        type: 'text',
        value: o.name,
        oninput: (e) => {
          o.name = e.target.value;
          this.renderList();
        },
        onchange: commit,
      }),
      h('div', { className: 'row' },
        typeSel,
        selectEl(CSG_OPS, o.op, (v) => {
          o.op = v;
          commit();
          this.store.emit({ scene: true, render: true, ui: true });
        }, 'CSG Operation'),
        o.type !== 11
          ? h('input', {
              type: 'color',
              value: o.col,
              title: 'Base Color',
              oninput: (e) => { o.col = e.target.value; emitS(); },
              onchange: commit,
            })
          : null
      )
    );

    // Parent Group selector (if groups exist and this isn't a group)
    const groups = this.store.ops.filter((g) => g.type === 11 && g.id !== o.id);
    if (groups.length && o.type !== 11) {
      const grpSel = h(
        'select',
        {
          onchange: (e) => {
            o.parentId = e.target.value || null;
            commit();
            this.store.emit({ scene: true, render: true, ui: true });
          },
        },
        h('option', { value: '', textContent: 'Group: None (Root)', selected: !o.parentId }),
        ...groups.map((g) =>
          h('option', { value: g.id, textContent: 'Group: ' + g.name, selected: o.parentId === g.id })
        )
      );
      this.propsEl.append(grpSel);
    }

    // 3D Text input
    if (o.type === 10) {
      this.propsEl.append(
        h('div', { className: 'row' },
          h('input', {
            type: 'text',
            value: o.text || 'RAYFIELD',
            placeholder: '3D Text...',
            style: 'flex:1',
            onchange: async (e) => {
              o.text = e.target.value || 'RAYFIELD';
              await this.textures.setText(o.text, o.img);
              commit();
              emitS();
            },
          })
        )
      );
    }

    // Curve Radii & Control Points
    if (o.type === 12) {
      this.propsEl.append(
        h('div', { className: 'sub-hdr', textContent: 'Curve Stroke Radii (Drag P0/P1/P2 in Viewport)' }),
        sliderRow('Start R0', 0.01, 0.6, 0.005, o.cr[0], (v) => { o.cr[0] = v; emitS(); }, commit),
        sliderRow('Mid R1', 0.01, 0.6, 0.005, o.cr[1], (v) => { o.cr[1] = v; emitS(); }, commit),
        sliderRow('End R2', 0.01, 0.6, 0.005, o.cr[2], (v) => { o.cr[2] = v; emitS(); }, commit)
      );
    }

    // Transform
    this.propsEl.append(h('div', { className: 'sub-hdr', textContent: 'Transform' }));
    ['X', 'Y', 'Z'].forEach((ax, i) =>
      this.propsEl.append(sliderRow('Move ' + ax, -5, 5, 0.01, o.pos[i], (v) => { o.pos[i] = v; emitS(); }, commit))
    );
    if (o.type !== 11 && o.type !== 12) {
      ['X', 'Y', 'Z'].forEach((ax, i) =>
        this.propsEl.append(sliderRow('Size ' + ax, 0.01, 3, 0.01, o.size[i], (v) => { o.size[i] = v; emitS(); }, commit))
      );
    }
    ['X', 'Y', 'Z'].forEach((ax, i) =>
      this.propsEl.append(sliderRow('Rotate ' + ax, -180, 180, 1, o.rot[i], (v) => { o.rot[i] = v; emitS(); }, commit))
    );
    if (o.type !== 11) {
      this.propsEl.append(sliderRow('Round', 0, 0.5, 0.01, o.rnd || 0, (v) => { o.rnd = v; emitS(); }, commit));
    }
    this.propsEl.append(sliderRow('Blend (k)', 0, 0.8, 0.01, o.k || 0, (v) => { o.k = v; emitS(); }, commit));

    if (o.type === 11) return; // Groups only need transform + blend

    if (o.type === 5) {
      this.propsEl.append(
        h('label', { className: 'row hint' },
          h('input', {
            type: 'checkbox',
            checked: !!o.tex,
            onchange: (e) => { o.tex = e.target.checked; emitS(); commit(); },
          }),
          'Use PNG colors (tints with color picker)'
        )
      );
    }

    // PBR Material
    this.propsEl.append(
      h('div', { className: 'sub-hdr', textContent: 'PBR Material' }),
      sliderRow('Roughness', 0.02, 1.0, 0.01, o.roughness ?? 0.45, (v) => { o.roughness = v; emitS(); }, commit),
      sliderRow('Metallic', 0, 1.0, 0.01, o.metallic ?? 0, (v) => { o.metallic = v; emitS(); }, commit),
      sliderRow('Clearcoat', 0, 1.0, 0.01, o.clearcoat ?? 0, (v) => { o.clearcoat = v; emitS(); }, commit),
      sliderRow('Subsurface', 0, 1.0, 0.01, o.sss ?? 0, (v) => { o.sss = v; emitS(); }, commit),
      sliderRow('Glass', 0, 1.0, 0.01, o.transmission ?? 0, (v) => { o.transmission = v; emitS(); }, commit),
      (o.transmission || 0) > 0.01
        ? sliderRow('IOR', 1.0, 2.5, 0.01, o.ior ?? 1.5, (v) => { o.ior = v; emitS(); }, commit)
        : null,
      sliderRow('Emission', 0, 15, 0.1, o.emission ?? 0, (v) => { o.emission = v; emitS(); }, commit),
      (o.emission || 0) > 0.01
        ? h('div', { className: 'row' },
            h('span', { className: 'hint', textContent: 'Emission Color' }),
            h('input', {
              type: 'color',
              value: o.emissiveCol || '#ffaa44',
              oninput: (e) => { o.emissiveCol = e.target.value; emitS(); },
              onchange: commit,
            })
          )
        : null
    );

    // Domain Modifiers
    this.propsEl.append(
      h('div', { className: 'sub-hdr', textContent: 'Domain Modifiers' }),
      h('div', { className: 'row' },
        h('span', { className: 'hint', textContent: 'Mirror:' }),
        ...['X', 'Y', 'Z'].map((ax, i) =>
          h('label', { className: 'row hint' },
            h('input', {
              type: 'checkbox',
              checked: !!o.mirror?.[i],
              onchange: (e) => {
                o.mirror[i] = e.target.checked;
                commit();
                emitS();
              },
            }),
            ax
          )
        )
      ),
      sliderRow('Shell', 0, 0.35, 0.005, o.shell || 0, (v) => { o.shell = v; emitS(); }, commit),
      sliderRow('Taper', -0.9, 0.9, 0.02, o.taper || 0, (v) => { o.taper = v; emitS(); }, commit),
      sliderRow('Twist', -3, 3, 0.05, o.twist || 0, (v) => { o.twist = v; emitS(); }, commit),
      sliderRow('Bend', -2, 2, 0.05, o.bend || 0, (v) => { o.bend = v; emitS(); }, commit),
      h('div', { className: 'row' },
        h('span', { className: 'hint', textContent: 'Array' }),
        selectEl(['None', 'Linear (X)', 'Radial (Y)'], o.arrayMode || 0, (v) => {
          o.arrayMode = v;
          commit();
          this.store.emit({ scene: true, render: true, ui: true });
        }, 'Array Mode')
      ),
      o.arrayMode > 0
        ? sliderRow('Count', 2, 12, 1, o.arrayCount || 3, (v) => { o.arrayCount = v; emitS(); }, commit)
        : null,
      o.arrayMode === 1
        ? sliderRow('Spacing', 0.2, 4.0, 0.05, o.arraySpacing ?? 1.0, (v) => { o.arraySpacing = v; emitS(); }, commit)
        : null
    );

    // Surface Decal
    this.propsEl.append(
      h('div', { className: 'sub-hdr', textContent: 'Surface Graphic (Decal)' }),
      h('div', { className: 'row' },
        h('button', {
          textContent: o.dec == null ? '+ Graphic (Image)' : 'Replace Graphic',
          onclick: () => this.actions.triggerDecalUpload(o),
        }),
        o.dec != null
          ? h('button', {
              textContent: 'Remove',
              onclick: () => {
                o.dec = null;
                commit();
                this.store.emit({ scene: true, render: true, ui: true });
              },
            })
          : null
      ),
      o.dec != null
        ? selectEl(['Planar', 'Box (Triplanar)', 'Cylinder Wrap', 'Sphere Wrap'], o.dm || 0, (v) => {
            o.dm = v;
            commit();
            this.store.emit({ scene: true, render: true, ui: true });
          }, 'Decal Mapping')
        : null,
      o.dec != null
        ? sliderRow('Tile', 0.25, 6, 0.05, o.dt || 1, (v) => { o.dt = v; emitS(); }, commit)
        : null,
      o.dec != null
        ? sliderRow('Strength', 0, 1, 0.01, o.da ?? 1, (v) => { o.da = v; emitS(); }, commit)
        : null
    );
  }

  refresh() {
    this.renderList();
    this.renderProps();
    this.buildRenderControls();
  }
}
