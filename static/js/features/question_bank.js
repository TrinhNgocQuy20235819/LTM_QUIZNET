/**
 * question_bank.js - Ngân hàng câu hỏi & Thêm câu hỏi mới (chỉ Giảng viên)
 */

function refreshCategorySelects() {
  API.getCategories().then(res => {
    if (!res.categories) return;
    const opts = res.categories.map(c => `<option value="${escapeHtml(c)}">${escapeHtml(c)}</option>`).join('');
    const practiceSelect = document.getElementById('practice-category-select');
    const prQFilterCat = document.getElementById('pr-q-filter-cat');
    const filterCat = document.getElementById('filter-bank-cat');
    const modalCat = document.getElementById('new-q-category');
    if (practiceSelect) practiceSelect.innerHTML = '<option value="all">Tất cả chủ đề</option>' + opts;
    if (prQFilterCat) prQFilterCat.innerHTML = '<option value="all">Tất cả chủ đề</option>' + opts;
    if (filterCat) filterCat.innerHTML = '<option value="all">Tất cả chủ đề</option>' + opts;
    if (modalCat && opts.length > 0) modalCat.innerHTML = opts;
  });
}

function initQuestionBankTab() {
  document.getElementById('filter-bank-diff')?.addEventListener('change', loadQuestionsBank);
  document.getElementById('filter-bank-cat')?.addEventListener('change', loadQuestionsBank);
  document.getElementById('input-bank-search')?.addEventListener('input', debounce(loadQuestionsBank, 300));

  document.getElementById('btn-open-add-question')?.addEventListener('click', () => {
    if (window.appState.role !== 'teacher') {
      window.showToast('Chỉ Giảng viên mới có quyền thêm câu hỏi!', 'error');
      return;
    }
    window.appState.addQuestionPurpose = 'exam';
    document.getElementById('modal-add-question')?.classList.add('active');
  });

  document.getElementById('form-add-question')?.addEventListener('submit', async (e) => {
    e.preventDefault();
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
      await API.addQuestion(data);
      document.getElementById('modal-add-question')?.classList.remove('active');
      document.getElementById('form-add-question')?.reset();
      window.showToast(
        purpose === 'practice'
          ? 'Đã thêm câu hỏi luyện tập mới!'
          : 'Đã thêm câu hỏi mới vào ngân hàng đề!',
        'success'
      );
      refreshCategorySelects();
      if (window.appState.activeTab === 'practice' && typeof loadPracticeQuestions === 'function') {
        loadPracticeQuestions();
      } else {
        loadQuestionsBank();
      }
    } catch (err) {
      window.showToast('Lỗi thêm câu hỏi: ' + err.message, 'error');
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
          <div style="display:flex; align-items:center; gap:0.75rem;">
            <span style="font-size:0.8rem; color:var(--text-muted); font-family:var(--font-mono);">ID: ${q.id}</span>
            <button class="btn btn-sm btn-danger" onclick="handleDeleteQuestion(${q.id})">🗑️ Xóa</button>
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

window.handleDeleteQuestion = async function(questionId) {
  if (!(await window.showConfirm(`Bạn có chắc chắn muốn xóa câu hỏi ID #${questionId} khỏi ngân hàng đề không?`, { okText: 'Xóa', danger: true }))) return;
  try {
    await API.deleteQuestion(questionId);
    window.showToast(`Đã xóa câu hỏi #${questionId}`, 'success');
    loadQuestionsBank();
  } catch (err) {
    window.showToast(err.message, 'error');
  }
};
