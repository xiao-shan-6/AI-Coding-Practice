const FILE_NAMES = "abcdefgh";
const PIECE_NAMES = {
  k: "king",
  q: "queen",
  r: "rook",
  b: "bishop",
  n: "knight",
  p: "pawn",
};
const PIECE_LABELS = {
  q: "后",
  r: "车",
  b: "象",
  n: "马",
};
const THEMES = ["classic", "green", "blue", "gray", "walnut", "ice"];
const THEME_LABELS = {
  classic: "经典木",
  green: "草绿",
  blue: "天蓝",
  gray: "灰调",
  walnut: "胡桃",
  ice: "冰蓝",
};
const STATUS_TEXT = {
  ongoing: "对局进行中",
  check: "将军！请立即应将",
  checkmate: "将杀",
  stalemate: "逼和",
  draw_50: "和棋 · 50 回合规则",
  draw_75: "和棋 · 75 回合规则",
  draw_repetition: "和棋 · 三次重复局面",
  draw_material: "和棋 · 子力不足",
};
const SOUND_NAMES = [
  "ui_hover",
  "ui_select",
  "ui_deselect",
  "ui_illegal",
  "move_self",
  "move_opponent",
  "capture",
  "castle",
  "check",
  "checkmate",
  "promote",
  "game_start",
  "game_win",
  "game_lose",
  "game_draw",
  "tick",
];

const homeView = document.querySelector("#home-view");
const gameView = document.querySelector("#game-view");
const board = document.querySelector("#board");
const boardSurface = document.querySelector("#board-surface");
const squaresLayer = document.querySelector("#squares");
const themePicker = document.querySelector("#theme-picker");
const turnCard = document.querySelector("#turn-card");
const turnPiece = document.querySelector("#turn-piece");
const turnTitle = document.querySelector("#turn-title");
const turnSubtitle = document.querySelector("#turn-subtitle");
const checkAlert = document.querySelector("#check-alert");
const checkMessage = document.querySelector("#check-message");
const statusCard = document.querySelector("#status-card");
const statusText = document.querySelector("#status-text");
const moveList = document.querySelector("#move-list");
const moveCount = document.querySelector("#move-count");
const undoButton = document.querySelector("#undo-button");
const restartButton = document.querySelector("#restart-button");
const resignButton = document.querySelector("#resign-button");
const engineState = document.querySelector("#engine-state");
const toast = document.querySelector("#toast");
const promotionDialog = document.querySelector("#promotion-dialog");
const promotionOptions = document.querySelector("#promotion-options");
const confirmDialog = document.querySelector("#confirm-dialog");
const confirmTitle = document.querySelector("#confirm-title");
const confirmMessage = document.querySelector("#confirm-message");
const confirmOk = document.querySelector("#confirm-ok");
const confirmCancel = document.querySelector("#confirm-cancel");
const infoDialog = document.querySelector("#info-dialog");
const soundButton = document.querySelector("#sound-button");
const soundIcon = document.querySelector("#sound-icon");
const settingsHomeButton = document.querySelector("#settings-home-button");
const settingsGameButton = document.querySelector("#settings-game-button");
const settingsDialog = document.querySelector("#settings-dialog");
const settingsClose = document.querySelector("#settings-close");
const settingsDone = document.querySelector("#settings-done");
const settingsSoundToggle = document.querySelector("#settings-sound-toggle");
const soundSettingStatus = document.querySelector("#sound-setting-status");
const volumeSlider = document.querySelector("#volume-slider");
const volumeValue = document.querySelector("#volume-value");
const soundPreview = document.querySelector("#sound-preview");

let theme = localStorage.getItem("chess-theme") || "walnut";
let flipped = false;
let moves = [];
let state = null;
let selectedSquare = null;
let lastMove = null;
let gameFinished = false;
let finalMessage = "";
let confirmAction = null;
let toastTimer = null;
let volumePreviewTimer = null;
let requesting = false;
let soundMuted = localStorage.getItem("chess-sound-muted") === "true";
const storedSoundVolume = localStorage.getItem("chess-sound-volume");
let soundVolume = storedSoundVolume === null ? 0.7 : Number(storedSoundVolume);
let lastHoverSound = 0;
const soundPools = new Map();
const soundIndices = new Map();
window.__chessSoundEvents = [];

if (!Number.isFinite(soundVolume)) {
  soundVolume = 0.7;
}
soundVolume = Math.max(0, Math.min(soundVolume, 1));

if (!THEMES.includes(theme)) {
  theme = "walnut";
}

function initializeSounds() {
  for (const name of SOUND_NAMES) {
    const voices = Array.from({ length: 3 }, () => {
      const audio = new Audio(`../../assets/sounds/${name}.wav`);
      audio.preload = "auto";
      audio.volume = 0;
      return audio;
    });
    soundPools.set(name, voices);
    soundIndices.set(name, 0);
  }
}

function playSound(name, volume = 0.6, delay = 0) {
  if (soundMuted || !soundPools.has(name)) {
    return;
  }
  window.setTimeout(() => {
    const voices = soundPools.get(name);
    const index = soundIndices.get(name) || 0;
    const audio = voices[index % voices.length];
    soundIndices.set(name, index + 1);
    audio.pause();
    audio.currentTime = 0;
    audio.volume =
      Math.max(0, Math.min(volume, 1)) * soundVolume;
    const playback = audio.play();
    if (playback && typeof playback.catch === "function") {
      playback.catch(() => {});
    }
    window.__chessSoundEvents.push(name);
    if (window.__chessSoundEvents.length > 200) {
      window.__chessSoundEvents.shift();
    }
  }, delay);
}

function updateSoundControl() {
  soundButton.classList.toggle("muted", soundMuted);
  soundIcon.textContent = soundMuted ? "♪" : "♪";
  soundButton.title = soundMuted ? "开启音效" : "关闭音效";
  soundButton.setAttribute(
    "aria-label",
    soundMuted ? "开启音效" : "关闭音效",
  );
  settingsSoundToggle.setAttribute("aria-checked", String(!soundMuted));
  soundSettingStatus.textContent = soundMuted
    ? "游戏与界面提示音已关闭"
    : "游戏与界面提示音已开启";
  const percent = Math.round(soundVolume * 100);
  volumeSlider.value = String(percent);
  volumeSlider.style.setProperty("--volume-progress", `${percent}%`);
  volumeValue.textContent = `${percent}%`;
}

function setSoundMuted(muted, announce = false) {
  soundMuted = muted;
  localStorage.setItem("chess-sound-muted", String(muted));
  updateSoundControl();
  if (announce) {
    showToast(muted ? "音效已关闭" : "音效已开启");
  }
}

function openSettings() {
  updateSoundControl();
  settingsDialog.showModal();
}

function showToast(message) {
  toast.textContent = message;
  toast.classList.add("show");
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => toast.classList.remove("show"), 1800);
}

function boardArray(fen) {
  const placement = fen.split(" ")[0];
  const rows = placement.split("/");
  return rows.map((row) => {
    const cells = [];
    for (const symbol of row) {
      if (/\d/.test(symbol)) {
        cells.push(...Array(Number(symbol)).fill(""));
      } else {
        cells.push(symbol);
      }
    }
    return cells;
  });
}

function pieceAt(cells, square) {
  const file = FILE_NAMES.indexOf(square[0]);
  const rank = Number(square[1]);
  return cells[8 - rank]?.[file] || "";
}

function checkedKingSquare(cells) {
  if (!state) {
    return "";
  }
  const king = state.turn === "white" ? "K" : "k";
  for (let row = 0; row < 8; row += 1) {
    const file = cells[row].indexOf(king);
    if (file >= 0) {
      return `${FILE_NAMES[file]}${8 - row}`;
    }
  }
  return "";
}

function humanMove(uci) {
  const base = uci.slice(0, 4);
  const promotion = uci.slice(4).toUpperCase();
  return promotion ? `${base}${promotion}` : base;
}

function buildThemePicker() {
  themePicker.replaceChildren();
  for (const key of THEMES) {
    const button = document.createElement("button");
    button.type = "button";
    button.className = `theme-chip${key === theme ? " active" : ""}`;
    button.title = THEME_LABELS[key];
    button.setAttribute("aria-label", `选择${THEME_LABELS[key]}棋盘`);
    button.style.backgroundImage = `url("../../assets/boards/board_${key}_800.png")`;
    button.addEventListener("click", () => {
      theme = key;
      localStorage.setItem("chess-theme", theme);
      buildThemePicker();
      applyTheme();
    });
    themePicker.append(button);
  }
}

function applyTheme() {
  const suffix = flipped ? "_flipped" : "";
  boardSurface.style.backgroundImage =
    `url("../../assets/boards/board_${theme}_800${suffix}.png")`;
}

function renderBoard() {
  if (!state) {
    return;
  }
  applyTheme();
  const cells = boardArray(state.fen);
  const checkedKing = state.check ? checkedKingSquare(cells) : "";
  const legalFromSelected = selectedSquare
    ? state.legal.filter((move) => move.startsWith(selectedSquare))
    : [];
  const targetSquares = new Map(
    legalFromSelected.map((move) => [move.slice(2, 4), move]),
  );
  squaresLayer.replaceChildren();

  for (let displayRank = 0; displayRank < 8; displayRank += 1) {
    for (let displayFile = 0; displayFile < 8; displayFile += 1) {
      const rankIndex = flipped ? displayRank : 7 - displayRank;
      const fileIndex = flipped ? 7 - displayFile : displayFile;
      const square =
        FILE_NAMES[fileIndex] + String(8 - rankIndex);
      const piece = cells[rankIndex][fileIndex];

      const squareButton = document.createElement("button");
      squareButton.type = "button";
      squareButton.className = "square";
      squareButton.dataset.square = square;
      squareButton.setAttribute("aria-label", square);

      if (square === selectedSquare) {
        squareButton.classList.add("selected");
      }
      if (
        lastMove &&
        (square === lastMove.slice(0, 2) || square === lastMove.slice(2, 4))
      ) {
        squareButton.classList.add("last");
      }
      if (targetSquares.has(square)) {
        const targetMove = targetSquares.get(square);
        squareButton.classList.add(piece ? "capture" : "target");
        if (!piece && targetMove.length === 4) {
          const originPiece = pieceAt(cells, targetMove.slice(0, 2)).toLowerCase();
          const originFile = FILE_NAMES.indexOf(targetMove[0]);
          const targetFile = FILE_NAMES.indexOf(targetMove[2]);
          if (originPiece === "p" && originFile !== targetFile) {
            squareButton.classList.add("capture");
          }
        }
      }
      if (square === checkedKing && !gameFinished) {
        squareButton.classList.add("in-check");
      }
      const ownPiece =
        piece &&
        !gameFinished &&
        ((state.turn === "white" && piece === piece.toUpperCase()) ||
          (state.turn === "black" && piece === piece.toLowerCase()));
      if (ownPiece) {
        squareButton.classList.add("own-piece");
      }

      if (piece) {
        const image = document.createElement("img");
        image.className = "piece";
        image.src = `../../assets/pieces/png/${
          piece === piece.toUpperCase() ? "w" : "b"
        }_${PIECE_NAMES[piece.toLowerCase()]}_256.png`;
        image.alt = "";
        image.draggable = false;
        squareButton.append(image);
      }

      squareButton.addEventListener("click", () => onSquareClick(square));
      if (ownPiece) {
        squareButton.addEventListener("mouseenter", () => {
          const now = performance.now();
          if (now - lastHoverSound > 130) {
            lastHoverSound = now;
            playSound("ui_hover", 0.16);
          }
        });
      }
      squaresLayer.append(squareButton);
    }
  }
}

function renderTurn() {
  if (!state) {
    return;
  }
  const side = state.turn;
  const player = side === "white" ? "白方" : "黑方";
  turnTitle.textContent = gameFinished ? "对局结束" : `${player}落子`;
  turnSubtitle.textContent = gameFinished
    ? "Match finished"
    : side === "white"
      ? "White to move"
      : "Black to move";
  turnPiece.src = `../../assets/pieces/png/${
    side === "white" ? "w" : "b"
  }_king_256.png`;
  turnCard.dataset.side = side;

  const liveCheck =
    state.check && !gameFinished && ["ongoing", "check"].includes(state.status);
  checkAlert.hidden = !liveCheck;
  if (liveCheck) {
    checkMessage.textContent = `${player}王正在被将军，请立即应将。`;
  }
  turnCard.classList.toggle("in-check", liveCheck);
  statusCard.classList.toggle("check", state.check);
  statusCard.classList.toggle("finished", gameFinished);
  statusText.textContent = finalMessage || STATUS_TEXT[state.status] || "对局进行中";
}

function renderMoves() {
  moveList.replaceChildren();
  moveCount.textContent = `${moves.length} 步`;
  undoButton.disabled = moves.length === 0;
  restartButton.disabled = false;
  resignButton.disabled = gameFinished;

  if (moves.length === 0) {
    const empty = document.createElement("li");
    empty.className = "empty-moves";
    empty.textContent = "落子后，棋谱将显示在这里";
    moveList.append(empty);
    return;
  }

  for (let index = 0; index < moves.length; index += 2) {
    const row = document.createElement("li");
    const round = document.createElement("span");
    const white = document.createElement("span");
    const black = document.createElement("span");
    round.className = "round";
    round.textContent = `${index / 2 + 1}.`;
    white.textContent = humanMove(moves[index]);
    black.textContent = moves[index + 1] ? humanMove(moves[index + 1]) : "";
    row.append(round, white, black);
    moveList.append(row);
  }
  moveList.scrollTop = moveList.scrollHeight;
}

function finishGame(status) {
  gameFinished = true;
  const loser = state.turn === "white" ? "白方" : "黑方";
  const winner = state.turn === "white" ? "黑方" : "白方";
  if (status === "resign") {
    finalMessage = `${winner}获胜 · ${loser}投降`;
  } else if (status === "checkmate") {
    finalMessage = `${winner}获胜 · 将杀`;
  } else if (status === "stalemate") {
    finalMessage = "和棋 · 逼和";
  } else {
    finalMessage = STATUS_TEXT[status] || "对局结束";
  }
  if (status === "resign") {
    playSound("game_lose", 0.9, 120);
  } else if (status === "checkmate") {
    playSound("checkmate", 1, 120);
  } else {
    playSound("game_draw", 0.9, 120);
  }
  renderTurn();
  renderMoves();
  renderBoard();
}

async function loadState(nextMoves, options = {}) {
  if (requesting) {
    return;
  }
  requesting = true;
  engineState.textContent = "引擎同步中…";
  try {
    state = await window.chessAPI.getState(nextMoves);
    moves = [...nextMoves];
    selectedSquare = null;
    lastMove = moves.length ? moves[moves.length - 1] : null;
    gameFinished = false;
    finalMessage = "";
    engineState.textContent = "棋规引擎已连接";
    renderBoard();
    renderTurn();
    renderMoves();

    if (["checkmate", "stalemate"].includes(state.status) ||
        state.status.startsWith("draw_")) {
      finishGame(state.status);
    } else if (state.status === "check") {
      playSound("check", 0.92, 130);
      if (options.announceCheck) {
        showToast("将军！");
      }
    }
  } catch (error) {
    engineState.textContent = "引擎连接失败";
    showToast(error.message || "无法连接棋规引擎");
    console.error(error);
  } finally {
    requesting = false;
  }
}

async function playMove(move) {
  if (!state || gameFinished) {
    return;
  }
  if (!state.legal.includes(move)) {
    playSound("ui_illegal", 0.45);
    showToast("这个落点不合规则");
    return;
  }
  const cells = boardArray(state.fen);
  const movingPiece = pieceAt(cells, move.slice(0, 2)).toLowerCase();
  const targetPiece = pieceAt(cells, move.slice(2, 4));
  const from = move.slice(0, 2);
  const to = move.slice(2, 4);
  const isCastle =
    (from === "e1" && ["g1", "c1"].includes(to)) ||
    (from === "e8" && ["g8", "c8"].includes(to));
  const isEnPassant =
    movingPiece === "p" && !targetPiece && from[0] !== to[0];
  let soundName =
    state.turn === "white" ? "move_self" : "move_opponent";
  if (targetPiece || isEnPassant) {
    soundName = "capture";
  }
  if (isCastle) {
    soundName = "castle";
  }
  if (move.length === 5) {
    soundName = "promote";
  }
  playSound(soundName, soundName === "capture" ? 0.58 : 0.54);
  const nextMoves = [...moves, move];
  selectedSquare = null;
  await loadState(nextMoves, { announceCheck: true });
}

function openPromotion(movesForTarget, target) {
  promotionOptions.replaceChildren();
  const color = state.turn === "white" ? "w" : "b";
  for (const promotion of ["q", "r", "b", "n"]) {
    const move = movesForTarget.find((candidate) => candidate.endsWith(promotion));
    if (!move) {
      continue;
    }
    const button = document.createElement("button");
    button.type = "button";
    button.className = "promotion-option";
    const image = document.createElement("img");
    image.src = `../../assets/pieces/png/${color}_${PIECE_NAMES[promotion]}_256.png`;
    image.alt = PIECE_LABELS[promotion];
    const label = document.createElement("span");
    label.textContent = PIECE_LABELS[promotion];
    button.append(image, label);
    button.addEventListener("click", async () => {
      promotionDialog.close();
      await playMove(move);
    });
    promotionOptions.append(button);
  }
  promotionDialog.showModal();
}

async function onSquareClick(square) {
  if (!state || gameFinished || requesting) {
    return;
  }
  const cells = boardArray(state.fen);
  const piece = pieceAt(cells, square);
  const ownPiece =
    piece &&
    ((state.turn === "white" && piece === piece.toUpperCase()) ||
      (state.turn === "black" && piece === piece.toLowerCase()));
  if (selectedSquare) {
    const candidates = state.legal.filter(
      (move) =>
        move.startsWith(selectedSquare) && move.slice(2, 4) === square,
    );
    if (candidates.length === 1) {
      await playMove(candidates[0]);
      return;
    }
    if (candidates.length > 1) {
      openPromotion(candidates, square);
      return;
    }
    if (square === selectedSquare) {
      selectedSquare = null;
      playSound("ui_deselect", 0.32);
      renderBoard();
      return;
    }
    if (ownPiece) {
      selectedSquare = square;
      playSound("ui_select", 0.34);
      renderBoard();
      return;
    }
    selectedSquare = null;
    playSound("ui_illegal", 0.42);
    renderBoard();
    return;
  }

  const hasMove = state.legal.some((move) => move.startsWith(square));
  selectedSquare = ownPiece && hasMove ? square : null;
  if (selectedSquare) {
    playSound("ui_select", 0.34);
  }
  renderBoard();
}

function askConfirmation({ title, message, confirmLabel, onConfirm, danger }) {
  confirmTitle.textContent = title;
  confirmMessage.textContent = message;
  confirmOk.textContent = confirmLabel;
  confirmOk.className = danger ? "danger-button" : "primary-button";
  confirmAction = onConfirm;
  confirmDialog.showModal();
}

async function completeConfirmation(value) {
  confirmDialog.close(value);
  const action = value === "confirm" ? confirmAction : null;
  confirmAction = null;
  if (action) {
    await action();
  }
}

confirmOk.addEventListener("click", () => {
  completeConfirmation("confirm");
});

confirmCancel.addEventListener("click", () => {
  completeConfirmation("cancel");
});

async function enterLocalGame() {
  homeView.classList.add("hidden");
  gameView.classList.remove("hidden");
  moves = [];
  selectedSquare = null;
  gameFinished = false;
  finalMessage = "";
  applyTheme();
  playSound("game_start", 0.58);
  await loadState([]);
}

function backHome() {
  gameView.classList.add("hidden");
  homeView.classList.remove("hidden");
  selectedSquare = null;
}

document.querySelector("#local-card").addEventListener("click", enterLocalGame);
document.querySelector("#online-card").addEventListener("click", () => {
  infoDialog.showModal();
});

document.querySelector("#home-button").addEventListener("click", () => {
  if (moves.length === 0 || gameFinished) {
    backHome();
    return;
  }
  askConfirmation({
    title: "离开当前对局？",
    message: "当前棋局不会被保留。",
    confirmLabel: "离开对局",
    danger: true,
    onConfirm: backHome,
  });
});

document.querySelector("#game-home-button").addEventListener("click", () => {
  document.querySelector("#home-button").click();
});

document.querySelector("#flip-button").addEventListener("click", () => {
  flipped = !flipped;
  renderBoard();
  showToast(flipped ? "已切换为黑方视角" : "已切换为白方视角");
});

soundButton.addEventListener("click", () => {
  if (soundMuted) {
    setSoundMuted(false, true);
    playSound("ui_select", 0.34);
  } else {
    playSound("ui_deselect", 0.3);
    setSoundMuted(true, true);
  }
});

settingsHomeButton.addEventListener("click", openSettings);
settingsGameButton.addEventListener("click", openSettings);
settingsClose.addEventListener("click", () => settingsDialog.close());
settingsDone.addEventListener("click", () => settingsDialog.close());

settingsSoundToggle.addEventListener("click", () => {
  const enableSound = soundMuted;
  setSoundMuted(!enableSound);
  if (enableSound) {
    playSound("ui_select", 0.34);
  }
});

volumeSlider.addEventListener("input", () => {
  soundVolume = Math.max(0, Math.min(Number(volumeSlider.value) / 100, 1));
  localStorage.setItem("chess-sound-volume", String(soundVolume));
  updateSoundControl();
  clearTimeout(volumePreviewTimer);
  volumePreviewTimer = setTimeout(() => {
    playSound("tick", 0.22);
  }, 110);
});

soundPreview.addEventListener("click", () => {
  if (!soundMuted) {
    playSound("ui_select", 0.5);
    setTimeout(() => playSound("move_self", 0.34), 120);
  } else {
    showToast("请先开启音效");
  }
});

restartButton.addEventListener("click", () => {
  const restart = async () => {
    gameFinished = false;
    finalMessage = "";
    selectedSquare = null;
    lastMove = null;
    playSound("game_start", 0.5);
    await loadState([]);
    showToast("已重新开始");
  };
  if (moves.length === 0) {
    restart();
    return;
  }
  askConfirmation({
    title: "重新开始？",
    message: "当前棋谱和落子记录将被清空。",
    confirmLabel: "重新开始",
    danger: false,
    onConfirm: restart,
  });
});

resignButton.addEventListener("click", () => {
  if (gameFinished || !state) {
    return;
  }
  const loser = state.turn === "white" ? "白方" : "黑方";
  askConfirmation({
    title: "确认投降？",
    message: `${loser}认输后，本局立即结束。`,
    confirmLabel: "确认投降",
    danger: true,
    onConfirm: async () => {
      finishGame("resign");
      showToast(`${loser}已投降`);
    },
  });
});

undoButton.addEventListener("click", async () => {
  if (!moves.length || requesting) {
    return;
  }
  const nextMoves = moves.slice(0, -1);
  gameFinished = false;
  finalMessage = "";
  await loadState(nextMoves);
});

buildThemePicker();
applyTheme();
initializeSounds();
updateSoundControl();
window.addEventListener("keydown", (event) => {
  if (event.key === "Escape" && ![...document.querySelectorAll("dialog")].some(
    (dialog) => dialog.open,
  )) {
    document.querySelector("#flip-button").click();
  }
});
