// Consola integrada (xterm.js) y Build & Run. Ahora son pestañas del dock inferior.

const TerminalDrawer = (() => {
  let xterm = null;
  let fitAddon = null;
  let terminalStarted = false;

  let visualCurrentPath = null;
  let visualParentPath = null;
  let visualEntries = [];
  let visualSelectedPath = null;
  const RUNNABLE_EXTENSIONS = ['py', 'sh', 'lua'];

  function ensureXtermUI() {
    if (xterm) return true;
    if (typeof Terminal === 'undefined' || typeof FitAddon === 'undefined') return false;
    xterm = new Terminal({
      fontSize: 13,
      fontFamily: "'IBM Plex Mono', monospace",
      cursorBlink: true,
      theme: { background: '#0B0C0E', foreground: '#ECEEF0', cursor: '#F4FB26' }
    });
    fitAddon = new FitAddon.FitAddon();
    xterm.loadAddon(fitAddon);
    xterm.open(document.getElementById('xterm-container'));
    fitAddon.fit();
    xterm.onData(data => EngineBridge.terminalWrite(data));
    window.terminalOutput = (chunk) => { if (xterm) xterm.write(chunk); };

    if (window.__TAURI__ && window.__TAURI__.event) {
      window.__TAURI__.event.listen('terminal-output', (event) => {
        if (xterm) xterm.write(event.payload);
      });
    }
    return true;
  }

  async function startTerminalIfNeeded() {
    if (!ensureXtermUI()) return false;
    if (terminalStarted) return true;
    const res = await EngineBridge.terminalStart();
    if (!res || !res.ok) {
      xterm.write(`\r\n\x1b[33m[mEngine Console]\x1b[0m Conecta el comando PTY en Tauri para activar la shell (${res && res.error}).\r\n`);
      return false;
    }
    terminalStarted = true;
    setTimeout(fit, 100);
    return true;
  }

  function fit() {
    if (!fitAddon) return;
    try { fitAddon.fit(); } catch (_) { return; }
    if (xterm && terminalStarted) EngineBridge.terminalResize(xterm.rows, xterm.cols);
  }

  // Lo llama el dock cuando una pestaña inferior pasa a ser visible
  function onShown(tab) {
    if (tab === 'console') {
      startTerminalIfNeeded().then(() => setTimeout(fit, 60));
    } else if (tab === 'build') {
      loadVisualDir();
    }
  }

  async function runCommand(command) {
    Dock.showBottom('console');
    const ok = await startTerminalIfNeeded();
    if (!ok) { showToast('Console', 'La shell no está disponible (falta el backend PTY de Tauri).'); return false; }
    await EngineBridge.terminalWrite(`${command}\n`);
    return true;
  }

  // ───────── Build & Run ─────────
  async function loadVisualDir(path) {
    let target = path || visualCurrentPath;
    if (!target) {
      const s = await EngineBridge.fsSrcDir();
      if (s && s.ok && s.path) {
        target = s.path;
      } else {
        const h = await EngineBridge.fsHomeDir();
        target = (h && h.ok && h.path) ? h.path : '';
      }
    }
    const res = await EngineBridge.fsListDir(target);
    if (!res || !res.ok) {
      const list = document.getElementById('visual-file-list');
      if (list) list.innerHTML = '<div class="explorer-empty">No se pudo leer el directorio.</div>';
      return;
    }
    visualCurrentPath = res.path;
    visualParentPath = res.parent;
    visualEntries = res.entries || [];
    visualSelectedPath = null;
    renderVisualList();
    updateVisualDetail(null);
  }

  function renderVisualList() {
    document.getElementById('visual-breadcrumb').textContent = visualCurrentPath || '';
    const list = document.getElementById('visual-file-list');
    let html = '';
    if (visualParentPath) {
      html += `<div class="file-row" onclick="TerminalDrawer.loadVisualDir('${escapeAttrJs(visualParentPath)}')"><span class="file-name dir-name">.. (up)</span></div>`;
    }
    html += visualEntries.map(e => {
      const action = e.is_dir
        ? `TerminalDrawer.loadVisualDir('${escapeAttrJs(e.path)}')`
        : `TerminalDrawer.selectVisualFile('${escapeAttrJs(e.path)}')`;
      return `<div class="file-row ${e.path === visualSelectedPath ? 'active' : ''}" onclick="${action}">` +
        `<span class="file-icon">${e.is_dir ? '📁' : '📄'}</span>` +
        `<span class="file-name ${e.is_dir ? 'dir-name' : ''}">${escapeHtml(e.name)}</span></div>`;
    }).join('');
    list.innerHTML = html || '<div class="explorer-empty">Empty folder.</div>';
  }

  function selectVisualFile(path) {
    visualSelectedPath = path;
    renderVisualList();
    updateVisualDetail(path);
  }

  function updateVisualDetail(path) {
    const nameEl = document.getElementById('visual-detail-name');
    const runBtn = document.getElementById('btn-run-file');
    const label = document.getElementById('visual-detail-label');
    if (!path) {
      nameEl.style.display = 'none';
      label.style.display = 'block';
      label.textContent = 'Selecciona un script (.py, .sh, .lua) o ejecutable para lanzarlo.';
      runBtn.disabled = true;
      return;
    }
    const ext = path.includes('.') ? path.split('.').pop().toLowerCase() : '';
    nameEl.style.display = 'block';
    nameEl.textContent = path.split('/').pop();
    const runnable = RUNNABLE_EXTENSIONS.includes(ext);
    label.style.display = runnable ? 'none' : 'block';
    if (!runnable) label.textContent = `.${ext || '?'} no es ejecutable directo.`;
    runBtn.disabled = !runnable;
  }

  async function runSelectedFile() {
    if (!visualSelectedPath) return;
    const ext = visualSelectedPath.split('.').pop().toLowerCase();
    const q = `"${visualSelectedPath.replace(/"/g, '\\"')}"`;
    const cmdMap = { py: `python3 ${q}`, sh: `bash ${q}`, lua: `lua ${q}` };
    const command = cmdMap[ext];
    if (command) await runCommand(command);
  }

  function bindEvents() {
    document.getElementById('btn-run-file').addEventListener('click', runSelectedFile);
    new ResizeObserver(() => fit()).observe(document.getElementById('xterm-container'));
  }

  return { bindEvents, onShown, fit, runCommand, loadVisualDir, selectVisualFile };
})();
