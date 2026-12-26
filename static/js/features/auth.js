/**
 * auth.js - Hệ thống Đăng nhập, Đăng ký & Phân quyền giao diện 3 vai trò (Student / Teacher / Admin)
 */

function initAuthSystem() {
  if (typeof WSBridge !== 'undefined' && !window._forceLogoutListenerBound) {
    window._forceLogoutListenerBound = true;
    WSBridge.on('FORCE_LOGOUT', (data) => {
      if (typeof examEngine !== 'undefined') {
        if (typeof examEngine.stopTimer === 'function') examEngine.stopTimer();
        if (typeof examEngine.exitExamFocusMode === 'function') examEngine.exitExamFocusMode();
        examEngine.isSubmitted = true;
      }
      if (window.wsClient) window.wsClient.currentRoomCode = null;
      window.appState.user = null;
      window.appState.userName = '';
      localStorage.removeItem('quiz_auth_user');
      sessionStorage.removeItem('quiz_session_creds');
      sessionStorage.removeItem('active_exam_room');
      document.querySelectorAll('.modal-backdrop').forEach((m) => m.classList.remove('active'));
      openAuthModal(false);
      window.showToast(
        data?.message || 'Phiên đăng nhập đã kết thúc do thay đổi quyền hoặc đăng nhập ở thiết bị khác!',
        'warning'
      );
    });
  }

  document.getElementById('btn-logout')?.addEventListener('click', async () => {
    if (typeof window.isExamRoomActive === 'function' && window.isExamRoomActive()) {
      if (typeof window.reportExamViolation === 'function') window.reportExamViolation('logout_blocked');
      window.showToast('⚠️ Bạn đang làm bài thi! Không thể đổi tài khoản trước khi nộp bài.', 'warning');
      return;
    }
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
    if (typeof window.isExamRoomActive === 'function' && window.isExamRoomActive()) {
      if (typeof window.reportExamViolation === 'function') window.reportExamViolation('profile_blocked');
      window.showToast('⚠️ Bạn đang làm bài thi! Không thể mở hồ sơ cá nhân trước khi nộp bài.', 'warning');
      return;
    }
    openProfileModal();
  });

  document.getElementById('reg-password')?.addEventListener('input', (e) => {
    updatePasswordStrengthLabel(e.target.value, 'reg-pw-strength');
  });

  document.getElementById('form-profile')?.addEventListener('submit', async (e) => {
    e.preventDefault();
    const full_name = document.getElementById('prof-fullname').value.trim();
    const email = document.getElementById('prof-email').value.trim();
    const student_code = document.getElementById('prof-student-code')?.value.trim() || '';
    const class_name = document.getElementById('prof-class-name')?.value.trim() || '';
    const course = document.getElementById('prof-course')?.value.trim() || '';
    const current_password = document.getElementById('prof-cur-pw')?.value || '';
    const new_password = document.getElementById('prof-new-pw')?.value || '';

    if (new_password && !isStrongPassword(new_password)) {
      window.showToast('Mật khẩu mới phải từ 6 ký tự trở lên, gồm cả chữ và số!', 'warning');
      return;
    }

    try {
      const res = await API.updateProfile({ full_name, email, student_code, class_name, course, current_password, new_password });
      if (window.appState.user) {
        window.appState.user.full_name = res.full_name || full_name;
        window.appState.user.email = res.email || email;
        localStorage.setItem('quiz_auth_user', JSON.stringify(window.appState.user));
        const nameEl = document.getElementById('header-user-name');
        const avatarEl = document.getElementById('header-user-avatar');
        if (nameEl) nameEl.textContent = window.appState.user.full_name;
        if (avatarEl) avatarEl.textContent = window.appState.user.full_name.charAt(0).toUpperCase();
      }
      document.getElementById('prof-cur-pw').value = '';
      document.getElementById('prof-new-pw').value = '';
      document.getElementById('modal-profile')?.classList.remove('active');
      window.showToast(res.message || 'Cập nhật thông tin cá nhân thành công!', 'success');
    } catch (err) {
      window.showToast(err.message, 'error');
    }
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
    const em = document.getElementById('reg-email')?.value.trim() || '';
    const p = document.getElementById('reg-password').value;
    const cp = document.getElementById('reg-confirm-password')?.value || '';

    if (!isStrongPassword(p)) {
      window.showToast('Mật khẩu phải từ 6 ký tự trở lên, gồm cả chữ cái và chữ số!', 'warning');
      return;
    }
    if (p !== cp) {
      window.showToast('Mật khẩu nhập lại không khớp!', 'error');
      return;
    }

    try {
      const res = await API.register(u, p, fn, sc, cl, co, em, true);
      if (res.success && res.user) {
        document.getElementById('modal-auth')?.classList.remove('active');
        document.getElementById('form-register')?.reset();
        updatePasswordStrengthLabel('', 'reg-pw-strength');
        applyUserSession(res.user);
        window.showToast('Đăng ký và đăng nhập tài khoản Sinh viên thành công!', 'success');
      }
    } catch (err) {
      window.showToast(err.message, 'error');
    }
  });
}

function isStrongPassword(pw) {
  return typeof pw === 'string' && pw.length >= 6 && /[A-Za-z]/.test(pw) && /[0-9]/.test(pw);
}

function updatePasswordStrengthLabel(pw, elId) {
  const el = document.getElementById(elId);
  if (!el) return;
  if (!pw) { el.textContent = ''; return; }
  if (pw.length < 6) {
    el.innerHTML = '<span style="color:#ef4444;">⚠️ Quá ngắn (cần ≥ 6 ký tự)</span>';
  } else if (!/[A-Za-z]/.test(pw) || !/[0-9]/.test(pw)) {
    el.innerHTML = '<span style="color:#f59e0b;">🟡 Trung bình (nên có cả chữ và số)</span>';
  } else if (pw.length >= 8 && /[^A-Za-z0-9]/.test(pw)) {
    el.innerHTML = '<span style="color:#10b981;">🛡️ Mạnh</span>';
  } else {
    el.innerHTML = '<span style="color:#34d399;">✅ Đạt yêu cầu (Khá)</span>';
  }
}

async function openProfileModal() {
  if (!window.appState?.user) {
    openAuthModal(false);
    return;
  }
  const modal = document.getElementById('modal-profile');
  if (!modal) return;
  try {
    const prof = await API.getProfile();
    document.getElementById('prof-username').value = prof.username || '';
    document.getElementById('prof-role').value = prof.role === 'teacher' ? 'Giảng viên' : (prof.role === 'admin' ? 'Quản trị viên' : 'Sinh viên');
    document.getElementById('prof-fullname').value = prof.full_name || '';
    document.getElementById('prof-email').value = prof.email || '';
    document.getElementById('prof-student-code').value = prof.student_code || '';
    document.getElementById('prof-class-name').value = prof.class_name || '';
    document.getElementById('prof-course').value = prof.course || '';
    const stFields = document.getElementById('prof-student-fields');
    if (stFields) stFields.style.display = (prof.role === 'student') ? 'grid' : 'none';
    document.getElementById('prof-cur-pw').value = '';
    document.getElementById('prof-new-pw').value = '';
    modal.classList.add('active');
  } catch (err) {
    window.showToast('Không thể tải hồ sơ cá nhân: ' + err.message, 'error');
  }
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
