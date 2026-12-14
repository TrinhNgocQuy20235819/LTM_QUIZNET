/**
 * history.js - Lịch sử làm bài, Xem chi tiết bài làm & Thống kê kết quả (Sinh viên & Giảng viên)
 */

function initHistoryTab() {
  document.getElementById('teacher-student-select')?.addEventListener('change', () => {
    loadHistoryAndAnalytics();
  });
}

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

      const sel = document.getElementById('teacher-student-select');
      const students = data.students_summary || [];
      if (sel) {
        const currentVal = selectedStudent;
        sel.innerHTML = '<option value="all">👥 Tất cả sinh viên đã tham gia thi</option>' +
          students.map(s => `<option value="${escapeHtml(s.user_name)}" ${s.user_name === currentVal ? 'selected' : ''}>🎓 ${escapeHtml(s.full_name)} (${escapeHtml(s.user_name)} - ${s.total_exams} bài)</option>`).join('');
      }

      document.getElementById('kpi-total-exams').textContent = data.total_exams || 0;
      document.getElementById('kpi-avg-score').textContent = Number(data.avg_score || 0).toFixed(1);
      document.getElementById('kpi-highest-score').textContent = Number(data.highest_score || 0).toFixed(1);
      document.getElementById('kpi-accuracy-pct').textContent = `${data.overall_accuracy || 0}%`;

      analyticsCharts.renderCharts(data);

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

      renderHistoryTableRows(data.submissions || []);
    } catch (err) {
      window.showToast(err.message, 'error');
    }
  } else {
    if (filterWrap) filterWrap.style.display = 'none';
    if (summaryCard) summaryCard.style.display = 'none';
    if (titleEl) titleEl.innerHTML = '<span>📊</span> Thống Kê &amp; Lịch Sử Làm Bài Cá Nhân';
    if (descEl) descEl.textContent = 'Báo cáo trực quan bằng đồ thị về kết quả học tập và các bài thi bạn đã thực hiện';
    if (tableTitle) tableTitle.textContent = '📑 Lịch Sử Các Bài Thi Của Bạn';

    const userName = window.appState.userName;
    const analytics = await API.getUserAnalytics(userName);
    if (analytics) {
      document.getElementById('kpi-total-exams').textContent = analytics.total_exams || 0;
      document.getElementById('kpi-avg-score').textContent = Number(analytics.avg_score || 0).toFixed(1);
      document.getElementById('kpi-highest-score').textContent = Number(analytics.highest_score || 0).toFixed(1);
      document.getElementById('kpi-accuracy-pct').textContent = `${analytics.overall_accuracy || 0}%`;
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
    window.showToast(err.message, 'error');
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
      const userAns = (q.user_answer || '').toUpperCase();
      const correctAns = (q.correct_answer || '').toUpperCase();
      const isUnanswered = !userAns;

      let statusBadge = `<span class="status-pill" style="background:rgba(239,68,68,0.12); color:#ef4444; border:1px solid rgba(239,68,68,0.3);">❌ Trả lời sai</span>`;
      if (isCorrect) {
        statusBadge = `<span class="status-pill" style="background:rgba(16,185,129,0.14); color:#10b981; border:1px solid rgba(16,185,129,0.35);">✅ Trả lời đúng</span>`;
      } else if (isUnanswered) {
        statusBadge = `<span class="status-pill" style="background:rgba(100,116,139,0.15); color:var(--text-muted); border:1px solid var(--card-border);">⚪ Chưa trả lời</span>`;
      }

      const optsHtml = [
        { key: 'A', text: q.option_a },
        { key: 'B', text: q.option_b },
        { key: 'C', text: q.option_c },
        { key: 'D', text: q.option_d }
      ].map((opt) => {
        const isRightOpt = (correctAns === opt.key);
        const isPickedWrong = (userAns === opt.key && !isRightOpt);

        let bg = 'var(--bg-secondary)';
        let border = 'var(--card-border)';
        let tag = '';
        if (isRightOpt) {
          bg = 'rgba(16, 185, 129, 0.14)';
          border = '#10b981';
          tag = userAns === opt.key
            ? '<span style="color:#10b981; font-weight:700; font-size:0.78rem;">✅ Bạn chọn (Đúng)</span>'
            : '<span style="color:#10b981; font-weight:700; font-size:0.78rem;">✅ Đáp án đúng</span>';
        } else if (isPickedWrong) {
          bg = 'rgba(239, 68, 68, 0.12)';
          border = '#ef4444';
          tag = '<span style="color:#ef4444; font-weight:700; font-size:0.78rem;">❌ Bạn đã chọn</span>';
        }

        return `
          <div style="display:flex; justify-content:space-between; align-items:center; gap:0.5rem; padding:0.6rem 0.85rem; border-radius:var(--radius-sm); background:${bg}; border:1px solid ${border}; color:var(--text-primary);">
            <span><strong>${opt.key}.</strong> ${escapeHtml(opt.text)}</span>
            ${tag}
          </div>
        `;
      }).join('');

      const accentColor = isCorrect ? '#10b981' : (isUnanswered ? '#94a3b8' : '#ef4444');

      return `
        <div style="background:var(--bg-tertiary); border:1px solid var(--card-border); border-left:4px solid ${accentColor}; border-radius:var(--radius-md); padding:1.2rem; margin-bottom:1rem;">
          <div style="display:flex; justify-content:space-between; align-items:center; margin-bottom:0.7rem; flex-wrap:wrap; gap:0.5rem;">
            <div style="display:flex; align-items:center; gap:0.5rem;">
              <span class="question-badge-num">Câu ${idx + 1}</span>
              ${statusBadge}
            </div>
            <span style="font-size:0.82rem; color:var(--text-muted);">${escapeHtml(q.category || '')}</span>
          </div>

          <div style="font-weight:700; font-size:0.98rem; color:var(--text-primary); margin-bottom:0.9rem; line-height:1.45;">
            ${escapeHtml(q.content)}
          </div>

          <div style="display:grid; grid-template-columns:1fr 1fr; gap:0.55rem; margin-bottom:0.85rem; font-size:0.88rem;">
            ${optsHtml}
          </div>

          ${q.explanation ? `
            <div style="background:rgba(99,102,241,0.08); border-left:3px solid var(--primary); padding:0.6rem 0.85rem; font-size:0.84rem; color:var(--text-primary); border-radius:0 var(--radius-sm) var(--radius-sm) 0;">
              💡 <strong>Lời giải:</strong> ${escapeHtml(q.explanation)}
            </div>
          ` : ''}
        </div>
      `;
    }).join('');
  }

  modal.classList.add('active');
}
