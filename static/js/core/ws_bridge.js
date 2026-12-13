/**
 * ws_bridge.js - Cầu nối giao thức WebSocket (CMD|JSON_PAYLOAD) tới C Server
 */
const WSBridge = {
  ws: null,
  connectPromise: null,
  pending: [],
  listeners: {},

  connect() {
    if (this.ws && this.ws.readyState === WebSocket.OPEN) {
      return Promise.resolve(this.ws);
    }
    if (this.connectPromise) return this.connectPromise;

    this.connectPromise = new Promise((resolve, reject) => {
      const protocol = window.location.protocol === 'https:' ? 'wss:' : 'ws:';
      const wsUrl = `${protocol}//${window.location.host}/ws`;
      const ws = new WebSocket(wsUrl);
      this.ws = ws;

      ws.onopen = () => {
        console.log('[WS] Da ket noi toi C Server:', wsUrl);
        if (window.updateNetworkStatus) window.updateNetworkStatus(true);
        this.connectPromise = null;
        resolve(ws);
      };

      ws.onmessage = (event) => {
        const raw = String(event.data || '');
        const sepIdx = raw.indexOf('|');
        const cmd = sepIdx >= 0 ? raw.slice(0, sepIdx) : raw;
        const payloadStr = sepIdx >= 0 ? raw.slice(sepIdx + 1) : '{}';

        let data = {};
        try {
          data = JSON.parse(payloadStr);
        } catch (e) {
          data = { raw: payloadStr };
        }
        console.log('[WS RECV]', cmd, data);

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
        if (window.updateNetworkStatus) window.updateNetworkStatus(false);
        this.ws = null;
        this.connectPromise = null;
      };
    });

    return this.connectPromise;
  },

  on(cmd, callback) {
    if (!this.listeners[cmd]) this.listeners[cmd] = [];
    this.listeners[cmd].push(callback);
  },

  async request(cmd, payload = {}, okCmds = [], errCmds = []) {
    const ws = await this.connect();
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
