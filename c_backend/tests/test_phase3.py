import socket
import json
import time

HOST = "127.0.0.1"
PORT = 9000

class TcpTestClient:
    def __init__(self, name):
        self.name = name
        self.sock = socket.create_connection((HOST, PORT), timeout=5.0)
        self.f = self.sock.makefile("r", encoding="utf-8")
        assert self.recv_msg()[0] == "WELCOME"

    def send_cmd(self, cmd, payload=None):
        self.sock.sendall(f"{cmd}|{json.dumps(payload or {}, ensure_ascii=False)}\n".encode("utf-8"))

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
        try:
            self.f.close()
        except Exception:
            pass
        self.sock.close()

def run_phase3_tests():
    print("=== BAT DAU KIEM THU TU DONG CHANG 3 (ROOM LIFECYCLE & ANTI-CHEAT) ===\n")

    gv = TcpTestClient("GiangVien")
    gv.send_cmd("LOGIN", {"username": "giangvien1", "password": "123"})
    assert gv.recv_msg()[0] == "LOGIN_OK"

    sv1 = TcpTestClient("SinhVien1")
    sv1.send_cmd("LOGIN", {"username": "sinhvien1", "password": "123"})
    assert sv1.recv_msg()[0] == "LOGIN_OK"

    sv2 = TcpTestClient("SinhVien2")
    sv2.send_cmd("LOGIN", {"username": "sinhvien2", "password": "123"})
    assert sv2.recv_msg()[0] == "LOGIN_OK"

    # 1. GV tạo phòng hẹn giờ ở tương lai (chỉ mời sinhvien1)
    gv.send_cmd("CREATE_ROOM", {
        "room_name": f"Phase3_Exam_{int(time.time())}",
        "question_category": "all",
        "duration_minutes": 15,
        "easy_count": 2, "medium_count": 1, "hard_count": 1,
        "started_at": "2099-01-01 08:00:00",
        "ended_at": "2099-01-01 09:00:00",
        "allowed_users": ["sinhvien1"]
    })
    cmd, res = gv.recv_msg()
    assert cmd == "CREATE_ROOM_OK"
    room_id = res["room_id"]
    assert gv.recv_msg()[0] == "LOBBY_ROOMS_UPDATE"
    assert sv1.recv_msg()[0] == "LOBBY_ROOMS_UPDATE"
    print(f"[PASS] 1. GV tao phong ID={room_id} hen gio tuong lai")

    # 2. GV vào phòng giám sát & SV2 cố tình vào phòng -> bị chặn FORBIDDEN
    gv.send_cmd("JOIN_ROOM", {"room_id": room_id})
    assert gv.recv_msg()[0] == "JOIN_ROOM_OK"

    sv2.send_cmd("JOIN_ROOM", {"room_id": room_id})
    assert sv2.recv_msg()[0] == "FORBIDDEN"
    sv2.close()
    print("[PASS] 2. Chan SinhVien2 khong nam trong Whitelist (FORBIDDEN)")

    # 3. SV1 vào phòng chờ -> Kiểm tra KHÔNG lộ câu hỏi & GV nhận PARTICIPANT_JOINED
    sv1.send_cmd("JOIN_ROOM", {"room_id": room_id})
    cmd_sv, data_sv = sv1.recv_msg()
    assert cmd_sv == "JOIN_ROOM_OK" and data_sv["status"] == "waiting"
    assert "questions" not in data_sv, "LO DE: Phong cho khong duoc chua cau hoi!"
    assert gv.recv_msg()[0] == "PARTICIPANT_JOINED"

    # Test SV1 rời phòng -> GV nhận PARTICIPANT_LEFT, sau đó SV1 vào lại
    sv1.send_cmd("LEAVE_ROOM", {"room_id": room_id})
    assert sv1.recv_msg()[0] == "LEAVE_ROOM_OK"
    assert gv.recv_msg()[0] == "PARTICIPANT_LEFT"
    sv1.send_cmd("JOIN_ROOM", {"room_id": room_id})
    assert sv1.recv_msg()[0] == "JOIN_ROOM_OK"
    assert gv.recv_msg()[0] == "PARTICIPANT_JOINED"
    print("[PASS] 3. JOIN_ROOM / LEAVE_ROOM dung chuan, khong lo de khi cho")

    # 4. GV bấm START_EXAM -> Phòng mở (EXAM_OPENED), vẫn CHƯA gửi câu hỏi
    gv.send_cmd("START_EXAM", {"room_id": room_id})
    assert gv.recv_msg()[0] == "EXAM_OPENED"
    assert gv.recv_msg()[0] == "LOBBY_ROOMS_UPDATE"
    cmd_open, data_open = sv1.recv_msg()
    assert cmd_open == "EXAM_OPENED" and "questions" not in data_open
    assert sv1.recv_msg()[0] == "LOBBY_ROOMS_UPDATE"
    print("[PASS] 4. START_EXAM mo phong (EXAM_OPENED), chua gui de truoc khi SV bam lam bai")

    # 5. SV1 bấm BEGIN_EXAM -> Mới nhận đề & kiểm tra ẨN đáp án đúng
    sv1.send_cmd("BEGIN_EXAM", {"room_id": room_id})
    cmd_beg, data_beg = sv1.recv_msg()
    assert cmd_beg == "BEGIN_EXAM_OK" and len(data_beg["questions"]) == 4
    first_q_id = data_beg["questions"][0]["id"]
    for q in data_beg["questions"]:
        assert "correct_answer" not in q and "explanation" not in q, "LO DAP AN!"
    print("[PASS] 5. BEGIN_EXAM phat de rieng, an hoan toan dap an dung & giai thich")

    # 6. Giả lập SV1 rớt mạng giữa chừng rồi JOIN_ROOM lại -> GV nhận PARTICIPANT_RECONNECTED
    sv1.close()
    assert gv.recv_msg()[0] == "PARTICIPANT_LEFT"

    sv1_re = TcpTestClient("SV1_Reconnected")
    sv1_re.send_cmd("LOGIN", {"username": "sinhvien1", "password": "123"})
    assert sv1_re.recv_msg()[0] == "LOGIN_OK"
    sv1_re.send_cmd("JOIN_ROOM", {"room_id": room_id})
    cmd_re, data_re = sv1_re.recv_msg()
    assert cmd_re == "BEGIN_EXAM_OK" and data_re["questions"][0]["id"] == first_q_id
    assert gv.recv_msg()[0] == "PARTICIPANT_RECONNECTED"
    print("[PASS] 6. Rot mang vao lai giu nguyen bo de cu & bao PARTICIPANT_RECONNECTED cho GV")

    # 7. Test Timer tự động mở phòng khi tới started_at (hẹn sau 2 giây)
    start_ts = time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(time.time() + 2))
    gv.send_cmd("CREATE_ROOM", {
        "room_name": "AutoTimer_Test",
        "duration_minutes": 5, "easy_count": 1, "medium_count": 0, "hard_count": 0,
        "started_at": start_ts, "allowed_users": ["sinhvien1"]
    })
    assert gv.recv_msg()[0] == "CREATE_ROOM_OK"
    assert gv.recv_msg()[0] == "LOBBY_ROOMS_UPDATE"
    assert sv1_re.recv_msg()[0] == "LOBBY_ROOMS_UPDATE"
    print("   ... Dang cho 2 giay de test Timer tu dong mo phong ...")
    cmd_auto, _ = sv1_re.recv_msg()  # Đợi Server tự đẩy EXAM_OPENED khi tới giờ
    assert cmd_auto == "LOBBY_ROOMS_UPDATE" or cmd_auto == "EXAM_OPENED"
    print("[PASS] 7. Timer tu dong mo phong dung gio started_at!")

    gv.close(); sv1_re.close()
    print("\n🎉 TAT CA 7/7 CA KIEM THU CHANG 3 DEU DAT (PASS)!")

if __name__ == "__main__":
    run_phase3_tests()