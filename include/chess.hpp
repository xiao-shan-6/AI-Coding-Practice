#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace chess {

enum class Color : std::uint8_t {
    White = 0,
    Black = 1
};

enum class PieceType : std::uint8_t {
    None = 0,
    Pawn = 1,
    Knight = 2,
    Bishop = 3,
    Rook = 4,
    Queen = 5,
    King = 6
};

using Piece = std::uint8_t;

constexpr Piece makePiece(Color color, PieceType type) {
    return static_cast<Piece>((static_cast<int>(color) << 3) |
                              static_cast<int>(type));
}

constexpr PieceType pieceType(Piece piece) {
    return static_cast<PieceType>(piece & 7U);
}

constexpr Color pieceColor(Piece piece) {
    return static_cast<Color>((piece >> 3U) & 1U);
}

constexpr Color opposite(Color color) {
    return color == Color::White ? Color::Black : Color::White;
}

constexpr std::uint8_t WhiteKingSide = 1U;
constexpr std::uint8_t WhiteQueenSide = 2U;
constexpr std::uint8_t BlackKingSide = 4U;
constexpr std::uint8_t BlackQueenSide = 8U;

enum MoveFlag : std::uint8_t {
    Capture = 1U,
    EnPassant = 2U,
    Castle = 4U,
    DoublePawnPush = 8U
};

struct Move {
    std::uint8_t from = 64;
    std::uint8_t to = 64;
    std::uint8_t promotion = 0;
    std::uint8_t flags = 0;

    bool isValid() const {
        return from < 64U && to < 64U;
    }

    bool hasFlag(MoveFlag flag) const {
        return (flags & static_cast<std::uint8_t>(flag)) != 0U;
    }
};

struct UndoState {
    std::array<Piece, 64> squares{};
    Move move{};
    std::uint8_t castlingRights = 0;
    int enPassantSquare = -1;
    int halfmoveClock = 0;
    int fullmoveNumber = 1;
    Color sideToMove = Color::White;
    std::uint64_t hash = 0;
    bool recordedPosition = false;
};

class Board {
public:
    Board();

    static Board fromFen(const std::string& fen);

    bool setFen(const std::string& fen);
    std::string fen() const;

    Piece pieceAt(int square) const;
    Color sideToMove() const;
    int enPassantSquare() const;
    int halfmoveClock() const;
    int fullmoveNumber() const;
    std::uint8_t castlingRights() const;
    std::uint64_t hash() const;
    int kingSquare(Color color) const;

    bool isSquareAttacked(int square, Color byColor) const;
    bool isKingInCheck(Color color) const;

    std::vector<Move> generatePseudoMoves(bool tacticalOnly = false) const;
    std::vector<Move> generateLegalMoves(bool tacticalOnly = false);
    std::vector<Move> legalMovesFrom(int fromSquare);

    bool makeMove(const Move& move, bool recordPosition = true);
    void unmakeMove();
    bool hasUndo() const;

    bool isInsufficientMaterial() const;
    int repetitionCount() const;

    std::string moveToUci(const Move& move) const;
    Move parseUciMove(const std::string& text);
    Move parseMove(const std::string& text);

    void clearUndoStack();

private:
    std::array<Piece, 64> squares_{};
    Color sideToMove_ = Color::White;
    std::uint8_t castlingRights_ = 0;
    int enPassantSquare_ = -1;
    int halfmoveClock_ = 0;
    int fullmoveNumber_ = 1;
    std::uint64_t hash_ = 0;
    std::vector<UndoState> undoStack_;
    std::vector<std::uint64_t> positionHistory_;

    std::uint64_t computeHash() const;
    void updateCastlingRightsForMove(const Move& move, Piece movingPiece,
                                     Piece capturedPiece);
};

std::string squareName(int square);
int parseSquare(const std::string& name);
std::string pieceToChar(Piece piece);
std::string sanForMove(Board& board, const Move& move);
std::string pieceUnicode(Piece piece);

}  // 命名空间 chess
