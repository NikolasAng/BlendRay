// Binary & text mesh exporters: OBJ (vertex colored), STL (binary), GLB (glTF 2.0), and ZIP

export function toObj(m) {
  const L = ['# RayField SDF Modeler export'];
  for (let i = 0; i < m.nv; i++) {
    L.push(
      `v ${m.P[i * 3].toFixed(5)} ${m.P[i * 3 + 1].toFixed(5)} ${m.P[i * 3 + 2].toFixed(5)} ` +
      `${m.Col[i * 3].toFixed(3)} ${m.Col[i * 3 + 1].toFixed(3)} ${m.Col[i * 3 + 2].toFixed(3)}`
    );
  }
  for (let i = 0; i < m.T.length; i += 3) {
    L.push(`f ${m.T[i] + 1} ${m.T[i + 1] + 1} ${m.T[i + 2] + 1}`);
  }
  return new TextEncoder().encode(L.join('\n') + '\n');
}

export function toStl(m) {
  const nt = m.T.length / 3;
  const buf = new ArrayBuffer(84 + nt * 50);
  const dv = new DataView(buf);
  const hdr = new TextEncoder().encode('RayField Binary STL');
  new Uint8Array(buf, 0, hdr.length).set(hdr);
  dv.setUint32(80, nt, true);
  let p = 84;
  for (let t = 0; t < nt; t++) {
    const i0 = m.T[t * 3] * 3;
    const i1 = m.T[t * 3 + 1] * 3;
    const i2 = m.T[t * 3 + 2] * 3;
    const ax = m.P[i0], ay = m.P[i0 + 1], az = m.P[i0 + 2];
    const bx = m.P[i1], by = m.P[i1 + 1], bz = m.P[i1 + 2];
    const cx = m.P[i2], cy = m.P[i2 + 1], cz = m.P[i2 + 2];
    const ux = bx - ax, uy = by - ay, uz = bz - az;
    const wx = cx - ax, wy = cy - ay, wz = cz - az;
    let nx = uy * wz - uz * wy;
    let ny = uz * wx - ux * wz;
    let nz = ux * wy - uy * wx;
    const l = Math.hypot(nx, ny, nz) || 1;
    nx /= l; ny /= l; nz /= l;
    dv.setFloat32(p, nx, true); p += 4;
    dv.setFloat32(p, ny, true); p += 4;
    dv.setFloat32(p, nz, true); p += 4;
    dv.setFloat32(p, ax, true); p += 4;
    dv.setFloat32(p, ay, true); p += 4;
    dv.setFloat32(p, az, true); p += 4;
    dv.setFloat32(p, bx, true); p += 4;
    dv.setFloat32(p, by, true); p += 4;
    dv.setFloat32(p, bz, true); p += 4;
    dv.setFloat32(p, cx, true); p += 4;
    dv.setFloat32(p, cy, true); p += 4;
    dv.setFloat32(p, cz, true); p += 4;
    p += 2;
  }
  return new Uint8Array(buf);
}

/**
 * Compute smooth per-vertex normals for GLB export
 */
function computeNormals(P, T, nv) {
  const N = new Float32Array(nv * 3);
  for (let i = 0; i < T.length; i += 3) {
    const a = T[i] * 3, b = T[i + 1] * 3, c = T[i + 2] * 3;
    const ux = P[b] - P[a], uy = P[b + 1] - P[a + 1], uz = P[b + 2] - P[a + 2];
    const wx = P[c] - P[a], wy = P[c + 1] - P[a + 1], wz = P[c + 2] - P[a + 2];
    const nx = uy * wz - uz * wy;
    const ny = uz * wx - ux * wz;
    const nz = ux * wy - uy * wx;
    N[a] += nx; N[a + 1] += ny; N[a + 2] += nz;
    N[b] += nx; N[b + 1] += ny; N[b + 2] += nz;
    N[c] += nx; N[c + 1] += ny; N[c + 2] += nz;
  }
  for (let i = 0; i < nv; i++) {
    const x = N[i * 3], y = N[i * 3 + 1], z = N[i * 3 + 2];
    const l = Math.hypot(x, y, z) || 1;
    N[i * 3] = x / l; N[i * 3 + 1] = y / l; N[i * 3 + 2] = z / l;
  }
  return N;
}

/**
 * Export binary glTF 2.0 (.glb) with POSITION, NORMAL, COLOR_0 (linear RGB), and PBR material
 */
export function toGlb(m) {
  const posArr = new Float32Array(m.P);
  const normArr = computeNormals(m.P, m.T, m.nv);
  const colArr = new Float32Array(m.nv * 3);
  for (let i = 0; i < m.nv * 3; i++) {
    colArr[i] = Math.pow(Math.max(0, Math.min(1, m.Col[i])), 2.2);
  }
  const idxArr = new Uint32Array(m.T);

  const minP = [Infinity, Infinity, Infinity];
  const maxP = [-Infinity, -Infinity, -Infinity];
  for (let i = 0; i < m.nv; i++) {
    for (let a = 0; a < 3; a++) {
      const v = posArr[i * 3 + a];
      if (v < minP[a]) minP[a] = v;
      if (v > maxP[a]) maxP[a] = v;
    }
  }

  const posBytes = new Uint8Array(posArr.buffer);
  const normBytes = new Uint8Array(normArr.buffer);
  const colBytes = new Uint8Array(colArr.buffer);
  const idxBytes = new Uint8Array(idxArr.buffer);

  const binLen = posBytes.byteLength + normBytes.byteLength + colBytes.byteLength + idxBytes.byteLength;
  const binPad = (4 - (binLen % 4)) % 4;
  const totalBin = binLen + binPad;

  const gltf = {
    asset: { version: '2.0', generator: 'RayField SDF Modeler' },
    scene: 0,
    scenes: [{ nodes: [0] }],
    nodes: [{ mesh: 0, name: 'RayFieldModel' }],
    materials: [
      {
        name: 'RayFieldPBR',
        pbrMetallicRoughness: {
          baseColorFactor: [1, 1, 1, 1],
          metallicFactor: 0.1,
          roughnessFactor: 0.45,
        },
      },
    ],
    meshes: [
      {
        name: 'RayFieldMesh',
        primitives: [
          {
            attributes: { POSITION: 0, NORMAL: 1, COLOR_0: 2 },
            indices: 3,
            material: 0,
          },
        ],
      },
    ],
    buffers: [{ byteLength: totalBin }],
    bufferViews: [
      { buffer: 0, byteOffset: 0, byteLength: posBytes.byteLength, target: 34962 },
      { buffer: 0, byteOffset: posBytes.byteLength, byteLength: normBytes.byteLength, target: 34962 },
      { buffer: 0, byteOffset: posBytes.byteLength + normBytes.byteLength, byteLength: colBytes.byteLength, target: 34962 },
      { buffer: 0, byteOffset: posBytes.byteLength + normBytes.byteLength + colBytes.byteLength, byteLength: idxBytes.byteLength, target: 34963 },
    ],
    accessors: [
      { bufferView: 0, componentType: 5126, count: m.nv, type: 'VEC3', min: minP, max: maxP },
      { bufferView: 1, componentType: 5126, count: m.nv, type: 'VEC3' },
      { bufferView: 2, componentType: 5126, count: m.nv, type: 'VEC3' },
      { bufferView: 3, componentType: 5125, count: m.T.length, type: 'SCALAR' },
    ],
  };

  const jsonRaw = new TextEncoder().encode(JSON.stringify(gltf));
  const jsonPad = (4 - (jsonRaw.byteLength % 4)) % 4;
  const totalJson = jsonRaw.byteLength + jsonPad;

  const totalSize = 12 + 8 + totalJson + 8 + totalBin;
  const out = new ArrayBuffer(totalSize);
  const dv = new DataView(out);
  const u8 = new Uint8Array(out);

  // GLB Header
  dv.setUint32(0, 0x46546c67, true); // 'glTF'
  dv.setUint32(4, 2, true);          // version 2
  dv.setUint32(8, totalSize, true);

  // JSON Chunk
  dv.setUint32(12, totalJson, true);
  dv.setUint32(16, 0x4e4f534a, true); // 'JSON'
  u8.set(jsonRaw, 20);
  for (let i = 0; i < jsonPad; i++) u8[20 + jsonRaw.byteLength + i] = 0x20;

  // BIN Chunk
  const binChunkOff = 20 + totalJson;
  dv.setUint32(binChunkOff, totalBin, true);
  dv.setUint32(binChunkOff + 4, 0x004e4942, true); // 'BIN\0'
  let off = binChunkOff + 8;
  u8.set(posBytes, off); off += posBytes.byteLength;
  u8.set(normBytes, off); off += normBytes.byteLength;
  u8.set(colBytes, off); off += colBytes.byteLength;
  u8.set(idxBytes, off);

  return u8;
}

const CRC_TABLE = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    t[n] = c >>> 0;
  }
  return t;
})();

function crc32(b) {
  let c = 0xffffffff;
  for (let i = 0; i < b.length; i++) c = CRC_TABLE[(c ^ b[i]) & 255] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
}

export function packZip(files) {
  const enc = new TextEncoder();
  const parts = [];
  const cd = [];
  let off = 0;
  for (const f of files) {
    const nm = enc.encode(f.name);
    const c = crc32(f.data);
    const h = new DataView(new ArrayBuffer(30));
    h.setUint32(0, 0x04034b50, true);
    h.setUint16(4, 20, true);
    h.setUint16(10, 0, true);
    h.setUint16(12, 33, true);
    h.setUint32(14, c, true);
    h.setUint32(18, f.data.length, true);
    h.setUint32(22, f.data.length, true);
    h.setUint16(26, nm.length, true);

    const g = new DataView(new ArrayBuffer(46));
    g.setUint32(0, 0x02014b50, true);
    g.setUint16(4, 20, true);
    g.setUint16(6, 20, true);
    g.setUint16(14, 33, true);
    g.setUint32(16, c, true);
    g.setUint32(20, f.data.length, true);
    g.setUint32(24, f.data.length, true);
    g.setUint16(28, nm.length, true);
    g.setUint32(42, off, true);

    parts.push(h.buffer, nm, f.data);
    cd.push(g.buffer, nm);
    off += 30 + nm.length + f.data.length;
  }
  const cs = cd.reduce((s, x) => s + (x.byteLength ?? x.length), 0);
  const e = new DataView(new ArrayBuffer(22));
  e.setUint32(0, 0x06054b50, true);
  e.setUint16(8, files.length, true);
  e.setUint16(10, files.length, true);
  e.setUint32(12, cs, true);
  e.setUint32(16, off, true);
  return new Blob([...parts, ...cd, e.buffer], { type: 'application/zip' });
}
