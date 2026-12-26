/**
 * websocket.js - Quản lý Giao thức Mạng WebSocket thời gian thực
 * Phục vụ đồng bộ phòng thi, phát đề, kiểm soát đồng hồ và nhận kết quả
 */

class WebSocketClient {
  constructor() {
    this.lobbyWs = null;
    this.roomWs = null;
    this.currentRoomCode = null;
    this.userName = null;
    this.callbacks = {};
  }

  // Khởi tạo kết nối tới WebSocket Sảnh (Lobby) để nhận danh sách phòng trực tiếp
  connectLobby(onUpdateRooms) {
    if (this.lobbyWs && this.lobbyWs.readyState === WebSocket.OPEN) {
      return;
    }

    const protocol = window.location.protocol === 'https:' ? 'wss:' : 'ws:';
    const wsUrl = `${protocol}//${window.location.host}/ws/lobby`;

    this.lobbyWs = new WebSocket(wsUrl);

    this.lobbyWs.onopen = () => {
      console.log('[WS LOBBY] Đã kết nối với máy chủ!');
      if (window.updateNetworkStatus) {
        window.updateNetworkStatus(true);
      }
    };

    this.lobbyWs.onmessage = (event) => {
      try {
        const data = JSON.parse(event.data);
        if (data.type === 'LOBBY_ROOMS_UPDATE' && typeof onUpdateRooms === 'function') {
          onUpdateRooms(data.rooms);
        }
      } catch (err) {
        console.error('[WS LOBBY] Lỗi xử lý thông điệp:', err);
      }
    };

    this.lobbyWs.onerror = (err) => {
      console.error('[WS LOBBY] Lỗi kết nối:', err);
      if (window.updateNetworkStatus) {
        window.updateNetworkStatus(false);
      }
    };

    this.lobbyWs.onclose = () => {
      console.warn('[WS LOBBY] Kết nối bị ngắt, thử kết nối lại sau 3 giây...');
      if (window.updateNetworkStatus) {
        window.updateNetworkStatus(false);
      }
      setTimeout(() => this.connectLobby(onUpdateRooms), 3000);
    };
  }

    // Gửi lệnh nhanh không cần chờ Promise (dùng cho LEAVE_ROOM, START_EXAM, TAB_SWITCH...)
  async sendCmd(cmd, payload = {}) {
    const ws = await WSBridge.connect();
    const msg = `${cmd}|${JSON.stringify(payload)}`;
    console.log('[WS SEND]', msg);
    ws.send(msg);
  }

  // Đăng ký lắng nghe các sự kiện real-time của phòng thi (chỉ đăng ký 1 lần)
  _ensureRoomListeners() {
    if (this._listenersRegistered || typeof WSBridge === 'undefined') return;
    this._listenersRegistered = true;

    const refreshParticipants = (msg) => {
      if (this.currentRoomCode && this.callbacks.onParticipantJoined && Array.isArray(msg.participants)) {
        this.callbacks.onParticipantJoined(msg);
      }
    };
    WSBridge.on('PARTICIPANT_JOINED', refreshParticipants);
    WSBridge.on('PARTICIPANT_LEFT', refreshParticipants);
    WSBridge.on('PARTICIPANT_RECONNECTED', refreshParticipants);

    // Khi giảng viên hoặc đồng hồ mở phòng (EXAM_OPENED) -> Cập nhật phòng chờ sang trạng thái mở thi
    WSBridge.on('EXAM_OPENED', (msg) => {
      if (!this.currentRoomCode) return;
      if (this.callbacks.onExamOpened) {
        this.callbacks.onExamOpened(msg);
      }
    });

    WSBridge.on('NEW_SUBMISSION', (msg) => {
      if (this.callbacks.onPeerSubmitted) this.callbacks.onPeerSubmitted(msg);
    });

    WSBridge.on('EXAM_FINISHED', (msg) => {
      if (this.callbacks.onExamFinished) {
        this.callbacks.onExamFinished({
          ...msg,
          room_code: String(msg.room_id || this.currentRoomCode)
        });
      }
    });

    WSBridge.on('TAB_SWITCH_ALERT', (msg) => {
      if (window.showToast) {
        const extra = msg.auto_submitted ? ' — Hệ thống đã tự động thu bài!' : '';
        window.showToast(`⚠️ Cảnh báo gian lận: ${msg.username || 'Sinh viên'} vừa rời màn hình (lần ${msg.tab_switches || 1}/3)${extra}`, 'warning');
      }
    });

    WSBridge.on('TAB_SWITCH_ACK', (msg) => {
      if (typeof examEngine !== 'undefined' && typeof examEngine.syncTabSwitches === 'function') {
        examEngine.syncTabSwitches(msg.tab_switches);
      }
    });

    WSBridge.on('FORCE_AUTO_SUBMIT', (msg) => {
      if (typeof examEngine !== 'undefined') {
        examEngine.isSubmitted = true;
        examEngine.stopTimer();
        examEngine.exitExamFocusMode();
      }
      sessionStorage.removeItem('active_exam_room');
      if (window.showToast) {
        window.showToast('🚫 Bạn đã rời màn hình / chuyển tab quá 3 lần! Hệ thống đã tự động khóa và nộp bài.', 'error');
      }
      if (this.callbacks.onPersonalResult) this.callbacks.onPersonalResult(msg);
    });

    WSBridge.on('SCORES_PUBLISHED', (msg) => {
      if (this.callbacks.onScoresPublished) this.callbacks.onScoresPublished(msg);
      if (window.onRoomPublishedEvent) window.onRoomPublishedEvent('scores', msg);
    });

    WSBridge.on('DETAILS_PUBLISHED', (msg) => {
      if (this.callbacks.onDetailsPublished) this.callbacks.onDetailsPublished(msg);
      if (window.onRoomPublishedEvent) window.onRoomPublishedEvent('details', msg);
    });
  }

  // Tham gia phòng thi bằng giao thức JOIN_ROOM|{"room_id": ...}
  async connectRoom(roomCode, userName, callbacks = {}) {
    this.currentRoomCode = String(roomCode);
    this.userName = userName;
    this.callbacks = callbacks;
    this._ensureRoomListeners();

    try {
      const res = await WSBridge.request(
        'JOIN_ROOM',
        { room_id: Number(roomCode) },
        ['JOIN_ROOM_OK', 'BEGIN_EXAM_OK'],
        ['JOIN_ROOM_ERR']
      );

      if (callbacks.onConnected) callbacks.onConnected();

      // Nếu là sinh viên reconnect lại bài đang thi dở (server trả về BEGIN_EXAM_OK)
      if (Array.isArray(res.questions)) {
        if (callbacks.onExamReconnected) {
          callbacks.onExamReconnected({
            ...res,
            remaining_seconds: res.remaining_seconds || (res.duration_minutes || 15) * 60,
            saved_answers: res.saved_answers || {},
            tab_switches: res.tab_switches || 0
          });
        }
      } else if (callbacks.onParticipantJoined) {
        callbacks.onParticipantJoined(res);
      }
    } catch (err) {
      this.currentRoomCode = null;
      if (callbacks.onError) callbacks.onError(err.message);
    }
  }

  // Thí sinh thay đổi đáp án câu hỏi (đồng bộ real-time lên C Server)
  updateAnswer(questionId, option) {
    if (!this.currentRoomCode) return false;
    WSBridge.request(
      'UPDATE_ANSWER',
      {
        room_id: Number(this.currentRoomCode),
        question_id: Number(questionId),
        answer: option
      },
      ['ANSWER_ACK']
    ).catch((err) => console.error('[UPDATE_ANSWER]', err.message));
    return true;
  }

  // Thí sinh nộp bài thi
  async submitExam(answersMap) {
    if (!this.currentRoomCode) return false;
    try {
      const res = await WSBridge.request(
        'SUBMIT_EXAM',
        { room_id: Number(this.currentRoomCode), answers: answersMap || {} },
        ['SUBMIT_EXAM_OK'],
        ['SUBMIT_ERR']
      );
      if (this.callbacks.onPersonalResult) this.callbacks.onPersonalResult(res);
      return true;
    } catch (err) {
      if (this.callbacks.onError) this.callbacks.onError(err.message);
      return false;
    }
  }

  // Sinh viên bấm nút "Bắt đầu làm bài" sau khi phòng đã mở (CMD: BEGIN_EXAM)
  async studentBeginExam() {
    if (!this.currentRoomCode) return false;
    try {
      const examData = await WSBridge.request(
        'BEGIN_EXAM',
        { room_id: Number(this.currentRoomCode) },
        ['BEGIN_EXAM_OK'],
        ['BEGIN_EXAM_ERR']
      );
      if (this.callbacks.onExamStarted) {
        this.callbacks.onExamStarted({
          ...examData,
          room_code: String(this.currentRoomCode),
          room_name: examData.room_name || `Phòng ${this.currentRoomCode}`,
          duration_seconds: examData.remaining_seconds ?? ((examData.duration_minutes || 15) * 60)
        });
      }
      return true;
    } catch (err) {
      if (this.callbacks.onError) this.callbacks.onError(err.message);
      return false;
    }
  }

  // Chủ phòng bắt đầu kỳ thi
  hostStartExam() {
    if (!this.currentRoomCode) return false;
    this.sendCmd('START_EXAM', { room_id: Number(this.currentRoomCode) });
    return true;
  }

  // Chủ phòng kết thúc kỳ thi sớm (nếu server có hỗ trợ)
  hostEndExam() {
    if (!this.currentRoomCode) return false;
    this.sendCmd('END_EXAM', { room_id: Number(this.currentRoomCode) });
    return true;
  }

  // Rời phòng thi hiện tại (không đóng WebSocket chính)
  disconnectRoom() {
    if (this.currentRoomCode) {
      const rid = Number(this.currentRoomCode);
      this.currentRoomCode = null;
      this.sendCmd('LEAVE_ROOM', { room_id: rid }).catch(() => {});
    }
  }
}

// Khởi tạo instance toàn cục
const wsClient = new WebSocketClient();
window.wsClient = wsClient;