// Vista Scene: viewport 3D con camara orbital, seleccion y gizmo de movimiento.
// Dibuja el nivel (formato Crowbar) con proyeccion en perspectiva sobre un <canvas> 2D.
// Soporta texturas en caras, cilindros, esferas, capsulas y carga de mallas .obj.
//
//  Orbitar: boton derecho  (o Alt + izquierdo, o herramienta Mano)
//  Panear:  boton central  (o Shift + izquierdo con la Mano)
//  Zoom:    rueda
//  Mover:   clic en un objeto y arrastrar (suelo), o arrastrar una flecha del gizmo (eje)
//  Atajos:  Q mano · W mover · F enfocar · Supr borrar · Ctrl+D duplicar

const SceneView = (() => {
  let wrap, cv, ctx;
  let W = 0, H = 0, dpr = 1;

  const cam = { yaw: 0.75, pitch: 0.55, dist: 34, t: [0, 1, 0], fovDeg: 60 };
  const S = { tool: 'move', snap: true, snapSize: 0.5, wire: false };
  const NEAR = 0.05;
  const AXES = [
    { id: 'x', dir: [1, 0, 0], color: '#e5573f' },
    { id: 'y', dir: [0, 1, 0], color: '#6dc04f' },
    { id: 'z', dir: [0, 0, 1], color: '#4a90e2' }
  ];

  let frame = { items: [], gizmo: null };
  let drag = null;
  let queued = false;

  const texCache = new Map();
  const objCache = new Map();

  const add = (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]];
  const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
  const mul = (a, s) => [a[0] * s, a[1] * s, a[2] * s];
  const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
  const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
  const len = (a) => Math.hypot(a[0], a[1], a[2]);
  const norm = (a) => { const l = len(a) || 1; return [a[0] / l, a[1] / l, a[2] / l]; };

  function rotEulerDeg(p, rotDeg) {
    const r = rotDeg || [0, 0, 0];
    const rx = r[0] * Math.PI / 180;
    const ry = r[1] * Math.PI / 180;
    const rz = r[2] * Math.PI / 180;
    let [x, y, z] = p;

    let cx = Math.cos(rx), sx = Math.sin(rx);
    let y1 = y * cx - z * sx, z1 = y * sx + z * cx;
    y = y1; z = z1;

    let cy = Math.cos(ry), sy = Math.sin(ry);
    let x2 = x * cy + z * sy, z2 = -x * sy + z * cy;
    x = x2; z = z2;

    let cz = Math.cos(rz), sz = Math.sin(rz);
    let x3 = x * cz - y * sz, y3 = x * sz + y * cz;
    return [x3, y3, z];
  }

  function objToWorld(localP, o, center = [0, 0, 0]) {
    const sz = o.size || [1, 1, 1];
    const centered = [
      (localP[0] - center[0]) * sz[0],
      (localP[1] - center[1]) * sz[1],
      (localP[2] - center[2]) * sz[2]
    ];
    return add(o.pos || [0, 0, 0], rotEulerDeg(centered, o.rot));
  }

  function getObjCenter(o, mesh) {
    if (o && Number(o.mass) > 0 && mesh && mesh.bounds && mesh.bounds.center) {
      return mesh.bounds.center;
    }
    return [0, 0, 0];
  }

  function candidatePaths(rawPath) {
    const clean = String(rawPath || '').trim().replace(/^\.\//, '');
    if (!clean) return [];
    const list = [clean];
    if (!clean.startsWith('src/')) list.push(`src/${clean}`);
    else list.push(clean.slice(4));
    return [...new Set(list)];
  }

  function basis() {
    const cp = Math.cos(cam.pitch), sp = Math.sin(cam.pitch);
    const cy = Math.cos(cam.yaw), sy = Math.sin(cam.yaw);
    const eye = [cam.t[0] + cam.dist * cp * sy, cam.t[1] + cam.dist * sp, cam.t[2] + cam.dist * cp * cy];
    const f = norm(sub(cam.t, eye));
    const r = norm(cross(f, [0, 1, 0]));
    const u = cross(r, f);
    const focal = (H / 2) / Math.tan(cam.fovDeg * Math.PI / 360);
    return { eye, f, r, u, focal };
  }

  const toView = (p, B) => { const d = sub(p, B.eye); return [dot(d, B.r), dot(d, B.u), dot(d, B.f)]; };
  const toScreen = (v, B) => [W / 2 + (v[0] / v[2]) * B.focal, H / 2 - (v[1] / v[2]) * B.focal];

  function toNear(behind, front) {
    const t = (NEAR - behind[2]) / (front[2] - behind[2]);
    return [behind[0] + (front[0] - behind[0]) * t, behind[1] + (front[1] - behind[1]) * t, NEAR];
  }

  function seg(a, b, B) {
    let va = toView(a, B), vb = toView(b, B);
    if (va[2] < NEAR && vb[2] < NEAR) return null;
    if (va[2] < NEAR) va = toNear(va, vb);
    else if (vb[2] < NEAR) vb = toNear(vb, va);
    const sa = toScreen(va, B), sb = toScreen(vb, B);
    return [sa[0], sa[1], sb[0], sb[1]];
  }

  function poly(points, B) {
    const vs = points.map(p => toView(p, B));
    const out = [];
    for (let i = 0; i < vs.length; i++) {
      const a = vs[i], b = vs[(i + 1) % vs.length];
      const ain = a[2] >= NEAR, bin = b[2] >= NEAR;
      if (ain) out.push(a);
      if (ain !== bin) out.push(ain ? toNear(b, a) : toNear(a, b));
    }
    if (out.length < 3) return null;
    return out.map(v => toScreen(v, B));
  }

  function mimeFromPath(p) {
    const ext = (p.split('.').pop() || '').toLowerCase();
    if (ext === 'jpg' || ext === 'jpeg') return 'image/jpeg';
    if (ext === 'webp') return 'image/webp';
    return 'image/png';
  }

  function loadImageFromSrc(src, texPath) {
    const im = new Image();
    im.onload = () => {
      const maxDim = 256;
      const scale = Math.min(1, maxDim / Math.max(im.width || 1, im.height || 1));
      const tw = Math.max(1, Math.round((im.width || 1) * scale));
      const th = Math.max(1, Math.round((im.height || 1) * scale));
      const c = document.createElement('canvas');
      c.width = tw; c.height = th;
      const tctx = c.getContext('2d');
      tctx.drawImage(im, 0, 0, tw, th);
      const data = tctx.getImageData(0, 0, tw, th).data;
      texCache.set(texPath, { status: 'ready', data, w: tw, h: th });
      requestDraw();
    };
    im.onerror = () => {
      texCache.set(texPath, { status: 'error' });
    };
    im.src = src;
  }

  function getTexture(texPath) {
    if (!texPath || texPath === '-' || texPath.trim() === '') return null;
    const key = texPath.trim();
    const cached = texCache.get(key);
    if (cached) return cached.status === 'ready' ? cached : null;

    texCache.set(key, { status: 'loading' });
    (async () => {
      const candidates = candidatePaths(key);
      if (typeof EngineBridge !== 'undefined' && EngineBridge && typeof EngineBridge.fsReadBase64 === 'function') {
        for (const p of candidates) {
          const res = await EngineBridge.fsReadBase64(p);
          if (res && res.ok && res.base64) {
            loadImageFromSrc(`data:${mimeFromPath(p)};base64,${res.base64}`, key);
            return;
          }
        }
      }
      const fallback = candidates[0] || key;
      loadImageFromSrc(fallback.startsWith('/') || fallback.startsWith('http') ? fallback : `../${fallback}`, key);
    })();
    return null;
  }

  function parseObj(text) {
    const verts = [];
    const uvs = [];
    const tris = [];
    let min = [Infinity, Infinity, Infinity];
    let max = [-Infinity, -Infinity, -Infinity];

    const lines = text.split(/\r?\n/);
    for (const raw of lines) {
      const line = raw.trim();
      if (!line || line.startsWith('#')) continue;
      const parts = line.split(/\s+/);
      if (parts[0] === 'v' && parts.length >= 4) {
        const x = parseFloat(parts[1]) || 0;
        const y = parseFloat(parts[2]) || 0;
        const z = parseFloat(parts[3]) || 0;
        verts.push([x, y, z]);
        if (x < min[0]) min[0] = x; if (y < min[1]) min[1] = y; if (z < min[2]) min[2] = z;
        if (x > max[0]) max[0] = x; if (y > max[1]) max[1] = y; if (z > max[2]) max[2] = z;
      } else if (parts[0] === 'vt' && parts.length >= 3) {
        const u = parseFloat(parts[1]) || 0;
        const v = parseFloat(parts[2]) || 0;
        uvs.push([u, 1 - v]);
      } else if (parts[0] === 'f' && parts.length >= 4) {
        const faceVerts = [];
        for (let i = 1; i < parts.length; i++) {
          const tok = parts[i].split('/');
          let vi = parseInt(tok[0], 10);
          if (!Number.isFinite(vi)) continue;
          vi = vi < 0 ? verts.length + vi : vi - 1;
          const p = verts[vi] || [0, 0, 0];

          let ti = tok[1] ? parseInt(tok[1], 10) : NaN;
          let uv = [0, 0];
          if (Number.isFinite(ti)) {
            ti = ti < 0 ? uvs.length + ti : ti - 1;
            if (uvs[ti]) uv = uvs[ti];
          }
          faceVerts.push({ p, uv });
        }
        for (let i = 1; i + 1 < faceVerts.length; i++) {
          const a = faceVerts[0], b = faceVerts[i], c = faceVerts[i + 1];
          const e1 = sub(b.p, a.p), e2 = sub(c.p, a.p);
          const n = norm(cross(e1, e2));
          tris.push({ p: [a.p, b.p, c.p], uv: [a.uv, b.uv, c.uv], n });
        }
      }
    }

    if (!tris.length) return null;
    if (!Number.isFinite(min[0])) { min = [-0.5, -0.5, -0.5]; max = [0.5, 0.5, 0.5]; }
    const center = [
      (min[0] + max[0]) * 0.5,
      (min[1] + max[1]) * 0.5,
      (min[2] + max[2]) * 0.5
    ];
    return { tris, bounds: { min, max, center } };
  }

  function getObjMesh(modelPath) {
    if (!modelPath || modelPath.trim() === '' || modelPath.trim() === '-') return null;
    const key = modelPath.trim();
    if (!key.toLowerCase().endsWith('.obj')) return null;

    const cached = objCache.get(key);
    if (cached) return cached.status === 'ready' ? cached : null;

    objCache.set(key, { status: 'loading' });
    (async () => {
      const candidates = candidatePaths(key);
      if (typeof EngineBridge !== 'undefined' && EngineBridge && typeof EngineBridge.fsReadFile === 'function') {
        for (const p of candidates) {
          const res = await EngineBridge.fsReadFile(p);
          if (res && res.ok && typeof res.text === 'string') {
            const parsed = parseObj(res.text);
            if (parsed) {
              objCache.set(key, { status: 'ready', ...parsed });
              requestDraw();
              return;
            }
          }
        }
      }
      objCache.set(key, { status: 'error' });
    })();
    return null;
  }

  const FACES = [
    { n: [1, 0, 0],  v: [1, 3, 7, 5], uv: [[0,0],[1,0],[1,1],[0,1]] },
    { n: [-1, 0, 0], v: [0, 4, 6, 2], uv: [[0,0],[1,0],[1,1],[0,1]] },
    { n: [0, 1, 0],  v: [2, 3, 7, 6], uv: [[0,0],[1,0],[1,1],[0,1]] },
    { n: [0, -1, 0], v: [0, 4, 5, 1], uv: [[0,0],[1,0],[1,1],[0,1]] },
    { n: [0, 0, 1],  v: [4, 5, 7, 6], uv: [[0,0],[1,0],[1,1],[0,1]] },
    { n: [0, 0, -1], v: [0, 2, 3, 1], uv: [[0,0],[1,0],[1,1],[0,1]] }
  ];
  const EDGES = [[0,1],[2,3],[4,5],[6,7],[0,2],[1,3],[4,6],[5,7],[0,4],[1,5],[2,6],[3,7]];
  const LIGHT = norm([0.45, 0.85, 0.35]);

  function corners(o) {
    const sz = o.size || [1, 1, 1];
    const h = [sz[0] / 2, sz[1] / 2, sz[2] / 2];
    const hasRot = o.rot && (Math.abs(o.rot[0]) > 1e-4 || Math.abs(o.rot[1]) > 1e-4 || Math.abs(o.rot[2]) > 1e-4);
    const out = [];
    for (let i = 0; i < 8; i++) {
      const lp = [(i & 1) ? h[0] : -h[0], (i & 2) ? h[1] : -h[1], (i & 4) ? h[2] : -h[2]];
      out.push(add(o.pos, hasRot ? rotEulerDeg(lp, o.rot) : lp));
    }
    return out;
  }

  function toWorldLocal(o, lp) {
    const hasRot = o.rot && (Math.abs(o.rot[0]) > 1e-4 || Math.abs(o.rot[1]) > 1e-4 || Math.abs(o.rot[2]) > 1e-4);
    return add(o.pos, hasRot ? rotEulerDeg(lp, o.rot) : lp);
  }

  function buildCylinderGeo(o, segs = 16) {
    const sz = o.size || [1, 1, 1];
    const r = Math.max(0.05, Math.max(sz[0], sz[2]) * 0.5);
    const hh = Math.max(0.05, sz[1] * 0.5);
    const topRing = [];
    const botRing = [];
    for (let i = 0; i < segs; i++) {
      const a = (i / segs) * Math.PI * 2;
      const ca = Math.cos(a), sa = Math.sin(a);
      topRing.push(toWorldLocal(o, [ca * r, hh, sa * r]));
      botRing.push(toWorldLocal(o, [ca * r, -hh, sa * r]));
    }
    const topCenter = toWorldLocal(o, [0, hh, 0]);
    const botCenter = toWorldLocal(o, [0, -hh, 0]);
    return { topRing, botRing, topCenter, botCenter, segs };
  }

  function buildSphereGeo(o, rings = 10, segs = 16) {
    const sz = o.size || [1, 1, 1];
    const r = Math.max(0.05, Math.max(sz[0], sz[1], sz[2]) * 0.5);
    const grid = [];
    for (let ir = 0; ir <= rings; ir++) {
      const v = ir / rings;
      const phi = v * Math.PI;
      const sinPhi = Math.sin(phi);
      const cosPhi = Math.cos(phi);
      const row = [];
      for (let is = 0; is <= segs; is++) {
        const u = is / segs;
        const theta = u * Math.PI * 2;
        const x = r * sinPhi * Math.cos(theta);
        const y = r * cosPhi;
        const z = r * sinPhi * Math.sin(theta);
        const nLocal = norm([x, y, z]);
        row.push({
          p: toWorldLocal(o, [x, y, z]),
          n: norm(rotEulerDeg(nLocal, o.rot)),
          uv: [u, v]
        });
      }
      grid.push(row);
    }
    return { grid, rings, segs };
  }

  function buildCapsuleGeo(o, hemiRings = 5, segs = 16) {
    const sz = o.size || [1, 1, 1];
    const r = Math.max(0.05, Math.max(sz[0], sz[2]) * 0.5);
    const totalHalfH = Math.max(r, sz[1] * 0.5);
    const cylHalfH = Math.max(0.0, totalHalfH - r);
    const totalRings = hemiRings * 2;
    const grid = [];

    for (let ir = 0; ir <= totalRings; ir++) {
      const v = ir / totalRings;
      let phi, yOffset;
      if (ir <= hemiRings) {
        const t = ir / hemiRings;
        phi = t * (Math.PI * 0.5);
        yOffset = cylHalfH + r * Math.cos(phi);
      } else {
        const t = (ir - hemiRings) / hemiRings;
        phi = (Math.PI * 0.5) + t * (Math.PI * 0.5);
        yOffset = -cylHalfH + r * Math.cos(phi);
      }
      const sinPhi = Math.sin(phi);
      const cosPhi = Math.cos(phi);
      const row = [];
      for (let is = 0; is <= segs; is++) {
        const u = is / segs;
        const theta = u * Math.PI * 2;
        const x = r * sinPhi * Math.cos(theta);
        const z = r * sinPhi * Math.sin(theta);
        const nLocal = norm([x, cosPhi * r, z]);
        row.push({
          p: toWorldLocal(o, [x, yOffset, z]),
          n: norm(rotEulerDeg(nLocal, o.rot)),
          uv: [u, v]
        });
      }
      grid.push(row);
    }
    return { grid, rings: totalRings, segs };
  }

  function hashStr(s) { let h = 0; for (let i = 0; i < s.length; i++) h = (h * 31 + s.charCodeAt(i)) | 0; return Math.abs(h); }

  function baseColor(o) {
    if (o.type === 'spawn')    return { h: 150, s: 55, l: 46 };
    if (o.type === 'trigger')  return { h: 174, s: 60, l: 50 };
    if (o.type === 'cylinder') return { h: 36,  s: 75, l: 52 };
    if (o.type === 'sphere')   return { h: 205, s: 70, l: 54 };
    if (o.type === 'capsule')  return { h: 270, s: 62, l: 56 };
    return { h: 205 + (hashStr(o.texture || '') % 90) - 45, s: 16, l: 50 };
  }

  function drawGrid(B) {
    const N = 40;
    ctx.lineWidth = 1;
    for (let i = -N; i <= N; i++) {
      const major = i % 5 === 0;
      ctx.strokeStyle = major ? 'rgba(255,255,255,0.11)' : 'rgba(255,255,255,0.045)';
      let s = seg([i, 0, -N], [i, 0, N], B);
      if (s && i !== 0) { ctx.beginPath(); ctx.moveTo(s[0], s[1]); ctx.lineTo(s[2], s[3]); ctx.stroke(); }
      s = seg([-N, 0, i], [N, 0, i], B);
      if (s && i !== 0) { ctx.beginPath(); ctx.moveTo(s[0], s[1]); ctx.lineTo(s[2], s[3]); ctx.stroke(); }
    }
    const ax = seg([-N, 0, 0], [N, 0, 0], B);
    if (ax) { ctx.strokeStyle = 'rgba(229,87,63,0.55)'; ctx.beginPath(); ctx.moveTo(ax[0], ax[1]); ctx.lineTo(ax[2], ax[3]); ctx.stroke(); }
    const az = seg([0, 0, -N], [0, 0, N], B);
    if (az) { ctx.strokeStyle = 'rgba(74,144,226,0.55)'; ctx.beginPath(); ctx.moveTo(az[0], az[1]); ctx.lineTo(az[2], az[3]); ctx.stroke(); }
  }

  let layer = null, lctx = null, img = null, px = null, zbuf = null, idbuf = null;
  let RW = 0, RH = 0, rs = 1;

  function ensureLayer() {
    rs = Math.min(dpr, 2);
    RW = Math.max(1, Math.round(W * rs));
    RH = Math.max(1, Math.round(H * rs));
    layer = document.createElement('canvas');
    layer.width = RW; layer.height = RH;
    lctx = layer.getContext('2d');
    img = lctx.createImageData(RW, RH);
    px = img.data;
    zbuf = new Float32Array(RW * RH);
    idbuf = new Int32Array(RW * RH);
  }

  function clearLayer() { px.fill(0); zbuf.fill(0); idbuf.fill(-1); }

  function hsl2rgb(h, s, l) {
    s /= 100; l /= 100;
    const k = (n) => (n + h / 30) % 12;
    const a = s * Math.min(l, 1 - l);
    const f = (n) => l - a * Math.max(-1, Math.min(k(n) - 3, Math.min(9 - k(n), 1)));
    return [Math.round(f(0) * 255), Math.round(f(8) * 255), Math.round(f(4) * 255)];
  }

  function clipTriNear(verts3, uvs2, B) {
    const vs = verts3.map(p => toView(p, B));
    const inPoly = [];
    for (let i = 0; i < 3; i++) {
      const a = vs[i], b = vs[(i + 1) % 3];
      const uva = uvs2[i] || [0, 0], uvb = uvs2[(i + 1) % 3] || [0, 0];
      const ain = a[2] >= NEAR, bin = b[2] >= NEAR;
      if (ain) inPoly.push({ v: a, uv: uva });
      if (ain !== bin) {
        const t = (NEAR - a[2]) / (b[2] - a[2]);
        const iv = [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, NEAR];
        const iuv = [uva[0] + (uvb[0] - uva[0]) * t, uva[1] + (uvb[1] - uva[1]) * t];
        inPoly.push({ v: iv, uv: iuv });
      }
    }
    if (inPoly.length < 3) return null;
    const tris = [];
    for (let k = 1; k + 1 < inPoly.length; k++) {
      const p0 = inPoly[0], p1 = inPoly[k], p2 = inPoly[k + 1];
      const s0 = toScreen(p0.v, B), s1 = toScreen(p1.v, B), s2 = toScreen(p2.v, B);
      tris.push([
        [s0[0] * rs, s0[1] * rs, 1 / p0.v[2], p0.uv[0], p0.uv[1]],
        [s1[0] * rs, s1[1] * rs, 1 / p1.v[2], p1.uv[0], p1.uv[1]],
        [s2[0] * rs, s2[1] * rs, 1 / p2.v[2], p2.uv[0], p2.uv[1]]
      ]);
    }
    return tris;
  }

  function fillTri(p0, p1, p2, id, col, tex, shade) {
    let a = p0, b = p1, c = p2, t;
    if (a[1] > b[1]) { t = a; a = b; b = t; }
    if (a[1] > c[1]) { t = a; a = c; c = t; }
    if (b[1] > c[1]) { t = b; b = c; c = t; }
    const dyAC = c[1] - a[1];
    if (!(dyAC > 0)) return;

    const area = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]);
    const hasTex = Boolean(tex && Math.abs(area) > 1e-5);
    const invArea = hasTex ? 1 / area : 0;

    const y0 = Math.max(0, Math.ceil(a[1] - 0.5)), y1 = Math.min(RH - 1, Math.floor(c[1] - 0.5));
    for (let y = y0; y <= y1; y++) {
      const yc = y + 0.5;
      const tl = (yc - a[1]) / dyAC;
      let xl = a[0] + (c[0] - a[0]) * tl, zl = a[2] + (c[2] - a[2]) * tl, xr, zr;
      if (yc < b[1]) {
        const k = (yc - a[1]) / ((b[1] - a[1]) || 1);
        xr = a[0] + (b[0] - a[0]) * k; zr = a[2] + (b[2] - a[2]) * k;
      } else {
        const k = (yc - b[1]) / ((c[1] - b[1]) || 1);
        xr = b[0] + (c[0] - b[0]) * k; zr = b[2] + (c[2] - b[2]) * k;
      }
      if (xl > xr) { t = xl; xl = xr; xr = t; t = zl; zl = zr; zr = t; }
      const xs = Math.max(0, Math.ceil(xl - 0.5)), xe = Math.min(RW - 1, Math.floor(xr - 0.5));
      const dz = (zr - zl) / ((xr - xl) || 1);
      let z = zl + dz * (xs + 0.5 - xl);
      let idx = y * RW + xs;

      for (let x = xs; x <= xe; x++, idx++, z += dz) {
        if (z > zbuf[idx]) {
          zbuf[idx] = z;
          idbuf[idx] = id;
          const o = idx * 4;
          if (hasTex) {
            const xc = x + 0.5;
            const w1 = ((b[1] - c[1]) * (xc - c[0]) + (c[0] - b[0]) * (yc - c[1])) * invArea;
            const w2 = ((c[1] - a[1]) * (xc - c[0]) + (a[0] - c[0]) * (yc - c[1])) * invArea;
            const w0 = 1 - w1 - w2;
            const u = w0 * a[3] + w1 * b[3] + w2 * c[3];
            const v = w0 * a[4] + w1 * b[4] + w2 * c[4];
            const tx = Math.max(0, Math.min(tex.w - 1, Math.floor(((u % 1) + 1) % 1 * tex.w)));
            const ty = Math.max(0, Math.min(tex.h - 1, Math.floor(((v % 1) + 1) % 1 * tex.h)));
            const to = (ty * tex.w + tx) * 4;
            px[o]     = Math.min(255, Math.round(tex.data[to] * shade));
            px[o + 1] = Math.min(255, Math.round(tex.data[to + 1] * shade));
            px[o + 2] = Math.min(255, Math.round(tex.data[to + 2] * shade));
            px[o + 3] = 255;
          } else {
            px[o] = col[0]; px[o + 1] = col[1]; px[o + 2] = col[2]; px[o + 3] = 255;
          }
        }
      }
    }
  }

  function lineR(a, b, B, col, alpha) {
    let va = toView(a, B), vb = toView(b, B);
    if (va[2] < NEAR && vb[2] < NEAR) return;
    if (va[2] < NEAR) va = toNear(va, vb); else if (vb[2] < NEAR) vb = toNear(vb, va);
    const sa = toScreen(va, B), sb = toScreen(vb, B);
    const x0 = sa[0] * rs, y0 = sa[1] * rs, x1 = sb[0] * rs, y1 = sb[1] * rs;
    const z0 = 1 / va[2], z1 = 1 / vb[2];
    const n = Math.min(4000, Math.ceil(Math.max(Math.abs(x1 - x0), Math.abs(y1 - y0))));
    for (let k = 0; k <= n; k++) {
      const t = n ? k / n : 0;
      const x = Math.floor(x0 + (x1 - x0) * t), y = Math.floor(y0 + (y1 - y0) * t);
      if (x < 0 || y < 0 || x >= RW || y >= RH) continue;
      const idx = y * RW + x;
      if ((z0 + (z1 - z0) * t) * 1.002 < zbuf[idx]) continue;
      const o = idx * 4;
      if (px[o + 3] === 0) continue;
      px[o]     = px[o]     * (1 - alpha) + col[0] * alpha;
      px[o + 1] = px[o + 1] * (1 - alpha) + col[1] * alpha;
      px[o + 2] = px[o + 2] * (1 - alpha) + col[2] * alpha;
    }
  }

  function rasterObjMesh(o, i, B) {
    try {
      const mesh = getObjMesh(o.modelPath);
      if (!mesh || !Array.isArray(mesh.tris) || !mesh.tris.length) return false;
      const tex = getTexture(o.texture);
      const base = baseColor(o);
      const center = getObjCenter(o, mesh);

      for (const tri of mesh.tris) {
        if (!tri || !tri.p || tri.p.length < 3) continue;
        const w0 = objToWorld(tri.p[0], o, center);
        const w1 = objToWorld(tri.p[1], o, center);
        const w2 = objToWorld(tri.p[2], o, center);
        const wn = norm(rotEulerDeg(tri.n || [0, 1, 0], o.rot));
        const uvs = Array.isArray(tri.uv) ? tri.uv : [[0, 0], [0, 0], [0, 0]];
        const clipped = clipTriNear([w0, w1, w2], uvs, B);
        if (!clipped) continue;
        const shade = 0.5 + 0.5 * Math.abs(dot(wn, LIGHT));
        const col = hsl2rgb(base.h, base.s, base.l * shade);
        for (const ct of clipped) {
          fillTri(ct[0], ct[1], ct[2], i, col, tex, shade);
        }
      }
      return true;
    } catch (_) {
      return false;
    }
  }

  function rasterCylinder(o, i, B) {
    const g = buildCylinderGeo(o, 16);
    const base = baseColor(o);
    const tex = getTexture(o.texture);
    const topN = norm(rotEulerDeg([0, 1, 0], o.rot));
    const botN = norm(rotEulerDeg([0, -1, 0], o.rot));

    for (let k = 0; k < g.segs; k++) {
      const nk = (k + 1) % g.segs;
      const t0 = g.topRing[k], t1 = g.topRing[nk];
      const b0 = g.botRing[k], b1 = g.botRing[nk];
      const u0 = k / g.segs, u1 = (k + 1) / g.segs;

      const midTop = mul(add(t0, t1), 0.5);
      const sideN = norm(sub(midTop, o.pos));
      if (dot(sideN, sub(B.eye, midTop)) > 0) {
        const sShade = 0.5 + 0.5 * Math.max(0, dot(sideN, LIGHT));
        const sCol = hsl2rgb(base.h, base.s, base.l * sShade);
        const c1 = clipTriNear([b0, b1, t1], [[u0, 1], [u1, 1], [u1, 0]], B);
        if (c1) for (const ct of c1) fillTri(ct[0], ct[1], ct[2], i, sCol, tex, sShade);
        const c2 = clipTriNear([b0, t1, t0], [[u0, 1], [u1, 0], [u0, 0]], B);
        if (c2) for (const ct of c2) fillTri(ct[0], ct[1], ct[2], i, sCol, tex, sShade);
      }

      if (dot(topN, sub(B.eye, g.topCenter)) > 0) {
        const tShade = 0.5 + 0.5 * Math.max(0, dot(topN, LIGHT));
        const tCol = hsl2rgb(base.h, base.s, base.l * tShade);
        const tc = clipTriNear([g.topCenter, t0, t1], [[0.5, 0.5], [0.5 + Math.cos(u0 * 6.2832) * 0.5, 0.5 + Math.sin(u0 * 6.2832) * 0.5], [0.5 + Math.cos(u1 * 6.2832) * 0.5, 0.5 + Math.sin(u1 * 6.2832) * 0.5]], B);
        if (tc) for (const ct of tc) fillTri(ct[0], ct[1], ct[2], i, tCol, tex, tShade);
      }

      if (dot(botN, sub(B.eye, g.botCenter)) > 0) {
        const bShade = 0.5 + 0.5 * Math.max(0, dot(botN, LIGHT));
        const bCol = hsl2rgb(base.h, base.s, base.l * bShade);
        const bc = clipTriNear([g.botCenter, b1, b0], [[0.5, 0.5], [0.5 + Math.cos(u1 * 6.2832) * 0.5, 0.5 + Math.sin(u1 * 6.2832) * 0.5], [0.5 + Math.cos(u0 * 6.2832) * 0.5, 0.5 + Math.sin(u0 * 6.2832) * 0.5]], B);
        if (bc) for (const ct of bc) fillTri(ct[0], ct[1], ct[2], i, bCol, tex, bShade);
      }
    }
  }

  function rasterSurfaceGrid(g, o, i, B) {
    const base = baseColor(o);
    const tex = getTexture(o.texture);
    for (let ir = 0; ir < g.rings; ir++) {
      for (let is = 0; is < g.segs; is++) {
        const a = g.grid[ir][is];
        const b = g.grid[ir][is + 1];
        const c = g.grid[ir + 1][is + 1];
        const d = g.grid[ir + 1][is];

        const centerTri = mul(add(add(a.p, b.p), c.p), 1 / 3);
        const avgN = norm(add(add(a.n, b.n), c.n));
        if (dot(avgN, sub(B.eye, centerTri)) <= 0) continue;

        const shade = 0.5 + 0.5 * Math.max(0, dot(avgN, LIGHT));
        const col = hsl2rgb(base.h, base.s, base.l * shade);

        const c1 = clipTriNear([a.p, c.p, b.p], [a.uv, c.uv, b.uv], B);
        if (c1) for (const ct of c1) fillTri(ct[0], ct[1], ct[2], i, col, tex, shade);
        const c2 = clipTriNear([a.p, d.p, c.p], [a.uv, d.uv, c.uv], B);
        if (c2) for (const ct of c2) fillTri(ct[0], ct[1], ct[2], i, col, tex, shade);
      }
    }
  }

  function rasterCube(o, i, B) {
    if (rasterObjMesh(o, i, B)) return;
    if (o.type === 'cylinder') { rasterCylinder(o, i, B); return; }
    if (o.type === 'sphere')   { rasterSurfaceGrid(buildSphereGeo(o, 10, 16), o, i, B); return; }
    if (o.type === 'capsule')  { rasterSurfaceGrid(buildCapsuleGeo(o, 5, 16), o, i, B); return; }

    const c = corners(o);
    const base = baseColor(o);
    const tex = getTexture(o.texture);
    for (const f of FACES) {
      const localFc = [f.n[0] * o.size[0] / 2, f.n[1] * o.size[1] / 2, f.n[2] * o.size[2] / 2];
      const fc = add(o.pos, rotEulerDeg(localFc, o.rot));
      const wn = norm(rotEulerDeg(f.n, o.rot));
      if (dot(wn, sub(B.eye, fc)) <= 0) continue;
      const shade = 0.5 + 0.5 * Math.max(0, dot(wn, LIGHT));
      const col = hsl2rgb(base.h, base.s, base.l * shade);
      const fv = f.v.map(k => c[k]);
      const fuv = f.uv;
      const subTris = [[0, 1, 2], [0, 2, 3]];
      for (const st of subTris) {
        const clipped = clipTriNear([fv[st[0]], fv[st[1]], fv[st[2]]], [fuv[st[0]], fuv[st[1]], fuv[st[2]]], B);
        if (!clipped) continue;
        for (const ct of clipped) fillTri(ct[0], ct[1], ct[2], i, col, tex, shade);
      }
    }
  }

  function rasterEdges(o, B) {
    try {
      const mesh = getObjMesh(o.modelPath);
      if (mesh && Array.isArray(mesh.tris) && mesh.tris.length) {
        const center = getObjCenter(o, mesh);
        const limit = Math.min(mesh.tris.length, 2500);
        for (let k = 0; k < limit; k++) {
          const tri = mesh.tris[k];
          if (!tri || !tri.p || tri.p.length < 3) continue;
          const w0 = objToWorld(tri.p[0], o, center);
          const w1 = objToWorld(tri.p[1], o, center);
          const w2 = objToWorld(tri.p[2], o, center);
          lineR(w0, w1, B, [8, 10, 14], 0.35);
          lineR(w1, w2, B, [8, 10, 14], 0.35);
        }
        return;
      }
    } catch (_) {}

    if (o.type === 'cylinder') {
      const g = buildCylinderGeo(o, 16);
      for (let k = 0; k < g.segs; k++) {
        const nk = (k + 1) % g.segs;
        lineR(g.topRing[k], g.topRing[nk], B, [8, 10, 14], 0.45);
        lineR(g.botRing[k], g.botRing[nk], B, [8, 10, 14], 0.45);
        if (k % 2 === 0) lineR(g.topRing[k], g.botRing[k], B, [8, 10, 14], 0.4);
      }
      return;
    }

    if (o.type === 'sphere' || o.type === 'capsule') {
      const g = o.type === 'sphere' ? buildSphereGeo(o, 8, 14) : buildCapsuleGeo(o, 4, 14);
      for (let ir = 0; ir <= g.rings; ir += 2) {
        for (let is = 0; is < g.segs; is++) {
          lineR(g.grid[ir][is].p, g.grid[ir][is + 1].p, B, [8, 10, 14], 0.35);
        }
      }
      for (let is = 0; is < g.segs; is += 2) {
        for (let ir = 0; ir < g.rings; ir++) {
          lineR(g.grid[ir][is].p, g.grid[ir + 1][is].p, B, [8, 10, 14], 0.35);
        }
      }
      return;
    }

    const c = corners(o);
    for (const [a, b] of EDGES) lineR(c[a], c[b], B, [8, 10, 14], 0.45);
  }

  function drawOverlayObjMeshes(objs, sel, B) {
    for (let i = 0; i < objs.length; i++) {
      const o = objs[i];
      if (!o || !o.modelPath || !String(o.modelPath).toLowerCase().endsWith('.obj')) continue;
      const mesh = getObjMesh(o.modelPath);
      if (!mesh || !Array.isArray(mesh.tris) || !mesh.tris.length) continue;

      const center = getObjCenter(o, mesh);
      const isSel = (i === sel);
      ctx.save();
      ctx.strokeStyle = isSel ? '#F4FB26' : '#7dd3fc';
      ctx.lineWidth = isSel ? 1.6 : 1.0;

      const limit = Math.min(mesh.tris.length, 4000);
      ctx.beginPath();
      for (let k = 0; k < limit; k++) {
        const tri = mesh.tris[k];
        if (!tri || !tri.p || tri.p.length < 3) continue;
        const w0 = objToWorld(tri.p[0], o, center);
        const w1 = objToWorld(tri.p[1], o, center);
        const w2 = objToWorld(tri.p[2], o, center);

        const s01 = seg(w0, w1, B);
        if (s01) { ctx.moveTo(s01[0], s01[1]); ctx.lineTo(s01[2], s01[3]); }
        const s12 = seg(w1, w2, B);
        if (s12) { ctx.moveTo(s12[0], s12[1]); ctx.lineTo(s12[2], s12[3]); }
        const s20 = seg(w2, w0, B);
        if (s20) { ctx.moveTo(s20[0], s20[1]); ctx.lineTo(s20[2], s20[3]); }
      }
      ctx.stroke();
      ctx.restore();
    }
  }

  function strokeBox(o, B, color, width) {
    ctx.lineWidth = width;
    ctx.strokeStyle = color;
    if (o.type === 'cylinder') {
      const g = buildCylinderGeo(o, 16);
      for (let k = 0; k < g.segs; k++) {
        const nk = (k + 1) % g.segs;
        let s = seg(g.topRing[k], g.topRing[nk], B);
        if (s) { ctx.beginPath(); ctx.moveTo(s[0], s[1]); ctx.lineTo(s[2], s[3]); ctx.stroke(); }
        s = seg(g.botRing[k], g.botRing[nk], B);
        if (s) { ctx.beginPath(); ctx.moveTo(s[0], s[1]); ctx.lineTo(s[2], s[3]); ctx.stroke(); }
        if (k % 2 === 0) {
          s = seg(g.topRing[k], g.botRing[k], B);
          if (s) { ctx.beginPath(); ctx.moveTo(s[0], s[1]); ctx.lineTo(s[2], s[3]); ctx.stroke(); }
        }
      }
      return;
    }
    if (o.type === 'sphere' || o.type === 'capsule') {
      const g = o.type === 'sphere' ? buildSphereGeo(o, 8, 14) : buildCapsuleGeo(o, 4, 14);
      for (let ir = 0; ir <= g.rings; ir += 2) {
        for (let is = 0; is < g.segs; is++) {
          const s = seg(g.grid[ir][is].p, g.grid[ir][is + 1].p, B);
          if (s) { ctx.beginPath(); ctx.moveTo(s[0], s[1]); ctx.lineTo(s[2], s[3]); ctx.stroke(); }
        }
      }
      for (let is = 0; is < g.segs; is += 2) {
        for (let ir = 0; ir < g.rings; ir++) {
          const s = seg(g.grid[ir][is].p, g.grid[ir + 1][is].p, B);
          if (s) { ctx.beginPath(); ctx.moveTo(s[0], s[1]); ctx.lineTo(s[2], s[3]); ctx.stroke(); }
        }
      }
      return;
    }
    const c = corners(o);
    for (const [a, b] of EDGES) {
      const s = seg(c[a], c[b], B);
      if (s) { ctx.beginPath(); ctx.moveTo(s[0], s[1]); ctx.lineTo(s[2], s[3]); ctx.stroke(); }
    }
  }

  function fillBoxFaces(o, B, fill) {
    const c = corners(o);
    ctx.fillStyle = fill;
    for (const f of FACES) {
      const fc = add(o.pos, rotEulerDeg([f.n[0] * o.size[0] / 2, f.n[1] * o.size[1] / 2, f.n[2] * o.size[2] / 2], o.rot));
      const wn = norm(rotEulerDeg(f.n, o.rot));
      if (dot(wn, sub(B.eye, fc)) <= 0) continue;
      const p = poly(f.v.map(k => c[k]), B);
      if (!p) continue;
      ctx.beginPath(); ctx.moveTo(p[0][0], p[0][1]);
      for (let k = 1; k < p.length; k++) ctx.lineTo(p[k][0], p[k][1]);
      ctx.closePath(); ctx.fill();
    }
  }

  function boxPolys(o, B) {
    const out = [];
    if (o.type === 'cylinder') {
      const g = buildCylinderGeo(o, 16);
      const topP = poly(g.topRing, B);
      if (topP) out.push(topP);
      const botP = poly(g.botRing, B);
      if (botP) out.push(botP);
      for (let k = 0; k < g.segs; k++) {
        const nk = (k + 1) % g.segs;
        const sp = poly([g.botRing[k], g.botRing[nk], g.topRing[nk], g.topRing[k]], B);
        if (sp) out.push(sp);
      }
      return out;
    }
    if (o.type === 'sphere' || o.type === 'capsule') {
      const g = o.type === 'sphere' ? buildSphereGeo(o, 8, 12) : buildCapsuleGeo(o, 4, 12);
      for (let ir = 0; ir < g.rings; ir++) {
        for (let is = 0; is < g.segs; is++) {
          const qp = poly([g.grid[ir][is].p, g.grid[ir + 1][is].p, g.grid[ir + 1][is + 1].p, g.grid[ir][is + 1].p], B);
          if (qp) out.push(qp);
        }
      }
      return out;
    }
    const c = corners(o);
    for (const f of FACES) {
      const fc = add(o.pos, rotEulerDeg([f.n[0] * o.size[0] / 2, f.n[1] * o.size[1] / 2, f.n[2] * o.size[2] / 2], o.rot));
      const wn = norm(rotEulerDeg(f.n, o.rot));
      if (dot(wn, sub(B.eye, fc)) <= 0) continue;
      const p = poly(f.v.map(k => c[k]), B);
      if (p) out.push(p);
    }
    return out;
  }

  function drawLight(o, i, B, isSel, items) {
    const v = toView(o.pos, B);
    if (v[2] < NEAR) return;
    const s = toScreen(v, B);
    const r = Math.max(5, (0.45 * B.focal) / v[2]);
    const g = ctx.createRadialGradient(s[0], s[1], 0, s[0], s[1], r * 2.2);
    g.addColorStop(0, 'rgba(244,251,38,0.55)');
    g.addColorStop(1, 'rgba(244,251,38,0)');
    ctx.fillStyle = g;
    ctx.beginPath(); ctx.arc(s[0], s[1], r * 2.2, 0, Math.PI * 2); ctx.fill();
    ctx.fillStyle = '#F4FB26';
    ctx.beginPath(); ctx.arc(s[0], s[1], r * 0.45, 0, Math.PI * 2); ctx.fill();
    ctx.strokeStyle = isSel ? '#ffffff' : 'rgba(244,251,38,0.9)';
    ctx.lineWidth = isSel ? 2 : 1;
    ctx.beginPath(); ctx.arc(s[0], s[1], r, 0, Math.PI * 2); ctx.stroke();
    const circle = [];
    for (let k = 0; k < 12; k++) circle.push([s[0] + Math.cos(k / 12 * 6.2832) * r, s[1] + Math.sin(k / 12 * 6.2832) * r]);
    items.push({ i, kind: 'light', polys: [circle] });
  }

  function drawGizmo(B) {
    frame.gizmo = null;
    const o = Level.current;
    if (!o || S.tool !== 'move') return;
    const dist = len(sub(o.pos, B.eye));
    const L = dist * 0.13;
    const origin = o.pos;
    const out = {};
    ctx.lineCap = 'round';
    for (const a of AXES) {
      const tip = add(origin, mul(a.dir, L));
      const s = seg(origin, tip, B);
      if (!s) continue;
      out[a.id] = s;
      const active = drag && drag.kind === 'axis' && drag.axis === a.id;
      ctx.strokeStyle = a.color;
      ctx.fillStyle = a.color;
      ctx.lineWidth = active ? 5 : 3;
      ctx.beginPath(); ctx.moveTo(s[0], s[1]); ctx.lineTo(s[2], s[3]); ctx.stroke();
      ctx.beginPath(); ctx.arc(s[2], s[3], active ? 7 : 5, 0, Math.PI * 2); ctx.fill();
    }
    ctx.lineCap = 'butt';
    frame.gizmo = out;
  }

  function drawOrientation(B) {
    const cx = W - 54, cy = 56, R = 30;
    ctx.fillStyle = 'rgba(8,9,11,0.55)';
    ctx.beginPath(); ctx.arc(cx, cy, R + 12, 0, Math.PI * 2); ctx.fill();
    const list = AXES.map(a => ({ a, x: dot(a.dir, B.r), y: dot(a.dir, B.u), z: dot(a.dir, B.f) }))
                     .sort((p, q) => q.z - p.z);
    ctx.font = '600 10px "IBM Plex Mono", monospace';
    ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
    for (const it of list) {
      const x = cx + it.x * R, y = cy - it.y * R;
      ctx.strokeStyle = it.a.color; ctx.lineWidth = 2;
      ctx.beginPath(); ctx.moveTo(cx, cy); ctx.lineTo(x, y); ctx.stroke();
      ctx.fillStyle = it.a.color;
      ctx.beginPath(); ctx.arc(x, y, 7, 0, Math.PI * 2); ctx.fill();
      ctx.fillStyle = '#0b0c0e';
      ctx.fillText(it.a.id.toUpperCase(), x, y + 0.5);
    }
  }

  function draw() {
    queued = false;
    if (!ctx || W === 0 || H === 0) return;
    if (!img) ensureLayer();
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);

    const bg = ctx.createLinearGradient(0, 0, 0, H);
    bg.addColorStop(0, '#1c2028');
    bg.addColorStop(0.55, '#14171c');
    bg.addColorStop(1, '#0d0f12');
    ctx.fillStyle = bg;
    ctx.fillRect(0, 0, W, H);

    const B = basis();
    drawGrid(B);

    const objs = Level.objects;
    const items = [];
    const sel = Level.selected;

    if (!S.wire) {
      clearLayer();
      objs.forEach((o, i) => {
        if (o.type === 'light' || o.type === 'trigger') return;
        try { rasterCube(o, i, B); } catch (_) {}
      });
      objs.forEach((o) => {
        if (o.type === 'light' || o.type === 'trigger') return;
        try { rasterEdges(o, B); } catch (_) {}
      });
      lctx.putImageData(img, 0, 0);
      ctx.drawImage(layer, 0, 0, W, H);
    } else {
      objs.forEach((o, i) => {
        if (o.type === 'light') return;
        strokeBox(o, B, o.type === 'trigger' ? 'rgba(79,209,197,0.9)' : 'rgba(200,210,225,0.7)', 1);
        items.push({ i, kind: o.type === 'trigger' ? 'trigger' : 'box', polys: boxPolys(o, B) });
      });
    }

    drawOverlayObjMeshes(objs, sel, B);

    objs.forEach((o, i) => {
      if (o.type === 'trigger' && !S.wire) {
        fillBoxFaces(o, B, 'rgba(79,209,197,0.10)');
        strokeBox(o, B, 'rgba(79,209,197,0.9)', 1);
        items.push({ i, kind: 'trigger', polys: boxPolys(o, B) });
      } else if (o.type === 'spawn') {
        const top = [o.pos[0], o.pos[1] + o.size[1] / 2, o.pos[2]];
        const s = seg(top, [top[0], top[1] + 1.2, top[2]], B);
        if (s) { ctx.strokeStyle = '#3DDC97'; ctx.lineWidth = 2; ctx.beginPath(); ctx.moveTo(s[0], s[1]); ctx.lineTo(s[2], s[3]); ctx.stroke(); }
      } else if (o.type === 'light') {
        drawLight(o, i, B, i === sel, items);
      }
    });

    const so = Level.current;
    if (so && so.type !== 'light') strokeBox(so, B, '#F4FB26', 2);

    frame.items = items;
    drawGizmo(B);
    drawOrientation(B);
  }

  function requestDraw() {
    if (queued) return;
    queued = true;
    requestAnimationFrame(draw);
  }

  function inPoly(x, y, p) {
    let inside = false;
    for (let i = 0, j = p.length - 1; i < p.length; j = i++) {
      const xi = p[i][0], yi = p[i][1], xj = p[j][0], yj = p[j][1];
      if (((yi > y) !== (yj > y)) && (x < (xj - xi) * (y - yi) / (yj - yi) + xi)) inside = !inside;
    }
    return inside;
  }

  function pick(x, y) {
    const test = (pred) => {
      for (let k = frame.items.length - 1; k >= 0; k--) {
        const it = frame.items[k];
        if (pred(it) && it.polys.some(p => inPoly(x, y, p))) return it.i;
      }
      return -1;
    };
    const light = test(it => it.kind === 'light');
    if (light >= 0) return light;
    if (!S.wire && idbuf) {
      const rx = Math.floor(x * rs), ry = Math.floor(y * rs);
      if (rx >= 0 && ry >= 0 && rx < RW && ry < RH) {
        const id = idbuf[ry * RW + rx];
        if (id >= 0) return id;
      }
    }
    const box = test(it => it.kind === 'box');
    return box >= 0 ? box : test(it => it.kind === 'trigger');
  }

  function distToSeg(px, py, s) {
    const dx = s[2] - s[0], dy = s[3] - s[1];
    const l2 = dx * dx + dy * dy || 1;
    const t = Math.max(0, Math.min(1, ((px - s[0]) * dx + (py - s[1]) * dy) / l2));
    return Math.hypot(px - (s[0] + t * dx), py - (s[1] + t * dy));
  }

  function pickGizmo(x, y) {
    if (!frame.gizmo) return null;
    let best = null, bd = 9;
    for (const id of Object.keys(frame.gizmo)) {
      const d = distToSeg(x, y, frame.gizmo[id]);
      if (d < bd) { bd = d; best = id; }
    }
    return best;
  }

  function rayAt(mx, my, B) {
    const dx = (mx - W / 2) / B.focal, dy = (H / 2 - my) / B.focal;
    return { o: B.eye, d: norm(add(add(B.f, mul(B.r, dx)), mul(B.u, dy))) };
  }
  function rayPlane(ray, p0, n) {
    const den = dot(n, ray.d);
    if (Math.abs(den) < 1e-6) return null;
    const t = dot(n, sub(p0, ray.o)) / den;
    return t < 0 ? null : add(ray.o, mul(ray.d, t));
  }

  const snapV = (v) => (S.snap && S.snapSize > 0) ? Math.round(v / S.snapSize) * S.snapSize : v;

  function local(e) { const r = cv.getBoundingClientRect(); return [e.clientX - r.left, e.clientY - r.top]; }

  function onMouseDown(e) {
    const [mx, my] = local(e);
    cv.focus();
    const B = basis();
    const orbit = e.button === 2 || (e.button === 0 && (e.altKey || (S.tool === 'hand' && !e.shiftKey)));
    const pan = e.button === 1 || (e.button === 0 && S.tool === 'hand' && e.shiftKey);

    if (orbit || pan) {
      drag = { kind: orbit ? 'orbit' : 'pan', lx: mx, ly: my };
      e.preventDefault();
      return;
    }
    if (e.button !== 0) return;

    const g = pickGizmo(mx, my);
    const sel = Level.current;
    if (g && sel) {
      const axis = AXES.find(a => a.id === g);
      const n = norm(sub(B.f, mul(axis.dir, dot(B.f, axis.dir))));
      const hit = rayPlane(rayAt(mx, my, B), sel.pos, n);
      if (hit) {
        drag = { kind: 'axis', axis: g, dir: axis.dir, n, origin: sel.pos.slice(), t0: dot(sub(hit, sel.pos), axis.dir) };
        requestDraw();
        return;
      }
    }

    const i = pick(mx, my);
    Level.select(i);
    if (i >= 0 && S.tool === 'move') {
      const o = Level.objects[i];
      const hit = rayPlane(rayAt(mx, my, B), [0, o.pos[1], 0], [0, 1, 0]);
      if (hit) drag = { kind: 'plane', y: o.pos[1], off: [o.pos[0] - hit[0], o.pos[2] - hit[2]], index: i };
    }
    requestDraw();
  }

  function onMouseMove(e) {
    const [mx, my] = local(e);
    if (!drag) {
      const g = Level.current && S.tool === 'move' ? pickGizmo(mx, my) : null;
      cv.style.cursor = g ? 'pointer' : (S.tool === 'hand' ? 'grab' : 'default');
      return;
    }
    const B = basis();

    if (drag.kind === 'orbit') {
      cam.yaw -= (mx - drag.lx) * 0.006;
      cam.pitch = Math.max(-1.5, Math.min(1.5, cam.pitch + (my - drag.ly) * 0.006));
      drag.lx = mx; drag.ly = my;
    } else if (drag.kind === 'pan') {
      const k = cam.dist / B.focal;
      cam.t = add(cam.t, add(mul(B.r, -(mx - drag.lx) * k), mul(B.u, (my - drag.ly) * k)));
      drag.lx = mx; drag.ly = my;
    } else if (drag.kind === 'plane') {
      const hit = rayPlane(rayAt(mx, my, B), [0, drag.y, 0], [0, 1, 0]);
      const o = Level.objects[drag.index];
      if (hit && o) Level.update(drag.index, { pos: [snapV(hit[0] + drag.off[0]), o.pos[1], snapV(hit[2] + drag.off[1])] }, 'scene');
    } else if (drag.kind === 'axis') {
      const hit = rayPlane(rayAt(mx, my, B), drag.origin, drag.n);
      const o = Level.current;
      if (hit && o) {
        const t = dot(sub(hit, drag.origin), drag.dir) - drag.t0;
        const np = drag.origin.slice();
        const k = drag.axis === 'x' ? 0 : drag.axis === 'y' ? 1 : 2;
        np[k] = snapV(drag.origin[k] + t);
        Level.update(Level.selected, { pos: np }, 'scene');
      }
    }
    requestDraw();
  }

  function onMouseUp() {
    if (drag) { drag = null; requestDraw(); }
  }

  function onWheel(e) {
    e.preventDefault();
    cam.dist = Math.max(1.5, Math.min(400, cam.dist * (1 + Math.sign(e.deltaY) * 0.1)));
    requestDraw();
  }

  function focusSelected() {
    const o = Level.current;
    if (o) {
      cam.t = o.pos.slice();
      cam.dist = Math.max(6, Math.max(...o.size) * 2.6);
    } else {
      cam.t = [0, 1, 0];
      cam.dist = 34;
    }
    requestDraw();
  }

  function setTool(t) {
    S.tool = t;
    document.getElementById('tool-hand').classList.toggle('active', t === 'hand');
    document.getElementById('tool-move').classList.toggle('active', t === 'move');
    requestDraw();
  }

  function resize() {
    if (!wrap || !cv) return;
    const w = wrap.clientWidth, h = wrap.clientHeight;
    if (w === 0 || h === 0) return;
    dpr = window.devicePixelRatio || 1;
    W = w; H = h;
    cv.width = Math.round(w * dpr);
    cv.height = Math.round(h * dpr);
    cv.style.width = w + 'px';
    cv.style.height = h + 'px';
    ensureLayer();
    requestDraw();
  }

  function isTyping(e) {
    const t = e.target;
    return t && (t.tagName === 'INPUT' || t.tagName === 'TEXTAREA' || t.tagName === 'SELECT' || t.isContentEditable);
  }

  function sceneActive() {
    const p = document.getElementById('pane-scene');
    return p && p.classList.contains('active');
  }

  function onKey(e) {
    if (isTyping(e) || !sceneActive()) return;
    const k = e.key.toLowerCase();
    if ((e.ctrlKey || e.metaKey) && k === 'd') { e.preventDefault(); Level.duplicate(Level.selected); return; }
    if (e.ctrlKey || e.metaKey || e.altKey) return;
    if (k === 'q') setTool('hand');
    else if (k === 'w') setTool('move');
    else if (k === 'f') focusSelected();
    else if (k === 'delete' || k === 'backspace') { if (Level.selected >= 0) { e.preventDefault(); Level.remove(Level.selected); } }
  }

  function bindEvents() {
    wrap = document.getElementById('scene-wrap');
    cv = document.getElementById('scene-canvas');
    ctx = cv.getContext('2d');
    cv.tabIndex = 0;

    cv.addEventListener('mousedown', onMouseDown);
    window.addEventListener('mousemove', onMouseMove);
    window.addEventListener('mouseup', onMouseUp);
    cv.addEventListener('wheel', onWheel, { passive: false });
    cv.addEventListener('contextmenu', (e) => e.preventDefault());
    document.addEventListener('keydown', onKey);

    new ResizeObserver(resize).observe(wrap);

    document.getElementById('tool-hand').addEventListener('click', () => setTool('hand'));
    document.getElementById('tool-move').addEventListener('click', () => setTool('move'));

    const snapChk = document.getElementById('chk-snap');
    const snapInp = document.getElementById('inp-snap');
    snapChk.addEventListener('change', () => { S.snap = snapChk.checked; });
    snapInp.addEventListener('change', () => { S.snapSize = Math.max(0, parseFloat(snapInp.value) || 0); });

    const shadeBtn = document.getElementById('btn-shading');
    shadeBtn.addEventListener('click', () => {
      S.wire = !S.wire;
      shadeBtn.textContent = S.wire ? 'Wireframe' : 'Shaded';
      requestDraw();
    });

    Level.on(() => requestDraw());
    resize();
  }

  function getTarget() { return [snapV(cam.t[0]), 0, snapV(cam.t[2])]; }

  return { bindEvents, resize, focusSelected, getTarget, requestDraw, pickAt: (x, y) => pick(x, y), gizmoSeg: (id) => (frame.gizmo && frame.gizmo[id]) || null };
})();
