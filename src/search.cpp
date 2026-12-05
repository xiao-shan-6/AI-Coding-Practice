#include "search.hpp"

#include "eval.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace chess {
namespace {

constexpr int Infinity = 32000;

constexpr std::array<int, 7> moveMaterial = {
    0, 100, 320, 330, 500, 900, 0
};

int packedPromotion(int value) {
    return value & 7;
}

}  // 匿名命名空间

Searcher::Searcher() : table_(TableEntries) {}

void Searcher::resetStop() {
    stopRequested_.store(false, std::memory_order_relaxed);
}

void Searcher::stop() {
    stopRequested_.store(true, std::memory_order_relaxed);
}

bool Searcher::isSearching() const {
    return searching_.load(std::memory_order_relaxed);
}

void Searcher::clear() {
    std::fill(table_.begin(), table_.end(), TranspositionEntry{});
    for (auto& killerPair : killers_) {
        killerPair[0] = 0;
        killerPair[1] = 0;
    }
    for (auto& colorHistory : history_) {
        for (auto& fromHistory : colorHistory) {
            std::fill(std::begin(fromHistory), std::end(fromHistory), 0);
        }
    }
}

bool Searcher::shouldStop() {
    if (stopRequested_.load(std::memory_order_relaxed)) {
        searchAborted_ = true;
        return true;
    }
    if (useDeadline_ && (nodes_ & 1023U) == 0U &&
        std::chrono::steady_clock::now() >= deadline_) {
        searchAborted_ = true;
        stopRequested_.store(true, std::memory_order_relaxed);
        return true;
    }
    return false;
}

std::uint32_t Searcher::encodeMove(const Move& move) const {
    return static_cast<std::uint32_t>(move.from) |
           (static_cast<std::uint32_t>(move.to) << 6U) |
           (static_cast<std::uint32_t>(packedPromotion(move.promotion)) << 12U) |
           (static_cast<std::uint32_t>(move.flags) << 15U);
}

Move Searcher::decodeMove(std::uint32_t encoded) const {
    if (encoded == 0U) {
        return {};
    }
    Move move;
    move.from = static_cast<std::uint8_t>(encoded & 63U);
    move.to = static_cast<std::uint8_t>((encoded >> 6U) & 63U);
    move.promotion = static_cast<std::uint8_t>((encoded >> 12U) & 7U);
    move.flags = static_cast<std::uint8_t>((encoded >> 15U) & 15U);
    return move;
}

int Searcher::scoreMove(const Board& board, const Move& move,
                        const Move& ttMove, int ply) const {
    if (move.from == ttMove.from && move.to == ttMove.to &&
        move.promotion == ttMove.promotion) {
        return 2'000'000;
    }

    int score = 0;
    const Piece attacker = board.pieceAt(move.from);
    Piece victim = board.pieceAt(move.to);
    if (move.hasFlag(EnPassant)) {
        victim = makePiece(opposite(pieceColor(attacker)), PieceType::Pawn);
    }
    if (victim != 0U) {
        score += 1'000'000 +
                 moveMaterial[static_cast<std::size_t>(pieceType(victim))] * 10 -
                 moveMaterial[static_cast<std::size_t>(pieceType(attacker))];
    }
    if (move.promotion != 0U) {
        score += 500'000 +
                 moveMaterial[static_cast<std::size_t>(move.promotion)];
    }

    if (ply >= 0 && ply < 64) {
        if (encodeMove(move) ==
            static_cast<std::uint32_t>(killers_[ply][0])) {
            score += 800'000;
        } else if (encodeMove(move) ==
                   static_cast<std::uint32_t>(killers_[ply][1])) {
            score += 700'000;
        }
    }

    const int color = static_cast<int>(pieceColor(attacker));
    score += history_[color][move.from][move.to];
    return score;
}

void Searcher::orderMoves(const Board& board, std::vector<Move>& moves,
                          const Move& ttMove, int ply) const {
    std::stable_sort(
        moves.begin(), moves.end(),
        [this, &board, &ttMove, ply](const Move& left, const Move& right) {
            return scoreMove(board, left, ttMove, ply) >
                   scoreMove(board, right, ttMove, ply);
        });
}

void Searcher::recordCutoff(const Move& move, int ply, int depth) {
    (void)depth;
    if (move.hasFlag(Capture) || move.promotion != 0U || ply >= 64) {
        return;
    }
    const std::uint32_t encoded = encodeMove(move);
    if (killers_[ply][0] != static_cast<int>(encoded)) {
        killers_[ply][1] = killers_[ply][0];
        killers_[ply][0] = static_cast<int>(encoded);
    }
}

int Searcher::quiescence(Board& board, int ply, int alpha, int beta,
                         int qdepth) {
    ++nodes_;
    if (shouldStop()) {
        return 0;
    }
    selectiveDepth_ = std::max(selectiveDepth_, ply);

    const bool inCheck = board.isKingInCheck(board.sideToMove());
    std::vector<Move> moves = board.generateLegalMoves(!inCheck);
    if (moves.empty()) {
        return inCheck ? -MateScore + ply : 0;
    }
    if (board.halfmoveClock() >= 100 || board.repetitionCount() >= 3 ||
        board.isInsufficientMaterial()) {
        return 0;
    }

    if (inCheck && qdepth <= 0) {
        return evaluate(board);
    }

    if (!inCheck) {
        const int standPat = evaluate(board);
        if (standPat >= beta) {
            return beta;
        }
        if (standPat > alpha) {
            alpha = standPat;
        }
        if (qdepth <= 0) {
            return alpha;
        }
    }

    orderMoves(board, moves, {}, ply);
    int bestScore = inCheck ? -Infinity : alpha;
    for (const Move& move : moves) {
        const Color movingColor = board.sideToMove();
        if (!board.makeMove(move, false)) {
            continue;
        }
        const int score =
            -quiescence(board, ply + 1, -beta, -alpha, qdepth - 1);
        board.unmakeMove();
        if (searchAborted_) {
            return 0;
        }
        if (score > bestScore) {
            bestScore = score;
        }
        if (score > alpha) {
            alpha = score;
        }
        if (alpha >= beta) {
            if (pieceType(board.pieceAt(move.from)) != PieceType::Pawn) {
                recordCutoff(move, ply, 0);
            }
            (void)movingColor;
            return beta;
        }
    }
    return bestScore;
}

int Searcher::negamax(Board& board, int depth, int ply, int alpha, int beta,
                      bool allowNull) {
    ++nodes_;
    if (shouldStop()) {
        return 0;
    }
    selectiveDepth_ = std::max(selectiveDepth_, ply);

    std::vector<Move> moves = board.generateLegalMoves();
    if (moves.empty()) {
        return board.isKingInCheck(board.sideToMove()) ? -MateScore + ply
                                                       : 0;
    }
    if (board.halfmoveClock() >= 100 || board.repetitionCount() >= 3 ||
        board.isInsufficientMaterial()) {
        return 0;
    }
    if (depth <= 0) {
        return quiescence(board, ply, alpha, beta, 8);
    }

    TranspositionEntry& entry =
        table_[static_cast<std::size_t>(board.hash()) & (TableEntries - 1U)];
    Move ttMove{};
    if (entry.key == board.hash()) {
        ttMove = decodeMove(entry.move);
        if (entry.depth >= depth) {
            int ttScore = entry.score;
            if (ttScore > MateThreshold) {
                ttScore -= ply;
            } else if (ttScore < -MateThreshold) {
                ttScore += ply;
            }
            if (entry.bound == Bound::Exact) {
                return ttScore;
            }
            if (entry.bound == Bound::Lower && ttScore >= beta) {
                return ttScore;
            }
            if (entry.bound == Bound::Upper && ttScore <= alpha) {
                return ttScore;
            }
        }
    }

    (void)allowNull;

    orderMoves(board, moves, ttMove, ply);
    const int originalAlpha = alpha;
    int bestScore = -Infinity;
    Move bestMove{};

    for (const Move& move : moves) {
        if (!board.makeMove(move, false)) {
            continue;
        }
        int score = 0;
        if (ply == 0) {
            score = -negamax(board, depth - 1, ply + 1, -beta, -alpha,
                             allowNull);
        } else {
            score = -negamax(board, depth - 1, ply + 1, -beta, -alpha,
                             allowNull);
        }
        board.unmakeMove();
        if (searchAborted_) {
            return 0;
        }

        if (score > bestScore) {
            bestScore = score;
            bestMove = move;
        }
        if (score > alpha) {
            alpha = score;
        }
        if (alpha >= beta) {
            if (pieceType(board.pieceAt(move.from)) != PieceType::Pawn) {
                recordCutoff(move, ply, depth);
                const Color color = pieceColor(board.pieceAt(move.from));
                history_[static_cast<int>(color)][move.from][move.to] +=
                    depth * depth;
            }
            break;
        }
    }

    TranspositionEntry replacement;
    replacement.key = board.hash();
    replacement.depth = static_cast<std::int8_t>(std::min(depth, 127));
    replacement.move = encodeMove(bestMove);
    replacement.bound =
        bestScore <= originalAlpha
            ? Bound::Upper
            : (bestScore >= beta ? Bound::Lower : Bound::Exact);
    int storedScore = bestScore;
    if (storedScore > MateThreshold) {
        storedScore += ply;
    } else if (storedScore < -MateThreshold) {
        storedScore -= ply;
    }
    replacement.score =
        static_cast<std::int16_t>(std::clamp(storedScore, -32000, 32000));
    entry = replacement;
    return bestScore;
}

std::vector<Move> Searcher::extractPrincipalVariation(
    const Board& originalBoard, int maximumDepth) const {
    Board board = originalBoard;
    std::vector<Move> variation;

    for (int ply = 0; ply < maximumDepth; ++ply) {
        const TranspositionEntry& entry =
            table_[static_cast<std::size_t>(board.hash()) &
                   (TableEntries - 1U)];
        if (entry.key != board.hash() || entry.move == 0U) {
            break;
        }
        const Move candidate = decodeMove(entry.move);
        const std::vector<Move> legalMoves = board.generateLegalMoves();
        const bool legal = std::any_of(
            legalMoves.begin(), legalMoves.end(), [&candidate](const Move& move) {
                return candidate.from == move.from && candidate.to == move.to &&
                       candidate.promotion == move.promotion;
            });
        if (!legal) {
            break;
        }
        variation.push_back(candidate);
        board.makeMove(candidate, false);
        if (board.isKingInCheck(board.sideToMove())) {
            const std::vector<Move> replies = board.generateLegalMoves();
            if (replies.empty()) {
                break;
            }
        }
    }
    return variation;
}

SearchResult Searcher::search(const Board& board, const SearchLimits& limits,
                              const InfoCallback& callback) {
    searching_.store(true, std::memory_order_relaxed);
    searchAborted_ = false;
    nodes_ = 0;
    selectiveDepth_ = 0;
    useDeadline_ = limits.moveTimeMs > 0;
    if (useDeadline_) {
        deadline_ = std::chrono::steady_clock::now() +
                    std::chrono::milliseconds(std::max(1, limits.moveTimeMs));
    }

    const auto started = std::chrono::steady_clock::now();
    int maximumDepth = limits.maxDepth;
    if (maximumDepth <= 0) {
        maximumDepth = (useDeadline_ || limits.infinite) ? 64 : 4;
    }

    Board workingBoard = board;
    const std::vector<Move> rootMoves = workingBoard.generateLegalMoves();
    SearchResult result;
    if (rootMoves.empty()) {
        result.completed = true;
        searching_.store(false, std::memory_order_relaxed);
        return result;
    }

    result.bestMove = rootMoves.front();
    result.completed = false;

    for (int depth = 1; depth <= maximumDepth; ++depth) {
        int alpha = -Infinity;
        const int beta = Infinity;
        int bestScore = -Infinity;
        Move bestThisDepth{};
        std::vector<Move> orderedRootMoves = rootMoves;
        const TranspositionEntry& previousRootEntry =
            table_[static_cast<std::size_t>(workingBoard.hash()) &
                   (TableEntries - 1U)];
        const Move rootTtMove =
            previousRootEntry.key == workingBoard.hash()
                ? decodeMove(previousRootEntry.move)
                : Move{};
        orderMoves(workingBoard, orderedRootMoves, rootTtMove, 0);

        for (const Move& move : orderedRootMoves) {
            const Color movingColor = workingBoard.sideToMove();
            if (!workingBoard.makeMove(move, false)) {
                continue;
            }
            const int score = -negamax(
                workingBoard, depth - 1, 1, -beta, -alpha, true);
            workingBoard.unmakeMove();
            (void)movingColor;
            if (searchAborted_) {
                break;
            }
            if (score > bestScore) {
                bestScore = score;
                bestThisDepth = move;
            }
            if (score > alpha) {
                alpha = score;
            }
        }

        if (searchAborted_ && depth > 1) {
            break;
        }
        if (!bestThisDepth.isValid()) {
            break;
        }

        result.bestMove = bestThisDepth;
        result.scoreCentipawns = bestScore;
        result.depth = depth;
        result.nodes = nodes_;

        TranspositionEntry& rootEntry =
            table_[static_cast<std::size_t>(workingBoard.hash()) &
                   (TableEntries - 1U)];
        rootEntry.key = workingBoard.hash();
        rootEntry.depth = static_cast<std::int8_t>(std::min(depth, 127));
        rootEntry.bound = Bound::Exact;
        rootEntry.move = encodeMove(bestThisDepth);
        rootEntry.score =
            static_cast<std::int16_t>(std::clamp(bestScore, -32000, 32000));

        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - started);
        SearchInfo info;
        info.depth = depth;
        info.selectiveDepth = selectiveDepth_;
        info.scoreCentipawns = bestScore;
        if (bestScore > MateThreshold) {
            info.mateIn = (MateScore - bestScore + 1) / 2;
        } else if (bestScore < -MateThreshold) {
            info.mateIn = -((-MateScore - bestScore + 1) / 2);
        }
        info.nodes = nodes_;
        info.elapsedMilliseconds = elapsed.count();
        info.principalVariation =
            extractPrincipalVariation(workingBoard, depth);
        info.stopped = searchAborted_;
        if (callback) {
            callback(info);
        }

        if (std::abs(bestScore) >= MateThreshold || searchAborted_) {
            break;
        }
    }

    result.nodes = nodes_;
    result.completed = !searchAborted_;
    searching_.store(false, std::memory_order_relaxed);
    stopRequested_.store(false, std::memory_order_relaxed);
    return result;
}

}  // 命名空间 chess
