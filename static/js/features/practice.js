/**
 * practice.js - Quản lý Phòng Luyện Tập Cá Nhân & Bộ Câu Hỏi Luyện Tập Riêng
 */

let prAllRooms = [];

function switchPracticeSubTab(subTab) {
  const btnRooms = document.getElementById('btn-pr-tab-rooms');
  const btnQ = document.getElementById('btn-pr-tab-questions');
  const paneRooms = document.getElementById('pr-pane-rooms');
  const paneQ = document.getElementById('pr-pane-questions');
  const btnCreateRoom = document.getElementById('btn-open-create-practice');
  const btnAddQ = document.getElementById('btn-open-add-practice-q');

  if (subTab === 'questions') {
    if (btnRooms) btnRooms.className = 'btn btn-secondary';
    if (btnQ) btnQ.className = 'btn btn-primary';
    if (paneRooms) paneRooms.style.display = 'none';
    if (paneQ) paneQ.style.display = 'block';
    if (btnCreateRoom) btnCreateRoom.style.display = 'none';
    if (btnAddQ) btnAddQ.style.display = 'inline-flex';
    if (typeof loadPracticeQuestions === 'function') loadPracticeQuestions();
  } else {
    if (btnRooms) btnRooms.className = 'btn btn-primary';
    if (btnQ) btnQ.className = 'btn btn-secondary';
    if (paneRooms) paneRooms.style.display = 'block';
    if (paneQ) paneQ.style.display = 'none';
    if (btnCreateRoom) btnCreateRoom.style.display = 'inline-flex';
    if (btnAddQ) btnAddQ.style.display = 'none';
    loadPracticeRooms();
  }
}

async function loadPracticeRooms() {
  const res = await API.getRooms('practice');
  prAllRooms = res.rooms || [];
  renderPracticeRoomsList(prAllRooms);
}

function renderPracticeRoomsList(rooms) {
  const container = document.getElementById('practice-rooms-grid');
  if (!container) return;

  const activeFilter = document.querySelector('.pr-filter-pill.active')?.getAttribute('data-pr-filter') || 'all';
  const search = (document.getElementById('input-search-practice-room')?.value || '').toLowerCase().trim();

  const filtered = rooms.filter((r) => {
    if (activeFilter !== 'all' && r.status !== activeFilter) return false;
    if (search) {
      const mName = (r.room_name || '').toLowerCase().includes(search);
      const mCat = (r.question_category || '').toLowerCase().includes(search);
      return mName || mCat;
    }
    return true;
  });

  if (filtered.length === 0) {
    container.innerHTML = `
      <div style="grid-column: 1/-1; text-align: center; padding: 3rem 1rem; color: var(--text-muted);">
        <p style="font-size: 1.05rem; margin-bottom: 0.4rem;">Chưa có phòng luyện tập nào phù hợp</p>
        <p style="font-size: 0.85rem;">Hãy bấm <strong>"➕ Tạo Phòng Luyện Tập"</strong> để bắt đầu ôn luyện!</p>
      </div>
    `;
    return;
  }

  container.innerHTML = filtered.map((room) => {
    const rid = room.room_id || room.room_code;
    const catLabel = (!room.question_category || room.question_category === 'all') ? 'Tất cả chủ đề' : room.question_category;

    let statusPill = `<span class="status-pill status-waiting">🟡 Chưa làm</span>`;
    let actionBtn = `<button type="button" class="btn btn-primary" onclick="startExistingPracticeRoom(${rid})">▶️ Bắt Đầu Làm Bài</button>`;

    if (room.status === 'in_progress') {
      statusPill = `<span class="status-pill status-in_progress">🟢 Đang làm</span>`;
      actionBtn = `<button type="button" class="btn btn-secondary" onclick="startExistingPracticeRoom(${rid})">⚡ Tiếp Tục Làm Bài</button>`;
    } else if (room.status === 'finished') {
      statusPill = `<span class="status-pill status-finished">🔴 Đã hoàn thành</span>`;
      actionBtn = `<button type="button" class="btn btn-secondary" onclick="viewPracticeRoomResult(${rid})">📊 Xem Kết Quả &amp; Đáp Án</button>`;
    }

    return `
      <div class="room-card">
        <div>
          <div class="room-card-header">
            <div>
              <h3 class="room-card-title">${escapeHtml(room.room_name)}</h3>
              <div style="font-size: 0.8rem; color: var(--text-muted); margin-top: 0.2rem;">Chế độ: <strong>Luyện tập cá nhân</strong></div>
            </div>
            <div class="room-code-badge">#${rid}</div>
          </div>

          <div style="margin-bottom: 0.75rem;">${statusPill}</div>

          <div class="room-meta-grid">
            <div class="meta-item">
              <span class="meta-label">Thời gian</span>
              <span class="meta-value">⏱️ ${room.duration_minutes} phút</span>
            </div>
            <div class="meta-item">
              <span class="meta-label">Số câu hỏi</span>
              <span class="meta-value">📝 ${room.total_questions || 0} câu</span>
            </div>
            <div class="meta-item" style="grid-column: 1 / -1;">
              <span class="meta-label">Chủ đề</span>
              <span class="meta-value">📚 ${escapeHtml(catLabel)}</span>
            </div>
          </div>
        </div>

        <div class="room-card-actions">
          ${actionBtn}
        </div>
      </div>
    `;
  }).join('');
}

window.startExistingPracticeRoom = async function(roomId) {
  try {
    const res = await API.enterPracticeRoom(roomId);
    if (res.questions && res.questions.length > 0) {
      examEngine.initExam({
        mode: 'practice',
        roomCode: String(res.room_id),
        roomName: res.room_name || 'Luyện tập',
        questions: res.questions,
        durationSeconds: res.remaining_seconds || (res.duration_minutes || 10) * 60,
        initialAnswers: res.saved_answers || {}
      });
    }
  } catch (err) {
    window.showToast('Không thể vào phòng luyện tập: ' + err.message, 'error');
  }
};

window.viewPracticeRoomResult = async function(roomId) {
  try {
    const res = await API.getMyRoomResult(roomId);
    if (res && Array.isArray(res.details)) {
      showExamDetailsModal(
        `Kết quả: ${res.room_name || ''} — Điểm: ${Number(res.score || 0).toFixed(1)} (${res.correct_count || 0}/${res.total_questions || 0} câu)`,
        res.details
      );
    }
  } catch (err) {
    window.showToast(err.message, 'error');
  }
};

function initPracticeTab() {
  refreshCategorySelects();

  document.getElementById('btn-pr-tab-rooms')?.addEventListener('click', () => switchPracticeSubTab('rooms'));
  document.getElementById('btn-pr-tab-questions')?.addEventListener('click', () => switchPracticeSubTab('questions'));

  document.querySelectorAll('.pr-filter-pill').forEach((btn) => {
    btn.addEventListener('click', () => {
      document.querySelectorAll('.pr-filter-pill').forEach((b) => b.classList.remove('active'));
      btn.classList.add('active');
      renderPracticeRoomsList(prAllRooms);
    });
  });

  document.getElementById('input-search-practice-room')?.addEventListener('input', () => {
    renderPracticeRoomsList(prAllRooms);
  });

  document.getElementById('btn-open-create-practice')?.addEventListener('click', () => {
    refreshCategorySelects();
    document.getElementById('modal-create-practice')?.classList.add('active');
  });

  document.getElementById('form-create-practice')?.addEventListener('submit', async (e) => {
    e.preventDefault();
    const roomName = document.getElementById('pr-room-name')?.value.trim() || 'Luyện tập Mạng máy tính';
    const category = document.getElementById('practice-category-select')?.value || 'all';
    const duration = parseInt(document.getElementById('practice-duration').value) || 10;
    const easy = parseInt(document.getElementById('practice-easy').value) || 0;
    const medium = parseInt(document.getElementById('practice-medium').value) || 0;
    const hard = parseInt(document.getElementById('practice-hard').value) || 0;

    if (easy + medium + hard <= 0) {
      window.showToast('Vui lòng chọn ít nhất 1 câu hỏi!', 'warning');
      return;
    }

    const startBtn = document.getElementById('btn-start-practice');
    if (startBtn) {
      startBtn.disabled = true;
      startBtn.textContent = 'Đang tạo phòng & tải đề...';
    }

    try {
      const res = await API.startPractice({
        room_name: roomName,
        question_category: category,
        duration_minutes: duration,
        easy_count: easy,
        medium_count: medium,
        hard_count: hard
      });

      document.getElementById('modal-create-practice')?.classList.remove('active');
      if (res.questions && res.questions.length > 0) {
        examEngine.initExam({
          mode: 'practice',
          roomCode: String(res.room_id),
          roomName: res.room_name || roomName,
          questions: res.questions,
          durationSeconds: res.remaining_seconds || duration * 60
        });
      }
    } catch (err) {
      window.showToast('Lỗi tạo phòng luyện tập: ' + err.message, 'error');
    } finally {
      if (startBtn) {
        startBtn.disabled = false;
        startBtn.textContent = '🚀 Tạo & Bắt Đầu Luyện Tập';
      }
    }
  });

  document.getElementById('btn-view-practice-details')?.addEventListener('click', () => {
    document.getElementById('modal-practice-result')?.classList.remove('active');
    if (examEngine.lastResultDetails) {
      showExamDetailsModal('Chi tiết bài thi luyện tập', examEngine.lastResultDetails);
    }
    switchTab('practice');
  });
}
