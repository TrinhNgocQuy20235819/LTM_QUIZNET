/**
 * rooms.js - Quản lý danh sách phòng thi, tìm kiếm/lọc và tạo phòng thi mới
 */

// Lưu danh sách sinh viên và tập username đã chọn cho Modal Tạo/Sửa phòng
let crAllStudents = [];
let crSelectedUsers = new Set();
let crEditingRoomId = null;

function formatDateTimeForInput(serverDtStr) {
  if (!serverDtStr || serverDtStr.length < 16) return '';
  return serverDtStr.slice(0, 16).replace(' ', 'T');
}

window.openEditRoomModal = async function(monitorData) {
  if (!monitorData) return;
  crEditingRoomId = monitorData.room_id;

  const titleEl = document.getElementById('cr-modal-title');
  const submitBtn = document.getElementById('cr-submit-btn');
  if (titleEl) titleEl.textContent = `✏️ Chỉnh Sửa Phòng Thi #${monitorData.room_id}`;
  if (submitBtn) submitBtn.textContent = '💾 Lưu Thay Đổi';

  document.getElementById('modal-create-room')?.classList.add('active');
  await loadCreateRoomFormData();

  document.getElementById('cr-room-name').value = monitorData.room_name || '';
  document.getElementById('cr-duration').value = monitorData.duration_minutes || 15;
  if (document.getElementById('cr-started-at')) {
    document.getElementById('cr-started-at').value = formatDateTimeForInput(monitorData.started_at || '');
  }
  if (document.getElementById('cr-ended-at')) {
    document.getElementById('cr-ended-at').value = formatDateTimeForInput(monitorData.ended_at || '');
  }

  // Khóa các trường cấu trúc đề khi sửa phòng
  ['cr-category', 'cr-easy', 'cr-medium', 'cr-hard'].forEach((id) => {
    const el = document.getElementById(id);
    if (el) el.disabled = true;
  });

  crSelectedUsers.clear();
  (monitorData.allowed_users || []).forEach((u) => crSelectedUsers.add(u));
  renderCreateRoomStudentsList();
  updateSelectedStudentsCount();
};

function formatDateTimeForServer(dtLocalValue) {
  if (!dtLocalValue) return '';
  // Chuyển "YYYY-MM-DDTHH:MM" -> "YYYY-MM-DD HH:MM:00"
  const formatted = dtLocalValue.replace('T', ' ');
  return formatted.length === 16 ? `${formatted}:00` : formatted;
}

function updateSelectedStudentsCount() {
  const countEl = document.getElementById('cr-selected-count');
  if (countEl) countEl.textContent = `Đã chọn: ${crSelectedUsers.size} sinh viên`;
}

function getFilteredStudentsForCreateRoom() {
  const classFilter = document.getElementById('cr-student-class-filter')?.value || 'all';
  const search = (document.getElementById('cr-student-search')?.value || '').toLowerCase().trim();

  return crAllStudents.filter((s) => {
    if (classFilter !== 'all' && s.class_name !== classFilter) return false;
    if (search) {
      const matchName = (s.full_name || '').toLowerCase().includes(search);
      const matchUser = (s.username || '').toLowerCase().includes(search);
      const matchCode = (s.student_code || '').toLowerCase().includes(search);
      return matchName || matchUser || matchCode;
    }
    return true;
  });
}

function renderCreateRoomStudentsList() {
  const container = document.getElementById('cr-students-list');
  if (!container) return;

  const filtered = getFilteredStudentsForCreateRoom();
  if (filtered.length === 0) {
    container.innerHTML = `<div style="text-align:center; color:var(--text-muted); font-size:0.85rem; padding:1rem;">Không có sinh viên nào phù hợp.</div>`;
    return;
  }

  container.innerHTML = filtered.map((s) => {
    const checked = crSelectedUsers.has(s.username) ? 'checked' : '';
    const subInfo = [s.username, s.student_code, s.class_name].filter(Boolean).join(' • ');
    return `
      <label style="display:flex; align-items:center; gap:0.6rem; padding:0.4rem 0.5rem; border-radius:6px; cursor:pointer; font-size:0.88rem;">
        <input type="checkbox" class="cr-student-checkbox" value="${escapeHtml(s.username)}" ${checked}>
        <span style="font-weight:600;">${escapeHtml(s.full_name || s.username)}</span>
        <span style="font-size:0.78rem; color:var(--text-muted);">(${escapeHtml(subInfo)})</span>
      </label>
    `;
  }).join('');

  container.querySelectorAll('.cr-student-checkbox').forEach((cb) => {
    cb.addEventListener('change', (e) => {
      const uname = e.target.value;
      if (e.target.checked) crSelectedUsers.add(uname);
      else crSelectedUsers.delete(uname);
      updateSelectedStudentsCount();
    });
  });
}

async function loadCreateRoomFormData() {
  crSelectedUsers.clear();
  updateSelectedStudentsCount();

  // 1. Nạp danh mục chủ đề
  const catSelect = document.getElementById('cr-category');
  if (catSelect) {
    const catRes = await API.getCategories();
    const cats = catRes.categories || [];
    catSelect.innerHTML = '<option value="all">Tất cả chủ đề</option>' +
      cats.map((c) => `<option value="${escapeHtml(c)}">${escapeHtml(c)}</option>`).join('');
  }

  // 2. Nạp danh sách sinh viên & bộ lọc lớp
  const stRes = await API.getStudentsList('all', 'all');
  crAllStudents = stRes.students || [];

  const classSelect = document.getElementById('cr-student-class-filter');
  if (classSelect) {
    const classes = [...new Set(crAllStudents.map((s) => s.class_name).filter(Boolean))].sort();
    classSelect.innerHTML = '<option value="all">Tất cả các lớp</option>' +
      classes.map((cls) => `<option value="${escapeHtml(cls)}">${escapeHtml(cls)}</option>`).join('');
  }

  renderCreateRoomStudentsList();
}

function initRoomsTab() {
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

  document.getElementById('btn-open-create-room')?.addEventListener('click', () => {
    if (window.appState.role !== 'teacher') {
      window.showToast('Chỉ Giảng viên mới có quyền tạo phòng thi!', 'error');
      return;
    }
    crEditingRoomId = null;
    const titleEl = document.getElementById('cr-modal-title');
    const submitBtn = document.getElementById('cr-submit-btn');
    if (titleEl) titleEl.textContent = '➕ Tạo Phòng Thi Mới (Giảng Viên)';
    if (submitBtn) submitBtn.textContent = '🚀 Khởi Tạo Phòng Thi';
    ['cr-category', 'cr-easy', 'cr-medium', 'cr-hard'].forEach((id) => {
      const el = document.getElementById(id);
      if (el) el.disabled = false;
    });
    document.getElementById('cr-room-name').value = '';
    if (document.getElementById('cr-started-at')) document.getElementById('cr-started-at').value = '';
    if (document.getElementById('cr-ended-at')) document.getElementById('cr-ended-at').value = '';
    document.getElementById('modal-create-room')?.classList.add('active');
    loadCreateRoomFormData();
  });

  document.getElementById('cr-student-class-filter')?.addEventListener('change', renderCreateRoomStudentsList);
  document.getElementById('cr-student-search')?.addEventListener('input', renderCreateRoomStudentsList);

  document.getElementById('btn-cr-select-all')?.addEventListener('click', () => {
    getFilteredStudentsForCreateRoom().forEach((s) => crSelectedUsers.add(s.username));
    renderCreateRoomStudentsList();
    updateSelectedStudentsCount();
  });

  document.getElementById('btn-cr-clear-all')?.addEventListener('click', () => {
    getFilteredStudentsForCreateRoom().forEach((s) => crSelectedUsers.delete(s.username));
    renderCreateRoomStudentsList();
    updateSelectedStudentsCount();
  });

  document.getElementById('form-create-room')?.addEventListener('submit', async (e) => {
    e.preventDefault();
    const name = document.getElementById('cr-room-name').value.trim();
    const category = document.getElementById('cr-category')?.value || 'all';
    const duration = parseInt(document.getElementById('cr-duration').value) || 15;
    const easy = parseInt(document.getElementById('cr-easy').value) || 0;
    const medium = parseInt(document.getElementById('cr-medium').value) || 0;
    const hard = parseInt(document.getElementById('cr-hard').value) || 0;
    const startedAt = formatDateTimeForServer(document.getElementById('cr-started-at')?.value || '');
    const endedAt = formatDateTimeForServer(document.getElementById('cr-ended-at')?.value || '');
    const allowedUsers = Array.from(crSelectedUsers);

    if (easy + medium + hard <= 0) {
      window.showToast('Vui lòng thiết lập ít nhất 1 câu hỏi!', 'warning');
      return;
    }
    if (allowedUsers.length === 0) {
      window.showToast('Vui lòng chọn ít nhất 1 sinh viên trong danh sách được phép thi!', 'warning');
      return;
    }

    try {
      if (crEditingRoomId !== null) {
        await API.updateRoom({
          room_id: crEditingRoomId,
          room_name: name,
          duration_minutes: duration,
          started_at: startedAt,
          ended_at: endedAt,
          allowed_users: allowedUsers
        });
        document.getElementById('modal-create-room')?.classList.remove('active');
        window.showToast(`Đã cập nhật phòng thi #${crEditingRoomId}!`, 'success');
        if (typeof renderLobbyWaitingRoom === 'function') {
          renderLobbyWaitingRoom(crEditingRoomId, {
            room_name: name,
            duration_minutes: duration,
            started_at: startedAt,
            ended_at: endedAt
          });
        }
        if (typeof loadHostRoomMonitor === 'function') {
          loadHostRoomMonitor(crEditingRoomId);
        }
        crEditingRoomId = null;
      } else {
        const res = await API.createRoom({
          room_name: name,
          question_category: category,
          duration_minutes: duration,
          easy_count: easy,
          medium_count: medium,
          hard_count: hard,
          started_at: startedAt,
          ended_at: endedAt,
          allowed_users: allowedUsers
        });

        document.getElementById('modal-create-room')?.classList.remove('active');
        window.showToast(`Đã tạo phòng thi: #${res.room_code}`, 'success');
        joinRoom(res.room_code);
      }
    } catch (err) {
      window.showToast((crEditingRoomId !== null ? 'Lỗi cập nhật phòng: ' : 'Lỗi tạo phòng: ') + err.message, 'error');
    }
  });

  document.getElementById('btn-open-join-code')?.addEventListener('click', () => {
    const code = prompt('Nhập mã phòng thi:');
    if (code && code.trim().length >= 1) {
      joinRoom(code.trim().toUpperCase());
    }
  });
}

async function loadRoomsREST() {
  const res = await API.getRooms('exam');
  window.appState.allRooms = res.rooms || [];
  renderRoomsList(window.appState.allRooms);
}

function renderRoomsList(rooms) {
  const container = document.getElementById('rooms-grid-container');
  if (!container) return;

  const isTeacher = (window.appState.role === 'teacher');
  const currentFilter = document.querySelector('.filter-pill-btn.active')?.getAttribute('data-filter') || 'all';
  const searchTerm = (document.getElementById('input-search-room')?.value || '').toLowerCase().trim();

  const filtered = rooms.filter(r => {
    if (currentFilter !== 'all' && r.status !== currentFilter) return false;
    if (searchTerm) {
      const matchName = (r.room_name || '').toLowerCase().includes(searchTerm);
      const matchCode = String(r.room_code || r.room_id || '').toLowerCase().includes(searchTerm);
      const matchHost = (r.host_name || '').toLowerCase().includes(searchTerm);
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
    const code = room.room_code || String(room.room_id);
    let statusPill = '';
    let actionBtn = '';

    if (room.status === 'waiting') {
      statusPill = `<span class="status-pill status-waiting">🟡 Chưa bắt đầu</span>`;
      actionBtn = `<button class="btn btn-primary" onclick="joinRoom('${code}')">${isTeacher ? '🎛️ Vào Quản Lý Phòng' : '🚀 Tham Gia Phòng Thi'}</button>`;
    } else if (room.status === 'in_progress') {
      statusPill = `<span class="status-pill status-in_progress">🟢 Đang diễn ra</span>`;
      if (!isTeacher && room.my_submitted) {
        actionBtn = `<button class="btn btn-secondary" onclick="viewMySubmittedRoomResult('${code}')">📊 Đã Nộp — Xem Kết Quả</button>`;
      } else {
        actionBtn = `<button class="btn btn-secondary" onclick="joinRoom('${code}')">${isTeacher ? '🎛️ Giám Sát Phòng Thi' : '⚡ Vào Phòng Thi'}</button>`;
      }
    } else if (room.status === 'finished') {
      statusPill = `<span class="status-pill status-finished">🔴 Đã kết thúc</span>`;
      if (isTeacher) {
        actionBtn = `<button class="btn btn-primary" onclick="joinRoom('${code}')">🎛️ Quản Lý &amp; Công Bố</button>`;
      } else if (room.my_submitted) {
        actionBtn = `<button class="btn btn-secondary" onclick="viewMySubmittedRoomResult('${code}')">📊 Xem Kết Quả Của Tôi</button>`;
      } else {
        actionBtn = `<button class="btn btn-secondary" disabled>⏳ Kỳ Thi Đã Kết Thúc</button>`;
      }
    } else {
      statusPill = `<span class="status-pill" style="background:rgba(100,116,139,0.18); color:var(--text-muted);">🔒 Đã đóng</span>`;
      actionBtn = isTeacher
        ? `<button class="btn btn-secondary" onclick="viewFinishedRoomResults('${code}')">🏆 Xem Bảng Điểm</button>`
        : `<button class="btn btn-secondary" disabled>🔒 Phòng Đã Đóng</button>`;
    }

    const totalQuestions = room.total_questions ?? room.num_questions ?? 0;
    const categoryLabel = (!room.question_category || room.question_category === 'all')
      ? 'Tất cả chủ đề'
      : room.question_category;

    return `
      <div class="room-card">
        <div>
          <div class="room-card-header">
            <div>
              <h3 class="room-card-title">${escapeHtml(room.room_name)}</h3>
              <div style="font-size: 0.8rem; color: var(--text-muted); margin-top: 0.2rem;">
                Giảng viên: <strong style="color: var(--text-primary);">${escapeHtml(room.host_name || '--')}</strong>
              </div>
            </div>
            <div class="room-code-badge" onclick="copyRoomCode('${code}')" title="Bấm để sao chép mã">
              <span>#${code}</span> 📋
            </div>
          </div>

          <div style="margin-bottom: 0.75rem; display:flex; justify-content:space-between; align-items:center;">
            ${statusPill}
            <span style="font-size:0.75rem; color:#10b981; font-weight:600;">🎲 Đề random riêng/SV</span>
          </div>

          <div class="room-meta-grid">
            <div class="meta-item">
              <span class="meta-label">Thời gian thi</span>
              <span class="meta-value">⏱️ ${room.duration_minutes} phút</span>
            </div>
            <div class="meta-item">
              <span class="meta-label">Số câu hỏi/đề</span>
              <span class="meta-value">📝 ${totalQuestions} câu</span>
            </div>
            <div class="meta-item">
              <span class="meta-label">Tham gia</span>
              <span class="meta-value">👥 ${room.participant_count ?? 0} người</span>
            </div>
            <div class="meta-item">
              <span class="meta-label">Chủ đề</span>
              <span class="meta-value">📚 ${escapeHtml(categoryLabel)}</span>
            </div>
          </div>

          ${(room.started_at || room.ended_at) ? `
            <div style="font-size: 0.78rem; color: var(--text-muted); margin-bottom: 0.75rem;">
              🕒 ${room.started_at ? `Mở: <strong>${escapeHtml(room.started_at)}</strong>` : ''}${(room.started_at && room.ended_at) ? ' • ' : ''}${room.ended_at ? `Đóng: <strong>${escapeHtml(room.ended_at)}</strong>` : ''}
            </div>
          ` : ''}
        </div>

        <div class="room-card-actions">
          ${actionBtn}
        </div>
      </div>
    `;
  }).join('');
}

window.handleDeleteRoom = async function(roomCode) {
  if (!(await window.showConfirm(`Bạn có chắc chắn muốn xóa phòng thi #${roomCode} không?`, { okText: 'Xóa', danger: true }))) return;
  try {
    await API.deleteRoom(roomCode);
    window.showToast(`Đã xóa phòng thi #${roomCode}`, 'success');
    loadRoomsREST();
  } catch (err) {
    window.showToast(err.message, 'error');
  }
};

function copyRoomCode(code) {
  navigator.clipboard.writeText(code).then(() => {
    window.showToast(`Đã sao chép mã phòng: ${code}`, 'success');
  });
}
