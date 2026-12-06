import { describe, it, expect } from 'vitest';
import { SceneStore, createShape, presetArchitectural, presetBugCharacter } from '../src/state/store.js';
import { HistoryManager } from '../src/state/history.js';
import { flattenScene, packSceneData, DATA_TEX_WIDTH, OP_BEGIN_GROUP, OP_END_GROUP } from '../src/engine/dataTexture.js';
import { createCpuEvaluator, computeAnalyticalBounds } from '../src/export/sdfCpu.js';
import { toObj, toStl, toGlb, packZip } from '../src/export/formats.js';

describe('HistoryManager', () => {
  it('supports undo, redo, and batch coalescing', () => {
    const store = new SceneStore();
    const hist = new HistoryManager(store);
    const initialCount = store.ops.length;

    store.ops.push(createShape({ name: 'Extra Sphere', type: 0 }));
    hist.commit();
    expect(store.ops.length).toBe(initialCount + 1);
    expect(hist.canUndo()).toBe(true);

    hist.undo();
    expect(store.ops.length).toBe(initialCount);
    expect(hist.canRedo()).toBe(true);

    hist.redo();
    expect(store.ops.length).toBe(initialCount + 1);

    // Batch drag coalescing
    hist.beginBatch();
    store.ops[0].pos[0] = 0.5;
    store.ops[0].pos[0] = 1.25;
    hist.endBatch();
    hist.undo();
    expect(store.ops[0].pos[0]).toBe(0);
  });
});

describe('Scene Flattening & GPU Data Texture Packing', () => {
  it('expands CSG groups into BEGIN_GROUP and END_GROUP markers', () => {
    const preset = presetArchitectural();
    const flat = flattenScene(preset.ops);
    expect(flat.some((e) => e.kind === 'begin')).toBe(true);
    expect(flat.some((e) => e.kind === 'end')).toBe(true);

    const { data, count } = packSceneData(flat);
    expect(count).toBe(flat.length);
    const beginIdx = flat.findIndex((e) => e.kind === 'begin');
    const endIdx = flat.findIndex((e) => e.kind === 'end');
    expect(data[beginIdx * DATA_TEX_WIDTH * 4 + 3]).toBe(OP_BEGIN_GROUP);
    expect(data[endIdx * DATA_TEX_WIDTH * 4 + 3]).toBe(OP_END_GROUP);
  });

  it('packs >24 shapes without truncation up to 128', () => {
    const ops = Array.from({ length: 40 }, (_, i) =>
      createShape({ name: `S${i}`, type: 0, pos: [i * 0.1, 0, 0] })
    );
    const flat = flattenScene(ops);
    const { count } = packSceneData(flat);
    expect(count).toBe(40);
  });
});

describe('CPU SDF Evaluator & Analytical Bounds', () => {
  it('evaluates primitives, mirror, and shell modifiers accurately', () => {
    const sphere = createShape({ type: 0, pos: [2, 0, 0], size: [0.5, 0.5, 0.5], mirror: [true, false, false] });
    const f = createCpuEvaluator([sphere]);
    expect(f(2, 0, 0)).toBeCloseTo(-0.5, 4);
    expect(f(-2, 0, 0)).toBeCloseTo(-0.5, 4); // Mirrored twin on -X

    const bounds = computeAnalyticalBounds(f.flat);
    expect(bounds.lo[0]).toBeLessThan(-2.5);
    expect(bounds.hi[0]).toBeGreaterThan(2.5);
  });

  it('evaluates new primitives (Cone, Ellipsoid, Hex Prism, Pyramid, Curve) and Paint CSG', () => {
    for (const type of [6, 7, 8, 9]) {
      const s = createShape({ type, size: [0.6, 0.6, 0.6] });
      const f = createCpuEvaluator([s]);
      expect(f(0, 0, 0)).toBeLessThan(0);
      expect(f(5, 5, 5)).toBeGreaterThan(3);
    }

    // Curve primitive
    const curve = createShape({ type: 12, cp0: [-0.5, 0, 0], cp1: [0, 0.4, 0], cp2: [0.5, 0, 0], cr: [0.1, 0.15, 0.1] });
    const fc = createCpuEvaluator([curve]);
    expect(fc(-0.5, 0, 0)).toBeCloseTo(-0.1, 3);
    expect(fc(0, 0.2, 0)).toBeLessThan(0);

    // Paint CSG preserves geometry distance while changing color
    const base = createShape({ type: 0, size: [1, 1, 1], col: '#00ff00' });
    const paint = createShape({ type: 0, op: 3, pos: [0, 0, 1], size: [0.3, 0.3, 0.3], k: 0.1, col: '#ff0000' });
    const fp = createCpuEvaluator([base, paint]);
    expect(fp(0, 0, 1, true)).toBeCloseTo(0, 4);
    expect(fp.col[0]).toBeGreaterThan(0.9);
    expect(fp.col[1]).toBeLessThan(0.1);

    // Bug character preset packs cleanly
    const bug = presetBugCharacter();
    const { count } = packSceneData(flattenScene(bug.ops));
    expect(count).toBe(bug.ops.length);
  });
});

describe('Export Formats (OBJ, STL, GLB, ZIP)', () => {
  const triMesh = {
    nv: 3,
    P: [0, 0, 0, 1, 0, 0, 0, 1, 0],
    Col: [1, 0, 0, 0, 1, 0, 0, 0, 1],
    T: [0, 1, 2],
  };

  it('generates valid OBJ, binary STL, GLB 2.0, and ZIP', async () => {
    const objStr = new TextDecoder().decode(toObj(triMesh));
    expect(objStr).toContain('v 0.00000 0.00000 0.00000');
    expect(objStr).toContain('f 1 2 3');

    const stl = toStl(triMesh);
    expect(stl.byteLength).toBe(84 + 50);

    const glb = toGlb(triMesh);
    const dv = new DataView(glb.buffer, glb.byteOffset, glb.byteLength);
    expect(dv.getUint32(0, true)).toBe(0x46546c67); // 'glTF'
    expect(dv.getUint32(4, true)).toBe(2);          // version 2

    const z = packZip([
      { name: 'model.obj', data: toObj(triMesh) },
      { name: 'model.stl', data: stl },
      { name: 'model.glb', data: glb },
    ]);
    const zBuf = new Uint8Array(await z.arrayBuffer());
    expect(zBuf[0]).toBe(0x50); // 'P'
    expect(zBuf[1]).toBe(0x4b); // 'K'
  });
});
