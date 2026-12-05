const { app, BrowserWindow, ipcMain, Menu } = require("electron");
const { spawn } = require("node:child_process");
const fs = require("node:fs/promises");
const path = require("node:path");

const isWindows = process.platform === "win32";
const engineName = isWindows ? "chess.exe" : "chess";
const screenshotArgument = process.argv.find((argument) =>
  argument.startsWith("--screenshot="),
);
const screenshotPath = screenshotArgument
  ? screenshotArgument.slice("--screenshot=".length)
  : null;
const screenshotHome = process.argv.includes("--screenshot-home");
const screenshotCheck = process.argv.includes("--screenshot-check");
const screenshotSettings = process.argv.includes("--screenshot-settings");
const uiTestMode = process.argv.includes("--ui-test");

app.commandLine.appendSwitch(
  "autoplay-policy",
  "no-user-gesture-required",
);

let mainWindow = null;
let engine = null;
let outputBuffer = "";
let pendingState = null;

function enginePath() {
  if (app.isPackaged) {
    return path.join(process.resourcesPath, engineName);
  }
  return path.join(app.getAppPath(), "build", engineName);
}

function rejectPendingState(error) {
  if (pendingState) {
    clearTimeout(pendingState.timer);
    pendingState.reject(error);
    pendingState = null;
  }
}

function startEngine() {
  const executable = enginePath();
  engine = spawn(executable, ["--uci"], {
    cwd: path.dirname(executable),
    windowsHide: true,
    stdio: ["pipe", "pipe", "pipe"],
  });

  engine.stdout.setEncoding("utf8");
  engine.stdout.on("data", (chunk) => {
    outputBuffer += chunk;
    let newline = outputBuffer.indexOf("\n");
    while (newline >= 0) {
      const line = outputBuffer.slice(0, newline).replace(/\r$/, "");
      outputBuffer = outputBuffer.slice(newline + 1);
      if (line.startsWith("appstate ") && pendingState) {
        const request = pendingState;
        pendingState = null;
        clearTimeout(request.timer);
        try {
          request.resolve(JSON.parse(line.slice("appstate ".length)));
        } catch (error) {
          request.reject(new Error(`引擎状态格式错误：${error.message}`));
        }
      }
      newline = outputBuffer.indexOf("\n");
    }
  });

  engine.stderr.setEncoding("utf8");
  engine.stderr.on("data", (chunk) => {
    console.error(`[chess-engine] ${chunk.trim()}`);
  });
  engine.on("error", (error) => {
    rejectPendingState(new Error(`无法启动棋规引擎：${error.message}`));
  });
  engine.on("exit", (code) => {
    rejectPendingState(new Error(`棋规引擎已退出，代码 ${code}`));
  });
}

function requestState(moves) {
  if (!engine || engine.killed) {
    startEngine();
  }
  if (pendingState) {
    rejectPendingState(new Error("新的局面请求替代了未完成请求。"));
  }

  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => {
      if (pendingState && pendingState.timer === timer) {
        pendingState = null;
      }
      reject(new Error("棋规引擎响应超时。"));
    }, 5000);
    pendingState = { resolve, reject, timer };

    const moveText = moves.length > 0 ? ` moves ${moves.join(" ")}` : "";
    engine.stdin.write(`position startpos${moveText}\nappstate\n`);
  });
}

function validateMoves(moves) {
  if (!Array.isArray(moves) || moves.length > 4096) {
    throw new Error("走法列表无效。");
  }
  const movePattern = /^[a-h][1-8][a-h][1-8][qrbn]?$/;
  for (const move of moves) {
    if (typeof move !== "string" || !movePattern.test(move)) {
      throw new Error("走法格式无效。");
    }
  }
}

ipcMain.handle("chess:state", async (_event, moves) => {
  validateMoves(moves);
  return requestState(moves);
});

ipcMain.handle("app:close", async () => {
  app.quit();
});

async function createWindow() {
  mainWindow = new BrowserWindow({
    width: 1240,
    height: 900,
    minWidth: 980,
    minHeight: 760,
    show: !screenshotPath && !uiTestMode,
    backgroundColor: "#11100e",
    title: "弈境 · 国际象棋",
    autoHideMenuBar: true,
    webPreferences: {
      preload: path.join(__dirname, "preload.js"),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true,
      backgroundThrottling: false,
    },
  });

  await mainWindow.loadFile(path.join(__dirname, "renderer", "index.html"));

  if (uiTestMode) {
    try {
      const result = await mainWindow.webContents.executeJavaScript(
        `(async () => {
          const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
          const click = (selector) => document.querySelector(selector)?.click();
          const text = (selector) => document.querySelector(selector)?.textContent?.trim() || "";
          const checks = [];
          const originalVolume = localStorage.getItem("chess-sound-volume");
          const originalMuted = localStorage.getItem("chess-sound-muted");
          let runtimeError = "";
          window.addEventListener("error", (event) => {
            runtimeError = event.message;
          });
          window.addEventListener("unhandledrejection", (event) => {
            runtimeError = String(event.reason);
          });
          click("#local-card");
          await wait(700);
          checks.push({
            name: "本地对局进入",
            pass: !document.querySelector("#game-view").classList.contains("hidden"),
          });
          checks.push({
            name: "初始白方回合",
            pass: text("#turn-title") === "白方落子",
          });
          checks.push({
            name: "开局音效已触发",
            pass: window.__chessSoundEvents.includes("game_start"),
          });
          click("#sound-button");
          await wait(80);
          const mutedByButton =
            document.querySelector("#sound-button").classList.contains("muted") &&
            localStorage.getItem("chess-sound-muted") === "true";
          click("#sound-button");
          await wait(80);
          checks.push({
            name: "音效开关可关闭并重新开启",
            pass: mutedByButton &&
              !document.querySelector("#sound-button").classList.contains("muted"),
          });
          click("#settings-game-button");
          await wait(100);
          const settingsOpened = document.querySelector("#settings-dialog").open;
          const slider = document.querySelector("#volume-slider");
          slider.value = "37";
          slider.dispatchEvent(new Event("input", { bubbles: true }));
          await wait(160);
          const storedVolume = localStorage.getItem("chess-sound-volume");
          click("#settings-sound-toggle");
          await wait(60);
          const settingsMuted =
            localStorage.getItem("chess-sound-muted") === "true";
          click("#settings-sound-toggle");
          await wait(60);
          const settingsUnmuted =
            localStorage.getItem("chess-sound-muted") === "false";
          click("#settings-done");
          await wait(80);
          checks.push({
            name: "设置面板可调整音量和音效",
            pass: settingsOpened &&
              storedVolume === "0.37" &&
              settingsMuted &&
              settingsUnmuted &&
              !document.querySelector("#settings-dialog").open,
          });
          click('[data-square="e2"]');
          await wait(100);
          checks.push({
            name: "选子后显示合法落点",
            pass: document.querySelectorAll(".square.target").length >= 2,
          });
          checks.push({
            name: "选子音效已触发",
            pass: window.__chessSoundEvents.includes("ui_select"),
          });
          click('[data-square="e4"]');
          await wait(700);
          checks.push({
            name: "落子后切换到黑方",
            pass: text("#turn-title") === "黑方落子",
          });
          checks.push({
            name: "棋谱记录一着",
            pass: text("#move-count") === "1 步",
          });
          checks.push({
            name: "上一步高亮",
            pass: document.querySelectorAll(".square.last").length === 2,
          });
          checks.push({
            name: "落子音效已触发",
            pass: window.__chessSoundEvents.includes("move_self"),
          });
          click("#resign-button");
          await wait(100);
          const resignDialogOpen = document.querySelector("#confirm-dialog").open;
          click("#confirm-ok");
          await wait(300);
          checks.push({
            name: "投降结束对局",
            pass: text("#status-text").includes("白方获胜") && text("#status-text").includes("投降"),
            actual: text("#status-text"),
            resignDialogOpen,
            confirmDialogOpenAfterClick: document.querySelector("#confirm-dialog").open,
            confirmReturnValue: document.querySelector("#confirm-dialog").returnValue,
          });
          checks.push({
            name: "投降终局音效已触发",
            pass: window.__chessSoundEvents.includes("game_lose"),
          });
          click("#restart-button");
          await wait(100);
          click("#confirm-ok");
          await wait(700);
          checks.push({
            name: "重新开始清空棋局",
            pass: text("#move-count") === "0 步" && text("#turn-title") === "白方落子",
          });
          const playMove = async (from, to) => {
            click('[data-square="' + from + '"]');
            await wait(80);
            click('[data-square="' + to + '"]');
            await wait(600);
          };
          await playMove("e2", "e4");
          await playMove("f7", "f6");
          await playMove("d1", "h5");
          checks.push({
            name: "将军时显示提示素材",
            pass: !document.querySelector("#check-alert").hidden &&
              text("#check-message").includes("黑方王正在被将军") &&
              document.querySelectorAll(".square.in-check").length === 1,
          });
          checks.push({
            name: "将军与黑方落子音效已触发",
            pass: window.__chessSoundEvents.includes("check") &&
              window.__chessSoundEvents.includes("move_opponent"),
          });
          await playMove("g7", "g6");
          checks.push({
            name: "解除将军后隐藏提示",
            pass: document.querySelector("#check-alert").hidden &&
              document.querySelectorAll(".square.in-check").length === 0,
          });
          click("#home-button");
          await wait(200);
          click("#confirm-ok");
          await wait(200);
          click("#online-card");
          await wait(100);
          checks.push({
            name: "联网入口显示占位说明",
            pass: document.querySelector("#info-dialog").open &&
              text("#info-message").includes("下一阶段"),
          });
          if (originalVolume === null) {
            localStorage.removeItem("chess-sound-volume");
          } else {
            localStorage.setItem("chess-sound-volume", originalVolume);
          }
          if (originalMuted === null) {
            localStorage.removeItem("chess-sound-muted");
          } else {
            localStorage.setItem("chess-sound-muted", originalMuted);
          }
          return {
            passed: checks.every((check) => check.pass),
            checks,
            runtimeError,
          };
        })()`,
        true,
      );
      const reportPath = path.resolve("artifacts/ui-test.json");
      await fs.mkdir(path.dirname(reportPath), { recursive: true });
      await fs.writeFile(reportPath, `${JSON.stringify(result, null, 2)}\n`);
      console.log(JSON.stringify(result, null, 2));
      if (!result.passed) {
        process.exitCode = 1;
      }
    } catch (error) {
      console.error(error);
      process.exitCode = 1;
    } finally {
      app.quit();
    }
  } else if (screenshotPath) {
    try {
      await mainWindow.webContents.executeJavaScript(
        `(() => {
          const freeze = document.createElement('style');
          freeze.textContent = '*, *::before, *::after { animation: none !important; transition: none !important; }';
          document.head.append(freeze);
          document.querySelectorAll('.view').forEach((view) => {
            view.style.opacity = '1';
            view.style.transform = 'none';
          });
        })()`,
        true,
      );
      if (!screenshotHome) {
        await mainWindow.webContents.executeJavaScript(
          "document.querySelector('#local-card').click()",
          true,
        );
        await mainWindow.webContents.executeJavaScript(
          `new Promise((resolve) => {
            const started = Date.now();
            const timer = setInterval(() => {
              const pieces = Array.from(document.querySelectorAll('.piece'));
              const loaded = pieces.length === 32 && pieces.every((piece) => piece.complete && piece.naturalWidth > 0);
              if (loaded || Date.now() - started > 5000) {
                clearInterval(timer);
                resolve();
              }
            }, 100);
          })`,
          true,
        );
        if (screenshotCheck) {
          await mainWindow.webContents.executeJavaScript(
            `(async () => {
              const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
              const play = async (from, to) => {
                document.querySelector('[data-square="' + from + '"]').click();
                await wait(100);
                document.querySelector('[data-square="' + to + '"]').click();
                await wait(550);
              };
              await play("e2", "e4");
              await play("f7", "f6");
              await play("d1", "h5");
              const alert = document.querySelector("#check-alert");
              alert.style.animation = "none";
              alert.style.opacity = "1";
              alert.style.transform = "none";
            })()`,
            true,
          );
        }
        if (screenshotSettings) {
          await mainWindow.webContents.executeJavaScript(
            "document.querySelector('#settings-game-button').click()",
            true,
          );
        }
      }
      await new Promise((resolve) => setTimeout(resolve, 900));
      if (!screenshotHome) {
        await new Promise((resolve) => setTimeout(resolve, 600));
      }
      if (screenshotCheck || screenshotSettings) {
        mainWindow.showInactive();
        await new Promise((resolve) => setTimeout(resolve, 300));
      }
      const image = await mainWindow.webContents.capturePage();
      const absolutePath = path.resolve(screenshotPath);
      await fs.mkdir(path.dirname(absolutePath), { recursive: true });
      await fs.writeFile(absolutePath, image.toPNG());
      console.log(`screenshot: ${absolutePath}`);
    } catch (error) {
      console.error(error);
      process.exitCode = 1;
    } finally {
      app.quit();
    }
  }
}

app.whenReady().then(async () => {
  Menu.setApplicationMenu(null);
  startEngine();
  await createWindow();

  app.on("activate", () => {
    if (BrowserWindow.getAllWindows().length === 0) {
      createWindow();
    }
  });
});

app.on("window-all-closed", () => {
  app.quit();
});

app.on("before-quit", () => {
  rejectPendingState(new Error("应用正在退出。"));
  if (engine && !engine.killed) {
    engine.kill();
  }
});
