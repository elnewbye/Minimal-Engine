// Módulo de Canvas de Nodos y Flujo de Nivel (Fabric.js)

const NodeCanvas = (() => {
  let fabricCanvas = null;
  let drawMode = false;
  let currentColor = '#F4FB26';
  let originPanelId = null;

  function ensureInit() {
    if (fabricCanvas) {
      resize();
      return;
    }
    const wrapper = document.getElementById('canvas-wrapper');
    const canvasEl = document.getElementById('mindMapCanvas');
    if (!wrapper || !canvasEl || wrapper.clientWidth === 0 || wrapper.clientHeight === 0) return;

    canvasEl.width = wrapper.clientWidth;
    canvasEl.height = wrapper.clientHeight;

    fabricCanvas = new fabric.Canvas('mindMapCanvas', {
      backgroundColor: 'transparent',
      selection: true,
      preserveObjectStacking: true
    });

    fabricCanvas.on('selection:created', () => { if (drawMode) setDrawMode(false); });
    fabricCanvas.on('selection:updated', () => { if (drawMode) setDrawMode(false); });
  }

  function resize() {
    if (!fabricCanvas) return;
    const wrapper = document.getElementById('canvas-wrapper');
    if (!wrapper || wrapper.clientWidth === 0 || wrapper.clientHeight === 0) return;
    fabricCanvas.setWidth(wrapper.clientWidth);
    fabricCanvas.setHeight(wrapper.clientHeight);
    fabricCanvas.calcOffset();
    fabricCanvas.renderAll();
  }

  function setDrawMode(on) {
    drawMode = on;
    if (fabricCanvas) {
      fabricCanvas.isDrawingMode = on;
      if (on) fabricCanvas.freeDrawingBrush.color = currentColor;
    }
    const btn = document.getElementById('btn-draw-mode');
    if (btn) btn.classList.toggle('active', on);
  }

  function addNode() {
    ensureInit();
    if (!fabricCanvas) return;
    const text = prompt('Nombre del nodo / estado (ej. SUSTAIN_PEAK):') || 'Node';
    const w = Math.max(130, text.length * 9 + 36);
    const rect = new fabric.Rect({
      width: w, height: 40, fill: currentColor, rx: 8, ry: 8,
      stroke: '#232529', strokeWidth: 1,
      left: fabricCanvas.width / 2 - w / 2,
      top: fabricCanvas.height / 2 - 20
    });
    const label = new fabric.Text(text, {
      fontSize: 13, fontFamily: 'IBM Plex Mono, monospace', fontWeight: '600',
      fill: '#17180A',
      left: fabricCanvas.width / 2 - w / 2 + 12,
      top: fabricCanvas.height / 2 - 8
    });
    const group = new fabric.Group([rect, label], { hasControls: true });
    fabricCanvas.add(group);
    fabricCanvas.setActiveObject(group);
    fabricCanvas.renderAll();
  }

  function addText() {
    ensureInit();
    if (!fabricCanvas) return;
    const text = prompt('Anotación:') || 'Nota';
    const t = new fabric.Text(text, {
      fontSize: 16, fontFamily: 'Inter, sans-serif',
      fill: currentColor,
      left: fabricCanvas.width / 2, top: fabricCanvas.height / 2
    });
    fabricCanvas.add(t);
    fabricCanvas.setActiveObject(t);
    fabricCanvas.renderAll();
  }

  function deleteSelected() {
    if (!fabricCanvas) return;
    const active = fabricCanvas.getActiveObject();
    if (active) {
      fabricCanvas.remove(active);
      fabricCanvas.discardActiveObject();
      fabricCanvas.renderAll();
    }
  }

  function clearAll() {
    if (!fabricCanvas) return;
    fabricCanvas.clear();
    fabricCanvas.backgroundColor = 'transparent';
    fabricCanvas.renderAll();
  }

  function open(fromPanelId = null) {
    originPanelId = fromPanelId;
    if (fromPanelId) {
      document.getElementById(fromPanelId).classList.remove('open');
    }
    document.getElementById('panel-canvas').classList.add('open');
    setTimeout(() => { ensureInit(); resize(); }, 50);
  }

  function close() {
    document.getElementById('panel-canvas').classList.remove('open');
    if (originPanelId) {
      document.getElementById(originPanelId).classList.add('open');
      originPanelId = null;
    }
  }

  function bindEvents() {
    document.getElementById('btn-open-canvas').addEventListener('click', () => open(null));
    document.getElementById('btn-close-canvas').addEventListener('click', close);
    document.getElementById('btn-canvas-node').addEventListener('click', addNode);
    document.getElementById('btn-canvas-text').addEventListener('click', addText);
    document.getElementById('btn-draw-mode').addEventListener('click', () => { ensureInit(); setDrawMode(!drawMode); });
    document.getElementById('canvas-color').addEventListener('change', (e) => {
      currentColor = e.target.value;
      if (drawMode && fabricCanvas) fabricCanvas.freeDrawingBrush.color = currentColor;
    });
    document.getElementById('btn-canvas-delete').addEventListener('click', deleteSelected);
    document.getElementById('btn-canvas-clear').addEventListener('click', clearAll);

    document.querySelectorAll('.btn-canvas-toggle').forEach(btn => {
      btn.addEventListener('click', () => open(btn.dataset.origin));
    });
  }

  return { resize, bindEvents };
})();
