// Utilidades compartidas de UI y seguridad

function escapeHtml(str) {
  const d = document.createElement('div');
  d.textContent = str;
  return d.innerHTML;
}

function escapeAttrJs(str) {
  return String(str)
    .replace(/&/g, '&amp;')
    .replace(/\\/g, '\\\\')
    .replace(/'/g, "\\'")
    .replace(/"/g, '&quot;');
}

const _renderHashes = {};
function renderIfChanged(key, data, renderFn) {
  const hash = JSON.stringify(data);
  if (_renderHashes[key] === hash) return;
  _renderHashes[key] = hash;
  renderFn();
}

function showToast(title, message) {
  const toast = document.createElement('div');
  toast.className = 'toast';
  toast.innerHTML = `<div class="t-title">${escapeHtml(title)}</div><div>${escapeHtml(message)}</div>`;
  document.body.appendChild(toast);
  setTimeout(() => toast.remove(), 4000);
}
