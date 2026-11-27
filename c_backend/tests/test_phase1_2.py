import socket
import json
import time
import sqlite3
import os

HOST = "127.0.0.1"
PORT = 9000

class TcpTestClient:
    def __init__(self, name):
        self.name = name
        self.sock = socket.create_connection((HOST, PORT), timeout=3.0)
        self.f = self.sock.makefile("r", encoding="utf-8")
        # Đọc dòng WELCOME ban đầu
        cmd, data = self.recv_msg()
        assert cmd == "WELCOME", f"[{name}] Mong doi WELCOME nhung nhan {cmd}"

    def send_cmd(self, cmd, payload_dict=None):
        payload = json.dumps(payload_dict or {}, ensure_ascii=False)
        self.sock.sendall(f"{cmd}|{payload}\n".encode("utf-8"))

    def recv_msg(self):
        line = self.f.readline()
        if not line:
            return None, None
        cmd, _, body = line.strip().partition("|")
        try:
            return cmd, json.loads(body)
        except Exception:
            return cmd, body

    def close(self):
        self.sock.close()

def run_tests():
    print("=== BAT DAU KIEM THU TU DONG C SERVER (TV1 + CHANG 1 & 2 TV2) ===\n")

    # 1. Test Truyền dòng (Cố tình cắt gói + dính gói TCP)
    c_raw = TcpTestClient("RawStream")
    c_raw.sock.sendall(b"PI")
    time.sleep(0.05)
    c_raw.sock.sendall(b"NG|{}\nPING|{}\n")  # 1 gói bị cắt + 1 gói dính liền
    cmd1, _ = c_raw.recv_msg()
    cmd2, _ = c_raw.recv_msg()
    assert cmd1 == "PONG" and cmd2 == "PONG", "Loi tach dong TCP!"
    print("[PASS] 1. Xu ly phan manh & dinh goi TCP (stream_io.c)")
    c_raw.close()

    # 2. Test Login, RBAC & Filter lớp học (TV1)
    gv = TcpTestClient("GiangVien")
    gv.send_cmd("LOGIN", {"username": "giangvien1", "password": "123"})
    cmd, data = gv.recv_msg()
    assert cmd == "LOGIN_OK" and data["role"] == "teacher"

    gv.send_cmd("GET_STUDENTS_LIST", {"class_name": "D21CQCN01", "course": "K21"})
    cmd, data = gv.recv_msg()
    assert cmd == "STUDENTS_LIST" and data["total"] == 1 and data["students"][0]["username"] == "sinhvien1"
    print("[PASS] 2. Dang nhap GV & Loc danh sach sinh vien theo lop (auth.c)")

    # 3. Test Sinh viên bị chặn xem kho đề & xem danh sách SV (RBAC)
    sv1 = TcpTestClient("SinhVien1")
    sv1.send_cmd("LOGIN", {"username": "sinhvien1", "password": "123"})
    cmd, _ = sv1.recv_msg()
    assert cmd == "LOGIN_OK"

    sv1.send_cmd("GET_QUESTIONS", {"difficulty": "all"})
    cmd, _ = sv1.recv_msg()
    assert cmd == "FORBIDDEN", f"SV van xem duoc de! ({cmd})"

    sv1.send_cmd("GET_STUDENTS_LIST", {})
    cmd, _ = sv1.recv_msg()
    assert cmd == "FORBIDDEN", f"SV van xem duoc DS lop! ({cmd})"
    print("[PASS] 3. Phan quyen RBAC chan Sinh vien xem kho de & DS lop")

    # 4. Test Login trùng lặp (FORCE_LOGOUT) & LOGOUT chủ động
    sv1_dup = TcpTestClient("SV1_Dup")
    sv1_dup.send_cmd("LOGIN", {"username": "sinhvien1", "password": "123"})
    cmd_dup, _ = sv1_dup.recv_msg()
    cmd_old, _ = sv1.recv_msg()
    assert cmd_dup == "LOGIN_OK" and cmd_old == "FORCE_LOGOUT"
    sv1.close()
    sv1 = sv1_dup  # Dùng socket mới của sv1

    sv2 = TcpTestClient("SinhVien2")
    sv2.send_cmd("LOGIN", {"username": "sinhvien2", "password": "123"})
    assert sv2.recv_msg()[0] == "LOGIN_OK"
    print("[PASS] 4. Quan ly phien trung lap (FORCE_LOGOUT)")

    # 5. Test Tạo phòng Exam + Selective Broadcast (Chặng 2 TV2)
    room_name = f"AutoTest_Exam_{int(time.time())}"
    gv.send_cmd("CREATE_ROOM", {
        "room_name": room_name,
        "question_category": "all",
        "duration_minutes": 15,
        "easy_count": 2, "medium_count": 1, "hard_count": 1,
        "started_at": "2026-11-27 20:00:00",
        "ended_at": "2026-11-27 21:00:00",
        "allowed_users": ["sinhvien1"],
        "is_public": 0
    })
    cmd, res_gv = gv.recv_msg()
    assert cmd == "CREATE_ROOM_OK" and res_gv["room_type"] == "exam"
    # Cả gv và sv1 đều nhận được LOBBY_ROOMS_UPDATE
    assert gv.recv_msg()[0] == "LOBBY_ROOMS_UPDATE"
    cmd_sv1, upd_sv1 = sv1.recv_msg()
    assert cmd_sv1 == "LOBBY_ROOMS_UPDATE" and any(r["room_name"] == room_name for r in upd_sv1["rooms"])

    # sv2 không được mời -> gọi LIST_ROOMS không được thấy phòng này
    sv2.send_cmd("LIST_ROOMS", {"room_type": "exam"})
    cmd_sv2, list_sv2 = sv2.recv_msg()
    assert cmd_sv2 == "ROOMS_LIST" and not any(r["room_name"] == room_name for r in list_sv2["rooms"])
    print("[PASS] 5. Tao phong Exam + Selective Broadcast (chi sv1 thay, sv2 khong thay)")

    # 6. Test Tạo phòng Practice riêng tư & Tách biệt 2 danh sách
    prac_name = f"AutoTest_Prac_{int(time.time())}"
    sv1.send_cmd("CREATE_ROOM", {
        "room_name": prac_name,
        "question_category": "all",
        "duration_minutes": 10,
        "easy_count": 1, "medium_count": 1, "hard_count": 0,
        "is_public": 1  # Cố tình gửi is_public=1 để test server tự ép về 0
    })
    cmd, res_p = sv1.recv_msg()
    assert cmd == "CREATE_ROOM_OK" and res_p["room_type"] == "practice"
    assert sv1.recv_msg()[0] == "LOBBY_ROOMS_UPDATE"

    sv2.send_cmd("LIST_ROOMS", {"room_type": "practice"})
    cmd, list_p2 = sv2.recv_msg()
    assert cmd == "ROOMS_LIST" and not any(r["room_name"] == prac_name for r in list_p2["rooms"])

    sv1.send_cmd("LIST_ROOMS", {"room_type": "exam"})
    cmd, list_e1 = sv1.recv_msg()
    assert not any(r["room_name"] == prac_name for r in list_e1["rooms"]), "Phong practice bi lan vao danh sach exam!"
    print("[PASS] 6. Tao phong Practice rieng tu & Tach biet danh sach Exam / Practice")

    # 7. Test kiểm tra thiếu câu hỏi khi tạo phòng
    gv.send_cmd("CREATE_ROOM", {
        "room_name": "Phong Loi Thieu Cau",
        "question_category": "all",
        "duration_minutes": 15,
        "easy_count": 90, "medium_count": 1, "hard_count": 1
    })
    assert gv.recv_msg()[0] == "CREATE_ROOM_ERR"
    print("[PASS] 7. Chan tao phong khi kho khong du so luong cau hoi")

    # 8. Test LOGOUT chủ động
    sv1.send_cmd("LOGOUT", {})
    assert sv1.recv_msg()[0] == "LOGOUT_OK"
    print("[PASS] 8. Dang xuat chu dong (LOGOUT_OK)")

    gv.close(); sv1.close(); sv2.close()
    time.sleep(0.2)

    # 9. Test Logger (Chặng 1 TV2) đã ghi vào file & SQLite chưa
    assert os.path.exists("network.log"), "Khong tim thay file network.log!"
    conn = sqlite3.connect("../quiz_system.db")
    log_cnt = conn.execute("SELECT COUNT(*) FROM activity_logs WHERE event='CREATE_ROOM'").fetchone()[0]
    conn.close()
    assert log_cnt > 0, "activity_logs chua ghi nhan su kien CREATE_ROOM!"
    print("[PASS] 9. Ghi log hoat dong mang ra network.log & SQLite (logger.c)")

    print("\n🎉 TAT CA 9/9 CA KIEM THU TU DONG DEU DAT (PASS)!")

if __name__ == "__main__":
    run_tests()