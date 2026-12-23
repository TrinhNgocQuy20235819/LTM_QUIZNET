/**
 * app.js - Trình điều phối Trung tâm Giao diện Ứng dụng (Single Page Application)
 * Hỗ trợ Phân quyền 3 Vai trò trên C Server:
 * - Sinh viên (student): Tham gia phòng thi (nhận đề random riêng), Luyện tập, Xem thống kê cá nhân. Không được tạo phòng hay xem kho đề.
 * - Giảng viên (teacher): Quản lý & Tạo phòng thi, Tạo & Quản lý ngân hàng câu hỏi, Random đề cho từng SV, Xem thống kê toàn bộ SV tham gia thi.
 * - Quản trị viên (admin): Phân quyền Giảng viên / Sinh viên, Sao lưu & Khôi phục / Reset CSDL.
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

document.addEventListener('DOMContentLoaded', () => {
  initTheme();
  initAuthSystem();
  initNavigation();
  initModals();
  initPracticeTab();
  initQuestionBankTab();
  initAdminTab();

  // Kết nối WebSocket Sảnh
  wsClient.connectLobby((rooms) => {
    window.appState.allRooms = rooms;
    renderRoomsList(rooms);
  });

  if (window.appState.user) {
    applyUserSession(window.appState.user);

    // Nếu vừa F5 giữa lúc đang thi phòng -> quay thẳng lại phòng thi thay vì ở màn hình chính
    const savedRaw = sessionStorage.getItem('active_exam_room');
    if (savedRaw && typeof examEngine !== 'undefined') {
      try {
        const saved = JSON.parse(savedRaw);
        if (saved && saved.roomCode) {
          joinRoom(saved.roomCode);
        }
      } catch (e) {
        sessionStorage.removeItem('active_exam_room');
      }
    }
  } else {
    openAuthModal();
  }
});

window.onBrandClick = function() {
  if (window.appState.role === 'admin') {
    switchTab('admin');
  } else {
    switchTab('rooms');
  }
};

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
// HỆ THỐNG ĐĂNG NHẬP, ĐĂNG KÝ & PHÂN QUYỀN 3 VAI TRÒ
// ==========================================
function initAuthSystem() {
  document.getElementById('btn-logout')?.addEventListener('click', () => {
    wsClient.disconnectRoom();
    openAuthModal();
  });

  document.getElementById('btn-user-profile')?.addEventListener('click', () => {
    openAuthModal();
  });

  document.getElementById('form-login')?.addEventListener('submit', async (e) => {
    e.preventDefault();
    const u = document.getElementById('login-username').value.trim();
    const p = document.getElementById('login-password').value;
    try {
      const res = await API.login(u, p);
      if (res.success && res.user) {
        document.getElementById('modal-auth')?.classList.remove('active');
        applyUserSession(res.user);
        window.showToast(`Xin chào ${res.user.full_name || res.user.username}!`, 'success');
      }
    } catch (err) {
      alert(err.message);
    }
  });

  document.getElementById('form-register')?.addEventListener('submit', async (e) => {
    e.preventDefault();
    const fn = document.getElementById('reg-fullname').value.trim();
    const u = document.getElementById('reg-username').value.trim();
    const p = document.getElementById('reg-password').value;
    try {
      const res = await API.register(u, p, fn);
      if (res.success && res.user) {
        document.getElementById('modal-auth')?.classList.remove('active');
        applyUserSession(res.user);
        window.showToast('Đăng ký và đăng nhập tài khoản Sinh viên thành công!', 'success');
      }
    } catch (err) {
      alert(err.message);
    }
  });
}

window.switchAuthMode = function(mode) {
  const loginForm = document.getElementById('form-login');
  const regForm = document.getElementById('form-register');
  const btnLogin = document.getElementById('tab-btn-login');
  const btnReg = document.getElementById('tab-btn-register');

  if (mode === 'register') {
    if (loginForm) loginForm.style.display = 'none';
    if (regForm) regForm.style.display = 'block';
    if (btnLogin) btnLogin.className = 'btn btn-secondary btn-sm';
    if (btnReg) btnReg.className = 'btn btn-primary btn-sm';
  } else {
    if (loginForm) loginForm.style.display = 'block';
    if (regForm) regForm.style.display = 'none';
    if (btnLogin) btnLogin.className = 'btn btn-primary btn-sm';
    if (btnReg) btnReg.className = 'btn btn-secondary btn-sm';
  }
};

window.quickLogin = async function(username, password) {
  try {
    const res = await API.login(username, password);
    if (res.success && res.user) {
      document.getElementById('modal-auth')?.classList.remove('active');
      applyUserSession(res.user);
      const roleVN = res.user.role === 'admin' ? 'Quản trị viên (Admin)' : (res.user.role === 'teacher' ? 'Giảng viên' : 'Sinh viên');
      window.showToast(`Đã đăng nhập với quyền ${roleVN}: ${res.user.full_name || res.user.username}`, 'success');
    }
  } catch (err) {
    alert('Lỗi đăng nhập nhanh: ' + err.message);
  }
};

function openAuthModal() {
  window.switchAuthMode('login');
  document.getElementById('modal-auth')?.classList.add('active');
}

function applyUserSession(user) {
  window.appState.user = user;
  window.appState.userName = user.username;
  window.appState.role = user.role || 'student';
  localStorage.setItem('quiz_auth_user', JSON.stringify(user));

  // Cập nhật Header
  const nameEl = document.getElementById('header-user-name');
  const avatarEl = document.getElementById('header-user-avatar');
  const roleBadge = document.getElementById('header-user-role-badge');

  if (nameEl) nameEl.textContent = user.full_name || user.username;
  if (avatarEl) avatarEl.textContent = (user.full_name || user.username).charAt(0).toUpperCase();

  if (roleBadge) {
    if (user.role === 'admin') {
      roleBadge.textContent = '🛡️ Quản trị viên';
      roleBadge.style.color = '#f87171';
    } else if (user.role === 'teacher') {
      roleBadge.textContent = '👨‍🏫 Giảng viên';
      roleBadge.style.color = '#a5b4fc';
    } else {
      roleBadge.textContent = '🎓 Sinh viên';
      roleBadge.style.color = '#34d399';
    }
  }

  // Phân quyền hiển thị Menu Tabs & Nút chức năng
  const navRooms = document.getElementById('nav-btn-rooms');
  const navPractice = document.getElementById('nav-btn-practice');
  const navBank = document.getElementById('nav-btn-bank');
  const navHistory = document.getElementById('nav-btn-history');
  const navAdmin = document.getElementById('nav-btn-admin');
  const btnCreateRoom = document.getElementById('btn-open-create-room');

  const navRoomsLabel = document.getElementById('nav-rooms-label');
  const navHistoryLabel = document.getElementById('nav-history-label');
  const roomsTitle = document.getElementById('rooms-section-title');
  const roomsDesc = document.getElementById('rooms-section-desc');

  if (user.role === 'admin') {
    // Admin chỉ tập trung vào quản lý hệ thống: Phân quyền Giảng viên/Sinh viên & Khôi phục CSDL
    if (navRooms) navRooms.style.display = 'none';
    if (navPractice) navPractice.style.display = 'none';
    if (navBank) navBank.style.display = 'none';
    if (navHistory) navHistory.style.display = 'none';
    if (navAdmin) navAdmin.style.display = 'inline-flex';
    if (btnCreateRoom) btnCreateRoom.style.display = 'none';
    switchTab('admin');
  } else if (user.role === 'teacher') {
    // Giảng viên: Quản lý phòng thi, Tạo phòng thi, Tạo ngân hàng câu hỏi, Random đề cho SV, Coi thống kê các SV tham gia
    if (navRooms) navRooms.style.display = 'inline-flex';
    if (navPractice) navPractice.style.display = 'inline-flex';
    if (navBank) navBank.style.display = 'inline-flex';
    if (navHistory) navHistory.style.display = 'inline-flex';
    if (navAdmin) navAdmin.style.display = 'none';
    if (btnCreateRoom) btnCreateRoom.style.display = 'inline-flex';

    if (navRoomsLabel) navRoomsLabel.textContent = 'Quản Lý Phòng Thi';
    if (navHistoryLabel) navHistoryLabel.textContent = 'Thống Kê Sinh Viên';
    if (roomsTitle) roomsTitle.innerHTML = '<span>🏢</span> Quản Lý Phòng Thi (Giảng Viên)';
    if (roomsDesc) roomsDesc.textContent = 'Tạo phòng thi mới, tự động random câu hỏi riêng cho từng sinh viên tham gia và điều phối kỳ thi';

    switchTab('rooms');
  } else {
    // Sinh viên: Không được tạo phòng thi, không được xem ngân hàng đề thi
    if (navRooms) navRooms.style.display = 'inline-flex';
    if (navPractice) navPractice.style.display = 'inline-flex';
    if (navBank) navBank.style.display = 'none';
    if (navHistory) navHistory.style.display = 'inline-flex';
    if (navAdmin) navAdmin.style.display = 'none';
    if (btnCreateRoom) btnCreateRoom.style.display = 'none';

    if (navRoomsLabel) navRoomsLabel.textContent = 'Phòng Thi';
    if (navHistoryLabel) navHistoryLabel.textContent = 'Lịch Sử & Thống Kê';
    if (roomsTitle) roomsTitle.innerHTML = '<span>🏢</span> Danh Sách Phòng Thi Trực Tuyến';
    if (roomsDesc) roomsDesc.textContent = 'Chọn phòng thi do Giảng viên mở để tham gia — Mỗi sinh viên sẽ nhận một bộ câu hỏi ngẫu nhiên riêng';

    switchTab('rooms');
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
  const role = window.appState.role;
  // Chặn Sinh viên mở tab Ngân hàng câu hỏi hoặc Admin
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
  } else if (tabId === 'bank') {
    loadQuestionsBank();
  } else if (tabId === 'history') {
    loadHistoryAndAnalytics();
  } else if (tabId === 'admin') {
    loadAdminDashboard();
  }
}

// ==========================================
// TAB 1: PHÒNG THI TRỰC TUYẾN
// ==========================================
async function loadRoomsREST() {
  const res = await API.getRooms();
  window.appState.allRooms = res.rooms || [];
  renderRoomsList(window.appState.allRooms);
}

function renderRoomsList(rooms) {
  const container = document.getElementById('rooms-grid-container');
  if (!container) return;

  const isTeacher = (window.appState.role === 'teacher');
  const currentFilter = document.querySelector('.filter-pill-btn.active')?.getAttribute('data-filter') || 'all';
  const searchTerm = (document.getElementById('input-search-room')?.value || '').toLowerCase().trim();

  let filtered = rooms.filter(r => {
    if (currentFilter !== 'all' && r.status !== currentFilter) return false;
    if (searchTerm) {
      const matchName = r.room_name.toLowerCase().includes(searchTerm);
      const matchCode = r.room_code.toLowerCase().includes(searchTerm);
      const matchHost = r.host_name.toLowerCase().includes(searchTerm);
      return matchName || matchCode || matchHost;
    }
    return true;
  });

  if (filtered.length === 0) {
    container.innerHTML = `
      <div style="grid-column: 1/-1; text-align: center; padding: 3rem 1rem; color: var(--text-muted);">
        <p style="font-size: 1.1rem; margin-bottom: 0.5rem;">Không tìm thấy phòng thi nào phù hợp</p>
        <p style="font-size: 0.85rem;">${isTeacher ? 'Hãy bấm "Tạo Phòng Thi Mới" để mở phòng thi cho sinh viên!' : 'Vui lòng chờ Giảng viên mở phòng thi mới!'}</p>
      </div>
    `;
    return;
  }

  container.innerHTML = filtered.map(room => {
    let statusPill = '';
    let actionBtn = '';

    if (room.status === 'waiting') {
      statusPill = `<span class="status-pill status-waiting">🟡 Chưa bắt đầu</span>`;
      actionBtn = `<button class="btn btn-primary" onclick="joinRoom('${room.room_code}')">${isTeacher ? '🎛️ Vào Quản Lý Phòng' : '🚀 Tham Gia Phòng Thi'}</button>`;
    } else if (room.status === 'in_progress') {
      statusPill = `<span class="status-pill status-in_progress">🟢 Đang diễn ra</span>`;
      actionBtn = `<button class="btn btn-secondary" onclick="joinRoom('${room.room_code}')">⚡ Vào Phòng Thi</button>`;
    } else {
      statusPill = `<span class="status-pill status-finished">🔴 Đã kết thúc</span>`;
      actionBtn = `<button class="btn btn-secondary" onclick="viewFinishedRoomResults('${room.room_code}')">🏆 Xem Kết Quả &amp; Xếp Hạng</button>`;
    }

    const deleteBtn = isTeacher
      ? `<button class="btn btn-danger btn-sm" onclick="handleDeleteRoom('${room.room_code}')" title="Xóa phòng thi này">🗑️</button>`
      : '';

    return `
      <div class="room-card">
        <div>
          <div class="room-card-header">
            <div>
              <h3 class="room-card-title">${escapeHtml(room.room_name)}</h3>
              <div style="font-size: 0.8rem; color: var(--text-muted); margin-top: 0.2rem;">Giảng viên: <strong style="color: #fff;">${escapeHtml(room.host_name)}</strong></div>
            </div>
            <div class="room-code-badge" onclick="copyRoomCode('${room.room_code}')" title="Bấm để sao chép mã">
              <span>#${room.room_code}</span> 📋
            </div>
          </div>

          <div style="margin-bottom: 0.75rem; display:flex; justify-content:space-between; align-items:center;">
            ${statusPill}
            <span style="font-size:0.75rem; color:#34d399;">🎲 Đề random riêng/SV</span>
          </div>

          <div class="room-meta-grid">
            <div class="meta-item">
              <span class="meta-label">Thời gian thi</span>
              <span class="meta-value">⏱️ ${room.duration_minutes} phút</span>
            </div>
            <div class="meta-item">
              <span class="meta-label">Số câu hỏi/đề</span>
              <span class="meta-value">📝 ${room.num_questions} câu</span>
            </div>
            <div class="meta-item">
              <span class="meta-label">Tham gia</span>
              <span class="meta-value">👥 ${room.participant_count} người</span>
            </div>
            <div class="meta-item">
              <span class="meta-label">Cấu trúc đề</span>
              <span class="meta-value">
                <span style="color:#34d399">${room.easy_count}D</span> / 
                <span style="color:#fbbf24">${room.medium_count}TB</span> / 
                <span style="color:#f87171">${room.hard_count}K</span>
              </span>
            </div>
          </div>
        </div>

        <div class="room-card-actions" style="display:flex; gap:0.5rem;">
          <div style="flex:1;">${actionBtn}</div>
          ${deleteBtn}
        </div>
      </div>
    `;
  }).join('');
}

window.handleDeleteRoom = async function(roomCode) {
  if (!confirm(`Bạn có chắc chắn muốn xóa phòng thi #${roomCode} không?`)) return;
  try {
    await API.deleteRoom(roomCode);
    window.showToast(`Đã xóa phòng thi #${roomCode}`, 'success');
    loadRoomsREST();
  } catch (err) {
    alert(err.message);
  }
};

document.querySelectorAll('.filter-pill-btn').forEach(btn => {
  btn.addEventListener('click', () => {
    document.querySelectorAll('.filter-pill-btn').forEach(b => b.classList.remove('active'));
    btn.classList.add('active');
    renderRoomsList(window.appState.allRooms);
  });
});

document.getElementById('input-search-room')?.addEventListener('input', () => {
  renderRoomsList(window.appState.allRooms);
});

function copyRoomCode(code) {
  navigator.clipboard.writeText(code).then(() => {
    window.showToast(`Đã sao chép mã phòng: ${code}`, 'success');
  });
}

window.joinRoom = function(roomCode) {
  if (!window.appState.user) {
    openAuthModal();
    return;
  }
  const userName = window.appState.userName;

  document.querySelectorAll('.tab-pane').forEach(el => el.classList.remove('active'));
  const lobbyView = document.getElementById('view-room-lobby');
  if (lobbyView) lobbyView.classList.add('active');

  wsClient.connectRoom(roomCode, userName, {
    onConnected: () => {
      window.showToast(`Đã kết nối vào phòng thi ${roomCode}`, 'success');
    },

    onParticipantJoined: (msg) => {
      renderLobbyWaitingRoom(roomCode, msg.participants);
    },

    onExamStarted: (msg) => {
      window.showToast('🎲 Đã nhận bộ đề thi random riêng của bạn! Chúc bạn làm bài tốt!', 'success');
      examEngine.initExam({
        mode: 'room',
        questions: msg.questions,
        durationSeconds: msg.duration_seconds,
        roomCode: msg.room_code,
        roomName: msg.room_name
      });
    },

    onExamReconnected: (msg) => {
      window.showToast('Đã kết nối lại với đề thi riêng đang diễn ra của bạn', 'info');
      examEngine.initExam({
        mode: 'room',
        questions: msg.questions,
        durationSeconds: msg.remaining_seconds,
        roomCode: roomCode,
        roomName: `Phòng ${roomCode}`,
        initialAnswers: msg.saved_answers || {}
      });
      if (msg.is_submitted) {
        examEngine.isSubmitted = true;
        window.showToast('Bạn đã nộp bài trước đó, đang chờ phòng thi kết thúc.', 'info');
      }
    },

    onPeerSubmitted: (msg) => {
      window.showToast(`🔔 Sinh viên ${msg.user_name} đã nộp bài (${msg.submitted_count}/${msg.total_count})`, 'info');
    },

    onPersonalResult: (msg) => {
      window.showToast(`Bạn trả lời đúng ${msg.correct_count}/${msg.total_questions} câu! (Điểm: ${msg.score})`, 'success');
      examEngine.lastResultDetails = msg.details;
    },

    onExamFinished: (msg) => {
      sessionStorage.removeItem('active_exam_room');
      renderExamFinishedScreen(msg.room_code, msg.leaderboard, msg.personal_result);
    },

    onError: (errMsg) => {
      sessionStorage.removeItem('active_exam_room');
      alert(errMsg);
      switchTab('rooms');
    }
  });
};

function renderLobbyWaitingRoom(roomCode, participants) {
  document.getElementById('lobby-room-code').textContent = roomCode;
  const currentRoom = window.appState.allRooms.find(r => r.room_code === roomCode);
  const roomName = currentRoom ? currentRoom.room_name : `Phòng ${roomCode}`;
  document.getElementById('lobby-room-name').textContent = roomName;

  const isHost = participants.some(p => p.user_name === window.appState.userName && p.is_host) || (window.appState.role === 'teacher' && currentRoom && currentRoom.host_name === window.appState.userName);
  window.appState.isCurrentHost = isHost;

  const hostActions = document.getElementById('lobby-host-actions');
  const memberWaiting = document.getElementById('lobby-member-waiting');
  if (isHost) {
    if (hostActions) hostActions.style.display = 'block';
    if (memberWaiting) memberWaiting.style.display = 'none';
  } else {
    if (hostActions) hostActions.style.display = 'none';
    if (memberWaiting) memberWaiting.style.display = 'block';
  }

  const grid = document.getElementById('lobby-participants-grid');
  const countEl = document.getElementById('lobby-participant-count');
  if (countEl) countEl.textContent = `${participants.length} người`;

  if (grid) {
    grid.innerHTML = participants.map(p => `
      <div class="participant-card ${p.is_host ? 'is-host' : ''}">
        <div class="user-avatar-circle" style="width:30px;height:30px;font-size:0.8rem;">
          ${p.user_name.charAt(0).toUpperCase()}
        </div>
        <div style="font-size:0.9rem; font-weight:600; color:#fff;">
          ${escapeHtml(p.user_name)}
        </div>
        ${p.is_host ? '<span class="host-badge-tag">👨‍🏫 Giảng viên</span>' : '<span style="font-size:0.7rem; color:#34d399;">🎓 Sinh viên</span>'}
      </div>
    `).join('');
  }
}

document.getElementById('btn-host-start-exam')?.addEventListener('click', () => {
  wsClient.hostStartExam();
});

document.getElementById('btn-host-end-exam')?.addEventListener('click', () => {
  if (confirm('Bạn có chắc chắn muốn KẾT THÚC phòng thi ngay bây giờ? Tất cả bài làm của sinh viên sẽ được tự động thu và chấm điểm theo đề riêng.')) {
    wsClient.hostEndExam();
  }
});

document.getElementById('btn-leave-lobby')?.addEventListener('click', () => {
  wsClient.disconnectRoom();
  switchTab('rooms');
});

function renderExamFinishedScreen(roomCode, leaderboard, personalResult = null) {
  document.querySelectorAll('.tab-pane').forEach(el => el.classList.remove('active'));
  const resView = document.getElementById('view-room-results');
  if (resView) resView.classList.add('active');

  document.getElementById('res-room-code').textContent = roomCode;

  renderPodiumUser('podium-top1', leaderboard[0] || null);
  renderPodiumUser('podium-top2', leaderboard[1] || null);
  renderPodiumUser('podium-top3', leaderboard[2] || null);

  const tableBody = document.getElementById('leaderboard-table-body');
  if (tableBody) {
    if (leaderboard.length === 0) {
      tableBody.innerHTML = `<tr><td colspan="6" style="text-align:center; padding:2rem; color:var(--text-muted);">Chưa có sinh viên nào nộp bài trong phòng thi này.</td></tr>`;
    } else {
      tableBody.innerHTML = leaderboard.map(item => {
        let rankBadge = `<span class="rank-badge">${item.rank}</span>`;
        if (item.rank === 1) rankBadge = `<span class="rank-badge rank-1">🥇</span>`;
        else if (item.rank === 2) rankBadge = `<span class="rank-badge rank-2">🥈</span>`;
        else if (item.rank === 3) rankBadge = `<span class="rank-badge rank-3">🥉</span>`;

        const isMe = (item.user_name === window.appState.userName);

        return `
          <tr style="${isMe ? 'background: rgba(99,102,241,0.15);' : ''}">
            <td>${rankBadge}</td>
            <td>
              <strong style="color: ${isMe ? '#4f46e5' : 'var(--text-main)'};">
                ${escapeHtml(item.user_name)} ${isMe ? '(Bạn)' : ''}
              </strong>
            </td>
            <td><strong style="color: #34d399; font-size: 1.05rem;">${Number(item.score).toFixed(1)}</strong></td>
            <td>${item.correct_count} / ${item.total_questions}</td>
            <td>${item.time_taken_seconds}s</td>
            <td>
              <span style="color: ${item.is_submitted ? '#34d399' : '#f87171'}">
                ${item.is_submitted ? 'Đã nộp bài' : 'Hết giờ tự thu'}
              </span>
            </td>
          </tr>
        `;
      }).join('');
    }
  }

  const viewDetailBtn = document.getElementById('btn-view-personal-details');
  if (viewDetailBtn) {
    if (personalResult && personalResult.details && personalResult.details.length > 0) {
      viewDetailBtn.style.display = 'inline-flex';
      viewDetailBtn.onclick = () => {
        showExamDetailsModal('Chi tiết đề thi riêng & đáp án của bạn - Phòng ' + roomCode, personalResult.details);
      };
    } else {
      viewDetailBtn.style.display = 'none';
    }
  }
}

function renderPodiumUser(elementId, userData) {
  const container = document.getElementById(elementId);
  if (!container) return;
  if (!userData) {
    container.innerHTML = `<span style="color:var(--text-dim); font-size:0.8rem;">Trống</span>`;
    return;
  }
  container.innerHTML = `
    <div style="font-weight:700; color:#fff; font-size:0.95rem;">${escapeHtml(userData.user_name)}</div>
    <div style="font-size:0.82rem; color:#34d399; font-weight:700;">${Number(userData.score).toFixed(1)} điểm</div>
    <div style="font-size:0.75rem; color:var(--text-muted);">${userData.correct_count}/${userData.total_questions} câu</div>
  `;
}

window.viewFinishedRoomResults = async function(roomCode) {
  try {
    const res = await API.getRoomResults(roomCode);
    renderExamFinishedScreen(roomCode, res.leaderboard, null);
  } catch (err) {
    alert(err.message);
  }
};

// ==========================================
// TAB 2: CHẾ ĐỘ LUYỆN TẬP
// ==========================================
function initPracticeTab() {
  refreshCategorySelects();

  const startBtn = document.getElementById('btn-start-practice');
  if (startBtn) {
    startBtn.addEventListener('click', async () => {
      const duration = parseInt(document.getElementById('practice-duration').value) || 10;
      const easy = parseInt(document.getElementById('practice-easy').value) || 0;
      const medium = parseInt(document.getElementById('practice-medium').value) || 0;
      const hard = parseInt(document.getElementById('practice-hard').value) || 0;
      const category = document.getElementById('practice-category-select')?.value || 'all';

      if (easy + medium + hard <= 0) {
        alert('Vui lòng chọn ít nhất 1 câu hỏi!');
        return;
      }

      startBtn.disabled = true;
      startBtn.textContent = 'Đang tải đề thi...';

      try {
        const res = await API.startPractice({
          user_name: window.appState.userName,
          duration_minutes: duration,
          easy_count: easy,
          medium_count: medium,
          hard_count: hard,
          category: category
        });

        if (res.success && res.questions.length > 0) {
          examEngine.initExam({
            mode: 'practice',
            questions: res.questions,
            durationSeconds: res.duration_seconds
          });
        }
      } catch (err) {
        alert('Lỗi tạo bài luyện tập: ' + err.message);
      } finally {
        startBtn.disabled = false;
        startBtn.textContent = '🚀 Bắt Đầu Luyện Tập Ngay';
      }
    });
  }

  document.getElementById('btn-view-practice-details')?.addEventListener('click', () => {
    document.getElementById('modal-practice-result')?.classList.remove('active');
    if (examEngine.lastResultDetails) {
      showExamDetailsModal('Chi tiết bài thi luyện tập', examEngine.lastResultDetails);
    }
  });
}

function refreshCategorySelects() {
  API.getCategories().then(res => {
    if (!res.categories) return;
    const opts = res.categories.map(c => `<option value="${escapeHtml(c)}">${escapeHtml(c)}</option>`).join('');
    const practiceSelect = document.getElementById('practice-category-select');
    const filterCat = document.getElementById('filter-bank-cat');
    const modalCat = document.getElementById('new-q-category');
    if (practiceSelect) practiceSelect.innerHTML = '<option value="all">Tất cả chủ đề</option>' + opts;
    if (filterCat) filterCat.innerHTML = '<option value="all">Tất cả chủ đề</option>' + opts;
    if (modalCat && opts.length > 0) modalCat.innerHTML = opts;
  });
}

// ==========================================
// TAB 3: NGÂN HÀNG CÂU HỎI (CHỈ DÀNH CHO GIẢNG VIÊN)
// ==========================================
function initQuestionBankTab() {
  document.getElementById('filter-bank-diff')?.addEventListener('change', loadQuestionsBank);
  document.getElementById('filter-bank-cat')?.addEventListener('change', loadQuestionsBank);
  document.getElementById('input-bank-search')?.addEventListener('input', debounce(loadQuestionsBank, 300));
}

async function loadQuestionsBank() {
  if (window.appState.role !== 'teacher') {
    return;
  }
  const diff = document.getElementById('filter-bank-diff')?.value || 'all';
  const cat = document.getElementById('filter-bank-cat')?.value || 'all';
  const search = document.getElementById('input-bank-search')?.value || '';

  try {
    const res = await API.getQuestions(diff, cat, search);
    renderQuestionsBank(res.questions || []);
  } catch (err) {
    window.showToast(err.message, 'error');
  }
}

function renderQuestionsBank(questions) {
  const listContainer = document.getElementById('question-bank-list');
  const countEl = document.getElementById('bank-total-count');
  if (countEl) countEl.textContent = `${questions.length} câu hỏi`;
  if (!listContainer) return;

  if (questions.length === 0) {
    listContainer.innerHTML = `<div style="text-align:center; padding:3rem; color:var(--text-muted);">Không tìm thấy câu hỏi nào.</div>`;
    return;
  }

  listContainer.innerHTML = questions.map((q, idx) => {
    const diffBadge = `<span class="diff-badge diff-${q.difficulty}">` + 
      (q.difficulty === 'easy' ? 'Dễ' : (q.difficulty === 'hard' ? 'Khó' : 'Trung bình')) + `</span>`;

    return `
      <div class="question-card-main" style="margin-bottom:1.5rem; padding:1.5rem;">
        <div style="display:flex; justify-content:space-between; align-items:center; margin-bottom:0.75rem;">
          <div style="display:flex; align-items:center; gap:0.5rem;">
            <span class="question-badge-num">#${idx + 1}</span>
            ${diffBadge}
            <span style="font-size:0.8rem; color:var(--text-dim);">${escapeHtml(q.category)}</span>
          </div>
          <div style="display:flex; align-items:center; gap:0.75rem;">
            <span style="font-size:0.8rem; color:var(--text-muted); font-family:var(--font-mono);">ID: ${q.id}</span>
            <button class="btn btn-sm btn-danger" onclick="handleDeleteQuestion(${q.id})">🗑️ Xóa</button>
          </div>
        </div>

        <div style="font-size:1.05rem; font-weight:600; color:#fff; margin-bottom:1rem;">
          ${escapeHtml(q.content)}
        </div>

        <div style="display:grid; grid-template-columns:1fr 1fr; gap:0.6rem; margin-bottom:1rem;">
          <div class="option-item ${q.correct_answer === 'A' ? 'selected' : ''}" style="padding:0.65rem 1rem;">
            <div class="option-letter-circle" style="width:26px; height:26px; font-size:0.8rem;">A</div>
            <div class="option-label-text" style="font-size:0.9rem;">${escapeHtml(q.option_a)}</div>
          </div>
          <div class="option-item ${q.correct_answer === 'B' ? 'selected' : ''}" style="padding:0.65rem 1rem;">
            <div class="option-letter-circle" style="width:26px; height:26px; font-size:0.8rem;">B</div>
            <div class="option-label-text" style="font-size:0.9rem;">${escapeHtml(q.option_b)}</div>
          </div>
          <div class="option-item ${q.correct_answer === 'C' ? 'selected' : ''}" style="padding:0.65rem 1rem;">
            <div class="option-letter-circle" style="width:26px; height:26px; font-size:0.8rem;">C</div>
            <div class="option-label-text" style="font-size:0.9rem;">${escapeHtml(q.option_c)}</div>
          </div>
          <div class="option-item ${q.correct_answer === 'D' ? 'selected' : ''}" style="padding:0.65rem 1rem;">
            <div class="option-letter-circle" style="width:26px; height:26px; font-size:0.8rem;">D</div>
            <div class="option-label-text" style="font-size:0.9rem;">${escapeHtml(q.option_d)}</div>
          </div>
        </div>

        ${q.explanation ? `
          <div style="background:rgba(0,0,0,0.25); border-left:3px solid var(--primary); padding:0.65rem 1rem; border-radius:0 var(--radius-sm) var(--radius-sm) 0; font-size:0.85rem; color:var(--text-muted);">
            💡 <strong>Giải thích:</strong> ${escapeHtml(q.explanation)}
          </div>
        ` : ''}
      </div>
    `;
  }).join('');
}

window.handleDeleteQuestion = async function(questionId) {
  if (!confirm(`Bạn có chắc chắn muốn xóa câu hỏi ID #${questionId} khỏi ngân hàng đề không?`)) return;
  try {
    await API.deleteQuestion(questionId);
    window.showToast(`Đã xóa câu hỏi #${questionId}`, 'success');
    loadQuestionsBank();
  } catch (err) {
    alert(err.message);
  }
};

// ==========================================
// TAB 4: LỊCH SỬ & THỐNG KÊ (SINH VIÊN CÁ NHÂN & GIẢNG VIÊN QUẢN LÝ)
// ==========================================
document.getElementById('teacher-student-select')?.addEventListener('change', () => {
  loadHistoryAndAnalytics();
});

window.filterTeacherAnalyticsByStudent = function(studentUserName) {
  const sel = document.getElementById('teacher-student-select');
  if (sel) {
    sel.value = studentUserName;
    loadHistoryAndAnalytics();
  }
};

async function loadHistoryAndAnalytics() {
  const isTeacher = (window.appState.role === 'teacher');
  const filterWrap = document.getElementById('teacher-student-filter-wrap');
  const summaryCard = document.getElementById('teacher-students-summary-card');
  const titleEl = document.getElementById('history-section-title');
  const descEl = document.getElementById('history-section-desc');
  const tableTitle = document.getElementById('history-table-title');

  if (isTeacher) {
    if (filterWrap) filterWrap.style.display = 'flex';
    if (summaryCard) summaryCard.style.display = 'block';
    if (titleEl) titleEl.innerHTML = '<span>📊</span> Thống Kê Kết Quả Các Sinh Viên Tham Gia Thi (Giảng Viên)';
    if (descEl) descEl.textContent = 'Tổng hợp điểm số, tỷ lệ trả lời đúng theo độ khó và chi tiết bài thi của toàn bộ sinh viên';
    if (tableTitle) tableTitle.textContent = '📑 Danh Sách Tất Cả Bài Thi Của Sinh Viên';

    const selectedStudent = document.getElementById('teacher-student-select')?.value || 'all';
    try {
      const data = await API.getTeacherAnalytics(selectedStudent);

      // Cập nhật dropdown chọn sinh viên
      const sel = document.getElementById('teacher-student-select');
      const students = data.students_summary || [];
      if (sel) {
        const currentVal = selectedStudent;
        sel.innerHTML = '<option value="all">👥 Tất cả sinh viên đã tham gia thi</option>' +
          students.map(s => `<option value="${escapeHtml(s.user_name)}" ${s.user_name === currentVal ? 'selected' : ''}>🎓 ${escapeHtml(s.full_name)} (${escapeHtml(s.user_name)} - ${s.total_exams} bài)</option>`).join('');
      }

      // Cập nhật 4 thẻ KPI
      document.getElementById('kpi-total-exams').textContent = data.total_exams || 0;
      document.getElementById('kpi-avg-score').textContent = Number(data.avg_score || 0).toFixed(1);
      document.getElementById('kpi-highest-score').textContent = Number(data.highest_score || 0).toFixed(1);
      document.getElementById('kpi-accuracy-pct').textContent = `${data.overall_accuracy || 0}%`;

      // Vẽ 3 biểu đồ
      analyticsCharts.renderCharts(data);

      // Bảng tổng hợp từng sinh viên
      const countSpan = document.getElementById('teacher-total-students-count');
      if (countSpan) countSpan.textContent = students.length;
      const stBody = document.getElementById('teacher-students-table-body');
      if (stBody) {
        if (students.length === 0) {
          stBody.innerHTML = `<tr><td colspan="10" style="text-align:center; padding:2rem; color:var(--text-muted);">Chưa có sinh viên nào hoàn thành bài thi.</td></tr>`;
        } else {
          stBody.innerHTML = students.map((s, idx) => `
            <tr style="${selectedStudent === s.user_name ? 'background:rgba(99,102,241,0.18);' : ''}">
              <td><span class="rank-badge">${idx + 1}</span></td>
              <td><code>${escapeHtml(s.user_name)}</code></td>
              <td><strong>${escapeHtml(s.full_name)}</strong></td>
              <td><strong>${s.total_exams}</strong> bài</td>
              <td>🏢 ${s.room_exams} / ⚡ ${s.practice_exams}</td>
              <td><strong style="color:#34d399; font-size:1.05rem;">${Number(s.avg_score).toFixed(2)}</strong></td>
              <td><strong style="color:#fbbf24;">${Number(s.highest_score).toFixed(1)}</strong></td>
              <td>${s.accuracy}%</td>
              <td style="font-size:0.82rem; color:var(--text-dim);">${s.last_completed_at || ''}</td>
              <td>
                <button class="btn btn-sm btn-secondary" onclick="filterTeacherAnalyticsByStudent('${escapeHtml(s.user_name)}')">
                  📈 Xem biểu đồ SV
                </button>
              </td>
            </tr>
          `).join('');
        }
      }

      // Bảng danh sách các bài thi của sinh viên
      renderHistoryTableRows(data.submissions || []);
    } catch (err) {
      window.showToast(err.message, 'error');
    }
  } else {
    // Chế độ Sinh viên xem thống kê cá nhân
    if (filterWrap) filterWrap.style.display = 'none';
    if (summaryCard) summaryCard.style.display = 'none';
    if (titleEl) titleEl.innerHTML = '<span>📊</span> Thống Kê &amp; Lịch Sử Làm Bài Cá Nhân';
    if (descEl) descEl.textContent = 'Báo cáo trực quan bằng đồ thị về kết quả học tập và các bài thi bạn đã thực hiện';
    if (tableTitle) tableTitle.textContent = '📑 Lịch Sử Các Bài Thi Của Bạn';

    const userName = window.appState.userName;
    const analytics = await API.getUserAnalytics(userName);
    if (analytics) {
      document.getElementById('kpi-total-exams').textContent = analytics.total_exams;
      document.getElementById('kpi-avg-score').textContent = Number(analytics.avg_score).toFixed(1);
      document.getElementById('kpi-highest-score').textContent = Number(analytics.highest_score).toFixed(1);
      document.getElementById('kpi-accuracy-pct').textContent = `${analytics.overall_accuracy}%`;
      analyticsCharts.renderCharts(analytics);
    }

    const histRes = await API.getUserHistory(userName);
    renderHistoryTableRows(histRes.history || []);
  }
}

function renderHistoryTableRows(list) {
  const tbody = document.getElementById('history-table-body');
  if (!tbody) return;

  if (list.length === 0) {
    tbody.innerHTML = `<tr><td colspan="8" style="text-align:center; padding:2.5rem; color:var(--text-muted);">Chưa có bài thi nào được ghi nhận.</td></tr>`;
    return;
  }

  tbody.innerHTML = list.map(item => {
    const isRoom = (item.exam_type === 'room');
    const badgeType = isRoom 
      ? `<span class="diff-badge diff-medium">🏢 Phòng thi</span>` 
      : `<span class="diff-badge diff-easy">⚡ Luyện tập</span>`;

    return `
      <tr>
        <td><strong style="color:#a5b4fc;">${escapeHtml(item.user_name)}</strong></td>
        <td>${badgeType}</td>
        <td><strong>${escapeHtml(item.title)}</strong></td>
        <td><strong style="color:#34d399; font-size:1.05rem;">${Number(item.score).toFixed(1)}</strong></td>
        <td>${item.correct_count} / ${item.total_questions}</td>
        <td>${Math.floor(item.duration_seconds / 60)}p ${item.duration_seconds % 60}s</td>
        <td style="font-size:0.85rem; color:var(--text-dim);">${item.completed_at || ''}</td>
        <td>
          <button class="btn btn-sm btn-secondary" onclick="viewHistoryDetail(${item.id})">
            🔍 Xem bài làm
          </button>
        </td>
      </tr>
    `;
  }).join('');
}

window.viewHistoryDetail = async function(historyId) {
  try {
    const res = await API.getHistoryDetail(historyId);
    if (res && res.details && res.details.questions) {
      showExamDetailsModal(`${res.title} — Thí sinh: ${res.user_name}`, res.details.questions);
    }
  } catch (err) {
    alert(err.message);
  }
};

function showExamDetailsModal(title, questions) {
  const modal = document.getElementById('modal-review-exam');
  if (!modal) return;

  document.getElementById('review-exam-title').textContent = title;
  const container = document.getElementById('review-questions-container');

  if (container) {
    container.innerHTML = questions.map((q, idx) => {
      const isCorrect = Boolean(q.is_correct);
      const userAns = (q.user_answer && q.user_answer.trim() !== '') ? q.user_answer.trim().toUpperCase() : '';
      const correctAns = (q.correct_answer || '').trim().toUpperCase();

      const renderOpt = (letter, text) => {
        const isRightOpt = (correctAns === letter);
        const isPickedOpt = (userAns === letter);
        let bg = 'rgba(255,255,255,0.04)';
        let border = 'transparent';
        if (isRightOpt) {
          bg = 'rgba(16,185,129,0.22)';
          border = '#10b981';
        } else if (isPickedOpt && !isCorrect) {
          bg = 'rgba(239,68,68,0.22)';
          border = '#ef4444';
        }
        const tag = isPickedOpt
          ? (isCorrect ? ' ✅ (Bạn đã chọn)' : ' ❌ (Bạn đã chọn)')
          : (isRightOpt ? ' ✔️ (Đáp án đúng)' : '');
        return `
          <div style="padding:0.55rem 0.75rem; border-radius:var(--radius-sm); background:${bg}; border:1px solid ${border};">
            <strong>${letter}.</strong> ${escapeHtml(text)}<span style="font-weight:600;">${tag}</span>
          </div>
        `;
      };

      return `
        <div style="background:rgba(15,23,42,0.55); border:1px solid ${isCorrect ? 'rgba(16,185,129,0.4)' : 'rgba(239,68,68,0.4)'}; border-radius:var(--radius-md); padding:1.25rem; margin-bottom:1rem; color:#f8fafc;">
          <div style="display:flex; justify-content:space-between; align-items:center; margin-bottom:0.75rem; flex-wrap:wrap; gap:0.5rem;">
            <div style="display:flex; align-items:center; gap:0.5rem;">
              <span class="question-badge-num">Câu ${idx + 1}</span>
              <span class="status-pill ${isCorrect ? 'status-in_progress' : 'status-waiting'}">
                ${isCorrect ? '✅ Trả lời đúng' : '❌ Trả lời sai'}
              </span>
              <span style="font-size:0.82rem; color:#cbd5e1;">
                (Bạn chọn: <strong>${userAns || 'Chưa chọn'}</strong> | Đáp án đúng: <strong style="color:#34d399;">${correctAns}</strong>)
              </span>
            </div>
            <span style="font-size:0.85rem; color:#94a3b8;">${escapeHtml(q.category || '')}</span>
          </div>

          <div style="font-weight:600; color:#ffffff; margin-bottom:1rem;">
            ${escapeHtml(q.content)}
          </div>

          <div style="display:grid; grid-template-columns:1fr 1fr; gap:0.5rem; margin-bottom:0.75rem; font-size:0.88rem;">
            ${renderOpt('A', q.option_a)}
            ${renderOpt('B', q.option_b)}
            ${renderOpt('C', q.option_c)}
            ${renderOpt('D', q.option_d)}
          </div>

          ${q.explanation ? `
            <div style="background:rgba(99,102,241,0.12); border-left:3px solid var(--primary); padding:0.5rem 0.75rem; font-size:0.82rem; color:#e2e8f0; border-radius:0 var(--radius-sm) var(--radius-sm) 0;">
              💡 <strong>Lời giải:</strong> ${escapeHtml(q.explanation)}
            </div>
          ` : ''}
        </div>
      `;
    }).join('');
  }

  modal.classList.add('active');
}

// ==========================================
// TAB 5: BẢNG ĐIỀU KHIỂN ADMIN (PHÂN QUYỀN & KHÔI PHỤC CSDL)
// ==========================================
function initAdminTab() {
  document.getElementById('btn-admin-open-create-user')?.addEventListener('click', () => {
    document.getElementById('modal-admin-create-user')?.classList.add('active');
  });

  document.getElementById('form-admin-create-user')?.addEventListener('submit', async (e) => {
    e.preventDefault();
    const full_name = document.getElementById('adm-new-fullname').value.trim();
    const username = document.getElementById('adm-new-username').value.trim();
    const password = document.getElementById('adm-new-password').value.trim();
    const role = document.getElementById('adm-new-role').value;
    try {
      const res = await API.adminCreateUser({ username, password, full_name, role });
      document.getElementById('modal-admin-create-user')?.classList.remove('active');
      window.showToast(res.message || 'Đã tạo tài khoản thành công!', 'success');
      loadAdminDashboard();
    } catch (err) {
      alert(err.message);
    }
  });

  document.getElementById('btn-admin-backup-db')?.addEventListener('click', async () => {
    try {
      const res = await API.adminBackupDb();
      window.showToast(res.message || 'Đã sao lưu CSDL thành công!', 'success');
      loadAdminDashboard();
    } catch (err) {
      alert(err.message);
    }
  });

  document.getElementById('btn-admin-reset-db')?.addEventListener('click', async () => {
    if (!confirm('⚠️ CẢNH BÁO: Bạn có chắc chắn muốn KHÔI PHỤC CSDL VỀ MẶC ĐỊNH BAN ĐẦU không?\n\n- Hệ thống sẽ tự động tạo 1 bản sao lưu an toàn trước khi reset.\n- Toàn bộ câu hỏi gốc (30 câu) và các tài khoản mặc định sẽ được tái tạo sạch sẽ.')) {
      return;
    }
    try {
      const res = await API.adminResetDb();
      window.showToast(res.message || 'Đã khôi phục CSDL về mặc định!', 'success');
      loadAdminDashboard();
    } catch (err) {
      alert(err.message);
    }
  });
}

async function loadAdminDashboard() {
  if (window.appState.role !== 'admin') return;

  try {
    const [usersRes, dbStatus] = await Promise.all([
      API.adminGetUsers(),
      API.adminGetDbStatus()
    ]);

    renderAdminDbStatus(dbStatus);
    renderAdminUsersTable(usersRes.users || []);
  } catch (err) {
    window.showToast(err.message, 'error');
  }
}

function renderAdminDbStatus(status) {
  if (!status) return;
  document.getElementById('admin-db-path').textContent = status.db_path || 'quiz_system.db';
  const kb = ((status.db_size_bytes || 0) / 1024).toFixed(1);
  document.getElementById('admin-db-size').textContent = `${kb} KB`;

  document.getElementById('admin-kpi-users').textContent = status.users_count || 0;
  document.getElementById('admin-kpi-questions').textContent = status.questions_count || 0;
  document.getElementById('admin-kpi-rooms').textContent = status.rooms_count || 0;
  document.getElementById('admin-kpi-history').textContent = status.history_count || 0;

  const tbody = document.getElementById('admin-backups-table-body');
  if (!tbody) return;
  const backups = status.backups || [];

  if (backups.length === 0) {
    tbody.innerHTML = `<tr><td colspan="4" style="text-align:center; padding:1.75rem; color:var(--text-muted);">Chưa có bản sao lưu nào. Hãy bấm nút "Tạo Bản Sao Lưu CSDL (Backup)" ở trên để tạo bản sao lưu đầu tiên!</td></tr>`;
    return;
  }

  tbody.innerHTML = backups.map(b => `
    <tr>
      <td><code style="color:#a5b4fc; font-weight:600;">${escapeHtml(b.filename)}</code></td>
      <td>${escapeHtml(b.created_at)}</td>
      <td>${((b.size_bytes || 0) / 1024).toFixed(1)} KB</td>
      <td>
        <button class="btn btn-sm btn-primary" onclick="handleAdminRestoreDb('${escapeHtml(b.filename)}')">
          ⏪ Khôi Phục Từ Bản Sao Lưu Này
        </button>
      </td>
    </tr>
  `).join('');
}

window.handleAdminRestoreDb = async function(filename) {
  if (!confirm(`Bạn có chắc chắn muốn KHÔI PHỤC toàn bộ Cơ sở dữ liệu từ bản sao lưu "${filename}" không?`)) {
    return;
  }
  try {
    const res = await API.adminRestoreDb(filename);
    window.showToast(res.message || 'Khôi phục CSDL thành công!', 'success');
    loadAdminDashboard();
  } catch (err) {
    alert(err.message);
  }
};

function renderAdminUsersTable(users) {
  const tbody = document.getElementById('admin-users-table-body');
  if (!tbody) return;

  tbody.innerHTML = users.map(u => {
    let roleBadge = '';
    if (u.role === 'admin') {
      roleBadge = `<span class="diff-badge diff-hard">🛡️ Admin</span>`;
    } else if (u.role === 'teacher') {
      roleBadge = `<span class="diff-badge diff-medium">👨‍🏫 Giảng viên</span>`;
    } else {
      roleBadge = `<span class="diff-badge diff-easy">🎓 Sinh viên</span>`;
    }

    const isRootAdmin = (u.username === 'admin');

    return `
      <tr>
        <td>#${u.id}</td>
        <td><strong style="color:#fff;">${escapeHtml(u.username)}</strong></td>
        <td>${escapeHtml(u.full_name)}</td>
        <td>${roleBadge}</td>
        <td>${u.exam_count || 0} bài</td>
        <td style="font-size:0.82rem; color:var(--text-dim);">${u.created_at || ''}</td>
        <td>
          ${isRootAdmin ? `<span style="font-size:0.8rem; color:var(--text-dim);">Tài khoản Quản trị gốc</span>` : `
            <div style="display:flex; gap:0.45rem; align-items:center; flex-wrap:wrap;">
              <select class="form-control" style="width:auto; padding:0.3rem 0.65rem; font-size:0.82rem;" onchange="handleAdminChangeRole(${u.id}, this.value)">
                <option value="student" ${u.role === 'student' ? 'selected' : ''}>🎓 Sinh viên</option>
                <option value="teacher" ${u.role === 'teacher' ? 'selected' : ''}>👨‍🏫 Giảng viên</option>
                <option value="admin" ${u.role === 'admin' ? 'selected' : ''}>🛡️ Admin</option>
              </select>
              <button class="btn btn-sm btn-danger" onclick="handleAdminDeleteUser(${u.id}, '${escapeHtml(u.username)}')">🗑️</button>
            </div>
          `}
        </td>
      </tr>
    `;
  }).join('');
}

window.handleAdminChangeRole = async function(userId, newRole) {
  try {
    const res = await API.adminUpdateRole(userId, newRole);
    const roleVN = newRole === 'teacher' ? 'Giảng viên' : (newRole === 'admin' ? 'Admin' : 'Sinh viên');
    window.showToast(`${res.message} (-> ${roleVN})`, 'success');
    loadAdminDashboard();
  } catch (err) {
    alert(err.message);
    loadAdminDashboard();
  }
};

window.handleAdminDeleteUser = async function(userId, username) {
  if (!confirm(`Bạn có chắc chắn muốn xóa tài khoản "${username}" không?`)) return;
  try {
    const res = await API.adminDeleteUser(userId);
    window.showToast(res.message || 'Đã xóa tài khoản!', 'success');
    loadAdminDashboard();
  } catch (err) {
    alert(err.message);
  }
};

// ==========================================
// QUẢN LÝ CÁC MODAL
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

  document.getElementById('btn-open-create-room')?.addEventListener('click', () => {
    if (window.appState.role !== 'teacher') {
      window.showToast('Chỉ Giảng viên mới có quyền tạo phòng thi!', 'error');
      return;
    }
    document.getElementById('modal-create-room')?.classList.add('active');
  });

  document.getElementById('form-create-room')?.addEventListener('submit', async (e) => {
    e.preventDefault();
    const name = document.getElementById('cr-room-name').value.trim();
    const duration = parseInt(document.getElementById('cr-duration').value) || 15;
    const easy = parseInt(document.getElementById('cr-easy').value) || 0;
    const medium = parseInt(document.getElementById('cr-medium').value) || 0;
    const hard = parseInt(document.getElementById('cr-hard').value) || 0;

    if (easy + medium + hard <= 0) {
      alert('Vui lòng thiết lập ít nhất 1 câu hỏi!');
      return;
    }

    try {
      const res = await API.createRoom({
        room_name: name,
        host_name: window.appState.userName,
        duration_minutes: duration,
        easy_count: easy,
        medium_count: medium,
        hard_count: hard
      });

      document.getElementById('modal-create-room')?.classList.remove('active');
      window.showToast(`Đã tạo phòng thi: #${res.room_code}`, 'success');
      joinRoom(res.room_code);
    } catch (err) {
      alert('Lỗi tạo phòng: ' + err.message);
    }
  });

  document.getElementById('btn-open-join-code')?.addEventListener('click', () => {
    const code = prompt('Nhập mã phòng thi (6 ký tự, ví dụ: AB12CD):');
    if (code && code.trim().length >= 3) {
      joinRoom(code.trim().toUpperCase());
    }
  });

  document.getElementById('btn-open-add-question')?.addEventListener('click', () => {
    if (window.appState.role !== 'teacher') {
      window.showToast('Chỉ Giảng viên mới có quyền thêm câu hỏi!', 'error');
      return;
    }
    document.getElementById('modal-add-question')?.classList.add('active');
  });

  document.getElementById('form-add-question')?.addEventListener('submit', async (e) => {
    e.preventDefault();
    const data = {
      content: document.getElementById('new-q-content').value.trim(),
      option_a: document.getElementById('new-q-opt-a').value.trim(),
      option_b: document.getElementById('new-q-opt-b').value.trim(),
      option_c: document.getElementById('new-q-opt-c').value.trim(),
      option_d: document.getElementById('new-q-opt-d').value.trim(),
      correct_answer: document.getElementById('new-q-correct').value,
      difficulty: document.getElementById('new-q-diff').value,
      category: document.getElementById('new-q-category').value,
      explanation: document.getElementById('new-q-explain').value.trim()
    };

    try {
      await API.addQuestion(data);
      document.getElementById('modal-add-question')?.classList.remove('active');
      window.showToast('Đã thêm câu hỏi mới vào ngân hàng đề!', 'success');
      refreshCategorySelects();
      loadQuestionsBank();
    } catch (err) {
      alert('Lỗi thêm câu hỏi: ' + err.message);
    }
  });

  document.getElementById('btn-prev-question')?.addEventListener('click', () => examEngine.prevQuestion());
  document.getElementById('btn-next-question')?.addEventListener('click', () => examEngine.nextQuestion());
  document.getElementById('btn-flag-question')?.addEventListener('click', () => examEngine.toggleFlagCurrent());
  document.getElementById('btn-submit-exam')?.addEventListener('click', () => examEngine.submitExam(true));

  document.getElementById('btn-back-to-rooms')?.addEventListener('click', () => {
    wsClient.disconnectRoom();
    switchTab('rooms');
  });
}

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
