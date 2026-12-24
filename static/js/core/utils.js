/**
 * utils.js - Trạng thái toàn cục (appState) và các hàm tiện ích dùng chung
 */

function loadSavedUser() {
  try {
    const raw = localStorage.getItem('quiz_auth_user');
    if (raw) return JSON.parse(raw);
  } catch (e) {}
  return null;
}

window.appState = {
  user: loadSavedUser(),
  userName: loadSavedUser()?.username || '',
  role: loadSavedUser()?.role || 'student',
  activeTab: 'rooms',
  currentRoom: null,
  isCurrentHost: false,
  allRooms: []
};

window.updateNetworkStatus = function(isOnline) {
  const badge = document.getElementById('network-status-badge');
  if (!badge) return;
  if (isOnline) {
    badge.className = 'network-badge';
    badge.innerHTML = '<span class="pulse-dot"></span><span>C Server Trực tuyến</span>';
  } else {
    badge.className = 'network-badge disconnected';
    badge.innerHTML = '<span class="pulse-dot"></span><span>Mất kết nối</span>';
  }
};

window.showToast = function(message, type = 'info') {
  const container = document.getElementById('toast-container');
  if (!container) return;

  const toast = document.createElement('div');
  toast.className = `toast ${type}`;
  toast.innerHTML = `<span>${message}</span>`;
  container.appendChild(toast);

  setTimeout(() => {
    toast.style.opacity = '0';
    toast.style.transform = 'translateX(100%)';
    toast.style.transition = 'all 0.3s ease';
    setTimeout(() => toast.remove(), 300);
  }, 4000);
};

window.showConfirm = function(message, { okText = 'Xác nhận', cancelText = 'Huỷ', danger = false } = {}) {
  return new Promise((resolve) => {
    const container = document.getElementById('toast-container');
    if (!container) {
      resolve(false);
      return;
    }

    container.querySelectorAll('.confirm-toast').forEach((el) => el.remove());

    const card = document.createElement('div');
    card.className = 'toast confirm-toast';
    card.style.cssText = 'flex-direction: column; align-items: stretch; gap: 0.75rem; padding: 1rem 1.15rem; min-width: 300px; max-width: 380px;';
    card.innerHTML = `
      <div style="font-size: 0.9rem; line-height: 1.45; white-space: pre-line; color: var(--text-primary); font-weight: 500;">${escapeHtml(message)}</div>
      <div style="display: flex; justify-content: flex-end; gap: 0.5rem;">
        <button type="button" class="btn btn-sm btn-secondary confirm-cancel-btn">${escapeHtml(cancelText)}</button>
        <button type="button" class="btn btn-sm ${danger ? 'btn-danger' : 'btn-primary'} confirm-ok-btn">${escapeHtml(okText)}</button>
      </div>
    `;

    const cleanup = (result) => {
      card.remove();
      resolve(result);
    };

    card.querySelector('.confirm-cancel-btn')?.addEventListener('click', () => cleanup(false));
    card.querySelector('.confirm-ok-btn')?.addEventListener('click', () => cleanup(true));
    container.prepend(card);
  });
};

window.onBrandClick = function() {
  if (typeof window.isExamRoomActive === 'function' && window.isExamRoomActive()) {
    if (window.wsClient && examEngine.roomCode) {
      window.wsClient.sendCmd('TAB_SWITCH', { room_id: Number(examEngine.roomCode) });
    }
    window.showToast('⚠️ Bạn đang làm bài thi! Hãy nộp bài trước khi rời màn hình thi (đã ghi nhận chuyển tab).', 'warning');
    return;
  }
  if (window.appState.role === 'admin') {
    switchTab('admin');
  } else {
    switchTab('rooms');
  }
};

function debounce(func, wait) {
  let timeout;
  return function(...args) {
    clearTimeout(timeout);
    timeout = setTimeout(() => func.apply(this, args), wait);
  };
}

function escapeHtml(str) {
  if (!str) return '';
  return String(str)
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;')
    .replace(/'/g, '&#039;');
}
