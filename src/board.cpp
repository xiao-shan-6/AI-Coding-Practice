#include "chess.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <stdexcept>

namespace chess {
namespace {

std::uint64_t splitmix64(std::uint64_t& state) {
    state += 0x9E3779B97F4A7C15ULL;
    std::uint64_t value = state;
    value = (value ^ (value >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    value = (value ^ (value >> 27U)) * 0x94D049BB133111EBULL;
    return value ^ (value >> 31U);
}

struct ZobristTables {
    std::array<std::array<std::uint64_t, 64>, 12> pieces{};
    std::array<std::uint64_t, 16> castling{};
    std::array<std::uint64_t, 64> enPassant{};
    std::uint64_t side = 0;

    ZobristTables() {
        std::uint64_t seed = 0x7F4A7C159E3779B9ULL;
        for (auto& pieceKeys : pieces) {
            for (std::uint64_t& key : pieceKeys) {
                key = splitmix64(seed);
            }
        }
        castling[0] = 0;
        for (std::size_t index = 1; index < castling.size(); ++index) {
            castling[index] = splitmix64(seed);
        }
        for (std::uint64_t& key : enPassant) {
            key = splitmix64(seed);
        }
        side = splitmix64(seed);
    }
};

const ZobristTables& zobrist() {
    static const ZobristTables tables;
    return tables;
}

char promotionLetter(int promotion) {
    switch (static_cast<PieceType>(promotion)) {
        case PieceType::Queen:
            return 'Q';
        case PieceType::Rook:
            return 'R';
        case PieceType::Bishop:
            return 'B';
        case PieceType::Knight:
            return 'N';
        default:
            return '\0';
    }
}

int pieceIndex(Piece piece) {
    if (piece == 0U) {
        return -1;
    }
    return static_cast<int>(pieceColor(piece)) * 6 +
           static_cast<int>(pieceType(piece)) - 1;
}

std::string trim(const std::string& text) {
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

}  // 匿名命名空间

Board::Board() {
    static const std::string startFen =
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    setFen(startFen);
}

Board Board::fromFen(const std::string& fen) {
    Board board;
    if (!board.setFen(fen)) {
        throw std::invalid_argument("无效 FEN：" + fen);
    }
    return board;
}

bool Board::setFen(const std::string& fen) {
    std::array<Piece, 64> parsedSquares{};
    std::istringstream input(fen);
    std::string placement;
    std::string sideText;
    std::string castlingText;
    std::string enPassantText;
    int parsedHalfmove = 0;
    int parsedFullmove = 1;

    if (!(input >> placement >> sideText >> castlingText >> enPassantText)) {
        return false;
    }

    int rank = 7;
    int file = 0;
    for (char character : placement) {
        if (character == '/') {
            if (file != 8 || rank <= 0) {
                return false;
            }
            --rank;
            file = 0;
            continue;
        }
        if (character >= '1' && character <= '8') {
            file += character - '0';
            if (file > 8) {
                return false;
            }
            continue;
        }
        if (file >= 8 || rank < 0) {
            return false;
        }

        const bool isWhite = std::isupper(static_cast<unsigned char>(character)) != 0;
        const char lower =
            static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
        PieceType type = PieceType::None;
        switch (lower) {
            case 'p':
                type = PieceType::Pawn;
                break;
            case 'n':
                type = PieceType::Knight;
                break;
            case 'b':
                type = PieceType::Bishop;
                break;
            case 'r':
                type = PieceType::Rook;
                break;
            case 'q':
                type = PieceType::Queen;
                break;
            case 'k':
                type = PieceType::King;
                break;
            default:
                return false;
        }
        parsedSquares[rank * 8 + file] =
            makePiece(isWhite ? Color::White : Color::Black, type);
        ++file;
    }

    if (rank != 0 || file != 8) {
        return false;
    }
    if (sideText != "w" && sideText != "b") {
        return false;
    }

    std::uint8_t parsedCastling = 0;
    if (castlingText != "-") {
        for (char character : castlingText) {
            switch (character) {
                case 'K':
                    parsedCastling |= WhiteKingSide;
                    break;
                case 'Q':
                    parsedCastling |= WhiteQueenSide;
                    break;
                case 'k':
                    parsedCastling |= BlackKingSide;
                    break;
                case 'q':
                    parsedCastling |= BlackQueenSide;
                    break;
                default:
                    return false;
            }
        }
    }

    int parsedEnPassant = -1;
    if (enPassantText != "-") {
        parsedEnPassant = parseSquare(enPassantText);
        if (parsedEnPassant < 0) {
            return false;
        }
    }

    if (input >> parsedHalfmove) {
        if (!(input >> parsedFullmove)) {
            parsedFullmove = 1;
        }
    }
    if (parsedHalfmove < 0 || parsedFullmove < 1) {
        return false;
    }

    squares_ = parsedSquares;
    sideToMove_ = sideText == "w" ? Color::White : Color::Black;
    castlingRights_ = parsedCastling;
    enPassantSquare_ = parsedEnPassant;
    halfmoveClock_ = parsedHalfmove;
    fullmoveNumber_ = parsedFullmove;

    if (kingSquare(Color::White) < 0 || kingSquare(Color::Black) < 0) {
        return false;
    }

    hash_ = computeHash();
    undoStack_.clear();
    positionHistory_.clear();
    positionHistory_.push_back(hash_);
    return true;
}

std::string Board::fen() const {
    std::ostringstream output;
    for (int rank = 7; rank >= 0; --rank) {
        int emptyCount = 0;
        for (int file = 0; file < 8; ++file) {
            const Piece piece = squares_[rank * 8 + file];
            if (piece == 0U) {
                ++emptyCount;
                continue;
            }
            if (emptyCount > 0) {
                output << emptyCount;
                emptyCount = 0;
            }
            output << pieceToChar(piece);
        }
        if (emptyCount > 0) {
            output << emptyCount;
        }
        if (rank > 0) {
            output << '/';
        }
    }

    output << (sideToMove_ == Color::White ? " w " : " b ");
    if (castlingRights_ == 0U) {
        output << '-';
    } else {
        if ((castlingRights_ & WhiteKingSide) != 0U) {
            output << 'K';
        }
        if ((castlingRights_ & WhiteQueenSide) != 0U) {
            output << 'Q';
        }
        if ((castlingRights_ & BlackKingSide) != 0U) {
            output << 'k';
        }
        if ((castlingRights_ & BlackQueenSide) != 0U) {
            output << 'q';
        }
    }
    output << ' '
           << (enPassantSquare_ >= 0 ? squareName(enPassantSquare_) : "-")
           << ' ' << halfmoveClock_ << ' ' << fullmoveNumber_;
    return output.str();
}

Piece Board::pieceAt(int square) const {
    if (square < 0 || square >= 64) {
        return 0U;
    }
    return squares_[square];
}

Color Board::sideToMove() const {
    return sideToMove_;
}

int Board::enPassantSquare() const {
    return enPassantSquare_;
}

int Board::halfmoveClock() const {
    return halfmoveClock_;
}

int Board::fullmoveNumber() const {
    return fullmoveNumber_;
}

std::uint8_t Board::castlingRights() const {
    return castlingRights_;
}

std::uint64_t Board::hash() const {
    return hash_;
}

int Board::kingSquare(Color color) const {
    const Piece king = makePiece(color, PieceType::King);
    for (int square = 0; square < 64; ++square) {
        if (squares_[square] == king) {
            return square;
        }
    }
    return -1;
}

std::uint64_t Board::computeHash() const {
    const ZobristTables& keys = zobrist();
    std::uint64_t value = 0;
    for (int square = 0; square < 64; ++square) {
        const int index = pieceIndex(squares_[square]);
        if (index >= 0) {
            value ^= keys.pieces[static_cast<std::size_t>(index)]
                                     [static_cast<std::size_t>(square)];
        }
    }
    value ^= keys.castling[castlingRights_];
    if (enPassantSquare_ >= 0) {
        value ^= keys.enPassant[static_cast<std::size_t>(enPassantSquare_)];
    }
    if (sideToMove_ == Color::Black) {
        value ^= keys.side;
    }
    return value;
}

bool Board::isSquareAttacked(int square, Color byColor) const {
    if (square < 0 || square >= 64) {
        return false;
    }

    const int targetRank = square / 8;
    const int targetFile = square % 8;

    const int pawnRank = targetRank + (byColor == Color::White ? -1 : 1);
    if (pawnRank >= 0 && pawnRank < 8) {
        for (int deltaFile : {-1, 1}) {
            const int pawnFile = targetFile + deltaFile;
            if (pawnFile >= 0 && pawnFile < 8 &&
                squares_[pawnRank * 8 + pawnFile] ==
                    makePiece(byColor, PieceType::Pawn)) {
                return true;
            }
        }
    }

    static constexpr int knightOffsets[8][2] = {
        {1, 2},   {2, 1},   {2, -1},  {1, -2},
        {-1, -2}, {-2, -1}, {-2, 1},  {-1, 2}
    };
    for (const auto& offset : knightOffsets) {
        const int rank = targetRank + offset[0];
        const int file = targetFile + offset[1];
        if (rank >= 0 && rank < 8 && file >= 0 && file < 8 &&
            squares_[rank * 8 + file] ==
                makePiece(byColor, PieceType::Knight)) {
            return true;
        }
    }

    static constexpr int kingOffsets[8][2] = {
        {1, 0},  {1, 1},  {0, 1},  {-1, 1},
        {-1, 0}, {-1, -1}, {0, -1}, {1, -1}
    };
    for (const auto& offset : kingOffsets) {
        const int rank = targetRank + offset[0];
        const int file = targetFile + offset[1];
        if (rank >= 0 && rank < 8 && file >= 0 && file < 8 &&
            squares_[rank * 8 + file] ==
                makePiece(byColor, PieceType::King)) {
            return true;
        }
    }

    struct Ray {
        int rank;
        int file;
        bool diagonal;
    };
    static constexpr Ray rays[8] = {
        {1, 0, false},  {-1, 0, false}, {0, 1, false},  {0, -1, false},
        {1, 1, true},   {1, -1, true},  {-1, 1, true},  {-1, -1, true}
    };
    for (const Ray& ray : rays) {
        int rank = targetRank + ray.rank;
        int file = targetFile + ray.file;
        while (rank >= 0 && rank < 8 && file >= 0 && file < 8) {
            const Piece piece = squares_[rank * 8 + file];
            if (piece != 0U) {
                if (pieceColor(piece) == byColor) {
                    const PieceType type = pieceType(piece);
                    if ((ray.diagonal &&
                         (type == PieceType::Bishop ||
                          type == PieceType::Queen)) ||
                        (!ray.diagonal &&
                         (type == PieceType::Rook ||
                          type == PieceType::Queen))) {
                        return true;
                    }
                }
                break;
            }
            rank += ray.rank;
            file += ray.file;
        }
    }
    return false;
}

bool Board::isKingInCheck(Color color) const {
    const int king = kingSquare(color);
    return king >= 0 && isSquareAttacked(king, opposite(color));
}

void Board::updateCastlingRightsForMove(const Move& move, Piece movingPiece,
                                        Piece capturedPiece) {
    const Color movingColor = pieceColor(movingPiece);
    const PieceType movingType = pieceType(movingPiece);

    if (movingType == PieceType::King) {
        castlingRights_ &= movingColor == Color::White
                               ? static_cast<std::uint8_t>(~(WhiteKingSide | WhiteQueenSide))
                               : static_cast<std::uint8_t>(~(BlackKingSide | BlackQueenSide));
    } else if (movingType == PieceType::Rook) {
        if (move.from == 0) {
            castlingRights_ &= static_cast<std::uint8_t>(~WhiteQueenSide);
        } else if (move.from == 7) {
            castlingRights_ &= static_cast<std::uint8_t>(~WhiteKingSide);
        } else if (move.from == 56) {
            castlingRights_ &= static_cast<std::uint8_t>(~BlackQueenSide);
        } else if (move.from == 63) {
            castlingRights_ &= static_cast<std::uint8_t>(~BlackKingSide);
        }
    }

    if (capturedPiece != 0U && pieceType(capturedPiece) == PieceType::Rook) {
        if (move.to == 0) {
            castlingRights_ &= static_cast<std::uint8_t>(~WhiteQueenSide);
        } else if (move.to == 7) {
            castlingRights_ &= static_cast<std::uint8_t>(~WhiteKingSide);
        } else if (move.to == 56) {
            castlingRights_ &= static_cast<std::uint8_t>(~BlackQueenSide);
        } else if (move.to == 63) {
            castlingRights_ &= static_cast<std::uint8_t>(~BlackKingSide);
        }
    }
}

bool Board::makeMove(const Move& move, bool recordPosition) {
    if (!move.isValid()) {
        return false;
    }

    const Piece movingPiece = squares_[move.from];
    if (movingPiece == 0U || pieceColor(movingPiece) != sideToMove_) {
        return false;
    }

    UndoState undo;
    undo.squares = squares_;
    undo.move = move;
    undo.castlingRights = castlingRights_;
    undo.enPassantSquare = enPassantSquare_;
    undo.halfmoveClock = halfmoveClock_;
    undo.fullmoveNumber = fullmoveNumber_;
    undo.sideToMove = sideToMove_;
    undo.hash = hash_;
    undo.recordedPosition = recordPosition;

    const ZobristTables& keys = zobrist();
    const Color movingColor = sideToMove_;
    const PieceType movingType = pieceType(movingPiece);

    hash_ ^= keys.castling[castlingRights_];
    if (enPassantSquare_ >= 0) {
        hash_ ^= keys.enPassant[static_cast<std::size_t>(enPassantSquare_)];
    }
    if (sideToMove_ == Color::Black) {
        hash_ ^= keys.side;
    }

    int capturedSquare = -1;
    Piece capturedPiece = 0U;
    if (move.hasFlag(EnPassant)) {
        capturedSquare = move.to + (movingColor == Color::White ? -8 : 8);
    } else if (squares_[move.to] != 0U) {
        capturedSquare = move.to;
    }
    if (capturedSquare >= 0) {
        capturedPiece = squares_[capturedSquare];
        squares_[capturedSquare] = 0U;
        const int capturedIndex = pieceIndex(capturedPiece);
        if (capturedIndex >= 0) {
            hash_ ^= keys.pieces[static_cast<std::size_t>(capturedIndex)]
                                [static_cast<std::size_t>(capturedSquare)];
        }
    }

    squares_[move.from] = 0U;
    hash_ ^= keys.pieces[static_cast<std::size_t>(pieceIndex(movingPiece))]
                        [static_cast<std::size_t>(move.from)];

    if (move.hasFlag(Castle)) {
        const bool kingSide = move.to > move.from;
        const int rookFrom = kingSide ? move.from + 3 : move.from - 4;
        const int rookTo = kingSide ? move.from + 1 : move.from - 1;
        const Piece rook = squares_[rookFrom];
        squares_[rookFrom] = 0U;
        squares_[rookTo] = rook;
        const int rookIndex = pieceIndex(rook);
        if (rookIndex >= 0) {
            hash_ ^= keys.pieces[static_cast<std::size_t>(rookIndex)]
                                [static_cast<std::size_t>(rookFrom)];
            hash_ ^= keys.pieces[static_cast<std::size_t>(rookIndex)]
                                [static_cast<std::size_t>(rookTo)];
        }
    }

    const Piece placedPiece =
        move.promotion != 0U
            ? makePiece(movingColor, static_cast<PieceType>(move.promotion))
            : movingPiece;
    squares_[move.to] = placedPiece;
    hash_ ^= keys.pieces[static_cast<std::size_t>(pieceIndex(placedPiece))]
                        [static_cast<std::size_t>(move.to)];

    updateCastlingRightsForMove(move, movingPiece, capturedPiece);

    enPassantSquare_ = -1;
    if (movingType == PieceType::Pawn && move.hasFlag(DoublePawnPush)) {
        enPassantSquare_ = (move.from + move.to) / 2;
    }

    if (movingType == PieceType::Pawn || capturedPiece != 0U) {
        halfmoveClock_ = 0;
    } else {
        ++halfmoveClock_;
    }
    if (movingColor == Color::Black) {
        ++fullmoveNumber_;
    }
    sideToMove_ = opposite(sideToMove_);

    hash_ ^= keys.castling[castlingRights_];
    if (enPassantSquare_ >= 0) {
        hash_ ^= keys.enPassant[static_cast<std::size_t>(enPassantSquare_)];
    }
    if (sideToMove_ == Color::Black) {
        hash_ ^= keys.side;
    }

    undoStack_.push_back(undo);
    if (recordPosition) {
        positionHistory_.push_back(hash_);
    }
    return true;
}

void Board::unmakeMove() {
    if (undoStack_.empty()) {
        return;
    }
    const UndoState undo = undoStack_.back();
    undoStack_.pop_back();

    squares_ = undo.squares;
    castlingRights_ = undo.castlingRights;
    enPassantSquare_ = undo.enPassantSquare;
    halfmoveClock_ = undo.halfmoveClock;
    fullmoveNumber_ = undo.fullmoveNumber;
    sideToMove_ = undo.sideToMove;
    hash_ = undo.hash;

    if (undo.recordedPosition && positionHistory_.size() > 1U) {
        positionHistory_.pop_back();
    }
}

bool Board::hasUndo() const {
    return !undoStack_.empty();
}

bool Board::isInsufficientMaterial() const {
    int pieceCount = 0;
    int minorCount = 0;
    int bishopCount = 0;
    int bishopColorSum = 0;

    for (int square = 0; square < 64; ++square) {
        const Piece piece = squares_[square];
        if (piece == 0U) {
            continue;
        }
        ++pieceCount;
        const PieceType type = pieceType(piece);
        if (type == PieceType::Pawn || type == PieceType::Rook ||
            type == PieceType::Queen) {
            return false;
        }
        if (type == PieceType::Bishop) {
            ++minorCount;
            ++bishopCount;
            bishopColorSum += ((square / 8) + (square % 8)) & 1;
        } else if (type == PieceType::Knight) {
            ++minorCount;
        }
    }

    if (pieceCount == 2) {
        return true;
    }
    if (pieceCount == 3 && minorCount == 1) {
        return true;
    }
    return pieceCount == 4 && bishopCount == 2 && minorCount == 2 &&
           (bishopColorSum == 0 || bishopColorSum == 2);
}

int Board::repetitionCount() const {
    if (positionHistory_.empty()) {
        return 1;
    }
    return static_cast<int>(
        std::count(positionHistory_.begin(), positionHistory_.end(), hash_));
}

std::string Board::moveToUci(const Move& move) const {
    if (!move.isValid()) {
        return "0000";
    }
    std::string text = squareName(move.from) + squareName(move.to);
    const char promotion = promotionLetter(move.promotion);
    if (promotion != '\0') {
        text.push_back(static_cast<char>(
            std::tolower(static_cast<unsigned char>(promotion))));
    }
    return text;
}

Move Board::parseUciMove(const std::string& text) {
    const std::string cleaned = trim(text);
    if (cleaned.size() != 4U && cleaned.size() != 5U) {
        return {};
    }
    const int from = parseSquare(cleaned.substr(0, 2));
    const int to = parseSquare(cleaned.substr(2, 2));
    if (from < 0 || to < 0) {
        return {};
    }

    int promotion = 0;
    if (cleaned.size() == 5U) {
        switch (static_cast<char>(
            std::tolower(static_cast<unsigned char>(cleaned[4])))) {
            case 'q':
                promotion = static_cast<int>(PieceType::Queen);
                break;
            case 'r':
                promotion = static_cast<int>(PieceType::Rook);
                break;
            case 'b':
                promotion = static_cast<int>(PieceType::Bishop);
                break;
            case 'n':
                promotion = static_cast<int>(PieceType::Knight);
                break;
            default:
                return {};
        }
    }

    const std::vector<Move> legalMoves = generateLegalMoves();
    for (const Move& move : legalMoves) {
        if (move.from == from && move.to == to &&
            static_cast<int>(move.promotion) == promotion) {
            return move;
        }
    }
    return {};
}

Move Board::parseMove(const std::string& text) {
    const std::string cleaned = trim(text);
    if (cleaned.empty()) {
        return {};
    }
    Move move = parseUciMove(cleaned);
    if (move.isValid()) {
        return move;
    }

    std::string normalized = cleaned;
    std::replace(normalized.begin(), normalized.end(), '0', 'O');
    const std::vector<Move> legalMoves = generateLegalMoves();
    for (const Move& candidate : legalMoves) {
        if (sanForMove(*this, candidate) == normalized) {
            return candidate;
        }
    }
    return {};
}

void Board::clearUndoStack() {
    undoStack_.clear();
}

std::string squareName(int square) {
    if (square < 0 || square >= 64) {
        return "--";
    }
    std::string result;
    result.push_back(static_cast<char>('a' + square % 8));
    result.push_back(static_cast<char>('1' + square / 8));
    return result;
}

int parseSquare(const std::string& name) {
    if (name.size() != 2U || name[0] < 'a' || name[0] > 'h' ||
        name[1] < '1' || name[1] > '8') {
        return -1;
    }
    return (name[1] - '1') * 8 + (name[0] - 'a');
}

std::string pieceToChar(Piece piece) {
    if (piece == 0U) {
        return " ";
    }
    const char type = [] (PieceType value) {
        switch (value) {
            case PieceType::Pawn:
                return 'P';
            case PieceType::Knight:
                return 'N';
            case PieceType::Bishop:
                return 'B';
            case PieceType::Rook:
                return 'R';
            case PieceType::Queen:
                return 'Q';
            case PieceType::King:
                return 'K';
            default:
                return '?';
        }
    }(pieceType(piece));
    return std::string(1U, pieceColor(piece) == Color::White
                               ? type
                               : static_cast<char>(type - 'A' + 'a'));
}

std::string pieceUnicode(Piece piece) {
    if (piece == 0U) {
        return " ";
    }
    const bool white = pieceColor(piece) == Color::White;
    switch (pieceType(piece)) {
        case PieceType::Pawn:
            return white ? "♙" : "♟";
        case PieceType::Knight:
            return white ? "♘" : "♞";
        case PieceType::Bishop:
            return white ? "♗" : "♝";
        case PieceType::Rook:
            return white ? "♖" : "♜";
        case PieceType::Queen:
            return white ? "♕" : "♛";
        case PieceType::King:
            return white ? "♔" : "♚";
        default:
            return " ";
    }
}

std::string sanForMove(Board& board, const Move& move) {
    const Piece movingPiece = board.pieceAt(move.from);
    if (movingPiece == 0U) {
        return {};
    }

    std::string san;
    if (move.hasFlag(Castle)) {
        san = move.to > move.from ? "O-O" : "O-O-O";
    } else {
        const PieceType type = pieceType(movingPiece);
        const bool isCapture = move.hasFlag(Capture) || move.hasFlag(EnPassant) ||
                               board.pieceAt(move.to) != 0U;
        if (type == PieceType::Pawn) {
            if (isCapture) {
                san.push_back(static_cast<char>('a' + move.from % 8));
                san.push_back('x');
            }
            san += squareName(move.to);
        } else {
            switch (type) {
                case PieceType::Knight:
                    san.push_back('N');
                    break;
                case PieceType::Bishop:
                    san.push_back('B');
                    break;
                case PieceType::Rook:
                    san.push_back('R');
                    break;
                case PieceType::Queen:
                    san.push_back('Q');
                    break;
                case PieceType::King:
                    san.push_back('K');
                    break;
                default:
                    break;
            }

            std::vector<Move> alternatives;
            const std::vector<Move> legalMoves = board.generateLegalMoves();
            for (const Move& candidate : legalMoves) {
                if (candidate.to == move.to && candidate.from != move.from &&
                    pieceType(board.pieceAt(candidate.from)) == type &&
                    pieceColor(board.pieceAt(candidate.from)) ==
                        pieceColor(movingPiece)) {
                    alternatives.push_back(candidate);
                }
            }

            if (!alternatives.empty()) {
                bool sameFile = false;
                bool sameRank = false;
                for (const Move& candidate : alternatives) {
                    if (candidate.from % 8 == move.from % 8) {
                        sameFile = true;
                    }
                    if (candidate.from / 8 == move.from / 8) {
                        sameRank = true;
                    }
                }
                if (!sameFile) {
                    san.push_back(static_cast<char>('a' + move.from % 8));
                } else if (!sameRank) {
                    san.push_back(static_cast<char>('1' + move.from / 8));
                } else {
                    san += squareName(move.from);
                }
            }

            if (isCapture) {
                san.push_back('x');
            }
            san += squareName(move.to);
        }

        if (move.promotion != 0U) {
            san.push_back('=');
            san.push_back(promotionLetter(move.promotion));
        }
    }

    if (!board.makeMove(move, false)) {
        return san;
    }
    const Color opponentColor = board.sideToMove();
    if (board.isKingInCheck(opponentColor)) {
        const std::vector<Move> replies = board.generateLegalMoves();
        san.push_back(replies.empty() ? '#' : '+');
    }
    board.unmakeMove();
    return san;
}

}  // 命名空间 chess
