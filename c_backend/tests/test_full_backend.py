import socket
import json
import time
import sys

HOST = "127.0.0.1"
PORT = 9000


class TcpTestClient:
    def __init__(self, name):
        self.name = name
        self.sock = socket.create_connection((HOST, PORT), timeout=5.0)
        self.f = self.sock.makefile("r", encoding="utf-8")
        cmd, _ = self.recv_msg()
        assert cmd == "WELCOME", f"[{self.name}] Expected WELCOME, got {cmd}"

    def send_cmd(self, cmd, payload=None):
        msg = f"{cmd}|{json.dumps(payload or {}, ensure_ascii=False)}\n"
        self.sock.sendall(msg.encode("utf-8"))

    def recv_msg(self):
        line = self.f.readline()
        if not line:
            return None, None
        cmd, _, body = line.strip().partition("|")
        try:
            return cmd, json.loads(body)
        except Exception:
            return cmd, body

    def request(self, cmd, payload=None, expected_cmds=None):
        """Gửi lệnh và đọc cho tới khi nhận được 1 trong các expected_cmds (bỏ qua broadcast async)."""
        self.send_cmd(cmd, payload)
        if not expected_cmds:
            return self.recv_msg()
        while True:
            rcmd, rdata = self.recv_msg()
            if rcmd is None:
                raise AssertionError(f"[{self.name}] Socket closed while waiting for {expected_cmds}")
            if rcmd in expected_cmds:
                return rcmd, rdata
            if rcmd in ("ERROR", "FORBIDDEN", "UNKNOWN_CMD"):
                return rcmd, rdata

    def close(self):
        try:
            self.f.close()
        except Exception:
            pass
        try:
            self.sock.close()
        except Exception:
            pass


def run_all_tests():
    ts = int(time.time())
    print("=== BAT DAU KIEM THU TU DONG TOAN BO BACKEND C ===\n")

    # ------------------------------------------------------------------
    # 1. AUTH: REGISTER -> LOGIN (full_name) -> LOGOUT -> LOGIN
    # ------------------------------------------------------------------
    new_user = f"sv_test_{ts}"
    c_auth = TcpTestClient("AuthTest")
    cmd, res = c_auth.request("REGISTER", {
        "username": new_user,
        "password": "123",
        "full_name": "Nguyen Test Auto",
        "student_code": f"B21AUTO{ts % 10000}",
        "class_name": "D21CQCN01",
        "course": "K21"
    }, ["REGISTER_OK", "REGISTER_ERR"])
    assert cmd == "REGISTER_OK", f"REGISTER failed: {cmd} {res}"

    cmd, res = c_auth.request("LOGIN", {"username": new_user, "password": "123"}, ["LOGIN_OK", "LOGIN_ERR"])
    assert cmd == "LOGIN_OK", f"LOGIN failed: {cmd} {res}"
    assert res.get("full_name") == "Nguyen Test Auto", f"Expected full_name in LOGIN_OK, got {res}"

    cmd, res = c_auth.request("LOGOUT", {}, ["LOGOUT_OK"])
    assert cmd == "LOGOUT_OK", f"LOGOUT failed: {cmd} {res}"
    c_auth.close()
    print(f"[PASS] 1. Auth: REGISTER (profile) + LOGIN (full_name) + LOGOUT ({new_user})")

    # ------------------------------------------------------------------
    # 2. QUESTIONS & PRACTICE RBAC: ADD -> GET -> UPDATE -> DELETE
    # ------------------------------------------------------------------
    sv1 = TcpTestClient("SinhVien1")
    cmd, res = sv1.request("LOGIN", {"username": "sinhvien1", "password": "123"}, ["LOGIN_OK"])
    assert cmd == "LOGIN_OK"

    sv2 = TcpTestClient("SinhVien2")
    cmd, res = sv2.request("LOGIN", {"username": "sinhvien2", "password": "123"}, ["LOGIN_OK"])
    assert cmd == "LOGIN_OK"

    q_marker = f"AutoQ_{ts}"
    cmd, res = sv1.request("ADD_QUESTION", {
        "content": f"{q_marker}: Giao thuc nao chay tren cong 443?",
        "option_a": "HTTP",
        "option_b": "HTTPS",
        "option_c": "FTP",
        "option_d": "SSH",
        "correct_answer": "B",
        "difficulty": "easy",
        "category": "Giao thức Mạng",
        "explanation": "HTTPS dung cong 443",
        "purpose": "exam"  # cố tình gửi 'exam' để kiểm tra backend ép về 'practice'
    }, ["ADD_QUESTION_OK"])
    assert cmd == "ADD_QUESTION_OK", f"SV1 ADD_QUESTION failed: {cmd} {res}"

    # SV1 tìm thấy câu hỏi của mình với purpose = 'practice'
    cmd, res = sv1.request("GET_QUESTIONS", {"difficulty": "all", "category": "all", "search": q_marker}, ["QUESTIONS_LIST"])
    assert cmd == "QUESTIONS_LIST" and len(res.get("questions", [])) == 1, f"SV1 GET_QUESTIONS mismatch: {res}"
    my_q = res["questions"][0]
    assert my_q["purpose"] == "practice", f"Expected forced purpose='practice', got {my_q['purpose']}"
    qid = my_q["id"]

    # SV2 không được thấy hoặc sửa/xóa câu hỏi của SV1
    cmd, res = sv2.request("GET_QUESTIONS", {"difficulty": "all", "category": "all", "search": q_marker}, ["QUESTIONS_LIST"])
    assert cmd == "QUESTIONS_LIST" and len(res.get("questions", [])) == 0, "SV2 khong duoc thay cau hoi cua SV1!"

    cmd, res = sv2.request("UPDATE_QUESTION", {
        "id": qid, "content": "Hack", "option_a": "A", "option_b": "B", "option_c": "C", "option_d": "D",
        "correct_answer": "A", "difficulty": "easy", "category": "Giao thức Mạng", "explanation": ""
    }, ["UPDATE_QUESTION_OK"])
    assert cmd == "FORBIDDEN", f"SV2 phai bi chan UPDATE_QUESTION, got {cmd}"

    # SV1 sửa và xóa câu hỏi của mình
    cmd, res = sv1.request("UPDATE_QUESTION", {
        "id": qid,
        "content": f"{q_marker} (Updated)",
        "option_a": "HTTP", "option_b": "HTTPS", "option_c": "FTP", "option_d": "SSH",
        "correct_answer": "B", "difficulty": "medium", "category": "Giao thức Mạng", "explanation": "Updated"
    }, ["UPDATE_QUESTION_OK"])
    assert cmd == "UPDATE_QUESTION_OK", f"SV1 UPDATE_QUESTION failed: {cmd} {res}"

    cmd, res = sv1.request("DELETE_QUESTION", {"id": qid}, ["DELETE_QUESTION_OK"])
    assert cmd == "DELETE_QUESTION_OK", f"SV1 DELETE_QUESTION failed: {cmd} {res}"
    sv2.close()
    print("[PASS] 2. Questions RBAC: student ADD (forced practice), GET isolated, UPDATE & DELETE")

    # ------------------------------------------------------------------
    # 3. EXAM ROOM LIFECYCLE, PUBLISH, STATS & CLOSE
    # ------------------------------------------------------------------
    gv = TcpTestClient("GiangVien")
    cmd, res = gv.request("LOGIN", {"username": "giangvien1", "password": "123"}, ["LOGIN_OK"])
    assert cmd == "LOGIN_OK"

    cmd, res = gv.request("CREATE_ROOM", {
        "room_name": f"AutoExam_{ts}",
        "room_type": "exam",
        "question_category": "all",
        "duration_minutes": 10,
        "easy_count": 2, "medium_count": 1, "hard_count": 0,
        "allowed_users": ["sinhvien1"]
    }, ["CREATE_ROOM_OK"])
    assert cmd == "CREATE_ROOM_OK", f"CREATE_ROOM failed: {cmd} {res}"
    exam_room_id = res["room_id"]

    cmd, res = gv.request("JOIN_ROOM", {"room_id": exam_room_id}, ["JOIN_ROOM_OK"])
    assert cmd == "JOIN_ROOM_OK"

    cmd, res = sv1.request("JOIN_ROOM", {"room_id": exam_room_id}, ["JOIN_ROOM_OK"])
    assert cmd == "JOIN_ROOM_OK"

    cmd, res = gv.request("START_EXAM", {"room_id": exam_room_id}, ["EXAM_OPENED"])
    assert cmd == "EXAM_OPENED"

    cmd, res = sv1.request("BEGIN_EXAM", {"room_id": exam_room_id}, ["BEGIN_EXAM_OK"])
    assert cmd == "BEGIN_EXAM_OK" and len(res.get("questions", [])) > 0
    first_qid = res["questions"][0]["id"]

    sv1.send_cmd("UPDATE_ANSWER", {"room_id": exam_room_id, "question_id": first_qid, "answer": "A"})

    cmd, res = sv1.request("SUBMIT_EXAM", {"room_id": exam_room_id, "answers": {str(first_qid): "A"}}, ["SUBMIT_EXAM_OK"])
    assert cmd == "SUBMIT_EXAM_OK"

    cmd, res = gv.request("END_EXAM", {"room_id": exam_room_id}, ["END_EXAM_OK"])
    assert cmd == "END_EXAM_OK"

    cmd, res = gv.request("PUBLISH_RESULTS", {"room_id": exam_room_id, "publish_scores": True, "publish_details": True}, ["PUBLISH_RESULTS_OK"])
    assert cmd == "PUBLISH_RESULTS_OK"

    cmd, res = gv.request("GET_ROOM_RESULTS", {"room_id": exam_room_id}, ["ROOM_RESULTS_OK"])
    assert cmd == "ROOM_RESULTS_OK"
    assert "room" in res and "stats" in res and len(res.get("leaderboard", [])) == 1, f"GET_ROOM_RESULTS thieu field: {res}"
    lb_entry = res["leaderboard"][0]
    assert "user_id" in lb_entry and "full_name" in lb_entry and "duration_seconds" in lb_entry and lb_entry.get("is_submitted") == 1

    cmd, res = sv1.request("GET_MY_ROOM_RESULT", {"room_id": exam_room_id}, ["MY_ROOM_RESULT_OK"])
    assert cmd == "MY_ROOM_RESULT_OK" and res.get("scores_published") == 1 and len(res.get("details", [])) > 0

    cmd, res = gv.request("CLOSE_ROOM", {"room_id": exam_room_id}, ["CLOSE_ROOM_OK"])
    assert cmd == "CLOSE_ROOM_OK"
    print(f"[PASS] 3. Exam Lifecycle + Stats + Publish + Close (room_id={exam_room_id})")

    # ------------------------------------------------------------------
    # 4. PRACTICE ROOM FLOW
    # ------------------------------------------------------------------
    cmd, res = sv1.request("CREATE_ROOM", {
        "room_name": f"AutoPractice_{ts}",
        "room_type": "practice",
        "question_category": "all",
        "duration_minutes": 5,
        "easy_count": 2, "medium_count": 0, "hard_count": 0
    }, ["CREATE_ROOM_OK"])
    assert cmd == "CREATE_ROOM_OK"
    pr_room_id = res["room_id"]

    cmd, _ = sv1.request("JOIN_ROOM", {"room_id": pr_room_id}, ["JOIN_ROOM_OK"])
    assert cmd == "JOIN_ROOM_OK"
    cmd, _ = sv1.request("START_EXAM", {"room_id": pr_room_id}, ["EXAM_OPENED"])
    assert cmd == "EXAM_OPENED"
    cmd, res = sv1.request("BEGIN_EXAM", {"room_id": pr_room_id}, ["BEGIN_EXAM_OK"])
    assert cmd == "BEGIN_EXAM_OK" and len(res.get("questions", [])) > 0
    cmd, res = sv1.request("SUBMIT_EXAM", {"room_id": pr_room_id, "answers": {}}, ["SUBMIT_EXAM_OK"])
    assert cmd == "SUBMIT_EXAM_OK"
    print(f"[PASS] 4. Practice Room Flow (room_id={pr_room_id})")

    # ------------------------------------------------------------------
    # 5. ANALYTICS & HISTORY (STUDENT + TEACHER)
    # ------------------------------------------------------------------
    cmd, res = sv1.request("GET_ANALYTICS", {}, ["ANALYTICS_DATA"])
    assert cmd == "ANALYTICS_DATA" and "highest_score" in res and res["total_exams"] >= 1

    cmd, res = sv1.request("GET_HISTORY", {"room_type": "all"}, ["HISTORY_LIST"])
    assert cmd == "HISTORY_LIST" and len(res.get("history", [])) >= 1

    cmd, res = gv.request("GET_TEACHER_ANALYTICS", {"student": "all", "room_type": "all"}, ["TEACHER_ANALYTICS_DATA"])
    assert cmd == "TEACHER_ANALYTICS_DATA"
    assert len(res.get("students_summary", [])) >= 1 and len(res.get("submissions", [])) >= 1
    first_pid = res["submissions"][0]["participant_id"]

    cmd, res = gv.request("GET_HISTORY_DETAIL", {"participant_id": first_pid}, ["HISTORY_DETAIL"])
    assert cmd == "HISTORY_DETAIL" and len(res.get("details", [])) > 0
    print("[PASS] 5. Student & Teacher Analytics + History Detail")

    sv1.close()
    gv.close()
    print("\n=== TAT CA CAC TEST BACKEND DEU PASS! ===")


if __name__ == "__main__":
    try:
        run_all_tests()
    except Exception as exc:
        print(f"\n[FAIL] {exc}")
        sys.exit(1)
