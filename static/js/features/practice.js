/**
 * practice.js - Chế độ Luyện Tập tự do
 */

function initPracticeTab() {
  refreshCategorySelects();

  const startBtn = document.getElementById('btn-start-practice');
  if (startBtn) {
    startBtn.addEventListener('click', async () => {
      const duration = parseInt(document.getElementById('practice-duration').value) || 10;
      const easy = parseInt(document.getElementById('practice-easy').value) || 0;
      const medium = parseInt(document.getElementById('practice-medium').value) || 0;
      const hard = parseInt(document.getElementById('practice-hard').value) || 0;
      const category = document.getElementById('practice-category-select')?.value || 'all';

      if (easy + medium + hard <= 0) {
        window.showToast('Vui lòng chọn ít nhất 1 câu hỏi!', 'warning');
        return;
      }

      startBtn.disabled = true;
      startBtn.textContent = 'Đang tải đề thi...';

      try {
        const res = await API.startPractice({
          user_name: window.appState.userName,
          duration_minutes: duration,
          easy_count: easy,
          medium_count: medium,
          hard_count: hard,
          category: category
        });

        if (res.questions && res.questions.length > 0) {
          examEngine.initExam({
            mode: 'practice',
            questions: res.questions,
            durationSeconds: res.duration_seconds || (res.duration_minutes || duration) * 60
          });
        }
      } catch (err) {
        window.showToast('Lỗi tạo bài luyện tập: ' + err.message, 'error');
      } finally {
        startBtn.disabled = false;
        startBtn.textContent = '🚀 Bắt Đầu Luyện Tập Ngay';
      }
    });
  }

  document.getElementById('btn-view-practice-details')?.addEventListener('click', () => {
    document.getElementById('modal-practice-result')?.classList.remove('active');
    if (examEngine.lastResultDetails) {
      showExamDetailsModal('Chi tiết bài thi luyện tập', examEngine.lastResultDetails);
    }
  });
}
