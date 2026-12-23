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

def run_integration_tests():
    print("=== BAT DAU KIEM THU TICH HOP TOAN DIEN (TV1 + TV2 + TV3) ===\n")

    gv = TcpTestClient("GiangVien")
    gv.send_cmd("LOGIN", {"username": "giangvien1", "password": "123"})
    assert gv.recv_msg()[0] == "LOGIN_OK"

    sv1 = TcpTestClient("SinhVien1")
    sv1.send_cmd("LOGIN", {"username": "sinhvien1", "password": "123"})
    assert sv1.recv_msg()[0] == "LOGIN_OK"

    # 1. GV tạo phòng & vào phòng giám sát
    gv.send_cmd("CREATE_ROOM", {
        "room_name": f"FullTest_{int(time.time())}",
        "question_category": "all",
        "duration_minutes": 15,
        "easy_count": 2, "medium_count": 1, "hard_count": 1,
        "allowed_users": ["sinhvien1"]
    })
    cmd, res = gv.recv_msg()
    assert cmd == "CREATE_ROOM_OK"
    room_id = res["room_id"]
    assert gv.recv_msg()[0] == "LOBBY_ROOMS_UPDATE"
    assert sv1.recv_msg()[0] == "LOBBY_ROOMS_UPDATE"

    gv.send_cmd("JOIN_ROOM", {"room_id": room_id})
    assert gv.recv_msg()[0] == "JOIN_ROOM_OK"

    # 2. SV1 vào phòng chờ & GV mở đề (START_EXAM)
    sv1.send_cmd("JOIN_ROOM", {"room_id": room_id})
    assert sv1.recv_msg()[0] == "JOIN_ROOM_OK"
    assert gv.recv_msg()[0] == "PARTICIPANT_JOINED"

    gv.send_cmd("START_EXAM", {"room_id": room_id})
    assert gv.recv_msg()[0] == "EXAM_OPENED"
    assert gv.recv_msg()[0] == "LOBBY_ROOMS_UPDATE"
    assert sv1.recv_msg()[0] == "EXAM_OPENED"
    assert sv1.recv_msg()[0] == "LOBBY_ROOMS_UPDATE"

    # 3. SV1 bấm BEGIN_EXAM nhận đề (4 câu hỏi)
    sv1.send_cmd("BEGIN_EXAM", {"room_id": room_id})
    cmd, beg = sv1.recv_msg()
    assert cmd == "BEGIN_EXAM_OK" and len(beg["questions"]) == 4
    q1_id = beg["questions"][0]["id"]
    q2_id = beg["questions"][1]["id"]
    print(f"[PASS] 1. Khoi tao phong ID={room_id} va phat de thanh cong (4 cau)")

    # 4. SV1 cập nhật & thay đổi đáp án nhiều lần (UPDATE_ANSWER)
    sv1.send_cmd("UPDATE_ANSWER", {"room_id": room_id, "question_id": q1_id, "answer": "A"})
    cmd, ack = sv1.recv_msg()
    assert cmd == "ANSWER_ACK" and ack["answer"] == "A"

    sv1.send_cmd("UPDATE_ANSWER", {"room_id": room_id, "question_id": q1_id, "answer": "C"})
    cmd, ack2 = sv1.recv_msg()
    assert cmd == "ANSWER_ACK" and ack2["answer"] == "C"

    sv1.send_cmd("UPDATE_ANSWER", {"room_id": room_id, "question_id": q2_id, "answer": "B"})
    assert sv1.recv_msg()[0] == "ANSWER_ACK"
    print("[PASS] 2. UPDATE_ANSWER thay doi dap an realtime thanh cong (ANSWER_ACK)")

    # 5. SV1 chuyển tab -> GV nhận TAB_SWITCH_ALERT
    sv1.send_cmd("TAB_SWITCH", {"room_id": room_id})
    cmd_alert, alert = gv.recv_msg()
    assert cmd_alert == "TAB_SWITCH_ALERT" and alert["username"] == "sinhvien1" and alert["tab_switches"] == 1
    print("[PASS] 3. TAB_SWITCH canh bao gian lan thanh cong toi Giang Vien")

    # 6. SV1 nộp bài sớm (SUBMIT_EXAM) -> Kiểm tra chấm điểm, đúng/sai/chưa làm
    sv1.send_cmd("SUBMIT_EXAM", {"room_id": room_id})
    cmd_sub, sub = sv1.recv_msg()
    assert cmd_sub == "SUBMIT_EXAM_OK"
    assert sub["correct_count"] + sub["wrong_count"] + sub["unanswered_count"] == 4
    assert sub["unanswered_count"] == 2  # Làm 2 câu (q1, q2), bỏ trống 2 câu
    assert len(sub["details"]) == 4 and "correct_answer" in sub["details"][0]
    print(f"[PASS] 4. SUBMIT_EXAM cham diem: {sub['score']} diem ({sub['correct_count']} dung, {sub['wrong_count']} sai, {sub['unanswered_count']} bo trong)")

    # 7. Xem bảng xếp hạng phòng thi (GET_ROOM_RESULTS)
    sv1.send_cmd("GET_ROOM_RESULTS", {"room_id": room_id})
    cmd_res, res_lb = sv1.recv_msg()
    assert cmd_res == "ROOM_RESULTS_OK" and len(res_lb["leaderboard"]) == 1
    assert res_lb["leaderboard"][0]["username"] == "sinhvien1"
    print("[PASS] 5. GET_ROOM_RESULTS tra ve bang xep hang chuan xac")

    # 8. Xem lịch sử & chi tiết bài làm (GET_HISTORY & GET_HISTORY_DETAIL)
    sv1.send_cmd("GET_HISTORY", {"room_type": "all"})
    cmd_h, hist = sv1.recv_msg()
    assert cmd_h == "HISTORY_LIST" and hist["total"] >= 1
    pid = hist["history"][0]["participant_id"]

    sv1.send_cmd("GET_HISTORY_DETAIL", {"participant_id": pid})
    cmd_hd, hdet = sv1.recv_msg()
    assert cmd_hd == "HISTORY_DETAIL" and len(hdet["details"]) == 4
    print(f"[PASS] 6. GET_HISTORY & GET_HISTORY_DETAIL (participant_id={pid})")

    # 9. Xem dữ liệu 3 biểu đồ thống kê (GET_ANALYTICS)
    sv1.send_cmd("GET_ANALYTICS", {})
    cmd_an, ana = sv1.recv_msg()
    assert cmd_an == "ANALYTICS_DATA"
    assert ana["total_exams"] >= 1 and "difficulty_accuracy" in ana and len(ana["score_trend"]) >= 1
    print(f"[PASS] 7. GET_ANALYTICS: {ana['total_exams']} bai thi, TB={ana['avg_score']}, Max={ana['max_score']}, Chinh xac={ana['overall_accuracy']}%")

    gv.close(); sv1.close()
    print("\n🎉 TAT CA 7/7 CA KIEM THU TICH HOP TOAN DIEN (TV1 + TV2 + TV3) DEU PASS!")

if __name__ == "__main__":
    run_integration_tests()