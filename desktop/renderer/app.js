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
let requesting = false;

if (!THEMES.includes(theme)) {
  theme = "walnut";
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
      if (
        piece &&
        !gameFinished &&
        ((state.turn === "white" && piece === piece.toUpperCase()) ||
          (state.turn === "black" && piece === piece.toLowerCase()))
      ) {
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
    } else if (options.announceCheck && state.status === "check") {
      showToast("将军！");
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
    showToast("这个落点不合规则");
    return;
  }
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
  }

  const cells = boardArray(state.fen);
  const piece = pieceAt(cells, square);
  const ownPiece =
    piece &&
    ((state.turn === "white" && piece === piece.toUpperCase()) ||
      (state.turn === "black" && piece === piece.toLowerCase()));
  const hasMove = state.legal.some((move) => move.startsWith(square));
  selectedSquare = ownPiece && hasMove ? square : null;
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

restartButton.addEventListener("click", () => {
  const restart = async () => {
    gameFinished = false;
    finalMessage = "";
    selectedSquare = null;
    lastMove = null;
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
window.addEventListener("keydown", (event) => {
  if (event.key === "Escape" && ![...document.querySelectorAll("dialog")].some(
    (dialog) => dialog.open,
  )) {
    document.querySelector("#flip-button").click();
  }
});
