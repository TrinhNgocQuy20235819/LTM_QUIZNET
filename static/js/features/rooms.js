/**
 * rooms.js - Quản lý danh sách phòng thi, tìm kiếm/lọc và tạo phòng thi mới
 */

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
    const code = prompt('Nhập mã phòng thi:');
    if (code && code.trim().length >= 1) {
      joinRoom(code.trim().toUpperCase());
    }
  });
}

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
      actionBtn = `<button class="btn btn-secondary" onclick="joinRoom('${code}')">⚡ Vào Phòng Thi</button>`;
    } else {
      statusPill = `<span class="status-pill status-finished">🔴 Đã kết thúc</span>`;
      actionBtn = `<button class="btn btn-secondary" onclick="viewFinishedRoomResults('${code}')">🏆 Xem Kết Quả &amp; Xếp Hạng</button>`;
    }

    const deleteBtn = isTeacher
      ? `<button class="btn btn-danger btn-sm" onclick="handleDeleteRoom('${code}')" title="Xóa phòng thi này">🗑️</button>`
      : '';

    return `
      <div class="room-card">
        <div>
          <div class="room-card-header">
            <div>
              <h3 class="room-card-title">${escapeHtml(room.room_name)}</h3>
              <div style="font-size: 0.8rem; color: var(--text-muted); margin-top: 0.2rem;">Giảng viên: <strong style="color: #fff;">${escapeHtml(room.host_name)}</strong></div>
            </div>
            <div class="room-code-badge" onclick="copyRoomCode('${code}')" title="Bấm để sao chép mã">
              <span>#${code}</span> 📋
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

function copyRoomCode(code) {
  navigator.clipboard.writeText(code).then(() => {
    window.showToast(`Đã sao chép mã phòng: ${code}`, 'success');
  });
}
