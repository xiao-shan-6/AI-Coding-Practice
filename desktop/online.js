const crypto = require("node:crypto");
const http = require("node:http");
const os = require("node:os");
const { WebSocket, WebSocketServer } = require("ws");
const { PublicTunnel } = require("./public-tunnel");

function lanAddress() {
  for (const addresses of Object.values(os.networkInterfaces())) {
    for (const address of addresses || []) {
      if (address.family === "IPv4" && !address.internal) {
        return address.address;
      }
    }
  }
  return "127.0.0.1";
}

function sendJson(socket, payload) {
  if (socket && socket.readyState === WebSocket.OPEN) {
    socket.send(JSON.stringify(payload));
  }
}

class OnlineRoomHost {
  constructor({
    getState,
    onEvent,
    usePublicTunnel = false,
    tunnelExecutable = "",
  }) {
    this.getState = getState;
    this.onEvent = onEvent;
    this.usePublicTunnel = usePublicTunnel;
    this.tunnelExecutable = tunnelExecutable;
    this.tunnel = null;
    this.httpServer = null;
    this.webSocketServer = null;
    this.guest = null;
    this.token = "";
    this.roomUrl = "";
    this.hostColor = "white";
    this.guestColor = "black";
    this.moves = [];
    this.state = null;
    this.gameOver = false;
    this.operation = Promise.resolve();
    this.closed = false;
  }

  async start() {
    if (this.closed) {
      throw new Error("房间已关闭。");
    }
    this.token = crypto.randomBytes(5).toString("hex");
    this.httpServer = http.createServer((request, response) => {
      const pathname = new URL(
        request.url || "/",
        "http://localhost",
      ).pathname;
      if (pathname !== `/room/${this.token}`) {
        response.writeHead(404, { "Content-Type": "text/plain; charset=utf-8" });
        response.end("房间地址无效。");
        return;
      }
      response.writeHead(200, {
        "Content-Type": "text/html; charset=utf-8",
        "Cache-Control": "no-store",
      });
      response.end(
        "<!doctype html><meta charset=\"utf-8\"><title>弈境房间</title>" +
          "<body style=\"background:#15120f;color:#f3eadb;font-family:sans-serif;" +
          "display:grid;place-items:center;height:100vh;margin:0\">" +
          "<main style=\"text-align:center\"><h1>弈境房间已建立</h1>" +
          "<p>请打开“弈境国际象棋”，选择“联网对战”，粘贴房间网址加入。</p>" +
          "</main></body>",
      );
    });

    this.webSocketServer = new WebSocketServer({
      noServer: true,
      maxPayload: 16 * 1024,
    });
    this.httpServer.on("upgrade", (request, socket, head) => {
      const pathname = new URL(
        request.url || "/",
        "http://localhost",
      ).pathname;
      if (pathname !== `/room/${this.token}`) {
        socket.destroy();
        return;
      }
      this.webSocketServer.handleUpgrade(
        request,
        socket,
        head,
        (webSocket) => this.webSocketServer.emit("connection", webSocket),
      );
    });
    this.webSocketServer.on("connection", (socket) => {
      if (this.guest && this.guest.readyState === WebSocket.OPEN) {
        socket.close(1013, "房间已有加入者。");
        return;
      }
      this.guest = socket;
      socket.isAlive = true;
      socket.on("pong", () => {
        socket.isAlive = true;
      });
      socket.on("message", (data) => this.handleGuestMessage(data));
      socket.on("close", () => {
        if (this.guest === socket) {
          this.guest = null;
          this.gameOver = true;
          this.emit({
            type: "peerLeft",
            role: "guest",
            message: "对手已离开房间。",
            roomUrl: this.roomUrl,
          });
        }
      });
      socket.on("error", () => {});
      this.emit({ type: "peerJoined", message: "对手已加入房间。" });
      this.enqueue(() => this.startNewGame());
    });

    this.heartbeat = setInterval(() => {
      if (this.guest && this.guest.readyState === WebSocket.OPEN) {
        if (!this.guest.isAlive) {
          this.guest.terminate();
          return;
        }
        this.guest.isAlive = false;
        this.guest.ping();
      }
    }, 25000);
    this.heartbeat.unref?.();

    await new Promise((resolve, reject) => {
      this.httpServer.once("error", reject);
      this.httpServer.listen(
        0,
        this.usePublicTunnel ? "127.0.0.1" : "0.0.0.0",
        resolve,
      );
    });
    const port = this.httpServer.address().port;
    const localOrigin = `http://127.0.0.1:${port}`;
    this.localUrl = `${localOrigin}/room/${this.token}`;
    if (this.usePublicTunnel) {
      this.tunnel = new PublicTunnel({
        executable: this.tunnelExecutable,
        localOrigin,
      });
      const tunnel = await this.tunnel.start();
      this.roomUrl = `${tunnel.origin}/room/${this.token}`;
    } else {
      const host = lanAddress();
      this.roomUrl = `http://${host}:${port}/room/${this.token}`;
    }
    return {
      role: "host",
      token: this.token,
      port,
      roomUrl: this.roomUrl,
      localUrl: this.localUrl,
      publicUrl: this.usePublicTunnel ? this.roomUrl : "",
      hostColor: this.hostColor,
    };
  }

  enqueue(task) {
    const next = this.operation.then(task, task);
    this.operation = next.catch(() => {});
    return next;
  }

  emit(payload) {
    this.onEvent(payload);
    sendJson(this.guest, payload);
  }

  emitToGuest(payload) {
    sendJson(this.guest, payload);
  }

  statePayload() {
    return {
      type: "state",
      state: this.state,
      moves: [...this.moves],
      hostColor: this.hostColor,
      guestColor: this.guestColor,
      roomUrl: this.roomUrl,
      guestConnected:
        Boolean(this.guest) && this.guest.readyState === WebSocket.OPEN,
      canRestart: true,
    };
  }

  async startNewGame() {
    this.state = await this.getState([]);
    this.moves = [];
    this.gameOver = false;
    this.emit(this.statePayload());
  }

  async submitMove(role, move) {
    return this.enqueue(async () => {
      if (!this.guest || this.guest.readyState !== WebSocket.OPEN) {
        return { ok: false, message: "对手尚未加入房间。" };
      }
      if (this.gameOver || !this.state) {
        return { ok: false, message: "对局已经结束。" };
      }
      if (typeof move !== "string" || !/^[a-h][1-8][a-h][1-8][qrbn]?$/.test(move)) {
        return { ok: false, message: "走法格式无效。" };
      }
      const playerColor = role === "host" ? this.hostColor : this.guestColor;
      if (this.state.turn !== playerColor) {
        return { ok: false, message: "还没有轮到你走棋。" };
      }
      if (!this.state.legal.includes(move)) {
        return { ok: false, message: "该走法不合规则。" };
      }
      const nextState = await this.getState([...this.moves, move]);
      this.moves.push(move);
      this.state = nextState;
      this.gameOver = [
        "checkmate",
        "stalemate",
      ].includes(nextState.status) || nextState.status.startsWith("draw_");
      this.emit(this.statePayload());
      return { ok: true };
    });
  }

  async resign(role) {
    return this.enqueue(async () => {
      if (!this.state || this.gameOver) {
        return { ok: false, message: "对局已经结束。" };
      }
      this.gameOver = true;
      const loser = role === "host" ? this.hostColor : this.guestColor;
      const winner = loser === "white" ? "black" : "white";
      this.emit({
        type: "gameover",
        reason: "resign",
        winner,
        loser,
        state: this.state,
        moves: [...this.moves],
      });
      return { ok: true };
    });
  }

  async restart(role) {
    return this.enqueue(async () => {
      if (role !== "host") {
        return { ok: false, message: "只有主机可以重新开始对局。" };
      }
      await this.startNewGame();
      return { ok: true };
    });
  }

  async handleGuestMessage(data) {
    let message;
    try {
      message = JSON.parse(data.toString());
    } catch {
      this.emitToGuest({ type: "onlineError", message: "无法识别房间消息。" });
      return;
    }
    if (message.type === "move") {
      const result = await this.submitMove("guest", message.move);
      if (!result.ok) {
        this.emitToGuest({ type: "onlineError", message: result.message });
      }
    } else if (message.type === "resign") {
      await this.resign("guest");
    } else if (message.type === "restart") {
      this.emitToGuest({
        type: "onlineError",
        message: "只有主机可以重新开始对局。",
      });
    }
  }

  async close() {
    if (this.closed) {
      return;
    }
    this.closed = true;
    clearInterval(this.heartbeat);
    if (this.guest) {
      this.guest.close(1001, "主机已关闭房间。");
      this.guest = null;
    }
    if (this.tunnel) {
      await this.tunnel.close().catch(() => {});
      this.tunnel = null;
    }
    await new Promise((resolve) => {
      if (!this.webSocketServer) {
        resolve();
        return;
      }
      this.webSocketServer.close(() => resolve());
    });
    await new Promise((resolve) => {
      if (!this.httpServer || !this.httpServer.listening) {
        resolve();
        return;
      }
      this.httpServer.close(() => resolve());
    });
  }
}

class OnlineRoomClient {
  constructor({ onEvent }) {
    this.onEvent = onEvent;
    this.socket = null;
    this.connected = false;
    this.closedByUser = false;
  }

  normalizeRoomUrl(input) {
    const text = String(input || "").trim();
    if (!text) {
      throw new Error("请输入房间网址。");
    }
    const withProtocol = /^[a-z]+:\/\//i.test(text)
      ? text
      : `http://${text}`;
    const parsed = new URL(withProtocol);
    if (!["http:", "https:", "ws:", "wss:"].includes(parsed.protocol)) {
      throw new Error("房间网址必须使用 http、https、ws 或 wss。");
    }
    const match = parsed.pathname.match(/^\/room\/([a-f0-9]{10})$/i);
    if (!match) {
      throw new Error("网址不是有效的弈境房间地址。");
    }
    parsed.protocol =
      parsed.protocol === "https:" || parsed.protocol === "wss:"
        ? "wss:"
        : "ws:";
    return {
      webSocketUrl: parsed.toString(),
      roomUrl: withProtocol,
      token: match[1],
    };
  }

  async join(input) {
    const target = this.normalizeRoomUrl(input);
    this.closedByUser = false;
    let lastError = null;
    for (let attempt = 0; attempt < 20; attempt += 1) {
      try {
        return await this.joinAttempt(target);
      } catch (error) {
        lastError = error;
        if (!/ENOTFOUND|EAI_AGAIN|ECONNREFUSED|ETIMEDOUT|请求超时|连接房间超时/i.test(
          error.message,
        )) {
          throw error;
        }
        await new Promise((resolve) => setTimeout(resolve, 1000));
      }
    }
    throw lastError || new Error("无法连接房间。");
  }

  async joinAttempt(target) {
    const socket = new WebSocket(target.webSocketUrl, {
      handshakeTimeout: 8000,
      maxPayload: 16 * 1024,
    });
    this.socket = socket;
    return new Promise((resolve, reject) => {
      let settled = false;
      const timeout = setTimeout(() => {
        if (!settled) {
          settled = true;
          socket.terminate();
          reject(new Error("连接房间超时。"));
        }
      }, 10000);
      socket.on("open", () => {
        this.connected = true;
        sendJson(socket, { type: "join", token: target.token });
        if (!settled) {
          settled = true;
          clearTimeout(timeout);
          resolve({
            role: "guest",
            roomUrl: target.roomUrl,
            token: target.token,
          });
        }
      });
      socket.on("message", (data) => {
        try {
          this.onEvent(JSON.parse(data.toString()));
        } catch {
          this.onEvent({
            type: "onlineError",
            message: "收到无法识别的房间消息。",
          });
        }
      });
      socket.on("error", (error) => {
        if (!settled) {
          settled = true;
          clearTimeout(timeout);
          reject(new Error(`无法连接房间：${error.message}`));
        }
      });
      socket.on("close", () => {
        const wasConnected = this.connected;
        this.connected = false;
        if (!this.closedByUser && wasConnected) {
          this.onEvent({
            type: "peerLeft",
            role: "host",
            message: "主机已关闭房间。",
          });
        }
      });
    });
  }

  send(payload) {
    if (!this.socket || this.socket.readyState !== WebSocket.OPEN) {
      return { ok: false, message: "尚未连接到房间。" };
    }
    sendJson(this.socket, payload);
    return { ok: true };
  }

  close() {
    this.closedByUser = true;
    this.connected = false;
    if (this.socket) {
      this.socket.close(1000, "已离开房间。");
      this.socket = null;
    }
  }
}

module.exports = {
  OnlineRoomHost,
  OnlineRoomClient,
};
