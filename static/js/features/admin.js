/**
 * admin.js - Bảng điều khiển Quản trị viên (Phân quyền tài khoản & Sao lưu / Khôi phục CSDL)
 */

function initAdminTab() {
  document.getElementById('btn-admin-open-create-user')?.addEventListener('click', () => {
    document.getElementById('modal-admin-create-user')?.classList.add('active');
  });

  document.getElementById('form-admin-create-user')?.addEventListener('submit', async (e) => {
    e.preventDefault();
    const full_name = document.getElementById('adm-new-fullname').value.trim();
    const username = document.getElementById('adm-new-username').value.trim();
    const password = document.getElementById('adm-new-password').value.trim();
    const role = document.getElementById('adm-new-role').value;
    try {
      const res = await API.adminCreateUser({ username, password, full_name, role });
      document.getElementById('modal-admin-create-user')?.classList.remove('active');
      window.showToast(res.message || 'Đã tạo tài khoản thành công!', 'success');
      loadAdminDashboard();
    } catch (err) {
      window.showToast(err.message, 'error');
    }
  });

  document.getElementById('btn-admin-backup-db')?.addEventListener('click', async () => {
    try {
      const res = await API.adminBackupDb();
      window.showToast(res.message || 'Đã sao lưu CSDL thành công!', 'success');
      loadAdminDashboard();
    } catch (err) {
      window.showToast(err.message, 'error');
    }
  });

  document.getElementById('btn-admin-reset-db')?.addEventListener('click', async () => {
    if (!(await window.showConfirm('⚠️ CẢNH BÁO: Bạn có chắc chắn muốn KHÔI PHỤC CSDL VỀ MẶC ĐỊNH BAN ĐẦU không?\n\n- Hệ thống sẽ tự động tạo 1 bản sao lưu an toàn trước khi reset.\n- Toàn bộ câu hỏi gốc (30 câu) và các tài khoản mặc định sẽ được tái tạo sạch sẽ.', { okText: 'Khôi phục mặc định', danger: true }))) {
      return;
    }
    try {
      const res = await API.adminResetDb();
      window.showToast(res.message || 'Đã khôi phục CSDL về mặc định!', 'success');
      loadAdminDashboard();
    } catch (err) {
      window.showToast(err.message, 'error');
    }
  });
}

async function loadAdminDashboard() {
  if (window.appState.role !== 'admin') return;

  try {
    const [usersRes, dbStatus] = await Promise.all([
      API.adminGetUsers(),
      API.adminGetDbStatus()
    ]);

    renderAdminDbStatus(dbStatus);
    renderAdminUsersTable(usersRes.users || []);
  } catch (err) {
    window.showToast(err.message, 'error');
  }
}

function renderAdminDbStatus(status) {
  if (!status) return;
  document.getElementById('admin-db-path').textContent = status.db_path || 'quiz_system.db';
  const kb = ((status.db_size_bytes || 0) / 1024).toFixed(1);
  document.getElementById('admin-db-size').textContent = `${kb} KB`;

  document.getElementById('admin-kpi-users').textContent = status.users_count || 0;
  document.getElementById('admin-kpi-questions').textContent = status.questions_count || 0;
  document.getElementById('admin-kpi-rooms').textContent = status.rooms_count || 0;
  document.getElementById('admin-kpi-history').textContent = status.history_count || 0;

  const tbody = document.getElementById('admin-backups-table-body');
  if (!tbody) return;
  const backups = status.backups || [];

  if (backups.length === 0) {
    tbody.innerHTML = `<tr><td colspan="4" style="text-align:center; padding:1.75rem; color:var(--text-muted);">Chưa có bản sao lưu nào. Hãy bấm nút "Tạo Bản Sao Lưu CSDL (Backup)" ở trên để tạo bản sao lưu đầu tiên!</td></tr>`;
    return;
  }

  tbody.innerHTML = backups.map(b => `
    <tr>
      <td><code style="color:#a5b4fc; font-weight:600;">${escapeHtml(b.filename)}</code></td>
      <td>${escapeHtml(b.created_at)}</td>
      <td>${((b.size_bytes || 0) / 1024).toFixed(1)} KB</td>
      <td>
        <button class="btn btn-sm btn-primary" onclick="handleAdminRestoreDb('${escapeHtml(b.filename)}')">
          ⏪ Khôi Phục Từ Bản Sao Lưu Này
        </button>
      </td>
    </tr>
  `).join('');
}

window.handleAdminRestoreDb = async function(filename) {
  if (!(await window.showConfirm(`Bạn có chắc chắn muốn KHÔI PHỤC toàn bộ Cơ sở dữ liệu từ bản sao lưu "${filename}" không?`, { okText: 'Khôi phục', danger: true }))) {
    return;
  }
  try {
    const res = await API.adminRestoreDb(filename);
    window.showToast(res.message || 'Khôi phục CSDL thành công!', 'success');
    loadAdminDashboard();
  } catch (err) {
    window.showToast(err.message, 'error');
  }
};

function renderAdminUsersTable(users) {
  const tbody = document.getElementById('admin-users-table-body');
  if (!tbody) return;

  tbody.innerHTML = users.map(u => {
    let roleBadge = '';
    if (u.role === 'admin') {
      roleBadge = `<span class="diff-badge diff-hard">🛡️ Admin</span>`;
    } else if (u.role === 'teacher') {
      roleBadge = `<span class="diff-badge diff-medium">👨‍🏫 Giảng viên</span>`;
    } else {
      roleBadge = `<span class="diff-badge diff-easy">🎓 Sinh viên</span>`;
    }

    const isRootAdmin = (u.username === 'admin');

    return `
      <tr>
        <td>#${u.id}</td>
        <td><strong style="color:#fff;">${escapeHtml(u.username)}</strong></td>
        <td>${escapeHtml(u.full_name)}</td>
        <td>${roleBadge}</td>
        <td>${u.exam_count || 0} bài</td>
        <td style="font-size:0.82rem; color:var(--text-dim);">${u.created_at || ''}</td>
        <td>
          ${isRootAdmin ? `<span style="font-size:0.8rem; color:var(--text-dim);">Tài khoản Quản trị gốc</span>` : `
            <div style="display:flex; gap:0.45rem; align-items:center; flex-wrap:wrap;">
              <select class="form-control" style="width:auto; padding:0.3rem 0.65rem; font-size:0.82rem;" onchange="handleAdminChangeRole(${u.id}, this.value)">
                <option value="student" ${u.role === 'student' ? 'selected' : ''}>🎓 Sinh viên</option>
                <option value="teacher" ${u.role === 'teacher' ? 'selected' : ''}>👨‍🏫 Giảng viên</option>
                <option value="admin" ${u.role === 'admin' ? 'selected' : ''}>🛡️ Admin</option>
              </select>
              <button class="btn btn-sm btn-danger" onclick="handleAdminDeleteUser(${u.id}, '${escapeHtml(u.username)}')">🗑️</button>
            </div>
          `}
        </td>
      </tr>
    `;
  }).join('');
}

window.handleAdminChangeRole = async function(userId, newRole) {
  try {
    const res = await API.adminUpdateRole(userId, newRole);
    const roleVN = newRole === 'teacher' ? 'Giảng viên' : (newRole === 'admin' ? 'Admin' : 'Sinh viên');
    window.showToast(`${res.message} (-> ${roleVN})`, 'success');
    loadAdminDashboard();
  } catch (err) {
    window.showToast(err.message, 'error');
    loadAdminDashboard();
  }
};

window.handleAdminDeleteUser = async function(userId, username) {
  if (!(await window.showConfirm(`Bạn có chắc chắn muốn xóa tài khoản "${username}" không?`, { okText: 'Xóa tài khoản', danger: true }))) return;
  try {
    const res = await API.adminDeleteUser(userId);
    window.showToast(res.message || 'Đã xóa tài khoản!', 'success');
    loadAdminDashboard();
  } catch (err) {
    window.showToast(err.message, 'error');
  }
};
