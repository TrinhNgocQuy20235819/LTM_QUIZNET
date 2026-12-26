/**
 * exam.js - Bộ điều khiển Giao diện Làm bài thi trắc nghiệm (Exam Runner Engine)
 * Phục vụ cả Chế độ Thi Phòng (Multiplayer Room) và Chế độ Luyện Tập (Practice Mode)
 * Cho phép đổi đáp án tự do khi còn thời gian, nộp bài sớm, đồng hồ đếm ngược, bảng điều hướng câu hỏi
 */

class ExamEngine {
  constructor() {
    this.mode = 'practice'; // 'room' hoặc 'practice'
    this.roomCode = null;
    this.roomName = '';
    this.questions = [];
    this.currentIndex = 0;
    this.answers = {}; // { "q_id": "A" }
    this.flagged = new Set();
    this.remainingSeconds = 0;
    this.totalDurationSeconds = 0;
    this.timerInterval = null;
    this.isSubmitted = false;
    this.startTime = null;
    this.tabSwitches = 0;
    this.maxTabSwitches = 3;
    this.lastViolationAt = 0;
    this._bindFullscreenOverlayButtons();
  }

  _bindFullscreenOverlayButtons() {
    if (this._overlayBound) return;
    this._overlayBound = true;
    document.getElementById('btn-reenter-fullscreen')?.addEventListener('click', async () => {
      try {
        if (!document.fullscreenElement && document.documentElement.requestFullscreen) {
          await document.documentElement.requestFullscreen();
        }
      } catch (_) {}
      const overlay = document.getElementById('exam-fullscreen-lock-overlay');
      if (overlay) overlay.style.display = 'none';
    });
    document.getElementById('btn-overlay-submit-exam')?.addEventListener('click', () => {
      this.submitExam(true);
    });
  }

  updateTabWarningDisplay() {
    const badge = document.getElementById('exam-tab-warning-badge');
    const cntEl = document.getElementById('exam-tab-count');
    if (badge) badge.style.display = (this.mode === 'room') ? 'inline-flex' : 'none';
    if (cntEl) cntEl.textContent = String(this.tabSwitches);
    if (badge) {
      if (this.tabSwitches >= this.maxTabSwitches) badge.classList.add('danger');
      else badge.classList.remove('danger');
    }
  }

  syncTabSwitches(count) {
    this.tabSwitches = Math.max(0, Number(count || 0));
    this.updateTabWarningDisplay();
  }

  async enterExamFocusMode() {
    if (this.mode !== 'room') return;
    document.body.classList.add('exam-mode-active');
    this.updateTabWarningDisplay();

    const overlay = document.getElementById('exam-fullscreen-lock-overlay');
    if (document.documentElement.requestFullscreen) {
      try {
        if (!document.fullscreenElement) {
          await document.documentElement.requestFullscreen();
        }
        if (overlay) overlay.style.display = 'none';
      } catch (_) {
        // Khi F5 reload chưa có thao tác click mới -> hiện overlay yêu cầu bấm để vào Fullscreen
        if (overlay && !this.isSubmitted) overlay.style.display = 'flex';
      }
    }
  }

  exitExamFocusMode() {
    document.body.classList.remove('exam-mode-active');
    const overlay = document.getElementById('exam-fullscreen-lock-overlay');
    if (overlay) overlay.style.display = 'none';
    const badge = document.getElementById('exam-tab-warning-badge');
    if (badge) badge.style.display = 'none';
    if (document.fullscreenElement && document.exitFullscreen) {
      document.exitFullscreen().catch(() => {});
    }
  }

  // Lưu phòng đang thi vào sessionStorage để giữ trạng thái khi F5
  saveActiveRoomState() {
    if (this.mode !== 'room' || !this.roomCode) return;
    try {
      sessionStorage.setItem('active_exam_room', JSON.stringify({
        roomCode: String(this.roomCode),
        roomName: this.roomName || '',
        endTime: Date.now() + Math.max(0, this.remainingSeconds) * 1000
      }));
    } catch (_) {}
  }

  stopTimer() {
    if (this.timerInterval) {
      clearInterval(this.timerInterval);
      this.timerInterval = null;
    }
  }

  // Khởi động phiên làm bài mới
  initExam({ mode, questions, durationSeconds, roomCode = null, roomName = '', initialAnswers = {}, initialTabSwitches = 0 }) {
    this.mode = mode;
    this.questions = questions || [];
    this.totalDurationSeconds = durationSeconds;
    this.remainingSeconds = durationSeconds;
    this.roomCode = roomCode;
    this.roomName = roomName;
    this.currentIndex = 0;
    this.answers = { ...initialAnswers };
    this.flagged.clear();
    this.isSubmitted = false;
    this.startTime = Date.now();
    this.tabSwitches = Number(initialTabSwitches || 0);

    if (this.timerInterval) {
      clearInterval(this.timerInterval);
    }

    // Hiển thị giao diện làm bài
    document.querySelectorAll('.tab-pane').forEach(el => el.classList.remove('active'));
    const examView = document.getElementById('view-exam');
    if (examView) examView.classList.add('active');

    // Cập nhật thông tin phòng/tiêu đề
    const titleEl = document.getElementById('exam-title-display');
    if (titleEl) {
      titleEl.textContent = mode === 'room' ? `Phòng thi: ${roomName} (${roomCode})` : 'Bài Thi Luyện Tập';
    }

    // Nút dành riêng cho chủ phòng
    const hostEndBtn = document.getElementById('btn-host-end-exam');
    if (hostEndBtn) {
      const isHost = (mode === 'room' && window.appState && window.appState.isCurrentHost);
      hostEndBtn.style.display = isHost ? 'inline-flex' : 'none';
    }

    this.renderPalette();
    this.renderQuestion(0);
    this.startTimer();
    this.updateProgress();
    if (mode === 'room' && roomCode) {
      this.saveActiveRoomState();
      this.enterExamFocusMode();
    } else {
      this.exitExamFocusMode();
    }
  }

  // Khởi động đồng hồ đếm ngược
  startTimer() {
    this.updateTimerDisplay();
    this.timerInterval = setInterval(() => {
      this.remainingSeconds--;
      this.updateTimerDisplay();

      if (this.remainingSeconds <= 0) {
        clearInterval(this.timerInterval);
        this.timerInterval = null;
        console.log('[EXAM] Hết giờ làm bài! Tự động nộp bài...');
        if (window.showToast) window.showToast('Hết giờ làm bài! Hệ thống đang tự động thu bài...', 'info');
        this.submitExam(false); // Nộp tự động khi hết giờ
      }
    }, 1000);
  }

  // Cập nhật hiển thị thời gian phút:giây
  updateTimerDisplay() {
    const timerBox = document.getElementById('exam-timer-box');
    const timerText = document.getElementById('exam-timer-text');
    if (!timerText) return;

    const mins = Math.floor(Math.max(0, this.remainingSeconds) / 60);
    const secs = Math.max(0, this.remainingSeconds) % 60;
    timerText.textContent = `${mins.toString().padStart(2, '0')}:${secs.toString().padStart(2, '0')}`;

    if (timerBox) {
      if (this.remainingSeconds <= 60 && this.remainingSeconds > 0) {
        timerBox.classList.add('timer-warning');
      } else {
        timerBox.classList.remove('timer-warning');
      }
    }
  }

  // Hiển thị câu hỏi tại chỉ số index
  renderQuestion(index) {
    if (index < 0 || index >= this.questions.length) return;
    this.currentIndex = index;

    const q = this.questions[index];
    const qIdStr = String(q.id);

    // Cập nhật số thứ tự & huy hiệu độ khó
    const badgeNum = document.getElementById('exam-q-number');
    if (badgeNum) badgeNum.textContent = `Câu ${index + 1} / ${this.questions.length}`;

    const diffBadge = document.getElementById('exam-q-difficulty');
    if (diffBadge) {
      const diffText = q.difficulty === 'easy' ? 'Dễ' : (q.difficulty === 'hard' ? 'Khó' : 'Trung bình');
      diffBadge.className = `diff-badge diff-${q.difficulty || 'medium'}`;
      diffBadge.textContent = diffText;
    }

    const catBadge = document.getElementById('exam-q-category');
    if (catBadge) {
      catBadge.textContent = q.category || 'Mạng máy tính';
    }

    // Nội dung câu hỏi
    const contentEl = document.getElementById('exam-q-content');
    if (contentEl) contentEl.textContent = q.content;

    // Nút Flag
    const flagBtn = document.getElementById('btn-flag-question');
    if (flagBtn) {
      const isFlagged = this.flagged.has(qIdStr);
      flagBtn.innerHTML = isFlagged ? '⭐ Bỏ đánh dấu' : '🚩 Đánh dấu xem lại';
      flagBtn.className = isFlagged ? 'btn btn-sm btn-secondary text-warning' : 'btn btn-sm btn-secondary';
    }

    // Danh sách 4 lựa chọn A, B, C, D
    const optionsContainer = document.getElementById('exam-options-container');
    if (optionsContainer) {
      optionsContainer.innerHTML = '';
      const options = [
        { letter: 'A', text: q.option_a },
        { letter: 'B', text: q.option_b },
        { letter: 'C', text: q.option_c },
        { letter: 'D', text: q.option_d }
      ];

      const currentSelected = this.answers[qIdStr] || '';

      options.forEach(opt => {
        const item = document.createElement('div');
        item.className = `option-item ${currentSelected === opt.letter ? 'selected' : ''}`;
        item.innerHTML = `
          <div class="option-letter-circle">${opt.letter}</div>
          <div class="option-label-text">${opt.text}</div>
        `;

        item.addEventListener('click', () => {
          if (this.isSubmitted) return;
          this.selectAnswer(qIdStr, opt.letter);
        });

        optionsContainer.appendChild(item);
      });
    }

    // Nút Trước / Sau
    const prevBtn = document.getElementById('btn-prev-question');
    const nextBtn = document.getElementById('btn-next-question');
    if (prevBtn) prevBtn.disabled = (index === 0);
    if (nextBtn) nextBtn.disabled = (index === this.questions.length - 1);

    this.updatePaletteCurrent();
  }

  // Thí sinh chọn hoặc thay đổi một đáp án
  selectAnswer(questionIdStr, optionLetter) {
    this.answers[questionIdStr] = optionLetter;

    // Cập nhật giao diện lựa chọn
    const options = document.querySelectorAll('#exam-options-container .option-item');
    options.forEach(item => {
      const letter = item.querySelector('.option-letter-circle').textContent.trim();
      if (letter === optionLetter) {
        item.classList.add('selected');
      } else {
        item.classList.remove('selected');
      }
    });

    // Cập nhật nút số câu trong bảng palette
    const pBtn = document.getElementById(`palette-btn-${this.currentIndex}`);
    if (pBtn) {
      pBtn.classList.add('answered');
    }

    this.updateProgress();

    // Nếu ở chế độ phòng thi mạng, gửi gói tin WebSocket tới Server để lưu trữ thời gian thực
    if (this.mode === 'room' && window.wsClient) {
      window.wsClient.updateAnswer(questionIdStr, optionLetter);
    } else if (this.mode === 'practice' && this.roomCode && typeof WSBridge !== 'undefined') {
      WSBridge.request('UPDATE_ANSWER', {
        room_id: Number(this.roomCode),
        question_id: Number(questionIdStr),
        answer: optionLetter
      }, ['ANSWER_ACK']).catch(() => {});
    }
  }

  // Bật/tắt cờ đánh dấu câu hỏi cần xem lại
  toggleFlagCurrent() {
    if (!this.questions[this.currentIndex]) return;
    const qIdStr = String(this.questions[this.currentIndex].id);
    if (this.flagged.has(qIdStr)) {
      this.flagged.delete(qIdStr);
    } else {
      this.flagged.add(qIdStr);
    }
    this.renderQuestion(this.currentIndex);
    this.renderPalette();
  }

  // Xây dựng bảng điều hướng câu hỏi (Question Matrix / Palette)
  renderPalette() {
    const paletteGrid = document.getElementById('exam-palette-grid');
    if (!paletteGrid) return;
    paletteGrid.innerHTML = '';

    this.questions.forEach((q, idx) => {
      const btn = document.createElement('button');
      btn.id = `palette-btn-${idx}`;
      btn.className = 'palette-btn';
      btn.textContent = idx + 1;

      const qIdStr = String(q.id);
      if (this.answers[qIdStr]) btn.classList.add('answered');
      if (this.flagged.has(qIdStr)) btn.classList.add('flagged');
      if (idx === this.currentIndex) btn.classList.add('current');

      btn.addEventListener('click', () => {
        this.renderQuestion(idx);
      });

      paletteGrid.appendChild(btn);
    });
  }

  // Đổi trạng thái ô đang xem trên bảng Palette
  updatePaletteCurrent() {
    document.querySelectorAll('.palette-btn').forEach((btn, idx) => {
      if (idx === this.currentIndex) {
        btn.classList.add('current');
      } else {
        btn.classList.remove('current');
      }
    });
  }

  // Cập nhật thanh tiến độ làm bài
  updateProgress() {
    const answeredCount = Object.keys(this.answers).length;
    const total = this.questions.length;
    const pct = total > 0 ? (answeredCount / total) * 100 : 0;

    const fillEl = document.getElementById('exam-progress-fill');
    const textEl = document.getElementById('exam-progress-text');
    if (fillEl) fillEl.style.width = `${pct}%`;
    if (textEl) textEl.textContent = `Đã làm ${answeredCount}/${total} câu`;
  }

  // Chuyển sang câu hỏi kế tiếp
  nextQuestion() {
    if (this.currentIndex < this.questions.length - 1) {
      this.renderQuestion(this.currentIndex + 1);
    }
  }

  // Chuyển về câu hỏi trước
  prevQuestion() {
    if (this.currentIndex > 0) {
      this.renderQuestion(this.currentIndex - 1);
    }
  }

  // Nộp bài thi (Người dùng chủ động nộp sớm hoặc hết giờ)
  async submitExam(isManual = true) {
    if (this.isSubmitted) return;

    const answeredCount = Object.keys(this.answers).length;
    const total = this.questions.length;

    if (isManual) {
      const unAns = total - answeredCount;
      let confirmMsg = `Bạn có chắc chắn muốn nộp bài sớm không?\n- Đã làm: ${answeredCount}/${total} câu.`;
      if (unAns > 0) {
        confirmMsg += `\n⚠️ Chú ý: Còn ${unAns} câu bạn chưa trả lời!`;
      }
      if (!(await window.showConfirm(confirmMsg, { okText: 'Nộp bài' }))) {
        return;
      }
    }

    this.isSubmitted = true;
    if (this.mode === 'room') {
      sessionStorage.removeItem('active_exam_room');
    }
    this.stopTimer();
    this.exitExamFocusMode();

    const durationSeconds = Math.max(1, Math.round((Date.now() - this.startTime) / 1000));

    if (this.mode === 'room') {
      // Chế độ phòng thi mạng: Gửi kết quả qua WebSocket
      const ok = window.wsClient ? await window.wsClient.submitExam(this.answers) : false;
      if (!ok) {
        this.isSubmitted = false;
      } else if (window.showToast) {
        window.showToast('Đã nộp bài thành công!', 'success');
      }
    } else {
      // Chế độ luyện tập: Gửi SUBMIT_EXAM qua WebSocket và nhận kết quả chi tiết tức thì
      try {
        const payload = {
          room_id: Number(this.roomCode),
          answers: this.answers,
          duration_seconds: durationSeconds
        };

        const result = await API.submitPractice(payload);
        if (result && result.score !== undefined) {
          this.showPracticeResultModal(result);
          if (typeof loadPracticeRooms === 'function') loadPracticeRooms();
        }
      } catch (err) {
        this.isSubmitted = false;
        window.showToast('Lỗi nộp bài luyện tập: ' + err.message, 'error');
      }
    }
  }

  // Hiển thị modal kết quả tức thì cho chế độ Luyện tập
  showPracticeResultModal(result) {
    const modal = document.getElementById('modal-practice-result');
    if (!modal) return;

    const scoreVal = Number(result.score || 0);
    const pct = result.total_questions > 0
      ? Math.round((Number(result.correct_count || 0) / result.total_questions) * 100)
      : 0;

    document.getElementById('pr-score-display').textContent = scoreVal.toFixed(1);
    document.getElementById('pr-correct-display').textContent = `${result.correct_count || 0}/${result.total_questions || 0}`;
    document.getElementById('pr-pct-display').textContent = `${pct}%`;

    // Nhận xét
    let evalText = 'Cần nỗ lực hơn nữa!';
    if (result.score >= 8.5) evalText = '🌟 Xuất sắc!';
    else if (result.score >= 7.0) evalText = '👍 Rất tốt!';
    else if (result.score >= 5.0) evalText = 'Đạt yêu cầu.';
    document.getElementById('pr-evaluation-text').textContent = evalText;

    // Lưu danh sách chi tiết để người dùng xem lại
    this.lastResultDetails = result.details;

    modal.classList.add('active');
  }
}

// Khởi tạo instance toàn cục
const examEngine = new ExamEngine();

window.isExamRoomActive = function() {
  const viewExam = document.getElementById('view-exam');
  return Boolean(
    typeof examEngine !== 'undefined' &&
    examEngine.mode === 'room' &&
    !examEngine.isSubmitted &&
    examEngine.roomCode &&
    viewExam &&
    viewExam.classList.contains('active')
  );
};

// Hàm ghi nhận vi phạm rời màn hình / chuyển tab có chống trùng lặp (800ms) và bỏ qua lúc F5
window.reportExamViolation = function(source = 'tab_switch') {
  if (typeof WSBridge !== 'undefined' && WSBridge.isPageUnloading) return;
  if (!window.isExamRoomActive()) return;

  const now = Date.now();
  if (now - examEngine.lastViolationAt < 800) return;
  examEngine.lastViolationAt = now;

  examEngine.tabSwitches = (examEngine.tabSwitches || 0) + 1;
  examEngine.updateTabWarningDisplay();

  const rid = Number(examEngine.roomCode);
  if (window.wsClient) {
    window.wsClient.sendCmd('TAB_SWITCH', { room_id: rid, source });
  }

  if (window.showToast) {
    if (examEngine.tabSwitches < examEngine.maxTabSwitches) {
      window.showToast(
        `⚠️ Cảnh báo chuyển tab/rời màn hình lần ${examEngine.tabSwitches}/${examEngine.maxTabSwitches}! Quá 3 lần hệ thống sẽ tự động nộp bài.`,
        'warning'
      );
    } else if (examEngine.tabSwitches === examEngine.maxTabSwitches) {
      window.showToast(
        `🚨 Cảnh báo CUỐI CÙNG (${examEngine.tabSwitches}/${examEngine.maxTabSwitches})! Lần rời màn hình tiếp theo bài thi sẽ tự động nộp ngay!`,
        'error'
      );
    }
  }
};

// 1. Bắt chuyển tab / thu nhỏ trình duyệt / che kín màn hình (bỏ qua F5 reload)
document.addEventListener('visibilitychange', () => {
  if (!document.hidden || !window.isExamRoomActive()) return;
  if (typeof WSBridge !== 'undefined' && WSBridge.isPageUnloading) return;
  const rid = Number(examEngine.roomCode);
  setTimeout(() => {
    if (typeof WSBridge !== 'undefined' && WSBridge.isPageUnloading) return;
    if (document.hidden && window.isExamRoomActive() && Number(examEngine.roomCode) === rid) {
      window.reportExamViolation('visibility');
    }
  }, 150);
});

// 2. Bắt mất focus sang cửa sổ thu gọn / chia đôi màn hình / Alt+Tab (sửa Bug 1)
window.addEventListener('blur', () => {
  if (!window.isExamRoomActive()) return;
  if (typeof WSBridge !== 'undefined' && WSBridge.isPageUnloading) return;
  const rid = Number(examEngine.roomCode);
  setTimeout(() => {
    if (typeof WSBridge !== 'undefined' && WSBridge.isPageUnloading) return;
    if (!document.hasFocus() && window.isExamRoomActive() && Number(examEngine.roomCode) === rid) {
      window.reportExamViolation('window_blur');
    }
  }, 150);
});

// 3. Bắt thoát chế độ Toàn màn hình (ESC / F11) -> che đề thi & ghi nhận vi phạm
document.addEventListener('fullscreenchange', () => {
  if (!window.isExamRoomActive()) return;
  const overlay = document.getElementById('exam-fullscreen-lock-overlay');
  if (!document.fullscreenElement) {
    if (overlay) overlay.style.display = 'flex';
    window.reportExamViolation('fullscreen_exit');
  } else if (overlay) {
    overlay.style.display = 'none';
  }
});
