/**
 * auth.js - Hệ thống Đăng nhập, Đăng ký & Phân quyền giao diện 3 vai trò (Student / Teacher / Admin)
 */

function initAuthSystem() {
  document.getElementById('btn-logout')?.addEventListener('click', async () => {
    wsClient.disconnectRoom();
    try {
      if (window.appState?.user) {
        await API.logout();
      }
    } catch (_) {
      // Bỏ qua nếu socket đã đóng trước đó
    }
    window.appState.user = null;
    window.appState.userName = '';
    localStorage.removeItem('quiz_auth_user');
    sessionStorage.removeItem('quiz_session_creds');
    sessionStorage.removeItem('active_exam_room');
    openAuthModal(false);
  });

  document.getElementById('btn-user-profile')?.addEventListener('click', () => {
    openAuthModal(true);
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
      window.showToast(err.message, 'error');
    }
  });

  document.getElementById('form-register')?.addEventListener('submit', async (e) => {
    e.preventDefault();
    const fn = document.getElementById('reg-fullname').value.trim();
    const sc = document.getElementById('reg-student-code')?.value.trim() || '';
    const cl = document.getElementById('reg-class-name')?.value.trim() || '';
    const co = document.getElementById('reg-course')?.value.trim() || '';
    const u = document.getElementById('reg-username').value.trim();
    const p = document.getElementById('reg-password').value;
    const cp = document.getElementById('reg-confirm-password')?.value || '';

    if (p !== cp) {
      window.showToast('Mật khẩu nhập lại không khớp!', 'error');
      return;
    }

    try {
      const res = await API.register(u, p, fn, sc, cl, co);
      if (res.success && res.user) {
        document.getElementById('modal-auth')?.classList.remove('active');
        document.getElementById('form-register')?.reset();
        applyUserSession(res.user);
        window.showToast('Đăng ký và đăng nhập tài khoản Sinh viên thành công!', 'success');
      }
    } catch (err) {
      window.showToast(err.message, 'error');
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
    window.showToast('Lỗi đăng nhập nhanh: ' + err.message, 'error');
  }
};

function openAuthModal(allowClose = false) {
  window.switchAuthMode('login');
  const closeBtn = document.getElementById('btn-close-auth-modal');
  if (closeBtn) {
    closeBtn.style.display = (allowClose && window.appState?.user) ? 'inline-flex' : 'none';
  }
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
    if (navRooms) navRooms.style.display = 'none';
    if (navPractice) navPractice.style.display = 'none';
    if (navBank) navBank.style.display = 'none';
    if (navHistory) navHistory.style.display = 'none';
    if (navAdmin) navAdmin.style.display = 'inline-flex';
    if (btnCreateRoom) btnCreateRoom.style.display = 'none';
    switchTab('admin');
  } else if (user.role === 'teacher') {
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
