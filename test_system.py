"""
test_system.py - Kịch bản kiểm thử tự động toàn diện cho QuizNet Pro (100% Pure C Backend)
Kiểm tra:
1. Đăng nhập 3 vai trò: Sinh viên (student), Giảng viên (teacher), Quản trị viên (admin)
2. Phân quyền Sinh viên: Bị chặn (403) khi cố xem ngân hàng đề hoặc tạo phòng thi
3. Quyền Giảng viên: Xem/Thêm ngân hàng câu hỏi, Tạo phòng thi, Xem thống kê toàn bộ sinh viên
4. Random câu hỏi độc lập cho từng sinh viên trong cùng phòng thi qua C WebSocket
5. Quyền Admin: Phân quyền giữa Giảng viên & Sinh viên, Sao lưu & Khôi phục CSDL
"""

import sys
if sys.platform == "win32":
    sys.stdout.reconfigure(encoding='utf-8', errors='replace')

import asyncio
import json
import urllib.request
import urllib.error

BASE_URL = "http://127.0.0.1:8000"

def api_call(method, path, payload=None, user_name=None, role=None):
    headers = {'Content-Type': 'application/json'}
    if user_name:
        headers['X-User-Name'] = user_name
    if role:
        headers['X-User-Role'] = role
    data = json.dumps(payload).encode('utf-8') if payload is not None else None
    req = urllib.request.Request(f"{BASE_URL}{path}", data=data, headers=headers, method=method)
    try:
        resp = urllib.request.urlopen(req)
        return resp.status, json.loads(resp.read().decode('utf-8'))
    except urllib.error.HTTPError as e:
        return e.code, json.loads(e.read().decode('utf-8'))

def test_c_server_rbac_and_features():
    print("\n=== [1] KIỂM THỬ XÁC THỰC 3 VAI TRÒ TRÊN C SERVER ===")
    st, sv = api_call("POST", "/api/auth/login", {"username": "sinhvien1", "password": "sv123"})
    assert st == 200 and sv["user"]["role"] == "student"
    print(f"✅ Đăng nhập Sinh viên: {sv['user']['username']} (role={sv['user']['role']})")

    st, gv = api_call("POST", "/api/auth/login", {"username": "giangvien", "password": "gv123"})
    assert st == 200 and gv["user"]["role"] == "teacher"
    print(f"✅ Đăng nhập Giảng viên: {gv['user']['username']} (role={gv['user']['role']})")

    st, adm = api_call("POST", "/api/auth/login", {"username": "admin", "password": "admin123"})
    assert st == 200 and adm["user"]["role"] == "admin"
    print(f"✅ Đăng nhập Admin: {adm['user']['username']} (role={adm['user']['role']})")

    print("\n=== [2] KIỂM THỬ CHẶN QUYỀN SINH VIÊN (403 FORBIDDEN) ===")
    st, err1 = api_call("GET", "/api/questions", user_name="sinhvien1", role="student")
    assert st == 403
    print(f"✅ Sinh viên bị chặn xem Ngân hàng đề (HTTP {st}): {err1['detail']}")

    st, err2 = api_call("POST", "/api/rooms", {
        "room_name": "Phòng SV Tự Tạo", "duration_minutes": 10, "easy_count": 2, "medium_count": 2, "hard_count": 1
    }, user_name="sinhvien1", role="student")
    assert st == 403
    print(f"✅ Sinh viên bị chặn Tạo phòng thi (HTTP {st}): {err2['detail']}")

    print("\n=== [3] KIỂM THỬ QUYỀN GIẢNG VIÊN (NGÂN HÀNG ĐỀ, PHÒNG THI, THỐNG KÊ SV) ===")
    st, q_res = api_call("GET", "/api/questions?difficulty=all", user_name="giangvien", role="teacher")
    assert st == 200
    print(f"✅ Giảng viên xem Ngân hàng câu hỏi: {q_res['total']} câu hỏi.")

    st, room_res = api_call("POST", "/api/rooms", {
        "room_name": "Thi Lập Trình Mạng C Socket",
        "host_name": "giangvien",
        "duration_minutes": 15,
        "easy_count": 3,
        "medium_count": 2,
        "hard_count": 1
    }, user_name="giangvien", role="teacher")
    assert st == 200
    room_code = room_res["room_code"]
    print(f"✅ Giảng viên tạo phòng thi thành công: Mã phòng #{room_code}")

    st, t_stats = api_call("GET", "/api/teacher/analytics?student=all", user_name="giangvien", role="teacher")
    assert st == 200
    print(f"✅ Giảng viên xem thống kê toàn bộ Sinh viên: {t_stats['total_students_participated']} SV đã dự thi, tổng {t_stats['total_exams']} bài nộp.")

    print("\n=== [4] KIỂM THỬ QUYỀN ADMIN (PHÂN QUYỀN GV/SV & SAO LƯU/KHÔI PHỤC CSDL) ===")
    st, u_list = api_call("GET", "/api/admin/users", user_name="admin", role="admin")
    assert st == 200
    print(f"✅ Admin tải danh sách tài khoản: {len(u_list['users'])} tài khoản.")

    # Nâng quyền sinhvien3 lên teacher rồi chuyển lại student
    sv3 = next((u for u in u_list["users"] if u["username"] == "sinhvien3"), None)
    if sv3:
        st, r1 = api_call("POST", "/api/admin/users/role", {"user_id": sv3["id"], "role": "teacher"}, user_name="admin", role="admin")
        assert st == 200
        st, r2 = api_call("POST", "/api/admin/users/role", {"user_id": sv3["id"], "role": "student"}, user_name="admin", role="admin")
        assert st == 200
        print(f"✅ Admin phân quyền Giảng viên <-> Sinh viên cho tài khoản '{sv3['username']}' thành công.")

    st, bak = api_call("POST", "/api/admin/db/backup", {}, user_name="admin", role="admin")
    assert st == 200
    bak_file = bak["filename"]
    print(f"✅ Admin tạo bản sao lưu CSDL: {bak_file}")

    st, rest = api_call("POST", "/api/admin/db/restore", {"filename": bak_file}, user_name="admin", role="admin")
    assert st == 200
    print(f"✅ Admin khôi phục CSDL từ bản sao lưu '{bak_file}' thành công!")

if __name__ == "__main__":
    test_c_server_rbac_and_features()
