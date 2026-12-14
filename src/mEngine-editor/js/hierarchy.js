// Hierarchy: arbol de objetos del nivel (el mismo que ve la vista Scene y edita el Inspector).

const Hierarchy = (() => {
  let filter = '';

  function render() {
    const list = document.getElementById('entity-list');
    const objs = Level.objects;
    const q = filter.trim().toLowerCase();

    const rows = [];
    objs.forEach((o, i) => {
      if (q && !o.name.toLowerCase().includes(q) && !o.type.includes(q)) return;
      const t = Level.info(o.type);
      rows.push(`
        <div class="h-row ${i === Level.selected ? 'selected' : ''}" data-i="${i}">
          <span class="h-icon h-${escapeHtml(o.type)}">${t.icon}</span>
          <span class="h-name" title="${escapeHtml(o.name)}">${escapeHtml(o.name)}</span>
          <button class="h-del" data-del="${i}" title="Delete (Del)">✕</button>
        </div>`);
    });

    const file = Level.path.split('/').pop();
    const mark = Level.dirty ? '<span class="dirty-dot" title="Cambios sin guardar">●</span>' : '';
    const src = Level.source === 'demo' ? '<span class="h-tag">demo</span>' : '';

    list.innerHTML = `
      <div class="h-root">
        <span class="chev">▾</span>
        <span class="h-root-name">${escapeHtml(file)}</span>${mark}${src}
        <span class="h-count">${objs.length}</span>
      </div>
      <div class="h-children">${rows.join('') || '<div class="explorer-empty">Sin objetos.<br>Usa “+” para crear uno.</div>'}</div>`;

    const sel = list.querySelector('.h-row.selected');
    if (sel) sel.scrollIntoView({ block: 'nearest' });
  }

  function addMenuItems() {
    const menu = document.getElementById('hier-add-menu');
    menu.innerHTML = Object.keys(Level.TYPES).map(k =>
      `<button data-add="${k}"><span class="h-icon h-${k}">${Level.TYPES[k].icon}</span>${Level.TYPES[k].label}</button>`
    ).join('');
  }

  function bindEvents() {
    const list = document.getElementById('entity-list');
    const menu = document.getElementById('hier-add-menu');

    list.addEventListener('click', (e) => {
      const del = e.target.closest('[data-del]');
      if (del) { Level.remove(parseInt(del.dataset.del, 10)); return; }
      const row = e.target.closest('.h-row');
      if (row) Level.select(parseInt(row.dataset.i, 10));
    });
    list.addEventListener('dblclick', (e) => {
      const row = e.target.closest('.h-row');
      if (row) { Level.select(parseInt(row.dataset.i, 10)); SceneView.focusSelected(); }
    });

    document.getElementById('hier-search').addEventListener('input', (e) => {
      filter = e.target.value;
      render();
    });

    addMenuItems();
    document.getElementById('btn-add-entity').addEventListener('click', (e) => {
      e.stopPropagation();
      menu.classList.toggle('open');
    });
    menu.addEventListener('click', (e) => {
      const b = e.target.closest('[data-add]');
      if (!b) return;
      Level.add(b.dataset.add, SceneView.getTarget());
      menu.classList.remove('open');
    });
    document.addEventListener('click', () => menu.classList.remove('open'));

    Level.on((kind, extra) => {
      if (kind === 'update') {
        // arrastrar en la escena no cambia la lista; solo nombre/tipo
        if (extra.patch && ('name' in extra.patch || 'type' in extra.patch)) render();
        return;
      }
      render();
    });
    render();
  }

  return { bindEvents, render };
})();
