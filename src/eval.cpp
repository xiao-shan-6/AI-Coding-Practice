#include "eval.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>

namespace chess {
namespace {

constexpr std::array<int, 7> materialValues = {
    0, 100, 320, 330, 500, 900, 0
};

constexpr std::array<int, 7> phaseWeights = {
    0, 0, 1, 1, 2, 4, 0
};

int centerDistance(int square) {
    const int rank = square / 8;
    const int file = square % 8;
    return std::abs(file - 3) + std::abs(file - 4) +
           std::abs(rank - 3) + std::abs(rank - 4);
}

int pawnTable(int square, bool endgame) {
    const int rank = square / 8;
    const int file = square % 8;
    static constexpr std::array<int, 8> openingByRank = {
        0, 0, 4, 9, 18, 32, 52, 0
    };
    static constexpr std::array<int, 8> endgameByRank = {
        0, 0, 6, 12, 24, 44, 70, 0
    };
    const int centerBonus = std::max(0, 3 - std::abs(file - 3));
    return (endgame ? endgameByRank[rank] : openingByRank[rank]) +
           centerBonus;
}

int pieceSquareValue(PieceType type, int whiteSquare, bool endgame) {
    const int rank = whiteSquare / 8;
    const int file = whiteSquare % 8;
    const int centrality = 14 - centerDistance(whiteSquare);

    switch (type) {
        case PieceType::Pawn:
            return pawnTable(whiteSquare, endgame);
        case PieceType::Knight:
            return -44 + 8 * centrality + (endgame ? rank * 2 : 0);
        case PieceType::Bishop:
            return -28 + 5 * centrality + rank * 2;
        case PieceType::Rook:
            return -20 + 3 * centrality + (rank == 6 ? 16 : 0) -
                   (rank < 3 ? 4 : 0);
        case PieceType::Queen:
            return -12 + 2 * centrality + (rank == 0 ? -5 : 0);
        case PieceType::King:
            if (endgame) {
                return -35 + 7 * centrality;
            }
            if (rank == 0 || rank == 1) {
                return 30 - std::abs(file - 6) * 4 -
                       (file == 4 ? 8 : 0);
            }
            return -45 + rank * 5;
        default:
            return 0;
    }
}

int mirroredRank(int square, Color color) {
    if (color == Color::White) {
        return square / 8;
    }
    return 7 - square / 8;
}

int countMobility(const Board& board, int square, PieceType type) {
    const int rank = square / 8;
    const int file = square % 8;
    const Color color = pieceColor(board.pieceAt(square));
    int count = 0;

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
            const Piece target = board.pieceAt(targetRank * 8 + targetFile);
            if (target == 0U || pieceColor(target) != color) {
                ++count;
            }
        }
        return count;
    }

    static constexpr int directions[8][2] = {
        {1, 0}, {-1, 0}, {0, 1}, {0, -1},
        {1, 1}, {1, -1}, {-1, 1}, {-1, -1}
    };
    for (int index = 0; index < 8; ++index) {
        const bool diagonal = directions[index][0] != 0 &&
                              directions[index][1] != 0;
        if ((diagonal && type == PieceType::Rook) ||
            (!diagonal && type == PieceType::Bishop)) {
            continue;
        }
        int targetRank = rank + directions[index][0];
        int targetFile = file + directions[index][1];
        while (targetRank >= 0 && targetRank < 8 && targetFile >= 0 &&
               targetFile < 8) {
            const Piece target = board.pieceAt(targetRank * 8 + targetFile);
            if (target == 0U) {
                ++count;
            } else {
                if (pieceColor(target) != color) {
                    ++count;
                }
                break;
            }
            targetRank += directions[index][0];
            targetFile += directions[index][1];
        }
    }
    return count;
}

int pawnStructure(const Board& board, Color color) {
    std::array<int, 8> fileCounts{};
    std::array<int, 8> enemyFileCounts{};
    int score = 0;

    for (int square = 0; square < 64; ++square) {
        const Piece piece = board.pieceAt(square);
        if (piece == 0U || pieceType(piece) != PieceType::Pawn) {
            continue;
        }
        if (pieceColor(piece) == color) {
            ++fileCounts[static_cast<std::size_t>(square % 8)];
        } else {
            ++enemyFileCounts[static_cast<std::size_t>(square % 8)];
        }
    }

    for (int square = 0; square < 64; ++square) {
        const Piece piece = board.pieceAt(square);
        if (piece == 0U || pieceType(piece) != PieceType::Pawn ||
            pieceColor(piece) != color) {
            continue;
        }
        const int file = square % 8;
        const int rank = square / 8;
        if (fileCounts[static_cast<std::size_t>(file)] > 1) {
            score -= 12;
        }

        const bool hasLeftFile =
            file > 0 && fileCounts[static_cast<std::size_t>(file - 1)] > 0;
        const bool hasRightFile =
            file < 7 && fileCounts[static_cast<std::size_t>(file + 1)] > 0;
        if (!hasLeftFile && !hasRightFile) {
            score -= 10;
        }

        bool passed = true;
        for (int nearbyFile = std::max(0, file - 1);
             nearbyFile <= std::min(7, file + 1); ++nearbyFile) {
            if (enemyFileCounts[static_cast<std::size_t>(nearbyFile)] == 0) {
                continue;
            }
            for (int enemySquare = 0; enemySquare < 64; ++enemySquare) {
                const Piece enemy = board.pieceAt(enemySquare);
                if (enemy == 0U || pieceColor(enemy) == color ||
                    pieceType(enemy) != PieceType::Pawn ||
                    enemySquare % 8 != nearbyFile) {
                    continue;
                }
                const bool ahead =
                    color == Color::White ? enemySquare / 8 > rank
                                          : enemySquare / 8 < rank;
                if (ahead) {
                    passed = false;
                    break;
                }
            }
            if (!passed) {
                break;
            }
        }

        if (passed) {
            static constexpr std::array<int, 8> bonus = {
                0, 4, 8, 16, 30, 50, 76, 0
            };
            const int relativeRank = mirroredRank(square, color);
            score += bonus[static_cast<std::size_t>(relativeRank)];
        }
    }
    return score;
}

int kingSafety(const Board& board, Color color) {
    const int kingSquare = board.kingSquare(color);
    if (kingSquare < 0) {
        return -500;
    }
    const int kingRank = kingSquare / 8;
    const int kingFile = kingSquare % 8;
    const int forward = color == Color::White ? 1 : -1;
    int score = 0;

    for (int deltaFile = -1; deltaFile <= 1; ++deltaFile) {
        const int file = kingFile + deltaFile;
        if (file < 0 || file >= 8) {
            continue;
        }
        for (int distance = 1; distance <= 2; ++distance) {
            const int rank = kingRank + forward * distance;
            if (rank < 0 || rank >= 8) {
                continue;
            }
            const Piece piece = board.pieceAt(rank * 8 + file);
            if (piece == makePiece(color, PieceType::Pawn)) {
                score += distance == 1 ? 10 : 5;
            }
        }
    }

    if ((color == Color::White && kingRank <= 1) ||
        (color == Color::Black && kingRank >= 6)) {
        for (int deltaFile = -1; deltaFile <= 1; ++deltaFile) {
            const int file = kingFile + deltaFile;
            if (file < 0 || file >= 8) {
                continue;
            }
            bool friendlyPawn = false;
            for (int rank = 0; rank < 8; ++rank) {
                if (board.pieceAt(rank * 8 + file) ==
                    makePiece(color, PieceType::Pawn)) {
                    friendlyPawn = true;
                    break;
                }
            }
            if (!friendlyPawn) {
                score -= 12;
            }
        }
    }
    return score;
}

}  // 匿名命名空间

int evaluate(const Board& board) {
    std::array<int, 2> middleGame{};
    std::array<int, 2> endGame{};
    std::array<int, 2> mobility{};
    std::array<int, 2> bishops{};
    int phase = 0;

    for (int square = 0; square < 64; ++square) {
        const Piece piece = board.pieceAt(square);
        if (piece == 0U) {
            continue;
        }
        const Color color = pieceColor(piece);
        const int colorIndex = static_cast<int>(color);
        const PieceType type = pieceType(piece);
        const int orientation = color == Color::White ? square : square ^ 56;
        const int value = materialValues[static_cast<std::size_t>(type)];
        const int middleValue =
            value + pieceSquareValue(type, orientation, false);
        const int endValue = value + pieceSquareValue(type, orientation, true);

        if (color == Color::White) {
            middleGame[0] += middleValue;
            endGame[0] += endValue;
        } else {
            middleGame[1] += middleValue;
            endGame[1] += endValue;
        }
        phase += phaseWeights[static_cast<std::size_t>(type)];

        if (type != PieceType::Pawn && type != PieceType::King) {
            mobility[colorIndex] += countMobility(board, square, type);
        }
        if (type == PieceType::Bishop) {
            ++bishops[colorIndex];
        }
    }

    phase = std::min(phase, 24);
    int whiteScore =
        (middleGame[0] * phase + endGame[0] * (24 - phase)) / 24;
    int blackScore =
        (middleGame[1] * phase + endGame[1] * (24 - phase)) / 24;

    whiteScore += (mobility[0] - mobility[1]) * 2;
    whiteScore += (bishops[0] - bishops[1]) * 18;
    whiteScore += pawnStructure(board, Color::White);
    whiteScore -= pawnStructure(board, Color::Black);

    const int whiteKingSafety = kingSafety(board, Color::White);
    const int blackKingSafety = kingSafety(board, Color::Black);
    whiteScore +=
        (whiteKingSafety - blackKingSafety) * phase / 24;

    const int tempo = board.sideToMove() == Color::White ? 10 : -10;
    const int perspectiveScore =
        board.sideToMove() == Color::White
            ? whiteScore - blackScore + tempo
            : blackScore - whiteScore + tempo;
    return perspectiveScore;
}

}  // 命名空间 chess
