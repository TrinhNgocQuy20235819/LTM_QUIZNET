/**
 * question_bank.js - Ngân hàng câu hỏi & Thêm câu hỏi mới (chỉ Giảng viên)
 */

function refreshCategorySelects() {
  API.getCategories('all').then(res => {
    const cats = res.categories || [];
    const opts = cats.map(c => `<option value="${escapeHtml(c)}">${escapeHtml(c)}</option>`).join('');
    const filterCat = document.getElementById('filter-bank-cat');
    if (filterCat) {
      const prev = filterCat.value;
      filterCat.innerHTML = '<option value="all">Tất cả chủ đề</option>' + opts;
      if (prev && (prev === 'all' || cats.includes(prev))) filterCat.value = prev;
    }
    const datalist = document.getElementById('category-suggestions-list');
    if (datalist) datalist.innerHTML = opts;
  });

  API.getCategories('practice').then(res => {
    const cats = res.categories || [];
    const opts = cats.map(c => `<option value="${escapeHtml(c)}">${escapeHtml(c)}</option>`).join('');
    const practiceSelect = document.getElementById('practice-category-select');
    const prQFilterCat = document.getElementById('pr-q-filter-cat');
    if (practiceSelect) practiceSelect.innerHTML = '<option value="all">Tất cả chủ đề</option>' + opts;
    if (prQFilterCat) {
      const prevPr = prQFilterCat.value;
      prQFilterCat.innerHTML = '<option value="all">Tất cả chủ đề</option>' + opts;
      if (prevPr && (prevPr === 'all' || cats.includes(prevPr))) prQFilterCat.value = prevPr;
    }
  });
}

window.openQuestionModal = function(mode = 'add', payload = null) {
  const modal = document.getElementById('modal-add-question');
  const form = document.getElementById('form-add-question');
  const titleEl = document.getElementById('modal-question-title');
  const submitBtn = document.getElementById('btn-save-question');
  if (!modal || !form) return;

  refreshCategorySelects();

  if (mode === 'edit' && payload) {
    window.appState.editingQuestionId = payload.id;
    window.appState.addQuestionPurpose = payload.purpose || (window.appState.role === 'teacher' ? 'exam' : 'practice');
    if (titleEl) titleEl.textContent = `✏️ Chỉnh Sửa Câu Hỏi #${payload.id}`;
    if (submitBtn) submitBtn.textContent = '💾 Lưu Thay Đổi';

    document.getElementById('new-q-content').value = payload.content || '';
    document.getElementById('new-q-opt-a').value = payload.option_a || '';
    document.getElementById('new-q-opt-b').value = payload.option_b || '';
    document.getElementById('new-q-opt-c').value = payload.option_c || '';
    document.getElementById('new-q-opt-d').value = payload.option_d || '';
    document.getElementById('new-q-correct').value = payload.correct_answer || 'A';
    document.getElementById('new-q-diff').value = payload.difficulty || 'medium';
    document.getElementById('new-q-explain').value = payload.explanation || '';

    const catInput = document.getElementById('new-q-category');
    if (catInput) catInput.value = payload.category || '';
  } else {
    form.reset();
    window.appState.editingQuestionId = null;
    window.appState.addQuestionPurpose = typeof payload === 'string' ? payload : 'exam';
    if (titleEl) {
      titleEl.textContent = window.appState.addQuestionPurpose === 'practice'
        ? '➕ Thêm Câu Hỏi Luyện Tập Cá Nhân'
        : '➕ Thêm Câu Hỏi Mới Vào Ngân Hàng Đề';
    }
    if (submitBtn) submitBtn.textContent = 'Lưu Câu Hỏi';
  }

  modal.classList.add('active');
};

function initQuestionBankTab() {
  document.getElementById('filter-bank-diff')?.addEventListener('change', loadQuestionsBank);
  document.getElementById('filter-bank-cat')?.addEventListener('change', loadQuestionsBank);
  document.getElementById('input-bank-search')?.addEventListener('input', debounce(loadQuestionsBank, 300));

  document.getElementById('btn-open-add-question')?.addEventListener('click', () => {
    if (window.appState.role !== 'teacher') {
      window.showToast('Chỉ Giảng viên mới có quyền thêm câu hỏi!', 'error');
      return;
    }
    window.openQuestionModal('add', 'exam');
  });

  initImportQuestionsModal();

  document.getElementById('form-add-question')?.addEventListener('submit', async (e) => {
    e.preventDefault();
    const editingId = window.appState.editingQuestionId;
    const purpose = window.appState.addQuestionPurpose || (window.appState.role === 'teacher' ? 'exam' : 'practice');
    const data = {
      content: document.getElementById('new-q-content').value.trim(),
      option_a: document.getElementById('new-q-opt-a').value.trim(),
      option_b: document.getElementById('new-q-opt-b').value.trim(),
      option_c: document.getElementById('new-q-opt-c').value.trim(),
      option_d: document.getElementById('new-q-opt-d').value.trim(),
      correct_answer: document.getElementById('new-q-correct').value,
      difficulty: document.getElementById('new-q-diff').value,
      category: document.getElementById('new-q-category').value,
      explanation: document.getElementById('new-q-explain').value.trim(),
      purpose
    };

    try {
      if (editingId) {
        await API.updateQuestion({ id: editingId, ...data });
        window.showToast(`Đã cập nhật câu hỏi #${editingId}!`, 'success');
      } else {
        await API.addQuestion(data);
        window.showToast(
          purpose === 'practice'
            ? 'Đã thêm câu hỏi luyện tập mới!'
            : 'Đã thêm câu hỏi mới vào ngân hàng đề!',
          'success'
        );
      }
      window.appState.editingQuestionId = null;
      document.getElementById('modal-add-question')?.classList.remove('active');
      document.getElementById('form-add-question')?.reset();
      refreshCategorySelects();
      if (window.appState.activeTab === 'practice' && typeof loadPracticeQuestions === 'function') {
        loadPracticeQuestions();
      } else {
        loadQuestionsBank();
      }
    } catch (err) {
      window.showToast((editingId ? 'Lỗi cập nhật câu hỏi: ' : 'Lỗi thêm câu hỏi: ') + err.message, 'error');
    }
  });
}

async function loadQuestionsBank() {
  if (window.appState.role !== 'teacher') {
    return;
  }
  const diff = document.getElementById('filter-bank-diff')?.value || 'all';
  const cat = document.getElementById('filter-bank-cat')?.value || 'all';
  const search = document.getElementById('input-bank-search')?.value || '';

  try {
    const res = await API.getQuestions(diff, cat, search);
    renderQuestionsBank(res.questions || []);
  } catch (err) {
    window.showToast(err.message, 'error');
  }
}

function renderQuestionsBank(questions) {
  const listContainer = document.getElementById('question-bank-list');
  const countEl = document.getElementById('bank-total-count');
  if (countEl) countEl.textContent = `${questions.length} câu hỏi`;
  if (!listContainer) return;

  window.appState.bankQuestionsMap = {};
  (questions || []).forEach((q) => {
    window.appState.bankQuestionsMap[q.id] = q;
  });

  if (questions.length === 0) {
    listContainer.innerHTML = `<div style="text-align:center; padding:3rem; color:var(--text-muted);">Không tìm thấy câu hỏi nào.</div>`;
    return;
  }

  listContainer.innerHTML = questions.map((q, idx) => {
    const diffBadge = `<span class="diff-badge diff-${q.difficulty}">` +
      (q.difficulty === 'easy' ? 'Dễ' : (q.difficulty === 'hard' ? 'Khó' : 'Trung bình')) + `</span>`;

    return `
      <div class="question-card-main" style="margin-bottom:1.5rem; padding:1.5rem;">
        <div style="display:flex; justify-content:space-between; align-items:center; margin-bottom:0.75rem;">
          <div style="display:flex; align-items:center; gap:0.5rem;">
            <span class="question-badge-num">#${idx + 1}</span>
            ${diffBadge}
            <span style="font-size:0.8rem; color:var(--text-dim);">${escapeHtml(q.category)}</span>
          </div>
          <div style="display:flex; align-items:center; gap:0.5rem;">
            <span style="font-size:0.8rem; color:var(--text-muted); font-family:var(--font-mono); margin-right:0.25rem;">ID: ${q.id}</span>
            <button type="button" class="btn btn-sm btn-secondary" onclick="handleEditQuestion(${q.id})">✏️ Sửa</button>
            <button type="button" class="btn btn-sm btn-danger" onclick="handleDeleteQuestion(${q.id})">🗑️ Xóa</button>
          </div>
        </div>

        <div style="font-size:1.05rem; font-weight:600; color:#fff; margin-bottom:1rem;">
          ${escapeHtml(q.content)}
        </div>

        <div style="display:grid; grid-template-columns:1fr 1fr; gap:0.6rem; margin-bottom:1rem;">
          <div class="option-item ${q.correct_answer === 'A' ? 'selected' : ''}" style="padding:0.65rem 1rem;">
            <div class="option-letter-circle" style="width:26px; height:26px; font-size:0.8rem;">A</div>
            <div class="option-label-text" style="font-size:0.9rem;">${escapeHtml(q.option_a)}</div>
          </div>
          <div class="option-item ${q.correct_answer === 'B' ? 'selected' : ''}" style="padding:0.65rem 1rem;">
            <div class="option-letter-circle" style="width:26px; height:26px; font-size:0.8rem;">B</div>
            <div class="option-label-text" style="font-size:0.9rem;">${escapeHtml(q.option_b)}</div>
          </div>
          <div class="option-item ${q.correct_answer === 'C' ? 'selected' : ''}" style="padding:0.65rem 1rem;">
            <div class="option-letter-circle" style="width:26px; height:26px; font-size:0.8rem;">C</div>
            <div class="option-label-text" style="font-size:0.9rem;">${escapeHtml(q.option_c)}</div>
          </div>
          <div class="option-item ${q.correct_answer === 'D' ? 'selected' : ''}" style="padding:0.65rem 1rem;">
            <div class="option-letter-circle" style="width:26px; height:26px; font-size:0.8rem;">D</div>
            <div class="option-label-text" style="font-size:0.9rem;">${escapeHtml(q.option_d)}</div>
          </div>
        </div>

        ${q.explanation ? `
          <div style="background:rgba(0,0,0,0.25); border-left:3px solid var(--primary); padding:0.65rem 1rem; border-radius:0 var(--radius-sm) var(--radius-sm) 0; font-size:0.85rem; color:var(--text-muted);">
            💡 <strong>Giải thích:</strong> ${escapeHtml(q.explanation)}
          </div>
        ` : ''}
      </div>
    `;
  }).join('');
}

window.handleEditQuestion = function(questionId) {
  const q = window.appState.bankQuestionsMap?.[questionId];
  if (!q) {
    window.showToast('Không tìm thấy dữ liệu câu hỏi!', 'error');
    return;
  }
  window.openQuestionModal('edit', q);
};

window.handleDeleteQuestion = async function(questionId) {
  if (!(await window.showConfirm(`Bạn có chắc chắn muốn xóa câu hỏi ID #${questionId} không?`, { okText: 'Xóa', danger: true }))) return;
  try {
    await API.deleteQuestion(questionId);
    window.showToast(`Đã xóa câu hỏi #${questionId}`, 'success');
    refreshCategorySelects();
    if (window.appState.activeTab === 'practice' && typeof loadPracticeQuestions === 'function') {
      loadPracticeQuestions();
    } else {
      loadQuestionsBank();
    }
  } catch (err) {
    window.showToast(err.message, 'error');
  }
};

function parseCsvRows(text) {
  const rows = [];
  let row = [], cell = '', inQuotes = false;
  const s = text.replace(/^\uFEFF/, '');
  for (let i = 0; i < s.length; i++) {
    const ch = s[i];
    if (inQuotes) {
      if (ch === '"' && s[i + 1] === '"') { cell += '"'; i++; }
      else if (ch === '"') inQuotes = false;
      else cell += ch;
    } else if (ch === '"') {
      inQuotes = true;
    } else if (ch === ',') {
      row.push(cell.trim()); cell = '';
    } else if (ch === '\n' || ch === '\r') {
      if (ch === '\r' && s[i + 1] === '\n') i++;
      row.push(cell.trim());
      if (row.some(Boolean)) rows.push(row);
      row = []; cell = '';
    } else {
      cell += ch;
    }
  }
  if (cell.length > 0 || row.length > 0) {
    row.push(cell.trim());
    if (row.some(Boolean)) rows.push(row);
  }
  return rows;
}

function downloadSampleFile(filename, content, mime) {
  const blob = new Blob([content], { type: mime });
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url; a.download = filename;
  document.body.appendChild(a); a.click(); a.remove();
  URL.revokeObjectURL(url);
}

function initImportQuestionsModal() {
  let parsedQuestions = [];
  const fileInput = document.getElementById('import-q-file');
  const preview = document.getElementById('import-q-preview');
  const confirmBtn = document.getElementById('btn-confirm-import-q');

  document.getElementById('btn-open-import-questions')?.addEventListener('click', () => {
    if (window.appState.role !== 'teacher') {
      window.showToast('Chỉ Giảng viên mới có quyền import ngân hàng đề!', 'error');
      return;
    }
    parsedQuestions = [];
    if (fileInput) fileInput.value = '';
    if (confirmBtn) confirmBtn.disabled = true;
    if (preview) preview.textContent = 'Chưa chọn tệp nào (.json hoặc .csv UTF-8).';
    document.getElementById('modal-import-questions')?.classList.add('active');
  });

  document.getElementById('btn-download-sample-json')?.addEventListener('click', () => {
    const sample = JSON.stringify([
      {
        content: 'Giao thức nào hoạt động ở tầng Giao vận không kết nối?',
        option_a: 'TCP', option_b: 'UDP', option_c: 'HTTP', option_d: 'DNS',
        correct_answer: 'B', difficulty: 'easy', category: 'Giao thức Mạng',
        explanation: 'UDP truyền không kết nối nên độ trễ thấp.'
      }
    ], null, 2);
    downloadSampleFile('mau_cau_hoi.json', sample, 'application/json');
  });

  document.getElementById('btn-download-sample-csv')?.addEventListener('click', () => {
    const csv = 'content,option_a,option_b,option_c,option_d,correct_answer,difficulty,category,explanation\n' +
      '"Cổng mặc định của SSH là cổng nào?","21","22","23","25","B","easy","Giao thức Ứng dụng","SSH dùng cổng 22"\n';
    downloadSampleFile('mau_cau_hoi.csv', '\uFEFF' + csv, 'text/csv;charset=utf-8');
  });

  fileInput?.addEventListener('change', async () => {
    parsedQuestions = [];
    if (confirmBtn) confirmBtn.disabled = true;
    const file = fileInput.files?.[0];
    if (!file) return;
    try {
      const text = await file.text();
      if (file.name.toLowerCase().endsWith('.json')) {
        const obj = JSON.parse(text);
        parsedQuestions = Array.isArray(obj) ? obj : (Array.isArray(obj?.questions) ? obj.questions : []);
      } else {
        const rows = parseCsvRows(text);
        if (rows.length >= 2) {
          const headers = rows[0].map(h => h.toLowerCase());
          for (let i = 1; i < rows.length; i++) {
            const item = {};
            headers.forEach((h, idx) => { item[h] = rows[i][idx] || ''; });
            parsedQuestions.push(item);
          }
        }
      }
      const validCount = parsedQuestions.filter(q => q.content && q.option_a && q.option_b && q.option_c && q.option_d && q.correct_answer).length;
      if (preview) {
        preview.innerHTML = validCount > 0
          ? `<span style="color:#10b981; font-weight:700;">✅ Đọc được ${validCount}/${parsedQuestions.length} câu hỏi hợp lệ từ "${escapeHtml(file.name)}".</span>`
          : `<span style="color:#ef4444;">❌ Không tìm thấy câu hỏi hợp lệ nào trong tệp!</span>`;
      }
      if (confirmBtn) confirmBtn.disabled = (validCount === 0);
    } catch (err) {
      if (preview) preview.innerHTML = `<span style="color:#ef4444;">❌ Lỗi đọc tệp: ${escapeHtml(err.message)}</span>`;
    }
  });

  confirmBtn?.addEventListener('click', async () => {
    if (parsedQuestions.length === 0) return;
    try {
      const res = await API.importQuestions(parsedQuestions);
      document.getElementById('modal-import-questions')?.classList.remove('active');
      window.showToast(res.message || `Đã import ${res.imported || 0} câu hỏi!`, 'success');
      refreshCategorySelects();
      loadQuestionsBank();
    } catch (err) {
      window.showToast('Lỗi import: ' + err.message, 'error');
    }
  });
}
