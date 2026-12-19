// Modelo de datos del nivel alineado con LevelLoader (C++):
//   type | pos.x | pos.y | pos.z | size.x | size.y | size.z | #RRGGBB | surfaceTag | mass | isSensor | modelPath | rx,ry,rz | texture | name

const Level = (() => {
  const TYPES = {
    box:     { label: 'Box',     icon: '▣', size: [1, 1, 1],     color: '#8DA2B5', mass: 0, isSensor: false, texture: 'Textures/a.png' },
    sphere:  { label: 'Sphere',  icon: '●', size: [1, 1, 1],     color: '#8DA2B5', mass: 1, isSensor: false, texture: '-' },
    capsule: { label: 'Capsule', icon: '⬭', size: [1, 2, 1],     color: '#8DA2B5', mass: 1, isSensor: false, texture: '-' },
    mesh:    { label: 'Mesh',    icon: '❖', size: [1, 1, 1],     color: '#B8C4D0', mass: 0, isSensor: false, texture: '-' },
    sensor:  { label: 'Sensor',  icon: '◇', size: [4, 2, 4],     color: '#4FD1C5', mass: 0, isSensor: true,  texture: '-' }
  };
  const info = (type) => TYPES[type] || TYPES.box;

  let objects = [];
  let selected = -1;
  let path = 'bldgs/leveltest.txt';
  let dirty = false;
  let source = 'demo'; // 'demo' | 'file'
  // Líneas "@..." del archivo (@gravity, @seed, @light...). El editor no las edita, pero las conserva al guardar
  // para no borrar las luces y ajustes de mundo del nivel.
  let directives = [];
  const subs = new Set();

  function on(fn) { subs.add(fn); }
  function emit(kind, extra) { subs.forEach(fn => fn(kind, extra || {})); }
  function setDirty(v) { if (dirty !== v) { dirty = v; emit('dirty'); } }

  const num = (v, d) => { const x = parseFloat(v); return Number.isFinite(x) ? x : d; };

  function normalizeHex(v, fallback = '#FFFFFF') {
    if (!v) return fallback;
    const s = String(v).trim();
    const m = s.match(/#?([0-9a-fA-F]{6})/);
    return m ? `#${m[1].toUpperCase()}` : fallback;
  }

  function parseRot(str) {
    if (!str) return [0, 0, 0];
    const parts = String(str).split(',').map(s => s.trim());
    return [num(parts[0], 0), num(parts[1], 0), num(parts[2], 0)];
  }

  function extractDirectives(text) {
    return String(text).split(/\r?\n/).map(l => l.trim()).filter(l => l.startsWith('@'));
  }

  function parse(text) {
    const out = [];
    text.split(/\r?\n/).forEach((line) => {
      const t = line.trim();
      if (!t || t.startsWith('#') || t.startsWith('@')) return;
      const p = t.split('|').map(s => s.trim());
      if (p.length < 8) return;

      const type = p[0] || 'box';
      const isSensor = (p[10] === '1' || String(p[10]).toLowerCase() === 'true' || type === 'sensor');

      out.push({
        type,
        pos:        [num(p[1], 0), num(p[2], 0), num(p[3], 0)],
        size:       [num(p[4], 1), num(p[5], 1), num(p[6], 1)],
        color:      normalizeHex(p[7], '#8DA2B5'),
        surfaceTag: p[8] || 'default',
        mass:       num(p[9], 0),
        isSensor,
        modelPath:  p[11] || '',
        rot:        parseRot(p[12]),
        texture:    p[13] || '-',
        name:       p[14] || `${type}_${out.length}`
      });
    });
    return out;
  }

  const fmt = (v) => String(+Number(v).toFixed(3));

  function serialize() {
    const head = directives.length ? directives.join('\n') + '\n\n' : '';
    return head + objects.map(o => [
      o.type || 'box',
      ...(o.pos || [0, 0, 0]).map(fmt),
      ...(o.size || [1, 1, 1]).map(fmt),
      normalizeHex(o.color, '#8DA2B5'),
      o.surfaceTag || 'default',
      fmt(num(o.mass, 0)),
      (o.isSensor || o.type === 'sensor') ? '1' : '0',
      o.modelPath || '',
      (o.rot || [0, 0, 0]).map(fmt).join(','),
      o.texture || '-',
      o.name || 'entity'
    ].join('|')).join('\n') + (objects.length ? '\n' : '');
  }

  function demo() {
    return [
      { type: 'box',     name: 'floor',        pos: [0, -0.5, 0],   size: [40, 1, 40],     rot: [0, 0, 0], color: '#64748B', surfaceTag: 'default', mass: 0, isSensor: false, modelPath: '', texture: 'Textures/a.png' },
      { type: 'box',     name: 'wall_north',   pos: [0, 2, -12],    size: [14, 4, 1],      rot: [0, 0, 0], color: '#94A3B8', surfaceTag: 'default', mass: 0, isSensor: false, modelPath: '', texture: 'Textures/a.png' },
      { type: 'box',     name: 'crate_dyn',    pos: [-4, 1.5, -3],  size: [1.5, 1.5, 1.5], rot: [0, 0, 0], color: '#E07A5F', surfaceTag: 'default', mass: 5, isSensor: false, modelPath: '', texture: 'Textures/b.png' },
      { type: 'mesh',    name: 'prop_mesh',    pos: [4, 0, 4],      size: [1, 1, 1],       rot: [0, 0, 0], color: '#81B29A', surfaceTag: 'default', mass: 0, isSensor: false, modelPath: '', texture: '-' },
      { type: 'sensor',  name: 'ambush_zone',  pos: [0, 1, -6],     size: [6, 2, 6],       rot: [0, 0, 0], color: '#4FD1C5', surfaceTag: 'default', mass: 0, isSensor: true,  modelPath: '', texture: '-' }
    ];
  }

  async function load(p) {
    const targetPath = p || path;
    const res = await EngineBridge.fsReadFile(targetPath);
    if (res && res.ok) {
      path = targetPath;
      objects = parse(res.text);
      directives = extractDirectives(res.text);
      source = 'file';
      selected = -1;
      dirty = false;
      emit('structure'); emit('select'); emit('dirty');
      return true;
    }
    return false;
  }

  function loadDemo() {
    objects = demo();
    directives = [];
    source = 'demo';
    selected = -1;
    dirty = false;
    emit('structure'); emit('select'); emit('dirty');
  }

  async function save() {
    const res = await EngineBridge.fsWriteFile(path, serialize());
    if (res && res.ok) { setDirty(false); return true; }
    return false;
  }

  function uniqueName(type) {
    let n = objects.length;
    const names = new Set(objects.map(o => o.name));
    while (names.has(`${type}_${String(n).padStart(2, '0')}`)) n++;
    return `${type}_${String(n).padStart(2, '0')}`;
  }

  function add(type, pos) {
    const t = info(type);
    const o = {
      type,
      name: uniqueName(type),
      pos: pos ? pos.slice() : [0, 0, 0],
      size: t.size.slice(),
      rot: [0, 0, 0],
      color: t.color,
      surfaceTag: 'default',
      mass: t.mass,
      isSensor: t.isSensor,
      modelPath: '',
      texture: t.texture
    };
    if (type === 'box' || type === 'sphere' || type === 'capsule') {
      o.pos[1] = t.size[1] / 2;
    }
    objects.push(o);
    selected = objects.length - 1;
    setDirty(true);
    emit('structure'); emit('select');
    return selected;
  }

  function remove(i) {
    if (i < 0 || i >= objects.length) return;
    objects.splice(i, 1);
    if (selected === i) selected = -1;
    else if (selected > i) selected--;
    setDirty(true);
    emit('structure'); emit('select');
  }

  function duplicate(i) {
    const o = objects[i];
    if (!o) return;
    const c = {
      ...o,
      pos: [o.pos[0] + 1, o.pos[1], o.pos[2] + 1],
      size: o.size.slice(),
      rot: (o.rot || [0, 0, 0]).slice(),
      name: uniqueName(o.type)
    };
    objects.push(c);
    selected = objects.length - 1;
    setDirty(true);
    emit('structure'); emit('select');
  }

  function select(i) {
    const n = (i >= 0 && i < objects.length) ? i : -1;
    if (n === selected) return;
    selected = n;
    emit('select');
  }

  function update(i, patch, from) {
    const o = objects[i];
    if (!o) return;
    Object.assign(o, patch);
    setDirty(true);
    emit('update', { index: i, patch, from });
  }

  return {
    TYPES, info, on, parse, serialize,
    load, loadDemo, save,
    add, remove, duplicate, select, update,
    get objects() { return objects; },
    get selected() { return selected; },
    get current() { return objects[selected] || null; },
    get path() { return path; },
    set path(v) { path = v; },
    get dirty() { return dirty; },
    get source() { return source; },
    get directives() { return directives; }
  };
})();