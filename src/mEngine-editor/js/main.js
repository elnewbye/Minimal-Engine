// Orquestador principal de mEngine Editor (layout estilo Unity)

// Comando que lanza el juego directamente desde la raiz del proyecto
const RUN_CMD = 'make run';

let projMonacoEditor = null, projToolbar = null, projFilesCache = [], currentProjFile = null;
let sysMonacoEditor = null, sysToolbar = null, sysEntriesCache = [], sysCurrentDir = null, sysCurrentFile = null, sysParentDir = null;

// ─────────────── DOCKS (pestañas del centro y del panel inferior) ───────────────

const Dock = (() => {
  let center = 'scene';
  let bottom = 'project';

  function showCenter(name) {
    center = name;
    document.querySelectorAll('[data-center]').forEach(b => b.classList.toggle('active', b.dataset.center === name));
    document.querySelectorAll('#dock-center > .pane').forEach(p => p.classList.toggle('active', p.id === `pane-${name}`));
    if (name === 'scene') SceneView.resize();
    if (name === 'canvas') NodeCanvas.activate();
    if (name === 'script') { ensureProjectEditor(); if (projMonacoEditor) projMonacoEditor.layout(); }
    if (name === 'system') openSysPanel();
  }

  function showBottom(name) {
    bottom = name;
    if (WorkbenchLayout.isCollapsed('bottom')) toggleBottom(false);
    document.querySelectorAll('[data-bottom]').forEach(b => b.classList.toggle('active', b.dataset.bottom === name));
    document.querySelectorAll('#dock-bottom > .pane').forEach(p => p.classList.toggle('active', p.id === `bpane-${name}`));
    TerminalDrawer.onShown(name);
  }

  // El plegado vive en WorkbenchLayout (index.html): un único estado para clase CSS, filas del grid y splitters.
  function toggleBottom(collapse) {
    WorkbenchLayout.togglePanel('bottom', collapse);
  }

  function bind() {
    document.querySelectorAll('[data-center]').forEach(b => b.addEventListener('click', () => showCenter(b.dataset.center)));
    document.querySelectorAll('[data-bottom]').forEach(b => b.addEventListener('click', () => showBottom(b.dataset.bottom)));
    // el botón #btn-bottom-collapse ya lo gestiona WorkbenchLayout
  }

  return { bind, showCenter, showBottom, toggleBottom, get center() { return center; } };
})();

// ─────────────── SCENE: carga / guardado del nivel ───────────────

function updateSceneStatus() {
  const el = document.getElementById('scene-status');
  const dot = document.getElementById('scene-dirty');
  el.textContent = Level.source === 'demo' ? 'nivel demo · sin backend' : `${Level.objects.length} objetos`;
  dot.style.display = Level.dirty ? 'inline' : 'none';
}

async function refreshLevelOptions() {
  const res = await EngineBridge.listAssetFiles('Levels', ['lvl', 'txt']);
  const files = (res && res.ok && Array.isArray(res.files)) ? res.files : [];
  const optionsHtml = files.map(f =>
    `<option value="${escapeAttrJs(f.path)}">${escapeHtml(f.name)}</option>`
  ).join('');

  const sel = document.getElementById('scene-level-select');
  if (sel) {
    const prev = sel.value;
    sel.innerHTML = `<option value="">-- Niveles en Levels --</option>${optionsHtml}`;
    if (prev && [...sel.options].some(op => op.value === prev)) sel.value = prev;
  }
}

async function loadScene() {
  const pathInput = document.getElementById('scene-path');
  Level.path = (pathInput && pathInput.value.trim()) || Level.path;
  const ok = await Level.load(Level.path);
  if (!ok) showToast('Scene', `No se pudo leer "${Level.path}". Se mantiene el nivel actual.`);
  updateSceneStatus();
}

async function saveScene() {
  const pathInput = document.getElementById('scene-path');
  Level.path = (pathInput && pathInput.value.trim()) || Level.path;
  const ok = await Level.save();
  showToast('Scene', ok ? `Guardado en ${Level.path}` : 'No se pudo guardar (backend de archivos no disponible).');
  updateSceneStatus();
}

async function runGame() {
  if (Level.dirty) await saveScene();
  TerminalDrawer.runCommand(RUN_CMD);
}

// ─────────────── PROJECT FILES (Scripts & Configs) ───────────────

async function ensureProjectEditor() {
  try { await ensureMonacoLoaded(); } catch (err) { console.error(err); return; }
  if (projMonacoEditor) return;
  const toolbarEl = document.getElementById('proj-editor-toolbar');
  toolbarEl.style.display = 'flex';
  projToolbar = buildEditorToolbar(toolbarEl, () => projMonacoEditor);
  projMonacoEditor = monaco.editor.create(document.getElementById('monaco-container'), {
    value: '', language: 'lua', automaticLayout: true, ...projToolbar.initialOptions()
  });
}

async function refreshProjectFiles() {
  const res = await EngineBridge.listProjectFiles();
  if (!res || !res.ok) { renderProjectFiles(); return; }
  projFilesCache = res.files;
  renderProjectFiles();
}

function fileIcon(name) {
  const ext = name.includes('.') ? name.split('.').pop().toLowerCase() : '';
  return { lua: '🌙', cfg: '⚙', glsl: '🎨', vs: '🎨', fs: '🎨', json: '{}', txt: '📄' }[ext] || '📄';
}

function renderProjectFiles() {
  renderIfChanged('projFiles', { f: projFilesCache, c: currentProjFile }, () => {
    const list = document.getElementById('proj-file-list');
    if (!projFilesCache.length) {
      list.innerHTML = '<div class="explorer-empty">Sin archivos todavía (o backend sin conectar).<br>Pulsa “＋ New” para crear un script .lua o .cfg</div>';
      return;
    }
    list.innerHTML = projFilesCache.map(f => `
      <div class="file-chip ${f.name === currentProjFile ? 'active' : ''}" onclick="openProjectFile('${escapeAttrJs(f.name)}')" title="${escapeHtml(f.name)}">
        <span class="chip-icon">${fileIcon(f.name)}</span>
        <span class="file-name">${escapeHtml(f.name)}</span>
        <button class="file-del" onclick="event.stopPropagation(); removeProjectFile('${escapeAttrJs(f.name)}')" title="Delete">✕</button>
      </div>
    `).join('');
  });
}

async function openProjectFile(name) {
  Dock.showCenter('script');
  await ensureProjectEditor();
  if (!projMonacoEditor) return;
  const res = await EngineBridge.readProjectFile(name);
  if (!res || !res.ok) return;
  currentProjFile = name;
  document.getElementById('monaco-placeholder').style.display = 'none';
  document.getElementById('monaco-container').style.display = 'block';
  projMonacoEditor.setValue(res.text);
  const lang = languageForFile(name);
  monaco.editor.setModelLanguage(projMonacoEditor.getModel(), lang);
  if (projToolbar) projToolbar.setLanguage(lang);
  document.getElementById('proj-status').textContent = name;
  document.getElementById('btn-save-proj').disabled = false;
  renderProjectFiles();
  projMonacoEditor.focus();
}

async function saveProjectFile() {
  if (!currentProjFile || !projMonacoEditor) return;
  const res = await EngineBridge.saveProjectFile(currentProjFile, projMonacoEditor.getValue());
  if (!res || !res.ok) return;
  const msg = document.getElementById('proj-saved-msg');
  msg.classList.add('show');
  setTimeout(() => msg.classList.remove('show'), 1800);
}

async function removeProjectFile(name) {
  if (!confirm(`¿Eliminar "${name}"?`)) return;
  const res = await EngineBridge.deleteProjectFile(name);
  if (!res || !res.ok) return;
  if (currentProjFile === name) {
    currentProjFile = null;
    if (projMonacoEditor) projMonacoEditor.setValue('');
    document.getElementById('monaco-container').style.display = 'none';
    document.getElementById('monaco-placeholder').style.display = 'flex';
    document.getElementById('proj-status').textContent = 'No file open';
    document.getElementById('btn-save-proj').disabled = true;
  }
  await refreshProjectFiles();
}

// ─────────────── SYSTEM EXPLORER ───────────────

async function resolveDefaultSysDir() {
  const srcDir = await EngineBridge.fsSrcDir();
  if (srcDir && srcDir.ok && srcDir.path) return srcDir.path;
  const homeDir = await EngineBridge.fsHomeDir();
  if (homeDir && homeDir.ok && homeDir.path) return homeDir.path;
  return '';
}

async function ensureSysEditor() {
  await ensureMonacoLoaded();
  if (sysMonacoEditor) return sysMonacoEditor;
  const toolbarEl = document.getElementById('sys-editor-toolbar');
  toolbarEl.style.display = 'flex';
  sysToolbar = buildEditorToolbar(toolbarEl, () => sysMonacoEditor);
  sysMonacoEditor = monaco.editor.create(document.getElementById('sys-monaco-container'), {
    value: '', language: 'cpp', automaticLayout: true, ...sysToolbar.initialOptions()
  });
  return sysMonacoEditor;
}

async function openSysPanel() {
  ensureSysEditor().catch(err => console.error(err));

  const targetDir = sysCurrentDir || await resolveDefaultSysDir();
  await sysListDir(targetDir);
}

async function sysListDir(path) {
  const res = await EngineBridge.fsListDir(path || '');
  if (!res || !res.ok) {
    const list = document.getElementById('sys-file-list');
    if (list) {
      list.innerHTML = `<div class="explorer-empty">No se pudo listar "${escapeHtml(path || 'src')}".</div>`;
    }
    return;
  }
  sysCurrentDir = res.path;
  sysParentDir = res.parent;
  sysEntriesCache = res.entries || [];
  document.getElementById('sys-path-bar').textContent = sysCurrentDir || '';
  renderSysFileList();
}

function renderSysFileList() {
  renderIfChanged('sysList', { dir: sysCurrentDir, entries: sysEntriesCache, selected: sysCurrentFile }, () => {
    const list = document.getElementById('sys-file-list');
    if (!sysEntriesCache.length) {
      list.innerHTML = '<div class="explorer-empty">Carpeta vacía.</div>';
      return;
    }
    list.innerHTML = sysEntriesCache.map(e => {
      const sep = sysCurrentDir.includes('\\') && !sysCurrentDir.includes('/') ? '\\' : '/';
      const fullPath = sysCurrentDir.endsWith(sep) ? sysCurrentDir + e.name : sysCurrentDir + sep + e.name;
      const isActive = !e.is_dir && fullPath === sysCurrentFile;
      const onClick = e.is_dir ? `sysListDir('${escapeAttrJs(fullPath)}')` : `sysOpenFile('${escapeAttrJs(fullPath)}')`;
      return `
        <div class="file-row ${isActive ? 'active' : ''}" onclick="${onClick}">
          <span class="file-icon">${e.is_dir ? '📁' : '📄'}</span>
          <span class="file-name ${e.is_dir ? 'dir-name' : ''}">${escapeHtml(e.name)}</span>
        </div>
      `;
    }).join('');
  });
}

async function sysOpenFile(path) {
  try { await ensureSysEditor(); } catch (err) { console.error(err); return; }
  const res = await EngineBridge.fsReadFile(path);
  if (!res || !res.ok) return;
  sysCurrentFile = path;
  document.getElementById('sys-monaco-placeholder').style.display = 'none';
  document.getElementById('sys-monaco-container').style.display = 'block';
  sysMonacoEditor.setValue(res.text);
  const lang = languageForFile(path);
  monaco.editor.setModelLanguage(sysMonacoEditor.getModel(), lang);
  if (sysToolbar) sysToolbar.setLanguage(lang);
  document.getElementById('sys-status').textContent = path;
  document.getElementById('btn-sys-save').disabled = false;
  renderSysFileList();
  sysMonacoEditor.focus();
}

async function sysSaveCurrentFile() {
  if (!sysCurrentFile || !sysMonacoEditor) return;
  const res = await EngineBridge.fsWriteFile(sysCurrentFile, sysMonacoEditor.getValue());
  if (!res || !res.ok) return;
  const msg = document.getElementById('sys-saved-msg');
  msg.classList.add('show');
  setTimeout(() => msg.classList.remove('show'), 1800);
}

function sysJoin(dir, name) {
  const sep = dir.includes('\\') && !dir.includes('/') ? '\\' : '/';
  return dir.endsWith(sep) ? dir + name : dir + sep + name;
}

// Pide un nombre simple (sin rutas) para crear dentro de la carpeta actual del explorador System
function sysAskName(message) {
  if (!sysCurrentDir) { showToast('System', 'Abre primero una carpeta en el explorador.'); return null; }
  const raw = prompt(message);
  if (raw === null) return null;
  const name = raw.trim();
  if (!name) return null;
  if (/[\\/]/.test(name) || name === '.' || name === '..') {
    showToast('System', 'Escribe solo el nombre, sin rutas (ej. main.cpp).');
    return null;
  }
  if (sysEntriesCache.some(e => e.name === name)) {
    showToast('System', `"${name}" ya existe en esta carpeta.`);
    return null;
  }
  return name;
}

async function sysCreateFile() {
  const name = sysAskName('Nombre del archivo nuevo (ej. enemy.lua, shader.fs):');
  if (!name) return;
  const res = await EngineBridge.fsCreateFile(sysCurrentDir, name);
  if (!res || !res.ok) {
    showToast('System', `No se pudo crear "${name}"${res && res.error ? ': ' + res.error : ''}.`);
    return;
  }
  await sysListDir(sysCurrentDir);
  await sysOpenFile(sysJoin(sysCurrentDir, name));
}

async function sysCreateFolder() {
  const name = sysAskName('Nombre de la carpeta nueva:');
  if (!name) return;
  const res = await EngineBridge.fsCreateFolder(sysCurrentDir, name);
  if (!res || !res.ok) {
    showToast('System', `No se pudo crear la carpeta "${name}"${res && res.error ? ': ' + res.error : ''}.`);
    return;
  }
  await sysListDir(sysCurrentDir);
}

// ─────────────── HOT-RELOAD (F9), RUN & ATAJOS GLOBALES ───────────────

function triggerHotReload() {
  const sent = EngineBridge.sendToEngine({ cmd: 'hot_reload' });
  showToast('Hot-Reload (F9)', sent ? 'Señal enviada al motor C++.' : 'Motor C++ desconectado (WS).');
}

document.addEventListener('keydown', (e) => {
  if ((e.ctrlKey || e.metaKey) && !e.shiftKey && e.key.toLowerCase() === 'n' && Dock.center === 'system') {
    e.preventDefault();
    sysCreateFile();
  }
  if (e.key === 'F9') {
    e.preventDefault();
    triggerHotReload();
  }
  if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 's') {
    e.preventDefault();
    if (Dock.center === 'scene') saveScene();
    else if (Dock.center === 'script') saveProjectFile();
    else if (Dock.center === 'system') sysSaveCurrentFile();
  }
});

window.addEventListener('resize', () => {
  SceneView.resize();
  NodeCanvas.resize();
  TerminalDrawer.fit();
});

// ─────────────── BOOTSTRAP ───────────────

document.addEventListener('DOMContentLoaded', async () => {
  Dock.bind();

  // Scene
  document.getElementById('btn-scene-load').addEventListener('click', loadScene);
  document.getElementById('btn-scene-save').addEventListener('click', saveScene);
  const scenePathInput = document.getElementById('scene-path');
  if (scenePathInput) {
    scenePathInput.addEventListener('keydown', (e) => { if (e.key === 'Enter') loadScene(); });
  }
  const sceneSelect = document.getElementById('scene-level-select');
  if (sceneSelect) {
    sceneSelect.addEventListener('change', async () => {
      if (!sceneSelect.value) return;
      if (scenePathInput) scenePathInput.value = sceneSelect.value;
      await loadScene();
    });
  }

  const crowbarBtn = document.getElementById('btn-crowbar');
  if (crowbarBtn) crowbarBtn.style.display = 'none';

  Level.on(updateSceneStatus);

  // Project / System
  document.getElementById('btn-save-proj').addEventListener('click', saveProjectFile);
  document.getElementById('btn-new-proj-file').addEventListener('click', async () => {
    const name = prompt('Nombre del archivo (ej. sector_02.lua):');
    if (!name) return;
    const res = await EngineBridge.createProjectFile(name);
    if (res && res.ok) { await refreshProjectFiles(); openProjectFile(name); }
  });
  document.getElementById('btn-sys-save').addEventListener('click', sysSaveCurrentFile);
  document.getElementById('btn-sys-new-file').addEventListener('click', sysCreateFile);
  document.getElementById('btn-sys-new-folder').addEventListener('click', sysCreateFolder);
  document.getElementById('btn-sys-up').addEventListener('click', () => { if (sysParentDir) sysListDir(sysParentDir); });
  document.getElementById('btn-sys-home').addEventListener('click', async () => {
    const dir = await resolveDefaultSysDir();
    if (dir) sysListDir(dir);
  });
  document.querySelectorAll('.explorer-sidebar-toggle').forEach(btn => {
    btn.addEventListener('click', () => {
      const sb = document.getElementById(btn.dataset.target);
      const collapsed = sb.classList.toggle('collapsed');
      btn.textContent = collapsed ? '▶' : '◀';
    });
  });

  // Topbar
  document.getElementById('btn-hot-reload').addEventListener('click', triggerHotReload);
  document.getElementById('btn-run').addEventListener('click', runGame);

  // Modulos
  Hierarchy.bindEvents();
  Inspector.bindEvents();
  SceneView.bindEvents();
  NodeCanvas.bindEvents();
  TerminalDrawer.bindEvents();
  EngineBridge.connectRuntimeWS();

  await refreshLevelOptions();
  const pathInput = document.getElementById('scene-path');
  if (pathInput && !pathInput.value) pathInput.value = Level.path;

  // Nivel: intenta leer el archivo; si no hay backend, arranca con un nivel demo
  const ok = await Level.load(Level.path);
  if (!ok) Level.loadDemo();
  updateSceneStatus();
  SceneView.focusSelected();
  refreshProjectFiles();
});
