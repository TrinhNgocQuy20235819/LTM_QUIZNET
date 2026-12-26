/**
 * room_lobby.js - Phòng chờ trước khi thi, điều phối phòng thi và màn hình bảng xếp hạng kết thúc
 */

function switchStudentRoomTab(tab) {
  const btnExam = document.getElementById('btn-sv-tab-exam');
  const btnRes = document.getElementById('btn-sv-tab-result');
  const paneExam = document.getElementById('sv-pane-exam');
  const paneRes = document.getElementById('sv-pane-result');

  if (tab === 'result') {
    if (btnExam) btnExam.className = 'btn btn-secondary';
    if (btnRes) btnRes.className = 'btn btn-primary';
    if (paneExam) paneExam.style.display = 'none';
    if (paneRes) paneRes.style.display = 'block';
  } else {
    if (btnExam) btnExam.className = 'btn btn-primary';
    if (btnRes) btnRes.className = 'btn btn-secondary';
    if (paneExam) paneExam.style.display = 'block';
    if (paneRes) paneRes.style.display = 'none';
  }
}

function initRoomLobby() {
  document.getElementById('btn-host-start-exam')?.addEventListener('click', () => {
    wsClient.hostStartExam();
  });

  document.getElementById('btn-sv-tab-exam')?.addEventListener('click', () => switchStudentRoomTab('exam'));
  document.getElementById('btn-sv-tab-result')?.addEventListener('click', () => switchStudentRoomTab('result'));
  document.getElementById('btn-sv-go-result')?.addEventListener('click', () => switchStudentRoomTab('result'));
  document.getElementById('btn-sv-res-refresh')?.addEventListener('click', () => {
    const rid = window.appState.lastMyRoomResult?.room_id || wsClient.currentRoomCode;
    if (rid) window.viewMySubmittedRoomResult(rid);
  });

  document.getElementById('btn-student-begin-exam')?.addEventListener('click', () => {
    const info = window.appState.currentRoomInfo || {};
    const status = info.status || 'waiting';
    if (status === 'waiting') {
      const msg = info.started_at
        ? `⏳ Chưa đến giờ làm bài (Mở lúc ${info.started_at}) hoặc Giảng viên chưa mở phòng!`
        : '⏳ Chưa đến giờ làm bài hoặc Giảng viên chưa mở phòng!';
      window.showToast(msg, 'warning');
      return;
    }
    if (status === 'finished' || status === 'closed') {
      window.showToast('🔴 Kỳ thi đã kết thúc!', 'warning');
      return;
    }
    wsClient.studentBeginExam();
  });

  document.getElementById('btn-host-end-exam')?.addEventListener('click', async () => {
    if (await window.showConfirm('Bạn có chắc chắn muốn KẾT THÚC phòng thi ngay bây giờ? Tất cả bài làm của sinh viên sẽ được tự động thu và chấm điểm theo đề riêng.', { okText: 'Kết thúc', danger: true })) {
      wsClient.hostEndExam();
    }
  });

  document.getElementById('btn-leave-lobby')?.addEventListener('click', () => {
    sessionStorage.removeItem('active_exam_room');
    wsClient.disconnectRoom();
    switchTab('rooms');
  });

  document.getElementById('btn-back-to-rooms')?.addEventListener('click', () => {
    sessionStorage.removeItem('active_exam_room');
    wsClient.disconnectRoom();
    switchTab('rooms');
  });

  document.getElementById('btn-host-edit-room')?.addEventListener('click', () => {
    if (window.appState.lastMonitorData && typeof window.openEditRoomModal === 'function') {
      window.openEditRoomModal(window.appState.lastMonitorData);
    }
  });

  document.getElementById('btn-open-publish-modal')?.addEventListener('click', () => {
    const data = window.appState.lastMonitorData;
    if (!data) return;
    if (data.status !== 'finished') {
      window.showToast('⚠️ Chỉ có thể công bố kết quả sau khi kỳ thi đã kết thúc!', 'warning');
      return;
    }

    const total = data.whitelist_count || (data.participants ? data.participants.length : 0);
    const sub = data.submitted_count ?? 0;

    document.getElementById('pub-modal-room-status').textContent =
      data.status === 'finished' ? '🔴 Đã kết thúc' : (data.status === 'in_progress' ? '🟢 Đang diễn ra' : '🟡 Chưa bắt đầu');
    document.getElementById('pub-modal-sub-count').textContent = `${sub} / ${total} thí sinh đã nộp`;

    const warnBox = document.getElementById('pub-warning-box');
    if (warnBox) warnBox.style.display = (sub < total || data.status !== 'finished') ? 'block' : 'none';

    const optScores = document.getElementById('pub-opt-scores');
    const optDetails = document.getElementById('pub-opt-details');
    if (optScores) {
      optScores.checked = true;
      optScores.disabled = Boolean(data.scores_published);
    }
    if (optDetails) {
      optDetails.checked = Boolean(data.details_published);
      optDetails.disabled = Boolean(data.details_published);
    }

    document.getElementById('modal-publish-results')?.classList.add('active');
  });

  document.getElementById('btn-confirm-publish')?.addEventListener('click', async () => {
    const rid = wsClient.currentRoomCode;
    if (!rid) return;
    const pubScores = document.getElementById('pub-opt-scores')?.checked || false;
    const pubDetails = document.getElementById('pub-opt-details')?.checked || false;
    if (!pubScores && !pubDetails) {
      window.showToast('Vui lòng chọn ít nhất 1 mục để công bố!', 'warning');
      return;
    }

    try {
      await API.publishResults(rid, pubScores, pubDetails);
      document.getElementById('modal-publish-results')?.classList.remove('active');
      window.showToast('Đã công bố kết quả cho thí sinh!', 'success');
      loadHostRoomMonitor(rid);
    } catch (err) {
      window.showToast(err.message, 'error');
    }
  });

  document.getElementById('btn-refresh-monitor')?.addEventListener('click', () => {
    if (wsClient.currentRoomCode) loadHostRoomMonitor(wsClient.currentRoomCode);
  });

  document.getElementById('btn-my-res-back-rooms')?.addEventListener('click', () => {
    wsClient.disconnectRoom();
    switchTab('rooms');
  });

  document.getElementById('btn-host-end-exam-lobby')?.addEventListener('click', async () => {
    const rid = wsClient.currentRoomCode;
    if (!rid) return;
    if (!(await window.showConfirm('Kết thúc kỳ thi ngay bây giờ? Tất cả thí sinh chưa nộp sẽ được tự động thu và chấm bài.', { okText: 'Kết thúc kỳ thi', danger: true }))) return;
    try {
      await API.endExam(rid);
      window.showToast('Đã kết thúc kỳ thi! Bây giờ bạn có thể Công bố kết quả.', 'success');
      renderLobbyWaitingRoom(rid, { ...window.appState.currentRoomInfo, status: 'finished' });
      loadHostRoomMonitor(rid);
    } catch (err) {
      window.showToast(err.message, 'error');
    }
  });

  document.getElementById('btn-host-close-room')?.addEventListener('click', async () => {
    const rid = wsClient.currentRoomCode;
    if (!rid) return;
    if (!(await window.showConfirm('Đóng hẳn phòng thi này? Sau khi đóng, sinh viên sẽ không thể vào phòng này nữa.', { okText: 'Đóng phòng', danger: true }))) return;
    try {
      await API.closeRoom(rid);
      window.showToast('Đã đóng phòng thi!', 'success');
      wsClient.disconnectRoom();
      switchTab('rooms');
    } catch (err) {
      window.showToast(err.message, 'error');
    }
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
      if (window.appState.isCurrentHost) loadHostRoomMonitor(roomCode);
    },

    onExamOpened: (msg) => {
      window.showToast(msg.message || 'Phòng thi đã mở! Sinh viên có thể bấm Bắt đầu làm bài.', 'success');
      renderLobbyWaitingRoom(roomCode, { ...window.appState.currentRoomInfo, status: 'in_progress' });
      if (window.appState.isCurrentHost) loadHostRoomMonitor(roomCode);
    },

    onExamStarted: (msg) => {
      window.showToast('🎲 Đã nhận bộ đề thi random riêng của bạn! Chúc bạn làm bài tốt!', 'success');
      examEngine.initExam({
        mode: 'room',
        questions: msg.questions,
        durationSeconds: msg.duration_seconds,
        roomCode: msg.room_code,
        roomName: msg.room_name,
        initialTabSwitches: msg.tab_switches || 0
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
        initialAnswers: msg.saved_answers || {},
        initialTabSwitches: msg.tab_switches || 0
      });
      if (msg.is_submitted) {
        examEngine.isSubmitted = true;
        examEngine.exitExamFocusMode();
        window.showToast('Bạn đã nộp bài trước đó, đang chờ phòng thi kết thúc.', 'info');
      }
    },

    onPeerSubmitted: (msg) => {
      window.showToast(`🔔 Sinh viên ${msg.username || msg.user_name || ''} đã nộp bài`, 'info');
      if (window.appState.isCurrentHost) loadHostRoomMonitor(roomCode);
    },

    onPersonalResult: (msg) => {
      renderMyExamResultScreen(msg);
    },

    onExamFinished: (msg) => {
      sessionStorage.removeItem('active_exam_room');
      if (typeof examEngine !== 'undefined' && typeof examEngine.exitExamFocusMode === 'function') {
        examEngine.exitExamFocusMode();
      }
      if (window.appState.isCurrentHost) {
        window.showToast('Kỳ thi đã kết thúc! Bạn có thể Công bố kết quả cho thí sinh.', 'info');
        renderLobbyWaitingRoom(roomCode, { ...window.appState.currentRoomInfo, status: 'finished' });
        loadHostRoomMonitor(roomCode);
      } else {
        if (typeof examEngine !== 'undefined') {
          examEngine.isSubmitted = true;
          if (examEngine.timerInterval) {
            clearInterval(examEngine.timerInterval);
            examEngine.timerInterval = null;
          }
        }
        window.showToast('🔴 Kỳ thi đã kết thúc! Hệ thống đã tự động thu bài.', 'info');
        window.viewMySubmittedRoomResult(msg.room_id || msg.room_code || roomCode);
      }
    },

    onError: (errMsg) => {
      sessionStorage.removeItem('active_exam_room');
      if (typeof examEngine !== 'undefined' && typeof examEngine.exitExamFocusMode === 'function') {
        examEngine.exitExamFocusMode();
      }
      window.showToast(errMsg, 'error');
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
    } else if (status === 'closed') {
      statusEl.textContent = '🔒 Phòng đã đóng';
      statusEl.style.color = 'var(--text-muted)';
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
  const btnHostEdit = document.getElementById('btn-host-edit-room');
  const btnHostEnd = document.getElementById('btn-host-end-exam-lobby');
  const btnHostClose = document.getElementById('btn-host-close-room');
  const studentPanel = document.getElementById('student-room-panel');
  const hostPanel = document.getElementById('host-monitor-panel');
  const partWrap = document.getElementById('lobby-participant-wrap');

  if (isHost) {
    if (hostActions) hostActions.style.display = 'flex';
    if (studentPanel) studentPanel.style.display = 'none';
    if (hostPanel) hostPanel.style.display = 'block';
    if (partWrap) partWrap.style.display = 'inline';
    if (btnHostStart) btnHostStart.style.display = (status === 'waiting') ? 'inline-flex' : 'none';
    if (btnHostEdit) btnHostEdit.style.display = (status === 'waiting') ? 'inline-flex' : 'none';
    if (btnHostEnd) btnHostEnd.style.display = (status === 'in_progress') ? 'inline-flex' : 'none';
    if (btnHostClose) btnHostClose.style.display = (status === 'finished') ? 'inline-flex' : 'none';
    loadHostRoomMonitor(roomCode);
  } else {
    if (hostActions) hostActions.style.display = 'none';
    if (hostPanel) hostPanel.style.display = 'none';
    if (studentPanel) studentPanel.style.display = 'block';
    if (partWrap) partWrap.style.display = 'none';

    const curRes = window.appState.lastMyRoomResult;
    const hasSubmitted = curRes && String(curRes.room_id) === String(roomCode);
    const readyBox = document.getElementById('sv-exam-ready-box');
    const subBox = document.getElementById('sv-exam-submitted-box');
    const resEmpty = document.getElementById('sv-result-empty');
    const resContent = document.getElementById('sv-result-content');
    if (readyBox) readyBox.style.display = hasSubmitted ? 'none' : 'block';
    if (subBox) subBox.style.display = hasSubmitted ? 'block' : 'none';
    if (resEmpty) resEmpty.style.display = hasSubmitted ? 'none' : 'block';
    if (resContent) resContent.style.display = hasSubmitted ? 'block' : 'none';
    if (!hasSubmitted) switchStudentRoomTab('exam');
  }

  const countEl = document.getElementById('lobby-participant-count');
  if (countEl) countEl.textContent = `${participants.length} người`;
}

async function loadHostRoomMonitor(roomCode) {
  if (!window.appState.isCurrentHost) return;
  try {
    const data = await API.getRoomMonitor(roomCode);
    renderHostMonitorTable(roomCode, data);
  } catch (err) {
    console.error('[MONITOR]', err);
  }
}

function renderHostMonitorTable(roomCode, data) {
  window.appState.lastMonitorData = data;
  const scoresBadge = document.getElementById('host-pub-scores-badge');
  const detailsBadge = document.getElementById('host-pub-details-badge');
  const progressBadge = document.getElementById('host-progress-badge');
  const btnPubModal = document.getElementById('btn-open-publish-modal');

  const list = data.participants || [];
  const totalWl = data.whitelist_count || list.length;
  const subCnt = data.submitted_count ?? 0;

  if (progressBadge) progressBadge.textContent = `${subCnt}/${totalWl} đã nộp`;
  if (scoresBadge) {
    scoresBadge.textContent = data.scores_published ? '✅ Đã công bố' : '🔒 Chưa công bố';
    scoresBadge.style.color = data.scores_published ? '#10b981' : '#f59e0b';
  }
  if (detailsBadge) {
    detailsBadge.textContent = data.details_published ? '✅ Đã công bố' : '🔒 Chưa công bố';
    detailsBadge.style.color = data.details_published ? '#10b981' : '#f59e0b';
  }
  if (btnPubModal) {
    if (data.status !== 'finished') {
      btnPubModal.textContent = '📢 Công Bố Kết Quả';
      btnPubModal.disabled = false;
      btnPubModal.style.opacity = '0.65';
      btnPubModal.title = 'Chỉ được công bố sau khi kỳ thi đã kết thúc';
    } else if (data.scores_published && data.details_published) {
      btnPubModal.textContent = '✅ Đã Công Bố Toàn Bộ';
      btnPubModal.disabled = true;
      btnPubModal.style.opacity = '1';
    } else if (data.scores_published) {
      btnPubModal.textContent = '📄 Công Bố Thêm Bài Thi';
      btnPubModal.disabled = false;
      btnPubModal.style.opacity = '1';
    } else {
      btnPubModal.textContent = '📢 Công Bố Kết Quả';
      btnPubModal.disabled = false;
      btnPubModal.style.opacity = '1';
    }
  }

  const tbody = document.getElementById('host-monitor-tbody');
  if (!tbody) return;

  const countEl = document.getElementById('lobby-participant-count');
  if (countEl) countEl.textContent = `${list.length} thí sinh`;

  if (list.length === 0) {
    tbody.innerHTML = `<tr><td colspan="8" style="text-align:center; padding:1.5rem; color:var(--text-muted);">Chưa có thí sinh nào trong Whitelist.</td></tr>`;
    return;
  }

  tbody.innerHTML = list.map((p) => {
    let stText = '🟡 Đang chờ';
    if (p.exam_status === 'not_joined') stText = '⚪ Chưa vào phòng';
    else if (p.exam_status === 'submitted') stText = '✅ Đã nộp bài';
    else if (p.exam_status === 'in_progress') stText = '✏️ Đang làm bài';

    const durText = p.is_submitted ? `${Math.floor(p.duration_seconds / 60)}p ${p.duration_seconds % 60}s` : '--';
    const scoreText = p.is_submitted
      ? `<strong style="color:#10b981;">${Number(p.score).toFixed(1)}</strong> (${p.correct_count}/${p.total_questions})`
      : '--';

    return `
      <tr style="border-bottom: 1px solid var(--card-border);">
        <td style="padding: 0.7rem 0.9rem;">
          <div style="font-weight: 600; color: var(--text-primary);">${escapeHtml(p.full_name || p.username)}</div>
          <div style="font-size: 0.76rem; color: var(--text-muted);">@${escapeHtml(p.username)}</div>
        </td>
        <td style="padding: 0.7rem 0.9rem; font-size: 0.82rem;">
          <div>${escapeHtml(p.student_code || '--')}</div>
          <div style="color: var(--text-muted);">${escapeHtml(p.class_name || '--')}</div>
        </td>
        <td style="padding: 0.7rem 0.9rem;">${p.online ? '🟢 Online' : '⚪ Offline'}</td>
        <td style="padding: 0.7rem 0.9rem;">${stText}</td>
        <td style="padding: 0.7rem 0.9rem;">${durText}</td>
        <td style="padding: 0.7rem 0.9rem; color: ${p.tab_switches > 0 ? '#ef4444' : 'inherit'}; font-weight: ${p.tab_switches > 0 ? '700' : '400'};">${p.tab_switches || 0} lần</td>
        <td style="padding: 0.7rem 0.9rem;">${scoreText}</td>
        <td style="padding: 0.7rem 0.9rem;">
          ${p.is_submitted
            ? `<button type="button" class="btn btn-sm btn-secondary" onclick="viewStudentExamDetail(${roomCode}, ${p.user_id}, '${escapeHtml(p.full_name || p.username)}')">🔍 Xem bài</button>`
            : '<span style="color:var(--text-muted); font-size:0.8rem;">--</span>'
          }
        </td>
      </tr>
    `;
  }).join('');
}

window.viewStudentExamDetail = async function(roomId, userId, studentName) {
  try {
    const res = await API.getMyRoomResult(roomId, userId);
    if (res && Array.isArray(res.details)) {
      showExamDetailsModal(`Bài làm của ${studentName} — Điểm: ${Number(res.score || 0).toFixed(1)}`, res.details);
    }
  } catch (err) {
    window.showToast(err.message, 'error');
  }
};

function formatDurationShort(totalSeconds) {
  const sec = Math.max(0, Number(totalSeconds) || 0);
  const m = Math.floor(sec / 60);
  const s = sec % 60;
  return m > 0 ? `${m}p ${s}s` : `${s}s`;
}

function renderRoomStatsSummary(roomInfo, stats, leaderboard) {
  const statusMap = {
    waiting: 'Đang chờ',
    active: 'Đang diễn ra',
    finished: 'Đã kết thúc',
    closed: 'Đã đóng'
  };

  const nameEl = document.getElementById('res-room-name');
  const durEl = document.getElementById('res-room-duration');
  const qEl = document.getElementById('res-room-questions');
  const stEl = document.getElementById('res-room-status');

  if (nameEl) nameEl.textContent = roomInfo?.room_name || '--';
  if (durEl) durEl.textContent = roomInfo?.duration_minutes ? `${roomInfo.duration_minutes} phút` : '--';
  if (qEl) qEl.textContent = roomInfo?.question_count != null ? `${roomInfo.question_count} câu` : '--';
  if (stEl) stEl.textContent = statusMap[roomInfo?.status] || roomInfo?.status || '--';

  const submittedCount = stats?.submitted_count ?? leaderboard.length;
  const totalWhitelist = stats?.total_whitelist ?? submittedCount;
  const avgScore = Number(stats?.avg_score ?? 0);
  const maxScore = Number(stats?.max_score ?? 0);
  const minScore = Number(stats?.min_score ?? 0);
  const passCount = stats?.pass_count ?? leaderboard.filter((i) => Number(i.score) >= 5).length;
  const passRate = submittedCount > 0 ? Math.round((passCount / submittedCount) * 100) : 0;

  const ratioEl = document.getElementById('stat-submitted-ratio');
  const avgEl = document.getElementById('stat-avg-score');
  const minmaxEl = document.getElementById('stat-minmax-score');
  const passEl = document.getElementById('stat-pass-rate');

  if (ratioEl) ratioEl.textContent = `${submittedCount} / ${totalWhitelist}`;
  if (avgEl) avgEl.textContent = avgScore.toFixed(1);
  if (minmaxEl) minmaxEl.textContent = `${maxScore.toFixed(1)} / ${minScore.toFixed(1)}`;
  if (passEl) passEl.textContent = `${passRate}% (${passCount}/${submittedCount})`;

  const distContainer = document.getElementById('res-dist-bars');
  if (distContainer) {
    const dist = stats?.distribution || { excellent: 0, good: 0, average: 0, weak: 0 };
    const buckets = [
      { label: 'Xuất sắc (8.5 – 10)', count: dist.excellent || 0, color: '#10b981' },
      { label: 'Khá (7.0 – 8.4)', count: dist.good || 0, color: '#3b82f6' },
      { label: 'Trung bình (5.0 – 6.9)', count: dist.average || 0, color: '#f59e0b' },
      { label: 'Dưới TB (< 5.0)', count: dist.weak || 0, color: '#ef4444' }
    ];

    distContainer.innerHTML = buckets.map((b) => {
      const pct = submittedCount > 0 ? Math.round((b.count / submittedCount) * 100) : 0;
      return `
        <div>
          <div style="display:flex; justify-content:space-between; font-size:0.83rem; margin-bottom:0.35rem; color:var(--text-primary);">
            <span>${b.label}</span>
            <strong>${b.count} (${pct}%)</strong>
          </div>
          <div style="height:8px; border-radius:999px; background:rgba(148,163,184,0.2); overflow:hidden;">
            <div style="width:${pct}%; height:100%; background:${b.color}; border-radius:999px; transition:width 0.3s ease;"></div>
          </div>
        </div>
      `;
    }).join('');
  }
}

function renderExamFinishedScreen(roomCode, leaderboard, personalResult = null, roomPayload = null) {
  document.querySelectorAll('.tab-pane').forEach(el => el.classList.remove('active'));
  const resView = document.getElementById('view-room-results');
  if (resView) resView.classList.add('active');

  document.getElementById('res-room-code').textContent = roomCode;
  renderRoomStatsSummary(roomPayload?.room || null, roomPayload?.stats || null, leaderboard);

  renderPodiumUser('podium-top1', leaderboard[0] || null);
  renderPodiumUser('podium-top2', leaderboard[1] || null);
  renderPodiumUser('podium-top3', leaderboard[2] || null);

  const isStaff = window.appState.role === 'teacher' || window.appState.role === 'admin';
  const thActions = document.getElementById('th-leaderboard-actions');
  if (thActions) thActions.style.display = isStaff ? '' : 'none';

  const tableBody = document.getElementById('leaderboard-table-body');
  if (tableBody) {
    if (leaderboard.length === 0) {
      tableBody.innerHTML = `<tr><td colspan="${isStaff ? 7 : 6}" style="text-align:center; padding:2rem; color:var(--text-muted);">Chưa có sinh viên nào nộp bài trong phòng thi này.</td></tr>`;
    } else {
      tableBody.innerHTML = leaderboard.map(item => {
        let rankBadge = `<span class="rank-badge">${item.rank}</span>`;
        if (item.rank === 1) rankBadge = `<span class="rank-badge rank-1">🥇</span>`;
        else if (item.rank === 2) rankBadge = `<span class="rank-badge rank-2">🥈</span>`;
        else if (item.rank === 3) rankBadge = `<span class="rank-badge rank-3">🥉</span>`;

        const username = item.username || item.user_name || '';
        const displayName = item.full_name || username || 'Thí sinh';
        const isMe = username && username === window.appState.userName;
        const durationSec = item.duration_seconds ?? item.time_taken_seconds ?? 0;
        const submitted = item.is_submitted === 1 || item.is_submitted === true;
        const scoreVal = Number(item.score || 0);
        const scoreColor = scoreVal >= 8 ? '#10b981' : (scoreVal >= 5 ? '#f59e0b' : '#ef4444');

        const actionTd = isStaff
          ? `<td>${item.user_id
              ? `<button type="button" class="btn btn-sm btn-secondary" onclick="viewStudentExamDetail(${roomCode}, ${item.user_id}, '${escapeHtml(displayName).replace(/'/g, "\\'")}')">👁️ Chi tiết</button>`
              : '<span style="color:var(--text-muted); font-size:0.8rem;">--</span>'
            }</td>`
          : '';

        return `
          <tr style="${isMe ? 'background: rgba(99,102,241,0.12);' : ''}">
            <td>${rankBadge}</td>
            <td>
              <div style="font-weight:700; color:${isMe ? 'var(--primary)' : 'var(--text-primary)'};">
                ${escapeHtml(displayName)} ${isMe ? '(Bạn)' : ''}
              </div>
              <div style="font-size:0.78rem; color:var(--text-muted);">
                @${escapeHtml(username)}${item.student_code ? ` • ${escapeHtml(item.student_code)}` : ''}
              </div>
            </td>
            <td><strong style="color:${scoreColor}; font-size:1.05rem;">${scoreVal.toFixed(1)}</strong></td>
            <td>
              <span style="color:#10b981; font-weight:600;">${item.correct_count || 0}</span> /
              <span style="color:#ef4444;">${item.wrong_count || 0}</span> /
              <span style="color:var(--text-muted);">${item.unanswered_count || 0}</span>
              <span style="font-size:0.78rem; color:var(--text-muted);">(${item.total_questions || 0} câu)</span>
            </td>
            <td>${formatDurationShort(durationSec)}</td>
            <td>
              <span style="color:${submitted ? '#10b981' : '#f87171'}; font-weight:600;">
                ${submitted ? 'Đã nộp bài' : 'Chưa nộp'}
              </span>
            </td>
            ${actionTd}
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
  const name = userData.full_name || userData.username || userData.user_name || 'Thí sinh';
  const durationSec = userData.duration_seconds ?? userData.time_taken_seconds ?? 0;
  container.innerHTML = `
    <div style="font-weight:700; color:var(--text-primary); font-size:0.95rem;">${escapeHtml(name)}</div>
    <div style="font-size:0.82rem; color:#10b981; font-weight:700;">${Number(userData.score || 0).toFixed(1)} điểm</div>
    <div style="font-size:0.75rem; color:var(--text-muted);">${userData.correct_count || 0}/${userData.total_questions || 0} câu • ${formatDurationShort(durationSec)}</div>
  `;
}

window.viewFinishedRoomResults = async function(roomCode) {
  try {
    const res = await API.getRoomResults(roomCode);
    renderExamFinishedScreen(roomCode, res.leaderboard || res.results || [], null, res);
  } catch (err) {
    window.showToast(err.message, 'error');
  }
};

function renderMyExamResultScreen(res) {
  window.appState.lastMyRoomResult = res;

  document.querySelectorAll('.tab-pane').forEach(el => el.classList.remove('active'));
  const lobbyView = document.getElementById('view-room-lobby');
  if (lobbyView) lobbyView.classList.add('active');

  const lobbyPatch = {
    room_id: res.room_id,
    room_name: res.room_name,
    is_host: false
  };
  if (res.status) lobbyPatch.status = res.status;
  if (res.host_name) lobbyPatch.host_name = res.host_name;
  if (res.duration_minutes) lobbyPatch.duration_minutes = res.duration_minutes;
  if (res.total_questions) lobbyPatch.total_questions = res.total_questions;
  if (res.started_at !== undefined) lobbyPatch.started_at = res.started_at;
  if (res.ended_at !== undefined) lobbyPatch.ended_at = res.ended_at;

  renderLobbyWaitingRoom(res.room_id, lobbyPatch);
  switchStudentRoomTab('result');

  document.getElementById('sv-res-total-q').textContent = `${res.total_questions || 0} câu`;
  document.getElementById('sv-res-answered').textContent = `${res.answered_count ?? 0} câu`;
  document.getElementById('sv-res-unanswered').textContent = `${res.unanswered_count ?? 0} câu`;
  const dur = Number(res.duration_seconds || 0);
  document.getElementById('sv-res-duration').textContent = `${Math.floor(dur / 60)}p ${dur % 60}s`;

  const scoreCard = document.getElementById('sv-res-score-card');
  const scoreLocked = document.getElementById('sv-res-score-locked');
  const scoreUnlocked = document.getElementById('sv-res-score-unlocked');
  const scoreValEl = document.getElementById('sv-res-score-val');

  if (res.scores_published) {
    const scoreNum = Number(res.score || 0);
    let scoreColor = '#ef4444';
    let scoreBg = 'rgba(239, 68, 68, 0.08)';
    let scoreBorder = 'rgba(239, 68, 68, 0.35)';
    if (scoreNum >= 8.0) {
      scoreColor = '#10b981';
      scoreBg = 'rgba(16, 185, 129, 0.08)';
      scoreBorder = 'rgba(16, 185, 129, 0.35)';
    } else if (scoreNum >= 5.0) {
      scoreColor = '#f59e0b';
      scoreBg = 'rgba(245, 158, 11, 0.08)';
      scoreBorder = 'rgba(245, 158, 11, 0.35)';
    }

    if (scoreLocked) scoreLocked.style.display = 'none';
    if (scoreUnlocked) scoreUnlocked.style.display = 'block';
    if (scoreValEl) {
      scoreValEl.textContent = scoreNum.toFixed(1);
      scoreValEl.style.color = scoreColor;
    }
    if (scoreCard) {
      scoreCard.style.background = scoreBg;
      scoreCard.style.borderColor = scoreBorder;
    }
    document.getElementById('sv-res-score-breakdown').innerHTML =
      `<span style="color:#10b981; font-weight:600;">Đúng: ${res.correct_count || 0}</span> • <span style="color:#ef4444; font-weight:600;">Sai: ${res.wrong_count || 0}</span>`;
  } else {
    if (scoreLocked) scoreLocked.style.display = 'block';
    if (scoreUnlocked) scoreUnlocked.style.display = 'none';
    if (scoreCard) {
      scoreCard.style.background = 'var(--bg-tertiary)';
      scoreCard.style.borderColor = 'var(--card-border)';
    }
  }

  const detLocked = document.getElementById('sv-res-details-locked');
  const detBtn = document.getElementById('btn-sv-res-view-details');
  if (res.details_published && Array.isArray(res.details)) {
    if (detLocked) detLocked.style.display = 'none';
    if (detBtn) {
      detBtn.style.display = 'inline-flex';
      detBtn.onclick = () => showExamDetailsModal(`Chi tiết bài làm - ${res.room_name || ''}`, res.details);
    }
  } else {
    if (detLocked) detLocked.style.display = 'block';
    if (detBtn) detBtn.style.display = 'none';
  }
}

window.viewMySubmittedRoomResult = async function(roomId) {
  try {
    const res = await API.getMyRoomResult(roomId);
    renderMyExamResultScreen(res);
  } catch (err) {
    window.showToast(err.message, 'error');
  }
};

window.onRoomPublishedEvent = async function(type, msg) {
  const cur = window.appState.lastMyRoomResult;
  const lobbyView = document.getElementById('view-room-lobby');
  if (lobbyView && lobbyView.classList.contains('active') && cur && Number(cur.room_id) === Number(msg.room_id)) {
    window.showToast(
      type === 'scores' ? '📢 Giảng viên vừa công bố điểm thi!' : '📄 Giảng viên vừa công bố chi tiết bài làm!',
      'success'
    );
    await window.viewMySubmittedRoomResult(msg.room_id);
  }
};
