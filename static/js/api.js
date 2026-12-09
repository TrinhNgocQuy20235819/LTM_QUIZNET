/**
 * api.js - Tầng giao tiếp HTTP REST API với Backend C (Pure C HTTP & WebSocket Server)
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

  // ================= 1. XÁC THỰC (AUTH) =================
  async login(username, password) {
    const res = await fetch('/api/auth/login', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ username, password })
    });
    const data = await res.json();
    if (!res.ok) {
      throw new Error(data.detail || 'Đăng nhập thất bại');
    }
    return data;
  },

  async register(username, password, full_name) {
    const res = await fetch('/api/auth/register', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ username, password, full_name })
    });
    const data = await res.json();
    if (!res.ok) {
      throw new Error(data.detail || 'Đăng ký thất bại');
    }
    return data;
  },

  // ================= 2. NGÂN HÀNG CÂU HỎI (CHỈ GIẢNG VIÊN) =================
  async getCategories() {
    try {
      const res = await fetch('/api/categories', { headers: this.getAuthHeaders() });
      return await res.json();
    } catch (err) {
      console.error('Lỗi khi tải danh mục chủ đề:', err);
      return { categories: [] };
    }
  },

  async getQuestions(difficulty = 'all', category = 'all', search = '') {
    let url = `/api/questions?difficulty=${encodeURIComponent(difficulty)}&category=${encodeURIComponent(category)}`;
    if (search) {
      url += `&search=${encodeURIComponent(search)}`;
    }
    const res = await fetch(url, { headers: this.getAuthHeaders() });
    if (!res.ok) {
      const err = await res.json();
      throw new Error(err.detail || 'Không có quyền truy cập ngân hàng đề');
    }
    return await res.json();
  },

  async addQuestion(questionData) {
    const res = await fetch('/api/questions', {
      method: 'POST',
      headers: this.getAuthHeaders({ 'Content-Type': 'application/json' }),
      body: JSON.stringify(questionData)
    });
    const data = await res.json();
    if (!res.ok) {
      throw new Error(data.detail || 'Không thể thêm câu hỏi');
    }
    return data;
  },

  async deleteQuestion(questionId) {
    const res = await fetch(`/api/questions/${questionId}`, {
      method: 'DELETE',
      headers: this.getAuthHeaders()
    });
    const data = await res.json();
    if (!res.ok) {
      throw new Error(data.detail || 'Không thể xóa câu hỏi');
    }
    return data;
  },

  // ================= 3. PHÒNG THI TRỰC TUYẾN =================
  async getRooms() {
    try {
      const res = await fetch('/api/rooms', { headers: this.getAuthHeaders() });
      return await res.json();
    } catch (err) {
      console.error('Lỗi khi tải danh sách phòng thi:', err);
      return { rooms: [] };
    }
  },

  async createRoom(roomData) {
    const res = await fetch('/api/rooms', {
      method: 'POST',
      headers: this.getAuthHeaders({ 'Content-Type': 'application/json' }),
      body: JSON.stringify(roomData)
    });
    const data = await res.json();
    if (!res.ok) {
      throw new Error(data.detail || 'Không thể tạo phòng thi');
    }
    return data;
  },

  async deleteRoom(roomCode) {
    const res = await fetch(`/api/rooms/${encodeURIComponent(roomCode)}`, {
      method: 'DELETE',
      headers: this.getAuthHeaders()
    });
    const data = await res.json();
    if (!res.ok) {
      throw new Error(data.detail || 'Không thể xóa phòng thi');
    }
    return data;
  },

  async getRoomDetail(roomCode) {
    const res = await fetch(`/api/rooms/${encodeURIComponent(roomCode)}`, {
      headers: this.getAuthHeaders()
    });
    const data = await res.json();
    if (!res.ok) {
      throw new Error(data.detail || 'Không thể lấy thông tin phòng');
    }
    return data;
  },

  async getRoomResults(roomCode) {
    const res = await fetch(`/api/rooms/${encodeURIComponent(roomCode)}/results`, {
      headers: this.getAuthHeaders()
    });
    const data = await res.json();
    if (!res.ok) {
      throw new Error(data.detail || 'Không thể lấy kết quả phòng thi');
    }
    return data;
  },

  // ================= 4. CHẾ ĐỘ LUYỆN TẬP =================
  async startPractice(practiceConfig) {
    const res = await fetch('/api/practice/start', {
      method: 'POST',
      headers: this.getAuthHeaders({ 'Content-Type': 'application/json' }),
      body: JSON.stringify(practiceConfig)
    });
    const data = await res.json();
    if (!res.ok) {
      throw new Error(data.detail || 'Không thể bắt đầu bài luyện tập');
    }
    return data;
  },

  async submitPractice(submissionData) {
    const res = await fetch('/api/practice/submit', {
      method: 'POST',
      headers: this.getAuthHeaders({ 'Content-Type': 'application/json' }),
      body: JSON.stringify(submissionData)
    });
    const data = await res.json();
    if (!res.ok) {
      throw new Error(data.detail || 'Lỗi khi nộp bài thi luyện tập');
    }
    return data;
  },

  // ================= 5. LỊCH SỬ & THỐNG KÊ =================
  async getUserHistory(userName) {
    try {
      const res = await fetch(`/api/history/${encodeURIComponent(userName)}`, {
        headers: this.getAuthHeaders()
      });
      return await res.json();
    } catch (err) {
      console.error('Lỗi khi lấy lịch sử làm bài:', err);
      return { history: [] };
    }
  },

  async getHistoryDetail(historyId) {
    const res = await fetch(`/api/history/detail/${historyId}`, {
      headers: this.getAuthHeaders()
    });
    const data = await res.json();
    if (!res.ok) {
      throw new Error(data.detail || 'Không thể xem chi tiết bài thi');
    }
    return data;
  },

  async getUserAnalytics(userName) {
    try {
      const res = await fetch(`/api/analytics/${encodeURIComponent(userName)}`, {
        headers: this.getAuthHeaders()
      });
      return await res.json();
    } catch (err) {
      console.error('Lỗi khi lấy thống kê:', err);
      return null;
    }
  },

  async getTeacherAnalytics(studentFilter = 'all') {
    const res = await fetch(`/api/teacher/analytics?student=${encodeURIComponent(studentFilter)}`, {
      headers: this.getAuthHeaders()
    });
    const data = await res.json();
    if (!res.ok) {
      throw new Error(data.detail || 'Không thể tải thống kê sinh viên');
    }
    return data;
  },

  // ================= 6. QUẢN TRỊ ADMIN (PHÂN QUYỀN & KHÔI PHỤC CSDL) =================
  async adminGetUsers() {
    const res = await fetch('/api/admin/users', { headers: this.getAuthHeaders() });
    const data = await res.json();
    if (!res.ok) throw new Error(data.detail || 'Lỗi tải danh sách tài khoản');
    return data;
  },

  async adminUpdateRole(userId, role) {
    const res = await fetch('/api/admin/users/role', {
      method: 'POST',
      headers: this.getAuthHeaders({ 'Content-Type': 'application/json' }),
      body: JSON.stringify({ user_id: userId, role })
    });
    const data = await res.json();
    if (!res.ok) throw new Error(data.detail || 'Lỗi cập nhật phân quyền');
    return data;
  },

  async adminCreateUser(userData) {
    const res = await fetch('/api/admin/users/create', {
      method: 'POST',
      headers: this.getAuthHeaders({ 'Content-Type': 'application/json' }),
      body: JSON.stringify(userData)
    });
    const data = await res.json();
    if (!res.ok) throw new Error(data.detail || 'Lỗi tạo tài khoản');
    return data;
  },

  async adminDeleteUser(userId) {
    const res = await fetch(`/api/admin/users/${userId}`, {
      method: 'DELETE',
      headers: this.getAuthHeaders()
    });
    const data = await res.json();
    if (!res.ok) throw new Error(data.detail || 'Lỗi xóa tài khoản');
    return data;
  },

  async adminGetDbStatus() {
    const res = await fetch('/api/admin/db/status', { headers: this.getAuthHeaders() });
    const data = await res.json();
    if (!res.ok) throw new Error(data.detail || 'Lỗi tải trạng thái CSDL');
    return data;
  },

  async adminBackupDb() {
    const res = await fetch('/api/admin/db/backup', {
      method: 'POST',
      headers: this.getAuthHeaders()
    });
    const data = await res.json();
    if (!res.ok) throw new Error(data.detail || 'Lỗi sao lưu CSDL');
    return data;
  },

  async adminRestoreDb(filename) {
    const res = await fetch('/api/admin/db/restore', {
      method: 'POST',
      headers: this.getAuthHeaders({ 'Content-Type': 'application/json' }),
      body: JSON.stringify({ filename })
    });
    const data = await res.json();
    if (!res.ok) throw new Error(data.detail || 'Lỗi khôi phục CSDL');
    return data;
  },

  async adminResetDb() {
    const res = await fetch('/api/admin/db/reset', {
      method: 'POST',
      headers: this.getAuthHeaders()
    });
    const data = await res.json();
    if (!res.ok) throw new Error(data.detail || 'Lỗi reset CSDL');
    return data;
  }
};
