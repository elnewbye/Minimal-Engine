// Módulo de Jerarquía de Escena / Entidades del Nivel

const Hierarchy = (() => {
  let entities = [
    { id: 'player_spawn', type: 'spawn', pos: '0, 10, -50' },
    { id: 'sun_main', type: 'light', pos: '500, 800, 200' },
    { id: 'ambush_zone_01', type: 'trigger', pos: '0, 0, 200' }
  ];

  function render() {
    renderIfChanged('entities', entities, () => {
      const list = document.getElementById('entity-list');
      list.innerHTML = entities.map((e, i) => `
        <div class="entity-row">
          <span class="etype">${escapeHtml(e.type)}</span>
          <span class="ename" title="${escapeHtml(e.id)}">${escapeHtml(e.id)}</span>
          <span class="epos">${escapeHtml(e.pos)}</span>
          <button onclick="Hierarchy.remove(${i})" title="Delete">✕</button>
        </div>
      `).join('');
    });
  }

  function add() {
    const nameInput = document.getElementById('input-entity-name');
    const typeSelect = document.getElementById('input-entity-type');
    const posInput = document.getElementById('input-entity-pos');

    const id = nameInput.value.trim();
    if (!id) {
      showToast('Hierarchy', 'Escribe un ID para la entidad.');
      return;
    }
    const entity = {
      id,
      type: typeSelect.value,
      pos: posInput.value.trim() || '0, 0, 0'
    };
    entities.push(entity);
    nameInput.value = '';
    render();
    EngineBridge.sendToEngine({ cmd: 'spawn_entity', entity });
  }

  function remove(index) {
    const removed = entities.splice(index, 1)[0];
    render();
    if (removed) {
      EngineBridge.sendToEngine({ cmd: 'remove_entity', id: removed.id });
    }
  }

  function bindEvents() {
    document.getElementById('btn-add-entity').addEventListener('click', add);
    render();
  }

  return { bindEvents, remove };
})();
