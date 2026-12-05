const { spawn } = require("node:child_process");
const fs = require("node:fs");
const path = require("node:path");
const { OnlineRoomHost } = require("../desktop/online");

const root = path.resolve(__dirname, "..");
const enginePath = path.join(root, "build", "chess.exe");
const electronPath = require("electron");
const packagedGuest = process.env.ONLINE_APP_EXECUTABLE;
const reportPath = path.join(root, "artifacts", "online-ui-test.json");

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

async function waitFor(predicate, timeout = 15000) {
  const started = Date.now();
  while (Date.now() - started < timeout) {
    const value = predicate();
    if (value) {
      return value;
    }
    await sleep(50);
  }
  throw new Error("等待联网界面事件超时。");
}

async function run() {
  fs.rmSync(reportPath, { force: true });
  const hostEvents = [];
  const host = new OnlineRoomHost({
    getState,
    onEvent: (event) => hostEvents.push(event),
  });
  let guestProcess = null;

  try {
    const room = await host.start();
    const guestArguments = packagedGuest
      ? [`--online-join-e2e=${room.localUrl}`]
      : [root, `--online-join-e2e=${room.localUrl}`];
    guestProcess = spawn(
      packagedGuest || electronPath,
      guestArguments,
      {
        cwd: root,
        stdio: ["ignore", "pipe", "pipe"],
        windowsHide: true,
      },
    );
    let guestOutput = "";
    guestProcess.stdout.setEncoding("utf8");
    guestProcess.stderr.setEncoding("utf8");
    guestProcess.stdout.on("data", (chunk) => {
      guestOutput += chunk;
    });
    guestProcess.stderr.on("data", (chunk) => {
      guestOutput += chunk;
    });

    await waitFor(() =>
      hostEvents.find(
        (event) => event.type === "state" && event.guestConnected,
      ),
    );
    const hostMove = await host.submitMove("host", "e2e4");
    if (!hostMove.ok) {
      throw new Error(hostMove.message);
    }
    await waitFor(() => fs.existsSync(reportPath), 20000);
    await waitFor(() => guestProcess.exitCode !== null, 5000);
    const report = JSON.parse(fs.readFileSync(reportPath, "utf8"));
    const synchronized = hostEvents.find(
      (event) =>
        event.type === "state" &&
        Array.isArray(event.moves) &&
        event.moves.length === 2,
    );
    const result = {
      passed:
        report.passed &&
        synchronized?.moves[0] === "e2e4" &&
        synchronized?.moves[1] === "e7e5",
      roomUrl: room.localUrl,
      guest: report,
      hostMoves: synchronized?.moves || [],
      guestOutput: guestOutput.trim(),
    };
    console.log(JSON.stringify(result, null, 2));
    if (!result.passed) {
      process.exitCode = 1;
    }
  } finally {
    if (guestProcess && guestProcess.exitCode === null) {
      guestProcess.kill();
    }
    await host.close();
    engine.kill();
  }
}

run().catch((error) => {
  console.error(error);
  process.exitCode = 1;
  engine.kill();
});
