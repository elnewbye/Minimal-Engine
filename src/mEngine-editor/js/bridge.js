/**
 * EngineBridge: Capa de abstracción para Tauri (Rust) y el motor C++ (WebSocket).
 * Reemplaza por completo la antigua dependencia de pywebview y Spotify.
 */
const EngineBridge = (() => {
  let ws = null;

  function isTauri() {
    return typeof window !== 'undefined' && window.__TAURI__ !== undefined;
  }

  async function invoke(cmd, args = {}) {
    if (isTauri()) {
      return await window.__TAURI__.core.invoke(cmd, args);
    }
    // Fallback local en navegador puro (mock para desarrollo UI sin Tauri)
    console.warn(`[EngineBridge] Mock invoke: ${cmd}`, args);
    return { ok: false, error: 'Tauri backend not attached yet.' };
  }

  function connectRuntimeWS(url = 'ws://127.0.0.1:9001') {
    try {
      ws = new WebSocket(url);
      ws.onopen = () => {
        document.getElementById('dot-runtime').className = 'dot live';
        document.getElementById('text-runtime').textContent = 'C++ runtime connected';
      };
      ws.onclose = () => {
        document.getElementById('dot-runtime').className = 'dot';
        document.getElementById('text-runtime').textContent = 'runtime disconnected';
      };
      ws.onmessage = (ev) => {
        try {
          const msg = JSON.parse(ev.data);
          if (msg.type === 'director_phase') {
            document.getElementById('director-phase').textContent = msg.phase;
          }
        } catch (_) {}
      };
    } catch (err) {
      console.error('WS connect error:', err);
    }
  }

  function sendToEngine(payload) {
    if (ws && ws.readyState === WebSocket.OPEN) {
      ws.send(JSON.stringify(payload));
      return true;
    }
    return false;
  }

  return {
    invoke,
    connectRuntimeWS,
    sendToEngine,
    // File system commands (a implementar en src-tauri/src/main.rs)
    listProjectFiles: () => invoke('list_project_files'),
    readProjectFile: (name) => invoke('read_project_file', { name }),
    saveProjectFile: (name, text) => invoke('save_project_file', { name, text }),
    createProjectFile: (name) => invoke('create_project_file', { name }),
    deleteProjectFile: (name) => invoke('delete_project_file', { name }),
    fsHomeDir: () => invoke('fs_home_dir'),
    fsSrcDir: () => invoke('fs_src_dir'),
    listAssetFiles: (subdir, exts) => invoke('list_asset_files', { subdir, exts }),
    fsListDir: (path) => invoke('fs_list_dir', { path }),
    fsReadFile: (path) => invoke('fs_read_file', { path }),
    fsReadBase64: (path) => invoke('fs_read_base64', { path }),
    fsWriteFile: (path, text) => invoke('fs_write_file', { path, text }),
    fsCreateFile: (dir, name) => invoke('fs_create_file', { dir, name }),
    fsCreateFolder: (dir, name) => invoke('fs_create_folder', { dir, name }),
    fsDeletePath: (path) => invoke('fs_delete_path', { path }),
    // Terminal PTY commands (Tauri portable-pty)
    terminalStart: () => invoke('terminal_start'),
    terminalWrite: (data) => invoke('terminal_write', { data }),
    terminalResize: (rows, cols) => invoke('terminal_resize', { rows, cols })
  };
})();
