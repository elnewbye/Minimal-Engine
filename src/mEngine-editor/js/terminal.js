// Módulo de Terminal Integrada (xterm.js) y Ejecución de Scripts/Builds

const TerminalDrawer = (() => {
  let drawerOpen = false;
  let activeTab = 'terminal';
  let xterm = null;
  let fitAddon = null;
  let terminalStarted = false;

  let visualCurrentPath = null;
  let visualParentPath = null;
  let visualEntries = [];
  let visualSelectedPath = null;
  const RUNNABLE_EXTENSIONS = ['py', 'sh', 'lua'];

  function toggle() {
    drawerOpen = !drawerOpen;
    const drawer = document.getElementById('terminal-drawer');
    drawer.classList.toggle('open', drawerOpen);
    document.getElementById('term-collapse-btn').textContent = drawerOpen ? '▼' : '▲';

    if (drawerOpen) {
      if (activeTab === 'terminal') startTerminalIfNeeded();
      else loadVisualDir();
      setTimeout(() => { if (fitAddon) fitAddon.fit(); pushResize(); }, 200);
    }
    setTimeout(() => {
      window.dispatchEvent(new Event('resize'));
    }, 250);
  }

  function switchTab(tab) {
    activeTab = tab;
    document.getElementById('term-tab-terminal').classList.toggle('active', tab === 'terminal');
    document.getElementById('term-tab-visual').classList.toggle('active', tab === 'visual');
    document.getElementById('terminal-view').style.display = tab === 'terminal' ? 'block' : 'none';
    document.getElementById('visual-view').style.display = tab === 'visual' ? 'flex' : 'none';

    if (!drawerOpen) { toggle(); return; }
    if (tab === 'terminal') {
      startTerminalIfNeeded();
      setTimeout(() => { if (fitAddon) fitAddon.fit(); pushResize(); }, 100);
    } else {
      loadVisualDir();
    }
  }

function ensureXtermUI() {
    if (xterm) return;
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
  }

  async function startTerminalIfNeeded() {
    ensureXtermUI();
    if (terminalStarted) return;
    const res = await EngineBridge.terminalStart();
    if (!res.ok) {
      xterm.write(`\r\n\x1b[33m[mEngine Terminal]\x1b[0m Conecta el comando PTY en Tauri para activar la shell (${res.error}).\r\n`);
      return;
    }
    terminalStarted = true;
    setTimeout(() => { fitAddon.fit(); pushResize(); }, 100);
  }

  function pushResize() {
    if (xterm && terminalStarted) EngineBridge.terminalResize(xterm.rows, xterm.cols);
  }

  async function loadVisualDir(path) {
    const target = path || visualCurrentPath;
    const res = target
      ? await EngineBridge.fsListDir(target)
      : await (async () => { const h = await EngineBridge.fsHomeDir(); return h.ok ? EngineBridge.fsListDir(h.path) : h; })();
    if (!res || !res.ok) return;
    visualCurrentPath = res.path;
    visualParentPath = res.parent;
    visualEntries = res.entries;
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
    const label = document.querySelector('#visual-detail span:first-child');
    if (!path) {
      nameEl.style.display = 'none';
      label.style.display = 'block';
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
    if (!command) return;

    switchTab('terminal');
    await startTerminalIfNeeded();
    await EngineBridge.terminalWrite(`${command}\n`);
  }

  function bindEvents() {
    document.getElementById('terminal-toggle-bar').addEventListener('click', toggle);
    document.getElementById('term-tab-terminal').addEventListener('click', (e) => { e.stopPropagation(); switchTab('terminal'); });
    document.getElementById('term-tab-visual').addEventListener('click', (e) => { e.stopPropagation(); switchTab('visual'); });
    document.getElementById('btn-run-file').addEventListener('click', runSelectedFile);
  }

  return { bindEvents, loadVisualDir, selectVisualFile };
})();
