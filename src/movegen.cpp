#include "chess.hpp"

namespace chess {
namespace {

void addMove(std::vector<Move>& moves, int from, int to, int promotion,
             std::uint8_t flags) {
    Move move;
    move.from = static_cast<std::uint8_t>(from);
    move.to = static_cast<std::uint8_t>(to);
    move.promotion = static_cast<std::uint8_t>(promotion);
    move.flags = flags;
    moves.push_back(move);
}

bool isEnemy(Piece piece, Color color) {
    return piece != 0U && pieceColor(piece) != color &&
           pieceType(piece) != PieceType::King;
}

bool isEmpty(const Board& board, int square) {
    return board.pieceAt(square) == 0U;
}

void addPawnMove(std::vector<Move>& moves, int from, int to, bool capture,
                 bool tacticalOnly) {
    const int targetRank = to / 8;
    std::uint8_t flags = capture ? Capture : 0U;
    if (targetRank == 0 || targetRank == 7) {
        for (PieceType promotion :
             {PieceType::Queen, PieceType::Rook, PieceType::Bishop,
              PieceType::Knight}) {
            addMove(moves, from, to, static_cast<int>(promotion), flags);
        }
    } else if (!tacticalOnly) {
        addMove(moves, from, to, 0, flags);
    }
}

}  // 匿名命名空间

std::vector<Move> Board::generatePseudoMoves(bool tacticalOnly) const {
    std::vector<Move> moves;
    moves.reserve(64);

    const Color movingColor = sideToMove_;

    for (int from = 0; from < 64; ++from) {
        const Piece piece = squares_[from];
        if (piece == 0U || pieceColor(piece) != movingColor) {
            continue;
        }

        const int rank = from / 8;
        const int file = from % 8;
        const PieceType type = pieceType(piece);

        if (type == PieceType::Pawn) {
            const int direction = movingColor == Color::White ? 1 : -1;
            const int startRank = movingColor == Color::White ? 1 : 6;
            const int nextRank = rank + direction;

            if (nextRank >= 0 && nextRank < 8) {
                const int oneStep = nextRank * 8 + file;
                if (isEmpty(*this, oneStep)) {
                    addPawnMove(moves, from, oneStep, false, tacticalOnly);

                    const int doubleRank = rank + 2 * direction;
                    if (!tacticalOnly && rank == startRank &&
                        doubleRank >= 0 && doubleRank < 8) {
                        const int doubleStep = doubleRank * 8 + file;
                        if (isEmpty(*this, doubleStep)) {
                            addMove(moves, from, doubleStep, 0, DoublePawnPush);
                        }
                    }
                }

                for (int deltaFile : {-1, 1}) {
                    const int captureFile = file + deltaFile;
                    if (captureFile < 0 || captureFile >= 8) {
                        continue;
                    }
                    const int captureSquare = nextRank * 8 + captureFile;
                    if (isEnemy(pieceAt(captureSquare), movingColor)) {
                        addPawnMove(moves, from, captureSquare, true,
                                    tacticalOnly);
                    } else if (captureSquare == enPassantSquare_ &&
                               isEmpty(*this, captureSquare)) {
                        addMove(
                            moves, from, captureSquare, 0,
                            static_cast<std::uint8_t>(Capture | EnPassant));
                    }
                }
            }
            continue;
        }

        if (type == PieceType::Knight) {
            static constexpr int offsets[8][2] = {
                {1, 2},   {2, 1},   {2, -1},  {1, -2},
                {-1, -2}, {-2, -1}, {-2, 1},  {-1, 2}
            };
            for (const auto& offset : offsets) {
                const int targetRank = rank + offset[0];
                const int targetFile = file + offset[1];
                if (targetRank < 0 || targetRank >= 8 || targetFile < 0 ||
                    targetFile >= 8) {
                    continue;
                }
                const int to = targetRank * 8 + targetFile;
                const Piece target = pieceAt(to);
                if (target == 0U) {
                    if (!tacticalOnly) {
                        addMove(moves, from, to, 0, 0);
                    }
                } else if (isEnemy(target, movingColor)) {
                    addMove(moves, from, to, 0, Capture);
                }
            }
            continue;
        }

        if (type == PieceType::Bishop || type == PieceType::Rook ||
            type == PieceType::Queen) {
            struct Direction {
                int rank;
                int file;
            };
            static constexpr Direction rayDirections[8] = {
                {1, 0},  {-1, 0}, {0, 1},  {0, -1},
                {1, 1},  {1, -1}, {-1, 1}, {-1, -1}
            };
            const bool orthogonal =
                type == PieceType::Rook || type == PieceType::Queen;
            const bool diagonal =
                type == PieceType::Bishop || type == PieceType::Queen;

            for (int index = 0; index < 8; ++index) {
                const Direction& direction = rayDirections[index];
                const bool isDiagonalDirection =
                    direction.rank != 0 && direction.file != 0;
                if ((isDiagonalDirection && !diagonal) ||
                    (!isDiagonalDirection && !orthogonal)) {
                    continue;
                }
                int targetRank = rank + direction.rank;
                int targetFile = file + direction.file;
                while (targetRank >= 0 && targetRank < 8 && targetFile >= 0 &&
                       targetFile < 8) {
                    const int to = targetRank * 8 + targetFile;
                    const Piece target = pieceAt(to);
                    if (target == 0U) {
                        if (!tacticalOnly) {
                            addMove(moves, from, to, 0, 0);
                        }
                    } else {
                        if (isEnemy(target, movingColor)) {
                            addMove(moves, from, to, 0, Capture);
                        }
                        break;
                    }
                    targetRank += direction.rank;
                    targetFile += direction.file;
                }
            }
            continue;
        }

        if (type == PieceType::King) {
            static constexpr int offsets[8][2] = {
                {1, 0},  {1, 1},  {0, 1},  {-1, 1},
                {-1, 0}, {-1, -1}, {0, -1}, {1, -1}
            };
            for (const auto& offset : offsets) {
                const int targetRank = rank + offset[0];
                const int targetFile = file + offset[1];
                if (targetRank < 0 || targetRank >= 8 || targetFile < 0 ||
                    targetFile >= 8) {
                    continue;
                }
                const int to = targetRank * 8 + targetFile;
                const Piece target = pieceAt(to);
                if (target == 0U) {
                    if (!tacticalOnly) {
                        addMove(moves, from, to, 0, 0);
                    }
                } else if (isEnemy(target, movingColor)) {
                    addMove(moves, from, to, 0, Capture);
                }
            }

            if (!tacticalOnly) {
                if (movingColor == Color::White && from == 4) {
                    if ((castlingRights_ & WhiteKingSide) != 0U &&
                        squares_[5] == 0U && squares_[6] == 0U &&
                        squares_[7] == makePiece(Color::White, PieceType::Rook) &&
                        !isSquareAttacked(4, Color::Black) &&
                        !isSquareAttacked(5, Color::Black) &&
                        !isSquareAttacked(6, Color::Black)) {
                        addMove(moves, 4, 6, 0, Castle);
                    }
                    if ((castlingRights_ & WhiteQueenSide) != 0U &&
                        squares_[1] == 0U && squares_[2] == 0U &&
                        squares_[3] == 0U &&
                        squares_[0] == makePiece(Color::White, PieceType::Rook) &&
                        !isSquareAttacked(4, Color::Black) &&
                        !isSquareAttacked(3, Color::Black) &&
                        !isSquareAttacked(2, Color::Black)) {
                        addMove(moves, 4, 2, 0, Castle);
                    }
                } else if (movingColor == Color::Black && from == 60) {
                    if ((castlingRights_ & BlackKingSide) != 0U &&
                        squares_[61] == 0U && squares_[62] == 0U &&
                        squares_[63] == makePiece(Color::Black, PieceType::Rook) &&
                        !isSquareAttacked(60, Color::White) &&
                        !isSquareAttacked(61, Color::White) &&
                        !isSquareAttacked(62, Color::White)) {
                        addMove(moves, 60, 62, 0, Castle);
                    }
                    if ((castlingRights_ & BlackQueenSide) != 0U &&
                        squares_[57] == 0U && squares_[58] == 0U &&
                        squares_[59] == 0U &&
                        squares_[56] == makePiece(Color::Black, PieceType::Rook) &&
                        !isSquareAttacked(60, Color::White) &&
                        !isSquareAttacked(59, Color::White) &&
                        !isSquareAttacked(58, Color::White)) {
                        addMove(moves, 60, 58, 0, Castle);
                    }
                }
            }
        }
    }
    return moves;
}

std::vector<Move> Board::generateLegalMoves(bool tacticalOnly) {
    const std::vector<Move> pseudoMoves = generatePseudoMoves(tacticalOnly);
    std::vector<Move> legalMoves;
    legalMoves.reserve(pseudoMoves.size());

    for (const Move& move : pseudoMoves) {
        const Color movingColor = sideToMove_;
        if (!makeMove(move, false)) {
            continue;
        }
        if (!isKingInCheck(movingColor)) {
            legalMoves.push_back(move);
        }
        unmakeMove();
    }
    return legalMoves;
}

std::vector<Move> Board::legalMovesFrom(int fromSquare) {
    std::vector<Move> result;
    const std::vector<Move> moves = generateLegalMoves();
    for (const Move& move : moves) {
        if (move.from == fromSquare) {
            result.push_back(move);
        }
    }
    return result;
}

}  // 命名空间 chess
