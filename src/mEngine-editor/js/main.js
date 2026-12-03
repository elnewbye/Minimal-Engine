// Orquestador principal de mEngine Editor

let projMonacoEditor = null, projToolbar = null, projFilesCache = [], currentProjFile = null;
let sysMonacoEditor = null, sysToolbar = null, sysEntriesCache = [], sysCurrentDir = null, sysCurrentFile = null, sysParentDir = null;

// ─────────────── PROJECT FILES (Scripts & Configs) ───────────────

async function openProjectPanel() {
  document.getElementById('panel-project').classList.add('open');
  await refreshProjectFiles();
  ensureMonacoLoaded().then(() => {
    if (!projMonacoEditor) {
      const toolbarEl = document.getElementById('proj-editor-toolbar');
      toolbarEl.style.display = 'flex';
      projToolbar = buildEditorToolbar(toolbarEl, () => projMonacoEditor);
      projMonacoEditor = monaco.editor.create(document.getElementById('monaco-container'), {
        value: '', language: 'lua', automaticLayout: true, ...projToolbar.initialOptions()
      });
    }
  }).catch(err => console.error(err));
}

async function refreshProjectFiles() {
  const res = await EngineBridge.listProjectFiles();
  if (!res || !res.ok) return;
  projFilesCache = res.files;
  renderProjectFiles();
}

function renderProjectFiles() {
  renderIfChanged('projFiles', projFilesCache, () => {
    const list = document.getElementById('proj-file-list');
    if (!projFilesCache.length) {
      list.innerHTML = '<div class="explorer-empty">Sin archivos aún.<br>Pulsa "+" para crear un script .lua o .cfg</div>';
      return;
    }
    list.innerHTML = projFilesCache.map(f => `
      <div class="file-row ${f.name === currentProjFile ? 'active' : ''}" onclick="openProjectFile('${escapeAttrJs(f.name)}')">
        <span class="file-name">${escapeHtml(f.name)}</span>
        <button class="file-del" onclick="event.stopPropagation(); removeProjectFile('${escapeAttrJs(f.name)}')" title="Delete">✕</button>
      </div>
    `).join('');
  });
}

async function openProjectFile(name) {
  await ensureMonacoLoaded();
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
    projMonacoEditor.setValue('');
    document.getElementById('monaco-container').style.display = 'none';
    document.getElementById('monaco-placeholder').style.display = 'flex';
    document.getElementById('proj-status').textContent = 'No file open';
    document.getElementById('btn-save-proj').disabled = true;
  }
  await refreshProjectFiles();
}

// ─────────────── SYSTEM EXPLORER ───────────────

async function openSysPanel() {
  document.getElementById('panel-sys').classList.add('open');
  ensureMonacoLoaded().then(() => {
    if (!sysMonacoEditor) {
      const toolbarEl = document.getElementById('sys-editor-toolbar');
      toolbarEl.style.display = 'flex';
      sysToolbar = buildEditorToolbar(toolbarEl, () => sysMonacoEditor);
      sysMonacoEditor = monaco.editor.create(document.getElementById('sys-monaco-container'), {
        value: '', language: 'cpp', automaticLayout: true, ...sysToolbar.initialOptions()
      });
    }
  }).catch(err => console.error(err));

  if (!sysCurrentDir) {
    const home = await EngineBridge.fsHomeDir();
    if (home && home.ok) await sysListDir(home.path);
  } else {
    await sysListDir(sysCurrentDir);
  }
}

async function sysListDir(path) {
  const res = await EngineBridge.fsListDir(path);
  if (!res || !res.ok) return;
  sysCurrentDir = res.path;
  sysParentDir = res.parent;
  sysEntriesCache = res.entries;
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
  await ensureMonacoLoaded();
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

// ─────────────── DRAG & DROP WIDGETS ───────────────

function makeDraggable(widgetEl) {
  const handle = widgetEl.querySelector('.widget-handle');
  let dragging = false, offsetX = 0, offsetY = 0;

  function onMouseMove(e) {
    if (!dragging) return;
    const layer = document.getElementById('floating-layer');
    const lr = layer.getBoundingClientRect();
    let x = e.clientX - lr.left - offsetX;
    let y = e.clientY - lr.top - offsetY;
    x = Math.max(0, Math.min(x, layer.clientWidth - widgetEl.offsetWidth));
    y = Math.max(0, Math.min(y, layer.clientHeight - widgetEl.offsetHeight));
    widgetEl.style.left = `${x}px`;
    widgetEl.style.top = `${y}px`;
    widgetEl.style.right = 'auto';
  }

  function onMouseUp() {
    dragging = false;
    widgetEl.classList.remove('dragging');
    window.removeEventListener('mousemove', onMouseMove);
    window.removeEventListener('mouseup', onMouseUp);
  }

  handle.addEventListener('mousedown', (e) => {
    if (e.target.closest('button')) return;
    dragging = true;
    widgetEl.classList.add('dragging');
    const rect = widgetEl.getBoundingClientRect();
    offsetX = e.clientX - rect.left;
    offsetY = e.clientY - rect.top;
    e.preventDefault();
    window.addEventListener('mousemove', onMouseMove);
    window.addEventListener('mouseup', onMouseUp);
  });
}

// ─────────────── HOT-RELOAD (F9) & GLOBAL SHORTCUTS ───────────────

function triggerHotReload() {
  const sent = EngineBridge.sendToEngine({ cmd: 'hot_reload' });
  showToast('Hot-Reload (F9)', sent ? 'Señal enviada al motor C++.' : 'Motor C++ desconectado (WS).');
}

document.addEventListener('keydown', (e) => {
  if (e.key === 'F9') {
    e.preventDefault();
    triggerHotReload();
  }
  if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 's') {
    const projOpen = document.getElementById('panel-project').classList.contains('open');
    const sysOpen = document.getElementById('panel-sys').classList.contains('open');
    if (projOpen || sysOpen) {
      e.preventDefault();
      if (projOpen) saveProjectFile();
      if (sysOpen) sysSaveCurrentFile();
    }
  }
});

window.addEventListener('resize', () => {
  NodeCanvas.resize();
  if (projMonacoEditor) projMonacoEditor.layout();
  if (sysMonacoEditor) sysMonacoEditor.layout();
});

// ─────────────── BOOTSTRAP ───────────────

document.addEventListener('DOMContentLoaded', () => {
  // Panels
  document.getElementById('btn-open-project').addEventListener('click', openProjectPanel);
  document.getElementById('btn-close-project').addEventListener('click', () => document.getElementById('panel-project').classList.remove('open'));
  document.getElementById('btn-save-proj').addEventListener('click', saveProjectFile);
  document.getElementById('btn-new-proj-file').addEventListener('click', async () => {
    const name = prompt('Nombre del archivo (ej. sector_02.lua):');
    if (!name) return;
    const res = await EngineBridge.createProjectFile(name);
    if (res && res.ok) { await refreshProjectFiles(); openProjectFile(name); }
  });

  document.getElementById('btn-open-sys').addEventListener('click', openSysPanel);
  document.getElementById('btn-close-sys').addEventListener('click', () => document.getElementById('panel-sys').classList.remove('open'));
  document.getElementById('btn-sys-save').addEventListener('click', sysSaveCurrentFile);
  document.getElementById('btn-sys-up').addEventListener('click', () => { if (sysParentDir) sysListDir(sysParentDir); });
  document.getElementById('btn-sys-home').addEventListener('click', async () => {
    const h = await EngineBridge.fsHomeDir();
    if (h && h.ok) sysListDir(h.path);
  });

  // Explorer sidebar toggles
  document.querySelectorAll('.explorer-sidebar-toggle').forEach(btn => {
    btn.addEventListener('click', () => {
      const sb = document.getElementById(btn.dataset.target);
      const collapsed = sb.classList.toggle('collapsed');
      btn.textContent = collapsed ? '▶' : '◀';
      setTimeout(() => NodeCanvas.resize(), 250);
    });
  });

  // Left Hierarchy collapse
  let hierarchyCollapsed = false;
  document.getElementById('sidebar-collapse').addEventListener('click', () => {
    const col = document.getElementById('col-hierarchy');
    const cols = document.getElementById('columns');
    hierarchyCollapsed = !hierarchyCollapsed;
    if (hierarchyCollapsed) {
      cols.style.gridTemplateColumns = '52px 1fr 280px';
      col.style.padding = '16px 8px';
      col.querySelectorAll('.col-title, .entity-box, .hint-desc, #entity-list, .btn-add').forEach(el => el.style.display = 'none');
      document.getElementById('sidebar-collapse').textContent = '→';
    } else {
      cols.style.gridTemplateColumns = '260px 1fr 280px';
      col.style.padding = '16px';
      col.querySelectorAll('.col-title, .entity-box, .hint-desc, #entity-list, .btn-add').forEach(el => el.style.display = '');
      document.getElementById('sidebar-collapse').textContent = '←';
    }
    setTimeout(() => NodeCanvas.resize(), 250);
  });

  // Floating widgets
  document.querySelectorAll('.widget').forEach(makeDraggable);
  document.querySelectorAll('.widget-collapse-btn').forEach(btn => {
    btn.addEventListener('click', () => {
      const w = document.getElementById(btn.dataset.widget);
      w.classList.toggle('collapsed');
      btn.textContent = w.classList.contains('collapsed') ? '▸' : '▾';
    });
  });

  // Topbar Hot-Reload
  document.getElementById('btn-hot-reload').addEventListener('click', triggerHotReload);

  // Init modules
  Hierarchy.bindEvents();
  Inspector.bindEvents();
  NodeCanvas.bindEvents();
  TerminalDrawer.bindEvents();
  EngineBridge.connectRuntimeWS();
});
