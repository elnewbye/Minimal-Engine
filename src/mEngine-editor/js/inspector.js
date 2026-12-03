// Módulo de Widgets Flotantes: AI Director Inspector + Dev Tasks

const Inspector = (() => {
  let tasks = [
    { text: 'Conectar modelos .glb e instancing', done: false },
    { text: 'Integrar AI Director en C++ + Lua', done: false }
  ];

  function renderTasks() {
    renderIfChanged('tasks', tasks, () => {
      const list = document.getElementById('todo-list');
      list.innerHTML = tasks.map((t, i) => `
        <div class="todo-item ${t.done ? 'done' : ''}">
          <div class="todo-check ${t.done ? 'done' : ''}" onclick="Inspector.toggleTask(${i})">${t.done ? '✓' : ''}</div>
          <div class="todo-text">${escapeHtml(t.text)}</div>
          <button class="todo-del" onclick="Inspector.deleteTask(${i})">✕</button>
        </div>
      `).join('') || '<div style="font-size:11px; color:var(--text-faint);">No tasks yet.</div>';
    });
  }

  function addTask() {
    const input = document.getElementById('input-todo');
    const text = input.value.trim();
    if (!text) return;
    tasks.push({ text, done: false });
    input.value = '';
    renderTasks();
  }

  function toggleTask(i) { tasks[i].done = !tasks[i].done; renderTasks(); }
  function deleteTask(i) { tasks.splice(i, 1); renderTasks(); }

  function bindEvents() {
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
      const config = {
        cmd: 'configure_director',
        peak_threshold: parseFloat(sliderPeak.value),
        max_threat_budget: parseInt(sliderBudget.value, 10),
        acoustic_medium: mediumSelect.value
      };
      const sent = EngineBridge.sendToEngine(config);
      showToast('AI Director', sent ? 'Parámetros enviados al motor C++.' : 'Guardado localmente (motor offline).');
    });

    document.getElementById('btn-add-todo').addEventListener('click', addTask);
    document.getElementById('input-todo').addEventListener('keydown', (e) => {
      if (e.key === 'Enter') addTask();
    });

    renderTasks();
  }

  return { bindEvents, toggleTask, deleteTask };
})();
