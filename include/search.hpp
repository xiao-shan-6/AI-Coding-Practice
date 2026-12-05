#pragma once

#include "chess.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <vector>

namespace chess {

struct SearchLimits {
    int maxDepth = 0;
    int moveTimeMs = 0;
    bool infinite = false;
};

struct SearchInfo {
    int depth = 0;
    int selectiveDepth = 0;
    int scoreCentipawns = 0;
    int mateIn = 0;
    std::uint64_t nodes = 0;
    std::int64_t elapsedMilliseconds = 0;
    std::vector<Move> principalVariation;
    bool stopped = false;
};

struct SearchResult {
    Move bestMove{};
    int scoreCentipawns = 0;
    int depth = 0;
    std::uint64_t nodes = 0;
    bool completed = false;
};

class Searcher {
public:
    using InfoCallback = std::function<void(const SearchInfo&)>;

    Searcher();

    SearchResult search(const Board& board, const SearchLimits& limits,
                        const InfoCallback& callback = {});
    void stop();
    void resetStop();
    bool isSearching() const;
    void clear();

private:
    enum class Bound : std::uint8_t {
        Exact = 0,
        Lower = 1,
        Upper = 2
    };

    struct TranspositionEntry {
        std::uint64_t key = 0;
        std::int16_t score = 0;
        std::int8_t depth = -1;
        Bound bound = Bound::Exact;
        std::uint32_t move = 0;
    };

    static constexpr int MateScore = 30000;
    static constexpr int MateThreshold = MateScore - 512;
    static constexpr std::size_t TableEntries = 1U << 22U;

    std::vector<TranspositionEntry> table_;
    std::atomic<bool> stopRequested_{false};
    std::atomic<bool> searching_{false};
    std::chrono::steady_clock::time_point deadline_{};
    bool useDeadline_ = false;
    std::uint64_t nodes_ = 0;
    int selectiveDepth_ = 0;
    bool searchAborted_ = false;
    int killers_[64][2]{};
    int history_[2][64][64]{};

    int negamax(Board& board, int depth, int ply, int alpha, int beta,
                bool allowNull);
    int quiescence(Board& board, int ply, int alpha, int beta, int qdepth);
    int scoreMove(const Board& board, const Move& move, const Move& ttMove,
                  int ply) const;
    void orderMoves(const Board& board, std::vector<Move>& moves,
                    const Move& ttMove, int ply) const;
    void recordCutoff(const Move& move, int ply, int depth);
    bool shouldStop();
    std::uint32_t encodeMove(const Move& move) const;
    Move decodeMove(std::uint32_t encoded) const;
    std::vector<Move> extractPrincipalVariation(
        const Board& board, int maximumDepth) const;
};

}  // 命名空间 chess
