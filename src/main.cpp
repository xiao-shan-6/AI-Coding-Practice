#include "chess.hpp"
#include "eval.hpp"
#include "search.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <future>
#include <iomanip>
#include <iostream>
#include <limits>
#include <mutex>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using chess::Board;
using chess::Color;
using chess::Move;
using chess::PieceType;
using chess::SearchInfo;
using chess::SearchLimits;
using chess::SearchResult;
using chess::Searcher;

enum class GameMode {
    TwoPlayer,
    HumanVsAi
};

enum class AiLimitMode {
    Time,
    Depth
};

struct UiSettings {
    bool unicodePieces = true;
    bool useAnsiColors = true;
    bool flipped = false;
};

struct GameSettings {
    GameMode mode = GameMode::TwoPlayer;
    Color humanColor = Color::White;
    AiLimitMode aiLimitMode = AiLimitMode::Time;
    int aiTimeMilliseconds = 1000;
    int aiDepth = 4;
};

struct MoveRecord {
    Move move{};
    std::string san;
};

struct GameStatus {
    bool over = false;
    bool check = false;
    std::string message;
};

std::string lowerCopy(std::string text) {
    std::transform(
        text.begin(), text.end(), text.begin(),
        [](unsigned char character) {
            return static_cast<char>(std::tolower(character));
        });
    return text;
}

std::string trimCopy(const std::string& text) {
    const auto first = std::find_if_not(
        text.begin(), text.end(),
        [](unsigned char character) { return std::isspace(character) != 0; });
    const auto last = std::find_if_not(
        text.rbegin(), text.rend(),
        [](unsigned char character) { return std::isspace(character) != 0; });
    if (first >= last.base()) {
        return {};
    }
    return std::string(first, last.base());
}

std::pair<std::string, std::string> splitCommand(const std::string& line) {
    const std::string cleaned = trimCopy(line);
    const std::size_t separator = cleaned.find_first_of(" \t");
    if (separator == std::string::npos) {
        return {lowerCopy(cleaned), {}};
    }
    return {
        lowerCopy(cleaned.substr(0, separator)),
        trimCopy(cleaned.substr(separator + 1))
    };
}

std::string colorName(Color color) {
    return color == Color::White ? "白方" : "黑方";
}

std::string formatScore(int centipawns, int mateIn = 0) {
    if (mateIn != 0) {
        std::ostringstream output;
        output << "将杀 " << std::abs(mateIn) << " 步";
        return output.str();
    }
    std::ostringstream output;
    output << std::showpos << std::fixed << std::setprecision(2)
           << static_cast<double>(centipawns) / 100.0;
    return output.str();
}

class ChessGame {
public:
    explicit ChessGame(const GameSettings& settings)
        : settings_(settings),
          startFen_(board_.fen()) {}

    Board& board() {
        return board_;
    }

    const Board& board() const {
        return board_;
    }

    GameSettings& settings() {
        return settings_;
    }

    const GameSettings& settings() const {
        return settings_;
    }

    const std::vector<MoveRecord>& history() const {
        return history_;
    }

    Move lastMove() const {
        return history_.empty() ? Move{} : history_.back().move;
    }

    void newGame() {
        board_.setFen(startFen_);
        board_.clearUndoStack();
        history_.clear();
        agreedDraw_ = false;
    }

    bool setPosition(const std::string& fen, std::string& error) {
        Board candidate;
        if (!candidate.setFen(fen)) {
            error = "FEN 格式无效。";
            return false;
        }
        board_ = candidate;
        startFen_ = board_.fen();
        history_.clear();
        agreedDraw_ = false;
        return true;
    }

    bool applyMove(const Move& move, std::string& error) {
        if (!move.isValid()) {
            error = "走法无效。";
            return false;
        }
        const std::string san = chess::sanForMove(board_, move);
        if (!board_.makeMove(move, true)) {
            error = "该走法无法执行。";
            return false;
        }
        history_.push_back({move, san});
        return true;
    }

    bool applyText(const std::string& text, std::string& error,
                   Move* appliedMove = nullptr) {
        const Move move = board_.parseMove(text);
        if (!move.isValid()) {
            error = "非法走法：请检查棋子、阻挡、将军和轮到谁走。";
            return false;
        }
        if (!applyMove(move, error)) {
            return false;
        }
        if (appliedMove != nullptr) {
            *appliedMove = move;
        }
        return true;
    }

    bool undo(int requestedCount, int& actualCount) {
        actualCount = 0;
        while (actualCount < requestedCount && board_.hasUndo()) {
            board_.unmakeMove();
            if (!history_.empty()) {
                history_.pop_back();
            }
            ++actualCount;
        }
        if (actualCount > 0) {
            agreedDraw_ = false;
        }
        return actualCount > 0;
    }

    GameStatus status() {
        GameStatus result;
        const std::vector<Move> legalMoves = board_.generateLegalMoves();
        if (legalMoves.empty()) {
            result.over = true;
            if (board_.isKingInCheck(board_.sideToMove())) {
                result.check = true;
                result.message =
                    "将杀！" + colorName(chess::opposite(board_.sideToMove())) +
                    "获胜。";
            } else {
                result.message = "逼和：轮到走棋的一方没有合法走法。";
            }
            return result;
        }

        if (board_.halfmoveClock() >= 150) {
            result.over = true;
            result.message = "和棋：已满足 75 回合强制和棋规则。";
            return result;
        }
        if (board_.halfmoveClock() >= 100) {
            result.over = true;
            result.message = "和棋：50 回合规则。";
            return result;
        }
        if (board_.repetitionCount() >= 3) {
            result.over = true;
            result.message = "和棋：同一局面已出现三次。";
            return result;
        }
        if (agreedDraw_) {
            result.over = true;
            result.message = "和棋：双方已同意和棋。";
            return result;
        }
        if (board_.isInsufficientMaterial()) {
            result.over = true;
            result.message = "和棋：双方剩余子力不足以完成将杀。";
            return result;
        }

        result.check = board_.isKingInCheck(board_.sideToMove());
        if (result.check) {
            result.message = "将军！";
        }
        return result;
    }

    bool isAiTurn() const {
        return settings_.mode == GameMode::HumanVsAi &&
               board_.sideToMove() != settings_.humanColor;
    }

    void agreeDraw() {
        agreedDraw_ = true;
    }

    bool save(const std::string& path, std::string& error) const {
        std::ofstream output(path, std::ios::binary);
        if (!output) {
            error = "无法写入存档：" + path;
            return false;
        }
        output << "CHESS_SAVE_V1\n";
        output << "START " << startFen_ << '\n';
        output << "MODE "
               << (settings_.mode == GameMode::HumanVsAi ? "ai" : "two")
               << '\n';
        output << "PLAYER "
               << (settings_.humanColor == Color::White ? "white" : "black")
               << '\n';
        output << "FLIP 0\n";
        output << "AILIMIT "
               << (settings_.aiLimitMode == AiLimitMode::Time ? "time"
                                                               : "depth")
               << '\n';
        output << "AITIME " << settings_.aiTimeMilliseconds << '\n';
        output << "AIDEPTH " << settings_.aiDepth << '\n';
        output << "AGREEDDRAW " << (agreedDraw_ ? "1" : "0") << '\n';
        for (const MoveRecord& record : history_) {
            output << "MOVE " << board_.moveToUci(record.move) << ' '
                   << record.san << '\n';
        }
        if (!output) {
            error = "写入存档时发生错误。";
            return false;
        }
        return true;
    }

    bool load(const std::string& path, std::string& error,
              bool& loadedFlip) {
        std::ifstream input(path, std::ios::binary);
        if (!input) {
            error = "无法读取存档：" + path;
            return false;
        }

        std::vector<std::string> lines;
        for (std::string line; std::getline(input, line);) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            lines.push_back(line);
        }
        if (lines.empty()) {
            error = "存档为空。";
            return false;
        }

        if (lines.front() != "CHESS_SAVE_V1") {
            Board legacy;
            if (!legacy.setFen(trimCopy(lines.front()))) {
                error = "不支持的存档格式。";
                return false;
            }
            board_ = legacy;
            startFen_ = board_.fen();
            history_.clear();
            agreedDraw_ = false;
            return true;
        }

        std::string loadedStart;
        GameSettings loadedSettings;
        bool loadedAgreedDraw = false;
        for (const std::string& line : lines) {
            const auto [key, value] = splitCommand(line);
            if (key == "start") {
                loadedStart = value;
            } else if (key == "mode") {
                loadedSettings.mode =
                    value == "ai" ? GameMode::HumanVsAi : GameMode::TwoPlayer;
            } else if (key == "player") {
                loadedSettings.humanColor =
                    value == "black" ? Color::Black : Color::White;
            } else if (key == "flip") {
                loadedFlip = value == "1";
            } else if (key == "ailimit") {
                loadedSettings.aiLimitMode =
                    value == "depth" ? AiLimitMode::Depth : AiLimitMode::Time;
            } else if (key == "aitime") {
                try {
                    loadedSettings.aiTimeMilliseconds = std::stoi(value);
                } catch (...) {
                    loadedSettings.aiTimeMilliseconds = 1000;
                }
            } else if (key == "aidepth") {
                try {
                    loadedSettings.aiDepth = std::stoi(value);
                } catch (...) {
                    loadedSettings.aiDepth = 4;
                }
            } else if (key == "agreeddraw") {
                loadedAgreedDraw = value == "1";
            }
        }
        if (loadedStart.empty()) {
            error = "存档缺少 START 局面。";
            return false;
        }

        Board loadedBoard;
        if (!loadedBoard.setFen(loadedStart)) {
            error = "存档中的初始 FEN 无效。";
            return false;
        }
        std::vector<MoveRecord> loadedHistory;
        bool sawStart = false;
        for (const std::string& line : lines) {
            const auto [key, value] = splitCommand(line);
            if (key == "start") {
                sawStart = true;
                continue;
            }
            if (!sawStart || key != "move" || value.empty()) {
                continue;
            }
            std::istringstream moveInput(value);
            std::string uci;
            moveInput >> uci;
            const Move move = loadedBoard.parseUciMove(uci);
            if (!move.isValid()) {
                error = "存档包含非法走法：" + uci;
                return false;
            }
            const std::string san = chess::sanForMove(loadedBoard, move);
            loadedBoard.makeMove(move, true);
            loadedHistory.push_back({move, san});
        }

        board_ = loadedBoard;
        startFen_ = loadedStart;
        history_ = std::move(loadedHistory);
        settings_ = loadedSettings;
        agreedDraw_ = loadedAgreedDraw;
        error.clear();
        return true;
    }

private:
    Board board_;
    std::string startFen_;
    GameSettings settings_;
    std::vector<MoveRecord> history_;
    bool agreedDraw_ = false;
};

std::string squareText(chess::Piece piece, int square, int selected,
                       const std::vector<Move>& legalTargets, Move lastMove,
                       const UiSettings& settings) {
    const bool isTarget = std::any_of(
        legalTargets.begin(), legalTargets.end(),
        [square](const Move& move) { return move.to == square; });
    const bool isSelected = square == selected;
    const bool isLast =
        lastMove.isValid() &&
        (square == lastMove.from || square == lastMove.to);

    std::string glyph = settings.unicodePieces
                            ? chess::pieceUnicode(piece)
                            : chess::pieceToChar(piece);
    if (glyph == " ") {
        glyph = " ";
    }

    if (!settings.useAnsiColors) {
        if (isTarget && piece == 0U) {
            return isLast ? "(*)" : " * ";
        }
        if (isSelected && piece == 0U) {
            return " . ";
        }
        return " " + glyph + " ";
    }

    std::string background;
    if (isSelected) {
        background = "\x1b[48;5;118m";
    } else if (isTarget) {
        background = "\x1b[48;5;226m";
    } else if (isLast) {
        background = "\x1b[48;5;216m";
    } else {
        background = ((square / 8 + square % 8) & 1) == 0
                         ? "\x1b[48;5;250m"
                         : "\x1b[48;5;94m";
    }

    std::string foreground = "\x1b[30m";
    if (piece != 0U && chess::pieceColor(piece) == Color::White) {
        foreground = "\x1b[97m";
    }
    return background + foreground + " " + glyph + " \x1b[0m";
}

void printBoard(const Board& board, const Move& lastMove, int selected,
                const std::vector<Move>& legalTargets,
                const UiSettings& settings) {
    std::cout << '\n';
    for (int row = 0; row < 8; ++row) {
        const int rank = settings.flipped ? row : 7 - row;
        std::cout << ' ' << (rank + 1) << ' ';
        for (int column = 0; column < 8; ++column) {
            const int file = settings.flipped ? 7 - column : column;
            const int square = rank * 8 + file;
            std::cout << squareText(board.pieceAt(square), square, selected,
                                    legalTargets, lastMove, settings);
        }
        std::cout << "\x1b[0m\n";
    }
    std::cout << "    ";
    for (int column = 0; column < 8; ++column) {
        const int file = settings.flipped ? 7 - column : column;
        std::cout << ' ' << static_cast<char>('a' + file) << ' ';
    }
    std::cout << "\n\n";
}

void printGameHeader(const Board& board, const GameSettings& gameSettings) {
    std::cout << "轮到：" << colorName(board.sideToMove())
              << "  第 " << board.fullmoveNumber() << " 回合";
    if (gameSettings.mode == GameMode::HumanVsAi) {
        std::cout << "  人机模式（玩家执"
                  << colorName(gameSettings.humanColor) << "）";
    } else {
        std::cout << "  双人同机模式";
    }
    std::cout << '\n';
}

void printThinking(const SearchInfo& info) {
    std::cout << "\r思考中… depth=" << info.depth
              << "/" << info.selectiveDepth
              << " score=" << formatScore(info.scoreCentipawns, info.mateIn)
              << " nodes=" << info.nodes
              << " time=" << info.elapsedMilliseconds << "ms"
              << "    " << std::flush;
}

void printHelp() {
    std::cout
        << "命令：\n"
        << "  new                 新局\n"
        << "  undo [N]            悔棋 N 步；人机模式默认撤到玩家回合\n"
        << "  flip                翻转棋盘视角\n"
        << "  fen                 输出当前 FEN\n"
        << "  save [game.txt]     保存到 game.txt 或指定文件\n"
        << "  load [game.txt]     从 game.txt 或指定文件载入\n"
        << "  mode two|ai         切换双人/人机\n"
        << "  side white|black    人机模式选择玩家执棋颜色\n"
        << "  draw                提议和棋；双人模式由双方确认\n"
        << "  ai time 1000        人机每步思考毫秒数\n"
        << "  ai depth 4          人机固定搜索深度\n"
        << "  ascii / unicode     切换棋子字符\n"
        << "  setfen <FEN>        从指定局面开始新对局\n"
        << "  moves               显示 SAN 棋谱\n"
        << "  quit                退出\n"
        << "走法可输入 UCI（如 e2e4、e7e8q）或 SAN（如 Nf3、O-O）。\n";
}

bool isSourceSquare(const std::string& text) {
    const std::string cleaned = lowerCopy(trimCopy(text));
    return cleaned.size() == 2U && chess::parseSquare(cleaned) >= 0;
}

std::optional<Move> chooseTargetMove(const std::vector<Move>& moves,
                                     int targetSquare) {
    std::vector<Move> candidates;
    for (const Move& move : moves) {
        if (move.to == targetSquare) {
            candidates.push_back(move);
        }
    }
    if (candidates.empty()) {
        return std::nullopt;
    }
    if (candidates.size() == 1U) {
        return candidates.front();
    }

    while (true) {
        std::cout << "请选择升变棋子 [q=后 r=车 b=象 n=马]：";
        std::string choice;
        if (!std::getline(std::cin, choice)) {
            return std::nullopt;
        }
        choice = lowerCopy(trimCopy(choice));
        if (choice.empty()) {
            continue;
        }
        const char symbol = choice.front();
        const PieceType promotion =
            symbol == 'q'
                ? PieceType::Queen
                : symbol == 'r'
                      ? PieceType::Rook
                      : symbol == 'b'
                            ? PieceType::Bishop
                            : symbol == 'n' ? PieceType::Knight
                                            : PieceType::None;
        if (promotion == PieceType::None) {
            std::cout << "无效选择。\n";
            continue;
        }
        for (const Move& move : candidates) {
            if (move.promotion == static_cast<std::uint8_t>(promotion)) {
                return move;
            }
        }
    }
}

std::optional<Move> readInteractiveMove(
    ChessGame& game, const UiSettings& uiSettings,
    std::string pendingInput = {}) {
    while (true) {
        std::string input;
        if (!pendingInput.empty()) {
            input = std::move(pendingInput);
            pendingInput.clear();
        } else {
            std::cout
                << "请输入走法（UCI/SAN，或输入起始格查看合法落点）："
                << std::flush;
            if (!std::getline(std::cin, input)) {
                return std::nullopt;
            }
        }
        input = trimCopy(input);
        if (input.empty()) {
            continue;
        }

        Move applied;
        std::string error;
        if (game.applyText(input, error, &applied)) {
            return applied;
        }

        if (!isSourceSquare(input)) {
            std::cout << error << '\n';
            continue;
        }

        const int source = chess::parseSquare(lowerCopy(input));
        const std::vector<Move> legalMoves =
            game.board().legalMovesFrom(source);
        if (legalMoves.empty()) {
            std::cout << "该格棋子没有合法走法。\n";
            continue;
        }

        printBoard(game.board(), game.lastMove(), source, legalMoves,
                   uiSettings);
        while (true) {
            std::cout << "请输入目标格（back 取消选择）：" << std::flush;
            std::string targetInput;
            if (!std::getline(std::cin, targetInput)) {
                return std::nullopt;
            }
            targetInput = lowerCopy(trimCopy(targetInput));
            if (targetInput == "back" || targetInput == "q") {
                break;
            }
            const int target = chess::parseSquare(targetInput);
            if (target < 0) {
                std::cout << "目标格格式错误，例如 e4。\n";
                continue;
            }
            const std::optional<Move> move =
                chooseTargetMove(legalMoves, target);
            if (!move.has_value()) {
                std::cout << "该目标不是此棋子的合法落点。\n";
                continue;
            }
            if (game.applyMove(*move, error)) {
                return *move;
            }
            std::cout << error << '\n';
        }
    }
}

SearchResult askAiMove(Board snapshot, Searcher& searcher,
                       const GameSettings& settings) {
    SearchLimits limits;
    if (settings.aiLimitMode == AiLimitMode::Depth) {
        limits.maxDepth = settings.aiDepth;
    } else {
        limits.moveTimeMs = settings.aiTimeMilliseconds;
    }
    searcher.resetStop();
    auto future = std::async(
        std::launch::async,
        [snapshot = std::move(snapshot), &searcher, limits]() mutable {
            return searcher.search(
                snapshot, limits,
                [](const SearchInfo& info) { printThinking(info); });
        });
    future.wait();
    std::cout << "\n";
    return future.get();
}

void runTerminal(ChessGame& game, UiSettings& uiSettings, Searcher& searcher) {
    std::cout
        << "AI 国际象棋（C++17）\n"
        << "输入 help 查看命令。\n";

    while (true) {
        GameStatus status = game.status();
        printBoard(game.board(), game.lastMove(), -1, {}, uiSettings);
        printGameHeader(game.board(), game.settings());
        if (!status.message.empty()) {
            std::cout << status.message << '\n';
        }
        if (status.over) {
            std::cout << "输入 new 开始新局，或输入 quit 退出。\n";
        } else if (game.isAiTurn()) {
            SearchResult result =
                askAiMove(game.board(), searcher, game.settings());
            Move aiMove = result.bestMove;
            if (!aiMove.isValid()) {
                const std::vector<Move> legal =
                    game.board().generateLegalMoves();
                if (!legal.empty()) {
                    aiMove = legal.front();
                }
            }
            std::string error;
            if (aiMove.isValid() && game.applyMove(aiMove, error)) {
                std::cout << "AI 走法：" << game.history().back().san
                          << " (" << game.board().moveToUci(aiMove) << ")\n";
            }
            continue;
        }
        std::cout << "> " << std::flush;

        std::string line;
        if (!std::getline(std::cin, line)) {
            break;
        }
        if (trimCopy(line).empty()) {
            continue;
        }
        const auto [command, argument] = splitCommand(line);

        if (command == "quit" || command == "exit") {
            break;
        }
        if (command == "help") {
            printHelp();
            continue;
        }
        if (command == "new") {
            game.newGame();
            continue;
        }
        if (command == "flip") {
            uiSettings.flipped = !uiSettings.flipped;
            continue;
        }
        if (command == "fen") {
            std::cout << game.board().fen() << '\n';
            continue;
        }
        if (command == "ascii") {
            uiSettings.unicodePieces = false;
            continue;
        }
        if (command == "unicode") {
            uiSettings.unicodePieces = true;
            continue;
        }
        if (command == "color") {
            uiSettings.useAnsiColors = argument != "off";
            continue;
        }
        if (command == "moves") {
            if (game.history().empty()) {
                std::cout << "暂无走法。\n";
            } else {
                for (std::size_t index = 0; index < game.history().size();
                     ++index) {
                    std::cout << (index / 2 + 1) << (index % 2 == 0 ? ". " : "... ")
                              << game.history()[index].san << ' ';
                }
                std::cout << '\n';
            }
            continue;
        }
        if (command == "undo") {
            int count = game.settings().mode == GameMode::HumanVsAi ? 2 : 1;
            if (!argument.empty()) {
                try {
                    count = std::max(1, std::stoi(argument));
                } catch (...) {
                    std::cout << "undo 参数必须是正整数。\n";
                    continue;
                }
            }
            int actual = 0;
            if (game.undo(count, actual)) {
                std::cout << "已悔棋 " << actual << " 步。\n";
            } else {
                std::cout << "没有可悔棋的走法。\n";
            }
            continue;
        }
        if (command == "save" || command == "load") {
            const std::string path =
                argument.empty() ? "game.txt" : argument;
            std::string error;
            if (command == "save") {
                if (game.save(path, error)) {
                    std::cout << "已保存到 " << path << '\n';
                } else {
                    std::cout << error << '\n';
                }
            } else {
                bool loadedFlip = uiSettings.flipped;
                if (game.load(path, error, loadedFlip)) {
                    uiSettings.flipped = loadedFlip;
                    std::cout << "已载入 " << path << '\n';
                } else {
                    std::cout << error << '\n';
                }
            }
            continue;
        }
        if (command == "mode") {
            if (argument == "two") {
                game.settings().mode = GameMode::TwoPlayer;
            } else if (argument == "ai") {
                game.settings().mode = GameMode::HumanVsAi;
            } else {
                std::cout << "用法：mode two|ai\n";
                continue;
            }
            game.newGame();
            continue;
        }
        if (command == "side") {
            if (argument == "white") {
                game.settings().humanColor = Color::White;
            } else if (argument == "black") {
                game.settings().humanColor = Color::Black;
            } else {
                std::cout << "用法：side white|black\n";
                continue;
            }
            game.newGame();
            continue;
        }
        if (command == "ai") {
            const auto [subcommand, value] = splitCommand(argument);
            try {
                if (subcommand == "time") {
                    game.settings().aiLimitMode = AiLimitMode::Time;
                    game.settings().aiTimeMilliseconds =
                        std::max(50, std::stoi(value));
                } else if (subcommand == "depth") {
                    game.settings().aiLimitMode = AiLimitMode::Depth;
                    game.settings().aiDepth =
                        std::clamp(std::stoi(value), 1, 64);
                } else {
                    std::cout << "用法：ai time 1000 | ai depth 4\n";
                }
            } catch (...) {
                std::cout << "AI 参数无效。\n";
            }
            continue;
        }
        if (command == "setfen") {
            std::string error;
            if (argument.empty()) {
                std::cout << "用法：setfen <完整 FEN>\n";
            } else if (game.setPosition(argument, error)) {
                std::cout << "已设置局面。\n";
            } else {
                std::cout << error << '\n';
            }
            continue;
        }
        if (command == "draw") {
            if (status.over) {
                std::cout << "对局已经结束。\n";
                continue;
            }
            if (game.settings().mode == GameMode::TwoPlayer) {
                std::cout << "双方是否同意和棋？[y/N]：" << std::flush;
                std::string answer;
                if (std::getline(std::cin, answer) &&
                    (lowerCopy(trimCopy(answer)) == "y" ||
                     lowerCopy(trimCopy(answer)) == "yes")) {
                    game.agreeDraw();
                    std::cout << "双方同意和棋。\n";
                } else {
                    std::cout << "和棋提议未获接受。\n";
                }
            } else {
                const int evaluation = chess::evaluate(game.board());
                const int aiPerspective =
                    game.board().sideToMove() == game.settings().humanColor
                        ? -evaluation
                        : evaluation;
                if (aiPerspective <= -50) {
                    game.agreeDraw();
                    std::cout << "AI 接受和棋。\n";
                } else {
                    std::cout << "AI 拒绝和棋。\n";
                }
            }
            continue;
        }

        if (status.over) {
            std::cout << "对局已经结束，请输入 new 或 quit。\n";
            continue;
        }

        const std::optional<Move> humanMove =
            readInteractiveMove(game, uiSettings, line);
        if (!humanMove.has_value()) {
            break;
        }

        if (game.isAiTurn()) {
            const GameStatus afterPlayer = game.status();
            if (afterPlayer.over) {
                continue;
            }
            SearchResult result =
                askAiMove(game.board(), searcher, game.settings());
            Move aiMove = result.bestMove;
            if (!aiMove.isValid()) {
                const std::vector<Move> legal = game.board().generateLegalMoves();
                if (!legal.empty()) {
                    aiMove = legal.front();
                }
            }
            std::string error;
            if (aiMove.isValid() && game.applyMove(aiMove, error)) {
                std::cout << "AI 走法：" << game.history().back().san
                          << " (" << game.board().moveToUci(aiMove) << ")\n";
            } else {
                std::cout << "AI 未找到可执行走法。\n";
            }
        }
    }
}

std::uint64_t perft(Board& board, int depth) {
    if (depth <= 0) {
        return 1;
    }
    const std::vector<Move> moves = board.generateLegalMoves();
    if (depth == 1) {
        return moves.size();
    }
    std::uint64_t nodes = 0;
    for (const Move& move : moves) {
        board.makeMove(move, false);
        nodes += perft(board, depth - 1);
        board.unmakeMove();
    }
    return nodes;
}

bool verifyPerft(const std::string& name, const std::string& fen,
                 const std::vector<std::uint64_t>& expected) {
    bool allCorrect = true;
    for (std::size_t index = 0; index < expected.size(); ++index) {
        const int depth = static_cast<int>(index) + 1;
        Board board = Board::fromFen(fen);
        const auto started = std::chrono::steady_clock::now();
        const std::uint64_t actual = perft(board, depth);
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - started);
        const bool correct = actual == expected[index];
        allCorrect = allCorrect && correct;
        std::cout << name << " depth" << depth << "=" << actual
                  << " expected=" << expected[index]
                  << (correct ? " PASS" : " FAIL") << " (" << elapsed.count()
                  << "ms)\n";
    }
    return allCorrect;
}

bool runSmokeTests() {
    bool pass = true;
    auto check = [&pass](bool condition, const std::string& name) {
        std::cout << name << (condition ? " PASS\n" : " FAIL\n");
        pass = pass && condition;
    };

    Board start;
    check(start.generateLegalMoves().size() == 20U, "初局合法走法数");
    check(start.parseMove("e2e4").isValid(), "UCI 输入解析");

    ChessGame inputGame(GameSettings{});
    std::string inputError;
    check(inputGame.applyText("e2e4", inputError),
          "终端对局输入链路");
    inputGame.agreeDraw();
    check(inputGame.status().over &&
              inputGame.status().message.find("同意和棋") !=
                  std::string::npos,
          "双方同意和棋");

    Board promotion =
        Board::fromFen("7k/P7/8/8/8/8/8/7K w - - 0 1");
    int promotionCount = 0;
    for (const Move& move : promotion.generateLegalMoves()) {
        if (move.from == 48 && move.to == 56) {
            ++promotionCount;
        }
    }
    check(promotionCount == 4, "升变四选一");

    Board enPassant =
        Board::fromFen("rnbqkbnr/ppp1pppp/8/3pP3/8/8/PPPP1PPP/RNBQKBNR w KQkq d6 0 3");
    const Move epMove = enPassant.parseUciMove("e5d6");
    check(epMove.isValid() && epMove.hasFlag(chess::EnPassant),
          "吃过路兵");
    enPassant.makeMove(enPassant.parseUciMove("g1f3"), true);
    check(!enPassant.parseUciMove("e5d6").isValid(),
          "错过后吃过路兵失效");

    Board castlingAttack =
        Board::fromFen("4kr2/8/8/8/8/8/8/R3K2R w KQ - 0 1");
    check(!castlingAttack.parseUciMove("e1g1").isValid(),
          "王经过受攻击格时禁止易位");

    Board legalCastle =
        Board::fromFen("4k3/8/8/8/8/8/8/R3K2R w KQ - 0 1");
    check(legalCastle.parseUciMove("e1g1").isValid() &&
              legalCastle.parseUciMove("e1c1").isValid(),
          "双侧易位");

    Board ambiguous =
        Board::fromFen("4k3/8/8/8/8/1N3N2/8/4K3 w - - 0 1");
    const Move knightMove = ambiguous.parseUciMove("b3d2");
    check(knightMove.isValid() &&
              chess::sanForMove(ambiguous, knightMove) == "Nbd2",
          "SAN 文件消歧义");

    Board rookAmbiguous =
        Board::fromFen("k7/8/8/8/8/4R3/8/4R2K w - - 0 1");
    const Move rookMove = rookAmbiguous.parseUciMove("e1e2");
    check(rookMove.isValid() &&
              chess::sanForMove(rookAmbiguous, rookMove) == "R1e2",
          "SAN 行号消歧义");

    Board checkmate =
        Board::fromFen("7k/6Q1/6K1/8/8/8/8/8 b - - 0 1");
    ChessGame checkmateGame(GameSettings{});
    check(checkmateGame.setPosition(checkmate.fen(), inputError) &&
              checkmateGame.status().over &&
              checkmateGame.status().message.find("将杀") !=
                  std::string::npos,
          "将杀判定");

    Board stalemate =
        Board::fromFen("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1");
    ChessGame stalemateGame(GameSettings{});
    check(stalemateGame.setPosition(stalemate.fen(), inputError) &&
              stalemateGame.status().over &&
              stalemateGame.status().message.find("逼和") !=
                  std::string::npos,
          "逼和判定");

    Board threefold;
    for (const std::string& move :
         {"g1f3", "g8f6", "f3g1", "f6g8", "g1f3", "g8f6",
          "f3g1", "f6g8"}) {
        const Move parsed = threefold.parseUciMove(move);
        check(parsed.isValid(), "三次重复测试走法 " + move);
        threefold.makeMove(parsed, true);
    }
    check(threefold.repetitionCount() == 3, "三次重复局面计数");

    Board fiftyMove =
        Board::fromFen("7k/8/8/8/8/8/5N2/7K w - - 100 51");
    ChessGame fiftyGame(GameSettings{});
    check(fiftyGame.setPosition(fiftyMove.fen(), inputError) &&
              fiftyGame.status().over &&
              fiftyGame.status().message.find("50 回合") !=
                  std::string::npos,
          "50 回合规则");

    Board seventyFive =
        Board::fromFen("7k/8/8/8/8/8/5N2/7K w - - 150 76");
    ChessGame seventyFiveGame(GameSettings{});
    check(seventyFiveGame.setPosition(seventyFive.fen(), inputError) &&
              seventyFiveGame.status().over &&
              seventyFiveGame.status().message.find("75 回合") !=
                  std::string::npos,
          "75 回合强制和棋");

    Board sameColorBishops =
        Board::fromFen("4k3/8/8/8/8/2B5/8/2b1K3 w - - 0 1");
    check(sameColorBishops.isInsufficientMaterial(),
          "同色格双象子力不足");

    const std::string fen = start.fen();
    check(fen ==
              "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
          "FEN 往返");
    return pass;
}

int runSelfTest() {
    const std::string initial =
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    const std::string kiwipete =
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1";

    bool pass = runSmokeTests();
    pass = verifyPerft(
               "初局", initial,
               {20, 400, 8902, 197281, 4865609}) &&
           pass;
    pass = verifyPerft("Kiwipete", kiwipete, {48, 2039, 97862}) && pass;
    std::cout << (pass ? "全部自测通过" : "自测失败") << '\n';
    return pass ? 0 : 1;
}

class UciEngine {
public:
    void run() {
        std::string line;
        while (std::getline(std::cin, line)) {
            handle(trimCopy(line));
        }
        stopSearch();
    }

private:
    Board board_;
    Searcher searcher_;
    std::thread searchThread_;
    std::atomic<bool> searchActive_{false};
    std::mutex outputMutex_;

    void writeLine(const std::string& text) {
        std::lock_guard<std::mutex> lock(outputMutex_);
        std::cout << text << '\n' << std::flush;
    }

    void stopSearch() {
        searcher_.stop();
        if (searchThread_.joinable()) {
            searchThread_.join();
        }
        searchActive_.store(false, std::memory_order_relaxed);
    }

    void handlePosition(const std::string& argument) {
        stopSearch();
        std::istringstream input(argument);
        std::vector<std::string> tokens;
        for (std::string token; input >> token;) {
            tokens.push_back(token);
        }
        if (tokens.empty()) {
            return;
        }

        std::size_t index = 0;
        if (tokens[index] == "startpos") {
            board_ = Board();
            ++index;
        } else if (tokens[index] == "fen") {
            ++index;
            std::vector<std::string> fenParts;
            while (index < tokens.size() && tokens[index] != "moves") {
                fenParts.push_back(tokens[index]);
                ++index;
            }
            std::ostringstream fen;
            for (std::size_t part = 0; part < fenParts.size(); ++part) {
                if (part != 0U) {
                    fen << ' ';
                }
                fen << fenParts[part];
            }
            if (!board_.setFen(fen.str())) {
                return;
            }
        }

        if (index < tokens.size() && tokens[index] == "moves") {
            ++index;
            for (; index < tokens.size(); ++index) {
                const Move move = board_.parseUciMove(tokens[index]);
                if (!move.isValid()) {
                    break;
                }
                board_.makeMove(move, true);
            }
        }
        board_.clearUndoStack();
    }

    void handleGo(const std::string& argument) {
        stopSearch();
        std::istringstream input(argument);
        std::vector<std::string> tokens;
        for (std::string token; input >> token;) {
            tokens.push_back(token);
        }

        SearchLimits limits;
        int whiteTime = 0;
        int blackTime = 0;
        for (std::size_t index = 0; index < tokens.size(); ++index) {
            const std::string& token = tokens[index];
            if (token == "infinite") {
                limits.infinite = true;
                limits.maxDepth = 64;
            } else if (token == "depth" && index + 1 < tokens.size()) {
                try {
                    limits.maxDepth =
                        std::clamp(std::stoi(tokens[++index]), 1, 64);
                } catch (...) {
                    limits.maxDepth = 4;
                }
            } else if (token == "movetime" && index + 1 < tokens.size()) {
                try {
                    limits.moveTimeMs = std::max(1, std::stoi(tokens[++index]));
                } catch (...) {
                    limits.moveTimeMs = 1000;
                }
            } else if (token == "wtime" && index + 1 < tokens.size()) {
                try {
                    whiteTime = std::max(0, std::stoi(tokens[++index]));
                } catch (...) {
                    whiteTime = 0;
                }
            } else if (token == "btime" && index + 1 < tokens.size()) {
                try {
                    blackTime = std::max(0, std::stoi(tokens[++index]));
                } catch (...) {
                    blackTime = 0;
                }
            }
        }

        if (limits.moveTimeMs == 0 && !limits.infinite &&
            limits.maxDepth == 0) {
            const int remaining =
                board_.sideToMove() == Color::White ? whiteTime : blackTime;
            if (remaining > 0) {
                limits.moveTimeMs = std::clamp(remaining / 30, 50, 3000);
            }
        }
        if (limits.maxDepth == 0 && limits.moveTimeMs == 0 &&
            !limits.infinite) {
            limits.maxDepth = 4;
        }

        searcher_.resetStop();
        const Board snapshot = board_;
        searchActive_.store(true, std::memory_order_relaxed);
        searchThread_ = std::thread(
            [this, snapshot, limits]() {
                const SearchResult result = searcher_.search(
                    snapshot, limits,
                    [this](const SearchInfo& info) {
                        std::ostringstream line;
                        line << "info depth " << info.depth;
                        if (info.selectiveDepth > info.depth) {
                            line << " seldepth " << info.selectiveDepth;
                        }
                        if (info.mateIn != 0) {
                            line << " score mate " << info.mateIn;
                        } else {
                            line << " score cp " << info.scoreCentipawns;
                        }
                        line << " nodes " << info.nodes << " time "
                             << info.elapsedMilliseconds << " pv";
                        for (const Move& move : info.principalVariation) {
                            line << ' ' << board_.moveToUci(move);
                        }
                        writeLine(line.str());
                    });
                const std::string best =
                    result.bestMove.isValid()
                        ? snapshot.moveToUci(result.bestMove)
                        : "0000";
                writeLine("bestmove " + best);
                searchActive_.store(false, std::memory_order_relaxed);
            });
    }

    void handleAppState() {
        const std::vector<Move> legalMoves = board_.generateLegalMoves();
        std::string status = "ongoing";
        if (legalMoves.empty()) {
            status = board_.isKingInCheck(board_.sideToMove())
                         ? "checkmate"
                         : "stalemate";
        } else if (board_.halfmoveClock() >= 150) {
            status = "draw_75";
        } else if (board_.halfmoveClock() >= 100) {
            status = "draw_50";
        } else if (board_.repetitionCount() >= 3) {
            status = "draw_repetition";
        } else if (board_.isInsufficientMaterial()) {
            status = "draw_material";
        } else if (board_.isKingInCheck(board_.sideToMove())) {
            status = "check";
        }

        std::ostringstream output;
        output << "appstate {\"fen\":\"" << board_.fen()
               << "\",\"turn\":\""
               << (board_.sideToMove() == Color::White ? "white" : "black")
               << "\",\"status\":\"" << status
               << "\",\"check\":"
               << (board_.isKingInCheck(board_.sideToMove()) ? "true" : "false")
               << ",\"legal\":[";
        for (std::size_t index = 0; index < legalMoves.size(); ++index) {
            if (index != 0U) {
                output << ',';
            }
            output << '"' << board_.moveToUci(legalMoves[index]) << '"';
        }
        output << "]}";
        writeLine(output.str());
    }

    void handle(const std::string& line) {
        const auto [command, argument] = splitCommand(line);
        if (command == "uci") {
            writeLine("id name AI Chess C++17");
            writeLine("id author OpenAI Codex");
            writeLine("option name Hash type spin default 64 min 64 max 64");
            writeLine("uciok");
        } else if (command == "isready") {
            writeLine("readyok");
        } else if (command == "ucinewgame") {
            stopSearch();
            searcher_.clear();
        } else if (command == "position") {
            handlePosition(argument);
        } else if (command == "go") {
            handleGo(argument);
        } else if (command == "stop") {
            stopSearch();
        } else if (command == "appstate") {
            stopSearch();
            handleAppState();
        } else if (command == "setoption") {
            // 当前实现按规格固定 64 MiB 置换表。
        } else if (command == "quit") {
            stopSearch();
            std::exit(0);
        }
    }
};

GameSettings chooseGameSettings(bool hasCommandLineMode) {
    GameSettings settings;
    settings.mode = GameMode::HumanVsAi;
    if (hasCommandLineMode) {
        return settings;
    }

    std::cout << "请选择对局模式：\n"
              << "  1. 双人同机（默认）\n"
              << "  2. 人机对战\n"
              << "> " << std::flush;
    std::string modeChoice;
    if (std::getline(std::cin, modeChoice) && trimCopy(modeChoice) == "2") {
        settings.mode = GameMode::HumanVsAi;
        std::cout << "玩家执白？[Y/n]：";
        std::string sideChoice;
        if (std::getline(std::cin, sideChoice)) {
            sideChoice = lowerCopy(trimCopy(sideChoice));
            if (sideChoice == "n" || sideChoice == "no") {
                settings.humanColor = Color::Black;
            }
        }
    } else {
        settings.mode = GameMode::TwoPlayer;
    }
    return settings;
}

int parsePerftDepth(const std::string& value) {
    try {
        return std::clamp(std::stoi(value), 1, 8);
    } catch (...) {
        return 4;
    }
}

}  // 匿名命名空间

int main(int argc, char* argv[]) {
    bool explicitMode = false;
    GameSettings settings;
    UiSettings uiSettings;

    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        if (argument == "--uci") {
            UciEngine engine;
            engine.run();
            return 0;
        }
        if (argument == "--self-test") {
            return runSelfTest();
        }
        if (argument == "--perft") {
            const int depth =
                index + 1 < argc ? parsePerftDepth(argv[++index]) : 4;
            std::string fen =
                "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
            if (index + 1 < argc) {
                std::ostringstream fenBuilder;
                for (int part = index + 1; part < argc; ++part) {
                    if (part != index + 1) {
                        fenBuilder << ' ';
                    }
                    fenBuilder << argv[part];
                }
                const std::string candidate = fenBuilder.str();
                Board parsed;
                if (parsed.setFen(candidate)) {
                    fen = candidate;
                }
            }
            Board board;
            if (!board.setFen(fen)) {
                std::cerr << "FEN 无效。\n";
                return 2;
            }
            std::cout << "perft depth=" << depth << " nodes="
                      << perft(board, depth) << '\n';
            return 0;
        }
        if (argument == "--ai") {
            settings.mode = GameMode::HumanVsAi;
            explicitMode = true;
        } else if (argument == "--two-player") {
            settings.mode = GameMode::TwoPlayer;
            explicitMode = true;
        } else if (argument == "--ai-black") {
            settings.mode = GameMode::HumanVsAi;
            settings.humanColor = Color::Black;
            explicitMode = true;
        } else if (argument == "--ascii") {
            uiSettings.unicodePieces = false;
        } else if (argument == "--no-color") {
            uiSettings.useAnsiColors = false;
        }
    }

    if (!explicitMode) {
        settings = chooseGameSettings(false);
    }

    ChessGame game(settings);
    Searcher searcher;
    runTerminal(game, uiSettings, searcher);
    return 0;
}
