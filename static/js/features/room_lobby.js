/**
 * room_lobby.js - Phòng chờ trước khi thi, điều phối phòng thi và màn hình bảng xếp hạng kết thúc
 */

function initRoomLobby() {
  document.getElementById('btn-host-start-exam')?.addEventListener('click', () => {
    wsClient.hostStartExam();
  });

  document.getElementById('btn-student-begin-exam')?.addEventListener('click', () => {
    wsClient.studentBeginExam();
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

  document.getElementById('btn-back-to-rooms')?.addEventListener('click', () => {
    wsClient.disconnectRoom();
    switchTab('rooms');
  });
}

window.joinRoom = function(roomCode) {
  if (!window.appState.user) {
    openAuthModal();
    return;
  }
  const userName = window.appState.userName;
  window.appState.currentRoomInfo = {};

  document.querySelectorAll('.tab-pane').forEach(el => el.classList.remove('active'));
  const lobbyView = document.getElementById('view-room-lobby');
  if (lobbyView) lobbyView.classList.add('active');

  wsClient.connectRoom(roomCode, userName, {
    onConnected: () => {
      window.showToast(`Đã kết nối vào phòng thi ${roomCode}`, 'success');
    },

    onParticipantJoined: (msg) => {
      renderLobbyWaitingRoom(roomCode, msg);
    },

    onExamOpened: (msg) => {
      window.showToast(msg.message || 'Phòng thi đã mở! Sinh viên có thể bấm Bắt đầu làm bài.', 'success');
      renderLobbyWaitingRoom(roomCode, { ...window.appState.currentRoomInfo, status: 'in_progress' });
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
        roomName: msg.room_name || `Phòng ${roomCode}`,
        initialAnswers: msg.saved_answers || {}
      });
      if (msg.is_submitted) {
        examEngine.isSubmitted = true;
        window.showToast('Bạn đã nộp bài trước đó, đang chờ phòng thi kết thúc.', 'info');
      }
    },

    onPeerSubmitted: (msg) => {
      window.showToast(`🔔 Sinh viên ${msg.username || msg.user_name || ''} đã nộp bài`, 'info');
    },

    onPersonalResult: (msg) => {
      window.showToast(`Bạn trả lời đúng ${msg.correct_count}/${msg.total_questions} câu! (Điểm: ${msg.score})`, 'success');
      examEngine.lastResultDetails = msg.details;
    },

    onExamFinished: (msg) => {
      renderExamFinishedScreen(msg.room_code, msg.leaderboard || [], msg.personal_result);
    },

    onError: (errMsg) => {
      alert(errMsg);
      switchTab('rooms');
    }
  });
};

function renderLobbyWaitingRoom(roomCode, payload = {}) {
  const prev = window.appState.currentRoomInfo || {};
  const info = { ...prev, ...payload };
  window.appState.currentRoomInfo = info;

  const participants = Array.isArray(info.participants) ? info.participants : [];
  const currentRoom = window.appState.allRooms.find(r => String(r.room_code || r.room_id) === String(roomCode));

  const roomName = info.room_name || (currentRoom ? currentRoom.room_name : `Phòng ${roomCode}`);
  const hostName = info.host_name || (currentRoom ? currentRoom.host_name : '--');
  const duration = info.duration_minutes || (currentRoom ? currentRoom.duration_minutes : '--');
  const totalQ = info.total_questions ?? (currentRoom ? currentRoom.num_questions : '--');
  const status = info.status || (currentRoom ? currentRoom.status : 'waiting');
  const startedAt = info.started_at || '';
  const endedAt = info.ended_at || '';

  document.getElementById('lobby-room-code').textContent = roomCode;
  document.getElementById('lobby-room-name').textContent = roomName;
  const hostEl = document.getElementById('lobby-host-name');
  if (hostEl) hostEl.textContent = hostName;
  const durEl = document.getElementById('lobby-duration');
  if (durEl) durEl.textContent = `${duration} phút`;
  const totalQEl = document.getElementById('lobby-total-questions');
  if (totalQEl) totalQEl.textContent = `${totalQ} câu`;

  const scheduleEl = document.getElementById('lobby-schedule');
  if (scheduleEl) {
    if (startedAt && endedAt) scheduleEl.textContent = `${startedAt} → ${endedAt}`;
    else if (startedAt) scheduleEl.textContent = `Mở lúc ${startedAt}`;
    else if (endedAt) scheduleEl.textContent = `Đóng lúc ${endedAt}`;
    else scheduleEl.textContent = 'Mở thủ công';
  }

  const statusEl = document.getElementById('lobby-status-text');
  if (statusEl) {
    if (status === 'in_progress') {
      statusEl.textContent = '🟢 Phòng đã mở — Đang làm bài';
      statusEl.style.color = '#10b981';
    } else if (status === 'finished') {
      statusEl.textContent = '🔴 Đã kết thúc';
      statusEl.style.color = '#ef4444';
    } else {
      statusEl.textContent = '🟡 Đang chờ bắt đầu';
      statusEl.style.color = '#f59e0b';
    }
  }

  const isHost = Boolean(info.is_host) ||
    participants.some(p => (p.username || p.user_name) === window.appState.userName && p.is_host) ||
    (window.appState.role === 'teacher' && hostName === window.appState.userName);
  window.appState.isCurrentHost = isHost;

  const hostActions = document.getElementById('lobby-host-actions');
  const btnHostStart = document.getElementById('btn-host-start-exam');
  const hostRunningInfo = document.getElementById('lobby-host-running-info');
  const memberWaiting = document.getElementById('lobby-member-waiting');
  const studentBegin = document.getElementById('lobby-student-begin');

  if (isHost) {
    if (hostActions) hostActions.style.display = 'block';
    if (memberWaiting) memberWaiting.style.display = 'none';
    if (studentBegin) studentBegin.style.display = 'none';
    if (btnHostStart) btnHostStart.style.display = (status === 'waiting') ? 'inline-flex' : 'none';
    if (hostRunningInfo) hostRunningInfo.style.display = (status === 'in_progress') ? 'block' : 'none';
  } else {
    if (hostActions) hostActions.style.display = 'none';
    if (status === 'in_progress') {
      if (memberWaiting) memberWaiting.style.display = 'none';
      if (studentBegin) studentBegin.style.display = 'block';
    } else {
      if (memberWaiting) memberWaiting.style.display = 'block';
      if (studentBegin) studentBegin.style.display = 'none';
    }
  }

  const grid = document.getElementById('lobby-participants-grid');
  const countEl = document.getElementById('lobby-participant-count');
  if (countEl) countEl.textContent = `${participants.length} người`;

  if (grid) {
    grid.innerHTML = participants.map(p => {
      const uname = p.username || p.user_name || '?';
      const isOnline = p.online !== false;
      return `
        <div class="participant-card ${p.is_host ? 'is-host' : ''}" style="${isOnline ? '' : 'opacity:0.55;'}">
          <div class="user-avatar-circle" style="width:30px;height:30px;font-size:0.8rem;">
            ${uname.charAt(0).toUpperCase()}
          </div>
          <div style="font-size:0.9rem; font-weight:600; color:var(--text-primary);">
            ${escapeHtml(uname)}
          </div>
          ${p.is_host
            ? '<span class="host-badge-tag">👨‍🏫 Giảng viên</span>'
            : `<span style="font-size:0.7rem; color:${isOnline ? '#10b981' : 'var(--text-muted)'};">${isOnline ? '🎓 Sinh viên' : '⚪ Đã rời'}</span>`
          }
        </div>
      `;
    }).join('');
  }
}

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
              <strong style="color: ${isMe ? '#a5b4fc' : '#fff'};">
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
    renderExamFinishedScreen(roomCode, res.leaderboard || res.results || [], null);
  } catch (err) {
    alert(err.message);
  }
};
