// Módulo de integración de Monaco Editor (Lua, C++, GLSL, CFG, JSON)

const EXT_TO_LANGUAGE = {
  lua: 'lua', cfg: 'ini', ini: 'ini', toml: 'ini',
  c: 'c', h: 'c', cpp: 'cpp', hpp: 'cpp', cc: 'cpp',
  glsl: 'c', vs: 'c', fs: 'c', vert: 'c', frag: 'c',
  json: 'json', md: 'markdown', txt: 'plaintext',
  js: 'javascript', ts: 'typescript', py: 'python',
  html: 'html', css: 'css', sh: 'shell', yaml: 'yaml', yml: 'yaml', rs: 'rust'
};

const LANGUAGE_OPTIONS = [
  'lua', 'cpp', 'c', 'ini', 'json', 'rust', 'python',
  'javascript', 'typescript', 'markdown', 'shell', 'yaml', 'plaintext'
];

let monacoReady = false;
let monacoLoadPromise = null;

function languageForFile(name) {
  const base = name.split('/').pop().split('\\').pop().toLowerCase();
  const ext = base.includes('.') ? base.split('.').pop() : '';
  return EXT_TO_LANGUAGE[ext] || 'plaintext';
}

function ensureMonacoLoaded() {
  if (monacoReady) return Promise.resolve();
  if (monacoLoadPromise) return monacoLoadPromise;
  if (typeof require === 'undefined') {
    return Promise.reject(new Error('Monaco loader not available.'));
  }
  monacoLoadPromise = new Promise((resolve, reject) => {
    require.config({ paths: { vs: './assets/vendor/monaco-editor/min/vs' } });
    require(['vs/editor/editor.main'], () => {
      monacoReady = true;
      resolve();
    }, (err) => {
      monacoLoadPromise = null;
      reject(err || new Error('Monaco load failed'));
    });
  });
  return monacoLoadPromise;
}

function buildEditorToolbar(toolbarEl, getEditor) {
  const st = { wordWrap: 'on', minimap: false, fontSize: 13, theme: 'vs-dark' };
  const uid = toolbarEl.id;
  toolbarEl.innerHTML =
    `<select id="${uid}-lang" title="Language"></select>` +
    `<button id="${uid}-wrap" class="active" title="Toggle word wrap">Wrap</button>` +
    `<button id="${uid}-minimap" title="Toggle minimap">Minimap</button>` +
    `<button id="${uid}-font-minus" title="Smaller font">A−</button>` +
    `<button id="${uid}-font-plus" title="Bigger font">A+</button>` +
    `<button id="${uid}-theme" title="Toggle theme">Light</button>`;

  const langSelect = toolbarEl.querySelector(`#${uid}-lang`);
  langSelect.innerHTML = LANGUAGE_OPTIONS.map(l => `<option value="${l}">${l}</option>`).join('');

  langSelect.addEventListener('change', () => {
    const ed = getEditor();
    if (ed) monaco.editor.setModelLanguage(ed.getModel(), langSelect.value);
  });

  const wrapBtn = toolbarEl.querySelector(`#${uid}-wrap`);
  wrapBtn.addEventListener('click', () => {
    st.wordWrap = st.wordWrap === 'on' ? 'off' : 'on';
    wrapBtn.classList.toggle('active', st.wordWrap === 'on');
    const ed = getEditor();
    if (ed) ed.updateOptions({ wordWrap: st.wordWrap });
  });

  const minimapBtn = toolbarEl.querySelector(`#${uid}-minimap`);
  minimapBtn.addEventListener('click', () => {
    st.minimap = !st.minimap;
    minimapBtn.classList.toggle('active', st.minimap);
    const ed = getEditor();
    if (ed) ed.updateOptions({ minimap: { enabled: st.minimap } });
  });

  toolbarEl.querySelector(`#${uid}-font-minus`).addEventListener('click', () => {
    st.fontSize = Math.max(9, st.fontSize - 1);
    const ed = getEditor();
    if (ed) ed.updateOptions({ fontSize: st.fontSize });
  });

  toolbarEl.querySelector(`#${uid}-font-plus`).addEventListener('click', () => {
    st.fontSize = Math.min(28, st.fontSize + 1);
    const ed = getEditor();
    if (ed) ed.updateOptions({ fontSize: st.fontSize });
  });

  const themeBtn = toolbarEl.querySelector(`#${uid}-theme`);
  themeBtn.addEventListener('click', () => {
    st.theme = st.theme === 'vs-dark' ? 'vs' : 'vs-dark';
    themeBtn.textContent = st.theme === 'vs-dark' ? 'Light' : 'Dark';
    monaco.editor.setTheme(st.theme);
  });

  return {
    setLanguage: (lang) => { langSelect.value = lang; },
    initialOptions: () => ({
      wordWrap: st.wordWrap,
      minimap: { enabled: st.minimap },
      fontSize: st.fontSize,
      theme: st.theme
    })
  };
}
