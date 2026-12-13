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

window.onBrandClick = function() {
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
