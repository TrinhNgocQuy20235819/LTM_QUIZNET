/**
 * ws_bridge.js - Cầu nối giao thức WebSocket (CMD|JSON_PAYLOAD) tới C Server
 * Hỗ trợ tự động khôi phục phiên đăng nhập khi F5 & xử lý mất kết nối khi đang thi (TV3)
 */
const WSBridge = {
  ws: null,
  connectPromise: null,
  pending: [],
  listeners: {},
  isPageUnloading: false,
  heartbeatTimer: null,

  startHeartbeat(ws) {
    this.stopHeartbeat();
    this.heartbeatTimer = setInterval(() => {
      if (this.ws === ws && ws.readyState === WebSocket.OPEN) {
        try {
          ws.send('PING|{}');
        } catch (_) {}
      }
    }, 15000);
  },

  stopHeartbeat() {
    if (this.heartbeatTimer) {
      clearInterval(this.heartbeatTimer);
      this.heartbeatTimer = null;
    }
  },

  connect(skipAutoAuth = false) {
    if (this.ws && this.ws.readyState === WebSocket.OPEN) {
      return Promise.resolve(this.ws);
    }
    if (this.connectPromise) return this.connectPromise;

    this.connectPromise = new Promise((resolve, reject) => {
      const protocol = window.location.protocol === 'https:' ? 'wss:' : 'ws:';
      const wsUrl = `${protocol}//${window.location.host}/ws`;
      const ws = new WebSocket(wsUrl);
      this.ws = ws;

      ws.onopen = async () => {
        console.log('[WS] Da ket noi toi C Server:', wsUrl);
        if (window.updateNetworkStatus) window.updateNetworkStatus(true);

        // Nếu trình duyệt vừa F5 và đã lưu phiên đăng nhập, tự LOGIN lại cho Socket FD mới
        const credsRaw = !skipAutoAuth ? sessionStorage.getItem('quiz_session_creds') : null;
        if (credsRaw && !ws._authed) {
          try {
            const creds = JSON.parse(credsRaw);
            if (creds && creds.username && creds.password) {
              await new Promise((resAuth) => {
                const timer = setTimeout(resAuth, 4000);
                this.pending.push({
                  okCmds: ['LOGIN_OK'],
                  errCmds: ['LOGIN_ERR'],
                  resolve: () => { ws._authed = true; clearTimeout(timer); resAuth(); },
                  reject: () => { clearTimeout(timer); resAuth(); },
                  timer
                });
                ws.send(`LOGIN|${JSON.stringify({ username: creds.username, password: creds.password })}`);
              });
            }
          } catch (_) {}
        }

        this.connectPromise = null;
        this.startHeartbeat(ws);
        resolve(ws);
      };

      ws.onmessage = (event) => {
        const raw = String(event.data || '');
        const sepIdx = raw.indexOf('|');
        const cmd = sepIdx >= 0 ? raw.slice(0, sepIdx) : raw;
        const payloadStr = sepIdx >= 0 ? raw.slice(sepIdx + 1) : '{}';

        if (cmd === 'PONG') {
          if (window.updateNetworkStatus) window.updateNetworkStatus(true);
          return;
        }

        let data = {};
        try {
          data = JSON.parse(payloadStr);
        } catch (e) {
          data = { raw: payloadStr };
        }
        console.log('[WS RECV]', cmd, data);

        if (cmd === 'LOGIN_OK') ws._authed = true;
        if (cmd === 'FORCE_LOGOUT') {
          ws._forcedLogout = true;
          sessionStorage.removeItem('quiz_session_creds');
          sessionStorage.removeItem('active_exam_room');
        }

        // 1. Khớp với request đang chờ Promise (RPC)
        for (let i = 0; i < this.pending.length; i++) {
          const req = this.pending[i];
          if (req.okCmds.includes(cmd)) {
            this.pending.splice(i, 1);
            clearTimeout(req.timer);
            req.resolve(data, cmd);
            return;
          }
          if (req.errCmds.includes(cmd) || cmd === 'ERROR' || cmd === 'FORBIDDEN' || cmd === 'UNAUTHORIZED') {
            this.pending.splice(i, 1);
            clearTimeout(req.timer);
            req.reject(new Error(data.message || data.detail || `Loi tu server (${cmd})`));
            return;
          }
        }

        // 2. Đẩy các sự kiện Broadcast / Real-time tới các màn hình đăng ký
        if (this.listeners[cmd]) {
          this.listeners[cmd].forEach((cb) => cb(data, cmd));
        }
      };

      ws.onerror = (err) => {
        console.error('[WS ERROR]', err);
        if (window.updateNetworkStatus) window.updateNetworkStatus(false);
        this.connectPromise = null;
        reject(new Error('Khong the ket noi WebSocket toi C Server'));
      };

      ws.onclose = () => {
        console.warn('[WS] Mat ket noi toi C Server');
        this.stopHeartbeat();
        if (window.updateNetworkStatus) window.updateNetworkStatus(false);
        this.ws = null;
        this.connectPromise = null;

        while (this.pending.length > 0) {
          const req = this.pending.shift();
          clearTimeout(req.timer);
          req.reject(new Error('Mat ket noi WebSocket toi C Server'));
        }

        if (this.isPageUnloading || ws._forcedLogout) return;

        // Nếu mất kết nối thật trong lúc đang thi phòng -> dừng đồng hồ, thoát Fullscreen và đưa về màn hình chờ
        if (sessionStorage.getItem('active_exam_room')) {
          if (typeof examEngine !== 'undefined') {
            if (typeof examEngine.stopTimer === 'function') examEngine.stopTimer();
            if (typeof examEngine.exitExamFocusMode === 'function') examEngine.exitExamFocusMode();
          }
          document.querySelectorAll('.tab-pane').forEach((el) => el.classList.remove('active'));
          const waitView = document.getElementById('view-room-lobby');
          if (waitView) waitView.classList.add('active');
          if (window.showToast) {
            window.showToast('Mất kết nối tới phòng thi! Bạn đã được đưa về màn hình chờ.', 'warning');
          }
        }
      };
    });

    return this.connectPromise;
  },

  on(cmd, callback) {
    if (!this.listeners[cmd]) this.listeners[cmd] = [];
    this.listeners[cmd].push(callback);
  },

  async request(cmd, payload = {}, okCmds = [], errCmds = []) {
    const skipAutoAuth = (cmd === 'LOGIN' || cmd === 'REGISTER');
    const ws = await this.connect(skipAutoAuth);
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        const idx = this.pending.findIndex((p) => p.timer === timer);
        if (idx >= 0) this.pending.splice(idx, 1);
        reject(new Error(`Qua thoi gian cho phan hoi cho lenh ${cmd}`));
      }, 10000);

      this.pending.push({ okCmds, errCmds, resolve, reject, timer });
      const msg = `${cmd}|${JSON.stringify(payload)}`;
      console.log('[WS SEND]', msg);
      ws.send(msg);
    });
  }
};

window.addEventListener('beforeunload', () => {
  WSBridge.isPageUnloading = true;
});
window.addEventListener('pagehide', () => {
  WSBridge.isPageUnloading = true;
});
