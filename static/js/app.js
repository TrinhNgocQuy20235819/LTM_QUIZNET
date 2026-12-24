/**
 * app.js - Điểm khởi chạy Trung tâm Giao diện Ứng dụng (Single Page Application)
 * Điều phối Theme, Điều hướng Tab, Modal chung và khởi tạo các module tính năng.
 */

document.addEventListener('DOMContentLoaded', () => {
  initTheme();
  initAuthSystem();
  initNavigation();
  initModals();
  initRoomsTab();
  initRoomLobby();
  initPracticeTab();
  initQuestionBankTab();
  initHistoryTab();
  initAdminTab();

  // Kết nối WebSocket Sảnh
  wsClient.connectLobby((rooms) => {
    window.appState.allRooms = rooms;
    renderRoomsList(rooms);
  });

  if (window.appState.user) {
    applyUserSession(window.appState.user);

    // Nếu sinh viên vừa F5 giữa lúc đang làm bài trong phòng -> tự kết nối lại và khôi phục đề + đáp án
    const savedRaw = sessionStorage.getItem('active_exam_room');
    if (savedRaw && typeof joinRoom === 'function') {
      try {
        const saved = JSON.parse(savedRaw);
        if (saved && saved.roomCode) {
          joinRoom(saved.roomCode);
        }
      } catch (_) {
        sessionStorage.removeItem('active_exam_room');
      }
    }
  } else {
    openAuthModal();
  }
});

// ==========================================
// QUẢN LÝ GIAO DIỆN SÁNG / TỐI (THEME)
// ==========================================
function initTheme() {
  const savedTheme = localStorage.getItem('quiz_theme') || 'light';
  applyTheme(savedTheme);

  const toggleBtn = document.getElementById('btn-toggle-theme');
  if (toggleBtn) {
    toggleBtn.addEventListener('click', () => {
      const current = document.documentElement.getAttribute('data-theme') === 'dark' ? 'dark' : 'light';
      const next = (current === 'light') ? 'dark' : 'light';
      applyTheme(next);
      localStorage.setItem('quiz_theme', next);
      if (window.appState && window.appState.activeTab === 'history') {
        loadHistoryAndAnalytics();
      }
    });
  }
}

function applyTheme(theme) {
  const iconEl = document.getElementById('theme-toggle-icon');
  const textEl = document.getElementById('theme-toggle-text');

  if (theme === 'dark') {
    document.documentElement.setAttribute('data-theme', 'dark');
    if (iconEl) iconEl.textContent = '☀️';
    if (textEl) textEl.textContent = 'Sáng';
  } else {
    document.documentElement.removeAttribute('data-theme');
    if (iconEl) iconEl.textContent = '🌙';
    if (textEl) textEl.textContent = 'Tối';
  }
}

// ==========================================
// ĐIỀU HƯỚNG TAB
// ==========================================
function initNavigation() {
  const tabBtns = document.querySelectorAll('.nav-tab-btn');
  tabBtns.forEach(btn => {
    btn.addEventListener('click', () => {
      const tabId = btn.getAttribute('data-tab');
      switchTab(tabId);
    });
  });
}

function switchTab(tabId) {
  if (typeof window.isExamRoomActive === 'function' && window.isExamRoomActive()) {
    if (window.wsClient && examEngine.roomCode) {
      window.wsClient.sendCmd('TAB_SWITCH', { room_id: Number(examEngine.roomCode) });
    }
    window.showToast('⚠️ Bạn đang làm bài thi! Hãy nộp bài trước khi chuyển sang mục khác (đã ghi nhận chuyển tab).', 'warning');
    return;
  }

  const role = window.appState.role;
  if (role === 'student' && (tabId === 'bank' || tabId === 'admin')) {
    window.showToast('Sinh viên không có quyền truy cập mục này!', 'error');
    tabId = 'rooms';
  }
  if (role === 'admin' && tabId !== 'admin') {
    tabId = 'admin';
  }

  window.appState.activeTab = tabId;

  document.querySelectorAll('.nav-tab-btn').forEach(btn => {
    if (btn.getAttribute('data-tab') === tabId) {
      btn.classList.add('active');
    } else {
      btn.classList.remove('active');
    }
  });

  document.querySelectorAll('.tab-pane').forEach(pane => pane.classList.remove('active'));
  const targetPane = document.getElementById(`tab-${tabId}`);
  if (targetPane) targetPane.classList.add('active');

  if (tabId === 'rooms') {
    loadRoomsREST();
  } else if (tabId === 'practice') {
    if (typeof loadPracticeRooms === 'function') loadPracticeRooms();
  } else if (tabId === 'bank') {
    loadQuestionsBank();
  } else if (tabId === 'history') {
    loadHistoryAndAnalytics();
  } else if (tabId === 'admin') {
    loadAdminDashboard();
  }
}

// ==========================================
// QUẢN LÝ MODAL CHUNG & ĐIỀU KHIỂN LÀM BÀI
// ==========================================
function initModals() {
  document.querySelectorAll('.modal-close-btn, .btn-close-modal').forEach(btn => {
    btn.addEventListener('click', () => {
      document.querySelectorAll('.modal-backdrop').forEach(m => {
        if (m.id !== 'modal-auth' || window.appState.user) {
          m.classList.remove('active');
        }
      });
    });
  });

  document.querySelectorAll('.modal-backdrop').forEach(modal => {
    modal.addEventListener('click', (e) => {
      if (e.target === modal && (modal.id !== 'modal-auth' || window.appState.user)) {
        modal.classList.remove('active');
      }
    });
  });

  document.getElementById('btn-prev-question')?.addEventListener('click', () => examEngine.prevQuestion());
  document.getElementById('btn-next-question')?.addEventListener('click', () => examEngine.nextQuestion());
  document.getElementById('btn-flag-question')?.addEventListener('click', () => examEngine.toggleFlagCurrent());
  document.getElementById('btn-submit-exam')?.addEventListener('click', () => examEngine.submitExam(true));
}
