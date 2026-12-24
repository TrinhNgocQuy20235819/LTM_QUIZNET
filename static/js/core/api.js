/**
 * api.js - Tầng giao tiếp nghiệp vụ với Backend C qua WSBridge (CMD|JSON_PAYLOAD)
 * Hỗ trợ: Xác thực (Auth), Phân quyền (Student / Teacher / Admin), Phòng thi, Câu hỏi, Thống kê & Quản trị CSDL
 */

const API = {
  getAuthHeaders(extra = {}) {
    const user = (window.appState && window.appState.user) ? window.appState.user : null;
    const headers = { ...extra };
    if (user && user.username) {
      headers['X-User-Name'] = encodeURIComponent(user.username);
      headers['X-User-Role'] = user.role || 'student';
    }
    return headers;
  },

  // ================= 1. XÁC THỰC (AUTH QUA WEBSOCKET) =================
  async login(username, password) {
    sessionStorage.removeItem('quiz_session_creds');
    const data = await WSBridge.request(
      'LOGIN',
      { username, password },
      ['LOGIN_OK'],
      ['LOGIN_ERR']
    );
    try {
      sessionStorage.setItem('quiz_session_creds', JSON.stringify({ username, password }));
    } catch (_) {}
    return {
      success: true,
      user: {
        username: data.username,
        role: data.role,
        full_name: data.full_name || data.username
      }
    };
  },

  async register(username, password, full_name, student_code = '', class_name = '', course = '', email = '', strict_strength = true) {
    sessionStorage.removeItem('quiz_session_creds');
    await WSBridge.request(
      'REGISTER',
      { username, password, full_name, student_code, class_name, course, email, strict_strength },
      ['REGISTER_OK'],
      ['REGISTER_ERR']
    );
    // Đăng ký xong tự đăng nhập luôn để khớp luồng của app.js
    return await this.login(username, password);
  },

  async logout() {
    sessionStorage.removeItem('quiz_session_creds');
    sessionStorage.removeItem('active_exam_room');
    return await WSBridge.request('LOGOUT', {}, ['LOGOUT_OK']);
  },

  async getProfile() {
    return await WSBridge.request('GET_PROFILE', {}, ['PROFILE_DATA']);
  },

  async updateProfile(profileData) {
    const res = await WSBridge.request('UPDATE_PROFILE', profileData, ['UPDATE_PROFILE_OK']);
    if (res.password_changed && profileData.new_password && window.appState?.userName) {
      try {
        sessionStorage.setItem('quiz_session_creds', JSON.stringify({
          username: window.appState.userName,
          password: profileData.new_password
        }));
      } catch (_) {}
    }
    return res;
  },

  // ================= 2. NGÂN HÀNG CÂU HỎI (CHỈ GIẢNG VIÊN) =================
  async getCategories(purpose = 'all') {
    try {
      return await WSBridge.request('GET_CATEGORIES', { purpose }, ['CATEGORIES_LIST']);
    } catch (err) {
      console.error('Lỗi khi tải danh mục chủ đề:', err);
      return { categories: [] };
    }
  },

  async getQuestions(difficulty = 'all', category = 'all', search = '') {
    return await WSBridge.request(
      'GET_QUESTIONS',
      { difficulty, category, search },
      ['QUESTIONS_LIST']
    );
  },

  async addQuestion(questionData) {
    return await WSBridge.request(
      'ADD_QUESTION',
      questionData,
      ['ADD_QUESTION_OK']
    );
  },

  async updateQuestion(questionData) {
    return await WSBridge.request(
      'UPDATE_QUESTION',
      questionData,
      ['UPDATE_QUESTION_OK']
    );
  },

  async deleteQuestion(questionId) {
    return await WSBridge.request(
      'DELETE_QUESTION',
      { id: questionId },
      ['DELETE_QUESTION_OK']
    );
  },

  async importQuestions(questions) {
    return await WSBridge.request(
      'IMPORT_QUESTIONS',
      { questions },
      ['IMPORT_QUESTIONS_OK']
    );
  },

  async getStudentsList(className = 'all', course = 'all') {
    try {
      return await WSBridge.request(
        'GET_STUDENTS_LIST',
        { class_name: className, course },
        ['STUDENTS_LIST']
      );
    } catch (err) {
      console.error('Lỗi khi tải danh sách sinh viên:', err);
      return { total: 0, students: [] };
    }
  },

  // ================= 3. PHÒNG THI TRỰC TUYẾN =================
  async getRooms(roomType = 'all') {
    try {
      return await WSBridge.request('LIST_ROOMS', { room_type: roomType }, ['ROOMS_LIST']);
    } catch (err) {
      console.error('Lỗi khi tải danh sách phòng thi:', err);
      return { rooms: [] };
    }
  },

  async createRoom(roomData) {
    const data = await WSBridge.request(
      'CREATE_ROOM',
      roomData,
      ['CREATE_ROOM_OK'],
      ['CREATE_ROOM_ERR']
    );
    return {
      ...data,
      room_code: data.room_code || String(data.room_id || '')
    };
  },

  async deleteRoom(roomCode) {
    throw new Error('Backend C hiện chưa hỗ trợ xóa phòng thi');
  },

  async getRoomDetail(roomCode) {
    const res = await this.getRooms('all');
    const room = (res.rooms || []).find(
      (r) => String(r.room_id) === String(roomCode) || String(r.room_code) === String(roomCode)
    );
    if (!room) throw new Error('Không tìm thấy phòng thi');
    return room;
  },

  async getRoomResults(roomCode) {
    return await WSBridge.request(
      'GET_ROOM_RESULTS',
      { room_id: Number(roomCode) },
      ['ROOM_RESULTS_OK']
    );
  },

  async getRoomMonitor(roomId) {
    return await WSBridge.request(
      'GET_ROOM_MONITOR',
      { room_id: Number(roomId) },
      ['ROOM_MONITOR_OK']
    );
  },

  async publishRoomScores(roomId) {
    return await WSBridge.request(
      'PUBLISH_SCORES',
      { room_id: Number(roomId) },
      ['PUBLISH_SCORES_OK']
    );
  },

  async publishRoomDetails(roomId) {
    return await WSBridge.request(
      'PUBLISH_DETAILS',
      { room_id: Number(roomId) },
      ['PUBLISH_DETAILS_OK']
    );
  },

  async publishResults(roomId, publishScores = true, publishDetails = false) {
    return await WSBridge.request(
      'PUBLISH_RESULTS',
      {
        room_id: Number(roomId),
        publish_scores: Boolean(publishScores),
        publish_details: Boolean(publishDetails)
      },
      ['PUBLISH_RESULTS_OK']
    );
  },

  async endExam(roomId) {
    return await WSBridge.request(
      'END_EXAM',
      { room_id: Number(roomId) },
      ['END_EXAM_OK']
    );
  },

  async closeRoom(roomId) {
    return await WSBridge.request(
      'CLOSE_ROOM',
      { room_id: Number(roomId) },
      ['CLOSE_ROOM_OK']
    );
  },

  async updateRoom(roomData) {
    return await WSBridge.request(
      'UPDATE_ROOM',
      roomData,
      ['UPDATE_ROOM_OK'],
      ['UPDATE_ROOM_ERR']
    );
  },

  async getMyRoomResult(roomId, userId = null) {
    const payload = { room_id: Number(roomId) };
    if (userId !== null && userId !== undefined) payload.user_id = Number(userId);
    return await WSBridge.request(
      'GET_MY_ROOM_RESULT',
      payload,
      ['MY_ROOM_RESULT_OK']
    );
  },

  // ================= 4. CHẾ ĐỘ LUYỆN TẬP =================
  async startPractice(practiceConfig) {
    const created = await this.createRoom({
      ...practiceConfig,
      room_type: 'practice',
      is_public: false
    });
    const roomId = Number(created.room_id || created.room_code);
    return await this.enterPracticeRoom(roomId);
  },

  async enterPracticeRoom(roomId) {
    const rid = Number(roomId);
    const joinRes = await WSBridge.request(
      'JOIN_ROOM',
      { room_id: rid },
      ['JOIN_ROOM_OK', 'BEGIN_EXAM_OK'],
      ['JOIN_ROOM_ERR']
    );

    if (Array.isArray(joinRes.questions)) {
      return { ...joinRes, room_id: rid, room_code: String(rid) };
    }

    if (joinRes.status === 'waiting') {
      const ws = await WSBridge.connect();
      ws.send(`START_EXAM|${JSON.stringify({ room_id: rid })}`);
      await new Promise((r) => setTimeout(r, 120));
    }

    const exam = await WSBridge.request(
      'BEGIN_EXAM',
      { room_id: rid },
      ['BEGIN_EXAM_OK'],
      ['BEGIN_EXAM_ERR']
    );
    return { ...exam, room_id: rid, room_code: String(rid) };
  },

  async submitPractice(submissionData) {
    const roomId = Number(submissionData.room_id || submissionData.room_code);
    return await WSBridge.request(
      'SUBMIT_EXAM',
      { room_id: roomId, answers: submissionData.answers || {} },
      ['SUBMIT_EXAM_OK'],
      ['SUBMIT_ERR']
    );
  },

  // ================= 5. LỊCH SỬ & THỐNG KÊ =================
  async getUserHistory(userName) {
    try {
      return await WSBridge.request(
        'GET_HISTORY',
        { username: userName || '' },
        ['HISTORY_LIST']
      );
    } catch (err) {
      console.error('Lỗi khi lấy lịch sử làm bài:', err);
      return { history: [] };
    }
  },

  async getHistoryDetail(historyId) {
    return await WSBridge.request(
      'GET_HISTORY_DETAIL',
      { participant_id: Number(historyId) },
      ['HISTORY_DETAIL']
    );
  },

  async getUserAnalytics(userName) {
    try {
      return await WSBridge.request('GET_ANALYTICS', { username: userName || '' }, ['ANALYTICS_DATA']);
    } catch (err) {
      console.error('Lỗi khi lấy thống kê:', err);
      return null;
    }
  },

  async getTeacherAnalytics(studentFilter = 'all', roomType = 'all') {
    return await WSBridge.request(
      'GET_TEACHER_ANALYTICS',
      { student: studentFilter, room_type: roomType },
      ['TEACHER_ANALYTICS_DATA']
    );
  },

  // ================= 6. QUẢN TRỊ ADMIN (PHÂN QUYỀN & KHÔI PHỤC CSDL) =================
  async adminGetUsers() {
    return await WSBridge.request('GET_ALL_USERS', {}, ['ALL_USERS_LIST']);
  },

  async adminUpdateRole(userId, role) {
    return await WSBridge.request(
      'SET_USER_ROLE',
      { user_id: Number(userId), role },
      ['SET_ROLE_OK']
    );
  },

  async adminCreateUser(userData) {
    return await WSBridge.request('ADMIN_CREATE_USER', userData, ['ADMIN_CREATE_USER_OK']);
  },

  async adminDeleteUser(userId) {
    return await WSBridge.request('DELETE_USER', { user_id: Number(userId) }, ['DELETE_USER_OK']);
  },

  async adminGetDbStatus() {
    return await WSBridge.request('GET_DB_STATUS', {}, ['DB_STATUS_DATA']);
  },

  async adminBackupDb() {
    return await WSBridge.request('DB_BACKUP', {}, ['DB_BACKUP_OK']);
  },

  async adminRestoreDb(filename) {
    return await WSBridge.request('DB_RESTORE', { filename }, ['DB_RESTORE_OK']);
  },

  async adminResetDb() {
    return await WSBridge.request('DB_RESET', {}, ['DB_RESET_OK']);
  }
};
