const { spawn } = require("node:child_process");
const path = require("node:path");
const { OnlineRoomClient, OnlineRoomHost } = require("../desktop/online");

const root = path.resolve(__dirname, "..");
const enginePath = path.join(root, "build", "chess.exe");
const useTunnel = process.argv.includes("--tunnel");
const engine = spawn(enginePath, ["--uci"], {
  cwd: path.dirname(enginePath),
  stdio: ["pipe", "pipe", "pipe"],
  windowsHide: true,
});

let engineBuffer = "";
let pendingState = null;

engine.stdout.setEncoding("utf8");
engine.stdout.on("data", (chunk) => {
  engineBuffer += chunk;
  let newline = engineBuffer.indexOf("\n");
  while (newline >= 0) {
    const line = engineBuffer.slice(0, newline).replace(/\r$/, "");
    engineBuffer = engineBuffer.slice(newline + 1);
    if (line.startsWith("appstate ") && pendingState) {
      const request = pendingState;
      pendingState = null;
      clearTimeout(request.timer);
      request.resolve(JSON.parse(line.slice("appstate ".length)));
    }
    newline = engineBuffer.indexOf("\n");
  }
});

function getState(moves) {
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => {
      pendingState = null;
      reject(new Error("引擎状态响应超时。"));
    }, 5000);
    pendingState = { resolve, reject, timer };
    const moveText = moves.length ? ` moves ${moves.join(" ")}` : "";
    engine.stdin.write(`position startpos${moveText}\nappstate\n`);
  });
}

const sleep = (milliseconds) =>
  new Promise((resolve) => setTimeout(resolve, milliseconds));

async function waitFor(predicate, timeout = 5000) {
  const started = Date.now();
  while (Date.now() - started < timeout) {
    const value = predicate();
    if (value) {
      return value;
    }
    await sleep(40);
  }
  throw new Error("等待联网房间事件超时。");
}

async function run() {
  const hostEvents = [];
  const guestEvents = [];
  const host = new OnlineRoomHost({
    getState,
    onEvent: (event) => hostEvents.push(event),
    usePublicTunnel: useTunnel,
    tunnelExecutable: path.join(
      root,
      "runtime",
      "tunnel",
      "cloudflared.exe",
    ),
  });
  const guest = new OnlineRoomClient({
    onEvent: (event) => guestEvents.push(event),
  });

  try {
    const room = await host.start();
    const joined = await guest.join(
      useTunnel ? room.publicUrl : room.localUrl,
    );
    await waitFor(() =>
      guestEvents.find(
        (event) => event.type === "state" && event.moves.length === 0,
      ),
    );

    const hostMove = await host.submitMove("host", "e2e4");
    if (!hostMove.ok) {
      throw new Error(hostMove.message);
    }
    await waitFor(() =>
      guestEvents.find(
        (event) =>
          event.type === "state" &&
          event.moves.length === 1 &&
          event.moves[0] === "e2e4",
      ),
    );

    guest.send({ type: "move", move: "e7e5" });
    const synchronized = await waitFor(() =>
      hostEvents.find(
        (event) =>
          event.type === "state" &&
          event.moves.length === 2 &&
          event.moves[1] === "e7e5",
      ),
    );

    await host.resign("host");
    const gameOver = await waitFor(() =>
      guestEvents.find(
        (event) => event.type === "gameover" && event.reason === "resign",
      ),
    );

    const result = {
      passed:
        room.role === "host" &&
        joined.role === "guest" &&
        synchronized.state.fen.includes(" w ") &&
        gameOver.winner === "black" &&
        gameOver.loser === "white",
      roomUrl: room.roomUrl,
      tunneled: useTunnel,
      moves: synchronized.moves,
      resignWinner: gameOver.winner,
    };
    console.log(JSON.stringify(result, null, 2));
    if (!result.passed) {
      process.exitCode = 1;
    }
  } finally {
    guest.close();
    await host.close();
    engine.kill();
  }
}

run().catch((error) => {
  console.error(error);
  process.exitCode = 1;
  engine.kill();
});
