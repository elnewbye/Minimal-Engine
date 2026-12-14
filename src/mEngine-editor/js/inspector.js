// Inspector: propiedades del objeto seleccionado + componentes del motor
// (AI Director y Dev Tasks).

const Inspector = (() => {
  const TASKS_FILE = 'src-tauri/dev_tasks.json';
  const DEFAULT_TASKS = [
    { text: 'Conectar modelos .glb e instancing', done: false },
    { text: 'Integrar AI Director en C++ + Lua', done: false }
  ];

  let tasks = DEFAULT_TASKS.map(t => ({ ...t }));

  const fields = { pos: [], rot: [], size: [] };
  let extraControlsBound = false;
  const fmt = (v) => String(+Number(v).toFixed(3));

  function makeVecRow(label, key, step) {
    const row = document.createElement('div');
    row.className = 'vec-row';
    row.innerHTML = `<span class="vec-title">${label}</span><div class="vec-fields"></div>`;
    const box = row.querySelector('.vec-fields');
    ['X', 'Y', 'Z'].forEach((ax, k) => {
      const cell = document.createElement('div');
      cell.className = 'vec-cell';
      cell.innerHTML = `<label class="vec-axis ${ax.toLowerCase()}" title="Arrastra para cambiar el valor">${ax}</label>
                        <input type="number" step="${step}" data-key="${key}" data-k="${k}">`;
      box.appendChild(cell);
      const input = cell.querySelector('input');
      fields[key][k] = input;

      input.addEventListener('input', () => {
        const o = Level.current;
        if (!o) return;
        const v = parseFloat(input.value);
        if (!Number.isFinite(v)) return;
        const arr = (o[key] || [0, 0, 0]).slice();
        arr[k] = (key === 'size') ? Math.max(0.01, v) : v;
        Level.update(Level.selected, { [key]: arr }, 'inspector');
      });

      cell.querySelector('label').addEventListener('mousedown', (e) => {
        const o = Level.current;
        if (!o) return;
        e.preventDefault();
        const start = (o[key] || [0, 0, 0])[k];
        const x0 = e.clientX;
        const move = (ev) => {
          const cur = Level.current;
          if (!cur) return;
          const d = (ev.clientX - x0) * step * (ev.shiftKey ? 5 : 1) * 0.5;
          const arr = (cur[key] || [0, 0, 0]).slice();
          arr[k] = key === 'size' ? Math.max(0.01, start + d) : start + d;
          Level.update(Level.selected, { [key]: arr }, 'inspector');
          refresh();
        };
        const up = () => { window.removeEventListener('mousemove', move); window.removeEventListener('mouseup', up); };
        window.addEventListener('mousemove', move);
        window.addEventListener('mouseup', up);
      });
    });
    return row;
  }

  function ensureExtraControls(tb) {
    if (extraControlsBound || !tb) return;
    extraControlsBound = true;

    const wrap = document.createElement('div');
    wrap.className = 'inspector-extra-props';
    wrap.style.marginTop = '8px';
    wrap.style.display = 'flex';
    wrap.style.flexDirection = 'column';
    wrap.style.gap = '6px';
    wrap.innerHTML = `
      <div class="prop-row">
        <label for="insp-color">Color</label>
        <input id="insp-color" type="color" value="#8da2b5">
      </div>
      <div class="prop-row">
        <label for="insp-model">Model</label>
        <input id="insp-model" type="text" placeholder="models/prop.glb">
      </div>
      <div class="prop-row">
        <label for="insp-mass">Mass</label>
        <input id="insp-mass" type="number" step="0.5" min="0" value="0">
      </div>
      <div class="prop-row">
        <label for="insp-sensor">Sensor</label>
        <input id="insp-sensor" type="checkbox">
      </div>
    `;
    tb.appendChild(wrap);

    document.getElementById('insp-color').addEventListener('input', (e) => {
      if (Level.current) Level.update(Level.selected, { color: e.target.value.toUpperCase() }, 'inspector');
    });
    document.getElementById('insp-model').addEventListener('input', (e) => {
      if (Level.current) Level.update(Level.selected, { modelPath: e.target.value.trim() }, 'inspector');
    });
    document.getElementById('insp-mass').addEventListener('input', (e) => {
      if (!Level.current) return;
      const m = parseFloat(e.target.value);
      Level.update(Level.selected, { mass: Number.isFinite(m) ? Math.max(0, m) : 0 }, 'inspector');
    });
    document.getElementById('insp-sensor').addEventListener('change', (e) => {
      if (Level.current) Level.update(Level.selected, { isSensor: e.target.checked }, 'inspector');
    });
  }

  async function refreshTextureOptions() {
    const res = await EngineBridge.listAssetFiles('Textures', ['png', 'jpg', 'jpeg', 'webp']);
    const files = (res && res.ok && Array.isArray(res.files)) ? res.files : [];
    const optionsHtml = files.map(f =>
      `<option value="${escapeAttrJs(f.path)}">${escapeHtml(f.name)}</option>`
    ).join('');

    const sel = document.getElementById('insp-texture-select');
    if (sel) {
      const prev = sel.value;
      sel.innerHTML = `<option value="-">-</option>${optionsHtml}`;
      if (prev && [...sel.options].some(op => op.value === prev)) sel.value = prev;
    }
  }

  function refresh() {
    const o = Level.current;
    document.getElementById('insp-empty').style.display = o ? 'none' : 'block';
    document.getElementById('insp-object').style.display = o ? 'block' : 'none';
    if (!o) return;

    const nameEl = document.getElementById('insp-name');
    const typeEl = document.getElementById('insp-type');
    const texEl = document.getElementById('insp-texture');
    const texSel = document.getElementById('insp-texture-select');
    if (document.activeElement !== nameEl) nameEl.value = o.name || '';
    if (![...typeEl.options].some(op => op.value === o.type)) typeEl.add(new Option(o.type, o.type));
    typeEl.value = o.type;
    if (document.activeElement !== texEl && texEl) texEl.value = o.texture || '';
    if (texSel) {
      if (o.texture && ![...texSel.options].some(op => op.value === o.texture)) {
        texSel.add(new Option(o.texture, o.texture));
      }
      texSel.value = o.texture || '-';
    }
    document.getElementById('insp-icon').textContent = Level.info(o.type).icon;

    for (const key of ['pos', 'rot', 'size']) {
      const vec = o[key] || [0, 0, 0];
      fields[key].forEach((input, k) => {
        if (document.activeElement !== input) input.value = fmt(vec[k]);
      });
    }

    const colorEl = document.getElementById('insp-color');
    const modelEl = document.getElementById('insp-model');
    const massEl = document.getElementById('insp-mass');
    const sensorEl = document.getElementById('insp-sensor');

    if (colorEl && document.activeElement !== colorEl) colorEl.value = (o.color || '#8DA2B5').toLowerCase();
    if (modelEl && document.activeElement !== modelEl) modelEl.value = o.modelPath || '';
    if (massEl && document.activeElement !== massEl) massEl.value = fmt(o.mass ?? 0);
    if (sensorEl && document.activeElement !== sensorEl) sensorEl.checked = Boolean(o.isSensor);
  }

  function bindObject() {
    const tb = document.getElementById('insp-transform-body');
    tb.appendChild(makeVecRow('Position', 'pos', 0.1));
    tb.appendChild(makeVecRow('Rotation', 'rot', 5.0));
    tb.appendChild(makeVecRow('Scale', 'size', 0.1));
    ensureExtraControls(tb);

    document.getElementById('insp-name').addEventListener('input', (e) => {
      if (Level.current) Level.update(Level.selected, { name: e.target.value }, 'inspector');
    });
    document.getElementById('insp-type').addEventListener('change', (e) => {
      if (Level.current) {
        const nextType = e.target.value;
        Level.update(Level.selected, { type: nextType, isSensor: nextType === 'sensor' ? true : Level.current.isSensor }, 'inspector');
        refresh();
      }
    });
    const texEl = document.getElementById('insp-texture');
    if (texEl) {
      texEl.addEventListener('input', (e) => {
        if (Level.current) Level.update(Level.selected, { texture: e.target.value }, 'inspector');
      });
    }
    const texSel = document.getElementById('insp-texture-select');
    if (texSel) {
      texSel.addEventListener('change', (e) => {
        if (texEl) texEl.value = e.target.value;
        if (Level.current) Level.update(Level.selected, { texture: e.target.value }, 'inspector');
      });
    }
    document.getElementById('btn-insp-dup').addEventListener('click', () => Level.duplicate(Level.selected));
    document.getElementById('btn-insp-del').addEventListener('click', () => Level.remove(Level.selected));
    document.getElementById('btn-insp-focus').addEventListener('click', () => SceneView.focusSelected());

    Level.on((kind, extra) => {
      if (kind === 'update' && extra.from === 'inspector') return;
      refresh();
    });
    refresh();
    refreshTextureOptions();
  }

  // ───────── Dev Tasks ─────────
  async function saveTasks() {
    await EngineBridge.fsWriteFile(TASKS_FILE, JSON.stringify({ tasks }, null, 2));
  }

  async function loadTasks() {
    const res = await EngineBridge.fsReadFile(TASKS_FILE);
    if (res && res.ok && typeof res.text === 'string' && res.text.trim()) {
      try {
        const parsed = JSON.parse(res.text);
        const rawList = Array.isArray(parsed) ? parsed : (Array.isArray(parsed.tasks) ? parsed.tasks : null);
        if (rawList) {
          tasks = rawList.map(t => ({ text: String(t.text || ''), done: Boolean(t.done) }));
        }
      } catch (_) {}
    }
    renderTasks();
  }

  function renderTasks() {
    renderIfChanged('tasks', tasks, () => {
      const list = document.getElementById('todo-list');
      list.innerHTML = tasks.map((t, i) => `
        <div class="todo-item ${t.done ? 'done' : ''}">
          <div class="todo-check ${t.done ? 'done' : ''}" onclick="Inspector.toggleTask(${i})">${t.done ? '✓' : ''}</div>
          <div class="todo-text">${escapeHtml(t.text)}</div>
          <button class="todo-del" onclick="Inspector.deleteTask(${i})">✕</button>
        </div>
      `).join('') || '<div class="explorer-empty">No tasks yet.</div>';
    });
  }

  async function addTask() {
    const input = document.getElementById('input-todo');
    const text = input.value.trim();
    if (!text) return;
    tasks.push({ text, done: false });
    input.value = '';
    renderTasks();
    await saveTasks();
  }
  async function toggleTask(i) { tasks[i].done = !tasks[i].done; renderTasks(); await saveTasks(); }
  async function deleteTask(i) { tasks.splice(i, 1); renderTasks(); await saveTasks(); }

  // ───────── AI Director ─────────
  function bindDirector() {
    const sliderPeak = document.getElementById('slider-peak');
    const sliderBudget = document.getElementById('slider-budget');
    const mediumSelect = document.getElementById('select-acoustic-medium');

    sliderPeak.addEventListener('input', () => {
      document.getElementById('val-peak').textContent = Number(sliderPeak.value).toFixed(2);
    });
    sliderBudget.addEventListener('input', () => {
      document.getElementById('val-budget').textContent = sliderBudget.value;
    });

    document.getElementById('btn-push-director').addEventListener('click', () => {
      const sent = EngineBridge.sendToEngine({
        cmd: 'configure_director',
        peak_threshold: parseFloat(sliderPeak.value),
        max_threat_budget: parseInt(sliderBudget.value, 10),
        acoustic_medium: mediumSelect.value
      });
      showToast('AI Director', sent ? 'Parámetros enviados al motor C++.' : 'Guardado localmente (motor offline).');
    });
  }

  function bindEvents() {
    bindObject();
    bindDirector();
    document.getElementById('btn-add-todo').addEventListener('click', addTask);
    document.getElementById('input-todo').addEventListener('keydown', (e) => { if (e.key === 'Enter') addTask(); });
    renderTasks();
    loadTasks();

    document.querySelectorAll('.component-head').forEach(head => {
      head.addEventListener('click', () => {
        const comp = head.parentElement;
        comp.classList.toggle('collapsed');
        head.querySelector('.chev').textContent = comp.classList.contains('collapsed') ? '▸' : '▾';
      });
    });
  }

  return { bindEvents, toggleTask, deleteTask };
})();
